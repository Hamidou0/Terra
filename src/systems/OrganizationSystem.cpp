#include "OrganizationSystem.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {
namespace {

core::OrganizationType typeFromString(const std::string& type) {
    if (type == "sect") return core::OrganizationType::Sect;
    if (type == "guild") return core::OrganizationType::Guild;
    if (type == "clan") return core::OrganizationType::Clan;
    return core::OrganizationType::Other;
}

bool listContains(const std::vector<std::string>& values, const std::string& value) {
    return std::find(values.begin(), values.end(), value) != values.end();
}

void pushUnique(std::vector<std::string>& values, const std::string& value) {
    if (!listContains(values, value)) values.push_back(value);
}

const registry::OrganizationTaskDefinition* findTask(
    const registry::OrganizationDefinition& organization, const std::string& taskId) {
    for (const auto& task : organization.tasks)
        if (task.id == taskId) return &task;
    return nullptr;
}

bool promotionTasksDone(const core::OrganizationMembership& membership,
                        const registry::RankDefinition& rank) {
    for (const auto& taskId : rank.promotionTaskIds)
        if (!listContains(membership.promotionCompletedTaskIds, taskId)) return false;
    return true;
}

bool meetsThresholds(const core::OrganizationMembership& membership,
                     const registry::RankDefinition& rank) {
    return membership.contribution >= rank.minimumContribution &&
        membership.service >= rank.minimumService &&
        membership.reputation >= rank.minimumReputation &&
        membership.loyalty >= rank.minimumLoyalty &&
        promotionTasksDone(membership, rank);
}

// Applies a completed project to the existing town state. Effects are
// intentionally small and ride on the town pulse, stock, and relations rather
// than a parallel economy.
void applyProjectEffect(core::GameState& state,
                        const registry::GameDataRegistry& data,
                        const registry::OrganizationDefinition& organization,
                        const core::OrganizationWorldState& world,
                        const core::OrganizationProjectState& project,
                        long long day) {
    const std::string& townId = organization.headquartersTownId;
    if (townId.empty()) return;
    auto& influence = state.organizationWorld[organization.id].influenceByTown[townId];
    influence = std::clamp(influence + 8.0, 0.0, 100.0);
    state.organizationWorld[organization.id].publicStanding =
        std::clamp(state.organizationWorld[organization.id].publicStanding + 4.0,
            0.0, 100.0);

    if (project.effectKind == "patrol") {
        auto& pulse = state.townPulse[townId];
        pulse.banditSuppressedUntilDay =
            std::max(pulse.banditSuppressedUntilDay,
                day + static_cast<long long>(std::max(2.0, project.effectMagnitude)));
        pulse.pendingBanditBounties = std::max(0, pulse.pendingBanditBounties - 1);
    } else if (project.effectKind == "stock") {
        const registry::TownDefinition* town = nullptr;
        for (const auto& candidate : data.towns())
            if (candidate.id == townId) town = &candidate;
        if (town != nullptr) {
            for (const auto& building : town->buildings) {
                if (building.serviceType != "general_store" &&
                    building.serviceType != "tavern" &&
                    building.serviceType != "market" &&
                    building.serviceType != "alchemist")
                    continue;
                const std::string key = building.id + ":healing_pill";
                state.townStock[townId][key] +=
                    static_cast<int>(std::max(1.0, project.effectMagnitude));
                break;
            }
        }
    } else if (project.effectKind == "festival") {
        auto& pulse = state.townPulse[townId];
        pulse.activeEventKind = "festival";
        pulse.eventSeverity = 2;
        pulse.eventExpiresDay = day + 3;
        pulse.activeEventMessage = organization.name + ": " + project.title +
            " draws crowds into the streets.";
    } else if (project.effectKind == "recruit") {
        // Recruitment is represented as standing and a later recruitment bias;
        // the actual roster grows through the existing weekly NPC pass.
        state.organizationWorld[organization.id].publicStanding =
            std::clamp(state.organizationWorld[organization.id].publicStanding + 6.0,
                0.0, 100.0);
    } else if (project.effectKind == "sabotage") {
        for (const auto& rivalId : organization.rivalOrganizationIds) {
            auto& relation = state.organizationRelations[organization.id][rivalId];
            relation = std::clamp(relation - 8, -100, 100);
            state.organizationRelations[rivalId][organization.id] = relation;
            auto& rivalInfluence =
                state.organizationWorld[rivalId].influenceByTown[townId];
            rivalInfluence = std::clamp(rivalInfluence - 5.0, 0.0, 100.0);
        }
    }
    (void)world;
}

} // namespace

