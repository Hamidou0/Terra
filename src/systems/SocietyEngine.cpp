#include "SocietyEngine.h"

#include "systems/TownEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace terra::systems {

SocietyEngine::EconomyReport SocietyEngine::advanceEconomy(
    core::GameState& state, const config::BalanceConfig& balance,
    const registry::GameDataRegistry& data) {
    EconomyReport report;
    // Back each town's reserve from its population the first time it is used.
    for (const auto& town : data.towns()) {
        auto& treasury = state.townTreasury[town.id];
        if (treasury <= 0)
            treasury = static_cast<long long>(std::max(1, town.population)) *
                balance.society.townTreasuryPerCitizen;
    }
    for (auto& npc : state.world.npcs) {
        if (!npc.alive) continue;
        auto& treasury = state.townTreasury[npc.settlementId];
        const bool employed = !npc.workplaceId.empty() && npc.lifeStage != "child";
        if (employed) {
            const int dailyWage = npc.dailyWage > 0
                ? npc.dailyWage : balance.society.npcDailyWage;
            const int paid = static_cast<int>(std::min<long long>(
                dailyWage, treasury));
            treasury -= paid;
            core::credit(npc.character, {paid, core::Currency::Gold});
            report.wages += paid;
        }
        // Room, board, and taxes flow back to the town.
        const int cost = std::min(balance.society.npcDailyLivingCost,
            npc.character.goldCoins);
        if (cost > 0) core::pay(npc.character, {cost, core::Currency::Gold});
        treasury += cost;
        report.taxes += cost;
        // Wages buy household food; the larder keeps NPCs off the shop shelves.
        while (balance.society.npcRationPrice > 0 &&
               npc.larder < balance.society.npcLarderCap &&
               npc.character.goldCoins >= balance.society.npcRationPrice) {
            core::pay(npc.character, {balance.society.npcRationPrice, core::Currency::Gold});
            treasury += balance.society.npcRationPrice;
            ++npc.larder;
        }
        if (!employed) continue;
        const registry::TownDefinition* town = nullptr;
        for (const auto& candidate : data.towns())
            if (candidate.id == npc.settlementId) town = &candidate;
        if (town == nullptr) continue;
        for (const auto& building : town->buildings) {
            const auto stocked = TownEngine::stockedItemIds(state, town->id, building);
            if (building.id != npc.workplaceId || stocked.empty()) continue;
            std::uint64_t hash = 1469598103934665603ull;
            for (char ch : npc.persistentId) {
                hash ^= static_cast<unsigned char>(ch);
                hash *= 1099511628211ull;
            }
            hash ^= static_cast<std::uint64_t>(state.world.day);
            const double roll = static_cast<double>(hash % 1000) / 1000.0;
            if (roll >= balance.society.productionChancePerWorker) break;
            const std::string& itemId = stocked[hash % stocked.size()];
            auto& stock = state.townStock[town->id][building.id + ":" + itemId];
            if (stock < balance.society.productionStockCap) {
                ++stock;
                ++report.produced;
            }
            break;
        }
    }
    return report;
}

