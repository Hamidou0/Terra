#include "QuestEngine.h"

#include "systems/SocietyEngine.h"
#include "systems/KitSystem.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {

QuestEngine::QuestEngine(const registry::GameDataRegistry& data,
                         const registry::ItemRegistry& items,
                         const config::BalanceConfig& balance)
    : data_(data), items_(items), balance_(balance), catalog_(data, items, &balance) {}

bool QuestEngine::prerequisitesMet(const core::GameState& state,
                                   const registry::QuestDefinition& definition,
                                   std::string& reason) const {
    if (!definition.requiredQuestId.empty()) {
        const auto prior = state.quests.find(definition.requiredQuestId);
        if (prior == state.quests.end() || prior->second.stage != 2) {
            reason = "Finish the earlier job first.";
            return false;
        }
    }
    if (!definition.requiredOrganizationId.empty()) {
        const bool member = std::any_of(state.character.society.memberships.begin(),
            state.character.society.memberships.end(),
            [&definition](const core::OrganizationMembership& membership) {
                return membership.organizationId == definition.requiredOrganizationId;
            });
        if (!member) {
            reason = "You must belong to " + definition.requiredOrganizationId + " first.";
            return false;
        }
    }
    if (definition.requiredRealmTier > 0) {
        int rank = 0;
        const auto& realms = data_.realms();
        for (std::size_t i = 0; i < realms.size(); ++i)
            if (realms[i].id == state.character.cultivation.realmId)
                rank = static_cast<int>(i);
        if (rank < definition.requiredRealmTier) {
            reason = "Your realm is not high enough yet.";
            return false;
        }
    }
    if (definition.requiredFavor > 0 && !definition.giverNpcId.empty()) {
        const auto favor = state.npcFavor.find(definition.giverNpcId);
        if (favor == state.npcFavor.end() || favor->second < definition.requiredFavor) {
            reason = "The giver needs more of your favor first.";
            return false;
        }
    }
    return true;
}

bool QuestEngine::accept(core::GameState& state, const registry::QuestDefinition& definition,
                         std::string& message) {
    const auto existing = state.quests.find(definition.id);
    if (existing != state.quests.end()) {
        if (existing->second.stage == 1) {
            message = "Already on it: " + definition.name + ".";
            return false;
        }
        if (!definition.repeatable) {
            message = "That work is already done.";
            return false;
        }
    }
    std::string reason;
    if (!prerequisitesMet(state, definition, reason)) {
        message = reason;
        return false;
    }
    core::QuestState fresh;
    fresh.stage = 1;
    fresh.acceptedDay = state.world.day;
    state.quests[definition.id] = fresh;
    message = "Accepted: " + definition.name + ".";
    return true;
}

bool QuestEngine::objectivesMet(const core::GameState& state,
                                const registry::QuestDefinition& definition) const {
    const auto found = state.quests.find(definition.id);
    if (found == state.quests.end() || found->second.stage != 1) return false;
    for (std::size_t i = 0; i < definition.objectives.size(); ++i) {
        const auto& objective = definition.objectives[i];
        if (objective.type == "gather_item") {
            const auto* stack = state.character.inventory.stackFor(objective.itemId);
            if (!stack || stack->quantity < objective.count) return false;
        } else if (objective.type == "deliver_item") {
            const auto* stack = state.character.inventory.stackFor(objective.itemId);
            if (!stack || stack->quantity < objective.count) return false;
        } else if (objective.type == "recover_artifact") {
            const auto* stack = state.character.inventory.stackFor(objective.itemId);
            if (!stack || stack->quantity < objective.count) return false;
        } else {
            const auto progress = found->second.progress.find(static_cast<int>(i));
            if (progress == found->second.progress.end() || progress->second < objective.count)
                return false;
        }
    }
    return true;
}

