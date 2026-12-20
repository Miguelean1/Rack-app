#include "RackPanel.h"
#include "Access.h"
#include "Config.h"
#include "Theme.h"

#include <shobjidl_core.h>
#include <shlobj_core.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <commctrl.h>
#include <commoncontrols.h>
#include <process.h>
#include <algorithm>
#include <cmath>

using std::max;
using std::min;

namespace {

constexpr wchar_t kClass[] = L"Rack.Panel";

constexpr UINT_PTR kUndoTimer       = 2;
constexpr UINT     kUndoMs          = 10000;

constexpr UINT kMsgLoaded    = WM_APP + 3; // hay elementos consultados por LoadThread
constexpr UINT kMsgNotMoved  = WM_APP + 2;
constexpr UINT kMsgEndRename = WM_APP + 1; // wParam: EDIT, lParam: 1 = guardar

constexpr DWORD kLoadWaitMs = 150; // lo normal es que dé tiempo y no se vea ningún hueco

constexpr int kShellCancelled = 0x75; // DE_OPCANCELLED de SHFileOperation

constexpr UINT_PTR kMoveTimer       = 1;
constexpr UINT     kMoveTimerMs     = 300;
constexpr int      kMaxMoveChecks   = 2000; // unos 10 minutos
constexpr int      kMaxNewChecks    = 400;  // unos 2 minutos

// Opciones propias del clic derecho; las del Explorador empiezan en 100.
constexpr UINT kCmdRemove = 1;
constexpr UINT kCmdPaste  = 2;

bool PathExists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

Gdiplus::RectF ToRectF(const RECT& r) {
    return {static_cast<float>(r.left), static_cast<float>(r.top),
            static_cast<float>(r.right - r.left), static_cast<float>(r.bottom - r.top)};
}

BITMAPINFO DibInfo(int w, int h) {
    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = w;
    bmi.bmiHeader.biHeight      = -h;
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biBitCount    = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    return bmi;
}

// Convierte un HICON a un bitmap con alfa real (Bitmap::FromHICON lo pierde).
std::unique_ptr<Gdiplus::Bitmap> IconToBitmap(HICON icon, int size) {
    std::unique_ptr<Gdiplus::Bitmap> result;
    const BITMAPINFO bmi = DibInfo(size, size);
    void* bits = nullptr;
    HDC dc = CreateCompatibleDC(nullptr);
    HBITMAP dib = CreateDIBSection(nullptr, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    if (dc && dib && bits) {
        HGDIOBJ old = SelectObject(dc, dib);
        const size_t count = static_cast<size_t>(size) * size;
        auto* px = static_cast<DWORD*>(bits);

        DrawIconEx(dc, 0, 0, icon, size, size, 0, nullptr, DI_NORMAL);
        GdiFlush();
        std::vector<DWORD> color(px, px + count);

        const bool hasAlpha = std::any_of(color.begin(), color.end(),
                                          [](DWORD p) { return (p >> 24) != 0; });
        if (!hasAlpha) {
            // Icono antiguo sin canal alfa: lo sustituye la máscara (negro = opaco).
            DrawIconEx(dc, 0, 0, icon, size, size, 0, nullptr, DI_MASK);
            GdiFlush();
            for (size_t i = 0; i < count; ++i)
                color[i] = (px[i] & 0xFFFFFF) ? 0 : (color[i] | 0xFF000000);
        }
        SelectObject(dc, old);

        result = std::make_unique<Gdiplus::Bitmap>(size, size, PixelFormat32bppPARGB);
        Gdiplus::BitmapData data{};
        Gdiplus::Rect all(0, 0, size, size);
        if (result->LockBits(&all, Gdiplus::ImageLockModeWrite,
                             PixelFormat32bppPARGB, &data) == Gdiplus::Ok) {
            for (int y = 0; y < size; ++y)
                memcpy(static_cast<BYTE*>(data.Scan0) + y * data.Stride,
                       color.data() + static_cast<size_t>(y) * size,
                       static_cast<size_t>(size) * 4);
            result->UnlockBits(&data);
        } else {
            result.reset();
        }
    }
    if (dib) DeleteObject(dib);
    if (dc)  DeleteDC(dc);
    return result;
}

// Icono de 48 px (a 96 ppp) de la lista de imágenes del sistema. Hay que destruirlo.
HICON LoadSystemIcon(int index, int& size) {
    IImageList* list = nullptr;
    if (FAILED(SHGetImageList(SHIL_EXTRALARGE, IID_PPV_ARGS(&list)))) return nullptr;
    int h = 0;
    HICON icon = nullptr;
    if (FAILED(list->GetIconSize(&size, &h)) ||
        FAILED(list->GetIcon(index, ILD_TRANSPARENT, &icon)))
        icon = nullptr;
    list->Release();
    return icon;
}

// Icono propio de un archivo (accesos directos, .url…) leído del archivo que lo contiene,
// sin pasar por la caché de iconos de Windows: esta puede guardar uno erróneo (p. ej., el
// globo de un acceso directo de Steam creado antes que su .ico) y no renovarlo nunca. Los
// iconos comunes a un tipo de archivo se dejan a la caché. nullptr si no se puede: entonces
// vale el de la caché. Hay que destruirlo.
HICON LoadOwnIcon(const std::wstring& path, int size) {
    if (size <= 0) return nullptr;
    PIDLIST_ABSOLUTE pidl = nullptr;
    if (FAILED(SHParseDisplayName(path.c_str(), nullptr, &pidl, 0, nullptr))) return nullptr;

    HICON icon = nullptr;
    IShellFolder* parent = nullptr;
    PCUITEMID_CHILD child = nullptr;
    if (SUCCEEDED(SHBindToParent(pidl, IID_PPV_ARGS(&parent), &child))) {
        IExtractIconW* extract = nullptr;
        if (SUCCEEDED(parent->GetUIObjectOf(nullptr, 1, &child, IID_IExtractIconW, nullptr,
                                            reinterpret_cast<void**>(&extract)))) {
            wchar_t location[MAX_PATH] = {};
            int  index = 0;
            UINT flags = 0;
            // Los .url de Steam no se marcan como GIL_PERINSTANCE: basta con que no sea el
            // icono del tipo. Su ubicación llega como file:///…
            if (extract->GetIconLocation(GIL_FORSHELL, location, MAX_PATH, &index, &flags) == S_OK &&
                !(flags & GIL_PERCLASS)) {
                const UINT sizes = MAKELONG(size, size);
                HICON smallIcon = nullptr;
                // S_FALSE: el manejador pide que lo saque quien llama, de `location`.
                if (extract->Extract(location, static_cast<UINT>(index), &icon, &smallIcon, sizes) != S_OK) {
                    if (icon) DestroyIcon(icon);
                    icon = nullptr;
                    wchar_t file[MAX_PATH] = {};
                    DWORD len = MAX_PATH;
                    if (UrlIsFileUrlW(location)) {
                        if (FAILED(PathCreateFromUrlW(location, file, &len, 0))) file[0] = L'\0';
                    } else if (!(flags & GIL_NOTFILENAME)) {
                        if (!ExpandEnvironmentStringsW(location, file, MAX_PATH)) file[0] = L'\0';
                    }
                    if (file[0] && SHDefExtractIconW(file, index, 0, &icon, nullptr, sizes) != S_OK)
                        icon = nullptr;
                }
                if (smallIcon) DestroyIcon(smallIcon);
            }
            extract->Release();
        }
        parent->Release();
    }
    CoTaskMemFree(pidl);
    return icon;
}

// Ruta de otro equipo (\\servidor\...). No cuenta la carpeta de los racks, que en algunas
// empresas está en un servidor.
bool IsRemote(const std::wstring& path) {
    if (!PathIsUNCW(path.c_str())) return false;
    const std::wstring root = Config::DataRoot(FOLDERID_Profile) + L"\\";
    return _wcsnicmp(path.c_str(), root.c_str(), root.size()) != 0;
}

// Si `path` está dentro de la carpeta `from`, la pasa a `to`.
void ReplaceFolder(std::wstring& path, const std::wstring& from, const std::wstring& to) {
    if (_wcsnicmp(path.c_str(), from.c_str(), from.size()) == 0)
        path = to + path.substr(from.size());
}

} // namespace

// ---------------------------------------------------------------------------
// Lifecycle
// ---------------------------------------------------------------------------

RackPanel::~RackPanel() {
    CancelLoading();
    if (hwnd_) {
        RevokeDragDrop(hwnd_);
        DestroyWindow(hwnd_);
    }
    if (editFont_) DeleteObject(editFont_);
    if (editBr_)   DeleteObject(editBr_);
}

bool RackPanel::Create(HINSTANCE instance) {
    instance_ = instance;

    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_DBLCLKS; // necesario para WM_LBUTTONDBLCLK
    wc.lpfnWndProc   = &RackPanel::WndProc;
    wc.hInstance     = instance;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClass;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return false;

    hwnd_ = CreateWindowExW(
        WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
        kClass, L"",
        WS_POPUP,
        0, 0, 10, 10,
        nullptr, nullptr, instance, this);
    if (!hwnd_) return false;

    RegisterDragDrop(hwnd_, this);
    return true;
}

void RackPanel::Open(int sector, UINT dpi, COLORREF accentColor,
                      float midAngleDeg, const wchar_t* sectorName) {
    sector_      = sector;
    dpi_         = dpi;
    accentColor_ = accentColor;
    midAngleDeg_ = midAngleDeg;
    sectorName_  = sectorName ? sectorName : L"";
    hover_       = kHitNone;
    focusItem_   = kHitNone;
    undo_.clear();
    scrollY_     = 0;
    wheelAcc_    = 0;

    items_.clear();
    LoadItems();
}

void RackPanel::Show() {
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
}

void RackPanel::Hide() {
    ShowWindow(hwnd_, SW_HIDE);
    hover_ = kHitNone;
    tip_.Hide();
    EndRename(true);
}

void RackPanel::SetDpi(UINT dpi) {
    if (dpi == dpi_) return;
    tip_.Hide();
    const int firstRow = scrollY_ / S(kCellHDip);
    dpi_     = dpi;
    scrollY_ = firstRow * S(kCellHDip);
    if (edit_) UpdateEditFont();
}

bool RackPanel::IsVisible() const {
    return hwnd_ && IsWindowVisible(hwnd_);
}

// ---------------------------------------------------------------------------
// Layout
// ---------------------------------------------------------------------------

int RackPanel::TotalRows() const {
    const int totalCells = static_cast<int>(items_.size()) + 1; // +1 = botón "Añadir"
    return (totalCells + kCols - 1) / kCols;
}

int RackPanel::WantedRows() const {
    return min(kMaxRows, TotalRows());
}

int RackPanel::MaxScroll() const {
    return max(0, TotalRows() - rows_) * S(kCellHDip);
}

SIZE RackPanel::SizeForRows(int rows) const {
    return {2 * S(kShadowDip) + 2 * S(kPadDip) + kCols * S(kCellWDip),
            2 * S(kShadowDip) + S(kHeadDip) + rows * S(kCellHDip) + S(kPadDip)};
}

// Posición ideal: hacia fuera del botón, en la dirección del sector.
POINT RackPanel::NaturalPosition(SIZE size, const RECT& button) const {
    // Convenio GDI+: 0=derecha, 90=abajo, sentido horario.
    const float rad  = midAngleDeg_ * 3.14159265f / 180.f;
    const float dirX = std::cos(rad);
    const float dirY = std::sin(rad);
    const LONG  cx   = (button.left + button.right) / 2;
    const LONG  cy   = (button.top + button.bottom) / 2;

    if (std::fabs(dirX) < 0.35f) // casi vertical: centrado encima o debajo
        return {cx - size.cx / 2, dirY >= 0.f ? button.bottom : button.top - size.cy};

    const LONG x = dirX > 0.f ? button.right : button.left - size.cx;
    if (std::fabs(dirY) < 0.35f) // casi horizontal: centrado a un lado
        return {x, cy - size.cy / 2};
    return {x, dirY >= 0.f ? cy : cy - size.cy};
}

POINT RackPanel::ResizedPosition(SIZE size) const {
    const bool growsUp = std::sin(midAngleDeg_ * 3.14159265f / 180.f) < -0.35f;
    return {pos_.x, growsUp ? pos_.y + size_.cy - size.cy : pos_.y};
}

void RackPanel::Place(POINT pos, int rows) {
    pos_     = pos;
    rows_    = rows;
    size_    = SizeForRows(rows);
    scrollY_ = min(scrollY_, MaxScroll());
    Render();
    PositionEdit();
}

RECT RackPanel::Bounds() const {
    return {pos_.x, pos_.y, pos_.x + size_.cx, pos_.y + size_.cy};
}

void RackPanel::NotifyLayout() {
    if (IsVisible() && onLayoutNeeded) onLayoutNeeded(*this);
}

RECT RackPanel::GridRect() const {
    const int left = S(kShadowDip) + S(kPadDip);
    const int top  = S(kShadowDip) + S(kHeadDip);
    return {left, top, left + kCols * S(kCellWDip), top + rows_ * S(kCellHDip)};
}

RECT RackPanel::CellRect(int index) const {
    const RECT grid = GridRect();
    const int  left = grid.left + (index % kCols) * S(kCellWDip);
    const int  top  = grid.top + (index / kCols) * S(kCellHDip) - scrollY_;
    return {left, top, left + S(kCellWDip), top + S(kCellHDip)};
}

RECT RackPanel::CloseRect() const {
    const int sz    = S(26);
    const int right = size_.cx - S(kShadowDip) - S(kPadDip);
    const int top   = S(kShadowDip) + (S(kHeadDip) - sz) / 2;
    return {right - sz, top, right, top + sz};
}

// Ocupa el sitio del número de elementos mientras se puede deshacer.
RECT RackPanel::UndoRect() const {
    const RECT title = TitleRect();
    return {title.right + S(6), title.top, CloseRect().left - S(6), title.bottom};
}

RECT RackPanel::TitleRect() const {
    const int top = S(kShadowDip) + S(8);
    return {S(kShadowDip) + S(35), top, CloseRect().left - S(92), top + S(kHeadDip) - S(16)};
}

RECT RackPanel::EditFieldRect() const {
    if (!editPath_.empty()) {
        // Sobre la etiqueta del elemento y más ancho que su celda, para ver mejor el nombre.
        const int index = FindItem(editPath_);
        if (index < 0) return {};
        const RECT grid = GridRect(), cell = CellRect(index);
        const int  width = 2 * S(kCellWDip);
        const int  left  = max<int>(grid.left, min<int>((cell.left + cell.right - width) / 2,
                                                         grid.right - width));
        const int  top   = cell.top + S(9) + S(kIconDip) + S(4);
        return {left, top, left + width, top + S(28)};
    }
    RECT r = TitleRect();
    r.right = CloseRect().left - S(8);
    return r;
}

std::wstring RackPanel::DisplayName() const {
    return sectorName_.empty() ? L"Rack " + std::to_wstring(sector_ + 1) : sectorName_;
}

// ---------------------------------------------------------------------------
// Cambio de nombre
// ---------------------------------------------------------------------------

void RackPanel::BeginRename() {
    if (!IsVisible()) return;
    if (edit_) { SetFocus(edit_); return; }
    editPath_.clear();
    StartEdit(sectorName_, 63);
    const std::wstring cue = L"Rack " + std::to_wstring(sector_ + 1);
    if (edit_) SendMessageW(edit_, EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(cue.c_str()));
}

void RackPanel::BeginItemRename(const std::wstring& path) {
    if (!IsVisible() || edit_ || FindItem(path) < 0) return;
    const std::wstring name = ShellMenu::EditableName(path);
    if (name.empty()) return;
    editPath_ = path;
    StartEdit(name, 255);
    // Como en el Explorador: la extensión queda fuera de la selección.
    if (edit_ && !PathIsDirectoryW(path.c_str()))
        SendMessageW(edit_, EM_SETSEL, 0, PathFindExtensionW(name.c_str()) - name.c_str());
}

void RackPanel::StartEdit(const std::wstring& text, int limit) {
    tip_.Hide();
    if (!editBr_) editBr_ = CreateSolidBrush(Theme::kSurface);
    edit_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"EDIT", L"",
                            WS_POPUP | ES_AUTOHSCROLL, 0, 0, 1, 1,
                            hwnd_, nullptr, instance_, nullptr);
    if (!edit_) return;
    SetWindowSubclass(edit_, &RackPanel::EditProc, 1, reinterpret_cast<DWORD_PTR>(this));
    UpdateEditFont();
    SendMessageW(edit_, EM_LIMITTEXT, static_cast<WPARAM>(limit), 0);

