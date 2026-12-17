#include "OptionsWindow.h"
#include "Access.h"
#include "Autostart.h"
#include "ButtonWindow.h"
#include "Theme.h"
#include "Uninstall.h"

#include <commdlg.h>
#include <commctrl.h>
#include <dwmapi.h>
#include <algorithm>
#include <cmath>

namespace {

constexpr wchar_t kClass[] = L"Rack.Options";

// Medidas en DIP
constexpr int kWinW    = 480;
constexpr int kMargX   = 24;
constexpr int kInnerW  = kWinW - 2 * kMargX;
constexpr int kLabelH  = 20;

constexpr int kCountLabelY = 16;
constexpr int kTrackY      = 40;  // selectores segmentados de recuento y tamaño
constexpr int kTrackH      = 36;
constexpr int kModeY       = 88;  // selector de posición, con su etiqueta a la izquierda
constexpr int kModeX       = kMargX + 132;
constexpr int kModeW       = kWinW - kMargX - kModeX;
constexpr int kNamesLabelY = 138;
constexpr int kRowsY       = 162;

// Racks en dos columnas: círculo de color + campo de nombre
constexpr int kRowH    = 40;
constexpr int kColGap  = 20;
constexpr int kColW    = (kInnerW - kColGap) / 2;
constexpr int kCol2X   = kMargX + kColW + kColGap;
constexpr int kSwatch  = 34;
constexpr int kFieldX  = kSwatch + 8;
constexpr int kFieldH  = 34;
constexpr int kTrashW  = 30; // botón de papelera, dentro del campo

// Sección inferior (relativa al final de las filas)
constexpr int kPalLabelOff = 10;
constexpr int kPalBtnOff   = 34;
constexpr int kPalBtnH     = 48;
constexpr int kPalGap      = 8;
constexpr int kPalCustomW  = 104; // más ancha: su nombre es el más largo
constexpr int kPalStripH   = 18;
constexpr int kMatteOff    = 6;   // a la derecha de la etiqueta de las paletas
constexpr int kCheckOff    = 98;
constexpr int kCheckW      = 160;
constexpr int kCheckH      = 28;
constexpr int kFooterOff   = 138;
constexpr int kBtnW        = 100;
constexpr int kBtnH        = 36;
constexpr int kBotH        = kFooterOff + kBtnH + 18;

// Paletas de 9 colores. La primera, "Original", es la de Config.
constexpr COLORREF kPalettes[3][9] = {
    // Cálida
    {RGB(160,  54,  44), RGB(222, 144,  66), RGB(120,  66,  48),
     RGB(236, 198, 116), RGB(180,  82,  56), RGB(240, 216, 174),
     RGB(140,  44,  62), RGB(198, 152,  72), RGB(226, 170, 142)},
    // Fría
    {RGB( 44,  84, 124), RGB(118, 176, 172), RGB( 56, 104,  86),
     RGB(176, 196, 208), RGB( 36, 104, 122), RGB(146, 180, 146),
     RGB( 84,  92, 126), RGB(148, 168, 198), RGB( 62, 116, 112)},
    // Oscura: solo negro, grises y blanco, alternando claros y oscuros para que los
    // racks contiguos se distingan con cualquier recuento.
    {RGB( 16,  16,  16), RGB(112, 112, 112), RGB( 68,  68,  68),
     RGB(200, 200, 200), RGB( 92,  92,  92), RGB(160, 160, 160),
     RGB( 48,  48,  48), RGB(236, 236, 236), RGB(132, 132, 132)},
};
constexpr int kPaletteCount  = 5;
constexpr int kCustomPalette = 4;
constexpr const wchar_t* kPaletteNames[kPaletteCount] = {
    L"Original", L"Cálida", L"Fría", L"Oscura", L"Personalizada"
};

constexpr const wchar_t* kSizeNames[3] = {L"Pequeño", L"Mediano", L"Grande"};
constexpr const wchar_t* kModeNames[2] = {L"Fijado al escritorio", L"Superpuesto"};

} // namespace

// ---------------------------------------------------------------------------
// Apertura pública
// ---------------------------------------------------------------------------

HWND OptionsWindow::Open(HINSTANCE instance,
                          ButtonWindow* owner,
                          const Config::RackSettings& current) {
    auto* wnd = new OptionsWindow();
    if (!wnd->Create(instance, owner, current)) {
        delete wnd;
        return nullptr;
    }
    return wnd->hwnd_;
}

// ---------------------------------------------------------------------------
// Creación
// ---------------------------------------------------------------------------

bool OptionsWindow::Create(HINSTANCE instance,
                             ButtonWindow* owner,
                             const Config::RackSettings& current) {
    instance_ = instance;
    owner_    = owner;
    settings_ = current;
    selCount_ = current.count;
    autostart_ = Autostart::IsEnabled();
    hasCustom_ = Config::LoadCustomPalette(custom_);
    if (!hasCustom_ && SelectedPalette() < 0) { // colores elegidos antes de que existiera
        std::copy(settings_.colors, settings_.colors + 9, custom_);
        hasCustom_ = true;
    }

    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = &OptionsWindow::WndProc;
    wc.hInstance     = instance;
    wc.hCursor       = LoadCursorW(nullptr, IDC_ARROW);
    wc.lpszClassName = kClass;
    wc.hIcon   = LoadIconW(instance, MAKEINTRESOURCEW(1));
    wc.hIconSm = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(1), IMAGE_ICON,
                                               GetSystemMetrics(SM_CXSMICON),
                                               GetSystemMetrics(SM_CYSMICON), LR_SHARED));
    RegisterClassExW(&wc); // si ya existe, ignorar error

    fieldBr_ = CreateSolidBrush(Theme::kSurface);

    // Se crea ya en el monitor del botón, para tomar su escalado.
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromWindow(owner ? owner->Handle() : nullptr, MONITOR_DEFAULTTOPRIMARY),
                    &mi);
    const RECT& wa = mi.rcWork;

    const DWORD style = WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN;

    hwnd_ = CreateWindowExW(0, kClass, L"Rack – Opciones",
                            style, wa.left, wa.top, 10, 10,
                            nullptr, nullptr, instance, this);
    if (!hwnd_) return false;
    dpi_ = GetDpiForWindow(hwnd_);
    CreateFonts();

    // Barra de título oscura (Windows 10 20H1+) y del color del fondo (Windows 11).
    // Los atributos que el sistema no conozca se ignoran.
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd_, 20 /*DWMWA_USE_IMMERSIVE_DARK_MODE*/, &dark, sizeof(dark));
    const COLORREF caption = Theme::kBg;
    DwmSetWindowAttribute(hwnd_, 35 /*DWMWA_CAPTION_COLOR*/, &caption, sizeof(caption));

    CreateControls();
    UpdateForCount(selCount_); // fija el tamaño

    // Centrar en el área de trabajo
    RECT wr{};
    GetWindowRect(hwnd_, &wr);
    SetWindowPos(hwnd_, nullptr,
                 (wa.left + wa.right - (wr.right - wr.left)) / 2,
                 (wa.top + wa.bottom - (wr.bottom - wr.top)) / 2,
                 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);

    ShowWindow(hwnd_, SW_SHOW);
    SetForegroundWindow(hwnd_);
    SetFocus(countBtns_[selCount_ - 3]);
    return true;
}

