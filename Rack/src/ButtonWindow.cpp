// ButtonWindow.cpp - Botón circular con N sectores configurable.
#include "ButtonWindow.h"
#include "Access.h"
#include "Logo.h"
#include "OptionsWindow.h"
#include "PanelLayout.h"
#include "ShellMenu.h"
#include "Theme.h"
#include "Trash.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace {

constexpr float kDiametersDip[3] = {52.f, 64.f, 84.f}; // pequeño, mediano y grande
constexpr float kInnerRatio  = 0.38f;
constexpr float kGapDip      = 1.5f;
constexpr float kMarginDip   = 2.f;

constexpr BYTE kAlphaNormal = 200;
constexpr BYTE kAlphaActive = 255;

constexpr UINT kCmdExit    = 1;
constexpr UINT kCmdRename  = 2;
constexpr UINT kCmdOptions = 3;
constexpr UINT kCmdTrash   = 4;

constexpr UINT kMsgTrash = WM_APP + 20; // hay archivos pendientes de confirmar

constexpr int      kHotkeyId     = 1; // Ctrl+Alt+R
constexpr UINT_PTR kDesktopTimer = 1;
constexpr UINT     kDesktopDelay = 150;
constexpr UINT     kDesktopPoll  = 500;

bool IsDesktopWindow(HWND hwnd) {
    wchar_t cls[16] = {};
    GetClassNameW(hwnd, cls, _countof(cls));
    return lstrcmpW(cls, L"WorkerW") == 0 || lstrcmpW(cls, L"Progman") == 0;
}

constexpr float kPi = 3.14159265358979f;

struct Rgb { BYTE r, g, b; };

Rgb Shade(Rgb c, float amount) {
    auto mix = [amount](BYTE v) -> BYTE {
        const float target = amount > 0 ? 255.f : 0.f;
        const float t = std::fabs(amount);
        return static_cast<BYTE>(v + (target - v) * t + 0.5f);
    };
    return {mix(c.r), mix(c.g), mix(c.b)};
}

Rgb ColorrefToRgb(COLORREF c) {
    return {GetRValue(c), GetGValue(c), GetBValue(c)};
}

} // namespace

// ---------------------------------------------------------------------------
// Geometría de sectores
// ---------------------------------------------------------------------------

// Sector 0 empieza en 270° GDI+ (arriba). Los sectores se numeran
// en sentido antihorario para conservar el orden original (N=4):
//   0=arriba-derecha, 1=arriba-izquierda, 2=abajo-izquierda, 3=abajo-derecha.
float ButtonWindow::SectorStartAngle(int i) const {
    const float sweep = 360.f / static_cast<float>(numSectors_);
    float a = 270.f - i * sweep;
    // Normaliza a [0,360)
    a = std::fmod(a + 3600.f, 360.f);
    return a;
}

float ButtonWindow::SectorMidAngle(int i) const {
    const float sweep = 360.f / static_cast<float>(numSectors_);
    return std::fmod(SectorStartAngle(i) + sweep * 0.5f, 360.f);
}

// ---------------------------------------------------------------------------
// Creación
// ---------------------------------------------------------------------------

bool ButtonWindow::Create(HINSTANCE instance, POINT positionDip) {
    // Carga la configuración guardada.
    const Config::RackSettings s = Config::LoadSettings();
    numSectors_ = s.count;
    buttonSize_ = s.size;
    onTop_      = s.onTop;
    numbered_   = s.numbered;
    matte_      = s.matte;
    trash_      = s.trash;
    for (int i = 0; i < kMaxSectors; ++i) {
        sectorColors_[i] = s.colors[i];
        wcscpy_s(sectorNames_[i], s.names[i]);
    }

    WNDCLASSEXW wc{};
    wc.cbSize        = sizeof(wc);
    wc.style         = CS_DBLCLKS; // necesario para WM_LBUTTONDBLCLK
    wc.lpfnWndProc   = &ButtonWindow::WndProc;
    wc.hInstance     = instance;
    wc.hCursor       = LoadCursorW(nullptr, IDC_HAND);
    wc.lpszClassName = kClassName;
    if (!RegisterClassExW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS)
        return false;

    const UINT systemDpi = GetDpiForSystem();
    POINT pos = {MulDiv(positionDip.x, static_cast<int>(systemDpi), 96),
                 MulDiv(positionDip.y, static_cast<int>(systemDpi), 96)};
    Config::LoadPosition(pos); // si no hay ninguna guardada, queda la inicial

    for (int i = 0; i < kMaxSectors; ++i) {
        if (!panels_[i].Create(instance)) return false;
        panels_[i].onLayoutNeeded = [this](RackPanel& p) { PlacePanel(p, false); };
        panels_[i].onKeyboardClose = [this, i] {
            focus_ = i;
            Activate();
        };
        panels_[i].onRename = [this, i](RackPanel&, std::wstring& name) {
            return RenameSector(i, name);
        };
    }

    hwnd_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW, kClassName,
                            L"Rack", WS_POPUP, pos.x, pos.y, 0, 0,
                            nullptr, nullptr, instance, this);
    if (!hwnd_) return false;

    RegisterDragDrop(hwnd_, this);
    dpi_ = GetDpiForWindow(hwnd_);
    UpdateMetrics();
    Render();
    KeepOnScreen();

    hotkey_ = RegisterHotKey(hwnd_, kHotkeyId, MOD_CONTROL | MOD_ALT | MOD_NOREPEAT, 'R') != FALSE;
    marker_ = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"STATIC", L"", WS_POPUP,
                              0, 0, 0, 0, nullptr, nullptr, instance, nullptr);
    instance_ = this;
    foregroundHook_ = SetWinEventHook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND, nullptr,
                                      &ButtonWindow::OnForeground, 0, 0, WINEVENT_OUTOFCONTEXT);
    return true;
}