const registry::OrganizationDefinition* OrganizationSystem::findOrganization(
    const registry::GameDataRegistry& data, const std::string& organizationId) {
    for (const auto& organization : data.organizations())
        if (organization.id == organizationId) return &organization;
    return nullptr;
}

const registry::RankDefinition* OrganizationSystem::findRank(
    const registry::OrganizationDefinition& organization, const std::string& rankId) {
    for (const auto& rank : organization.ranks)
        if (rank.id == rankId) return &rank;
    return nullptr;
}

int OrganizationSystem::rankIndex(const registry::OrganizationDefinition& organization,
                                  const std::string& rankId) {
    for (std::size_t index = 0; index < organization.ranks.size(); ++index)
        if (organization.ranks[index].id == rankId) return static_cast<int>(index);
    return -1;
}

bool OrganizationSystem::isMember(const core::Character& character,
                                  const std::string& organizationId) {
    return membership(character, organizationId) != nullptr;
}

core::OrganizationMembership* OrganizationSystem::membership(
    core::Character& character, const std::string& organizationId) {
    for (auto& entry : character.society.memberships)
        if (entry.organizationId == organizationId) return &entry;
    return nullptr;
}

const core::OrganizationMembership* OrganizationSystem::membership(
    const core::Character& character, const std::string& organizationId) {
    for (const auto& entry : character.society.memberships)
        if (entry.organizationId == organizationId) return &entry;
    return nullptr;
}

bool OrganizationSystem::canApply(const core::GameState& state,
                                  const registry::GameDataRegistry& data,
                                  const core::Character& character,
                                  const std::string& organizationId,
                                  std::string& message) {
    const auto* organization = findOrganization(data, organizationId);
    if (organization == nullptr) {
        message = "That organization does not exist.";
        return false;
    }
    if (isMember(character, organizationId)) {
        message = "You already belong to " + organization->name + ".";
        return false;
    }
    if (organization->invitationOnly) {
        const auto favorIt = state.npcFavor.find(organization->inviteNpcId);
        const int favor = favorIt == state.npcFavor.end() ? 0 : favorIt->second;
        if (favor < static_cast<int>(std::ceil(organization->minimumInviteFavor))) {
            message = organization->name + " is invitation-only. Earn the trust of " +
                (organization->inviteNpcId.empty() ? "its contact" : organization->inviteNpcId) +
                " first.";
            return false;
        }
    }
    message.clear();
    return true;
}

bool OrganizationSystem::apply(core::GameState& state,
                               const registry::GameDataRegistry& data,
                               core::Character& character,
                               const std::string& organizationId,
                               std::string& message) {
    if (!canApply(state, data, character, organizationId, message)) return false;
    const auto* organization = findOrganization(data, organizationId);
    core::OrganizationMembership entry;
    entry.organizationId = organization->id;
    entry.type = typeFromString(organization->type);
    entry.rankId = organization->ranks.empty() ? std::string{} : organization->ranks.front().id;
    entry.loyalty = 5.0;
    entry.rankHistory.push_back(entry.rankId);
    if (organization->ranks.size() > 1)
        entry.promotionTaskIds = organization->ranks[1].promotionTaskIds;
    character.society.memberships.push_back(std::move(entry));
    message = "You are accepted into " + organization->name + " as " +
        (organization->ranks.empty() ? "a member" : organization->ranks.front().name) + ".";
    return true;
}

