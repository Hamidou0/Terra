#include "app/GameSession.h"

#include "core/Economy.h"
#include "systems/OrganizationSystem.h"
#include "systems/KitSystem.h"
#include "systems/SocietyEngine.h"

#include <algorithm>
#include <cmath>

namespace terra::app {

bool GameSession::applyToOrganization(const std::string& organizationId,
                                      std::string& message) {
    if (!hasCharacter()) {
        message = "No character is active.";
        return false;
    }
    if (!systems::OrganizationSystem::apply(state_, data_, character(),
            organizationId, message))
        return false;
    recordChronicle("society", message, 1, state_.currentTownId);
    recordEvent(core::DomainEventType::Custom, message);
    return true;
}

bool GameSession::startOrganizationTask(const std::string& organizationId,
                                        const std::string& taskId,
                                        std::string& message) {
    if (!hasCharacter()) {
        message = "No character is active.";
        return false;
    }
    if (state_.activity.active) {
        message = "Finish the current activity before taking an organization task.";
        return false;
    }
    if (!systems::OrganizationSystem::canStartTask(state_, data_, character(),
            organizationId, taskId, message))
        return false;
    const auto* organization = systems::OrganizationSystem::findOrganization(
        data_, organizationId);
    if (organization == nullptr) {
        message = "That organization does not exist.";
        return false;
    }
    const registry::OrganizationTaskDefinition* task = nullptr;
    for (const auto& candidate : organization->tasks)
        if (candidate.id == taskId) task = &candidate;
    if (task == nullptr) {
        message = "That task is not offered.";
        return false;
    }
    if (state_.activity.active) {
        message = "Finish the current activity first.";
        return false;
    }
    std::string previousRank;
    if (const auto* membership = systems::OrganizationSystem::membership(
            character(), organizationId))
        previousRank = membership->rankId;
    // Organization tasks consume their configured hours directly; they are
    // abstract duties rather than a full timed activity bar.
    if (task->hours > 0) advanceHours(static_cast<double>(task->hours));
    if (!systems::OrganizationSystem::completeTask(state_, data_, character(),
            organizationId, taskId, message))
        return false;
    if (const auto* membership = systems::OrganizationSystem::membership(
            character(), organizationId))
        grantPromotionKits(organizationId, previousRank, membership->rankId);
    recordChronicle("society", message, 1, state_.currentTownId);
    recordEvent(core::DomainEventType::Custom, message);
    return true;
}

std::vector<std::string> GameSession::organizationStockItemIds(
        const std::string& organizationId, const std::string& rankId) const {
    const auto* organization = systems::OrganizationSystem::findOrganization(
        data_, organizationId);
    if (organization == nullptr) return {};
    const auto* rank = systems::OrganizationSystem::findRank(*organization, rankId);
    if (rank == nullptr) return {};
    std::vector<std::string> result = rank->stockItemIds;
    const int currentIndex = systems::OrganizationSystem::rankIndex(*organization, rank->id);
    const std::string seedKey = "rank|" + organizationId + "|" + rank->id;
    result = systems::KitSystem::mergeUnique(result,
        systems::KitSystem::resolveById(data_, catalog_, rank->stockKitId, seedKey));
    for (int index = 0; index <= currentIndex; ++index) {
        const auto& unlocked = organization->ranks[static_cast<std::size_t>(index)];
        for (const auto& kitId : unlocked.stockKitIds) {
            const auto items = systems::KitSystem::resolveById(data_, catalog_, kitId,
                "rank|" + organizationId + "|" + unlocked.id);
            result = systems::KitSystem::mergeUnique(result, items);
        }
    }
    return result;
}

bool GameSession::buyOrganizationStock(const std::string& organizationId,
                                       const std::string& itemId,
                                       std::string& message) {
    if (!hasCharacter()) {
        message = "No character is active.";
        return false;
    }
    const auto* organization = systems::OrganizationSystem::findOrganization(
        data_, organizationId);
    if (organization == nullptr) {
        message = "That organization does not exist.";
        return false;
    }
    const auto* member = systems::OrganizationSystem::membership(
        character(), organizationId);
    if (member == nullptr) {
        message = "You are not a member of " + organization->name + ".";
        return false;
    }
    const auto* rank = systems::OrganizationSystem::findRank(*organization,
        member->rankId);
    const auto stockIds = organizationStockItemIds(organizationId, member->rankId);
    if (rank == nullptr ||
        std::find(stockIds.begin(), stockIds.end(), itemId) == stockIds.end()) {
        message = "That item is not available at your rank.";
        return false;
    }
    const auto itemIt = items_.items().find(itemId);
    if (itemIt == items_.items().end()) {
        message = "That rank-shop item is not configured.";
        return false;
    }
    const double discount = std::clamp(rank->shopDiscount, 0.0, 0.75);
    const int price = std::max(1, static_cast<int>(std::ceil(
        itemIt->second.value * 1.5 * (1.0 - discount))));
    if (!core::pay(character(), {price, core::Currency::Gold})) {
        message = "You cannot afford " + itemIt->second.name + " (" +
            std::to_string(price) + " gold).";
        return false;
    }
    if (!character().inventory.add(itemIt->second, 1)) {
        core::credit(character(), {price, core::Currency::Gold});
        message = "You have no room for " + itemIt->second.name + ".";
        return false;
    }
    message = "You buy " + itemIt->second.name + " from the " +
        organization->name + " rank shop for " + std::to_string(price) + " gold.";
    recordEvent(core::DomainEventType::Item, message);
    return true;
}


std::string GameSession::npcSocialSummary(const core::Npc& npc) const {
    std::string text;
    const auto& relationships = npc.character.society.relationships;
    if (relationships.empty()) return "No recorded ties.";
    std::vector<const core::Relationship*> ties;
    ties.reserve(relationships.size());
    for (const auto& relationship : relationships)
        if (relationship.otherCharacterId != "player") ties.push_back(&relationship);
    std::sort(ties.begin(), ties.end(), [](const auto* left, const auto* right) {
        return std::abs(left->affinity) > std::abs(right->affinity);
    });
    int shown = 0;
    for (const auto* tie : ties) {
        if (shown >= 3) break;
        std::string name = tie->otherCharacterId;
        if (const auto* other = findNpc(tie->otherCharacterId))
            name = other->character.name;
        if (shown > 0) text += " | ";
        text += name + " (" + tie->namedState + ", " +
            std::to_string(static_cast<int>(std::lround(tie->affinity))) + ")";
        ++shown;
    }
    if (text.empty()) text = "No strong ties.";
    if (!npc.mentorId.empty()) {
        const auto* mentor = findNpc(npc.mentorId);
        text += " | Mentor: " + (mentor ? mentor->character.name : npc.mentorId);
    }
    if (!npc.apprenticeIds.empty())
        text += " | Apprentices: " + std::to_string(npc.apprenticeIds.size());
    return text;
}

} // namespace terra::app