ButtonWindow::~ButtonWindow() {
    if (foregroundHook_) UnhookWinEvent(foregroundHook_);
    if (marker_) DestroyWindow(marker_);
    instance_ = nullptr;
}

void ButtonWindow::Show() {
    ShowWindow(hwnd_, SW_SHOWNOACTIVATE);
    ApplyZOrder();
    SyncWithDesktop();
}

// ---------------------------------------------------------------------------
// Orden de ventanas
// ---------------------------------------------------------------------------

void ButtonWindow::ApplyZOrder() {
    constexpr UINT kFlags = SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE;
    if (marker_) SetWindowPos(marker_, HWND_BOTTOM, 0, 0, 0, 0, kFlags);
    placing_ = true;
    const bool top = onTop_ || raised_;
    if (top || overDesktop_) SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0, kFlags);
    // Al dejar de ser superpuesta queda la primera de las normales: sobre el escritorio.
    if (!top) SetWindowPos(hwnd_, overDesktop_ ? HWND_NOTOPMOST : HWND_BOTTOM, 0, 0, 0, 0, kFlags);
    placing_ = false;
}

void ButtonWindow::SetRaised(bool raised) {
    if (raised == raised_) return;
    raised_ = raised;
    ApplyZOrder();
}

bool ButtonWindow::BelowDesktop(HWND hwnd) {
    for (HWND w = GetWindow(hwnd, GW_HWNDPREV); w; w = GetWindow(w, GW_HWNDPREV)) {
        RECT r{};
        if (IsWindowVisible(w) && IsDesktopWindow(w) && GetWindowRect(w, &r) && !IsRectEmpty(&r))
            return true;
    }
    return false;
}

// "Mostrar escritorio" (Win+D) sube la ventana del escritorio por encima de las demás,
// también de las que están al fondo: se nota en que tapa la marca. Mientras dure, el botón
// se coloca justo encima del escritorio, y las ventanas que se abran después lo tapan.
void ButtonWindow::SyncWithDesktop() {
    KillTimer(hwnd_, kDesktopTimer);
    if (onTop_) return;
    const bool shown = BelowDesktop(marker_);
    if (shown != overDesktop_ || (shown && BelowDesktop(hwnd_))) {
        overDesktop_ = shown;
        if (!raised_) ApplyZOrder();
    }
    // No siempre llega un aviso al volver a las ventanas: se sigue comprobando.
    if (shown) SetTimer(hwnd_, kDesktopTimer, kDesktopPoll, nullptr);
}

void CALLBACK ButtonWindow::OnForeground(HWINEVENTHOOK, DWORD, HWND hwnd, LONG, LONG, DWORD, DWORD) {
    if (!instance_ || !instance_->hwnd_ || !hwnd) return;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == GetCurrentProcessId()) return;
    instance_->SetRaised(false);
    // El aviso llega antes de que el escritorio termine de subir: se comprueba algo después.
    SetTimer(instance_->hwnd_, kDesktopTimer, kDesktopDelay, nullptr);
}

// ---------------------------------------------------------------------------
// Teclado
// ---------------------------------------------------------------------------

void ButtonWindow::Activate() {
    if (focus_ == kNoSector) focus_ = 0;
    const int target = focus_;
    AnnounceFocus(); // antes de recibir el foco: es lo primero que se lee
    SetRaised(true);
    SetForegroundWindow(hwnd_);
    SetFocus(hwnd_);
    focus_ = target;
    Render();
}

void ButtonWindow::AnnounceFocus() const {
    std::wstring text = L"Opciones";
    if (focus_ >= 0 && focus_ < numSectors_) {
        text = L"Rack " + std::to_wstring(focus_ + 1);
        if (focus_ == trash_ || sectorNames_[focus_][0]) text += L": " + SectorLabel(focus_);
    }
    Access::Announce(hwnd_, text);
}

POINT ButtonWindow::TargetPoint(int target) const {
    const float center = static_cast<float>(sizePx_) * 0.5f;
    if (target < 0 || target >= numSectors_)
        return {static_cast<LONG>(center), static_cast<LONG>(center)};
    const float rad = SectorMidAngle(target) * kPi / 180.f;
    const float r   = (innerR_ + outerR_) * 0.5f;
    return {static_cast<LONG>(center + r * std::cos(rad)),
            static_cast<LONG>(center + r * std::sin(rad))};
}

// Al abrir un rack con el ratón el foco se queda en el botón, para que el panel no se cierre
// al ir a buscar archivos a otra ventana. Por eso Ctrl+V se atiende también aquí.
void ButtonWindow::PasteIntoRack() {
    int sector = focus_;
    if (sector < 0 || sector >= numSectors_) {
        sector = clicked_;
        if (sector < 0 || sector >= numSectors_ || !panels_[sector].IsVisible()) return;
    }
    if (sector == trash_ || !ShellMenu::CanPaste()) return;
    if (!panels_[sector].IsVisible()) OnSectorClicked(sector, true); // que se vea el resultado
    panels_[sector].PasteFiles();
}