    Render();
    PositionEdit();
    // El texto, después de dar tamaño al EDIT: si no, queda desplazado fuera de la vista.
    SetWindowTextW(edit_, text.c_str());
    SendMessageW(edit_, EM_SETSEL, 0, -1);
    ShowWindow(edit_, SW_SHOW);
    SetForegroundWindow(edit_);
    SetFocus(edit_);
}

// Letra del campo de edición, según el escalado actual.
void RackPanel::UpdateEditFont() {
    const HFONT previous = editFont_;
    LOGFONTW lf{};
    lf.lfHeight  = -S(14);
    lf.lfCharSet = DEFAULT_CHARSET;
    lf.lfQuality = CLEARTYPE_QUALITY;
    wcscpy_s(lf.lfFaceName, L"Segoe UI Semibold");
    editFont_ = CreateFontIndirectW(&lf);

    HDC dc = GetDC(hwnd_);
    HGDIOBJ old = SelectObject(dc, editFont_);
    TEXTMETRICW tm{};
    GetTextMetricsW(dc, &tm);
    SelectObject(dc, old);
    ReleaseDC(hwnd_, dc);
    editTextH_ = tm.tmHeight;

    SendMessageW(edit_, WM_SETFONT, reinterpret_cast<WPARAM>(editFont_), FALSE);
    if (previous) DeleteObject(previous);
}

void RackPanel::PositionEdit() {
    if (!edit_) return;
    const RECT r = EditFieldRect();
    SetWindowPos(edit_, HWND_TOPMOST, pos_.x + r.left + S(8),
                 pos_.y + (r.top + r.bottom - editTextH_) / 2,
                 r.right - r.left - S(16), editTextH_, SWP_NOACTIVATE);
}

