#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "registry/GameDataRegistry.h"
#include "systems/AffinityProgressionEngine.h"
#include "systems/CultivationEngine.h"
#include "systems/TechniqueProgressionEngine.h"

#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace terra::systems {

struct AttributeXpGain {
    std::string attributeId;
    std::string attributeName;
    // Training hours, or combat hours credited for this use.
    double creditedHours{0.0};
    // Rate x credited hours before the potential-grade growth multiplier.
    double rawExperience{0.0};
    // Experience actually added after the potential-grade growth multiplier.
    double experienceApplied{0.0};
    double valueGained{0.0};
    // True when the encounter cap limited or blocked this attribute's credit.
    bool capped{false};
};

struct AttributeProgressionResult {
    bool success{false};
    bool anyCapped{false};
    std::string message;
    std::vector<AttributeXpGain> gains;
};

// Applies technique attribute XP through the existing attribute progression
// API and tracks per-encounter combat credit separately for every attribute.
class AttributeProgressionEngine {
public:
    AttributeProgressionEngine(const registry::GameDataRegistry& data,
                               const config::BalanceConfig& balance);

    double potentialGrowthMultiplier(const core::Character& character,
                                     const std::string& attributeId) const;
    // Grade usual maximum for an attribute (average human value x grade cap).
    double usualMaximum(const core::Character& character,
                        const std::string& attributeId) const;

    // Non-mutating preview of a deliberate training session.
    AttributeProgressionResult estimateTechniqueTraining(const core::Character& character,
                                                         const std::string& techniqueId,
                                                         double hours,
                                                         double sessionMultiplier = 1.0) const;
    // Deliberate training for any learned technique (ActivityEngine checks
    // learned ownership; callers outside activities should too).
    AttributeProgressionResult trainTechnique(core::Character& character,
                                              const std::string& techniqueId,
                                              double hours,
                                              double sessionMultiplier = 1.0);
    // Insight soft-cap multiplier for deliberate technique practice. Pure
    // conditioning techniques (role "training", e.g. push_ups) return 1.0.
    double deliberateTrainingInsightFactor(const core::Character& character,
                                           const registry::TechniqueDefinition& technique) const;
    // Generic activity XP application using a rate map.
    AttributeProgressionResult trainRates(core::Character& character,
                                          const std::unordered_map<std::string, double>& rates,
                                          double hours,
                                          const std::unordered_map<std::string, double>& bodyXpShares = {});
    AttributeProgressionResult estimateRates(const core::Character& character,
                                             const std::unordered_map<std::string, double>& rates,
                                             double hours) const;

    // Start a new combat encounter, resetting every attribute's credit cap.
    void beginCombatEncounter();
    // Credit one successful combat technique use. Each attribute listed by the
    // technique receives up to the configured per-use hours, limited by that
    // attribute's remaining encounter allowance.
    AttributeProgressionResult awardCombatTechnique(core::Character& character,
                                                    const std::string& techniqueId);
    double creditedCombatHours(const std::string& attributeId) const;
    double remainingCombatHours(const std::string& attributeId) const;
    double combatHourCap() const { return balance_.cultivation.combatTechniqueXpAttributeHourCap; }

    static std::string formatGains(const AttributeProgressionResult& result);
    std::optional<registry::TechniqueDefinition> resolveTechnique(
        const core::Character& character, const std::string& techniqueId) const {
        return techniqueProgression_.resolveTechnique(character, techniqueId);
    }

private:
    double estimateValueGain(const core::AttributeState& state, double experienceApplied,
                             double usualMaximum) const;
    void appendEstimate(const registry::TechniqueDefinition& technique, double hours,
                        const core::Character& character, AttributeProgressionResult& result) const;

    const registry::GameDataRegistry& data_;
    const config::BalanceConfig& balance_;
    CultivationEngine cultivation_;
    TechniqueProgressionEngine techniqueProgression_;
    AffinityProgressionEngine affinityProgression_;
    std::unordered_map<std::string, double> combatHoursByAttribute_;
};

// Short human-readable rate list used by technique-detail panels.
std::string techniqueXpRatesText(const registry::GameDataRegistry& data,
                                 const registry::TechniqueDefinition& technique);

} // namespace terra::systems
