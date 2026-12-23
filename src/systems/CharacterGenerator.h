#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "registry/GameDataRegistry.h"
#include "registry/ItemRegistry.h"
#include "systems/ItemCatalog.h"

#include <string>

namespace terra::systems {

class CharacterGenerator {
public:
    CharacterGenerator(const registry::GameDataRegistry& data, const registry::ItemRegistry& items,
                       const config::BalanceConfig& balance);

    core::Character generate(const std::string& raceId, const std::string& subraceId,
                             const std::string& backgroundId, int rerollsRemaining = 3) const;

    core::Character generateFromParents(const core::ParentProfile& mother, const core::ParentProfile& father,
                                        const std::string& backgroundId, int rerollsRemaining = 3) const;

    // Builds a parent profile for lineage mode: identity plus rolled grades.
    core::ParentProfile makeParent(const std::string& name, const std::string& raceId,
                                   const std::string& subraceId) const;

private:
    core::Character build(const core::ParentProfile* mother, const core::ParentProfile* father,
                          const core::AncestryState& ancestry, const registry::RaceDefinition& race,
                          const registry::SubraceDefinition& subrace, const registry::BackgroundDefinition& background,
                          int rerollsRemaining) const;

    const registry::GameDataRegistry& data_;
    const registry::ItemRegistry& items_;
    const config::BalanceConfig& balance_;
    ItemCatalog catalog_;
};

} // namespace terra::systems