void RackPanel::EndRename(bool commit) {
    if (!edit_) return;
    wchar_t text[256] = {};
    GetWindowTextW(edit_, text, _countof(text));
    const HWND edit = edit_;
    edit_ = nullptr; // antes de destruirla: perderá el foco y volvería a entrar aquí
    DestroyWindow(edit);

    if (!editPath_.empty()) {
        const std::wstring path = std::move(editPath_);
        editPath_.clear();
        if (IsVisible()) Render();
        if (commit) RenameItem(path, text);
        return;
    }

    std::wstring name = text;
    bool ok = true;
    if (commit && name != sectorName_ && onRename) {
        ok = onRename(*this, name);
        if (ok) {
            // Lo que se puede deshacer o sigue moviéndose también estaba en esa carpeta.
            const std::wstring from = Config::RackFolder(sector_, sectorName_.c_str(), false);
            const std::wstring to   = Config::RackFolder(sector_, name.c_str(), false);
            for (auto& removed : undo_)     ReplaceFolder(removed.path, from, to);
            for (auto& path : pendingMoves_) ReplaceFolder(path, from, to);
            sectorName_ = name;
            items_.clear(); // la carpeta ha cambiado de nombre y, con ella, las rutas
            LoadItems();
        }
    }
    if (IsVisible()) Render();
    if (!ok) {
        MessageBoxW(hwnd_, L"No se ha podido cambiar el nombre del rack.\n\n"
                           L"Puede que alguno de sus archivos esté abierto o que ya exista "
                           L"una carpeta con ese nombre.",
                    L"Rack", MB_OK | MB_ICONWARNING);
    }
}

void RackPanel::RenameItem(const std::wstring& path, const std::wstring& name) {
    if (name.empty() || name == ShellMenu::EditableName(path)) return;
    std::wstring newPath;
    addingItem_ = true; // los avisos de Windows no deben cerrar el panel
    const bool ok = ShellMenu::Rename(hwnd_, path, name, newPath);
    addingItem_ = false;
    const int index = FindItem(path);
    if (!ok || index < 0) return;
    if (IsStored(newPath)) knownFiles_.push_back(PathFindFileNameW(newPath.c_str()));
    items_[static_cast<size_t>(index)] = MakeItem(newPath);
    SaveItems();
    if (IsVisible()) Render();
}

