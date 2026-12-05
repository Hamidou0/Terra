#pragma once

#include "core/Crafting.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace terra::systems {

// Difficulty of a crafting minigame relative to a recipe's attribute
// requirements. At the required values difficultyScale is 1.0; 30% above is
// very easy (0.35) and 20% below is nearly impossible (3.0).
struct CraftingChallenge {
    double ratio{1.0};
    double difficultyScale{1.0};
    bool nearlyImpossible{false};
    std::vector<std::string> shortfalls;
};

CraftingChallenge evaluateCraftingChallenge(
    const std::unordered_map<std::string, double>& requirements,
    const std::unordered_map<std::string, double>& attributes,
    double recipeDifficulty = 20.0);

// Headless alchemy focus minigame. Rendering and cursor input are external; the
// state machine only consumes time and whether the cursor was inside the circle.
class AlchemyMinigame {
public:
    void begin(const core::AlchemyParameters& parameters);
    void update(double deltaSeconds, bool insideCircle);
    core::AlchemyResult finish() const;
    const core::AlchemyParameters& parameters() const { return parameters_; }
    double elapsedSeconds() const { return elapsedSeconds_; }
    double focusSeconds() const { return focusSeconds_; }
    bool active() const { return active_; }

private:
    core::AlchemyParameters parameters_;
    double elapsedSeconds_{0.0};
    double focusSeconds_{0.0};
    bool active_{false};
};

core::AlchemyParameters alchemyParametersFromBatch(const core::Batch& batch,
    const core::SchematicDefinition& schematic, double qiControl, double fireAffinity,
    double materialQualityBonus, double defectPenalty);

core::SmeltResult evaluateSmelt(const core::SmeltParameters& parameters, int timeline,
                                double fireAffinity, double qiControl);
core::HammerResult evaluateHammer(const core::HammerParameters& parameters,
                                  int successfulStrikes, int missedStrikes);
core::RuneResult evaluateRune(const core::RuneParameters& parameters);
core::QuenchResult evaluateQuench(const core::QuenchParameters& parameters);

// Combined forging state machine. Each phase can be evaluated once; replaying a
// completed phase is rejected so channel costs and output cannot be duplicated.
class ForgingMinigame {
public:
    void begin();
    core::SmeltResult smelt(const core::SmeltParameters& parameters, int timeline,
                            double fireAffinity, double qiControl);
    core::HammerResult hammer(const core::HammerParameters& parameters,
                              int successfulStrikes, int missedStrikes);
    core::RuneResult rune(const core::RuneParameters& parameters);
    core::QuenchResult quench(const core::QuenchParameters& parameters);
    core::ForgingResult finish(double quality, const std::string& grade) const;
    bool smeltDone() const { return smeltDone_; }
    bool hammerDone() const { return hammerDone_; }
    bool runeDone() const { return runeDone_; }
    bool quenchDone() const { return quenchDone_; }

private:
    core::ForgingResult result_;
    bool smeltDone_{false};
    bool hammerDone_{false};
    bool runeDone_{false};
    bool quenchDone_{false};
};

} // namespace terra::systems
