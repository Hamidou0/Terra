#pragma once

#include "core/Character.h"
#include "core/Cultivation.h"

#include <string>

namespace terra::systems {

class CultivationEngine {
public:
    static terra::core::CultivationResult meditate(terra::core::Character& character,
                                                    terra::core::CultivationState& state,
                                                    double hours,
                                                    double ambientQiDensity);
    static terra::core::CultivationResult attemptBreakthrough(terra::core::Character& character,
                                                              terra::core::CultivationState& state,
                                                              double requiredQi,
                                                              double baseSuccessChance);
    static double trainAttribute(terra::core::Character& character, const std::string& attributeId,
                                 double experience, double gradeGrowthMultiplier);
};

} // namespace terra::systems