bool ButtonWindow::OnKeyDown(WPARAM key) {
    // Los racks se numeran en sentido antihorario: hacia la derecha se resta.
    const bool onSector = focus_ >= 0 && focus_ < numSectors_;
    int next = focus_;
    switch (key) {
    case VK_RIGHT: case VK_DOWN:
        next = onSector ? (focus_ + numSectors_ - 1) % numSectors_ : 0;
        break;
    case VK_LEFT: case VK_UP:
        next = onSector ? (focus_ + 1) % numSectors_ : 0;
        break;
    case VK_TAB: {
        const int stops = numSectors_ + 1; // los racks y el centro
        const int at    = onSector ? focus_ : (focus_ == kCenter ? numSectors_ : -1);
        const int to    = GetKeyState(VK_SHIFT) < 0 ? (at <= 0 ? stops - 1 : at - 1)
                                                    : (at + 1) % stops;
        next = to == numSectors_ ? kCenter : to;
        break;
    }
    case 'V':
        if (GetKeyState(VK_CONTROL) >= 0) return false;
        PasteIntoRack();
        return true;
    case VK_RETURN: case VK_SPACE:
        if (focus_ == kCenter) OpenOptions();
        else if (onSector)     OnSectorClicked(focus_, true);
        return true;
    case VK_ESCAPE: {
        bool closed = false;
        for (auto& p : panels_)
            if (p.IsVisible()) { p.Hide(); closed = true; }
        if (!closed) {
            focus_ = kNoSector;
            SetRaised(false);
            Render();
        }
        return true;
    }
    default:
        if (key >= '1' && key < static_cast<WPARAM>('1' + numSectors_)) {
            OnSectorClicked(static_cast<int>(key - '1'), true);
            return true;
        }
        return false;
    }
    focus_ = next;
    if (focus_ != kNoSector) AnnounceFocus();
    Render();
    return true;
}

void ButtonWindow::UpdateMetrics() {
    const float scale = static_cast<float>(dpi_) / 96.f;
    outerR_ = kDiametersDip[buttonSize_] * 0.5f * scale;
    innerR_ = outerR_ * kInnerRatio;
    gap_    = kGapDip * scale;
    sizePx_ = static_cast<int>(std::ceil(2.f * (outerR_ + gap_ + kMarginDip * scale)));
}

// Escala del número y del logo: crecen con el botón.
float ButtonWindow::ContentScale() const {
    return static_cast<float>(dpi_) / 96.f * kDiametersDip[buttonSize_] / kDiametersDip[1];
}

// Cambia el tamaño conservando el centro. Si el botón estaba entero dentro del área de
// trabajo, sigue estándolo aunque crezca junto a un borde.
void ButtonWindow::Resize(int size) {
    if (size == buttonSize_) return;
    RECT wr{};
    GetWindowRect(hwnd_, &wr);
    const RECT area = WorkArea();
    const bool inside = wr.left >= area.left && wr.top >= area.top &&
                        wr.right <= area.right && wr.bottom <= area.bottom;
    const int oldPx = sizePx_;
    buttonSize_ = size;
    UpdateMetrics();

    int x = wr.left + (oldPx - sizePx_) / 2;
    int y = wr.top + (oldPx - sizePx_) / 2;
    if (inside) {
        x = std::clamp<int>(x, area.left, std::max<int>(area.left, area.right - sizePx_));
        y = std::clamp<int>(y, area.top, std::max<int>(area.top, area.bottom - sizePx_));
    }
    SetWindowPos(hwnd_, nullptr, x, y, sizePx_, sizePx_, SWP_NOZORDER | SWP_NOACTIVATE);
    SavePosition();
}

// Devuelve el botón a la zona visible si su centro ha quedado fuera de todos los
// monitores (p. ej., al desconectar uno). No cambia la posición guardada, así que
// al volver a conectarlo y reiniciar aparece donde estaba.
void ButtonWindow::KeepOnScreen() {
    RECT wr{};
    GetWindowRect(hwnd_, &wr);
    const POINT center = {wr.left + sizePx_ / 2, wr.top + sizePx_ / 2};
    if (MonitorFromPoint(center, MONITOR_DEFAULTTONULL)) return;

    const RECT area = WorkArea();
    const int x = std::clamp<int>(wr.left, area.left, std::max<int>(area.left, area.right - sizePx_));
    const int y = std::clamp<int>(wr.top, area.top, std::max<int>(area.top, area.bottom - sizePx_));
    SetWindowPos(hwnd_, nullptr, x, y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void ButtonWindow::SavePosition() const {
    RECT wr{};
    if (GetWindowRect(hwnd_, &wr)) Config::SavePosition({wr.left, wr.top});
}

// ---------------------------------------------------------------------------
// Dibujo
// ---------------------------------------------------------------------------

void ButtonWindow::Render() {
    if (!hwnd_ || sizePx_ <= 0) return;
    const int size = sizePx_;

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = size;
    bmi.bmiHeader.biHeight      = -size;
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biBitCount    = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    HDC screenDc = GetDC(nullptr);
    HDC memDc    = CreateCompatibleDC(screenDc);
    void* bits   = nullptr;
    HBITMAP dib  = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);

    if (memDc && dib && bits) {
        HGDIOBJ oldBitmap = SelectObject(memDc, dib);
        {
            Gdiplus::Bitmap canvas(size, size, size * 4, PixelFormat32bppPARGB,
                                   static_cast<BYTE*>(bits));
            Gdiplus::Graphics g(&canvas);
            g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
            g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);

            const float center = static_cast<float>(size) * 0.5f;
            for (int i = 0; i < numSectors_; ++i)
                DrawSector(g, i, center);
            DrawCenter(g, center);
        }

        POINT srcPos{0, 0};
        SIZE  wndSize{size, size};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(hwnd_, screenDc, nullptr, &wndSize, memDc, &srcPos,
                            0, &blend, ULW_ALPHA);
        SelectObject(memDc, oldBitmap);
    }

    if (dib)     DeleteObject(dib);
    if (memDc)   DeleteDC(memDc);
    ReleaseDC(nullptr, screenDc);
}

