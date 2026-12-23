#pragma once

#include "config/BalanceConfig.h"
#include "core/Activity.h"
#include "core/Character.h"
#include "core/Rng.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemRegistry.h"
#include "systems/AffinityProgressionEngine.h"
#include "systems/AttributeProgressionEngine.h"
#include "systems/CombatStyleEngine.h"
#include "systems/CultivationEngine.h"

#include <string>
#include <vector>

namespace terra::systems {

class ItemCatalog;

// One item yield produced by a gather hour. Gathering never writes straight
// into the pack: GameSession routes these into the pending loot pile so large
// realm-scaled hauls can be taken (or left) through the loot screen.
struct GatheredYield {
    std::string itemId;
    int quantity{0};
};

struct ActivityStepResult {
    bool success{false};
    std::string message;
    std::vector<GatheredYield> gathered;
};

// Shared one-hour activity step used by the game clock. Every timed activity
// applies exactly one hour of effects per call, so stopping or interrupting can
// never replay a completed hour.
class ActivityEngine {
public:
    ActivityEngine(const registry::GameDataRegistry& data,
                   const registry::ItemRegistry& items,
                   const config::BalanceConfig& balance,
                   const ItemCatalog* catalog = nullptr);

    bool start(core::ActivityState& state, const core::Character& character,
               core::ActivityKind kind, const std::string& targetId, int totalHours,
               std::string& error, bool contractShift = false) const;
    ActivityStepResult advanceHour(core::Character& character, core::ActivityState& state,
                                   double ambientQiDensity = 1.0,
                                   double elementalFactor = 1.0);
    // One- hour gather computation using an explicit resource profile. Used by
    // normal nodes and by shoreline fishing so both share the same yield,
    // tool, weather/depletion, realm-speed, injury, and loot rules.
    ActivityStepResult gatherHour(core::Character& character, core::ActivityState& state,
                                  const std::string& itemId,
                                  const registry::ResourceNodeDefinition& resource,
                                  double ambientQiDensity = 1.0,
                                  double elementalFactor = 1.0);
    // Location resources resolved through authored explicit entries plus
    // catalog-driven gathering pools (requires a bound ItemCatalog).
    std::vector<registry::ResourceNodeDefinition> resolveLocationResources(
        const registry::LocationDefinition& location) const;

    // Work speed for a job: governing attribute / configured baseline, clamped.
    double jobEfficiency(const core::Character& character,
                         const registry::ActivityDefinition& activity) const;
    // Total work efficiency. Physical activities multiply job skill by
    // physicalLaborSpeed (realm / body); mental jobs keep only job skill.
    double workEfficiency(const core::Character& character,
                          const registry::ActivityDefinition& activity) const;
    // Estimated clock hours remaining at the character's current condition.
    int remainingHours(const core::Character& character,
                       const core::ActivityState& state) const;
    void bindRng(core::SeededRng* rng) {
        rng_ = rng;
        cultivation_.bindRng(rng);
    }

private:
    const registry::GameDataRegistry& data_;
    const registry::ItemRegistry& items_;
    const config::BalanceConfig& balance_;
    const ItemCatalog* catalog_{nullptr};
    CultivationEngine cultivation_;
    mutable core::SeededRng* rng_{nullptr};
    mutable core::SeededRng localRng_;
    core::SeededRng& rngRef() const { return rng_ != nullptr ? *rng_ : localRng_; }
    AttributeProgressionEngine progression_;
    AffinityProgressionEngine affinities_;
    CombatStyleEngine combatStyles_;
};

} // namespace terra::systems
