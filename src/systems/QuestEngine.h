#pragma once

#include "config/BalanceConfig.h"
#include "core/GameState.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemRegistry.h"
#include "systems/ItemCatalog.h"

#include <string>

namespace terra::systems {

struct QuestProgressInfo {
    bool completed{false};
    std::string message;
};

// Applies quest objectives and rewards over the shared GameState. Progress for
// activity/travel/tournament/realm objectives is recorded by GameSession hooks;
// item objectives are evaluated against the inventory at turn-in.
class QuestEngine {
public:
    QuestEngine(const registry::GameDataRegistry& data,
                const registry::ItemRegistry& items,
                const config::BalanceConfig& balance);

    bool prerequisitesMet(const core::GameState& state,
                          const registry::QuestDefinition& definition,
                          std::string& reason) const;
    bool accept(core::GameState& state, const registry::QuestDefinition& definition,
                std::string& message);
    bool objectivesMet(const core::GameState& state,
                       const registry::QuestDefinition& definition) const;
    bool turnIn(core::GameState& state, const registry::QuestDefinition& definition,
                std::string& message);
    void recordActivity(core::GameState& state, const std::string& activityId);
    void recordTravel(core::GameState& state, const std::string& townId);
    void recordTournamentWin(core::GameState& state);
    void recordRealm(core::GameState& state, const std::string& realmId);
    void recordSiteClear(core::GameState& state, const std::string& templateId);
    void recordEscort(core::GameState& state);

    // Dynamic quest boards (v53): deterministic rotating local tasks with
    // persisted instances, chain progression, and expiry consequences.
    void ensureBoard(core::GameState& state, const std::string& townId) const;
    bool acceptBoardOffer(core::GameState& state, const std::string& townId,
                          const std::string& offerId, std::string& message) const;
    bool turnInDynamic(core::GameState& state, const std::string& instanceId,
                       std::string& message) const;
    void recordDynamicProgress(core::GameState& state, const std::string& type,
                               const std::string& key, int amount = 1) const;
    void expireDynamicQuests(core::GameState& state) const;
    std::vector<std::string> advanceDay(core::GameState& state) const;
    bool objectivesMetDynamic(const core::GameState& state,
                              const core::DynamicQuestState& quest) const;

private:
    void addProgress(core::GameState& state, const std::string& type,
                     const std::string& key);

    const registry::GameDataRegistry& data_;
    const registry::ItemRegistry& items_;
    const config::BalanceConfig& balance_;
    ItemCatalog catalog_;
};

} // namespace terra::systems
