#pragma once

#include "config/BalanceConfig.h"
#include "core/GameState.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemRegistry.h"

#include <string>
#include <vector>

namespace terra::systems {

// Lightweight daily "town pulse": stock consumption, rotating civic job
// postings and organization tasks, and short-lived town events/rumors.
// Rolls are seeded from the world day and town id, so a given day always
// produces the same pulse and tests stay deterministic.
class TownPulseEngine {
public:
    TownPulseEngine(const registry::GameDataRegistry& data,
                    const registry::ItemRegistry& items,
                    const config::BalanceConfig& balance);

    // Creates pulse state and initial boards for any town/org that lacks them.
    void ensure(core::GameState& state) const;
    // Runs the daily pulse. The caller must already have advanced world.day
    // (NpcSimulationEngine does this). Returns rumor/event messages worth
    // recording in the event log.
    std::vector<std::string> advanceDay(core::GameState& state) const;
    // Applies continuing event effects that must land after restocking
    // (currently the shortage stock cap).
    void applyEventStockEffects(core::GameState& state) const;
    // Pay multiplier for a currently posted civic job, or 1.0 when the job
    // is not on the board (personal postings keep their configured pay).
    double jobPayMultiplier(const core::GameState& state, const std::string& townId,
                            const std::string& jobId) const;

private:
    const registry::GameDataRegistry& data_;
    const registry::ItemRegistry& items_;
    const config::BalanceConfig& balance_;
};

} // namespace terra::systems
