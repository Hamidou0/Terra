#pragma once

#include "registry/GameDataRegistry.h"
#include "systems/PlaceLayout.h"
#include "systems/PlacePopulation.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace terra::systems {

// Days a killed background NPC stays tombstoned before respawning.
inline constexpr long long kBackgroundNpcRespawnDays = 7;

// Lightweight background townsperson: deterministic per town, never stored
// as a full core::Npc (no Character, needs, plans, or relationships at rest).
struct BackgroundNpc {
    std::string id; // bg:<townId>:<index>
    std::string townId;
    std::string name;
    std::string roleId;
    std::string occupation;
    std::string organizationId;
    std::string homeId;       // residence building id ("" when none exist)
    std::string workplaceId;  // building id, or "" for plaza/gate work
    std::string workplaceKind{"plaza"}; // building | gate | plaza
    int workStartHour{8};
    int workEndHour{16};
    std::string leisureHint{"plaza"};
    int wealthMin{0};
    int wealthMax{0};
    std::string lootTableId;
    int realmTier{0};
    std::unordered_map<std::string, int> combatStyleLevels;
    std::string combatAiTier{"common"};
    std::string itemBudgetId;
    std::string flavorLine;
    std::vector<std::string> dialogueLines;
    int paletteSeed{0};
};

class PopulaceEngine {
public:
    // Full deterministic roster for a town (including any tombstoned members;
    // callers filter by respawn window). Pure function of (town, populace).
    static std::vector<BackgroundNpc> generateForTown(
        const registry::TownDefinition& town, const registry::PopulaceDefinition& populace);
    // Same, with registry access for organization headquarters resolution.
    static std::vector<BackgroundNpc> generateForTown(
        const registry::TownDefinition& town, const registry::PopulaceDefinition& populace,
        const registry::GameDataRegistry* data);
    // Scheduled building id for an hour: workplace while working, leisure
    // venue in the evening, home at night. "" = outdoor (plaza/gate).
    static std::string locationAt(const BackgroundNpc& npc, int hour,
                                  const registry::TownDefinition& town);
    static bool isWorking(const BackgroundNpc& npc, int hour);
    // Anchor kind of the scheduled spot: "building" | "gate" | "plaza".
    static std::string anchorKindAt(const BackgroundNpc& npc, int hour);
    // Preferred anchor id ("door:<building>", "gate:<i>", "plaza:<i>") for
    // bindNpcSlots, or "" when none of the anchors match.
    static std::string preferredAnchorId(
        const BackgroundNpc& npc, int hour, const registry::TownDefinition& town,
        const std::vector<NpcAnchor>& anchors);
};

} // namespace terra::systems
