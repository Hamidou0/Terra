#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "registry/GameDataRegistry.h"
#include "systems/BloodEngine.h"
#include "systems/CellEnvironment.h"
#include "systems/InjuryEngine.h"

#include <string>
#include <vector>

namespace terra::systems {

struct HazardExposureResult {
    double burnDamage{0.0};   // total integrity damage applied across targets
    double toxinLoad{0.0};    // total toxin load applied across targets
    bool anyExposure{false};
    bool criticalBurn{false}; // new/upgraded Critical burn this application
    bool lethal{false};       // burn-only lethal flag; blood tick resolves toxin
    std::string cause;        // "burn" when lethal
};

// Applies dangerous terrain exposure. Exposure is resolved per hazard instance
// with independent resistance; all targets for burn/toxin are non-blood anatomy
// nodes. Burn injuries use InjuryEngine; toxin loads use BloodEngine; no new
// Ailment kinds are created.
class TerrainHazardEngine {
public:
    TerrainHazardEngine(const registry::GameDataRegistry& data,
                        const config::BalanceConfig& balance,
                        const InjuryEngine& injuryEngine,
                        const BloodEngine& bloodEngine)
        : data_(data), balance_(balance), injuryEngine_(injuryEngine),
          bloodEngine_(bloodEngine) {}

    std::vector<std::string> resolveTargets(const core::Character& character,
                                            const std::string& target) const;
    double qiMultiplier(const registry::HazardDefinition& hazard,
                        double cellQi) const;
    double resistanceFor(const registry::MethodDefinition* activeMethod,
                         const std::string& hazardId) const;
    // ticks = number of 10-minute exposure quanta (hours * 6 standing; or
    // max(minEntryTickFraction, minutesInCell / 10) per entered traversal cell).
    HazardExposureResult applyExposure(
        core::Character& character,
        const std::vector<HazardInstance>& hazards, double cellQi, double ticks,
        const registry::MethodDefinition* activeMethod,
        bool traversal = false) const;
    // Traversal exposure: each hazard uses
    // max(hazard.minEntryTickFraction, minutesInCell / 10.0) ticks.
    HazardExposureResult applyTraversalExposure(
        core::Character& character,
        const std::vector<HazardInstance>& hazards, double cellQi,
        double minutesInCell, const registry::MethodDefinition* activeMethod) const;

private:
    const registry::GameDataRegistry& data_;
    const config::BalanceConfig& balance_;
    const InjuryEngine& injuryEngine_;
    const BloodEngine& bloodEngine_;
};

} // namespace terra::systems
