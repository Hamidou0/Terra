#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "core/Cultivation.h"
#include "registry/GameDataRegistry.h"

#include <string>

namespace terra::systems {

class CultivationEngine {
public:
    CultivationEngine(const registry::GameDataRegistry& data, const config::BalanceConfig& balance)
        : data_(data), balance_(balance) {}

    bool switchActiveMethod(terra::core::Character& character, const std::string& methodId);
    terra::core::CultivationResult meditate(terra::core::Character& character,
                                            terra::core::CultivationState& state,
                                            double hours,
                                            double ambientQiDensity);
    double restoreQi(terra::core::Character& character, double elapsedHours, bool inCombat);
    double calculateQiRecoveryPerDay(const terra::core::Character& character) const;
    terra::core::CultivationResult attemptBreakthrough(terra::core::Character& character,
                                                       terra::core::CultivationState& state);
    const terra::registry::RealmStageDefinition* currentStage(const terra::core::CultivationState& state) const;
    const terra::registry::RealmStageDefinition* nextStage(const terra::core::CultivationState& state,
                                                           std::string* nextRealmId = nullptr,
                                                           int* nextStageIndex = nullptr) const;
    double trainAttribute(terra::core::Character& character, const std::string& attributeId,
                          double experience, double gradeGrowthMultiplier) const;

private:
    const registry::GameDataRegistry& data_;
    const config::BalanceConfig& balance_;
};

} // namespace terra::systems
