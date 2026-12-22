#pragma once

#include "core/GameState.h"
#include "core/Inventory.h"

#include <string>
#include <vector>

namespace terra::systems {

struct FireOutcome {
    std::string resultItemId;
    int quantity{0};
    bool underdone{false};
    bool transformed{false};
    bool destroyed{false};
};

// Deterministic campfire transformation rules shared by ticks, take-out,
// previews, and tests. All durations are game-world minutes.
class FireSystem {
public:
    static double worldMinutes(long long day, double hoursIntoDay);
    static std::string scrapItemId(const core::ItemDefinition& item);
    static FireOutcome classify(const core::ItemDefinition& item, int quantity,
                                double elapsedMinutes);
    // Resolves every batch whose scheduled duration has elapsed. Auto-resolved
    // batches classify with their planned duration, not the delayed tick sample.
    static int resolveDue(core::FireState& fire, double nowMinutes,
                          const std::unordered_map<std::string, core::ItemDefinition>& items);
    static bool resolveEarly(core::FireState& fire, const std::string& batchId,
                             double nowMinutes,
                             const std::unordered_map<std::string, core::ItemDefinition>& items);
    static std::string fireIdForCamp(const std::string& areaId, int x, int y);
    static std::string fireIdForHearth(const std::string& townId,
                                       const std::string& buildingId);
};

} // namespace terra::systems
