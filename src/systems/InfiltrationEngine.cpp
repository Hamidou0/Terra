#include "InfiltrationEngine.h"

#include "NeedsEngine.h"
#include "systems/AnatomyOutput.h"
#include "UtilitySkillEngine.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {
namespace {

const core::TownSpaceState* findSpace(const core::GameState& state,
                                      const std::string& townId) {
    const auto found = state.townSpace.find(townId);
    return found == state.townSpace.end() ? nullptr : &found->second;
}

core::TownSpaceState& ensureSpace(core::GameState& state, const std::string& townId) {
    return state.townSpace[townId];
}

bool holdsItem(const core::Character& character, const std::string& itemId) {
    if (itemId.empty()) return false;
    for (const auto& stack : character.inventory.stacks)
        if (stack.itemId == itemId && stack.quantity > 0) return true;
    return false;
}

bool withinHours(int hour, int openHour, int closeHour) {
    if (openHour == closeHour) return true; // always open
    if (openHour < closeHour) return hour >= openHour && hour < closeHour;
    // Overnight window (e.g. 20 -> 4).
    return hour >= openHour || hour < closeHour;
}

} // namespace

InfiltrationEngine::InfiltrationEngine(const registry::GameDataRegistry& data,
                                       const config::BalanceConfig& balance)
    : data_(data), balance_(balance) {}

std::string InfiltrationEngine::doorKey(const std::string& buildingId,
                                        const std::string& doorId) {
    return buildingId + ":" + doorId;
}

std::string InfiltrationEngine::containerKey(const std::string& buildingId,
                                             const std::string& containerId) {
    return buildingId + ":" + containerId;
}

core::TownDoorState& InfiltrationEngine::doorState(core::GameState& state,
                                                   const std::string& townId,
                                                   const std::string& buildingId,
                                                   const std::string& doorId) {
    return ensureSpace(state, townId).doors[doorKey(buildingId, doorId)];
}

core::TownContainerState& InfiltrationEngine::containerState(
    core::GameState& state, const std::string& townId, const std::string& buildingId,
    const std::string& containerId) {
    return ensureSpace(state, townId).containers[containerKey(buildingId, containerId)];
}

bool InfiltrationEngine::isOpen(const core::GameState& state, const std::string& townId,
                                const registry::TownBuildingDefinition& building,
                                const registry::TownDoorDefinition& door, int hour) const {
    if (const auto* space = findSpace(state, townId)) {
        const auto found = space->doors.find(doorKey(building.id, door.id));
        if (found != space->doors.end() &&
            (found->second.open || found->second.broken))
            return true;
    }
    return door.access == "public" && withinHours(hour, door.openHour, door.closeHour);
}

bool InfiltrationEngine::isTrespass(const core::GameState& state,
                                    const std::string& townId,
                                    const registry::TownBuildingDefinition& building,
                                    const registry::TownDoorDefinition& door,
                                    int hour) const {
    if (holdsItem(state.character, door.keyItemId)) return false;
    if (door.access == "public" && withinHours(hour, door.openHour, door.closeHour))
        return false;
    return true;
}

