#pragma once

#include "systems/PlaceLayout.h"

#include <functional>
#include <string>
#include <vector>

namespace terra::systems {

// One standable anchor point inside a generated place. Anchors are emitted
// by the layout strategy (doors, plaza seats, gate posts, path nodes, ...)
// and reserved so filler/props never cover them.
struct NpcAnchor {
    std::string id;
    std::string kind;
    GridPoint cell;
    int capacity{1};
};

// The resolved stand cell for one NPC. NPC grid positions are a pure
// function of (layout, anchors, npc id, scheduled location, player cell) and
// are never persisted.
struct NpcSlot {
    std::string npcId;
    std::string anchorId;
    GridPoint cell;
};

// Returns an anchor id for an NPC (work/home door), or "" for none.
using PreferredAnchorFn = std::function<std::string(const std::string& npcId)>;

// Deterministic binding of NPC ids to anchor slots:
// - ids are sorted internally, so input order does not matter;
// - preferred anchor first, else stableSeed(placeId|npcId) hash walk over
//   anchors with free capacity;
// - overflow fans out to walkable, anchor-reachable neighbor cells (spiral
//   order), never onto the avoided (player) cell and never two NPCs on one
//   fan-out cell while free cells remain;
// - every returned cell is walkable and in an anchor's reachable component.
std::vector<NpcSlot> bindNpcSlots(const LayoutGrid& grid,
                                  const std::vector<NpcAnchor>& anchors,
                                  const std::vector<std::string>& npcIds,
                                  const std::string& placeId,
                                  GridPoint avoidCell,
                                  const PreferredAnchorFn& preferred = {});

} // namespace terra::systems
