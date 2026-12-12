#pragma once

#include "config/BalanceConfig.h"
#include "core/Character.h"
#include "core/Combat.h"

#include <string>

namespace terra::systems {

// The opponent's next move, summarized for a hint. The caller obtains it from
// the same AI helper that resolves the actual action, so a fully-read hint
// always matches what the enemy does.
struct IntentAction {
    bool attacking{true};
    bool defending{false};
    bool fleeing{false};
    std::string techniqueName;
    double qiCost{0.0};
    double speed{0.0};
};

struct IntentRead {
    // 0 hidden, 1 stance, 2 category, 3 shape, 4 exact.
    int tier{0};
    double ratio{0.0};
};

// Reads an opponent's intent from the observer's Insight, Divine Sense,
// Dexterity, Qi Control, and Spiritual Essence against the target's ability to
// conceal a move (Dexterity, speed, power). Hints are truthful but vague at
// low tiers; they never invent a different action.
class IntentReadEngine {
public:
    explicit IntentReadEngine(const config::BalanceConfig& balance) : balance_(balance) {}

    IntentRead read(const core::Character& observer, const core::Combatant& target,
                    const IntentAction& predicted, bool dark = false,
                    bool hasLight = true) const;

    std::string describe(const IntentRead& read, const IntentAction& predicted) const;

private:
    const config::BalanceConfig& balance_;
};

} // namespace terra::systems