bool OrganizationSystem::canStartTask(const core::GameState& state,
                                      const registry::GameDataRegistry& data,
                                      const core::Character& character,
                                      const std::string& organizationId,
                                      const std::string& taskId, std::string& message) {
    const auto* organization = findOrganization(data, organizationId);
    if (organization == nullptr) {
        message = "That organization does not exist.";
        return false;
    }
    const auto* member = membership(character, organizationId);
    if (member == nullptr) {
        message = "You are not a member of " + organization->name + ".";
        return false;
    }
    const auto* task = findTask(*organization, taskId);
    if (task == nullptr) {
        message = "That task is not offered by this organization.";
        return false;
    }
    const int currentRank = rankIndex(*organization, member->rankId);
    if (currentRank < task->requiredRank) {
        message = "Your rank is too low for that task.";
        return false;
    }
    const auto cooldownIt = member->taskCooldownDays.find(taskId);
    if (cooldownIt != member->taskCooldownDays.end() &&
        state.world.day < cooldownIt->second) {
        message = "That task is on cooldown until day " +
            std::to_string(cooldownIt->second) + ".";
        return false;
    }
    if (task->promotionOnly &&
        !listContains(member->promotionTaskIds, taskId)) {
        message = "That task is reserved for a promotion trial.";
        return false;
    }
    message.clear();
    return true;
}

bool OrganizationSystem::completeTask(core::GameState& state,
                                      const registry::GameDataRegistry& data,
                                      core::Character& character,
                                      const std::string& organizationId,
                                      const std::string& taskId, std::string& message) {
    if (!canStartTask(state, data, character, organizationId, taskId, message))
        return false;
    const auto* organization = findOrganization(data, organizationId);
    const auto* task = findTask(*organization, taskId);
    auto* member = membership(character, organizationId);
    member->service += task->service;
    member->reputation += task->reputation;
    member->contribution += task->contribution;
    member->loyalty += task->loyalty;
    member->lastTaskDay = state.world.day;
    member->taskCooldownDays[taskId] = state.world.day + std::max(1, task->cooldownDays);
    pushUnique(member->completedTaskIds, taskId);
    if (listContains(member->promotionTaskIds, taskId))
        pushUnique(member->promotionCompletedTaskIds, taskId);

    // Visible service draws rival scrutiny; concealed members less so.
    const double heatGain = task->contribution * (member->affiliationConcealed ? 0.2 : 0.6);
    member->rivalHeat = std::clamp(member->rivalHeat + heatGain, 0.0, 100.0);
    if (member->rivalHeat >= 100.0 && !member->affiliationExposed) {
        member->affiliationExposed = true;
        member->affiliationConcealed = false;
        for (const auto& rivalId : organization->rivalOrganizationIds) {
            auto& relation = state.organizationRelations[organizationId][rivalId];
            relation = std::clamp(relation - 12, -100, 100);
            state.organizationRelations[rivalId][organizationId] = relation;
        }
        message += " Your affiliation is exposed to a rival organization.";
    }

    auto& world = state.organizationWorld[organizationId];
    if (!state.currentTownId.empty()) {
        auto& influence = world.influenceByTown[state.currentTownId];
        influence = std::clamp(influence + task->contribution * 0.25, 0.0, 100.0);
    }
    if (!world.project.projectId.empty() && world.project.outcome == "pending" &&
        world.project.playerEligible)
        world.project.progress += 5.0;

    std::string promotionMessage;
    if (refreshRanks(data, character, state.world.day)) {
        const auto* refreshed = membership(character, organizationId);
        if (refreshed != nullptr) {
            const auto* rank = findRank(*organization, refreshed->rankId);
            promotionMessage = " You are promoted to " +
                (rank != nullptr ? rank->name : refreshed->rankId) + ".";
        }
    }
    message = "You complete " + task->name + ". +" +
        std::to_string(static_cast<int>(std::lround(task->contribution))) +
        " contribution, +" +
        std::to_string(static_cast<int>(std::lround(task->service))) + " service." +
        promotionMessage;
    return true;
}

