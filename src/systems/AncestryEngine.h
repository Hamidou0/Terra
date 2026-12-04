#pragma once

#include "config/BalanceConfig.h"
#include "core/Ancestry.h"
#include "registry/GameDataRegistry.h"

#include <string>

namespace terra::systems {

class AncestryEngine {
public:
    AncestryEngine(const registry::GameDataRegistry& data, const config::BalanceConfig& balance);

    bool canPair(const std::string& raceIdA, const std::string& raceIdB) const;
    core::AncestryState resolve(const core::ParentProfile& mother, const core::ParentProfile& father) const;
    core::OutlierTier rollOutlier() const;

    // Inherit one grade from two parents. When `skipGeneration` is true the
    // trait falls back to the base population distribution.
    std::string inheritGrade(const std::string& motherGrade, const std::string& fatherGrade,
                             bool skipGeneration = false) const;

    // Applies a subrace leaning (values above 1 bias upward) to the base grades.
    std::string shiftedGrade(double shift) const;

private:
    const registry::GameDataRegistry& data_;
    const config::BalanceConfig& balance_;
};

} // namespace terra::systems
