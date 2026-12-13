#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "core/Command.h"
#include "core/GameState.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemRegistry.h"

#include <string>
#include <vector>

namespace terra::systems {

struct FarmLoot {
    std::string itemId;
    int quantity{0};
};

struct FarmActionResult {
    bool success{false};
    std::string message;
    int affected{0};
    int skipped{0};
    std::vector<FarmLoot> loot;
};

struct FarmActionPreview {
    bool valid{false};
    std::string error;
    std::vector<int> validCells;
    int skipped{0};
    double hours{0.0};
    double perBedSpeed{1.0};
    int seedCost{0};
    int fertilizerCost{0};
};

// Pure farm rules: grid creation, deterministic daily growth, per-bed action
// validity, yields, and batch timing. No rendering or session types live here.
class FarmSystem {
public:
    FarmSystem(const registry::GameDataRegistry& data,
               const registry::ItemRegistry& items,
               const config::BalanceConfig& balance);

    core::FarmState makeFarm(const std::string& buildingId, const std::string& townId,
                             int width, int height, double ambientQi) const;

    // Advances every bed by one world day. Pests/seed jitter use a local RNG
    // keyed by farm/cell/day so the global save RNG is never consumed.
    void advanceDay(core::FarmState& farm, const std::string& buildingId,
                    long long day, const std::string& weather) const;

    FarmActionPreview preview(const core::FarmState& farm,
                              const std::string& buildingId,
                              const core::Character& character,
                              core::FarmActionType action,
                              const std::vector<int>& cells,
                              const std::string& targetItemId,
                              long long day,
                              double ambientQi,
                              double laborSpeed) const;

    FarmActionResult apply(core::FarmState& farm,
                           const std::string& buildingId,
                           core::Character& character,
                           core::FarmActionType action,
                           const std::vector<int>& cells,
                           const std::string& targetItemId,
                           long long day,
                           double ambientQi,
                           double laborSpeed) const;

    double projectedYield(const core::FarmCellState& cell,
                          const registry::FarmCropDefinition& crop) const;
    double growthPerDay(const core::FarmCellState& cell,
                        const registry::FarmCropDefinition& crop,
                        int season, const std::string& weather) const;
    double estimatedDaysRemaining(const core::FarmCellState& cell,
                                  const registry::FarmCropDefinition& crop,
                                  int season, const std::string& weather) const;

    static core::FarmStage stageForGrowth(double growth);
    static const char* stageName(core::FarmStage stage);
    static core::FarmStage stageFromName(const std::string& name);

private:
    bool cellValid(const core::FarmCellState& cell, core::FarmActionType action,
                   const core::Character& character, const std::string& targetItemId,
                   long long day, double ambientQi, std::string* reason) const;
    const registry::FarmCropDefinition* cropFor(const core::FarmCellState& cell) const;
    double bestFarmingPower(const core::Character& character) const;
    int itemCount(const core::Character& character, const std::string& itemId) const;
    double fertilizerValue(const std::string& itemId) const;

    const registry::GameDataRegistry& data_;
    const registry::ItemRegistry& items_;
    const config::BalanceConfig& balance_;
};

} // namespace terra::systems