bool OrganizationSystem::refreshRanks(const registry::GameDataRegistry& data,
                                      core::Character& character, long long day) {
    bool changed = false;
    for (auto& entry : character.society.memberships) {
        const auto* organization = findOrganization(data, entry.organizationId);
        if (organization == nullptr || organization->ranks.empty()) continue;
        int current = rankIndex(*organization, entry.rankId);
        if (current < 0) current = 0;
        if (current + 1 < static_cast<int>(organization->ranks.size()) &&
            entry.promotionTaskIds.empty())
            entry.promotionTaskIds =
                organization->ranks[static_cast<std::size_t>(current + 1)]
                    .promotionTaskIds;
        while (current + 1 < static_cast<int>(organization->ranks.size())) {
            const auto& next = organization->ranks[static_cast<std::size_t>(current + 1)];
            if (!meetsThresholds(entry, next)) break;
            current += 1;
            entry.rankId = next.id;
            entry.lastPromotionDay = day;
            entry.lastTaskDay = day;
            pushUnique(entry.rankHistory, entry.rankId);
            entry.promotionTaskIds.clear();
            entry.promotionCompletedTaskIds.clear();
            if (current + 1 < static_cast<int>(organization->ranks.size())) {
                const auto& after =
                    organization->ranks[static_cast<std::size_t>(current + 1)];
                entry.promotionTaskIds = after.promotionTaskIds;
            }
            changed = true;
        }
        const int nextIndex = current + 1;
        if (nextIndex < static_cast<int>(organization->ranks.size())) {
            const auto& next = organization->ranks[static_cast<std::size_t>(nextIndex)];
            entry.promotionTaskIds = next.promotionTaskIds;
        }
    }
    return changed;
}

int OrganizationSystem::payDailyStipends(core::GameState& state,
                                         const registry::GameDataRegistry& data,
                                         core::Character& character, long long day,
                                         std::string& message) {
    int paid = 0;
    for (auto& entry : character.society.memberships) {
        if (entry.lastStipendDay == day) continue;
        const auto* organization = findOrganization(data, entry.organizationId);
        if (organization == nullptr) continue;
        const auto* rank = findRank(*organization, entry.rankId);
        if (rank == nullptr || rank->dailyStipend <= 0) continue;
        const std::string treasuryTown = organization->headquartersTownId.empty()
            ? state.currentTownId : organization->headquartersTownId;
        auto& treasury = state.townTreasury[treasuryTown];
        const int amount = std::min(rank->dailyStipend,
            static_cast<int>(std::max<long long>(0, treasury)));
        if (amount <= 0) continue;
        treasury -= amount;
        core::credit(character, {amount, core::Currency::Gold});
        entry.lastStipendDay = day;
        paid += amount;
    }
    if (paid > 0) message = "Organization stipends pay " + std::to_string(paid) + " gold.";
    return paid;
}

