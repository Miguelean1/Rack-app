#include "NameTip.h"
#include "Theme.h"

#include <cmath>

namespace {
constexpr wchar_t kClass[] = L"Rack.NameTip";
}

NameTip::~NameTip() {
    if (hwnd_ && IsWindow(hwnd_)) DestroyWindow(hwnd_);
}

void NameTip::Hide() {
    if (hwnd_) ShowWindow(hwnd_, SW_HIDE);
}

void NameTip::Show(const wchar_t* text, const RECT& anchor, UINT dpi, COLORREF accent) {
    using namespace Gdiplus;
    if (!hwnd_) {
        const HINSTANCE instance = GetModuleHandleW(nullptr);
        WNDCLASSEXW wc{};
        wc.cbSize        = sizeof(wc);
        wc.lpfnWndProc   = DefWindowProcW;
        wc.hInstance     = instance;
        wc.lpszClassName = kClass;
        RegisterClassExW(&wc); // si ya existe, ignorar error
        hwnd_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE |
                                WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
                                kClass, L"", WS_POPUP, 0, 0, 1, 1,
                                nullptr, nullptr, instance, nullptr);
        if (!hwnd_) return;
    }

    const float scale = static_cast<float>(dpi) / 96.f;
    const FontFamily family(L"Segoe UI Semibold");
    const Font font(&family, 13.f * scale, FontStyleRegular, UnitPixel);
    StringFormat fmt(StringFormatFlagsNoWrap);
    fmt.SetAlignment(StringAlignmentCenter);
    fmt.SetLineAlignment(StringAlignmentCenter);

    HDC screenDc = GetDC(nullptr);
    RectF textBox;
    {
        Graphics measure(screenDc);
        Theme::Prepare(measure);
        measure.MeasureString(text, -1, &font, PointF(0.f, 0.f), &fmt, &textBox);
    }
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    GetMonitorInfoW(MonitorFromRect(&anchor, MONITOR_DEFAULTTONEAREST), &mi);
    const RECT& wa = mi.rcWork;

    fmt.SetTrimming(StringTrimmingEllipsisCharacter);
    SIZE size{static_cast<LONG>(std::ceil(textBox.Width + 20.f * scale)),
              static_cast<LONG>(std::ceil(textBox.Height + 12.f * scale))};

    size.cx = std::min(size.cx, wa.right - wa.left);

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize        = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth       = size.cx;
    bmi.bmiHeader.biHeight      = -size.cy;
    bmi.bmiHeader.biPlanes      = 1;
    bmi.bmiHeader.biBitCount    = 32;
    bmi.bmiHeader.biCompression = BI_RGB;
    void* bits  = nullptr;
    HDC memDc   = CreateCompatibleDC(screenDc);
    HBITMAP dib = CreateDIBSection(screenDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);

    if (memDc && dib && bits) {
        HGDIOBJ old = SelectObject(memDc, dib);
        {
            Bitmap canvas(size.cx, size.cy, size.cx * 4, PixelFormat32bppPARGB,
                          static_cast<BYTE*>(bits));
            Graphics g(&canvas);
            Theme::Prepare(g);
            const RectF box(0.f, 0.f, static_cast<float>(size.cx), static_cast<float>(size.cy));
            const SolidBrush brush(Theme::Argb(Theme::kText));
            Theme::FillRound(g, box, Theme::kRadius * scale, Theme::Argb(Theme::kBg));
            Theme::StrokeRound(g, box, Theme::kRadius * scale,
                               Theme::Argb(Theme::ReadableOnDark(accent)), 1.25f * scale);
            g.DrawString(text, -1, &font, box, &fmt, &brush);
        }

        const LONG  gap = MulDiv(4, static_cast<int>(dpi), 96);
        POINT pos{(anchor.left + anchor.right - size.cx) / 2, anchor.top - gap - size.cy};
        if (pos.y < wa.top) pos.y = anchor.bottom + gap;
        pos.x = std::max(wa.left, std::min(pos.x, wa.right - size.cx));

        POINT src{0, 0};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        UpdateLayeredWindow(hwnd_, screenDc, &pos, &size, memDc, &src, 0, &blend, ULW_ALPHA);
        SelectObject(memDc, old);
        // Por encima de los paneles abiertos, que también son "siempre visibles".
        SetWindowPos(hwnd_, HWND_TOPMOST, 0, 0, 0, 0,
                     SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
    }
    if (dib)   DeleteObject(dib);
    if (memDc) DeleteDC(memDc);
    ReleaseDC(nullptr, screenDc);
}
