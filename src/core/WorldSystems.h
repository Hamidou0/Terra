#pragma once

#include "core/Economy.h"

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace terra::core {

// Persisted town market summary. Prices are still computed from the authored
// base quote; these values only add bounded, decaying pressure.
struct MarketCategoryState {
    double supply{1.0};
    double demand{1.0};
    double pressure{1.0};
};

struct MarketHistoryPoint {
    long long day{0};
    std::string category;
    double index{1.0};
};

struct TownMarketState {
    std::unordered_map<std::string, MarketCategoryState> categories;
    std::unordered_map<std::string, double> itemPressure;
    std::vector<MarketHistoryPoint> history;
    long long lastDecayDay{0};
};

struct CaravanCargo {
    std::string itemId;
    int quantity{0};
};

struct CaravanState {
    std::string id;
    std::string originTownId;
    std::string destinationTownId;
    long long departDay{0};
    long long arriveDay{0};
    std::vector<CaravanCargo> cargo;
    // traveling, arrived, lost
    std::string status{"traveling"};
};

struct BuyOrderState {
    std::string id;
    std::string townId;
    std::string issuerNpcId;
    std::string issuerOrgId;
    // An item order uses itemId; otherwise any item matching category.
    std::string category;
    std::string itemId;
    int quantity{0};
    int remaining{0};
    int unitPrice{0};
    Currency currency{Currency::Gold};
    long long expiresDay{0};
    bool fulfilled{false};
    bool expired{false};
};

struct AuctionListingState {
    std::string id;
    std::string townId;
    std::string sellerId;
    std::string itemId;
    int quantity{0};
    int minimumBid{0};
    int currentBid{0};
    std::string currentBidderId;
    long long closeDay{0};
    bool sold{false};
    bool settled{false};
    std::string instanceId;
};

struct QuestBoardOffer {
    std::string id;
    std::string templateId;
    std::string townId;
    std::string giverNpcId;
    long long postedDay{0};
    long long expiresDay{0};
    bool accepted{false};
};

struct QuestBoardState {
    long long generatedDay{-1};
    std::vector<QuestBoardOffer> offers;
};

// A generated, persisted quest instance. Authored quests continue to live in
// GameState::quests; dynamic board/chain quests use this record.
struct DynamicQuestState {
    std::string instanceId;
    std::string templateId;
    std::string name;
    std::string description;
    std::string townId;
    std::string giverNpcId;
    std::string objectiveType;
    std::string targetId;
    int requiredCount{1};
    int progress{0};
    int stage{1}; // 1 active, 2 completed, 3 expired
    long long acceptedDay{0};
    long long expiresDay{0};
    int rewardGold{0};
    int rewardFavor{0};
    std::string favorNpcId;
    std::string rewardKitId;
    std::string chainNextTemplateId;
    std::string chainNextNpcId;
    int expiryFavorPenalty{0};
    bool rewardGranted{false};
    bool expiryApplied{false};
};

struct NpcLoadoutState {
    std::string actorId;
    std::string budgetId;
    std::uint64_t seed{0};
    int revision{0};
    long long generatedDay{0};
    std::vector<std::string> pinnedItemIds;
    std::vector<std::string> signatureItemIds;
    std::string uniformProfileId;
};

struct NpcObservationState {
    std::string actorId;
    long long observedDay{0};
    int tier{0};
    int revision{0};
    std::vector<std::string> facts;
    std::vector<std::string> observedItemIds;
    std::vector<std::string> observedTechniqueIds;
};

struct UiScreenFilterState {
    std::string search;
    std::string category;
    std::string band;
    int sort{0};
    bool sortAscending{true};
};

} // namespace terra::core