OptionsWindow::~OptionsWindow() {
    if (font_)     DeleteObject(font_);
    if (fontBold_) DeleteObject(fontBold_);
    if (fieldBr_)  DeleteObject(fieldBr_);
}

void OptionsWindow::CreateFonts() {
    if (font_)     DeleteObject(font_);
    if (fontBold_) DeleteObject(fontBold_);
    auto make = [this](const wchar_t* face) {
        LOGFONTW lf{};
        lf.lfHeight  = -S(14);
        lf.lfCharSet = DEFAULT_CHARSET;
        lf.lfQuality = CLEARTYPE_QUALITY;
        wcscpy_s(lf.lfFaceName, face);
        return CreateFontIndirectW(&lf);
    };
    font_     = make(L"Segoe UI");
    fontBold_ = make(L"Segoe UI Semibold");
}

// Todos los botones los dibuja DrawButton, pero son controles BUTTON del tipo que les toca
// (casilla, opción o botón): así el foco, el teclado y los lectores de pantalla funcionan
// como en cualquier otro programa. `group` inicia un grupo para moverse con las flechas.
HWND OptionsWindow::AddButton(int id, const wchar_t* text, DWORD type, bool group) {
    HWND btn = CreateWindowExW(0, L"BUTTON", text,
        WS_CHILD | WS_VISIBLE | WS_TABSTOP | (group ? WS_GROUP : 0) | type,
        0, 0, 1, 1, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
        instance_, nullptr);
    if (btn) SetWindowSubclass(btn, &OptionsWindow::ButtonProc, 1,
                               reinterpret_cast<DWORD_PTR>(this));
    return btn;
}

void OptionsWindow::CreateControls() {
    for (int i = 0; i < 7; ++i)
        countBtns_[i] = AddButton(IDC_COUNT_BASE + i,
                                  (L"Número de racks: " + std::to_wstring(i + 3)).c_str(),
                                  BS_RADIOBUTTON, i == 0);

    for (int i = 0; i < 3; ++i)
        sizeBtns_[i] = AddButton(IDC_SIZE_BASE + i,
                                 (std::wstring(L"Tamaño del círculo: ") + kSizeNames[i]).c_str(),
                                 BS_RADIOBUTTON, i == 0);
    for (int i = 0; i < 2; ++i)
        modeBtns_[i] = AddButton(IDC_MODE_BASE + i,
                                 (std::wstring(L"Posición del botón: ") + kModeNames[i]).c_str(),
                                 BS_RADIOBUTTON, i == 0);

    for (int i = 0; i < 9; ++i) {
        const std::wstring rack = L"Rack " + std::to_wstring(i + 1);
        colorBtns_[i] = AddButton(IDC_COLOR_BASE + i, (L"Color del " + rack).c_str());

        nameEdits_[i] = CreateWindowExW(0, L"EDIT", settings_.names[i],
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_GROUP | ES_AUTOHSCROLL,
            0, 0, 1, 1, hwnd_,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_NAME_BASE + i)),
            instance_, nullptr);
        SendMessageW(nameEdits_[i], EM_LIMITTEXT, _countof(settings_.names[i]) - 1, 0);
        SendMessageW(nameEdits_[i], EM_SETCUEBANNER, TRUE, reinterpret_cast<LPARAM>(rack.c_str()));
        Access::SetName(nameEdits_[i], L"Nombre del " + rack);
        trashBtns_[i] = AddButton(IDC_TRASH_BASE + i, (L"Usar el " + rack + L" como papelera").c_str(),
                                  BS_CHECKBOX);
    }

    matteBtn_ = AddButton(IDC_MATTE, L"Colores mate", BS_CHECKBOX);
    for (int i = 0; i < kPaletteCount; ++i)
        palBtns_[i] = AddButton(IDC_PAL_BASE + i, kPaletteNames[i]);

    numberedBtn_ = AddButton(IDC_NUMBERED, L"Numerar racks", BS_CHECKBOX);
    autostartBtn_ = AddButton(IDC_AUTOSTART, L"Iniciar con Windows", BS_CHECKBOX);

    cancelBtn_ = AddButton(IDC_CANCEL, L"Cancelar");
    applyBtn_  = AddButton(IDC_APPLY, L"Aplicar");
    uninstallBtn_ = AddButton(IDC_UNINSTALL, L"Desinstalar…");
}

