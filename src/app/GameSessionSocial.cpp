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

bool GameSession::familyDinner(std::string& message) {
    if (!hasCharacter()) {
        message = "No character is active.";
        return false;
    }
    if (!state_.currentLocationId.empty()) {
        message = "Return to town for a family dinner.";
        return false;
    }
    const std::string key = "family:dinner";
    const auto lastDinner = state_.dailyJobLastWorked.find(key);
    if (lastDinner != state_.dailyJobLastWorked.end() &&
        lastDinner->second == state_.world.day) {
        message = "You have already shared a family dinner today.";
        return false;
    }
    std::vector<core::Npc*> family;
    for (auto& npc : state_.world.npcs) {
        if (!npc.alive || npc.settlementId != state_.currentTownId) continue;
        const bool isSpouse = character().spouseId == npc.persistentId;
        const bool isChild = std::find(character().childIds.begin(),
            character().childIds.end(), npc.persistentId) != character().childIds.end();
        if (isSpouse || isChild) family.push_back(&npc);
    }
    if (family.empty()) {
        message = "No spouse or children are in town for dinner.";
        return false;
    }
    if (!core::pay(character(), {2, core::Currency::Gold})) {
        message = "You cannot afford a family dinner.";
        return false;
    }
    advanceHours(2.0);
    needsEngine_.eat(character(), 20.0);
    character().needs.mentalFatigue =
        std::max(0.0, character().needs.mentalFatigue - 15.0);
    for (auto* npc : family) {
        state_.npcFavor[npc->persistentId] += 2;
        systems::SocietyEngine::adjustRelationship(character().society,
            npc->persistentId, 6.0, 4.0, state_.world.day,
            "shared a family dinner", npc->persistentId == character().spouseId
                ? "kin" : "friend");
        systems::SocietyEngine::adjustRelationship(npc->character.society,
            "player", 6.0, 4.0, state_.world.day,
            "shared a family dinner with you",
            npc->persistentId == character().spouseId ? "kin" : "friend");
    }
    state_.dailyJobLastWorked[key] = state_.world.day;
    message = "You share a quiet family dinner. Mental fatigue falls and ties deepen.";
    recordEvent(core::DomainEventType::Food, message);
    recordChronicle("life", message, 0, state_.currentTownId);
    return true;
}


bool GameSession::lendCoinToNpc(const std::string& npcId, int amount,
                                std::string& message) {
    if (amount <= 0) {
        message = "Choose a positive amount to lend.";
        return false;
    }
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
    if (state_.npcFavor[npcId] <= -20) {
        message = npc->character.name + " refuses your coin.";
        return false;
    }
    if (!core::pay(character(), {amount, core::Currency::Gold})) {
        message = "You do not have that much gold.";
        return false;
    }
    state_.npcFavor[npcId] += std::max(1, amount / 10);
    systems::SocietyEngine::adjustRelationship(character().society, npcId,
        10.0, 5.0, state_.world.day, "lent them " + std::to_string(amount) + " gold",
        "debtor");
    systems::SocietyEngine::adjustRelationship(npc->character.society, "player",
        10.0, 5.0, state_.world.day, "you lent them " + std::to_string(amount) + " gold",
        "debtor");
    rememberNpcEvent(npcId, "you lent them " + std::to_string(amount) + " gold");
    message = "You lend " + std::to_string(amount) + " gold to " +
        npc->character.name + ". They will remember the debt.";
    recordEvent(core::DomainEventType::Item, message);
    return true;
}


