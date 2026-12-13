#include "SocietyEngine.h"

#include <algorithm>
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
            npc.character.goldCoins += paid;
            report.wages += paid;
        }
        // Room, board, and taxes flow back to the town.
        const int cost = std::min(balance.society.npcDailyLivingCost,
            npc.character.goldCoins);
        npc.character.goldCoins -= cost;
        treasury += cost;
        report.taxes += cost;
        // Wages buy household food; the larder keeps NPCs off the shop shelves.
        while (balance.society.npcRationPrice > 0 &&
               npc.larder < balance.society.npcLarderCap &&
               npc.character.goldCoins >= balance.society.npcRationPrice) {
            npc.character.goldCoins -= balance.society.npcRationPrice;
            treasury += balance.society.npcRationPrice;
            ++npc.larder;
        }
        if (!employed) continue;
        const registry::TownDefinition* town = nullptr;
        for (const auto& candidate : data.towns())
            if (candidate.id == npc.settlementId) town = &candidate;
        if (town == nullptr) continue;
        for (const auto& building : town->buildings) {
            if (building.id != npc.workplaceId || building.stockItemIds.empty()) continue;
            std::uint64_t hash = 1469598103934665603ull;
            for (char ch : npc.persistentId) {
                hash ^= static_cast<unsigned char>(ch);
                hash *= 1099511628211ull;
            }
            hash ^= static_cast<std::uint64_t>(state.world.day);
            const double roll = static_cast<double>(hash % 1000) / 1000.0;
            if (roll >= balance.society.productionChancePerWorker) break;
            const std::string& itemId =
                building.stockItemIds[hash % building.stockItemIds.size()];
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
    auto found = std::find_if(profile.relationships.begin(), profile.relationships.end(),
        [&characterId](const auto& relation) { return relation.otherCharacterId == characterId; });
    if (found == profile.relationships.end()) {
        profile.relationships.push_back({characterId, namedState, {event}});
        return;
    }
    found->namedState = namedState;
    found->rememberedEvents.push_back(event);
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