std::wstring OptionsWindow::Label(int id) const {
    if (id >= IDC_COUNT_BASE && id < IDC_COUNT_BASE + 7) return std::to_wstring(id - IDC_COUNT_BASE + 3);
    if (id >= IDC_COLOR_BASE && id < IDC_COLOR_BASE + 9) return std::to_wstring(id - IDC_COLOR_BASE + 1);
    if (id >= IDC_SIZE_BASE && id < IDC_SIZE_BASE + 3)   return kSizeNames[id - IDC_SIZE_BASE];
    if (id >= IDC_MODE_BASE && id < IDC_MODE_BASE + 2)   return kModeNames[id - IDC_MODE_BASE];
    if (id >= IDC_TRASH_BASE && id < IDC_TRASH_BASE + 9) return L""; // solo lleva el icono
    if (id >= IDC_PAL_BASE && id < IDC_PAL_BASE + kPaletteCount) return kPaletteNames[id - IDC_PAL_BASE];
    if (id == IDC_MATTE) return L"Mate";
    wchar_t text[32] = {};
    GetWindowTextW(GetDlgItem(hwnd_, id), text, _countof(text));
    return text;
}

// Windows avisa a los lectores de pantalla de cada cambio de BM_SETCHECK. En los grupos de
// opciones también deja el tabulador solo en la elegida, como es habitual.
void OptionsWindow::SyncStates() {
    // Desmarcar se repite siempre: es lo que saca a la opción del recorrido del tabulador.
    auto check = [](HWND btn, bool on) {
        const WPARAM state = on ? BST_CHECKED : BST_UNCHECKED;
        if (static_cast<WPARAM>(SendMessageW(btn, BM_GETCHECK, 0, 0)) != state || !on)
            SendMessageW(btn, BM_SETCHECK, state, 0);
        InvalidateRect(btn, nullptr, FALSE);
    };
    for (int i = 0; i < 7; ++i) check(countBtns_[i], i + 3 == selCount_);
    for (int i = 0; i < 3; ++i) check(sizeBtns_[i], i == settings_.size);
    for (int i = 0; i < 2; ++i) check(modeBtns_[i], (i == 1) == settings_.onTop);
    for (const auto& [btn, on] : {std::pair{numberedBtn_, settings_.numbered},
                                  std::pair{matteBtn_, settings_.matte},
                                  std::pair{autostartBtn_, autostart_}}) {
        SendMessageW(btn, BM_SETCHECK, on ? BST_CHECKED : BST_UNCHECKED, 0);
        InvalidateRect(btn, nullptr, FALSE);
    }
    for (int i = 0; i < 9; ++i) {
        SendMessageW(trashBtns_[i], BM_SETCHECK, i == settings_.trash ? BST_CHECKED : BST_UNCHECKED, 0);
        InvalidateRect(trashBtns_[i], nullptr, FALSE);
    }
    // Las paletas son botones: aplicarlas con solo llegar a ellas cambiaría los colores.
    const int selected = SelectedPalette();
    for (int i = 0; i < kPaletteCount; ++i) {
        std::wstring name = std::wstring(L"Paleta rápida: ") + kPaletteNames[i];
        if (i == selected)     name += L", elegida";
        if (!PaletteColors(i)) name += L", sin crear";
        wchar_t current[64] = {};
        GetWindowTextW(palBtns_[i], current, _countof(current));
        if (name != current) SetWindowTextW(palBtns_[i], name.c_str());
        InvalidateRect(palBtns_[i], nullptr, FALSE);
    }
}

int OptionsWindow::RowsHeight() const {
    return ((selCount_ + 1) / 2) * S(kRowH);
}

RECT OptionsWindow::FieldRect(int sector) const {
    const int left = S(kMargX) + (sector % 2) * S(kColW + kColGap) + S(kFieldX);
    const int top  = S(kRowsY) + (sector / 2) * S(kRowH) + (S(kRowH) - S(kFieldH)) / 2;
    return {left, top, left + S(kColW - kFieldX), top + S(kFieldH)};
}

