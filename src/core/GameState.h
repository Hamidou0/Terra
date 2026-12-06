#pragma once

#include "core/Activity.h"
#include "core/Character.h"
#include "core/Crafting.h"
#include "core/WorldSimulation.h"

#include <unordered_map>

namespace terra::core {

struct ExchangeState {
    int spiritStonesAvailable{0};
    int goldReserve{0};
    long long lastRestockDay{0};
};

// Daily "town pulse" state for one town: which civic jobs are currently
// posted, their pay adjustments, and the town's active rumor/event.
struct TownPulseState {
    std::vector<std::string> postedJobIds;
    std::unordered_map<std::string, double> jobPayMultipliers;
    long long jobsPostedDay{0};
    // "", "shortage", "bandits", "merchant", "beast", "epidemic", or "festival".
    std::string activeEventKind;
    std::string activeEventMessage;
    long long eventExpiresDay{0};
    int eventSeverity{0};
};

struct GameState {
    bool hasCharacter{false};
    // Master Mode games keep their origination flag so sandbox controls remain
    // available in-game and across save/load.
    bool masterMode{false};
    bool verboseCombatLog{false};
    std::string worldTemplateId{"frontier"};
    // Whole-hour clock progress inside the current world day. Training and
    // other timed activities advance this accumulator and roll over into
    // advanceDay when it reaches 24 hours.
    double hoursIntoDay{0.0};
    ActivityState activity;
    std::string currentTownId{"green_river_town"};
    int townLastRestockDay{0};
    // townId -> "buildingId:itemId" -> remaining stock.
    std::unordered_map<std::string, std::unordered_map<std::string, int>> townStock;
    // townId -> exchange reserves.
    std::unordered_map<std::string, ExchangeState> townExchange;
    // townId -> daily town-pulse state (job board postings and active event).
    std::unordered_map<std::string, TownPulseState> townPulse;
    // organizationId -> task ids currently posted for members.
    std::unordered_map<std::string, std::vector<std::string>> organizationTaskPostings;
    long long organizationTasksPostedDay{0};
    // NPC id -> favor points earned through jobs, gifts, and lessons.
    std::unordered_map<std::string, int> npcFavor;
    // Outdoor location id when outside town proper; empty means town center.
    std::string currentLocationId;
    // Discover target key -> world day it was last attempted.
    std::unordered_map<std::string, long long> discoveryLastDay;
    Character character;
    WorldSimulation world;
    CraftingState crafting;
};

} // namespace terra::core
