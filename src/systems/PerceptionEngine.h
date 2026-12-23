#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "core/Combat.h"
#include "registry/GameDataRegistry.h"

#include <string>
#include <vector>

namespace terra::systems {

struct PerceptionProfile {
    int insight{0};
    int divineSense{0};
    bool outclassed{false};
    bool seeEnemyHp{false};
    bool seeExternalAnatomy{false};
    bool seeInternalAnatomy{false};
    bool seeTechniqueDetails{false};
    bool seeMagicalDetails{false};
    bool readIntent{false};
};

struct DiscoverResult {
    bool success{false};
    // 0 = nothing, 1 = partial clue, 2 = broad clues.
    int tier{0};
    double score{0.0};
    double difficulty{0.0};
    double ratio{0.0};
    bool alerted{false};
    std::vector<std::string> clues;
    std::string message;
    // Structured facts selected by an NPC observation (used for the persisted
    // observation ledger; empty for generic discover calls).
    std::vector<std::string> observedItemIds;
    std::vector<std::string> observedTechniqueIds;
};

enum class ObservationChannel {
    Mundane,   // visible gear/style/occupation
    Detailed,  // exact items, technique list, style ranks, power bands
    Esoteric   // concealed/magical gear, hidden technique details, internal state
};

struct ObservationFact {
    std::string text;
    ObservationChannel channel{ObservationChannel::Mundane};
    std::string itemId;
    std::string techniqueId;
    bool needsTechniqueDetails{false};
    bool needsMagicalDetails{false};
};

// Insight reveals mundane detail; Divine Sense contributes to Qi/magic and
// internal anatomy. Much stronger opponents stay concealed regardless.
class PerceptionEngine {
public:
    PerceptionEngine(const registry::GameDataRegistry& data,
                     const config::BalanceConfig& balance);

    PerceptionProfile evaluate(const core::Character& observer,
                               double observerPower,
                               const core::Combatant& target) const;
    double discoverScore(const core::Character& observer) const;
    DiscoverResult discover(const core::Character& observer, double difficulty,
                            const std::string& targetName,
                            const std::vector<std::string>& facts,
                            double targetDiscoverScore = 0.0) const;
    // Perception/Divine-Sense gated observation. Uses the same discover score
    // and daily flow; each fact's channel is checked against insight, divine
    // sense, and PerceptionProfile flags.
    DiscoverResult discoverObserved(const core::Character& observer, double difficulty,
                                    const std::string& targetName,
                                    const std::vector<ObservationFact>& facts,
                                    const PerceptionProfile& profile,
                                    double targetDiscoverScore = 0.0) const;
    bool canReadIntent(const core::Character& observer, double concealment) const;

private:
    const registry::GameDataRegistry& data_;
    const config::BalanceConfig& balance_;
};

} // namespace terra::systems