LRESULT CALLBACK RackPanel::EditProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
                                      UINT_PTR id, DWORD_PTR ref) {
    auto* self = reinterpret_cast<RackPanel*>(ref);
    // Se termina con un mensaje diferido para no destruir el EDIT desde su propio código.
    auto end = [&](bool commit) {
        PostMessageW(self->hwnd_, kMsgEndRename, reinterpret_cast<WPARAM>(hwnd), commit);
    };
    switch (msg) {
    case WM_KEYDOWN:
        if (wp == VK_RETURN) { end(true);  return 0; }
        if (wp == VK_ESCAPE) { end(false); return 0; }
        break;
    case WM_CHAR:
        if (wp == VK_RETURN || wp == VK_ESCAPE) return 0; // evita el pitido
        break;
    case WM_KILLFOCUS:
        end(true);
        break;
    case WM_NCDESTROY:
        RemoveWindowSubclass(hwnd, &RackPanel::EditProc, id);
        break;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------------------
// IDropTarget
// ---------------------------------------------------------------------------

HRESULT RackPanel::QueryInterface(REFIID riid, void** ppv) {
    if (riid == IID_IUnknown || riid == IID_IDropTarget) {
        *ppv = static_cast<IDropTarget*>(this);
        AddRef();
        return S_OK;
    }
    *ppv = nullptr;
    return E_NOINTERFACE;
}

bool RackPanel::HasFiles(IDataObject* pDataObj) {
    FORMATETC fmt = {CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    return SUCCEEDED(pDataObj->QueryGetData(&fmt));
}

DWORD RackPanel::EffectFor(IDataObject* pDataObj) const {
    if (dragSource_ == this || !HasFiles(pDataObj)) return DROPEFFECT_NONE;
    // Referencia de otro rack: no se toca el archivo.
    if (dragSource_ && !dragSource_->dragStored_) return DROPEFFECT_LINK;
    return DROPEFFECT_MOVE;
}

HRESULT RackPanel::DragEnter(IDataObject* pDataObj, DWORD, POINTL, DWORD* pdwEffect) {
    dropEffect_ = EffectFor(pDataObj);
    dropActive_ = dropEffect_ != DROPEFFECT_NONE;
    *pdwEffect  = dropEffect_;
    if (dropActive_) Render();
    return S_OK;
}

HRESULT RackPanel::DragOver(DWORD, POINTL, DWORD* pdwEffect) {
    *pdwEffect = dropEffect_;
    return S_OK;
}

HRESULT RackPanel::DragLeave() {
    if (dropActive_) {
        dropActive_ = false;
        Render();
    }
    return S_OK;
}

HRESULT RackPanel::Drop(IDataObject* pDataObj, DWORD, POINTL, DWORD* pdwEffect) {
    *pdwEffect  = DROPEFFECT_NONE;
    dropActive_ = false;
    Render();
    if (dropEffect_ == DROPEFFECT_NONE) return S_OK;

    FORMATETC fmt = {CF_HDROP, nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
    STGMEDIUM stg{};
    if (FAILED(pDataObj->GetData(&fmt, &stg))) return S_OK;

    HDROP hdrop = static_cast<HDROP>(GlobalLock(stg.hGlobal));
    if (hdrop) {
        const std::wstring destFolder = Config::RackFolder(sector_, sectorName_.c_str());
        const UINT count = DragQueryFileW(hdrop, 0xFFFFFFFF, nullptr, 0);
        for (UINT i = 0; i < count; ++i) {
            const UINT len = DragQueryFileW(hdrop, i, nullptr, 0);
            std::wstring src(len + 1, L'\0');
            DragQueryFileW(hdrop, i, src.data(), len + 1);
            src.resize(len);

            if (dropEffect_ == DROPEFFECT_LINK) {
                AddPath(src);
                dragSource_->dragTransferred_ = true;
                continue;
            }

            // Destino con el mismo nombre, sin sobrescribir nunca lo que ya hubiera.
            const size_t sep  = src.find_last_of(L"\\/");
            const std::wstring name = (sep == std::wstring::npos) ? src : src.substr(sep + 1);
            // Ya está en la carpeta del rack (p. ej., se había quitado del panel): solo se añade.
            if (sep != std::wstring::npos &&
                CompareStringOrdinal(src.c_str(), static_cast<int>(sep + 1), destFolder.c_str(), -1,
                                     TRUE) == CSTR_EQUAL) {
                AddPath(src);
                continue;
            }
            std::wstring dest = destFolder + name;
            const size_t dot  = name.find_last_of(L'.');
            const bool   isDir = (GetFileAttributesW(src.c_str()) & FILE_ATTRIBUTE_DIRECTORY) != 0;
            const size_t stem = (isDir || dot == std::wstring::npos || dot == 0) ? name.size() : dot;
            for (int n = 2; PathExists(dest); ++n)
                dest = destFolder + name.substr(0, stem) + L" (" + std::to_wstring(n) + L")" +
                       name.substr(stem);

            // Mover usando el shell (gestiona carpetas, unidades cruzadas, etc.)
            const std::wstring srcBuf = src  + L'\0';
            const std::wstring dstBuf = dest + L'\0';
            SHFILEOPSTRUCTW op{};
            op.hwnd   = hwnd_;
            op.wFunc  = FO_MOVE;
            op.pFrom  = srcBuf.c_str();
            op.pTo    = dstBuf.c_str();
            op.fFlags = FOF_NOCONFIRMATION | FOF_NOERRORUI; // con progreso si tarda

            addingItem_ = true; // la ventana de progreso no debe cerrar el panel
            const int error = SHFileOperationW(&op);
            addingItem_ = false;
            // Una carpeta puede haberse movido solo en parte: lo que haya llegado se muestra.
            if (PathExists(dest)) AddPath(dest);
            if (op.fAnyOperationsAborted || error == ERROR_CANCELLED || error == kShellCancelled)
                break; // cancelado por el usuario
            if (error != 0) notMoved_.push_back(src);
        }
        if (!notMoved_.empty()) {
            notMovedFromRack_ = dragSource_ != nullptr;
            PostMessageW(hwnd_, kMsgNotMoved, 0, 0);
        }
        GlobalUnlock(stg.hGlobal);
    }
    ReleaseStgMedium(&stg);
    // Los archivos ya los ha movido Rack. Si se respondiera "mover", el origen podría borrar
    // los que no se hayan movido.
    if (dropEffect_ == DROPEFFECT_LINK) *pdwEffect = DROPEFFECT_LINK;
    return S_OK;
}

void RackPanel::ReportNotMoved() {
    const std::vector<std::wstring> paths = std::move(notMoved_);
    notMoved_.clear();
    if (paths.empty()) return;

    constexpr size_t kMaxListed = 8;
    std::wstring text = L"No se ha podido mover a este rack:\n";
    for (size_t i = 0; i < paths.size() && i < kMaxListed; ++i)
        text += std::wstring(L"\n  •  ") + PathFindFileNameW(paths[i].c_str());
    if (paths.size() > kMaxListed)
        text += L"\n  …y " + std::to_wstring(paths.size() - kMaxListed) + L" más";
    text += L"\n\nPuede que esté abierto en otro programa o que no tengas permiso para moverlo. "
            L"Sigue en su ubicación original.";
    // Si viene de otro rack ya está en él: no tiene sentido ofrecer una referencia.
    if (!notMovedFromRack_)
        text += L"\n\n¿Quieres añadirlo al rack sin moverlo?";

    addingItem_ = true;
    const int answer = MessageBoxW(hwnd_, text.c_str(), L"Rack", MB_ICONWARNING | MB_SETFOREGROUND |
                                   (notMovedFromRack_ ? MB_OK : MB_YESNO));
    addingItem_ = false;
    if (answer == IDYES)
        for (const auto& path : paths) AddPath(path);
}

// ---------------------------------------------------------------------------
// Dibujo
// ---------------------------------------------------------------------------

// Ventana por capas: se compone con alfa por píxel (esquinas y sombra suaves).
void RackPanel::Render() {
    if (!hwnd_ || size_.cx <= 0 || size_.cy <= 0) return;

    const BITMAPINFO bmi = DibInfo(size_.cx, size_.cy);
    HDC screenDc = GetDC(nullptr);
    HDC memDc    = CreateCompatibleDC(screenDc);
    void* bits   = nullptr;
    HBITMAP dib  = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);

    if (memDc && dib && bits) {
        HGDIOBJ old = SelectObject(memDc, dib);
        {
            Gdiplus::Bitmap canvas(size_.cx, size_.cy, size_.cx * 4,
                                   PixelFormat32bppPARGB, static_cast<BYTE*>(bits));
            Gdiplus::Graphics g(&canvas);
            Theme::Prepare(g);
            Paint(g);
        }
        POINT src{0, 0};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(hwnd_, screenDc, &pos_, &size_, memDc, &src,
                            0, &blend, ULW_ALPHA);
        SelectObject(memDc, old);
    }
    if (dib)   DeleteObject(dib);
    if (memDc) DeleteDC(memDc);
    ReleaseDC(nullptr, screenDc);
}

void RackPanel::Paint(Gdiplus::Graphics& g) {
    using namespace Gdiplus;
    const float    scale  = static_cast<float>(dpi_) / 96.f;
    const int      shadow = S(kShadowDip);
    const float    radius = Theme::kRadiusPanel * scale;
    const COLORREF accent = Theme::ReadableOnDark(accentColor_);
    const RectF    body(static_cast<float>(shadow), static_cast<float>(shadow),
                        static_cast<float>(size_.cx - 2 * shadow),
                        static_cast<float>(size_.cy - 2 * shadow));

    // Sombra: capas concéntricas muy transparentes que se acumulan hacia dentro.
    const BYTE layerAlpha = static_cast<BYTE>(max(1, 70 / shadow));
    for (int i = shadow - 1; i > 0; --i) {
        const float grow = static_cast<float>(i);
        RectF r = body;
        r.Inflate(grow, grow);
        Theme::FillRound(g, r, radius + grow, Color(layerAlpha, 0, 0, 0));
    }

    Theme::FillRound(g, body, radius, Theme::Argb(Theme::kBg));
    if (dropActive_) {
        Theme::FillRound(g, body, radius, Theme::Argb(accent, 28));
        Theme::StrokeRound(g, body, radius, Theme::Argb(accent), 2.f * scale);
    } else {
        Theme::StrokeRound(g, body, radius, Theme::Argb(Theme::kBorder), scale);
    }

    // --- Cabecera: punto de color, nombre, número de elementos y cerrar ---
    const FontFamily titleFamily(L"Segoe UI Semibold");
    const FontFamily textFamily(L"Segoe UI");
    const Font titleFont(&titleFamily, 14.f * scale, FontStyleRegular, UnitPixel);
    const Font smallFont(&textFamily, 12.f * scale, FontStyleRegular, UnitPixel);
    const SolidBrush text(Theme::Argb(Theme::kText));
    const SolidBrush muted(Theme::Argb(Theme::kTextMuted));

    const float headH = static_cast<float>(S(kHeadDip));
    const float dot   = 12.f * scale;
    const RectF dotRc(body.X + 18.f * scale, body.Y + (headH - dot) * 0.5f, dot, dot);
    const SolidBrush dotBrush(Theme::Argb(accentColor_));
    const Pen dotRing(Color(90, 255, 255, 255), scale);
    g.FillEllipse(&dotBrush, dotRc);
    g.DrawEllipse(&dotRing, dotRc);

    StringFormat line(StringFormatFlagsNoWrap);
    line.SetLineAlignment(StringAlignmentCenter);
    line.SetTrimming(StringTrimmingEllipsisCharacter);

    const RectF close  = ToRectF(CloseRect());
    auto drawField = [&] {
        const RectF field = ToRectF(EditFieldRect());
        Theme::FillRound(g, field, Theme::kRadius * scale, Theme::Argb(Theme::kSurface));
        Theme::StrokeRound(g, field, Theme::kRadius * scale, Theme::Argb(Theme::kText), 1.5f * scale);
    };
    if (edit_ && editPath_.empty()) {
        drawField();
    } else {
        const RectF title  = ToRectF(TitleRect());
        const bool  hot    = hover_ == kHitTitle;
        const float pencil = 20.f * scale; // hueco reservado para el lápiz
        if (hot) Theme::FillRound(g, title, Theme::kRadius * scale, Theme::Argb(Theme::kSurfaceHi));

        const std::wstring name = DisplayName();
        const RectF nameRc(title.X + 4.f * scale, title.Y,
                           title.Width - 4.f * scale - pencil, title.Height);
        RectF measured;
        g.MeasureString(name.c_str(), -1, &titleFont, PointF(0.f, 0.f), &measured);
        titleCut_ = measured.Width > nameRc.Width;
        g.DrawString(name.c_str(), -1, &titleFont, nameRc, &line, &text);

        const FontFamily iconFamily(L"Segoe MDL2 Assets");
        const Font iconFont(&iconFamily, 11.f * scale, FontStyleRegular, UnitPixel);
        g.DrawString(L"\xE70F", -1, &iconFont,
                     RectF(nameRc.X + min(measured.Width, nameRc.Width), title.Y,
                           pencil, title.Height), &line, hot ? &text : &muted);

        if (!undo_.empty()) {
            const RectF undo = ToRectF(UndoRect());
            Theme::FillRound(g, undo, Theme::kRadius * scale,
                             Theme::Argb(hover_ == kHitUndo ? Theme::kSurfaceHi : Theme::kSurface));
            line.SetAlignment(StringAlignmentCenter);
            g.DrawString(L"Deshacer", -1, &smallFont, undo, &line, &text);
        } else if (!items_.empty()) {
            wchar_t buf[32];
            wsprintfW(buf, items_.size() == 1 ? L"%d elemento" : L"%d elementos",
                      static_cast<int>(items_.size()));
            line.SetAlignment(StringAlignmentFar);
            const float countX = title.GetRight();
            g.DrawString(buf, -1, &smallFont,
                         RectF(countX, body.Y, close.X - 4.f * scale - countX, headH), &line, &muted);
        }
    }

    const bool closeHover = hover_ == kHitClose;
    if (closeHover) Theme::FillRound(g, close, Theme::kRadius * scale, Theme::Argb(Theme::kSurfaceHi));
    Pen cross(Theme::Argb(closeHover ? Theme::kText : Theme::kTextMuted), 1.5f * scale);
    cross.SetStartCap(LineCapRound);
    cross.SetEndCap(LineCapRound);
    const float cx = close.X + close.Width * 0.5f, cy = close.Y + close.Height * 0.5f;
    const float arm = 4.f * scale;
    g.DrawLine(&cross, cx - arm, cy - arm, cx + arm, cy + arm);
    g.DrawLine(&cross, cx - arm, cy + arm, cx + arm, cy - arm);

    // --- Cuadrícula ---
    const RECT  gridRc = GridRect();
    const RectF grid   = ToRectF(gridRc);
    g.SetClip(grid);
    const int total = static_cast<int>(items_.size()) + 1;
    for (int i = 0; i < total; ++i) {
        const RECT cell = CellRect(i);
        if (cell.bottom > gridRc.top && cell.top < gridRc.bottom) DrawCell(g, i);
    }
    if (edit_ && !editPath_.empty()) drawField();
    g.ResetClip();

    if (items_.empty() && !dropActive_) {
        StringFormat hint;
        hint.SetLineAlignment(StringAlignmentCenter);
        const float x = static_cast<float>(CellRect(0).right) + 12.f * scale;
        g.DrawString(L"Arrastra aquí archivos o carpetas para moverlos a este rack.\n"
                     L"Con Añadir se quedan donde están.", -1, &smallFont,
                     RectF(x, grid.Y, grid.GetRight() - x, grid.Height), &hint, &muted);
    }

    if (dropActive_) {
        // Qué va a pasar al soltar: no es evidente que el archivo cambie de carpeta.
        const wchar_t* message = dropEffect_ == DROPEFFECT_LINK
            ? L"Suelta para pasarlo a este rack" : L"Suelta para mover los archivos a este rack";
        const SolidBrush veil(Theme::Argb(Theme::kBg, 200)); // atenúa los elementos
        g.FillRectangle(&veil, grid);
        const float h = 34.f * scale;
        const RectF banner(grid.X + 8.f * scale, grid.Y + (grid.Height - h) * 0.5f,
                           grid.Width - 16.f * scale, h);
        Theme::FillRound(g, banner, Theme::kRadius * scale, Theme::Argb(Theme::kBg));
        Theme::StrokeRound(g, banner, Theme::kRadius * scale, Theme::Argb(accent), 1.5f * scale);
        StringFormat center;
        center.SetAlignment(StringAlignmentCenter);
        center.SetLineAlignment(StringAlignmentCenter);
        g.DrawString(message, -1, &smallFont, banner, &center, &text);
    }

    // --- Barra de desplazamiento ---
    if (const int maxScroll = MaxScroll(); maxScroll > 0) {
        const float w      = 3.f * scale;
        const float thumbH = grid.Height * rows_ / TotalRows();
        const float y      = grid.Y + (grid.Height - thumbH) * scrollY_ / maxScroll;
        Theme::FillRound(g, RectF(body.GetRight() - 7.f * scale, y, w, thumbH),
                         w * 0.5f, Color(110, 255, 255, 255));
    }
}

void RackPanel::DrawCell(Gdiplus::Graphics& g, int index) {
    using namespace Gdiplus;
    const float    scale   = static_cast<float>(dpi_) / 96.f;
    const bool     isAdd   = index == static_cast<int>(items_.size());
    const bool     hovered = hover_ == index;
    const COLORREF accent  = Theme::ReadableOnDark(accentColor_);

    const RECT  cellRc = CellRect(index);
    const RectF cell   = ToRectF(cellRc);
    if (hovered) {
        RectF tile = cell;
        tile.Inflate(-2.f * scale, -2.f * scale);
        Theme::FillRound(g, tile, Theme::kRadius * scale, Theme::Argb(Theme::kSurfaceHi));
    }
    if (focusItem_ == index && GetFocus() == hwnd_) {
        RectF tile = cell;
        tile.Inflate(-2.f * scale, -2.f * scale);
        Theme::StrokeRound(g, tile, Theme::kRadius * scale, Theme::Argb(Theme::kText), 1.5f * scale);
    }
    const bool missing = !isAdd && items_[static_cast<size_t>(index)].missing;

    const int   iconPx = S(kIconDip);
    const Rect  icon(cellRc.left + (S(kCellWDip) - iconPx) / 2, cellRc.top + S(9), iconPx, iconPx);
    const RectF iconF(static_cast<float>(icon.X), static_cast<float>(icon.Y),
                      static_cast<float>(iconPx), static_cast<float>(iconPx));

    if (isAdd) {
        const Pen plus(Theme::Argb(accent), 2.f * scale);
        const float cx = iconF.X + iconF.Width * 0.5f, cy = iconF.Y + iconF.Height * 0.5f;
        const float arm = 9.f * scale;
        g.DrawLine(&plus, cx - arm, cy, cx + arm, cy);
        g.DrawLine(&plus, cx, cy - arm, cx, cy + arm);
    } else if (Bitmap* bmp = items_[static_cast<size_t>(index)].icon.get()) {
        g.DrawImage(bmp, icon);
    } else {
        Theme::FillRound(g, iconF, Theme::kRadius * scale, Theme::Argb(Theme::kSurface));
        Theme::StrokeRound(g, iconF, Theme::kRadius * scale, Theme::Argb(Theme::kTextMuted, 130),
                           1.25f * scale, true);
        if (missing) {
            const FontFamily iconFamily(L"Segoe MDL2 Assets");
            const Font glyph(&iconFamily, 18.f * scale, FontStyleRegular, UnitPixel);
            const SolidBrush muted(Theme::Argb(Theme::kTextMuted));
            StringFormat center;
            center.SetAlignment(StringAlignmentCenter);
            center.SetLineAlignment(StringAlignmentCenter);
            g.DrawString(L"\xE7BA", -1, &glyph, iconF, &center, &muted); // advertencia
        }
    }

    // Etiqueta: hasta dos líneas
    const FontFamily family(L"Segoe UI");
    const Font font(&family, 11.5f * scale, FontStyleRegular, UnitPixel);
    const SolidBrush brush(Theme::Argb(missing || (isAdd && !hovered) ? Theme::kTextMuted : Theme::kText));
    StringFormat fmt(StringFormatFlagsLineLimit);
    fmt.SetAlignment(StringAlignmentCenter);
    fmt.SetTrimming(StringTrimmingEllipsisCharacter);
    const float top = iconF.GetBottom() + 4.f * scale;
    const RectF label(cell.X + 3.f * scale, top, cell.Width - 6.f * scale,
                      cell.GetBottom() - 2.f * scale - top);
    g.DrawString(isAdd ? L"Añadir" : items_[static_cast<size_t>(index)].name.c_str(),
                 -1, &font, label, &fmt, &brush);
    if (!isAdd) {
        Item& item = items_[static_cast<size_t>(index)];
        RectF used;
        int fitted = 0, lines = 0;
        g.MeasureString(item.name.c_str(), -1, &font, label, &fmt, &used, &fitted, &lines);
        item.cut = fitted < static_cast<int>(item.name.size());
    }
}

// ---------------------------------------------------------------------------
// Hit test y ratón
// ---------------------------------------------------------------------------

int RackPanel::HitTest(POINT pt) const {
    const RECT close = CloseRect();
    if (PtInRect(&close, pt)) return kHitClose;
    const RECT undo = UndoRect();
    if (!undo_.empty() && !edit_ && PtInRect(&undo, pt)) return kHitUndo;
    const RECT title = TitleRect();
    if (!edit_ && PtInRect(&title, pt)) return kHitTitle;
    const RECT grid = GridRect();
    if (!PtInRect(&grid, pt)) return kHitNone;

    const int total = static_cast<int>(items_.size()) + 1;
    for (int i = 0; i < total; ++i) {
        const RECT cr = CellRect(i);
        if (PtInRect(&cr, pt)) return i;
    }
    return kHitNone;
}

void RackPanel::SetHover(int hit) {
    if (hit == hover_) return;
    hover_ = hit;
    Render();
    if (hit == kHitTitle && titleCut_) {
        RECT anchor = TitleRect();
        OffsetRect(&anchor, pos_.x, pos_.y);
        tip_.Show(DisplayName().c_str(), anchor, dpi_, accentColor_);
    } else {
        ShowItemTip(hit);
    }
}

// Nombre completo de un elemento, solo si en su celda no se ve todo.
void RackPanel::ShowItemTip(int index) {
    tip_.Hide();
    if (edit_ || index < 0 || index >= static_cast<int>(items_.size())) return;
    const Item& item = items_[static_cast<size_t>(index)];
    if (!item.cut && !item.missing) return;
    RECT anchor = CellRect(index);
    OffsetRect(&anchor, pos_.x, pos_.y);
    tip_.Show((item.missing ? item.name + L" (no se encuentra)" : item.name).c_str(),
              anchor, dpi_, accentColor_);
}

// ---------------------------------------------------------------------------
// Teclado
// ---------------------------------------------------------------------------

void RackPanel::FocusKeyboard() {
    FocusItem(max(0, focusItem_)); // antes de recibir el foco: es lo primero que se lee
    SetForegroundWindow(hwnd_);
    SetFocus(hwnd_);
}

// Dice al lector de pantalla qué elemento está elegido.
void RackPanel::AnnounceFocus() const {
    const int count = static_cast<int>(items_.size());
    if (focusItem_ < 0 || focusItem_ > count) return;
    std::wstring text = L"Añadir";
    if (focusItem_ < count) {
        const Item& item = items_[static_cast<size_t>(focusItem_)];
        text = item.name + (item.missing ? L", no se encuentra" : L"");
    }
    text += L", " + std::to_wstring(focusItem_ + 1) + L" de " + std::to_wstring(count + 1) +
            L", " + DisplayName();
    Access::Announce(hwnd_, text);
}

void RackPanel::FocusItem(int index) {
    focusItem_ = max(0, min(index, static_cast<int>(items_.size()))); // el último es "Añadir"
    const int row = focusItem_ / kCols, first = scrollY_ / S(kCellHDip);
    if (row < first)               scrollY_ = row * S(kCellHDip);
    else if (row >= first + rows_) scrollY_ = (row - rows_ + 1) * S(kCellHDip);
    Render();
    ShowItemTip(focusItem_);
    AnnounceFocus();
}

bool RackPanel::OnKeyDown(WPARAM key) {
    const bool ctrl   = GetKeyState(VK_CONTROL) < 0;
    const int  count  = static_cast<int>(items_.size());
    const bool onItem = focusItem_ >= 0 && focusItem_ < count;
    auto move = [&](int delta) {
        const int to = focusItem_ < 0 ? 0 : focusItem_ + delta;
        if (to >= 0 && to <= count) FocusItem(to);
    };
    switch (key) {
    case VK_LEFT:  move(-1);      return true;
    case VK_RIGHT: move(+1);      return true;
    case VK_UP:    move(-kCols);  return true;
    case VK_DOWN:  move(+kCols);  return true;
    case VK_HOME:  FocusItem(0);     return true;
    case VK_END:   FocusItem(count); return true;
    case VK_RETURN: case VK_SPACE:
        if (onItem) {
            Launch(focusItem_);
        } else if (focusItem_ == count) {
            const RECT cell = CellRect(focusItem_);
            ShowAddMenu({(cell.left + cell.right) / 2, (cell.top + cell.bottom) / 2});
        }
        return true;
    case VK_DELETE: // solo lo quita del rack: el archivo no se borra
        if (onItem) RemoveWithUndo(focusItem_);
        return true;
    case VK_F2:
        if (onItem) {
            const std::wstring path = items_[static_cast<size_t>(focusItem_)].path;
            BeginItemRename(path);
        }
        return true;
    case VK_ESCAPE:
        Hide();
        if (onKeyboardClose) onKeyboardClose();
        return true;
    case 'Z': if (ctrl) Undo();       return ctrl;
    case 'V': if (ctrl) PasteFiles(); return ctrl;
    }
    return false;
}

void RackPanel::OnMouseMove(POINT pt) {
    if (pressedItem_ >= 0) {
        if (std::abs(pt.x - pressPt_.x) > GetSystemMetricsForDpi(SM_CXDRAG, dpi_) ||
            std::abs(pt.y - pressPt_.y) > GetSystemMetricsForDpi(SM_CYDRAG, dpi_)) {
            StartDrag(pressedItem_);
            return;
        }
    }

    if (!tracking_) {
        TRACKMOUSEEVENT tme{};
        tme.cbSize    = sizeof(tme);
        tme.dwFlags   = TME_LEAVE;
        tme.hwndTrack = hwnd_;
        TrackMouseEvent(&tme);
        tracking_ = true;
    }
    SetHover(HitTest(pt));
}

void RackPanel::OnMouseWheel(int delta) {
    if (edit_ && !editPath_.empty()) return; // el campo va fijado a su elemento
    wheelAcc_ += delta;
    const int steps = wheelAcc_ / WHEEL_DELTA;
    if (steps == 0) return;
    wheelAcc_ -= steps * WHEEL_DELTA;

    const int target = min(MaxScroll(), max(0, scrollY_ - steps * S(kCellHDip)));
    if (target == scrollY_) return;
    scrollY_ = target;
    POINT pt{};
    GetCursorPos(&pt);
    ScreenToClient(hwnd_, &pt);
    hover_ = HitTest(pt);
    Render();
}

void RackPanel::OnLButtonDown(POINT pt) {
    const int hit = HitTest(pt);
    if (hit == kHitClose) { Hide(); return; }
    if (hit == kHitTitle) { BeginRename(); return; }
    if (hit == kHitUndo)  { Undo(); return; }
    if (hit < 0) return;

    if (hit == static_cast<int>(items_.size())) {
        ShowAddMenu(pt);
    } else {
        // Un clic no abre nada: puede ser el inicio de un arrastre o de un doble clic.
        pressedItem_ = hit;
        pressPt_     = pt;
        SetCapture(hwnd_);
    }
}

// Botón "Añadir": menú para elegir archivo o carpeta.
void RackPanel::ShowAddMenu(POINT pt) {
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, 1, L"Añadir archivo…");
    AppendMenuW(menu, MF_STRING, 2, L"Añadir carpeta…");
    ClientToScreen(hwnd_, &pt);
    SetForegroundWindow(hwnd_);
    const UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_LEFTBUTTON,
                                    pt.x, pt.y, 0, hwnd_, nullptr);
    DestroyMenu(menu);
    PostMessageW(hwnd_, WM_NULL, 0, 0);

    std::wstring chosen;
    addingItem_ = true;
    if      (cmd == 1 && PickPath(false, chosen)) AddPath(chosen);
    else if (cmd == 2 && PickPath(true,  chosen)) AddPath(chosen);
    addingItem_ = false;
}

// Copia o mueve a la carpeta del rack los archivos del portapapeles.
void RackPanel::PasteFiles() {
    if (!ShellMenu::CanPaste()) return;
    std::wstring folder = Config::RackFolder(sector_, sectorName_.c_str());
    folder.pop_back(); // sin la barra final
    if (newFileChecks_ == 0) knownFiles_ = FolderFiles();
    ShellMenu::Paste(hwnd_, folder);
    WatchNewFiles();
}

void RackPanel::OnLButtonDblClk(POINT pt) {
    const int hit = HitTest(pt);
    if (hit >= 0 && hit < static_cast<int>(items_.size()))
        Launch(hit);
    else
        OnLButtonDown(pt); // "Añadir" y cerrar responden a cada clic
}

// Menú del Explorador: sobre un elemento, el de ese archivo; en el resto del panel,
// el del fondo de la carpeta del rack.
void RackPanel::OnRButtonUp(POINT pt) {
    const int hit = HitTest(pt);
    if (hit == kHitClose) return;
    const bool onItem = hit >= 0 && hit < static_cast<int>(items_.size());
    // Con el menú abierto la lista puede cambiar: se recuerda la ruta, no el índice.
    const std::wstring path = onItem ? items_[static_cast<size_t>(hit)].path : L"";
    std::wstring folder = Config::RackFolder(sector_, sectorName_.c_str());
    folder.pop_back(); // sin la barra final

    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    tip_.Hide();
    // Si el archivo ya no existe no hay menú del Explorador, pero se puede quitar.
    ShellMenu shell;
    const bool loaded = (onItem ? shell.LoadItem(hwnd_, path)
                                : shell.LoadBackground(hwnd_, folder)) && shell.AppendTo(menu);

    // Las opciones de Rack se insertan después, para que siempre queden arriba.
    if (loaded) InsertMenuW(menu, 0, MF_BYPOSITION | MF_SEPARATOR, 0, nullptr);
    if (onItem)
        InsertMenuW(menu, 0, MF_BYPOSITION | MF_STRING, kCmdRemove, L"Quitar del rack");
    else
        InsertMenuW(menu, 0, MF_BYPOSITION | MF_STRING |
                                 (ShellMenu::CanPaste() ? MF_ENABLED : MF_GRAYED),
                    kCmdPaste, L"Pegar");

    POINT screen = pt;
    ClientToScreen(hwnd_, &screen);
    SetForegroundWindow(hwnd_);
    shellMenu_ = loaded ? &shell : nullptr;
    const UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON,
                                    screen.x, screen.y, 0, hwnd_, nullptr);
    shellMenu_ = nullptr;
    PostMessageW(hwnd_, WM_NULL, 0, 0);

    if (cmd == kCmdRemove) {
        RemoveWithUndo(FindItem(path));
    } else if (cmd == kCmdPaste) {
        PasteFiles();
    } else if (loaded && shell.Owns(cmd)) {
        const std::wstring verb = shell.Verb(cmd);
        if (onItem && verb == L"rename") {
            BeginItemRename(path);
        } else {
            static constexpr const wchar_t* kReadOnly[] = {
                L"open", L"openas", L"edit", L"print", L"runas", L"runasuser",
                L"properties", L"copy", L"copyaspath"};
            const bool modifies = std::none_of(std::begin(kReadOnly), std::end(kReadOnly),
                                               [&](const wchar_t* v) { return verb == v; });
            const bool removes = verb == L"delete" || verb == L"cut";
            if (modifies && !removes && newFileChecks_ == 0) knownFiles_ = FolderFiles();

            addingItem_ = verb == L"delete"; // su confirmación no debe cerrar el panel
            shell.Invoke(hwnd_, cmd, screen);
            addingItem_ = false;

            if (onItem && (removes || (modifies && IsStored(path)))) WatchMove(path);
            if (modifies && !removes) WatchNewFiles();
        }
    }
    DestroyMenu(menu);
}