bool QuestEngine::turnIn(core::GameState& state, const registry::QuestDefinition& definition,
                         std::string& message) {
    auto found = state.quests.find(definition.id);
    if (found == state.quests.end() || found->second.stage != 1) {
        message = "That quest is not active.";
        return false;
    }
    if (!objectivesMet(state, definition)) {
        message = "The work of " + definition.name + " is not finished yet.";
        return false;
    }
    for (const auto& objective : definition.objectives) {
        if (objective.type == "deliver_item") {
            const auto itemIt = items_.items().find(objective.itemId);
            if (itemIt != items_.items().end())
                state.character.inventory.remove(objective.itemId, objective.count,
                    itemIt->second.weight);
        }
    }
    const auto& rewards = definition.rewards;
    state.character.fame += 1;
    core::credit(state.character, {std::max(0, rewards.gold), core::Currency::Gold});
    state.character.spiritStones += std::max(0, rewards.spiritStones);
    if (!rewards.itemId.empty() && rewards.itemQuantity > 0) {
        const auto itemIt = items_.items().find(rewards.itemId);
        if (itemIt != items_.items().end())
            state.character.inventory.add(itemIt->second, rewards.itemQuantity);
    }
    if (!rewards.kitId.empty()) {
        const auto kitItems = KitSystem::resolveById(data_, catalog_, rewards.kitId,
            "quest|" + definition.id + "|" + std::to_string(state.world.day) + "|" +
                state.character.name);
        for (const auto& itemId : kitItems) {
            const auto itemIt = items_.items().find(itemId);
            if (itemIt != items_.items().end())
                state.character.inventory.add(itemIt->second, 1);
        }
    }
    if (!rewards.organizationId.empty()) {
        for (auto& membership : state.character.society.memberships) {
            if (membership.organizationId != rewards.organizationId) continue;
            membership.service += rewards.service;
            membership.reputation += rewards.reputation;
            membership.contribution += rewards.contribution;
            membership.loyalty += rewards.loyalty;
        }
        SocietyEngine::refreshRanks(data_, state.character);
    }
    if (!rewards.favorNpcId.empty() && rewards.favor != 0)
        state.npcFavor[rewards.favorNpcId] += rewards.favor;
    if (definition.repeatable) {
        state.quests.erase(found);
    } else {
        found->second.stage = 2;
    }
    message = "Completed: " + definition.name + ".";
    if (rewards.gold > 0) message += " Gold +" + std::to_string(rewards.gold) + ".";
    if (rewards.spiritStones > 0)
        message += " Spirit stones +" + std::to_string(rewards.spiritStones) + ".";
    if (!rewards.favorNpcId.empty() && rewards.favor != 0)
        message += " Favor +" + std::to_string(rewards.favor) + ".";
    return true;
}

void QuestEngine::addProgress(core::GameState& state, const std::string& type,
                              const std::string& key) {
    for (auto& [questId, questState] : state.quests) {
        if (questState.stage != 1) continue;
        const auto* definition = data_.quest(questId);
        if (!definition) continue;
        for (std::size_t i = 0; i < definition->objectives.size(); ++i) {
            const auto& objective = definition->objectives[i];
            if (objective.type != type) continue;
            const std::string& goal = type == "activity" ? objective.activityId :
                type == "travel" ? objective.townId :
                type == "clear_site" ? objective.townId :
                type == "reach_realm" ? objective.townId : std::string{};
            if (!goal.empty() && goal != key) continue;
            questState.progress[static_cast<int>(i)] += 1;
        }
    }
}

void QuestEngine::recordActivity(core::GameState& state, const std::string& activityId) {
    addProgress(state, "activity", activityId);
    recordDynamicProgress(state, "activity", activityId);
}

void QuestEngine::recordTravel(core::GameState& state, const std::string& townId) {
    addProgress(state, "travel", townId);
    recordDynamicProgress(state, "travel", townId);
}

void QuestEngine::recordTournamentWin(core::GameState& state) {
    addProgress(state, "tournament_win", "");
    recordDynamicProgress(state, "tournament_win", "");
}

void QuestEngine::recordRealm(core::GameState& state, const std::string& realmId) {
    addProgress(state, "reach_realm", realmId);
    recordDynamicProgress(state, "reach_realm", realmId);
}

void QuestEngine::recordSiteClear(core::GameState& state, const std::string& templateId) {
    addProgress(state, "clear_site", templateId);
    recordDynamicProgress(state, "clear_site", templateId);
}