bool OrganizationSystem::applyIntrigue(core::GameState& state,
                                       const registry::GameDataRegistry& data,
                                       const std::string& organizationId,
                                       const std::string& side, std::string& message) {
    const auto* organization = findOrganization(data, organizationId);
    if (organization == nullptr) {
        message = "That organization does not exist.";
        return false;
    }
    if (!isMember(state.character, organizationId)) {
        message = "Only members can campaign inside " + organization->name + ".";
        return false;
    }
    if (side != "patron" && side != "rival") {
        message = "Choose to support the patron or the internal rival.";
        return false;
    }
    auto& world = state.organizationWorld[organizationId];
    if (world.patronNpcId.empty())
        world.patronNpcId = organization->inviteNpcId;
    if (world.internalRivalNpcId.empty())
        world.internalRivalNpcId = world.patronNpcId;
    if (world.politicalStability <= 0.0) world.politicalStability = 50.0;
    const std::string& targetId = side == "patron"
        ? world.patronNpcId : world.internalRivalNpcId;
    if (targetId.empty() ||
        (side == "rival" && targetId == world.patronNpcId)) {
        message = side == "patron"
            ? "This organization has no patron to back."
            : "This organization has no distinct internal rival yet.";
        return false;
    }
    core::Npc* target = nullptr;
    core::Npc* other = nullptr;
    for (auto& npc : state.world.npcs) {
        if (!npc.alive) continue;
        if (npc.persistentId == targetId) target = &npc;
        const std::string& otherId = side == "patron"
            ? world.internalRivalNpcId : world.patronNpcId;
        if (npc.persistentId == otherId) other = &npc;
    }
    if (target == nullptr) {
        message = "That political patron is no longer available.";
        return false;
    }
    if (!core::pay(state.character, {10, core::Currency::Gold})) {
        message = "Campaigning costs 10 gold.";
        return false;
    }
    auto* playerMembership = membership(state.character, organizationId);
    if (side == "patron") {
        world.patronInfluence = std::clamp(world.patronInfluence + 2.5, 0.0, 100.0);
        world.rivalInfluence = std::clamp(world.rivalInfluence - 0.5, 0.0, 100.0);
        world.politicalStability = std::clamp(world.politicalStability + 4.0, 0.0, 100.0);
        state.npcFavor[targetId] += 3;
        if (other != nullptr) state.npcFavor[other->persistentId] -= 1;
        if (playerMembership != nullptr) {
            playerMembership->loyalty = std::min(100.0, playerMembership->loyalty + 1.0);
            playerMembership->reputation = std::min(100.0, playerMembership->reputation + 0.5);
        }
    } else {
        world.rivalInfluence = std::clamp(world.rivalInfluence + 2.5, 0.0, 100.0);
        world.patronInfluence = std::clamp(world.patronInfluence - 0.5, 0.0, 100.0);
        world.politicalStability = std::clamp(world.politicalStability - 5.0, 0.0, 100.0);
        state.npcFavor[targetId] += 3;
        if (other != nullptr) state.npcFavor[other->persistentId] -= 1;
        if (playerMembership != nullptr) {
            playerMembership->contribution = std::min(1.0e6,
                playerMembership->contribution + 1.0);
            playerMembership->loyalty = std::max(0.0, playerMembership->loyalty - 0.5);
        }
    }
    world.lastPoliticalEvent = state.character.name + " backed " +
        target->character.name + " as " + side + " in " + organization->name + ".";
    state.chronicle.push_back({state.world.day,
        static_cast<int>(std::floor(state.hoursIntoDay)),
        organization->headquartersTownId.empty()
            ? state.currentTownId : organization->headquartersTownId,
        "society", world.lastPoliticalEvent, 1});
    message = world.lastPoliticalEvent;
    return true;
}