// ---------------------------------------------------------------------------
// Acciones
// ---------------------------------------------------------------------------

bool RackPanel::PickPath(bool folder, std::wstring& out) {
    IFileOpenDialog* dlg = nullptr;
    if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr,
                                CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg))))
        return false;

    DWORD opts = 0;
    dlg->GetOptions(&opts);
    opts |= FOS_FORCEFILESYSTEM;
    if (folder) opts |= FOS_PICKFOLDERS;
    dlg->SetOptions(opts);

    bool ok = false;
    if (SUCCEEDED(dlg->Show(hwnd_))) {
        IShellItem* result = nullptr;
        if (SUCCEEDED(dlg->GetResult(&result))) {
            PWSTR path = nullptr;
            if (SUCCEEDED(result->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                out = path;
                CoTaskMemFree(path);
                ok = true;
            }
            result->Release();
        }
    }
    dlg->Release();
    return ok;
}

int RackPanel::FindItem(const std::wstring& path) const {
    for (size_t i = 0; i < items_.size(); ++i)
        if (lstrcmpiW(items_[i].path.c_str(), path.c_str()) == 0) return static_cast<int>(i);
    return -1;
}

void RackPanel::AddPath(const std::wstring& path) {
    if (FindItem(path) >= 0) return;
    items_.push_back(MakeItem(path));
    SaveItems();
    NotifyLayout();
}

