#pragma once

#include "registry/ItemCatalogData.h"
#include "registry/GameDataRegistry.h"
#include "systems/ItemCatalog.h"

#include <string>
#include <vector>

namespace terra::systems {

// Resolves named kit/budget profiles used for background starting kits,
// organization rank stores, and quest reward pools. Fixed item ids are always
// included as explicit overrides; optional budget picks are deterministic from
// the caller's stable seed context.
class KitSystem {
public:
    static std::vector<std::string> resolve(const registry::KitDefinition& kit,
                                            const ItemCatalog& catalog,
                                            const std::string& seedKey);
    static std::vector<std::string> resolveById(const registry::GameDataRegistry& data,
                                                const ItemCatalog& catalog,
                                                const std::string& kitId,
                                                const std::string& seedKey);
    static std::vector<std::string> mergeUnique(
        const std::vector<std::string>& explicitIds,
        const std::vector<std::string>& kitIds);
};

} // namespace terra::systems
