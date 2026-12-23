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

private:
    void addProgress(core::GameState& state, const std::string& type,
                     const std::string& key);

    const registry::GameDataRegistry& data_;
    const registry::ItemRegistry& items_;
    const config::BalanceConfig& balance_;
    ItemCatalog catalog_;
};

} // namespace terra::systems
