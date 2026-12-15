#pragma once

#include <imgui.h>

#include <cmath>
#include <string>
#include <vector>

namespace terra::ui {

// One drawn NPC marker in screen space, used for hover/click hit-testing.
// `order` is draw order (frontmost drawn last wins ties).
struct NpcHitCandidate {
    ImVec2 center;
    float radius{12.0f};
    std::string npcId;
    int order{0};
};

// Returns the index of the candidate whose circle contains the mouse point:
// nearest center wins, ties go to the frontmost (largest order). -1 if none.
inline int pickNpcMarker(const std::vector<NpcHitCandidate>& candidates,
                         ImVec2 mouse) {
    int best = -1;
    float bestDistance = 1.0e9f;
    for (int i = 0; i < static_cast<int>(candidates.size()); ++i) {
        const auto& candidate = candidates[static_cast<std::size_t>(i)];
        if (candidate.npcId.empty() || candidate.radius <= 0.0f) continue;
        const float distance = std::hypot(mouse.x - candidate.center.x,
                                          mouse.y - candidate.center.y);
        if (distance > candidate.radius) continue;
        if (best < 0 || distance < bestDistance ||
            (distance == bestDistance &&
             candidate.order > candidates[static_cast<std::size_t>(best)].order)) {
            best = i;
            bestDistance = distance;
        }
    }
    return best;
}

} // namespace terra::ui
