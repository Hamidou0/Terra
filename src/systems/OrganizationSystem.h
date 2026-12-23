#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "core/GameState.h"
#include "core/Rng.h"
#include "registry/GameDataRegistry.h"

#include <string>

namespace terra::systems {

// Pure organization rules: membership, tasks, promotion trials, projects,
// rank perks, and rival scrutiny. GameSession owns time and command plumbing.
class OrganizationSystem {
public:
    static const registry::OrganizationDefinition* findOrganization(
        const registry::GameDataRegistry& data, const std::string& organizationId);
    static const registry::RankDefinition* findRank(
        const registry::OrganizationDefinition& organization, const std::string& rankId);
    static int rankIndex(const registry::OrganizationDefinition& organization,
                         const std::string& rankId);
    static bool isMember(const core::Character& character, const std::string& organizationId);
    static core::OrganizationMembership* membership(core::Character& character,
                                                    const std::string& organizationId);
    static const core::OrganizationMembership* membership(
        const core::Character& character, const std::string& organizationId);

    static bool canApply(const core::GameState& state,
                         const registry::GameDataRegistry& data,
                         const core::Character& character,
                         const std::string& organizationId, std::string& message);
    static bool apply(core::GameState& state, const registry::GameDataRegistry& data,
                      core::Character& character, const std::string& organizationId,
                      std::string& message);

    static bool canStartTask(const core::GameState& state,
                             const registry::GameDataRegistry& data,
                             const core::Character& character,
                             const std::string& organizationId,
                             const std::string& taskId, std::string& message);
    static bool completeTask(core::GameState& state,
                             const registry::GameDataRegistry& data,
                             core::Character& character,
                             const std::string& organizationId,
                             const std::string& taskId, std::string& message);

    // Recomputes ranks from thresholds plus promotion trials. Returns true if
    // any membership changed rank.
    static bool refreshRanks(const registry::GameDataRegistry& data,
                             core::Character& character, long long day);

    // Pays daily rank stipends from the headquarters town treasury.
    static int payDailyStipends(core::GameState& state,
                                const registry::GameDataRegistry& data,
                                core::Character& character, long long day,
                                std::string& message);

    // Member political action: back the patron or internal rival with coin
    // (10 gold), shifting influence, stability, and favor.
    static bool applyIntrigue(core::GameState& state,
                              const registry::GameDataRegistry& data,
                              const std::string& organizationId,
                              const std::string& side, std::string& message);

    // Weekly project progress, completion effects, roles, and diplomacy drift.
    static int advanceWeek(core::GameState& state,
                           const registry::GameDataRegistry& data,
                           const config::BalanceConfig& balance,
                           core::SeededRng& rng);
};

} // namespace terra::systems