bool GameSession::playTavernGame(const std::string& npcId, const std::string& game,
                                 int wager, std::string& message) {
    if (wager <= 0) {
        message = "Choose a positive wager.";
        return false;
    }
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
    if (npc->settlementId != state_.currentTownId || npc->lifeStage == "child") {
        message = npc->character.name + " is not up for a game.";
        return false;
    }
    const std::string key = "tavern:" + npcId + ":" + game;
    const auto lastGame = state_.dailyJobLastWorked.find(key);
    if (lastGame != state_.dailyJobLastWorked.end() &&
        lastGame->second == state_.world.day) {
        message = "You have already played " + game + " with " +
            npc->character.name + " today.";
        return false;
    }
    if (!core::pay(character(), {wager, core::Currency::Gold})) {
        message = "You cannot cover that wager.";
        return false;
    }
    const std::string stat = game == "arm" ? "strength" : "dexterity";
    const double playerStat = core::effectiveAttributeValue(character(), stat) +
        (game == "dice" ? core::effectiveAttributeValue(character(), "insight") * 0.25 : 0.0);
    const double npcStat = core::effectiveAttributeValue(npc->character, stat) +
        (game == "dice" ? core::effectiveAttributeValue(npc->character, "insight") * 0.25 : 0.0);
    const double chance = std::clamp(0.50 + (playerStat - npcStat) * 0.035, 0.15, 0.85);
    state_.dailyJobLastWorked[key] = state_.world.day;
    if (rng_.chance(chance)) {
        core::credit(character(), {wager * 2, core::Currency::Gold});
        state_.npcFavor[npcId] += 1;
        systems::SocietyEngine::adjustRelationship(character().society, npcId,
            3.0, 3.0, state_.world.day, "won a friendly " + game + " game");
        message = "You win the " + game + " game against " +
            npc->character.name + " and take " + std::to_string(wager * 2) + " gold.";
    } else {
        state_.npcFavor[npcId] += 1;
        systems::SocietyEngine::adjustRelationship(character().society, npcId,
            2.0, 3.0, state_.world.day, "lost a friendly " + game + " game");
        message = "You lose the " + game + " game to " +
            npc->character.name + ".";
    }
    recordEvent(core::DomainEventType::World, message);
    return true;
}


bool GameSession::playFestivalStall(const std::string& kind, std::string& message) {
    const auto pulseIt = state_.townPulse.find(state_.currentTownId);
    if (pulseIt == state_.townPulse.end() ||
        pulseIt->second.activeEventKind != "festival" ||
        state_.world.day > pulseIt->second.eventExpiresDay) {
        message = "No festival stalls are open here.";
        return false;
    }
    const std::string key = "festival:" + kind;
    const auto lastPlay = state_.dailyJobLastWorked.find(key);
    if (lastPlay != state_.dailyJobLastWorked.end() &&
        lastPlay->second == state_.world.day) {
        message = "You have already tried that stall today.";
        return false;
    }
    if (!core::pay(character(), {3, core::Currency::Gold})) {
        message = "The stall costs 3 gold.";
        return false;
    }
    state_.dailyJobLastWorked[key] = state_.world.day;
    advanceHours(2.0);
    const std::string stat = kind == "strength" ? "strength"
        : kind == "riddle" ? "insight" : "dexterity";
    const double chance = std::clamp(
        0.35 + core::effectiveAttributeValue(character(), stat) * 0.02, 0.20, 0.85);
    if (rng_.chance(chance)) {
        core::credit(character(), {12, core::Currency::Gold});
        character().fame += 1;
        message = "You win at the " + kind + " stall: 12 gold and a little local fame.";
    } else {
        message = "You lose at the " + kind + " stall, but the crowd enjoyed it.";
    }
    recordEvent(core::DomainEventType::World, message);
    recordChronicle("festival", message, 0, state_.currentTownId);
    return true;
}


bool GameSession::claimLetterEnclosure(const std::string& letterId,
                                       std::string& message) {
    for (auto& letter : state_.letters) {
        if (letter.id != letterId) continue;
        if (letter.attachmentItemId.empty() || letter.attachmentClaimed) {
            message = "There is no enclosure to claim.";
            return false;
        }
        const auto itemIt = items_.items().find(letter.attachmentItemId);
        if (itemIt == items_.items().end()) {
            message = "The enclosure is missing from the catalog.";
            return false;
        }
        if (!character().inventory.add(itemIt->second, letter.attachmentQuantity)) {
            message = "You have no room for the enclosure.";
            return false;
        }
        letter.attachmentClaimed = true;
        message = "You take " + itemIt->second.name + " from " +
            letter.npcName + "'s letter.";
        recordEvent(core::DomainEventType::Item, message);
        return true;
    }
    message = "That letter cannot be found.";
    return false;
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
