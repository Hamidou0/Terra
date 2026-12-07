#include "NpcSimulationEngine.h"

#include <algorithm>

namespace terra::systems {

void NpcSimulationEngine::advanceDay(terra::core::WorldSimulation& world) {
    ++world.day;
    for (auto& npc : world.npcs) {
        if (!npc.alive) continue;
        if (++npc.elapsedDaysInYear >= 365) {
            npc.elapsedDaysInYear = 0;
            ++npc.character.age;
        }
        if (npc.character.age < 6) npc.lifeStage = "child";
        else if (npc.character.age < 16) npc.lifeStage = "youth";
        else if (npc.character.age < 60) npc.lifeStage = "adult";
        else npc.lifeStage = "elder";
        // Distant NPCs still progress persistently; detailed agents are available for richer daily decisions.
        // Exhausted or badly hurt townsfolk do not cultivate today.
        bool badlyHurt = false;
        for (const auto& injury : npc.character.injuries)
            if (injury.severity != core::InjurySeverity::Minor &&
                injury.healingHoursRemaining > 0.0)
                badlyHurt = true;
        const bool canCultivate = npc.character.age >= 6 && !badlyHurt &&
            npc.character.needs.limitingFatigue() > 0.0;
        if (canCultivate) {
            if (npc.detailedSimulation) npc.character.cultivation.breakthroughProgress += 0.0001;
            else npc.character.cultivation.breakthroughProgress += 0.00002;
            // Hybrid goals: cultivators pursuing the goal progress faster.
            if (npc.goal == "cultivate")
                npc.character.cultivation.breakthroughProgress += 0.00005;
        }
    }
}

void NpcSimulationEngine::setDetailedRange(terra::core::WorldSimulation& world,
                                            const std::string& settlementId,
                                            const std::vector<std::string>& knownContactIds) {
    for (auto& npc : world.npcs) {
        npc.detailedSimulation = npc.settlementId == settlementId ||
            std::find(knownContactIds.begin(), knownContactIds.end(), npc.persistentId) != knownContactIds.end();
    }
}

} // namespace terra::systems
