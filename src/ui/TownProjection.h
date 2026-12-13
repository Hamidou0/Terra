#pragma once

#include <algorithm>
#include <cmath>

namespace terra::ui {

// Presentation-only geometry for the town map. No ImGui types and no domain
// state live here, so the maths can be unit-tested headlessly and shared by the
// flat and isometric renderers.
struct TownPoint {
    float x{0.0f};
    float y{0.0f};
};

enum class TownViewMode {
    Flat,
    Isometric
};

struct TownProjection {
    TownViewMode mode{TownViewMode::Flat};
    // Base sizes in "world" pixels before camera zoom.
    float flatCell{30.0f};
    float tileWidth{56.0f};
    float tileHeight{28.0f};
    // Canvas top-left in screen space.
    TownPoint origin{0.0f, 0.0f};
    // Camera pan in screen pixels.
    TownPoint pan{0.0f, 0.0f};
    float zoom{1.0f};

    TownPoint worldToScreen(TownPoint point) const {
        return {origin.x + pan.x + point.x * zoom,
                origin.y + pan.y + point.y * zoom};
    }

    TownPoint screenToWorld(TownPoint point) const {
        const float safeZoom = zoom > 1.0e-6f ? zoom : 1.0f;
        return {(point.x - origin.x - pan.x) / safeZoom,
                (point.y - origin.y - pan.y) / safeZoom};
    }

    // Centre of a grid cell in world space. The float overload is used for
    // the tweened avatar between two cells.
    TownPoint cellCenterWorld(int x, int y) const {
        return cellCenterWorld(static_cast<float>(x), static_cast<float>(y));
    }

    TownPoint cellCenterWorld(float x, float y) const {
        if (mode == TownViewMode::Flat)
            return {(x + 0.5f) * flatCell, (y + 0.5f) * flatCell};
        return {(x - y) * tileWidth * 0.5f, (x + y) * tileHeight * 0.5f};
    }

    TownPoint cellCenterScreen(int x, int y) const {
        return worldToScreen(cellCenterWorld(x, y));
    }

    // Corner of a grid vertex (used for whole-building footprints).
    TownPoint gridVertexWorld(int gx, int gy) const {
        if (mode == TownViewMode::Flat)
            return {static_cast<float>(gx) * flatCell, static_cast<float>(gy) * flatCell};
        return {(static_cast<float>(gx) - static_cast<float>(gy)) * tileWidth * 0.5f,
                (static_cast<float>(gx) + static_cast<float>(gy)) * tileHeight * 0.5f};
    }

    // Top-face quad in world space. Flat quads are TL, TR, BR, BL; diamonds
    // are top, right, bottom, left.
    void cellQuadWorld(int x, int y, TownPoint out[4]) const {
        if (mode == TownViewMode::Flat) {
            const float x0 = static_cast<float>(x) * flatCell;
            const float y0 = static_cast<float>(y) * flatCell;
            out[0] = {x0, y0};
            out[1] = {x0 + flatCell, y0};
            out[2] = {x0 + flatCell, y0 + flatCell};
            out[3] = {x0, y0 + flatCell};
            return;
        }
        const TownPoint center = cellCenterWorld(x, y);
        out[0] = {center.x, center.y - tileHeight * 0.5f};
        out[1] = {center.x + tileWidth * 0.5f, center.y};
        out[2] = {center.x, center.y + tileHeight * 0.5f};
        out[3] = {center.x - tileWidth * 0.5f, center.y};
    }

    void cellQuadScreen(int x, int y, TownPoint out[4]) const {
        TownPoint world[4];
        cellQuadWorld(x, y, world);
        for (int i = 0; i < 4; ++i) out[i] = worldToScreen(world[i]);
    }

    // Inverse of the ground-plane projection. Returns false only for a
    // degenerate camera; callers still need to bounds-check the result.
    bool screenToCell(TownPoint screen, int& x, int& y) const {
        const TownPoint world = screenToWorld(screen);
        if (mode == TownViewMode::Flat) {
            if (flatCell <= 1.0e-6f) return false;
            x = static_cast<int>(std::floor(world.x / flatCell));
            y = static_cast<int>(std::floor(world.y / flatCell));
            return true;
        }
        if (tileWidth <= 1.0e-6f || tileHeight <= 1.0e-6f) return false;
        const float fx = world.x / tileWidth + world.y / tileHeight;
        const float fy = world.y / tileHeight - world.x / tileWidth;
        // The diamond maps to a square centred on the cell index, so round to
        // the nearest integer rather than flooring.
        x = static_cast<int>(std::floor(fx + 0.5f));
        y = static_cast<int>(std::floor(fy + 0.5f));
        return true;
    }

    static bool pointInQuad(TownPoint point, const TownPoint quad[4]) {
        int sign = 0;
        for (int i = 0; i < 4; ++i) {
            const TownPoint a = quad[i];
            const TownPoint b = quad[(i + 1) % 4];
            const float cross = (b.x - a.x) * (point.y - a.y) -
                (b.y - a.y) * (point.x - a.x);
            if (std::abs(cross) <= 1.0e-5f) continue;
            const int current = cross > 0.0f ? 1 : -1;
            if (sign == 0) sign = current;
            else if (sign != current) return false;
        }
        return true;
    }
};

} // namespace terra::ui