// Coloca y muestra/oculta los controles según el recuento seleccionado.
// También redimensiona la ventana.
void OptionsWindow::UpdateForCount(int count) {
    selCount_ = count;
    SyncStates();
    constexpr UINT kFlags = SWP_NOZORDER | SWP_NOACTIVATE;

    // ---- Selectores de recuento, tamaño y posición ----
    const int inset = S(4);
    auto placeTrack = [&](const HWND* btns, int n, int left, int top, int width) {
        const int trackW = width - 2 * inset;
        for (int i = 0; i < n; ++i) {
            const int x0 = trackW * i / n, x1 = trackW * (i + 1) / n;
            SetWindowPos(btns[i], nullptr, left + inset + x0, top + inset,
                         x1 - x0, S(kTrackH) - 2 * inset, kFlags);
        }
    };
    placeTrack(countBtns_, 7, S(kMargX), S(kTrackY), S(kColW));
    placeTrack(sizeBtns_, 3, S(kCol2X), S(kTrackY), S(kColW));
    placeTrack(modeBtns_, 2, S(kModeX), S(kModeY), S(kModeW));

    // ---- Racks ----
    HDC dc = GetDC(hwnd_);
    HGDIOBJ oldFont = SelectObject(dc, font_);
    TEXTMETRICW tm{};
    GetTextMetricsW(dc, &tm);
    SelectObject(dc, oldFont);
    ReleaseDC(hwnd_, dc);

    for (int i = 0; i < 9; ++i) {
        const int  visible = (i < count) ? SW_SHOW : SW_HIDE;
        const RECT field   = FieldRect(i);
        const int  swatch  = S(kSwatch);

        SetWindowPos(colorBtns_[i], nullptr, field.left - S(kFieldX),
                     (field.top + field.bottom - swatch) / 2, swatch, swatch, kFlags);
        ShowWindow(colorBtns_[i], visible);

        // El EDIT no tiene borde: el recuadro redondeado lo dibuja la ventana.
        SendMessageW(nameEdits_[i], WM_SETFONT, reinterpret_cast<WPARAM>(font_), TRUE);
        SetWindowPos(nameEdits_[i], nullptr, field.left + S(10),
                     (field.top + field.bottom - tm.tmHeight) / 2,
                     field.right - field.left - S(14 + kTrashW), tm.tmHeight, kFlags);
        // La papelera no usa su nombre: se conserva por si vuelve a ser un rack.
        ShowWindow(nameEdits_[i], i == settings_.trash ? SW_HIDE : visible);

        SetWindowPos(trashBtns_[i], nullptr, field.right - S(kTrashW + 2), field.top + S(3),
                     S(kTrashW), S(kFieldH - 7), kFlags);
        ShowWindow(trashBtns_[i], visible);
    }

    // ---- Paletas ----
    const int botTop = S(kRowsY) + RowsHeight();
    const int palW   = (S(kInnerW) + 2 * S(4) - S(kPalCustomW) - kCustomPalette * S(kPalGap)) /
                       kCustomPalette; // con 4 de margen interior
    for (int i = 0; i < kPaletteCount; ++i) {
        SetWindowPos(palBtns_[i], nullptr, S(kMargX) - S(4) + i * (palW + S(kPalGap)),
                     botTop + S(kPalBtnOff), i == kCustomPalette ? S(kPalCustomW) : palW,
                     S(kPalBtnH), kFlags);
    }

    // Alineada con la última paleta.
    SetWindowPos(matteBtn_, nullptr, S(kWinW - kMargX + 4 - kPalCustomW), botTop + S(kMatteOff),
                 S(kPalCustomW), S(kCheckH), kFlags);
    SetWindowPos(numberedBtn_, nullptr, S(kMargX) - S(4), botTop + S(kCheckOff),
                 S(kCheckW), S(kCheckH), kFlags);
    SetWindowPos(autostartBtn_, nullptr, S(kCol2X) - S(4), botTop + S(kCheckOff),
                 S(kCheckW), S(kCheckH), kFlags);

    // ---- Desinstalar / Cancelar / Aplicar ----
    const int footY  = botTop + S(kFooterOff);
    const int applyX = S(kWinW) - S(kMargX) - S(kBtnW);
    SetWindowPos(applyBtn_, nullptr, applyX, footY, S(kBtnW), S(kBtnH), kFlags);
    SetWindowPos(cancelBtn_, nullptr, applyX - S(8) - S(kBtnW), footY,
                 S(kBtnW), S(kBtnH), kFlags);

    SetWindowPos(uninstallBtn_, nullptr, S(kMargX) - S(8), footY, S(kBtnW), S(kBtnH), kFlags);

    // ---- Redimensionar ventana sin salirse del área de trabajo ----
    RECT wr = {0, 0, S(kWinW), botTop + S(kBotH)};
    AdjustWindowRectExForDpi(&wr, static_cast<DWORD>(GetWindowLongW(hwnd_, GWL_STYLE)),
                             FALSE, 0, dpi_);
    const LONG w = wr.right - wr.left, h = wr.bottom - wr.top;
    RECT cur{};
    GetWindowRect(hwnd_, &cur);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
    const LONG y = std::max(mi.rcWork.top, std::min(cur.top, mi.rcWork.bottom - h));
    SetWindowPos(hwnd_, nullptr, cur.left, y, w, h, kFlags);

    RedrawWindow(hwnd_, nullptr, nullptr, RDW_INVALIDATE | RDW_ALLCHILDREN);
}

// ---------------------------------------------------------------------------
// Dibujo
// ---------------------------------------------------------------------------

