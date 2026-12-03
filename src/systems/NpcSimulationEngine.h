#pragma once

#include "core/WorldSimulation.h"

namespace terra::systems {

class NpcSimulationEngine {
public:
    static void advanceDay(terra::core::WorldSimulation& world);
    static void setDetailedRange(terra::core::WorldSimulation& world, const std::string& settlementId,
                                 const std::vector<std::string>& knownContactIds);
};

} // namespace terra::systems
