// Theme.h - Colores y utilidades de dibujo compartidas por el panel y las opciones.
#pragma once
#include "Win32.h"

namespace Theme {

// Grafito cálido y hueso: el único color de la interfaz es el de los racks.
constexpr COLORREF kBg        = RGB( 30,  29,  27); // fondo de ventanas
constexpr COLORREF kSurface   = RGB( 44,  42,  39); // campos y botones
constexpr COLORREF kSurfaceHi = RGB( 58,  55,  51); // ratón encima
constexpr COLORREF kBorder    = RGB( 74,  70,  65);
constexpr COLORREF kText      = RGB(240, 236, 228);
constexpr COLORREF kTextMuted = RGB(168, 161, 150);
constexpr COLORREF kDanger    = RGB(232, 128, 108); // texto de acciones destructivas
// Lo elegido y la acción principal: relleno claro con texto oscuro.
constexpr COLORREF kSelected      = RGB(226, 218, 203);
constexpr COLORREF kSelectedHover = RGB(244, 238, 226);
constexpr COLORREF kOnSelected    = kBg;

// Radios de las esquinas, en DIP.
constexpr float kRadius      = 4.f; // controles y elementos
constexpr float kRadiusPanel = 8.f; // paneles

inline Gdiplus::Color Argb(COLORREF c, BYTE alpha = 255) {
    return Gdiplus::Color(alpha, GetRValue(c), GetGValue(c), GetBValue(c));
}

inline int Luminance(COLORREF c) {
    return (GetRValue(c) * 299 + GetGValue(c) * 587 + GetBValue(c) * 114) / 1000;
}

// Acabado mate: el mismo color, menos saturado y con la misma luminosidad.
inline COLORREF Matte(COLORREF c) {
    const int lum = Luminance(c);
    auto mix = [lum](int v) { return static_cast<BYTE>(v + (lum - v) * 35 / 100); };
    return RGB(mix(GetRValue(c)), mix(GetGValue(c)), mix(GetBValue(c)));
}

// Aclara los colores muy oscuros para que se distingan sobre kBg.
inline COLORREF ReadableOnDark(COLORREF c) {
    constexpr int kMinLum = 120;
    const int lum = Luminance(c);
    if (lum >= kMinLum) return c;
    const int num = kMinLum - lum, den = 255 - lum;
    auto mix = [&](int v) { return static_cast<BYTE>(v + (255 - v) * num / den); };
    return RGB(mix(GetRValue(c)), mix(GetGValue(c)), mix(GetBValue(c)));
}

inline void RoundRectPath(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& r, float radius) {
    const float d = std::min(2.f * radius, std::min(r.Width, r.Height));
    path.Reset();
    path.AddArc(r.X, r.Y, d, d, 180.f, 90.f);
    path.AddArc(r.X + r.Width - d, r.Y, d, d, 270.f, 90.f);
    path.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0.f, 90.f);
    path.AddArc(r.X, r.Y + r.Height - d, d, d, 90.f, 90.f);
    path.CloseFigure();
}

inline void FillRound(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius,
                      Gdiplus::Color color) {
    Gdiplus::GraphicsPath path;
    RoundRectPath(path, r, radius);
    Gdiplus::SolidBrush brush(color);
    g.FillPath(&brush, &path);
}

// El trazo queda por dentro del rectángulo.
inline void StrokeRound(Gdiplus::Graphics& g, Gdiplus::RectF r, float radius,
                        Gdiplus::Color color, float width, bool dashed = false) {
    r.Inflate(-width * 0.5f, -width * 0.5f);
    Gdiplus::GraphicsPath path;
    RoundRectPath(path, r, radius - width * 0.5f);
    Gdiplus::Pen pen(color, width);
    if (dashed) pen.SetDashStyle(Gdiplus::DashStyleDash);
    g.DrawPath(&pen, &path);
}

inline void Prepare(Gdiplus::Graphics& g) {
    g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
    g.SetPixelOffsetMode(Gdiplus::PixelOffsetModeHighQuality);
    g.SetInterpolationMode(Gdiplus::InterpolationModeHighQualityBicubic);
    // ClearType no es válido sobre superficies con transparencia.
    g.SetTextRenderingHint(Gdiplus::TextRenderingHintAntiAliasGridFit);
}

// Doble búfer para áreas con origen (0,0): se dibuja en Dc() y se vuelca al destruirse.
class BufferedDc {
public:
    BufferedDc(HDC target, int w, int h) : target_(target), w_(w), h_(h) {
        dc_  = CreateCompatibleDC(target);
        bmp_ = CreateCompatibleBitmap(target, w, h);
        old_ = SelectObject(dc_, bmp_);
    }
    ~BufferedDc() {
        BitBlt(target_, 0, 0, w_, h_, dc_, 0, 0, SRCCOPY);
        SelectObject(dc_, old_);
        DeleteObject(bmp_);
        DeleteDC(dc_);
    }
    BufferedDc(const BufferedDc&) = delete;
    BufferedDc& operator=(const BufferedDc&) = delete;
    HDC Dc() const { return dc_; }

private:
    HDC     target_;
    int     w_, h_;
    HDC     dc_  = nullptr;
    HBITMAP bmp_ = nullptr;
    HGDIOBJ old_ = nullptr;
};

} // namespace Theme