int SocietyEngine::advanceOrganizations(core::GameState& state,
                                       const config::BalanceConfig& balance,
                                       const registry::GameDataRegistry& data,
                                       core::SeededRng& rng) {
    if (data.organizations().empty()) return 0;
    int events = 0;
    const auto typeFrom = [](const std::string& type) {
        if (type == "sect") return core::OrganizationType::Sect;
        if (type == "guild") return core::OrganizationType::Guild;
        if (type == "clan") return core::OrganizationType::Clan;
        return core::OrganizationType::Other;
    };
    for (auto& npc : state.world.npcs) {
        if (!npc.alive || npc.lifeStage == "child") continue;
        if (!npc.character.society.memberships.empty()) {
            // Members serve, and service can earn a promotion.
            if (rng.chance(0.25)) {
                auto& membership = npc.character.society.memberships.front();
                membership.contribution += rng.rangeInt(0, 2);
                membership.reputation += rng.rangeInt(0, 1) * 0.5;
                const std::string previousRank = membership.rankId;
                refreshRanks(data, npc.character);
                if (membership.rankId != previousRank) ++events;
            }
            continue;
        }
        if (!rng.chance(balance.society.organizationRecruitChance)) continue;
        // Prefer an organization whose name shares the town's root
        // (green_river_clan in green_river_town); otherwise any.
        const std::string& townId = npc.settlementId;
        const auto firstBreak = townId.find('_');
        const auto secondBreak = firstBreak == std::string::npos
            ? std::string::npos : townId.find('_', firstBreak + 1);
        const std::string root = secondBreak == std::string::npos
            ? townId : townId.substr(0, secondBreak);
        const registry::OrganizationDefinition* chosen = nullptr;
        for (const auto& organization : data.organizations())
            if (!root.empty() && organization.id.rfind(root, 0) == 0) {
                chosen = &organization;
                break;
            }
        if (chosen == nullptr)
            chosen = &data.organizations()[static_cast<std::size_t>(
                rng.rangeInt(0, static_cast<int>(data.organizations().size()) - 1))];
        core::OrganizationMembership membership;
        membership.organizationId = chosen->id;
        membership.type = typeFrom(chosen->type);
        membership.rankId = chosen->ranks.empty() ? std::string{}
                                                  : chosen->ranks.front().id;
        membership.loyalty = 5.0;
        npc.character.society.memberships.push_back(std::move(membership));
        ++events;
    }
    if (rng.chance(balance.society.organizationRelationDriftChance)) {
        for (const auto& first : data.organizations()) {
            for (const auto& second : data.organizations()) {
                if (first.id == second.id) continue;
                int& relation = state.organizationRelations[first.id][second.id];
                relation = std::clamp(relation + rng.rangeInt(-2, 2), -100, 100);
            }
        }
    }
    // Poaching follows rivalry: hostile organizations may pull members across
    // through existing social pressure. Low-loyalty members can also drift out.
    for (auto& npc : state.world.npcs) {
        if (!npc.alive || npc.character.society.memberships.empty()) continue;
        auto& entry = npc.character.society.memberships.front();
        if (entry.loyalty <= 0.0 && rng.chance(0.10)) {
            const std::string former = entry.organizationId;
            npc.character.society.memberships.erase(
                npc.character.society.memberships.begin());
            if (npc.settlementId == state.currentTownId)
                state.chronicle.push_back({state.world.day,
                    static_cast<int>(std::floor(state.hoursIntoDay)),
                    npc.settlementId, "society",
                    npc.character.name + " leaves " + former + ".", 1});
            ++events;
            continue;
        }
        const auto* organization = [&]() -> const registry::OrganizationDefinition* {
            for (const auto& candidate : data.organizations())
                if (candidate.id == entry.organizationId) return &candidate;
            return nullptr;
        }();
        if (organization == nullptr) continue;
        for (const auto& rivalId : organization->rivalOrganizationIds) {
            const int relation = state.organizationRelations[organization->id][rivalId];
            if (relation > -30 || !rng.chance(0.05)) continue;
            for (const auto& rival : data.organizations()) {
                if (rival.id != rivalId || rival.ranks.empty()) continue;
                entry.organizationId = rival.id;
                entry.type = rival.type == "sect" ? core::OrganizationType::Sect
                    : rival.type == "guild" ? core::OrganizationType::Guild
                    : rival.type == "clan" ? core::OrganizationType::Clan
                    : core::OrganizationType::Other;
                entry.rankId = rival.ranks.front().id;
                entry.loyalty = 5.0;
                entry.contribution = 0.0;
                entry.service = 0.0;
                entry.reputation = 0.0;
                entry.promotionTaskIds.clear();
                entry.promotionCompletedTaskIds.clear();
                if (npc.settlementId == state.currentTownId)
                    state.chronicle.push_back({state.world.day,
                        static_cast<int>(std::floor(state.hoursIntoDay)),
                        npc.settlementId, "society",
                        npc.character.name + " is poached by " + rival.name + ".", 1});
                ++events;
                break;
            }
            break;
        }
    }
    return events;
}

bool SocietyEngine::recordTask(terra::core::SocialProfile& profile, const std::string& organizationId,
                               const terra::core::OrganizationTaskOutcome& outcome) {
    const auto found = std::find_if(profile.memberships.begin(), profile.memberships.end(),
        [&organizationId](const auto& item) { return item.organizationId == organizationId; });
    if (found == profile.memberships.end()) return false;
    found->service = std::max(0.0, found->service + outcome.service);
    found->reputation = std::max(0.0, found->reputation + outcome.reputation);
    found->contribution = std::max(0.0, found->contribution + outcome.contribution);
    found->loyalty = std::max(0.0, found->loyalty + outcome.loyalty);
    return true;
}

