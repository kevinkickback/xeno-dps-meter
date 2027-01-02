// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <windows.h>
#include <algorithm>
#include <cmath>

namespace xeno_overlay {
constexpr int PositionUnits = 10000;
struct Settings {
    int zoom = 100;
    int u = 0, v = PositionUnits;
    bool custom = false;
};
struct Geometry {
    RECT viewport{};
    int width = 0, height = 0;
    double scale = 0;
    POINT position{}; // Client coordinates, including the viewport origin.
};
inline RECT Viewport(RECT client, bool keepAspect) {
    const LONG width = (std::max)(0L, client.right - client.left);
    const LONG height = (std::max)(0L, client.bottom - client.top);
    const LONG w = keepAspect ? (std::min<LONG>)(width, MulDiv(height, 16, 9)) : width;
    const LONG h = keepAspect ? (std::min<LONG>)(height, MulDiv(width, 9, 16)) : height;
    return {client.left + (width - w) / 2, client.top + (height - h) / 2,
            client.left + (width + w) / 2, client.top + (height + h) / 2};
}
inline Geometry Calculate(RECT viewport, int logicalWidth, int logicalHeight, const Settings& settings) {
    Geometry g{viewport};
    const int w = viewport.right - viewport.left, h = viewport.bottom - viewport.top;
    if (w <= 0 || h <= 0 || logicalWidth <= 0 || logicalHeight <= 0) return g;
    g.scale = (std::min)({1.2 * h / 1080.0 * std::clamp(settings.zoom, 60, 160) / 100.0,
                         double(w) / logicalWidth, double(h) / logicalHeight});
    g.width = std::clamp(int(std::lround(logicalWidth * g.scale)), 1, w);
    g.height = std::clamp(int(std::lround(logicalHeight * g.scale)), 1, h);
    const int travelX = w - g.width, travelY = h - g.height;
    const int inset = int(std::lround(16 * h / 1080.0));
    g.position = {viewport.left + (settings.custom ? MulDiv(travelX, std::clamp(settings.u, 0, PositionUnits), PositionUnits)
                                                 : (std::min)(inset, travelX)),
                  viewport.top + (settings.custom ? MulDiv(travelY, std::clamp(settings.v, 0, PositionUnits), PositionUnits)
                                                  : (std::max)(0, travelY - inset))};
    return g;
}
inline void Place(Settings& settings, const Geometry& g, POINT position) {
    const int x = g.viewport.right - g.viewport.left - g.width;
    const int y = g.viewport.bottom - g.viewport.top - g.height;
    // A temporary fit clamp must not erase a saved anchor on a collapsed axis.
    if (x > 0) settings.u = MulDiv(std::clamp(int(position.x - g.viewport.left), 0, x), PositionUnits, x);
    if (y > 0) settings.v = MulDiv(std::clamp(int(position.y - g.viewport.top), 0, y), PositionUnits, y);
    settings.custom = true;
}
}