COLORREF ButtonWindow::SectorColor(int sector) const {
    return matte_ ? Theme::Matte(sectorColors_[sector]) : sectorColors_[sector];
}

void ButtonWindow::DrawSector(Gdiplus::Graphics& g, int sector, float center) {
    using namespace Gdiplus;

    const float sweep     = 360.f / static_cast<float>(numSectors_);
    const float startAngle = SectorStartAngle(sector);
    const float midAngle   = SectorMidAngle(sector);
    const float midRad     = midAngle * kPi / 180.f;

    const float cx = center + gap_ * std::cos(midRad);
    const float cy = center + gap_ * std::sin(midRad);

    GraphicsPath path;
    path.AddArc(cx - outerR_, cy - outerR_, 2.f * outerR_, 2.f * outerR_, startAngle,  sweep);
    path.AddArc(cx - innerR_, cy - innerR_, 2.f * innerR_, 2.f * innerR_, startAngle + sweep, -sweep);
    path.CloseFigure();

    const bool isHover   = (sector == hover_);
    const bool isPressed = (sector == pressed_ && isHover);

    Rgb rgb   = ColorrefToRgb(SectorColor(sector));
    BYTE alpha = matte_ ? kAlphaActive : kAlphaNormal;
    if (isPressed) {
        rgb   = Shade(rgb, -0.20f);
        alpha = kAlphaActive;
    } else if (isHover) {
        rgb   = Shade(rgb, +0.25f);
        alpha = kAlphaActive;
    }

    SolidBrush fill(Color(alpha, rgb.r, rgb.g, rgb.b));
    g.FillPath(&fill, &path);

    const float scale = static_cast<float>(dpi_) / 96.f;
    Pen outline(Color(70, 0, 0, 0), scale);
    g.DrawPath(&outline, &path);
    if (sector == focus_) {
        Pen ring(Color(255, 255, 255, 255), 2.f * scale);
        ring.SetAlignment(PenAlignmentInset);
        g.DrawPath(&ring, &path);
    }

    if (numbered_ || sector == trash_) {
        const float r  = (innerR_ + outerR_) * 0.5f;
        const float tx = cx + r * std::cos(midRad);
        const float ty = cy + r * std::sin(midRad);
        const float box = outerR_;
        wchar_t text[8];
        if (sector == trash_) wcscpy_s(text, L"\xE74D"); // cubo de basura
        else                  wsprintfW(text, L"%d", sector + 1);
        const bool dark = Theme::Luminance(RGB(rgb.r, rgb.g, rgb.b)) > 150;
        const FontFamily family(sector == trash_ ? L"Segoe MDL2 Assets" : L"Segoe UI");
        const Font font(&family, (sector == trash_ ? 13.f : 12.f) * ContentScale(),
                        sector == trash_ ? FontStyleRegular : FontStyleBold, UnitPixel);
        const SolidBrush brush(dark ? Color(255, 20, 22, 26) : Color(255, 255, 255, 255));
        StringFormat fmt(StringFormatFlagsNoWrap);
        fmt.SetAlignment(StringAlignmentCenter);
        fmt.SetLineAlignment(StringAlignmentCenter);
        g.SetTextRenderingHint(TextRenderingHintAntiAlias);
        g.DrawString(text, -1, &font, RectF(tx - box * 0.5f, ty - box * 0.5f, box, box),
                     &fmt, &brush);
    }
}

void ButtonWindow::DrawCenter(Gdiplus::Graphics& g, float center) {
    using namespace Gdiplus;
    const float r = innerR_ - gap_;
    if (r <= 0.f) return;

    const bool isHover  = (hover_   == kCenter);
    const bool isActive = (pressed_ == kCenter) && isHover;

    const BYTE grey  = isActive ? 130 : (isHover ? 210 : 175);
    const BYTE alpha = isActive || matte_ ? 255 : (isHover ? 230 : 200);

    // Hueso, como lo elegido en las opciones.
    const SolidBrush fill(Color(alpha, grey, static_cast<BYTE>(grey * 0.965f),
                                static_cast<BYTE>(grey * 0.9f)));
    g.FillEllipse(&fill, center - r, center - r, 2.f * r, 2.f * r);
    if (focus_ == kCenter) {
        const Pen ring(Color(255, 255, 255, 255), 2.f * static_cast<float>(dpi_) / 96.f);
        g.DrawEllipse(&ring, center - r, center - r, 2.f * r, 2.f * r);
    }
    Logo::DrawCentered(g, center, center, ContentScale(),
                       Color(255, 0x17, 0x19, 0x1C));
}

// ---------------------------------------------------------------------------
// Hit test
// ---------------------------------------------------------------------------

int ButtonWindow::HitTest(POINT pt) const {
    const float center = static_cast<float>(sizePx_) * 0.5f;
    const float dx = static_cast<float>(pt.x) + 0.5f - center;
    const float dy = static_cast<float>(pt.y) + 0.5f - center;
    const float r  = std::sqrt(dx * dx + dy * dy);

    // Disco central (mismo radio que DrawCenter)
    if (r <= innerR_ - gap_) return kCenter;
    // Fuera del botón o en el hueco interior
    if (r > outerR_ || r < innerR_) return kNoSector;

    // Ángulo en convenio GDI+ (0=derecha, 90=abajo, sentido horario)
    float angle = std::atan2(dy, dx) * (180.f / kPi);
    if (angle < 0.f) angle += 360.f;

    // Busca el sector cuyo arco contiene este ángulo.
    const float sweep = 360.f / static_cast<float>(numSectors_);
    for (int i = 0; i < numSectors_; ++i) {
        const float start = SectorStartAngle(i);
        const float end   = std::fmod(start + sweep, 360.f);
        bool inSector;
        if (end < start) {  // el arco cruza los 0°/360°
            inSector = angle >= start || angle < end;
        } else {
            inSector = angle >= start && angle < end;
        }
        if (inSector) return i;
    }
    return kNoSector;
}