void SocietyEngine::recordRelationshipEvent(terra::core::SocialProfile& profile,
                                             const std::string& characterId,
                                             const std::string& namedState,
                                             const std::string& event) {
    adjustRelationship(profile, characterId, 0.0, 0.0, -1, event, namedState);
}

void SocietyEngine::adjustRelationship(terra::core::SocialProfile& profile,
                                       const std::string& characterId,
                                       double affinityDelta, double familiarityDelta,
                                       long long day, const std::string& event,
                                       const std::string& stateHint) {
    auto found = std::find_if(profile.relationships.begin(), profile.relationships.end(),
        [&characterId](const auto& relation) {
            return relation.otherCharacterId == characterId;
        });
    if (found == profile.relationships.end()) {
        core::Relationship relationship;
        relationship.otherCharacterId = characterId;
        profile.relationships.push_back(std::move(relationship));
        found = profile.relationships.end() - 1;
    }
    found->affinity = std::clamp(found->affinity + affinityDelta, -100.0, 100.0);
    found->familiarity = std::clamp(found->familiarity + familiarityDelta, 0.0, 100.0);
    found->lastInteractionDay = day;
    found->lastEvent = event;
    if (!event.empty()) {
        found->rememberedEvents.push_back(event);
        if (found->rememberedEvents.size() > 8)
            found->rememberedEvents.erase(found->rememberedEvents.begin());
    }
    // Bound the relationship list; keep special ties and the strongest bonds.
    if (profile.relationships.size() > 64) {
        auto weakest = profile.relationships.end();
        for (auto it = profile.relationships.begin(); it != profile.relationships.end(); ++it) {
            if (it->namedState == "kin" || it->namedState == "family" ||
                it->namedState == "mentor" || it->namedState == "student" ||
                it->namedState == "debtor" || it->otherCharacterId == "player")
                continue;
            if (weakest == profile.relationships.end() ||
                std::abs(it->affinity) < std::abs(weakest->affinity))
                weakest = it;
        }
        if (weakest != profile.relationships.end())
            profile.relationships.erase(weakest);
    }
    const auto isTieState = [](const std::string& value) {
        return value == "acquaintance" || value == "friend" || value == "rival" ||
            value == "enemy" || value == "kin" || value == "family" ||
            value == "mentor" || value == "student" || value == "debtor";
    };
    const std::string& previous = found->namedState;
    if (isTieState(stateHint)) {
        found->namedState = stateHint;
    } else if (previous == "kin" || previous == "family" ||
               previous == "mentor" || previous == "student" ||
               previous == "debtor") {
        // Family, mentorship, and debt ties persist until an explicit change.
    } else if (found->affinity <= -60.0) {
        found->namedState = "enemy";
    } else if (found->affinity <= -25.0) {
        found->namedState = "rival";
    } else if (found->affinity >= 55.0) {
        found->namedState = "friend";
    } else {
        found->namedState = "acquaintance";
    }
}

void SocietyEngine::refreshRanks(const registry::GameDataRegistry& data,
                                 terra::core::Character& character) {
    for (auto& membership : character.society.memberships) {
        const registry::OrganizationDefinition* organization = nullptr;
        for (const auto& candidate : data.organizations())
            if (candidate.id == membership.organizationId) organization = &candidate;
        if (organization == nullptr) continue;
        std::string bestRank = membership.rankId;
        double bestMinimum = -1.0;
        for (const auto& rank : organization->ranks) {
            if (rank.minimumContribution <= membership.contribution &&
                rank.minimumContribution > bestMinimum) {
                bestMinimum = rank.minimumContribution;
                bestRank = rank.id;
            }
        }
        if (!bestRank.empty()) membership.rankId = bestRank;
    }
}

bool SocietyEngine::isAffiliationKnown(const terra::core::OrganizationMembership& membership,
                                      bool witnessed, bool recordFound, double observerDiscover,
                                      double concealmentStrength) {
    if (witnessed || recordFound) return true;
    // Concealment raises the bar; overwhelming perception still sees through.
    const double threshold = membership.affiliationConcealed
        ? concealmentStrength * 2.0 : concealmentStrength;
    return observerDiscover > threshold;
}

} // namespace terra::systems