void RackPanel::RemoveAt(int index) {
    if (index < 0 || index >= static_cast<int>(items_.size())) return;
    items_.erase(items_.begin() + index);
    hover_ = kHitNone;
    tip_.Hide();
    if (focusItem_ > index) --focusItem_;
    SaveItems();
    NotifyLayout();
    AnnounceFocus();
}

void RackPanel::RemoveWithUndo(int index) {
    if (index < 0 || index >= static_cast<int>(items_.size())) return;
    undo_.push_back({items_[static_cast<size_t>(index)].path, index});
    SetTimer(hwnd_, kUndoTimer, kUndoMs, nullptr);
    RemoveAt(index);
}

void RackPanel::Undo() {
    if (undo_.empty()) return;
    const Removed last = std::move(undo_.back());
    undo_.pop_back();
    if (FindItem(last.path) < 0) {
        const int index = min(last.index, static_cast<int>(items_.size()));
        items_.insert(items_.begin() + index, PendingItem(last.path));
        SaveItems();
        StartLoading();
    }
    hover_ = kHitNone;
    NotifyLayout();
}

void RackPanel::Launch(int index) {
    if (index < 0 || index >= static_cast<int>(items_.size())) return;
    const std::wstring path = items_[static_cast<size_t>(index)].path;
    if (!PathExists(path)) {
        const std::wstring text = L"No se encuentra este elemento:\n" + path +
            L"\n\nPuede que se haya movido, renombrado o borrado, o que su unidad no esté "
            L"conectada.\n\n¿Quieres quitarlo del rack?";
        addingItem_ = true; // el aviso no debe cerrar el panel
        const int answer = MessageBoxW(hwnd_, text.c_str(), L"Rack",
                                       MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING);
        addingItem_ = false;
        if (answer == IDYES) RemoveWithUndo(FindItem(path));
        return;
    }
    // Si no se puede abrir, el propio Windows explica el motivo.
    SHELLEXECUTEINFOW info{};
    info.cbSize = sizeof(info);
    info.lpVerb = L"open";
    info.lpFile = path.c_str();
    info.nShow  = SW_SHOWNORMAL;
    if (ShellExecuteExW(&info)) Hide();
}

