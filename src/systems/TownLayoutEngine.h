#pragma once

#include "registry/GameDataRegistry.h"
#include "systems/PlaceLayout.h"
#include "systems/PlacePopulation.h"

#include <string>
#include <vector>

namespace terra::systems {

struct TownLayoutContext {
    const std::vector<registry::TownDefinition>& allTowns;
    const std::vector<registry::BiomeDefinition>& biomes;
    const registry::TownTierDefinition* tier{nullptr};
    // "verdant" (default) or "arid" (dirt filler dominates).
    std::string fillerProfile{"verdant"};
};

struct TownLayoutResult {
    bool usedFallback{false};
    std::vector<std::string> diagnostics;
};

// Procedural town layout: plaza + gate skeleton first, majors in a ring,
// MST connector roads, residences fronting streets, noise-clustered filler.
// Deterministic per town id. See terra-place-layout-engine-plan-v2.md §2.4.
class TownLayoutEngine {
public:
    static TownLayoutResult generate(registry::TownDefinition& town,
                                     const TownLayoutContext& context);
    // Exact copy of the legacy grid-lot layout, kept as last-resort fallback.
    static void applyLegacyFallback(registry::TownDefinition& town);
    // NPC anchors for a finished town (doors, plaza seats, gates, overflow).
    static std::vector<NpcAnchor> buildNpcAnchors(const registry::TownDefinition& town);
    // "verdant"/"arid" for a town's optional layoutBiome; false when the id
    // is unknown. Empty layoutBiome is verdant and valid.
    static bool fillerProfileFor(const registry::TownDefinition& town,
                                 const std::vector<registry::BiomeDefinition>& biomes,
                                 std::string& outProfile);
};

} // namespace terra::systems