void QuestEngine::recordEscort(core::GameState& state) {
    addProgress(state, "escort", "");
    recordDynamicProgress(state, "escort", "");
}


void QuestEngine::ensureBoard(core::GameState& state, const std::string& townId) const {
    if (townId.empty()) return;
    auto& board = state.questBoards[townId];
    const long long day = state.world.day;
    if (board.generatedDay == day) return;
    board.generatedDay = day;
    // Drop expired offers that were never accepted; accepted offers have their
    // own persisted dynamic quest instances.
    board.offers.erase(std::remove_if(board.offers.begin(), board.offers.end(),
        [&state, day](const core::QuestBoardOffer& offer) {
            return !offer.accepted && day > offer.expiresDay;
        }), board.offers.end());
    int existing = 0;
    for (const auto& offer : board.offers)
        if (!offer.accepted) ++existing;
    if (existing >= 3) return;
    int townTierIndex = 0;
    for (const auto& town : data_.towns()) {
        if (town.id != townId) continue;
        for (std::size_t i = 0; i < data_.townTiers().size(); ++i)
            if (data_.townTiers()[i].id == town.tierId)
                townTierIndex = static_cast<int>(i);
        break;
    }
    int realmRank = 0;
    for (std::size_t i = 0; i < data_.realms().size(); ++i)
        if (data_.realms()[i].id == state.character.cultivation.realmId)
            realmRank = static_cast<int>(i);
    std::vector<const registry::QuestTemplateDefinition*> eligible;
    for (const auto& tmpl : data_.questTemplates()) {
        if (townTierIndex < tmpl.minTownTier || townTierIndex > tmpl.maxTownTier) continue;
        if (realmRank < tmpl.requiredRealmTier) continue;
        eligible.push_back(&tmpl);
    }
    if (eligible.empty()) return;
    const std::string townName = [&] {
        for (const auto& town : data_.towns())
            if (town.id == townId) return town.name;
        return townId;
    }();
    for (int slot = 0; slot < 3 - existing; ++slot) {
        const std::uint64_t seed = ItemCatalog::stableHash(
            "questboard|" + townId + "|" + std::to_string(day) + "|" +
            std::to_string(slot) + "|" + state.character.name);
        const auto* tmpl = eligible[static_cast<std::size_t>(seed % eligible.size())];
        // Avoid exact duplicates in the same board when possible.
        bool duplicate = false;
        for (const auto& offer : board.offers)
            if (offer.templateId == tmpl->id && !offer.accepted) duplicate = true;
        if (duplicate) {
            tmpl = eligible[static_cast<std::size_t>((seed / 7u) % eligible.size())];
        }
        core::QuestBoardOffer offer;
        offer.id = "offer_" + std::to_string(state.nextQuestInstanceId++);
        offer.templateId = tmpl->id;
        offer.townId = townId;
        offer.giverNpcId = tmpl->favorNpcId;
        offer.postedDay = day;
        offer.expiresDay = day + std::max(1, tmpl->expiresDays);
        (void)townName;
        board.offers.push_back(std::move(offer));
    }
}