void OptionsWindow::PaintWindow(HDC target) {
    using namespace Gdiplus;
    RECT rc;
    GetClientRect(hwnd_, &rc);
    Theme::BufferedDc buffer(target, rc.right, rc.bottom);
    HDC hdc = buffer.Dc();
    const float scale = static_cast<float>(dpi_) / 96.f;
    {
        Graphics g(hdc);
        Theme::Prepare(g);
        g.Clear(Theme::Argb(Theme::kBg));

        auto track = [&](int x, int y, int width) {
            Theme::FillRound(g, RectF(static_cast<float>(S(x)), static_cast<float>(S(y)),
                                      static_cast<float>(S(width)), static_cast<float>(S(kTrackH))),
                             Theme::kRadius * scale, Theme::Argb(Theme::kSurface));
        };
        track(kMargX, kTrackY, kColW);
        track(kCol2X, kTrackY, kColW);
        track(kModeX, kModeY, kModeW);

        const HWND focus = GetFocus();
        for (int i = 0; i < selCount_; ++i) {
            const RECT f = FieldRect(i);
            const RectF field(static_cast<float>(f.left), static_cast<float>(f.top),
                              static_cast<float>(f.right - f.left),
                              static_cast<float>(f.bottom - f.top));
            const bool focused = focus == nameEdits_[i];
            // Sin recuadro: solo la línea de abajo, como los campos de texto de Windows.
            const float radius = Theme::kRadius * scale;
            Theme::FillRound(g, field, radius, Theme::Argb(Theme::kSurface));
            const float lineH = std::round((focused ? 2.f : 1.f) * scale);
            const SolidBrush line(Theme::Argb(focused ? Theme::kText : Theme::kTextMuted));
            g.FillRectangle(&line, field.X + radius * 0.5f, field.GetBottom() - lineH,
                            field.Width - radius, lineH);
        }
    }

    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, Theme::kText);
    HGDIOBJ oldFont = SelectObject(hdc, fontBold_);
    auto label = [&](const wchar_t* text, int y, int x = kMargX) {
        RECT r = {S(x), y, S(kWinW) - S(kMargX), y + S(kLabelH)};
        DrawTextW(hdc, text, -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    };
    label(L"Número de racks", S(kCountLabelY));
    label(L"Tamaño del círculo", S(kCountLabelY), kCol2X);
    label(L"Posición del botón", S(kModeY + (kTrackH - kLabelH) / 2));
    label(L"Color y nombre", S(kNamesLabelY));
    label(L"Paleta rápida", S(kRowsY) + RowsHeight() + S(kPalLabelOff));
    SelectObject(hdc, font_);
    if (settings_.trash >= 0 && settings_.trash < selCount_) {
        RECT r = FieldRect(settings_.trash);
        r.left += S(10);
        DrawTextW(hdc, L"Papelera", -1, &r, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
    SetTextColor(hdc, Theme::kTextMuted);
    RECT hint = {S(kMargX), S(kNamesLabelY), S(kWinW) - S(kMargX), S(kNamesLabelY) + S(kLabelH)};
    DrawTextW(hdc, L"El cubo convierte un rack en papelera", -1, &hint,
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    SelectObject(hdc, oldFont);
}

void OptionsWindow::DrawButton(const DRAWITEMSTRUCT& dis) {
    using namespace Gdiplus;
    const int   id      = static_cast<int>(dis.CtlID);
    const bool  hover   = dis.hwndItem == hoverBtn_;
    const bool  pressed = (dis.itemState & ODS_SELECTED) != 0;
    const bool  focus   = (dis.itemState & ODS_FOCUS) && !(dis.itemState & ODS_NOFOCUSRECT);
    const float scale   = static_cast<float>(dpi_) / 96.f;
    const RECT  rc      = dis.rcItem;
    const RectF box(0.f, 0.f, static_cast<float>(rc.right), static_cast<float>(rc.bottom));

    const bool isCount = id >= IDC_COUNT_BASE && id < IDC_COUNT_BASE + 7;
    const bool isSize  = id >= IDC_SIZE_BASE && id < IDC_SIZE_BASE + 3;
    const bool isMode  = id == IDC_MODE_BASE || id == IDC_MODE_BASE + 1;
    const bool isSegment = isCount || isSize || isMode; // opción de un selector segmentado
    const bool isColor = id >= IDC_COLOR_BASE && id < IDC_COLOR_BASE + 9;
    const bool isPal   = id >= IDC_PAL_BASE && id < IDC_PAL_BASE + kPaletteCount;

    const bool isTrash = id >= IDC_TRASH_BASE && id < IDC_TRASH_BASE + 9;
    const bool isCheck = id == IDC_NUMBERED || id == IDC_AUTOSTART || id == IDC_MATTE;
    const bool checked = id == IDC_NUMBERED ? settings_.numbered
                       : id == IDC_MATTE  ? settings_.matte : autostart_;

    Theme::BufferedDc buffer(dis.hDC, rc.right, rc.bottom);
    HDC hdc = buffer.Dc();

    COLORREF textColor = Theme::kText;
    RECT     textRc    = rc;
    bool     bold      = false;
    bool     primary   = false; // relleno claro
    const float radius = Theme::kRadius * scale;
    UINT     align     = DT_CENTER;
    {
        Graphics g(hdc);
        Theme::Prepare(g);
        g.Clear(Theme::Argb(isSegment || isTrash ? Theme::kSurface : Theme::kBg));

        if (isColor) {
            const COLORREF raw = settings_.colors[id - IDC_COLOR_BASE];
            const COLORREF c   = settings_.matte ? Theme::Matte(raw) : raw; // como se verá
            const bool active = hover || focus;
            RectF circle = box;
            circle.Inflate(-2.f * scale, -2.f * scale);
            const SolidBrush fill(Theme::Argb(c));
            const Pen ring(Color(active ? 230 : 70, 255, 255, 255), (active ? 2.f : 1.f) * scale);
            g.FillEllipse(&fill, circle);
            g.DrawEllipse(&ring, circle);
            textColor = Theme::Luminance(c) > 150 ? RGB(20, 22, 26) : RGB(255, 255, 255);
            bold = true;
        } else if (isPal) {
            const COLORREF* pal = PaletteColors(id - IDC_PAL_BASE);
            const bool selected = id - IDC_PAL_BASE == SelectedPalette();
            // Los nueve colores seguidos, como lomos en un estante, y el nombre debajo.
            const int pad = S(4), top = S(5), stripH = S(kPalStripH);
            const int stripW = rc.right - 2 * pad;
            g.SetSmoothingMode(SmoothingModeNone);
            for (int i = 0; pal && i < 9; ++i) {
                const int x0 = pad + stripW * i / 9, x1 = pad + stripW * (i + 1) / 9;
                const SolidBrush fill(Theme::Argb(pal[i]));
                g.FillRectangle(&fill, x0, top, x1 - x0, stripH);
            }
            if (selected) {
                const SolidBrush mark(Theme::Argb(Theme::kSelected));
                g.FillRectangle(&mark, pad, top + stripH + S(2), stripW, std::max(2, S(2)));
            }
            g.SetSmoothingMode(SmoothingModeAntiAlias);
            if (!pal) // hueco por llenar
                Theme::StrokeRound(g, RectF(pad + 0.5f * scale, static_cast<float>(top),
                                            stripW - scale, static_cast<float>(stripH)),
                                   0.5f * radius, Theme::Argb(Theme::kTextMuted, 130), scale, true);
            if (!selected && !hover && !pressed) textColor = Theme::kTextMuted;
            bold = selected;
            textRc.left = pad;
            textRc.top = top + stripH + S(4);
            align = DT_LEFT;
        } else if (isTrash) {
            primary = id - IDC_TRASH_BASE == settings_.trash;
            if (primary)
                Theme::FillRound(g, box, radius,
                                 Theme::Argb(hover ? Theme::kSelectedHover : Theme::kSelected));
            else if (hover)
                Theme::FillRound(g, box, radius, Theme::Argb(Theme::kSurfaceHi));
            const FontFamily family(L"Segoe MDL2 Assets");
            const Font glyph(&family, 14.f * scale, FontStyleRegular, UnitPixel);
            const SolidBrush brush(Theme::Argb(primary ? Theme::kOnSelected
                                               : hover ? Theme::kText : Theme::kTextMuted));
            StringFormat center;
            center.SetAlignment(StringAlignmentCenter);
            center.SetLineAlignment(StringAlignmentCenter);
            g.DrawString(L"\xE74D", -1, &glyph, box, &center, &brush);
        } else if (isCheck) {
            const float side = 18.f * scale;
            const RectF tick(4.f * scale, (box.Height - side) * 0.5f, side, side);
            if (checked) {
                Theme::FillRound(g, tick, radius,
                                 Theme::Argb(hover ? Theme::kSelectedHover : Theme::kSelected));
                Pen pen(Theme::Argb(Theme::kOnSelected), 2.f * scale);
                pen.SetStartCap(LineCapRound);
                pen.SetEndCap(LineCapRound);
                pen.SetLineJoin(LineJoinRound);
                const PointF pts[3] = {{tick.X + side * 0.26f, tick.Y + side * 0.52f},
                                       {tick.X + side * 0.43f, tick.Y + side * 0.69f},
                                       {tick.X + side * 0.75f, tick.Y + side * 0.33f}};
                g.DrawLines(&pen, pts, 3);
            } else {
                Theme::StrokeRound(g, tick, radius,
                                   Theme::Argb(hover ? Theme::kText : Theme::kTextMuted),
                                   1.25f * scale);
            }
            textRc.left = S(30);
            align = DT_LEFT;
        } else {
            primary = id == IDC_APPLY ||
                                 (isCount && id - IDC_COUNT_BASE + 3 == selCount_) ||
                                 (isSize && id - IDC_SIZE_BASE == settings_.size) ||
                                 (isMode && (id != IDC_MODE_BASE) == settings_.onTop);
            if (primary) {
                Theme::FillRound(g, box, radius,
                                 Theme::Argb(hover && !pressed ? Theme::kSelectedHover : Theme::kSelected));
                textColor = Theme::kOnSelected;
                bold = true;
            } else if (hover || id == IDC_CANCEL) {
                Theme::FillRound(g, box, radius,
                                 Theme::Argb(hover ? Theme::kSurfaceHi : Theme::kSurface));
            }
            if (id == IDC_UNINSTALL) {
                textColor = Theme::kDanger;
                textRc.left = S(8);
                align = DT_LEFT;
            }
            if (isSegment && !primary && !hover) textColor = Theme::kTextMuted;
        }

        if (focus && !isColor) {
            if (primary) { // sobre el relleno claro, el foco es un marco oscuro interior
                RectF inner = box;
                inner.Inflate(-2.f * scale, -2.f * scale);
                Theme::StrokeRound(g, inner, radius * 0.5f, Theme::Argb(Theme::kOnSelected), 1.5f * scale);
            } else {
                Theme::StrokeRound(g, box, radius, Theme::Argb(Theme::kText), 1.5f * scale);
            }
        }
    }

    const std::wstring text = Label(id);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, textColor);
    HGDIOBJ oldFont = SelectObject(hdc, bold ? fontBold_ : font_);
    DrawTextW(hdc, text.c_str(), -1, &textRc, align | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    SelectObject(hdc, oldFont);
}

// Añade a los botones el estado "ratón encima", que BUTTON no notifica, y dibuja con
// DrawButton las casillas y opciones, que no admiten BS_OWNERDRAW.
LRESULT CALLBACK OptionsWindow::ButtonProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp,
                                           UINT_PTR id, DWORD_PTR ref) {
    auto* self = reinterpret_cast<OptionsWindow*>(ref);
    switch (msg) {
    case WM_MOUSEMOVE:
        if (self->hoverBtn_ != hwnd) {
            self->hoverBtn_ = hwnd;
            TRACKMOUSEEVENT tme{sizeof(tme), TME_LEAVE, hwnd, 0};
            TrackMouseEvent(&tme);
            InvalidateRect(hwnd, nullptr, FALSE);
        }
        break;
    case WM_MOUSELEAVE:
        if (self->hoverBtn_ == hwnd) self->hoverBtn_ = nullptr;
        InvalidateRect(hwnd, nullptr, FALSE);
        break;
    case WM_ERASEBKGND:
        return 1;
    case WM_PAINT: {
        if ((GetWindowLongW(hwnd, GWL_STYLE) & BS_TYPEMASK) == BS_OWNERDRAW) break;
        PAINTSTRUCT ps;
        DRAWITEMSTRUCT dis{};
        dis.CtlType  = ODT_BUTTON;
        dis.CtlID    = static_cast<UINT>(GetDlgCtrlID(hwnd));
        dis.hwndItem = hwnd;
        dis.hDC      = BeginPaint(hwnd, &ps);
        GetClientRect(hwnd, &dis.rcItem);
        if (SendMessageW(hwnd, BM_GETSTATE, 0, 0) & BST_PUSHED) dis.itemState |= ODS_SELECTED;
        if (GetFocus() == hwnd) dis.itemState |= ODS_FOCUS;
        if (SendMessageW(hwnd, WM_QUERYUISTATE, 0, 0) & UISF_HIDEFOCUS)
            dis.itemState |= ODS_NOFOCUSRECT;
        self->DrawButton(dis);
        EndPaint(hwnd, &ps);
        return 0;
    }
    case WM_SETFOCUS: case WM_KILLFOCUS: case BM_SETSTATE: case BM_SETCHECK:
    case WM_UPDATEUISTATE: {
        // El control podría dibujarse a su manera al cambiar de estado: se repinta después.
        const LRESULT result = DefSubclassProc(hwnd, msg, wp, lp);
        InvalidateRect(hwnd, nullptr, FALSE);
        return result;
    }
    case WM_NCDESTROY:
        RemoveWindowSubclass(hwnd, &OptionsWindow::ButtonProc, id);
        break;
    }
    return DefSubclassProc(hwnd, msg, wp, lp);
}

// ---------------------------------------------------------------------------
// Color y paletas
// ---------------------------------------------------------------------------

void OptionsWindow::InvalidateColorBtn(int sector) {
    if (colorBtns_[sector]) InvalidateRect(colorBtns_[sector], nullptr, FALSE);
}

void OptionsWindow::OnColorButton(int sector) {
    CHOOSECOLORW cc{};
    cc.lStructSize  = sizeof(cc);
    cc.hwndOwner    = hwnd_;
    cc.rgbResult    = settings_.colors[sector];
    cc.lpCustColors = customColors_;
    cc.Flags        = CC_FULLOPEN | CC_RGBINIT;

    if (!ChooseColorW(&cc) || cc.rgbResult == settings_.colors[sector]) return;
    const bool update = ConfirmReplaceCustom(); // antes de cambiar nada
    settings_.colors[sector] = cc.rgbResult;
    if (update) {
        std::copy(settings_.colors, settings_.colors + 9, custom_);
        hasCustom_ = true;
    }
    InvalidateColorBtn(sector);
    SyncStates();
}

// Los colores elegidos a mano forman la paleta personalizada. Solo se pregunta si ya hay una
// y no es la que se está retocando, porque se perdería.
bool OptionsWindow::ConfirmReplaceCustom() {
    if (!hasCustom_ || std::equal(custom_, custom_ + 9, settings_.colors)) return true;
    if (keepCustom_) return false;
    const bool replace =
        MessageBoxW(hwnd_, L"Ya tienes una paleta personalizada.\n\n"
                           L"¿Quieres sustituirla por los colores actuales con este cambio?\n\n"
                           L"Si eliges No, el color cambia igualmente y tu paleta se conserva.",
                    L"Rack", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) == IDYES;
    keepCustom_ = !replace; // no se repite la pregunta con cada color
    return replace;
}

const COLORREF* OptionsWindow::PaletteColors(int index) const {
    if (index == kCustomPalette) return hasCustom_ ? custom_ : nullptr;
    return index == 0 ? Config::kDefaultColors : kPalettes[index - 1];
}

int OptionsWindow::SelectedPalette() const {
    for (int i = 0; i < kPaletteCount; ++i) {
        const COLORREF* pal = PaletteColors(i);
        if (pal && std::equal(pal, pal + 9, settings_.colors)) return i;
    }
    return -1;
}

std::wstring OptionsWindow::RackName(int sector) const {
    wchar_t name[64] = {};
    GetWindowTextW(nameEdits_[sector], name, _countof(name));
    return name[0] ? std::wstring(name) : L"Rack " + std::to_wstring(sector + 1);
}

// Solo un rack vacío puede convertirse en papelera. La que ya lo es se respeta, aunque
// guarde contenido de cuando se permitía.
bool OptionsWindow::CheckTrash(int sector) {
    if (Config::LoadSector(sector).empty() || Config::LoadSettings().trash == sector) return true;
    MessageBoxW(hwnd_, (L"«" + RackName(sector) + L"» no se puede usar como papelera porque tiene "
                        L"elementos dentro.\n\nVacíalo primero o elige otro rack.").c_str(),
                L"Rack", MB_OK | MB_ICONWARNING);
    return false;
}

// Solo puede haber una papelera; al pulsar la que ya lo es, vuelve a ser un rack.
void OptionsWindow::ToggleTrash(int sector) {
    if (settings_.trash != sector && !CheckTrash(sector)) return;
    settings_.trash = settings_.trash == sector ? -1 : sector;
    UpdateForCount(selCount_);
}

void OptionsWindow::ApplyPalette(int index) {
    const COLORREF* pal = PaletteColors(index);
    if (!pal) {
        MessageBoxW(hwnd_, L"Todavía no tienes una paleta personalizada.\n\n"
                           L"Pulsa el círculo de un rack para cambiar su color: los colores que "
                           L"elijas se guardarán aquí al pulsar Aplicar.",
                    L"Rack", MB_OK | MB_ICONINFORMATION);
        return;
    }
    keepCustom_ = false;
    for (int i = 0; i < 9; ++i) {
        settings_.colors[i] = pal[i];
        InvalidateColorBtn(i);
    }
    SyncStates();
}

// ---------------------------------------------------------------------------
// Aplicar
// ---------------------------------------------------------------------------

// Al reducir el número de racks, los últimos dejan de verse aunque tengan contenido.
bool OptionsWindow::ConfirmHiddenRacks() {
    std::wstring names;
    for (int i = selCount_; i < settings_.count; ++i)
        if (!Config::LoadSector(i).empty()) names += L"\n  •  " + RackName(i);
    if (names.empty()) return true;
    return MessageBoxW(hwnd_, (L"Estos racks tienen contenido y dejarán de verse:\n" + names +
                               L"\n\nNo se borra nada: volverán a aparecer, con todo lo que "
                               L"tienen, si aumentas el número de racks.\n\n"
                               L"¿Quieres ocultarlos?").c_str(),
                       L"Rack", MB_YESNO | MB_DEFBUTTON2 | MB_ICONWARNING) == IDYES;
}

void OptionsWindow::OnApply() {
    // Se repite aquí: con las opciones abiertas se puede haber añadido algo a ese rack.
    if (settings_.trash >= 0 && settings_.trash < selCount_ && !CheckTrash(settings_.trash)) return;
    if (!ConfirmHiddenRacks()) return;
    settings_.count = selCount_;
    if (settings_.trash >= selCount_) settings_.trash = -1;
    // Leer nombres de los edits
    for (int i = 0; i < 9; ++i) {
        GetWindowTextW(nameEdits_[i], settings_.names[i], 64);
    }
    if (hasCustom_) Config::SaveCustomPalette(custom_);
    if (owner_) owner_->OnOptionsApply(settings_);
    if (autostart_ != Autostart::IsEnabled() && !Autostart::SetEnabled(autostart_)) {
        MessageBoxW(hwnd_, L"No se ha podido cambiar el inicio automático con Windows.",
                    L"Rack", MB_OK | MB_ICONWARNING);
    }
    DestroyWindow(hwnd_);
}

void OptionsWindow::OnUninstall() {
    if (!owner_ || !Uninstall::Confirm(hwnd_)) return;
    ButtonWindow* owner = owner_;
    DestroyWindow(hwnd_); // este objeto deja de existir aquí
    owner->RequestUninstall();
}

// ---------------------------------------------------------------------------
// Procedimiento de ventana
// ---------------------------------------------------------------------------

LRESULT CALLBACK OptionsWindow::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    OptionsWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = static_cast<OptionsWindow*>(cs->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<OptionsWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    return self ? self->HandleMessage(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT OptionsWindow::HandleMessage(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {

    case WM_PAINT: {
        PAINTSTRUCT ps;
        PaintWindow(BeginPaint(hwnd_, &ps));
        EndPaint(hwnd_, &ps);
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;

    case WM_DRAWITEM:
        DrawButton(*reinterpret_cast<const DRAWITEMSTRUCT*>(lp));
        return TRUE;

    case WM_CTLCOLOREDIT: {
        HDC hdc = reinterpret_cast<HDC>(wp);
        SetTextColor(hdc, Theme::kText);
        SetBkColor(hdc, Theme::kSurface);
        return reinterpret_cast<LRESULT>(fieldBr_);
    }

    case WM_SETCURSOR: {
        wchar_t cls[16] = {};
        GetClassNameW(reinterpret_cast<HWND>(wp), cls, _countof(cls));
        if (lstrcmpiW(cls, L"BUTTON") == 0) {
            SetCursor(LoadCursorW(nullptr, IDC_HAND));
            return TRUE;
        }
        break;
    }

    case WM_LBUTTONDOWN: {
        // Un clic en el margen del recuadro también enfoca su campo.
        const POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        for (int i = 0; i < selCount_; ++i) {
            const RECT field = FieldRect(i);
            if (i != settings_.trash && PtInRect(&field, pt)) SetFocus(nameEdits_[i]);
        }
        return 0;
    }

    case WM_DPICHANGED: {
        dpi_ = HIWORD(wp);
        const RECT* r = reinterpret_cast<const RECT*>(lp);
        SetWindowPos(hwnd_, nullptr, r->left, r->top, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        CreateFonts();
        UpdateForCount(selCount_);
        return 0;
    }

    case WM_COMMAND: {
        const int id  = LOWORD(wp);
        const int ntf = HIWORD(wp);
        if (restoringFocus_ && ntf == BN_CLICKED) return 0;

        if (id >= IDC_TRASH_BASE && id < IDC_TRASH_BASE + 9 && ntf == BN_CLICKED) {
            ToggleTrash(id - IDC_TRASH_BASE);
            return 0;
        }

        // Selector de recuento
        if (id >= IDC_COUNT_BASE && id < IDC_COUNT_BASE + 7 && ntf == BN_CLICKED) {
            // Las opciones también avisan al recibir el foco, aunque ya estén elegidas.
            if (id - IDC_COUNT_BASE + 3 != selCount_) UpdateForCount(id - IDC_COUNT_BASE + 3);
            return 0;
        }
        // Selector de tamaño
        if (id >= IDC_SIZE_BASE && id < IDC_SIZE_BASE + 3 && ntf == BN_CLICKED) {
            settings_.size = id - IDC_SIZE_BASE;
            SyncStates();
            return 0;
        }
        // Selector de posición
        if ((id == IDC_MODE_BASE || id == IDC_MODE_BASE + 1) && ntf == BN_CLICKED) {
            settings_.onTop = id != IDC_MODE_BASE;
            SyncStates();
            return 0;
        }
        // Botones de color
        if (id >= IDC_COLOR_BASE && id < IDC_COLOR_BASE + 9 && ntf == BN_CLICKED) {
            OnColorButton(id - IDC_COLOR_BASE);
            return 0;
        }
        // Paletas
        if (id >= IDC_PAL_BASE && id < IDC_PAL_BASE + kPaletteCount && ntf == BN_CLICKED) {
            ApplyPalette(id - IDC_PAL_BASE);
            return 0;
        }
        if (id >= IDC_NAME_BASE && id < IDC_NAME_BASE + 9 &&
            (ntf == EN_SETFOCUS || ntf == EN_KILLFOCUS)) {
            const RECT field = FieldRect(id - IDC_NAME_BASE);
            InvalidateRect(hwnd_, &field, FALSE);
            return 0;
        }
        // Un segundo clic rápido llega como doble clic, pero también cuenta.
        if (id == IDC_NUMBERED && (ntf == BN_CLICKED || ntf == BN_DOUBLECLICKED)) {
            settings_.numbered = !settings_.numbered;
            SyncStates();
            return 0;
        }
        if (id == IDC_MATTE && (ntf == BN_CLICKED || ntf == BN_DOUBLECLICKED)) {
            settings_.matte = !settings_.matte;
            for (int i = 0; i < 9; ++i) InvalidateColorBtn(i);
            SyncStates();
            return 0;
        }
        if (id == IDC_AUTOSTART && (ntf == BN_CLICKED || ntf == BN_DOUBLECLICKED)) {
            autostart_ = !autostart_;
            SyncStates();
            return 0;
        }
        if (id == IDC_UNINSTALL && ntf == BN_CLICKED) { OnUninstall(); return 0; }
        // IDOK / IDCANCEL: Intro y Esc, vía IsDialogMessage.
        if ((id == IDC_APPLY && ntf == BN_CLICKED) || id == IDOK) { OnApply(); return 0; }
        if ((id == IDC_CANCEL && ntf == BN_CLICKED) || id == IDCANCEL) {
            DestroyWindow(hwnd_);
            return 0;
        }
        break;
    }

    case WM_ACTIVATE:
        // Al volver (p. ej., tras un aviso) el foco sigue en el mismo control.
        if (LOWORD(wp) == WA_INACTIVE) {
            const HWND focus = GetFocus();
            if (focus && IsChild(hwnd_, focus)) lastFocus_ = focus;
            return 0;
        }
        break;

    case WM_SETFOCUS:
        // Una opción se elige sola al recibir el foco; aquí solo se está recuperando.
        restoringFocus_ = true;
        if (lastFocus_ && IsWindowVisible(lastFocus_)) SetFocus(lastFocus_);
        restoringFocus_ = false;
        return 0;

    case WM_CLOSE:
        DestroyWindow(hwnd_);
        return 0;

    case WM_DESTROY:
        for (HWND edit : nameEdits_) Access::Clear(edit);
        return 0;

    case WM_NCDESTROY:
        SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
        hwnd_ = nullptr;
        delete this;
        return 0;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}
