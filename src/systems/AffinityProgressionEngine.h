#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "registry/GameDataRegistry.h"

#include <string>

namespace terra::systems {

struct AffinityGain {
    bool success{false};
    std::string elementId;
    std::string elementName;
    double experienceApplied{0.0};
    double previousValue{0.0};
    double value{0.0};
    double valueGained{0.0};
    double maximumValue{0.0};
    std::string message;
};

// Advances elemental affinities through use and deliberate study. Grade governs
// growth speed and the numeric ceiling; the current value scales matching
// technique output and Qi cost through TechniqueProgressionEngine.
class AffinityProgressionEngine {
public:
    AffinityProgressionEngine(const registry::GameDataRegistry& data,
                              const config::BalanceConfig& balance);

    double maximumValue(const core::AffinityState& affinity) const;
    double experienceToNextValue(const core::AffinityState& affinity) const;
    AffinityGain estimateStudy(const core::Character& character, const std::string& elementId,
                               double hours) const;
    AffinityGain study(core::Character& character, const std::string& elementId, double hours);
    AffinityGain awardCombatUse(core::Character& character,
                                const registry::TechniqueDefinition& technique);

private:
    AffinityGain apply(core::Character& character, const std::string& elementId,
                       double rawExperience, const std::string& source);
    double gradeGrowthMultiplier(const core::AffinityState& affinity) const;

    const registry::GameDataRegistry& data_;
    const config::BalanceConfig& balance_;
};

} // namespace terra::systems