// ---------------------------------------------------------------------------
// Arrastrar hacia fuera
// ---------------------------------------------------------------------------

bool RackPanel::IsStored(const std::wstring& path) const {
    const std::wstring folder = Config::RackFolder(sector_, sectorName_.c_str(), false);
    return path.size() > folder.size() &&
           _wcsnicmp(path.c_str(), folder.c_str(), folder.size()) == 0;
}

IDataObject* RackPanel::CreateDragData(const std::wstring& path, DWORD preferredEffect) {
    IShellItem* item = nullptr;
    if (FAILED(SHCreateItemFromParsingName(path.c_str(), nullptr, IID_PPV_ARGS(&item))))
        return nullptr;
    IDataObject* data = nullptr;
    const HRESULT hr = item->BindToHandler(nullptr, BHID_DataObject, IID_PPV_ARGS(&data));
    item->Release();
    if (FAILED(hr)) return nullptr;

    // Sin esto el Explorador copiaría, en vez de mover, al soltar en otra unidad.
    if (HGLOBAL mem = GlobalAlloc(GMEM_MOVEABLE, sizeof(DWORD))) {
        if (auto* value = static_cast<DWORD*>(GlobalLock(mem))) {
            *value = preferredEffect;
            GlobalUnlock(mem);
        }
        FORMATETC fmt = {static_cast<CLIPFORMAT>(RegisterClipboardFormatW(CFSTR_PREFERREDDROPEFFECT)),
                         nullptr, DVASPECT_CONTENT, -1, TYMED_HGLOBAL};
        STGMEDIUM stg{};
        stg.tymed   = TYMED_HGLOBAL;
        stg.hGlobal = mem;
        if (FAILED(data->SetData(&fmt, &stg, TRUE))) GlobalFree(mem);
    }
    return data;
}

void RackPanel::StartDrag(int index) {
    pressedItem_ = kHitNone;
    ReleaseCapture();
    if (index < 0 || index >= static_cast<int>(items_.size())) return;

    const std::wstring path = items_[static_cast<size_t>(index)].path;
    dragStored_      = IsStored(path);
    dragTransferred_ = false;
    IDataObject* data = CreateDragData(path, dragStored_ ? DROPEFFECT_MOVE : DROPEFFECT_LINK);
    if (!data) return; // el archivo ya no existe

    const DWORD allowed = dragStored_ ? (DROPEFFECT_MOVE | DROPEFFECT_COPY)
                                      : (DROPEFFECT_LINK | DROPEFFECT_COPY);
    DWORD effect = DROPEFFECT_NONE;
    dragSource_ = this;
    const HRESULT hr = SHDoDragDrop(hwnd_, data, nullptr, allowed, &effect);
    dragSource_ = nullptr;
    data->Release();

    hover_ = kHitNone;
    Render();
    FinishDrag(path, hr, effect);
}

void RackPanel::FinishDrag(const std::wstring& path, HRESULT result, DWORD effect) {
    if (result != DRAGDROP_S_DROP) return;

    if (dragTransferred_) {
        for (size_t i = 0; i < items_.size(); ++i) {
            if (items_[i].path == path) { RemoveAt(static_cast<int>(i)); break; }
        }
        return;
    }
    if (!dragStored_ || effect == DROPEFFECT_COPY) return;

    // El Explorador no informa con fiabilidad de que ha movido el archivo, y puede
    // seguir moviéndolo después de soltar: el ítem se quita cuando desaparece de aquí.
    WatchMove(path);
}

void RackPanel::WatchMove(const std::wstring& path) {
    pendingMoves_.push_back(path);
    pendingChecks_ = 0;
    SetTimer(hwnd_, kMoveTimer, kMoveTimerMs, nullptr);
    CheckPending();
}

// Nombres de lo que hay en la carpeta del rack, sin ocultos ni temporales (los crean,
// p. ej., Office al editar y los compresores mientras trabajan).
std::vector<std::wstring> RackPanel::FolderFiles() const {
    std::vector<std::wstring> names;
    const std::wstring folder = Config::RackFolder(sector_, sectorName_.c_str(), false);
    WIN32_FIND_DATAW fd{};
    HANDLE find = FindFirstFileW((folder + L"*").c_str(), &fd);
    if (find == INVALID_HANDLE_VALUE) return names;
    do {
        const std::wstring name = fd.cFileName;
        if (name == L"." || name == L".." || name[0] == L'~' ||
            (fd.dwFileAttributes & (FILE_ATTRIBUTE_HIDDEN | FILE_ATTRIBUTE_SYSTEM)) ||
            lstrcmpiW(PathFindExtensionW(name.c_str()), L".tmp") == 0)
            continue;
        names.push_back(name);
    } while (FindNextFileW(find, &fd));
    FindClose(find);
    return names;
}

// Muchas opciones terminan en segundo plano, así que se vigila durante un rato.
// Antes hay que haber guardado en knownFiles_ lo que ya había en la carpeta.
void RackPanel::WatchNewFiles() {
    newFileChecks_ = kMaxNewChecks;
    SetTimer(hwnd_, kMoveTimer, kMoveTimerMs, nullptr);
    CheckPending();
}

void RackPanel::CheckPending() {
    std::vector<std::wstring> moved;
    for (auto it = pendingMoves_.begin(); it != pendingMoves_.end();) {
        if (PathExists(*it)) { ++it; continue; }
        moved.push_back(std::move(*it));
        it = pendingMoves_.erase(it);
    }
    if (++pendingChecks_ > kMaxMoveChecks) pendingMoves_.clear();

    std::vector<std::wstring> added;
    if (newFileChecks_ > 0) {
        --newFileChecks_;
        const std::wstring folder = Config::RackFolder(sector_, sectorName_.c_str(), false);
        for (const auto& name : FolderFiles()) {
            if (std::find(knownFiles_.begin(), knownFiles_.end(), name) != knownFiles_.end())
                continue;
            knownFiles_.push_back(name);
            added.push_back(folder + name);
        }
    }
    if (pendingMoves_.empty() && newFileChecks_ == 0) KillTimer(hwnd_, kMoveTimer);
    if (moved.empty() && added.empty()) return;

    if (!IsVisible()) { // oculto: las rutas en memoria podrían estar anticuadas
        items_.clear();
        LoadItems();
    }
    for (const auto& path : moved) {
        for (int i = static_cast<int>(items_.size()) - 1; i >= 0; --i)
            if (items_[static_cast<size_t>(i)].path == path) RemoveAt(i);
    }
    for (const auto& path : added) AddPath(path);
}

// ---------------------------------------------------------------------------
// Persistencia e iconos
// ---------------------------------------------------------------------------

struct RackPanel::Details {
    std::wstring path;
    std::wstring name;             // vacío si Windows no lo conoce
    HICON        icon     = nullptr;
    int          iconSize = 0;
    bool         missing  = false;

    Details() = default;
    ~Details() { if (icon) DestroyIcon(icon); }
    Details(const Details&) = delete;
    Details& operator=(const Details&) = delete;
};

// Lo comparten el panel y el hilo: dura hasta que lo suelta el último de los dos.
struct RackPanel::LoadJob {
    HWND                      hwnd = nullptr;
    std::vector<std::wstring> paths;
    HANDLE                    done = CreateEventW(nullptr, TRUE, FALSE, nullptr);