void ButtonWindow::SetHover(int sector) {
    if (sector == hover_) return;
    hover_ = sector;
    Render();

    if (sector >= 0 && sector < numSectors_ && !mouseDown_) {
        RECT wr{};
        GetWindowRect(hwnd_, &wr);
        tip_.Show(SectorLabel(sector).c_str(), wr, dpi_, SectorColor(sector));
    } else if (sector == kCenter && !mouseDown_) {
        RECT wr{};
        GetWindowRect(hwnd_, &wr);
        tip_.Show(hotkey_ ? L"Doble clic: opciones  ·  Teclado: Ctrl+Alt+R"
                          : L"Doble clic: opciones",
                  wr, dpi_, Theme::kTextMuted);
    } else {
        tip_.Hide();
    }
}

// ---------------------------------------------------------------------------
// Opciones
// ---------------------------------------------------------------------------

void ButtonWindow::OpenOptions() {
    if (optionsHwnd_ && IsWindow(optionsHwnd_)) {
        SetForegroundWindow(optionsHwnd_);
        return;
    }
    for (auto& p : panels_) p.Hide(); // están siempre encima: taparían las opciones
    optionsHwnd_ = OptionsWindow::Open(
        reinterpret_cast<HINSTANCE>(GetWindowLongPtrW(hwnd_, GWLP_HINSTANCE)),
        this, CurrentSettings());
}

Config::RackSettings ButtonWindow::CurrentSettings() const {
    Config::RackSettings s;
    s.count    = numSectors_;
    s.size     = buttonSize_;
    s.onTop    = onTop_;
    s.numbered = numbered_;
    s.matte    = matte_;
    s.trash    = trash_;
    for (int i = 0; i < kMaxSectors; ++i) {
        s.colors[i] = sectorColors_[i];
        wcscpy_s(s.names[i], sectorNames_[i]);
    }
    return s;
}

// `name` entra como lo escribió el usuario y sale como queda guardado.
bool ButtonWindow::RenameSector(int sector, std::wstring& name) {
    name = Config::SanitizeName(name);
    if (!Config::RenameRackFolder(sector, sectorNames_[sector], name.c_str())) return false;
    wcsncpy_s(sectorNames_[sector], name.c_str(), _TRUNCATE);
    Config::SaveSettings(CurrentSettings());
    if (optionsHwnd_ && IsWindow(optionsHwnd_))
        OptionsWindow::SyncName(optionsHwnd_, sector, sectorNames_[sector]);
    return true;
}

void ButtonWindow::RequestUninstall() {
    for (auto& p : panels_) p.Hide();
    uninstall_ = true;
    DestroyWindow(hwnd_);
}

void ButtonWindow::OnOptionsApply(const Config::RackSettings& s) {
    // Primero se cierran los paneles: guardan el nombre que se esté editando.
    for (auto& p : panels_) p.Hide();

    numSectors_ = s.count;
    numbered_   = s.numbered;
    matte_      = s.matte;
    trash_      = s.trash;
    clicked_    = kNoSector;
    onTop_      = s.onTop;
    focus_      = kNoSector;
    ApplyZOrder();
    SyncWithDesktop();
    int failed = 0;
    for (int i = 0; i < kMaxSectors; ++i) {
        sectorColors_[i] = s.colors[i];
        // Si la carpeta no se puede renombrar, el rack conserva su nombre.
        const std::wstring name = Config::SanitizeName(s.names[i]);
        if (Config::RenameRackFolder(i, sectorNames_[i], name.c_str()))
            wcsncpy_s(sectorNames_[i], name.c_str(), _TRUNCATE);
        else
            ++failed;
    }

    Resize(s.size);
    Config::SaveSettings(CurrentSettings());
    Render();
    if (failed) {
        MessageBoxW(hwnd_, L"No se ha podido cambiar el nombre de algún rack.\n\n"
                           L"Puede que uno de sus archivos esté abierto o que ya exista "
                           L"una carpeta con ese nombre.",
                    L"Rack", MB_OK | MB_ICONWARNING);
    }
}

// ---------------------------------------------------------------------------
// Ratón
// ---------------------------------------------------------------------------

