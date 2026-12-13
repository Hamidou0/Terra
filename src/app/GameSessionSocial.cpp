#include "app/GameSession.h"

#include "core/Economy.h"
#include "systems/SocietyEngine.h"

#include <algorithm>
#include <cmath>

namespace terra::app {
namespace {

std::uint64_t hashText(const std::string& text) {
    std::uint64_t hash = 1469598103934665603ull;
    for (unsigned char ch : text) {
        hash ^= ch;
        hash *= 1099511628211ull;
    }
    return hash;
}

} // namespace

bool GameSession::shareMealWithNpc(const std::string& npcId, std::string& message) {
    core::Npc* npc = nullptr;
    for (auto& candidate : state_.world.npcs)
        if (candidate.persistentId == npcId) {
            npc = &candidate;
            break;
        }
    if (npc == nullptr || !npc->alive) {
        message = "They cannot be found.";
        return false;
    }
    if (npc->settlementId != state_.currentTownId) {
        message = npc->character.name + " is in another town.";
        return false;
    }
    if (npc->lifeStage == "child") {
        message = "They are too young to share a tavern meal.";
        return false;
    }
    if (npc->lastMealDay == state_.world.day) {
        message = "You have already shared a meal with " +
            npc->character.name + " today.";
        return false;
    }
    int price = 3;
    int hunger = 18;
    if (const auto* town = townEngine_.town(state_.currentTownId)) {
        for (const auto& building : town->buildings) {
            if (building.serviceType != "tavern") continue;
            price = std::max(1, static_cast<int>(std::ceil(building.mealPrice)));
            hunger = std::max(1, static_cast<int>(std::ceil(building.mealHungerReduction)));
            break;
        }
    }
    if (!core::pay(character(), {price, core::Currency::Gold})) {
        message = "You cannot afford the meal.";
        return false;
    }
    needsEngine_.eat(character(), static_cast<double>(hunger));
    npc->lastMealDay = state_.world.day;
    state_.npcFavor[npc->persistentId] += 2;
    systems::SocietyEngine::adjustRelationship(character().society,
        npc->persistentId, 4.0, 3.0, state_.world.day,
        "shared a meal at the tavern", "friend");
    systems::SocietyEngine::adjustRelationship(npc->character.society,
        "player", 4.0, 3.0, state_.world.day,
        "shared a meal with you", "friend");
    rememberNpcEvent(npc->persistentId, "shared a meal with you");
    message = "You share a meal with " + npc->character.name +
        " (+2 favor, relationship improved).";
    recordEvent(core::DomainEventType::Food, message);
    return true;
}

bool GameSession::listenTavernRumors(bool buyRound, std::string& message) {
    if (!hasCharacter()) {
        message = "No character is active.";
        return false;
    }
    auto& pulse = state_.townPulse[state_.currentTownId];
    if (pulse.rumorBoardDay != state_.world.day) {
        pulse.rumorBoard.clear();
        pulse.rumorBoardDay = state_.world.day;
        pulse.rumorListens = 0;
        pulse.rumorRoundsBought = 0;
        const std::uint64_t salt = hashText(state_.currentTownId) ^
            static_cast<std::uint64_t>(state_.world.day);
        if (!pulse.activeEventMessage.empty()) {
            pulse.rumorBoard.push_back({"event", pulse.activeEventMessage,
                "event", ""});
        }
        for (auto it = state_.chronicle.rbegin();
             it != state_.chronicle.rend() && pulse.rumorBoard.size() < 2; ++it) {
            if (it->townId != state_.currentTownId || it->importance <= 0) continue;
            pulse.rumorBoard.push_back({"chronicle", it->text, "chronicle", ""});
        }
        if (const auto* town = townEngine_.town(state_.currentTownId)) {
            for (const auto& organization : data_.organizations()) {
                if (pulse.rumorBoard.size() >= 3) break;
                if (organization.headquartersTownId != town->id) continue;
                const auto worldIt = state_.organizationWorld.find(organization.id);
                if (worldIt == state_.organizationWorld.end()) continue;
                if (worldIt->second.project.outcome != "pending") continue;
                pulse.rumorBoard.push_back({"org",
                    organization.name + " seeks help with " +
                        worldIt->second.project.title + ".",
                    "organization", organization.id});
            }
        }
        if (pulse.rumorBoard.empty()) {
            static const char* fallback[] = {
                "A trader swears the old shrine road is passable again.",
                "Someone saw smoke above the eastern ridge.",
                "The guards are short-handed and paying promptly.",
                "A herbalist is asking after a missing basket."
            };
            pulse.rumorBoard.push_back({"ambient",
                fallback[salt % (sizeof(fallback) / sizeof(fallback[0]))],
                "ambient", ""});
        }
    }
    if (buyRound) {
        if (pulse.rumorRoundsBought > 0) {
            message = "You have already bought a round today.";
            return false;
        }
        if (!core::pay(character(), {5, core::Currency::Gold})) {
            message = "You cannot afford a round.";
            return false;
        }
        pulse.rumorRoundsBought = 1;
        std::string digest;
        for (const auto& card : pulse.rumorBoard) {
            if (!digest.empty()) digest += " ";
            digest += card.text;
        }
        message = "You buy a round. The room opens up: " + digest;
        recordEvent(core::DomainEventType::World, message);
        return true;
    }
    if (pulse.rumorListens > 0) {
        message = "You have already listened for free today. Buy a round to hear more.";
        return false;
    }
    pulse.rumorListens = 1;
    const auto& card = pulse.rumorBoard.front();
    message = card.text;
    recordEvent(core::DomainEventType::World, "Tavern rumor: " + message);
    return true;
}

} // namespace terra::app
