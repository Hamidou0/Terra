#pragma once

#include "core/Character.h"
#include "core/Cultivation.h"
#include "registry/GameDataRegistry.h"

#include <string>

namespace terra::systems {

class CultivationEngine {
public:
    static bool switchActiveMethod(terra::core::Character& character, const std::string& methodId);
    static terra::core::CultivationResult meditate(terra::core::Character& character,
                                                    terra::core::CultivationState& state,
                                                    double hours,
                                                    double ambientQiDensity);
    static terra::core::CultivationResult attemptBreakthrough(terra::core::Character& character,
                                                              terra::core::CultivationState& state,
                                                              const std::vector<terra::registry::RealmDefinition>& realms);
    static const terra::registry::RealmStageDefinition* currentStage(
        const terra::core::CultivationState& state,
        const std::vector<terra::registry::RealmDefinition>& realms);
    static const terra::registry::RealmStageDefinition* nextStage(
        const terra::core::CultivationState& state,
        const std::vector<terra::registry::RealmDefinition>& realms,
        std::string* nextRealmId = nullptr,
        int* nextStageIndex = nullptr);
    static double trainAttribute(terra::core::Character& character, const std::string& attributeId,
                                 double experience, double gradeGrowthMultiplier);
};

} // namespace terra::systems
