#pragma once

#include "core/Npc.h"

#include <string>

namespace terra::systems {

// Bounded knowledge propagation for the autonomous-society layer. Facts are
// learned, merged, decayed, and trimmed; spreading itself is driven by the
// session's deterministic RNG along relationship edges.
class InformationEngine {
public:
    static core::KnownFact makeFact(const std::string& id, const std::string& subjectId,
                                    const std::string& text, long long day,
                                    int sentiment);
    // Learns a fact, raising confidence when it is already known, then trims
    // the list to maxFacts (dropping the least confident and oldest).
    static void learn(core::Npc& npc, const core::KnownFact& fact, int maxFacts);
    static bool knows(const core::Npc& npc, const std::string& id);
    // Daily confidence decay and pruning below the minimum.
    static void decay(core::Npc& npc, double decayPerDay, double minimumConfidence);
    // Highest-confidence fact an NPC could pass on (nullptr when none).
    static const core::KnownFact* mostShareable(const core::Npc& npc);
};

} // namespace terra::systems
