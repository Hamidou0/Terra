#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "core/Combat.h"
#include "registry/GameDataRegistry.h"
#include "systems/CultivationEngine.h"

#include <string>

namespace terra::systems {

struct TechniqueMasteryGain {
    bool success{false};
    bool leveled{false};
    bool ranked{false};
    int previousLevel{0};
    int level{0};
    int previousRank{1};
    int rank{1};
    double experienceGained{0.0};
    std::string techniqueName;
    std::string message;
};

// Owns per-character technique mastery and rank rules, and produces the
// effective combat stats used by both combat resolution and UI previews.
class TechniqueProgressionEngine {
public:
    TechniqueProgressionEngine(const registry::GameDataRegistry& data,
                               const config::BalanceConfig& balance);

    core::TechniqueMasteryState masteryFor(const core::Character& character,
                                           const registry::TechniqueDefinition& technique) const;
    double experienceToNextLevel(const core::Character& character,
                                 const core::TechniqueMasteryState& state,
                                 int maxLevel) const;
    core::CombatSkill combatSkill(const core::Character& character,
                                  const registry::TechniqueDefinition& technique) const;

    TechniqueMasteryGain awardUse(core::Character& character, const std::string& techniqueId);
    TechniqueMasteryGain awardTraining(core::Character& character, const std::string& techniqueId,
                                       double hours);

private:
    core::TechniqueMasteryState& ensureState(core::Character& character,
                                              const registry::TechniqueDefinition& technique) const;
    TechniqueMasteryGain awardExperience(core::Character& character,
                                         const registry::TechniqueDefinition& technique,
                                         double experience);

    const registry::GameDataRegistry& data_;
    const config::BalanceConfig& balance_;
    CultivationEngine cultivation_;
};

} // namespace terra::systems
