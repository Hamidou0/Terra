#pragma once

#include "Character.h"

#include <string>
#include <vector>

namespace terra::core {

// A small errand an NPC asks of the player. Only named/persistent NPCs carry
// these. Fulfilment is checked when the player turns it in from the people
// panel (deliver items, spend an hour helping, spar, or escort).
struct NpcRequestState {
    bool active{false};
    bool accepted{false};
    std::string id;
    // deliver, errand, spar, escort
    std::string kind;
    std::string itemId;
    int quantity{0};
    std::string text;
    long long offeredDay{0};
    long long expiresDay{0};
    int rewardFavor{0};
    int rewardGold{0};
    std::string targetNpcId;
};

// One step of an NPC's persisted multi-hour plan.
struct NpcPlanStep {
    // eat, treat, socialize, work, cultivate, rest, sleep
    std::string action;
    std::string targetId;
    long long dueDay{0};
    int dueHour{0};
};

// An NPC's current intention chain, kept across hours and save/load so an
// agent resumes what it was doing instead of re-rolling every tick.
struct NpcPlanState {
    std::string goal;
    std::vector<NpcPlanStep> steps;
    std::size_t current{0};
    long long createdDay{0};
    std::string reason;
    bool active() const { return current < steps.size(); }
};

// Something an NPC has heard and can pass on. Facts spread along
// relationships, decay in confidence, and are bounded per NPC.
struct KnownFact {
    std::string id;
    // "player", an NPC persistent id, or a town id.
    std::string subjectId;
    std::string text;
    long long learnedDay{0};
    double confidence{1.0};
    // -2..2 (bad news .. good news).
    int sentiment{0};
    std::vector<std::string> sourceIds;
};

struct Npc {
    std::string persistentId;
    Character character;
    std::string settlementId;
    std::string occupation;
    // Crafting domains this NPC can appraise (alchemy, forging, ...).
    std::vector<std::string> craftingDomains;
    // Knowledge lists this NPC can teach formally.
    std::vector<std::string> teachingKnowledgeLists;
    // Combat styles this NPC trains, mapped to the NPC's rank in that style.
    std::unordered_map<std::string, int> combatStyleLevels;
    std::string fightingGroup;
    std::string combatAiTier{"trained"};
    int realmTier{0};
    // Activities this NPC personally offers.
    std::vector<std::string> offeredActivityIds;
    std::string workplaceId;
    std::string homeId;
    std::string dialogue;
    int workStartHour{8};
    int workEndHour{20};
    // Employment market state. Curated named keepers leave jobId empty.
    std::string jobId;
    std::string jobType;
    int dailyWage{0};
    long long jobHiredDay{0};
    long long jobLastPaidDay{-1};
    int jobStanding{50};
    bool jobSeeking{false};
    std::string currentLocationId;
    std::string lifeStage{"adult"};
    // Family links (Phase F): spouse ("player" for the player character),
    // parents by persistent id, and a bounded daily goal for named NPCs.
    std::string spouseId;
    std::string fatherId;
    std::string motherId;
    std::string goal;
    // Mind engine (Phase M): stable personality drive + relaxed death strikes.
    std::string drive;
    int exhaustionStrikes{0};
    long long lastStrikeDay{-1};
    // Daily purchase cap bookkeeping (Phase M4 anti-spiral).
    int purchasesToday{0};
    long long purchasesDay{-1};
    int elapsedDaysInYear{0};
    std::vector<std::string> rememberedEvents;
    // A pending errand this NPC has asked of the player (Phase 4).
    NpcRequestState request;
    // Day of the last successful Charm attempt (one per day).
    long long lastCharmDay{-1};
    // Courtship progress toward marriage (0-5) and the last day spent courting.
    int courtship{0};
    long long lastCourtDay{-1};
    bool detailedSimulation{false};
    // Demonic-tainted definition: harvesting this corpse yields demonic
    // blood instead of generic blood (reconciled from town data).
    bool demonicBlood{false};
    bool alive{true};
    // Autonomous-society state: a persisted plan and what this NPC knows.
    NpcPlanState plan;
    std::vector<KnownFact> knownFacts;
    // Household food supply bought with wages; eaten before shop shelves.
    int larder{0};
    // Social web: a mentor, apprentices, and a separate NPC-to-NPC courtship
    // track (the player's courtship uses the `courtship` field above).
    std::string mentorId;
    std::vector<std::string> apprenticeIds;
    std::string courtshipTargetId;
    int npcCourtship{0};
    long long lastSocialDay{-1};
    std::string socialVenueId;
    long long lastMealDay{-1};
};

} // namespace terra::core