    SRWLOCK lock = SRWLOCK_INIT; // protege lo que sigue
    bool    cancelled = false;
    std::vector<std::unique_ptr<Details>> ready;

    LoadJob() = default;
    ~LoadJob() { if (done) CloseHandle(done); }
    LoadJob(const LoadJob&) = delete;
    LoadJob& operator=(const LoadJob&) = delete;
};

std::unique_ptr<RackPanel::Details> RackPanel::FetchDetails(const std::wstring& path) {
    auto details = std::make_unique<Details>();
    details->path = path;
    std::wstring query = path;
    DWORD attrs = 0;
    UINT  flags = SHGFI_DISPLAYNAME | SHGFI_SYSICONINDEX;
    if (IsRemote(path)) {
        // Consultarlo enviaría las credenciales de Windows a ese servidor con solo abrir el
        // rack: basta el icono de su tipo, y se accede a él cuando el usuario lo usa.
        query = PathFindFileNameW(path.c_str());
        attrs = *PathFindExtensionW(query.c_str()) ? FILE_ATTRIBUTE_NORMAL : FILE_ATTRIBUTE_DIRECTORY;
        flags |= SHGFI_USEFILEATTRIBUTES;
    } else {
        details->missing = !PathExists(path);
    }
    SHFILEINFOW sfi{};
    if (SHGetFileInfoW(query.c_str(), attrs, &sfi, sizeof(sfi), flags)) {
        details->name = sfi.szDisplayName;
        details->icon = LoadSystemIcon(sfi.iIcon, details->iconSize);
        if (!IsRemote(path) && !details->missing) {
            if (HICON own = LoadOwnIcon(path, details->iconSize)) {
                if (details->icon) DestroyIcon(details->icon);
                details->icon = own;
            }
        }
    }
    return details;
}

void RackPanel::ApplyDetails(Item& item, const Details& details) {
    item.loading = false;
    item.missing = details.missing;
    if (!details.name.empty()) item.name = details.name;
    if (details.icon) item.icon = IconToBitmap(details.icon, details.iconSize);
}

// Elemento sin consultar el archivo: de momento, con el nombre que hay en la ruta.
RackPanel::Item RackPanel::PendingItem(const std::wstring& path) {
    Item item;
    item.path = path;
    const size_t sep = path.find_last_of(L"\\/");
    item.name = (sep == std::wstring::npos) ? path : path.substr(sep + 1);
    item.loading = true;
    return item;
}

RackPanel::Item RackPanel::MakeItem(const std::wstring& path) {
    Item item = PendingItem(path);
    ApplyDetails(item, *FetchDetails(path));
    return item;
}

unsigned __stdcall RackPanel::LoadThread(void* param) {
    const std::unique_ptr<std::shared_ptr<LoadJob>> holder(
        static_cast<std::shared_ptr<LoadJob>*>(param));
    LoadJob& job = **holder;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    for (const auto& path : job.paths) {
        AcquireSRWLockShared(&job.lock);
        const bool cancelled = job.cancelled;
        ReleaseSRWLockShared(&job.lock);
        if (cancelled) break;

        auto details = FetchDetails(path);
        AcquireSRWLockExclusive(&job.lock);
        if (!job.cancelled) {
            job.ready.push_back(std::move(details));
            PostMessageW(job.hwnd, kMsgLoaded, 0, 0);
        }
        ReleaseSRWLockExclusive(&job.lock);
    }
    if (SUCCEEDED(com)) CoUninitialize();
    SetEvent(job.done);
    return 0;
}

void RackPanel::CancelLoading() {
    if (!loadJob_) return;
    AcquireSRWLockExclusive(&loadJob_->lock);
    loadJob_->cancelled = true;
    ReleaseSRWLockExclusive(&loadJob_->lock);
    loadJob_.reset();
}

void RackPanel::StartLoading() {
    CancelLoading();
    auto job = std::make_shared<LoadJob>();
    job->hwnd = hwnd_;
    for (const auto& item : items_)
        if (item.loading) job->paths.push_back(item.path);
    if (job->paths.empty()) return;
    // Lo de red, al final: así no retrasa a lo demás.
    std::stable_partition(job->paths.begin(), job->paths.end(), [](const std::wstring& path) {
        return !PathIsNetworkPathW(path.c_str());
    });

    loadJob_ = job;
    auto* param = new std::shared_ptr<LoadJob>(job);
    const uintptr_t thread = _beginthreadex(nullptr, 0, &RackPanel::LoadThread, param, 0, nullptr);
    if (thread) CloseHandle(reinterpret_cast<HANDLE>(thread));
    else        LoadThread(param); // sin hilo: se espera, como último recurso
    if (job->done) WaitForSingleObject(job->done, kLoadWaitMs);
    CollectLoaded();
}

void RackPanel::CollectLoaded() {
    if (!loadJob_) return;
    std::vector<std::unique_ptr<Details>> ready;
    AcquireSRWLockExclusive(&loadJob_->lock);
    ready.swap(loadJob_->ready);
    ReleaseSRWLockExclusive(&loadJob_->lock);
    if (ready.empty()) return;
    for (const auto& details : ready) {
        const int index = FindItem(details->path);
        if (index < 0) continue; // se ha quitado mientras tanto
        Item& item = items_[static_cast<size_t>(index)];
        if (item.loading) ApplyDetails(item, *details);
    }
    if (IsVisible()) Render();
}

void RackPanel::LoadItems() {
    for (const auto& p : Config::LoadSector(sector_)) items_.push_back(PendingItem(p));
    StartLoading();
}

void RackPanel::SaveItems() const {
    std::vector<std::wstring> paths;
    paths.reserve(items_.size());
    for (const auto& it : items_) paths.push_back(it.path);
    Config::SaveSector(sector_, paths);
}

// ---------------------------------------------------------------------------
// Procedimiento de ventana
// ---------------------------------------------------------------------------

LRESULT CALLBACK RackPanel::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    RackPanel* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = static_cast<RackPanel*>(cs->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<RackPanel*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    return self ? self->HandleMessage(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT RackPanel::HandleMessage(UINT msg, WPARAM wp, LPARAM lp) {
    if (LRESULT result = 0; shellMenu_ && shellMenu_->HandleMessage(msg, wp, lp, result))
        return result;

    switch (msg) {
    case WM_MOUSEMOVE:
        OnMouseMove({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
        return 0;

    case WM_MOUSELEAVE:
        tracking_ = false;
        SetHover(kHitNone);
        return 0;

    case WM_MOUSEWHEEL:
        OnMouseWheel(GET_WHEEL_DELTA_WPARAM(wp));
        return 0;

    case WM_LBUTTONDOWN:
        OnLButtonDown({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
        return 0;

    case WM_LBUTTONDBLCLK:
        OnLButtonDblClk({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
        return 0;

    case WM_LBUTTONUP:
        if (pressedItem_ >= 0) ReleaseCapture();
        return 0;

    case WM_CAPTURECHANGED:
        pressedItem_ = kHitNone;
        return 0;

    case kMsgLoaded:
        CollectLoaded();
        return 0;

    case kMsgNotMoved:
        ReportNotMoved();
        return 0;

    case kMsgEndRename:
        if (edit_ && reinterpret_cast<HWND>(wp) == edit_) EndRename(lp != 0);
        return 0;

    case WM_CTLCOLOREDIT: {
        HDC hdc = reinterpret_cast<HDC>(wp);
        SetTextColor(hdc, Theme::kText);
        SetBkColor(hdc, Theme::kSurface);
        return reinterpret_cast<LRESULT>(editBr_);
    }

    case WM_TIMER:
        if (wp == kMoveTimer) CheckPending();
        if (wp == kUndoTimer) {
            KillTimer(hwnd_, kUndoTimer);
            undo_.clear();
            if (IsVisible()) Render();
        }
        return 0;

    case WM_KEYDOWN:
        if (OnKeyDown(wp)) return 0;
        break;

    case WM_SETFOCUS:
    case WM_KILLFOCUS:
        if (focusItem_ >= 0 && IsVisible()) Render();
        return 0;

    case WM_CONTEXTMENU:
        // Solo desde el teclado (tecla Menú o Mayús+F10); el ratón usa WM_RBUTTONUP.
        if (lp == -1) {
            const bool onItem = focusItem_ >= 0 && focusItem_ < static_cast<int>(items_.size());
            const RECT r = onItem ? CellRect(focusItem_) : TitleRect();
            OnRButtonUp({(r.left + r.right) / 2, (r.top + r.bottom) / 2});
        }
        return 0;

    case WM_RBUTTONUP:
        OnRButtonUp({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
        return 0;

    case WM_ACTIVATE:
        // Si el foco pasa a otra ventana de Rack (el botón u otro rack), el
        // panel sigue abierto para poder tener varios a la vez.
        if (LOWORD(wp) == WA_INACTIVE && !addingItem_ && dragSource_ != this) {
            const HWND other = reinterpret_cast<HWND>(lp);
            if (!other || GetWindowThreadProcessId(other, nullptr) != GetCurrentThreadId())
                Hide();
        }
        if (LOWORD(wp) != WA_INACTIVE) SetFocus(hwnd_);
        return 0;

    case WM_DESTROY:
        Access::Clear(hwnd_);
        return 0;

    case WM_NCDESTROY:
        SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
        hwnd_ = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}