void ButtonWindow::OnMouseMove(POINT pt) {
    if (mouseDown_) {
        POINT cursor{};
        GetCursorPos(&cursor);
        const int dx = cursor.x - downScreen_.x;
        const int dy = cursor.y - downScreen_.y;

        if (!dragging_ &&
            (std::abs(dx) > GetSystemMetricsForDpi(SM_CXDRAG, dpi_) ||
             std::abs(dy) > GetSystemMetricsForDpi(SM_CYDRAG, dpi_))) {
            dragging_ = true;
            pressed_  = kNoSector;
            hover_    = kNoSector;
            Render();
        }
        if (dragging_) {
            for (auto& p : panels_) p.Hide();
            SetWindowPos(hwnd_, nullptr, downWindowPos_.x + dx, downWindowPos_.y + dy,
                         0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
            return;
        }
    }

    if (!trackingLeave_) {
        TRACKMOUSEEVENT tme{};
        tme.cbSize    = sizeof(tme);
        tme.dwFlags   = TME_LEAVE;
        tme.hwndTrack = hwnd_;
        trackingLeave_ = TrackMouseEvent(&tme) != FALSE;
    }
    SetHover(HitTest(pt));
}

void ButtonWindow::OnLButtonDown(POINT pt) {
    tip_.Hide();
    focus_     = kNoSector;
    mouseDown_ = true;
    dragging_  = false;
    GetCursorPos(&downScreen_);
    RECT wr{};
    GetWindowRect(hwnd_, &wr);
    downWindowPos_ = {wr.left, wr.top};

    pressed_ = HitTest(pt);
    hover_   = pressed_;
    SetCapture(hwnd_);
    Render();
}

void ButtonWindow::OnLButtonUp(POINT pt) {
    if (!mouseDown_) return;
    const bool wasDragging = dragging_;
    const int  pressed     = pressed_;

    mouseDown_ = false;
    dragging_  = false;
    pressed_   = kNoSector;
    ReleaseCapture();

    const int under = HitTest(pt);
    hover_ = under;
    Render();

    if (wasDragging) SavePosition();
    if (!wasDragging && pressed >= 0 && pressed < numSectors_ && under == pressed)
        OnSectorClicked(pressed);
}

std::wstring ButtonWindow::SectorLabel(int sector) const {
    if (sector == trash_) return L"Papelera";
    if (sectorNames_[sector][0]) return sectorNames_[sector];
    return L"Rack " + std::to_wstring(sector + 1);
}

void ButtonWindow::OnSectorClicked(int sector, bool keyboard) {
    if (sector == trash_) {
        OpenTrash();
        return;
    }
    RackPanel& panel = panels_[sector];
    if (keyboard && panel.IsVisible()) {
        panel.FocusKeyboard();
        return;
    }
    if (!keyboard) {
        clicked_ = sector;
        if (focus_ != kNoSector) { // manda lo último que se ha usado: el ratón
            focus_ = kNoSector;
            Render();
        }
    }
    if (panel.IsVisible()) {
        panel.Hide();
        return;
    }
    OpenRack(sector);
    if (keyboard) panel.FocusKeyboard();
}

void ButtonWindow::OpenRack(int sector) {
    RackPanel& panel = panels_[sector];
    panel.Open(sector, dpi_, SectorColor(sector), SectorMidAngle(sector),
               sectorNames_[sector]);
    PlacePanel(panel, true);
    panel.Show();
}

// ---------------------------------------------------------------------------
// Soltar archivos sobre el botón
// ---------------------------------------------------------------------------

HRESULT ButtonWindow::QueryInterface(REFIID riid, void** ppv) {
    if (riid == IID_IUnknown || riid == IID_IDropTarget) {
        *ppv = static_cast<IDropTarget*>(this);
        return S_OK;
    }
    *ppv = nullptr;
    return E_NOINTERFACE;
}

DWORD ButtonWindow::DropEffectAt(int sector, DWORD allowed) const {
    if (!dropData_ || sector < 0 || sector >= numSectors_) return DROPEFFECT_NONE;
    if (sector != trash_) return panels_[sector].EffectFor(dropData_) & allowed;
    if (confirmingTrash_ || !RackPanel::HasFiles(dropData_)) return DROPEFFECT_NONE;
    // Lo que solo se puede copiar (p. ej., desde un navegador) no se puede tirar.
    const RackPanel* source = RackPanel::DragSource();
    return (source && source->DragsReference() ? DROPEFFECT_LINK : DROPEFFECT_MOVE) & allowed;
}

void ButtonWindow::SetDropHover(int sector, DWORD effect) {
    if (effect == DROPEFFECT_NONE) sector = kNoSector;
    if (dropHover_ && sector == hover_) return;
    dropHover_ = true;
    hover_ = sector;
    Render();
    if (sector == kNoSector) {
        tip_.Hide();
        return;
    }
    RECT wr{};
    GetWindowRect(hwnd_, &wr);
    const std::wstring text = sector == trash_            ? L"Enviar a la papelera"
                              : effect == DROPEFFECT_LINK ? L"Pasar a " + SectorLabel(sector)
                                                          : L"Mover a " + SectorLabel(sector);
    tip_.Show(text.c_str(), wr, dpi_, SectorColor(sector));
}

void ButtonWindow::EndDropHover() {
    if (dropData_) dropData_->Release();
    dropData_  = nullptr;
    dropHover_ = false;
    hover_     = kNoSector;
    tip_.Hide();
    Render();
}

HRESULT ButtonWindow::DragEnter(IDataObject* data, DWORD keys, POINTL pt, DWORD* effect) {
    if (dropData_) dropData_->Release();
    dropData_ = data;
    if (dropData_) dropData_->AddRef();
    return DragOver(keys, pt, effect);
}

HRESULT ButtonWindow::DragOver(DWORD, POINTL pt, DWORD* effect) {
    POINT client{pt.x, pt.y};
    ScreenToClient(hwnd_, &client);
    const int sector = HitTest(client);
    *effect = DropEffectAt(sector, *effect);
    SetDropHover(sector, *effect);
    return S_OK;
}

HRESULT ButtonWindow::DragLeave() {
    EndDropHover();
    return S_OK;
}

HRESULT ButtonWindow::Drop(IDataObject* data, DWORD keys, POINTL pt, DWORD* effect) {
    POINT client{pt.x, pt.y};
    ScreenToClient(hwnd_, &client);
    const int   sector = HitTest(client);
    const DWORD result = DropEffectAt(sector, *effect);
    EndDropHover();
    *effect = DROPEFFECT_NONE;
    if (result == DROPEFFECT_NONE) return S_OK;

    if (sector == trash_) {
        // Se confirma después de terminar el arrastre, para no dejar bloqueada la ventana
        // de origen. Se responde "nada" para que el origen no borre el archivo por su cuenta.
        trashPaths_ = Trash::Paths(data);
        trashFrom_  = RackPanel::DragSource();
        trashFromReference_ = trashFrom_ && trashFrom_->DragsReference();
        if (!trashPaths_.empty()) PostMessageW(hwnd_, kMsgTrash, 0, 0);
        return S_OK;
    }

    // El rack se abre para que se vea dónde ha ido a parar.
    if (!panels_[sector].IsVisible()) OpenRack(sector);
    clicked_ = sector;
    DWORD entered = result;
    panels_[sector].DragEnter(data, keys, pt, &entered);
    *effect = result;
    return panels_[sector].Drop(data, keys, pt, effect);
}

void ButtonWindow::SendToTrash() {
    const std::vector<std::wstring> paths = std::move(trashPaths_);
    trashPaths_.clear();
    if (paths.empty() || confirmingTrash_) return;
    RackPanel* const from = trashFrom_;
    confirmingTrash_ = true;
    if (Trash::Confirm(hwnd_, paths, trashFromReference_)) Trash::Send(hwnd_, paths);
    confirmingTrash_ = false;
    if (!from) return;
    for (const auto& path : paths)
        if (!Config::PathExists(path)) from->WatchMove(path); // lo quita de su rack
}

void ButtonWindow::OpenTrash() const {
    ShellExecuteW(hwnd_, L"open", L"shell:RecycleBinFolder", nullptr, nullptr, SW_SHOWNORMAL);
}

// ---------------------------------------------------------------------------
// Colocación de paneles
// ---------------------------------------------------------------------------

RECT ButtonWindow::WorkArea() const {
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromWindow(hwnd_, MONITOR_DEFAULTTONEAREST), &mi);
    return mi.rcWork;
}