bool QuestEngine::acceptBoardOffer(core::GameState& state, const std::string& townId,
                                   const std::string& offerId, std::string& message) const {
    ensureBoard(state, townId);
    auto townIt = state.questBoards.find(townId);
    if (townIt == state.questBoards.end()) {
        message = "There is no quest board here.";
        return false;
    }
    auto offerIt = std::find_if(townIt->second.offers.begin(), townIt->second.offers.end(),
        [&offerId](const core::QuestBoardOffer& offer) { return offer.id == offerId; });
    if (offerIt == townIt->second.offers.end() || offerIt->accepted) {
        message = "That notice is no longer available.";
        return false;
    }
    if (state.world.day > offerIt->expiresDay) {
        message = "That notice has expired.";
        return false;
    }
    const auto* tmpl = data_.questTemplate(offerIt->templateId);
    if (tmpl == nullptr) {
        message = "That notice has faded beyond reading.";
        return false;
    }
    if (tmpl->requiredFavor > 0 && !offerIt->giverNpcId.empty()) {
        const auto favor = state.npcFavor.find(offerIt->giverNpcId);
        if (favor == state.npcFavor.end() || favor->second < tmpl->requiredFavor) {
            message = "The notice asks for more standing with its issuer first.";
            return false;
        }
    }
    core::DynamicQuestState quest;
    quest.instanceId = "dq_" + std::to_string(state.nextQuestInstanceId++);
    quest.templateId = tmpl->id;
    quest.name = tmpl->name;
    quest.description = tmpl->description;
    quest.townId = townId;
    quest.giverNpcId = offerIt->giverNpcId;
    quest.objectiveType = tmpl->objectiveType;
    quest.targetId = tmpl->targetId;
    quest.requiredCount = std::max(1, tmpl->requiredCount);
    quest.stage = 1;
    quest.acceptedDay = state.world.day;
    quest.expiresDay = state.world.day + std::max(1, tmpl->expiresDays);
    quest.rewardGold = tmpl->gold;
    quest.rewardFavor = tmpl->favor;
    quest.favorNpcId = tmpl->favorNpcId;
    quest.rewardKitId = tmpl->kitId;
    quest.chainNextTemplateId = tmpl->chainNextTemplateId;
    quest.expiryFavorPenalty = tmpl->expiryFavorPenalty;
    if (quest.objectiveType == "deliver_item" || quest.objectiveType == "gather_item") {
        if (const auto stack = state.character.inventory.stackFor(quest.targetId))
            quest.progress = std::min(quest.requiredCount, stack->quantity);
    }
    state.dynamicQuests[quest.instanceId] = quest;
    offerIt->accepted = true;
    message = "Accepted board quest: " + quest.name + ". Due day " +
        std::to_string(quest.expiresDay) + ".";
    return true;
}

bool QuestEngine::objectivesMetDynamic(const core::GameState& state,
                                       const core::DynamicQuestState& quest) const {
    if (quest.stage != 1) return false;
    if (quest.objectiveType == "deliver_item" || quest.objectiveType == "gather_item") {
        const auto* stack = state.character.inventory.stackFor(quest.targetId);
        return stack != nullptr && stack->quantity >= quest.requiredCount;
    }
    return quest.progress >= quest.requiredCount;
}

bool QuestEngine::turnInDynamic(core::GameState& state, const std::string& instanceId,
                                std::string& message) const {
    auto found = state.dynamicQuests.find(instanceId);
    if (found == state.dynamicQuests.end() || found->second.stage != 1) {
        message = "That board quest is not active.";
        return false;
    }
    auto& quest = found->second;
    if (state.world.day > quest.expiresDay) {
        expireDynamicQuests(state);
        message = "That board quest has expired.";
        return false;
    }
    if (!objectivesMetDynamic(state, quest)) {
        message = "The work for " + quest.name + " is not finished yet.";
        return false;
    }
    if (quest.objectiveType == "deliver_item") {
        const auto itemFound = items_.items().find(quest.targetId);
        if (itemFound == items_.items().end() ||
            !state.character.inventory.remove(quest.targetId, quest.requiredCount,
                                              itemFound->second.weight)) {
            message = "The requested goods are no longer in your pack.";
            return false;
        }
    }
    if (quest.rewardGold > 0)
        core::credit(state.character, {quest.rewardGold, core::Currency::Gold});
    if (quest.rewardFavor != 0 && !quest.favorNpcId.empty())
        state.npcFavor[quest.favorNpcId] += quest.rewardFavor;
    if (!quest.rewardKitId.empty()) {
        const auto kitItems = KitSystem::resolveById(data_, catalog_, quest.rewardKitId,
            "quest|" + quest.instanceId + "|" + std::to_string(state.world.day) + "|" +
                state.character.name);
        for (const auto& itemId : kitItems) {
            const auto itemFound = items_.items().find(itemId);
            if (itemFound != items_.items().end())
                state.character.inventory.add(itemFound->second, 1);
        }
    }
    quest.progress = quest.requiredCount;
    quest.stage = 2;
    quest.rewardGranted = true;
    message = "Turned in board quest: " + quest.name + " (+" +
        std::to_string(quest.rewardGold) + " gold).";
    if (!quest.chainNextTemplateId.empty()) {
        const auto* next = data_.questTemplate(quest.chainNextTemplateId);
        if (next != nullptr) {
            core::DynamicQuestState follow;
            follow.instanceId = "dq_" + std::to_string(state.nextQuestInstanceId++);
            follow.templateId = next->id;
            follow.name = next->name;
            follow.description = next->description;
            follow.townId = quest.townId;
            follow.giverNpcId = next->favorNpcId.empty() ? quest.giverNpcId
                                                         : next->favorNpcId;
            follow.objectiveType = next->objectiveType;
            follow.targetId = next->targetId;
            follow.requiredCount = std::max(1, next->requiredCount);
            follow.stage = 1;
            follow.acceptedDay = state.world.day;
            follow.expiresDay = state.world.day + std::max(1, next->expiresDays);
            follow.rewardGold = next->gold;
            follow.rewardFavor = next->favor;
            follow.favorNpcId = next->favorNpcId;
            follow.rewardKitId = next->kitId;
            follow.chainNextTemplateId = next->chainNextTemplateId;
            follow.expiryFavorPenalty = next->expiryFavorPenalty;
            state.dynamicQuests[follow.instanceId] = std::move(follow);
            message += " The next step in the chain is now open in your journal.";
        }
    }
    return true;
}

