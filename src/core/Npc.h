#pragma once

#include "Character.h"

#include <string>
#include <vector>

namespace terra::core {

struct Npc {
    std::string persistentId;
    Character character;
    std::string settlementId;
    std::string occupation;
    std::string lifeStage{"adult"};
    int elapsedDaysInYear{0};
    std::vector<std::string> rememberedEvents;
    bool detailedSimulation{false};
    bool alive{true};
};

} // namespace terra::core