// Coloca un panel recién abierto (isNew) o que ha cambiado de tamaño. Si cabe en
// algún hueco, los demás no se mueven; si no, se recolocan todos.
void ButtonWindow::PlacePanel(RackPanel& panel, bool isNew) {
    std::vector<RackPanel*> open;
    for (RackPanel* p : openOrder_)
        if (p != &panel && p->IsVisible()) open.push_back(p);

    RECT button{};
    GetWindowRect(hwnd_, &button);
    const RECT area = WorkArea();
    std::vector<RECT> obstacles{button};
    for (const RackPanel* p : open) obstacles.push_back(p->Bounds());

    open.push_back(&panel);
    openOrder_ = open;

    const int wanted = panel.WantedRows();
    for (int rows = wanted; rows >= std::min(wanted, 2); --rows) {
        const SIZE  size = panel.SizeForRows(rows);
        const POINT pref = isNew ? panel.NaturalPosition(size, button)
                                 : panel.ResizedPosition(size);
        POINT pos{};
        if (PanelLayout::FindFree(size, pref, area, obstacles, pos)) {
            panel.Place(pos, rows);
            return;
        }
    }
    ArrangeAll(std::move(open));
}

// Recoloca todos los paneles desde cero. Si no caben, reduce las filas visibles
// (el resto queda accesible con la rueda) y, en último caso, cierra el más antiguo.
void ButtonWindow::ArrangeAll(std::vector<RackPanel*> panels) {
    RECT button{};
    GetWindowRect(hwnd_, &button);
    const RECT area = WorkArea();

    for (; !panels.empty(); panels.erase(panels.begin())) {
        for (int cap = RackPanel::kMaxRows; cap >= 1; --cap) {
            // Primero cerca de su sector; si no caben, compactados desde la esquina.
            for (const bool compact : {false, true}) {
                std::vector<RECT>  obstacles{button};
                std::vector<POINT> positions;
                for (const RackPanel* p : panels) {
                    const SIZE  size = p->SizeForRows(std::min(cap, p->WantedRows()));
                    const POINT pref = compact ? POINT{area.left, area.top}
                                               : p->NaturalPosition(size, button);
                    POINT pos{};
                    if (!PanelLayout::FindFree(size, pref, area, obstacles, pos)) break;
                    positions.push_back(pos);
                    obstacles.push_back(PanelLayout::MakeRect(pos, size));
                }
                if (positions.size() != panels.size()) continue;
                for (size_t i = 0; i < panels.size(); ++i)
                    panels[i]->Place(positions[i], std::min(cap, panels[i]->WantedRows()));
                openOrder_ = std::move(panels);
                return;
            }
        }
        if (panels.size() == 1) {
            // Pantalla diminuta: ni uno solo cabe sin tapar el botón.
            panels[0]->Place({area.left, area.top}, 1);
            openOrder_ = std::move(panels);
            return;
        }
        panels.front()->Hide();
    }
}

void ButtonWindow::RearrangeOpenPanels() {
    std::vector<RackPanel*> open;
    for (RackPanel* p : openOrder_)
        if (p->IsVisible()) open.push_back(p);
    ArrangeAll(std::move(open));
}

