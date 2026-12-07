#pragma once

#include "config/BalanceConfig.h"
#include "core/Activity.h"
#include "core/Character.h"

namespace terra::systems {

// Tracks hunger, sleep need, and physical/mental fatigue. Fatigue values are
// remaining capacity; the lower of the two is the limiting display value.
class NeedsEngine {
public:
    explicit NeedsEngine(const config::BalanceConfig& balance) : balance_(balance) {}

    void advanceHours(core::Character& character, double hours,
                      core::ActivityKind kind, double sleepRecoveryMultiplier = 1.0) const;
    void eat(core::Character& character, double hungerReduction) const;
    // Divine Sense spendable pool (Phase B): maximum derived from the
    // effective divine_sense attribute and cached realm rank.
    double divineSenseMaximum(const core::Character& character) const;
    double physicalStaminaMaximum(const core::Character& character) const;
    void refreshDivineSense(core::Character& character) const;
    bool spendDivineSense(core::Character& character, double amount) const;
    // Recomputes sleepNeed and the cached attribute multipliers after needs are
    // changed externally, loaded from a save, or advanced by the clock.
    void refreshCondition(core::Character& character) const;
    double sleepDebtThresholdHours(const core::Character& character) const;
    double hungerAttributeMultiplier(const core::Character& character) const;
    double fatigueAttributeMultiplier(const core::Character& character) const;
    double sleepAttributeMultiplier(const core::Character& character) const;
    double attributeMultiplier(const core::Character& character) const;
    // Endurance model (Phase O): hours of exertion before exhaustion.
    double enduranceHours(const core::Character& character) const;
    // Exponential sleep-deprivation fatigue amplification past threshold.
    double sleepDebtFatigueMultiplier(const core::Character& character) const;
    double realmNeedMultiplier(const core::Character& character) const;
    double realmFatigueMultiplier(const core::Character& character) const;

private:
    const config::BalanceConfig& balance_;
};

} // namespace terra::systems
