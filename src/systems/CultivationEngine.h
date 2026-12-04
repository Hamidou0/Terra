#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "core/Cultivation.h"
#include "registry/GameDataRegistry.h"

#include <string>

namespace terra::systems {

// Permanent method talent rolls. The fallback is deterministic (range midpoint)
// so older saves migrate without rerolling every load.
double methodTalentFallback(const config::BalanceConfig& balance, const std::string& grade);
double rollMethodTalent(const config::BalanceConfig& balance, const std::string& grade);

class CultivationEngine {
public:
    CultivationEngine(const registry::GameDataRegistry& data, const config::BalanceConfig& balance)
        : data_(data), balance_(balance) {}

    bool switchActiveMethod(terra::core::Character& character, const std::string& methodId);
    terra::core::CultivationResult meditate(terra::core::Character& character,
                                            terra::core::CultivationState& state,
                                            double hours,
                                            double ambientQiDensity);
    // Non-mutating preview of the actual gains a meditation would produce.
    terra::core::CultivationResult estimateMeditation(const terra::core::Character& character,
                                                      const terra::core::CultivationState& state,
                                                      double hours,
                                                      double ambientQiDensity) const;
    double restoreQi(terra::core::Character& character, double elapsedHours, bool inCombat);
    double calculateQiRecoveryPerDay(const terra::core::Character& character) const;
    terra::core::CultivationResult attemptBreakthrough(terra::core::Character& character,
                                                       terra::core::CultivationState& state);
    double nextBreakthroughCost(const terra::core::CultivationState& state) const;
    // Multipliers previewed for the next successful transition. Minor-stage
    // transitions retain the current realm's Qi growth multiplier and apply no
    // realm-wide core-attribute multiplication.
    double currentQiGrowthMultiplier(const terra::core::CultivationState& state) const;
    double nextQiGrowthMultiplier(const terra::core::CultivationState& state) const;
    double nextCoreAttributeMultiplier(const terra::core::CultivationState& state) const;
    double effectiveBreakthroughDifficulty(const terra::core::CultivationState& state) const;
    double breakthroughChance(const terra::core::Character& character,
                              const terra::core::CultivationState& state) const;
    const terra::registry::RealmStageDefinition* currentStage(const terra::core::CultivationState& state) const;
    const terra::registry::RealmStageDefinition* nextStage(const terra::core::CultivationState& state,
                                                           std::string* nextRealmId = nullptr,
                                                           int* nextStageIndex = nullptr) const;
    const terra::registry::RealmDefinition* realmFor(const std::string& realmId) const;
    const terra::registry::RealmDefinition* currentRealm(const terra::core::CultivationState& state) const;
    double trainAttribute(terra::core::Character& character, const std::string& attributeId,
                          double experience, double gradeGrowthMultiplier) const;

private:
    const terra::core::CultivationMethodState* activeMethod(
        const terra::core::CultivationState& state) const;
    double activeMethodTalent(const terra::core::CultivationState& state) const;
    double cultivationTalentMultiplier(const terra::core::CultivationState& state) const;

    const registry::GameDataRegistry& data_;
    const config::BalanceConfig& balance_;
};

} // namespace terra::systems