int OrganizationSystem::advanceWeek(core::GameState& state,
                                    const registry::GameDataRegistry& data,
                                    const config::BalanceConfig& balance,
                                    core::SeededRng& rng) {
    int events = 0;
    const long long day = state.world.day;
    for (const auto& organization : data.organizations()) {
        auto& world = state.organizationWorld[organization.id];
        if (world.patronNpcId.empty()) world.patronNpcId = organization.inviteNpcId;
        if (world.publicStanding <= 0.0) world.publicStanding = 50.0;

        // Assign functional roles from the current membership.
        world.roleHolders.clear();
        std::vector<std::pair<int, const core::Npc*>> members;
        for (const auto& npc : state.world.npcs) {
            if (!npc.alive) continue;
            for (const auto& entry : npc.character.society.memberships) {
                if (entry.organizationId != organization.id) continue;
                members.push_back({rankIndex(organization, entry.rankId), &npc});
            }
        }
        std::sort(members.begin(), members.end(),
            [](const auto& left, const auto& right) { return left.first > right.first; });
        if (!members.empty()) {
            world.roleHolders["elder"] = members.front().second->persistentId;
            for (std::size_t index = 1; index < members.size() && index < 4; ++index) {
                const char* role = index == 1 ? "steward"
                    : index == 2 ? "treasurer" : "enforcer";
                world.roleHolders[role] = members[index].second->persistentId;
            }
        }
        // Pick a distinct internal rival for the player's promotion track and
        // open political contest. The leading member is the patron.
        if (!members.empty()) {
            if (world.patronNpcId.empty() ||
                std::none_of(members.begin(), members.end(),
                    [&world](const auto& entry) {
                        return entry.second->persistentId == world.patronNpcId;
                    })) {
                world.patronNpcId = members.front().second->persistentId;
            }
            if (world.internalRivalNpcId.empty() ||
                world.internalRivalNpcId == world.patronNpcId) {
                world.internalRivalNpcId.clear();
                for (const auto& [rank, npc] : members) {
                    (void)rank;
                    if (npc->persistentId == world.patronNpcId) continue;
                    world.internalRivalNpcId = npc->persistentId;
                    break;
                }
            }
        }
        if (world.politicalStability <= 0.0) world.politicalStability = 50.0;
        const auto influenceOf = [&](const std::string& npcId) {
            if (npcId.empty()) return 0.0;
            for (const auto& [rank, npc] : members) {
                if (npc->persistentId != npcId) continue;
                double score = 1.0 + std::max(0, rank) * 0.8;
                for (const auto& entry : npc->character.society.memberships) {
                    if (entry.organizationId != organization.id) continue;
                    score += entry.loyalty * 0.03 + entry.reputation * 0.04 +
                        entry.service * 0.01;
                    break;
                }
                for (const auto& [role, holder] : world.roleHolders) {
                    if (holder != npcId) continue;
                    if (role == "elder") score += 2.0;
                    else if (role == "steward" || role == "treasurer") score += 1.0;
                    else score += 0.4;
                }
                return score;
            }
            return 0.0;
        };
        world.patronInfluence = influenceOf(world.patronNpcId);
        world.rivalInfluence = influenceOf(world.internalRivalNpcId);
        if (!world.patronNpcId.empty() && !world.internalRivalNpcId.empty()) {
            const bool challengerLeads = world.rivalInfluence >
                world.patronInfluence + 1.25;
            if (challengerLeads && day - world.lastPowerShiftDay >= 30 &&
                rng.chance(0.40)) {
                const std::string oldPatron = world.patronNpcId;
                std::swap(world.patronNpcId, world.internalRivalNpcId);
                world.roleHolders["elder"] = world.patronNpcId;
                world.lastPowerShiftDay = day;
                world.politicalStability =
                    std::clamp(world.politicalStability - 15.0, 0.0, 100.0);
                const std::string patronName = [&] {
                    for (const auto& [rank, npc] : members) {
                        (void)rank;
                        if (npc->persistentId == world.patronNpcId)
                            return npc->character.name;
                    }
                    return world.patronNpcId;
                }();
                const std::string oldName = [&] {
                    for (const auto& [rank, npc] : members) {
                        (void)rank;
                        if (npc->persistentId == oldPatron)
                            return npc->character.name;
                    }
                    return oldPatron;
                }();
                world.lastPoliticalEvent = patronName + " unseats " + oldName +
                    " as patron of " + organization.name + ".";
                state.chronicle.push_back({day,
                    static_cast<int>(std::floor(state.hoursIntoDay)),
                    organization.headquartersTownId, "society",
                    world.lastPoliticalEvent, 1});
                ++events;
            } else {
                const double shift = world.patronInfluence >= world.rivalInfluence
                    ? 1.5 : -1.5;
                world.politicalStability =
                    std::clamp(world.politicalStability + shift, 10.0, 95.0);
            }
            if (world.politicalStability < 35.0 && rng.chance(0.25)) {
                world.publicStanding =
                    std::clamp(world.publicStanding - 3.0, 0.0, 100.0);
                world.lastPoliticalEvent = "A faction feud shakes " + organization.name + ".";
                state.chronicle.push_back({day,
                    static_cast<int>(std::floor(state.hoursIntoDay)),
                    organization.headquartersTownId, "society",
                    world.lastPoliticalEvent, 1});
                ++events;
            } else if (world.politicalStability > 70.0 && rng.chance(0.15)) {
                world.publicStanding =
                    std::clamp(world.publicStanding + 1.0, 0.0, 100.0);
            }
        }

        // Start a new project when none is active and the cooldown has passed.
        if (world.project.projectId.empty() ||
            (world.project.outcome != "pending" && world.lastProjectDay + 7 <= day)) {
            if (!organization.projects.empty() && world.lastProjectDay + 7 <= day) {
                const std::size_t pick = static_cast<std::size_t>(
                    rng.rangeInt(0, static_cast<int>(organization.projects.size()) - 1));
                const auto& project = organization.projects[pick];
                world.project = {};
                world.project.projectId = project.id;
                world.project.title = project.name;
                world.project.kind = project.kind;
                world.project.startedDay = day;
                world.project.expiresDay = day + project.durationDays;
                world.project.target = project.targetProgress;
                world.project.effectMagnitude = project.effectMagnitude;
                world.project.effectKind = project.effectKind;
                world.project.outcome = "pending";
                world.lastProjectDay = day;
                ++events;
            }
        }
        if (world.project.projectId.empty() || world.project.outcome != "pending")
            continue;

        // NPC members contribute each week.
        for (const auto& npc : state.world.npcs) {
            if (!npc.alive || npc.lifeStage == "child") continue;
            for (const auto& entry : npc.character.society.memberships) {
                if (entry.organizationId != organization.id) continue;
                const int rank = std::max(0, rankIndex(organization, entry.rankId));
                double contribution = 0.35 + rank * 0.20 + entry.loyalty * 0.02;
                for (const auto& [role, holder] : world.roleHolders) {
                    (void)role;
                    if (holder == npc.persistentId) contribution += 0.5;
                }
                const double stabilityFactor = 0.75 +
                    std::clamp(world.politicalStability, 0.0, 100.0) / 200.0;
                world.project.progress += contribution * stabilityFactor;
                break;
            }
        }

        if (world.project.progress >= world.project.target) {
            world.project.outcome = "success";
            const auto* definition = [&]() -> const registry::OrganizationProjectDefinition* {
                for (const auto& project : organization.projects)
                    if (project.id == world.project.projectId) return &project;
                return nullptr;
            }();
            if (definition != nullptr)
                applyProjectEffect(state, data, organization, world,
                    world.project, day);
            state.chronicle.push_back({day,
                static_cast<int>(std::floor(state.hoursIntoDay)),
                organization.headquartersTownId, "society",
                organization.name + " completes " + world.project.title + ".",
                1});
            ++events;
        } else if (day > world.project.expiresDay) {
            world.project.outcome = "failed";
            world.publicStanding =
                std::clamp(world.publicStanding - 5.0, 0.0, 100.0);
            state.chronicle.push_back({day,
                static_cast<int>(std::floor(state.hoursIntoDay)),
                organization.headquartersTownId, "society",
                organization.name + " fails to finish " + world.project.title + ".",
                1});
            ++events;
        }
    }
    (void)balance;
    // Slow diplomacy pulse: allied organizations announce joint ventures;
    // hostile ones trade accusations and jostle for influence.
    if (day % 28 == 0) {
        for (std::size_t i = 0; i < data.organizations().size(); ++i) {
            for (std::size_t j = i + 1; j < data.organizations().size(); ++j) {
                const auto& first = data.organizations()[i];
                const auto& second = data.organizations()[j];
                const int relation = state.organizationRelations[first.id][second.id];
                if (relation >= 40) {
                    state.organizationWorld[first.id].publicStanding =
                        std::clamp(state.organizationWorld[first.id].publicStanding + 2.0,
                            0.0, 100.0);
                    state.organizationWorld[second.id].publicStanding =
                        std::clamp(state.organizationWorld[second.id].publicStanding + 2.0,
                            0.0, 100.0);
                    state.chronicle.push_back({day,
                        static_cast<int>(std::floor(state.hoursIntoDay)),
                        first.headquartersTownId, "society",
                        first.name + " and " + second.name +
                            " announce a joint venture.", 1});
                    ++events;
                } else if (relation <= -40) {
                    auto& firstInfluence =
                        state.organizationWorld[first.id].influenceByTown[
                            first.headquartersTownId];
                    auto& secondInfluence =
                        state.organizationWorld[second.id].influenceByTown[
                            second.headquartersTownId];
                    firstInfluence = std::clamp(firstInfluence - 1.0, 0.0, 100.0);
                    secondInfluence = std::clamp(secondInfluence - 1.0, 0.0, 100.0);
                    state.chronicle.push_back({day,
                        static_cast<int>(std::floor(state.hoursIntoDay)),
                        first.headquartersTownId, "society",
                        first.name + " and " + second.name +
                            " trade accusations over influence.", 1});
                    ++events;
                }
            }
        }
    }
    return events;
}

} // namespace terra::systems
