#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "core/Cultivation.h"
#include "core/Rng.h"
#include "registry/GameDataRegistry.h"

#include <string>

namespace terra::systems {

// Permanent method talent rolls. The fallback is deterministic (range midpoint)
// so older saves migrate without rerolling every load.
double methodTalentFallback(const config::BalanceConfig& balance, const std::string& grade);
double rollMethodTalent(const config::BalanceConfig& balance, const std::string& grade);
// Shared Insight learning factor (1.0 at/below the configured threshold).
double learningInsightFactor(const config::BalanceConfig& balance, const core::Character& character);
// Rank/flaw/compatibility factor for one method state.
double cultivationMethodFactor(const config::BalanceConfig& balance,
                              const core::CultivationMethodState& method);

class CultivationEngine {
public:
    CultivationEngine(const registry::GameDataRegistry& data, const config::BalanceConfig& balance)
        : data_(data), balance_(balance) {}
    void bindRng(core::SeededRng* rng) { rng_ = rng; }

    bool switchActiveMethod(terra::core::Character& character, const std::string& methodId);
    bool checkMethodRequirements(const terra::core::Character& character,
                                 const registry::MethodDefinition& definition,
                                 std::string& reason) const;
    // 0 incompatible, 1 straining, 2 stable, 3 compatible.
    int methodCompatibilityTier(const terra::core::Character& character,
                                const registry::MethodDefinition& definition) const;
    bool learnMethod(terra::core::Character& character,
                     const registry::MethodDefinition& definition,
                     const std::string& sourceQuality, std::string& message,
                     const bool* flawOverride = nullptr);
    bool createMethod(terra::core::Character& character, const std::string& name,
                      const std::string& elementId, const std::string& grade,
                      std::string& message);
    terra::core::CultivationResult meditate(terra::core::Character& character,
                                            terra::core::CultivationState& state,
                                            double hours,
                                            double ambientQiDensity,
                                            double elementalFactor = 1.0);
    // Non-mutating preview of the actual gains a meditation would produce.
    terra::core::CultivationResult estimateMeditation(const terra::core::Character& character,
                                                      const terra::core::CultivationState& state,
                                                      double hours,
                                                      double ambientQiDensity,
                                                      double elementalFactor = 1.0) const;
    // Grants method XP to the actively cultivated method (scaled by talent,
    // source quality, flaws, and compatibility). Returns XP actually applied.
    double awardMethodExperience(terra::core::Character& character, double amount);
    // Slow passive capacity growth over world time. Returns max Qi gained.
    double passiveTick(terra::core::Character& character, double hours,
                       double ambientQiDensity);
    double restoreQi(terra::core::Character& character, double elapsedHours, bool inCombat);
    double calculateQiRecoveryPerDay(const terra::core::Character& character) const;
    terra::core::CultivationResult attemptBreakthrough(terra::core::Character& character,
                                                       terra::core::CultivationState& state);
    // Advances a major-breakthrough mini-encounter ("cautious", "push", "withdraw").
    terra::core::CultivationResult advanceBreakthroughEncounter(
        terra::core::Character& character, terra::core::CultivationState& state,
        const std::string& choice);
    double effectiveQiThreshold(const terra::core::Character& character,
                                const registry::RealmStageDefinition& stage) const;
    double lawComprehensionScore(const terra::core::Character& character) const;
    bool checkRealmRegression(terra::core::Character& character);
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
    // As above with explicit body-part XP shares (physical channels only;
    // empty shares fall back to an even split across present physical parts).
    double trainAttribute(terra::core::Character& character, const std::string& attributeId,
                          double experience, double gradeGrowthMultiplier,
                          const std::unordered_map<std::string, double>& bodyXpShares) const;

private:
    const terra::core::CultivationMethodState* activeMethod(
        const terra::core::CultivationState& state) const;
    double activeMethodTalent(const terra::core::CultivationState& state) const;
    double cultivationTalentMultiplier(const terra::core::CultivationState& state) const;
    terra::core::CultivationResult completeBreakthrough(
        terra::core::Character& character, terra::core::CultivationState& state,
        const std::string& destinationRealmId, int destinationStageIndex, double cost,
        const std::string& aidText, double bonusFactor);

    const registry::GameDataRegistry& data_;
    const config::BalanceConfig& balance_;
    mutable core::SeededRng* rng_{nullptr};
    mutable core::SeededRng localRng_;
    core::SeededRng& rngRef() const { return rng_ != nullptr ? *rng_ : localRng_; }
};

} // namespace terra::systems