void ButtonWindow::ShowContextMenu(POINT screenPt) {
    HMENU menu = CreatePopupMenu();
    if (!menu) return;
    tip_.Hide();

    POINT pt = screenPt;
    ScreenToClient(hwnd_, &pt);
    const int  sector   = HitTest(pt);
    const bool onSector = sector >= 0 && sector < numSectors_;
    if (onSector) {
        if (sector == trash_) AppendMenuW(menu, MF_STRING, kCmdTrash, L"Abrir papelera");
        else                  AppendMenuW(menu, MF_STRING, kCmdRename, L"Cambiar nombre…");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    }
    AppendMenuW(menu, MF_STRING, kCmdOptions, L"Opciones…");
    AppendMenuW(menu, MF_STRING, kCmdExit, L"Salir");

    SetForegroundWindow(hwnd_);
    const UINT cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_NONOTIFY,
                                    screenPt.x, screenPt.y, 0, hwnd_, nullptr);
    DestroyMenu(menu);
    PostMessageW(hwnd_, WM_NULL, 0, 0);

    if (cmd == kCmdExit) {
        DestroyWindow(hwnd_);
    } else if (cmd == kCmdTrash) {
        OpenTrash();
    } else if (cmd == kCmdOptions) {
        OpenOptions();
    } else if (cmd == kCmdRename && onSector) {
        if (!panels_[sector].IsVisible()) OnSectorClicked(sector);
        panels_[sector].BeginRename();
    }
}

// ---------------------------------------------------------------------------
// Mensajes
// ---------------------------------------------------------------------------

LRESULT CALLBACK ButtonWindow::WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    ButtonWindow* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
        self = static_cast<ButtonWindow*>(cs->lpCreateParams);
        self->hwnd_ = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    } else {
        self = reinterpret_cast<ButtonWindow*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }
    return self ? self->HandleMessage(msg, wp, lp) : DefWindowProcW(hwnd, msg, wp, lp);
}

LRESULT ButtonWindow::HandleMessage(UINT msg, WPARAM wp, LPARAM lp) {
    switch (msg) {
    case WM_MOUSEMOVE:
        OnMouseMove({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
        return 0;

    case WM_MOUSELEAVE:
        trackingLeave_ = false;
        if (!mouseDown_) SetHover(kNoSector);
        return 0;

    case WM_LBUTTONDOWN:
        OnLButtonDown({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
        return 0;

    case WM_LBUTTONUP:
        OnLButtonUp({GET_X_LPARAM(lp), GET_Y_LPARAM(lp)});
        return 0;

    case WM_LBUTTONDBLCLK: {
        const POINT pt = {GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (HitTest(pt) == kCenter) {
            // Preparar estado para el WM_LBUTTONUP que vendrá después.
            mouseDown_ = true;
            dragging_  = false;
            GetCursorPos(&downScreen_);
            RECT wr{};
            GetWindowRect(hwnd_, &wr);
            downWindowPos_ = {wr.left, wr.top};
            pressed_ = kCenter;
            SetCapture(hwnd_);
            OpenOptions();
        } else {
            OnLButtonDown(pt);
        }
        return 0;
    }

    case WM_CAPTURECHANGED:
        if (mouseDown_) {
            if (dragging_) SavePosition(); // arrastre interrumpido
            mouseDown_ = false;
            dragging_  = false;
            pressed_   = kNoSector;
            Render();
        }
        return 0;

    case WM_CONTEXTMENU: {
        POINT pt{GET_X_LPARAM(lp), GET_Y_LPARAM(lp)};
        if (lp == -1) {
            pt = TargetPoint(focus_);
            ClientToScreen(hwnd_, &pt);
        }
        ShowContextMenu(pt);
        return 0;
    }

    case WM_KEYDOWN:
        if (OnKeyDown(wp)) return 0;
        break;

    case WM_KILLFOCUS:
        if (focus_ != kNoSector) {
            focus_ = kNoSector;
            Render();
        }
        return 0;

    case WM_HOTKEY:
    case kMsgActivate:
        Activate();
        return 0;

    case WM_WINDOWPOSCHANGING: {
        // Al hacer clic, Windows subiría el botón: se mantiene siempre en su sitio.
        auto* pos = reinterpret_cast<WINDOWPOS*>(lp);
        if (!placing_ && !(pos->flags & SWP_NOZORDER)) {
            if (onTop_ || raised_)  pos->hwndInsertAfter = HWND_TOPMOST;
            else if (overDesktop_)  pos->flags |= SWP_NOZORDER;
            else                    pos->hwndInsertAfter = HWND_BOTTOM;
        }
        return 0;
    }

    case WM_TIMER:
        if (wp == kDesktopTimer) SyncWithDesktop();
        return 0;

    case WM_DPICHANGED: {
        dpi_ = HIWORD(wp);
        UpdateMetrics();
        const RECT* suggested = reinterpret_cast<const RECT*>(lp);
        SetWindowPos(hwnd_, nullptr, suggested->left, suggested->top, 0, 0,
                     SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
        Render();
        for (auto& p : panels_)
            if (p.IsVisible()) p.SetDpi(dpi_); // los demás lo toman al abrirse
        RearrangeOpenPanels();
        return 0;
    }

    case WM_DISPLAYCHANGE:
        KeepOnScreen();
        RearrangeOpenPanels();
        return 0;

    case WM_SETTINGCHANGE:
        if (wp == SPI_SETWORKAREA) RearrangeOpenPanels();
        return 0;

    case kMsgTrash:
        SendToTrash();
        return 0;

    case WM_DESTROY:
        RevokeDragDrop(hwnd_);
        Access::Clear(hwnd_);
        PostQuitMessage(0);
        return 0;

    case WM_NCDESTROY:
        SetWindowLongPtrW(hwnd_, GWLP_USERDATA, 0);
        hwnd_ = nullptr;
        return 0;
    }
    return DefWindowProcW(hwnd_, msg, wp, lp);
}