void QuestEngine::recordDynamicProgress(core::GameState& state, const std::string& type,
                                        const std::string& key, int amount) const {
    if (amount <= 0) return;
    for (auto& [id, quest] : state.dynamicQuests) {
        (void)id;
        if (quest.stage != 1) continue;
        if (quest.objectiveType != type) continue;
        if (quest.objectiveType == "deliver_item" || quest.objectiveType == "gather_item") {
            if (const auto* stack = state.character.inventory.stackFor(quest.targetId))
                quest.progress = std::min(quest.requiredCount, stack->quantity);
            continue;
        }
        if (!quest.targetId.empty() && quest.targetId != key) continue;
        if (quest.targetId.empty() && !key.empty()) continue;
        quest.progress = std::min(quest.requiredCount, quest.progress + amount);
    }
}

void QuestEngine::expireDynamicQuests(core::GameState& state) const {
    for (auto& [id, quest] : state.dynamicQuests) {
        (void)id;
        if (quest.stage != 1 || quest.expiryApplied) continue;
        if (quest.expiresDay > 0 && state.world.day <= quest.expiresDay) continue;
        quest.stage = 3;
        quest.expiryApplied = true;
        if (quest.expiryFavorPenalty > 0 && !quest.giverNpcId.empty())
            state.npcFavor[quest.giverNpcId] -= quest.expiryFavorPenalty;
    }
}

std::vector<std::string> QuestEngine::advanceDay(core::GameState& state) const {
    std::vector<std::string> messages;
    for (auto& [id, quest] : state.dynamicQuests) {
        if (quest.stage == 1 && quest.expiresDay > 0 && state.world.day > quest.expiresDay) {
            const int penalty = quest.expiryFavorPenalty;
            const std::string name = quest.name;
            expireDynamicQuests(state);
            messages.push_back("Board quest expired: " + name +
                (penalty > 0 ? " (-" + std::to_string(penalty) + " favor)" : "") + ".");
            break;
        }
    }
    // Expire unaccepted notices and refresh lazily when a town is visited.
    for (auto& [townId, board] : state.questBoards) {
        (void)townId;
        board.offers.erase(std::remove_if(board.offers.begin(), board.offers.end(),
            [&state](const core::QuestBoardOffer& offer) {
                return !offer.accepted && state.world.day > offer.expiresDay;
            }), board.offers.end());
    }
    // Keep completed/expired dynamic records bounded for the journal.
    if (state.dynamicQuests.size() > 64) {
        for (auto it = state.dynamicQuests.begin(); it != state.dynamicQuests.end();) {
            if (it->second.stage != 1 && state.world.day > it->second.expiresDay + 7)
                it = state.dynamicQuests.erase(it);
            else ++it;
        }
    }
    return messages;
}

} // namespace terra::systems
