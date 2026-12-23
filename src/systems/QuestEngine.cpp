#include "QuestEngine.h"

#include "systems/SocietyEngine.h"
#include "systems/KitSystem.h"

#include <algorithm>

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
}

void QuestEngine::recordTravel(core::GameState& state, const std::string& townId) {
    addProgress(state, "travel", townId);
}

void QuestEngine::recordTournamentWin(core::GameState& state) {
    addProgress(state, "tournament_win", "");
}

void QuestEngine::recordRealm(core::GameState& state, const std::string& realmId) {
    addProgress(state, "reach_realm", realmId);
}

void QuestEngine::recordSiteClear(core::GameState& state, const std::string& templateId) {
    addProgress(state, "clear_site", templateId);
}

void QuestEngine::recordEscort(core::GameState& state) {
    addProgress(state, "escort", "");
}

} // namespace terra::systems
