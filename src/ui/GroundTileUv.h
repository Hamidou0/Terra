#pragma once

#include <imgui.h>

namespace terra::ui {

// Current 64x32 diamond ground/terrain tiles carry transparent rows 0/31 and
// columns 0-1/62-63. Isometric cell quads use the inscribed diamond UVs below
// so nearest sampling stays inside the opaque region and never exposes the
// canvas as a dark seam grid. Mirroring is applied inside the safe bounds.
inline ImVec2 diamondGroundUv(int corner, bool mirrorU, bool mirrorV) {
    constexpr float uMin = 2.5f / 64.0f;
    constexpr float uMax = 61.5f / 64.0f;
    constexpr float vMin = 1.5f / 32.0f;
    constexpr float vMax = 30.5f / 32.0f;
    constexpr float uMid = (uMin + uMax) * 0.5f;
    constexpr float vMid = (vMin + vMax) * 0.5f;
    float u = uMid;
    float v = vMid;
    switch (corner) {
    case 0: u = uMid; v = vMin; break; // top
    case 1: u = uMax; v = vMid; break; // right
    case 2: u = uMid; v = vMax; break; // bottom
    default: u = uMin; v = vMid; break; // left
    }
    if (mirrorU) u = uMin + uMax - u;
    if (mirrorV) v = vMin + vMax - v;
    return ImVec2(u, v);
}

} // namespace terra::ui