DoorResult InfiltrationEngine::tryOpen(core::GameState& state, const std::string& townId,
                                       const registry::TownBuildingDefinition& building,
                                       const registry::TownDoorDefinition& door,
                                       const std::string& method, core::Character& character,
                                       UtilitySkillEngine& utility,
                                       NeedsEngine& needs) const {
    DoorResult result;
    const int hour = static_cast<int>(std::fmod(state.hoursIntoDay, 24.0));
    auto& doorEntry = doorState(state, townId, building.id, door.id);
    if (doorEntry.open || doorEntry.broken || doorEntry.barred) {
        result.opened = doorEntry.open || doorEntry.broken;
        result.message = doorEntry.barred ? "The door is barred from the inside."
                                          : "The door is already open.";
        return result;
    }
    if (isOpen(state, townId, building, door, hour) && method != "key") {
        result.opened = true;
        result.message = "The door stands open.";
        return result;
    }
    if (door.lockLevel <= 0) {
        doorEntry.open = true;
        result.opened = true;
        result.message = "The door swings open.";
        return result;
    }
    result.minutes = balance_.townSpace.openDoorMinutes;
    if (method == "key") {
        if (holdsItem(character, door.keyItemId)) {
            doorEntry.open = true;
            result.opened = true;
            result.message = "The key turns and the lock gives.";
        } else {
            result.message = "You do not hold the key.";
        }
        return result;
    }
    if (method == "knock") {
        if (door.access == "public" &&
            withinHours(hour, door.openHour, door.closeHour)) {
            doorEntry.open = true;
            result.opened = true;
            result.message = "Someone answers and lets you in.";
        } else {
            result.message = "No one answers the knock.";
        }
        return result;
    }
    const double requirement = balance_.townSpace.doorForceBase +
        balance_.townSpace.doorForcePerLock * door.lockLevel;
    if (method == "force") {
        // Door forcing uses the carry-profile weighted strength (arms/torso/
        // legs), not the global presentation mean.
        const double forceStrength =
            weightedOutput(character, carryStrengthWeights(), {}).strength;
        if (forceStrength >= requirement) {
            doorEntry.open = true;
            result.opened = true;
            result.noisy = true;
            result.message = "You shoulder the door and the frame splinters open.";
        } else {
            result.message = "The door holds; stronger arms are needed.";
        }
        return result;
    }
    if (method == "blast") {
        const double qiCost = balance_.townSpace.blastQiPerLock * door.lockLevel;
        if (character.cultivation.currentQi >= qiCost) {
            character.cultivation.currentQi -= qiCost;
            doorEntry.open = true;
            result.opened = true;
            result.noisy = true;
            result.message = "A pulse of Qi blows the lock apart.";
        } else {
            result.message = "Not enough Qi to blast the lock.";
        }
        return result;
    }
    if (method == "silent") {
        const double score =
            weightedOutput(character, {}, lockpickDexterityWeights()).dexterity +
            utility.level(character, "lock_breaking") * 2.0 +
            utility.level(character, "stealth");
        const bool senses = needs.spendDivineSense(
            character, balance_.townSpace.silentDivineSensePerLock * door.lockLevel);
        if (!senses) {
            result.message = "Your senses are too dulled to feel the lock.";
        } else if (score >= requirement + 2.0) {
            doorEntry.open = true;
            result.opened = true;
            utility.award(character, "lock_breaking", 3.0);
            result.message = "You coax the lock open without a sound.";
        } else {
            result.message = "The lock defeats your fingers.";
        }
        return result;
    }
    result.message = "Choose how to open it: key, force, blast, or silent.";
    return result;
}

double InfiltrationEngine::concealment(const core::GameState& state,
                                       const core::Character& character,
                                       UtilitySkillEngine& utility) const {
    const int hour = static_cast<int>(std::fmod(state.hoursIntoDay, 24.0));
    double score = weightedOutput(character, {}, stealthDexterityWeights()).dexterity *
            balance_.townSpace.concealmentDexterityWeight +
        utility.level(character, "stealth") * balance_.townSpace.concealmentStealthWeight +
        utility.level(character, "illusion") * 1.0;
    const auto found = state.townSpace.find(state.currentTownId);
    if (found != state.townSpace.end() && found->second.hidden)
        score += balance_.townSpace.concealmentHiddenBonus;
    if (hour < 6 || hour >= 20) score += balance_.townSpace.concealmentDarkBonus;
    return score;
}

double InfiltrationEngine::observerPerception(const core::Npc& npc, bool noisy) const {
    double score = balance_.townSpace.observerBasePerception +
        core::effectiveAttributeValue(npc.character, "insight") *
            balance_.townSpace.observerInsightWeight +
        core::effectiveAttributeValue(npc.character, "divine_sense") *
            balance_.townSpace.observerDivineSenseWeight;
    if (noisy) score += balance_.townSpace.noisePerceptionBonus;
    if (npc.character.needs.limitingFatigue() <= 0.0) score *= 0.5; // asleep
    return score;
}

} // namespace terra::systems
