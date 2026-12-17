// Logo.h - Logotipo de Rack dibujado como vector.
// Geometría de logoRack.svg (24 unidades) y logoRack-16px.svg (16 unidades).
#pragma once
#include "Win32.h"
#include <cmath>

namespace Logo {

inline void StrokeFrame(Gdiplus::Graphics& g, const Gdiplus::Pen& pen,
                        float x, float y, float side, float radius) {
    const float d = 2.f * radius, e = x + side - d, f = y + side - d;
    Gdiplus::GraphicsPath path;
    path.AddArc(x, y, d, d, 180.f, 90.f);
    path.AddArc(e, y, d, d, 270.f, 90.f);
    path.AddArc(e, f, d, d, 0.f, 90.f);
    path.AddArc(x, f, d, d, 90.f, 90.f);
    path.CloseFigure();
    g.DrawPath(&pen, &path);
}

// Versión detallada: lienzo de 24 unidades con esquina en (x, y).
inline void Draw24(Gdiplus::Graphics& g, float x, float y, float unit, Gdiplus::Color color) {
    using namespace Gdiplus;
    const GraphicsState state = g.Save();
    g.TranslateTransform(x, y);
    g.ScaleTransform(unit, unit);
    const Pen pen(color, 2.f);
    const SolidBrush fill(color);
    StrokeFrame(g, pen, 3.f, 3.f, 18.f, 2.5f);
    g.FillRectangle(&fill, 4.f, 11.f, 16.f, 2.f);
    g.FillRectangle(&fill, 6.f, 5.f, 2.f, 6.f);
    g.FillRectangle(&fill, 9.f, 7.f, 2.f, 4.f);
    const PointF book[] = {{12.5f, 11.f}, {14.8f, 11.f}, {18.1f, 6.1f}, {16.2f, 4.9f}};
    g.FillPolygon(&fill, book, 4);
    g.FillRectangle(&fill, 13.f, 15.f, 5.f, 5.f);
    g.Restore(state);
}

// Versión simplificada para tamaños pequeños: lienzo de 16 unidades.
inline void Draw16(Gdiplus::Graphics& g, float x, float y, float unit, Gdiplus::Color color) {
    using namespace Gdiplus;
    const GraphicsState state = g.Save();
    g.TranslateTransform(x, y);
    g.ScaleTransform(unit, unit);
    const Pen pen(color, 1.f);
    const SolidBrush fill(color);
    StrokeFrame(g, pen, 1.5f, 1.5f, 13.f, 1.5f);
    g.FillRectangle(&fill, 2.f, 7.f, 12.f, 1.f);
    g.FillRectangle(&fill, 3.f, 3.f, 1.f, 4.f);
    g.FillRectangle(&fill, 5.f, 4.f, 1.f, 3.f);
    const PointF book[] = {{7.2f, 7.f}, {8.5f, 7.f}, {10.9f, 3.4f}, {9.8f, 2.7f}};
    g.FillPolygon(&fill, book, 4);
    g.FillRectangle(&fill, 8.f, 10.f, 4.f, 4.f);
    g.Restore(state);
}

// Dibuja el logo centrado en (cx, cy). `scale` combina el escalado del monitor y el tamaño
// del botón (1 = botón mediano a 96 ppp). Cerca de 1 se usa la versión pequeña ajustada a
// píxeles enteros, para que no salga borrosa; por debajo hay que reducirla para que quepa.
inline void DrawCentered(Gdiplus::Graphics& g, float cx, float cy, float scale,
                         Gdiplus::Color color) {
    constexpr float kSideDip = 14.f; // lado del marco
    if (scale < 1.f) {
        Draw16(g, cx - 8.f * scale, cy - 8.f * scale, scale, color);
    } else if (scale < 1.25f) {
        Draw16(g, std::round(cx - 8.f), std::round(cy - 8.f), 1.f, color);
    } else {
        const float unit = kSideDip * scale / 20.f;
        Draw24(g, cx - 12.f * unit, cy - 12.f * unit, unit, color);
    }
}

} // namespace Logo
