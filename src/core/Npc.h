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
    // Crafting domains this NPC can appraise (alchemy, forging, ...).
    std::vector<std::string> craftingDomains;
    // Knowledge lists this NPC can teach formally.
    std::vector<std::string> teachingKnowledgeLists;
    std::string workplaceId;
    std::string homeId;
    std::string dialogue;
    int workStartHour{8};
    int workEndHour{20};
    std::string currentLocationId;
    std::string lifeStage{"adult"};
    int elapsedDaysInYear{0};
    std::vector<std::string> rememberedEvents;
    bool detailedSimulation{false};
    bool alive{true};
};

} // namespace terra::core
