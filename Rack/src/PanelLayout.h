// PanelLayout.h - Geometría pura para colocar paneles sin solapes.
#pragma once
#include "Win32.h"
#include <vector>

namespace PanelLayout {

inline bool Overlap(const RECT& a, const RECT& b) {
    return a.left < b.right && b.left < a.right && a.top < b.bottom && b.top < a.bottom;
}

inline RECT MakeRect(POINT p, SIZE s) {
    return {p.x, p.y, p.x + s.cx, p.y + s.cy};
}

// Busca la posición libre más cercana a `preferred`, dentro de `area` y sin tocar
// ningún obstáculo. La posición óptima siempre tiene cada coordenada o bien en la
// preferida o bien pegada a un borde, así que basta con probar esas combinaciones.
// Devuelve false si no existe ningún hueco.
inline bool FindFree(SIZE size, POINT preferred, const RECT& area,
                     const std::vector<RECT>& obstacles, POINT& out) {
    const LONG maxX = area.right - size.cx;
    const LONG maxY = area.bottom - size.cy;
    if (maxX < area.left || maxY < area.top) return false;

    const POINT pref = {std::clamp(preferred.x, area.left, maxX),
                        std::clamp(preferred.y, area.top, maxY)};

    std::vector<LONG> xs{pref.x, area.left, maxX};
    std::vector<LONG> ys{pref.y, area.top, maxY};
    for (const RECT& o : obstacles) {
        xs.push_back(o.right);
        xs.push_back(o.left - size.cx);
        ys.push_back(o.bottom);
        ys.push_back(o.top - size.cy);
    }

    bool found = false;
    long long best = 0;
    for (LONG x : xs) {
        if (x < area.left || x > maxX) continue;
        for (LONG y : ys) {
            if (y < area.top || y > maxY) continue;
            const long long dx = x - pref.x, dy = y - pref.y;
            const long long dist = dx * dx + dy * dy;
            if (found && dist >= best) continue;
            const RECT r = MakeRect({x, y}, size);
            const bool free = std::none_of(obstacles.begin(), obstacles.end(),
                                           [&](const RECT& o) { return Overlap(r, o); });
            if (!free) continue;
            found = true;
            best  = dist;
            out   = {x, y};
        }
    }
    return found;
}

} // namespace PanelLayout
