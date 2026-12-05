#include "CraftingMinigames.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {
namespace {
double clamp(double value, double minimum, double maximum) {
    return std::max(minimum, std::min(maximum, value));
}

std::string gradeFromValue(double value) {
    if (value >= 0.92) return "S";
    if (value >= 0.82) return "A";
    if (value >= 0.68) return "B";
    if (value >= 0.48) return "C";
    return "D";
}

double trait(const core::Batch& batch, const std::string& id) {
    const auto it = batch.traits.find(id);
    return it == batch.traits.end() ? 0.0 : it->second;
}
} // namespace

CraftingChallenge evaluateCraftingChallenge(
        const std::unordered_map<std::string, double>& requirements,
        const std::unordered_map<std::string, double>& attributes,
        double recipeDifficulty) {
    CraftingChallenge challenge;
    if (requirements.empty()) return challenge;
    bool evaluated = false;
    for (const auto& [attributeId, required] : requirements) {
        if (required <= 0.0) continue;
        const auto found = attributes.find(attributeId);
        const double actual = found == attributes.end() ? 0.0 : found->second;
        const double ratio = actual / required;
        if (!evaluated || ratio < challenge.ratio) challenge.ratio = ratio;
        evaluated = true;
        if (ratio < 1.0) challenge.shortfalls.push_back(attributeId);
    }
    if (!evaluated) challenge.ratio = 1.0;
    // Piecewise curve with a flat "very easy" band once the character is 30%
    // above the requirement and a steep penalty below it. At 20% below the
    // requirement the scale is 3.0; at 40% below it reaches the clamp.
    if (challenge.ratio >= 1.3) {
        challenge.difficultyScale = 0.35;
    } else if (challenge.ratio >= 1.0) {
        challenge.difficultyScale = 0.35 +
            (1.3 - challenge.ratio) / 0.3 * 0.65;
    } else {
        challenge.difficultyScale = 1.0 +
            (1.0 - challenge.ratio) / 0.2 * 2.0;
    }
    // Recipe difficulty contributes independently of the wielder's attributes.
    // A difficulty-20 recipe is neutral; easier and harder recipes scale gently.
    const double difficultyFactor = clamp(recipeDifficulty / 20.0, 0.7, 1.6);
    challenge.difficultyScale = clamp(challenge.difficultyScale * difficultyFactor,
        0.30, 7.5);
    challenge.nearlyImpossible = challenge.difficultyScale >= 2.5;
    return challenge;
}

void AlchemyMinigame::begin(const core::AlchemyParameters& parameters) {
    parameters_ = parameters;
    elapsedSeconds_ = 0.0;
    focusSeconds_ = 0.0;
    active_ = true;
}

void AlchemyMinigame::update(double deltaSeconds, bool insideCircle) {
    if (!active_ || deltaSeconds <= 0.0) return;
    const double remaining = std::max(0.0, parameters_.durationSeconds - elapsedSeconds_);
    const double step = std::min(deltaSeconds, remaining);
    elapsedSeconds_ += step;
    if (insideCircle) focusSeconds_ += step;
    if (elapsedSeconds_ >= parameters_.durationSeconds) active_ = false;
}

core::AlchemyResult AlchemyMinigame::finish() const {
    core::AlchemyResult result;
    const double total = elapsedSeconds_ > 0.0 ? elapsedSeconds_ : parameters_.durationSeconds;
    result.focusScore = total > 0.0 ? clamp(focusSeconds_ / total, 0.0, 1.0) : 0.0;
    result.success = result.focusScore >= parameters_.failureThreshold;
    const double qiFactor = clamp(0.75 + parameters_.qiControl * 0.05, 0.75, 1.25);
    const double fireFactor = clamp(0.75 + parameters_.fireAffinity * 0.05, 0.75, 1.25);
    result.purity = clamp(parameters_.materialPurity * result.focusScore * qiFactor * fireFactor,
                          0.0, 1.0);
    result.gradeValue = clamp(parameters_.baseGradeValue + parameters_.materialQualityBonus +
        (result.focusScore - parameters_.failureThreshold) * 0.4 - parameters_.defectPenalty,
        0.0, 1.0);
    result.grade = gradeFromValue(result.gradeValue);
    const double instability = parameters_.volatility * 0.2 +
        parameters_.materialToxicity * 0.1 - parameters_.stability * 0.1;
    result.backlash = !result.success && instability > 0.5;
    if (!result.success)
        result.failureReason = result.backlash
            ? "The mixture destabilized and lashed back"
            : "Not enough focus was maintained";
    return result;
}

core::AlchemyParameters alchemyParametersFromBatch(const core::Batch& batch,
        const core::SchematicDefinition& schematic, double qiControl, double fireAffinity,
        double materialQualityBonus, double defectPenalty) {
    core::AlchemyParameters parameters;
    const double volatility = trait(batch, "volatility");
    const double stability = trait(batch, "stabilizing") + batch.quality.purity * 2.0;
    parameters.volatility = volatility;
    parameters.stability = stability;
    parameters.difficulty = schematic.difficulty;
    parameters.focusRadius = clamp(0.22 - volatility * 0.01 + stability * 0.005, 0.05, 0.35);
    parameters.focusSpeed = clamp(0.8 + volatility * 0.08 - stability * 0.02, 0.2, 3.0);
    parameters.jitter = clamp(0.05 + volatility * 0.02 - stability * 0.005, 0.0, 0.6);
    parameters.materialPurity = batch.quality.purity;
    parameters.qiControl = qiControl;
    parameters.fireAffinity = fireAffinity;
    parameters.materialToxicity = trait(batch, "toxicity");
    parameters.spiritualDensity = trait(batch, "spiritualDensity");
    parameters.materialQualityBonus = materialQualityBonus;
    parameters.defectPenalty = defectPenalty;
    return parameters;
}

core::SmeltResult evaluateSmelt(const core::SmeltParameters& parameters, int timeline,
                                double fireAffinity, double qiControl) {
    core::SmeltResult result;
    const double bonus = fireAffinity * parameters.fireWindowBonus +
        qiControl * parameters.qiControlBonus;
    const int start = std::max(0, parameters.windowStart - static_cast<int>(std::round(bonus)));
    const int end = std::min(parameters.timelineMaximum,
        parameters.windowEnd + static_cast<int>(std::round(bonus)));
    const int clampedTimeline = std::clamp(timeline, 0, parameters.timelineMaximum);
    result.inWindow = clampedTimeline >= start && clampedTimeline <= end;
    result.early = clampedTimeline < start;
    result.late = clampedTimeline > end;
    result.compositionGain = result.inWindow ? 1.0 : (result.early ? 0.4 : 0.7);
    result.impurity = result.inWindow ? parameters.contamination * 0.2
        : (result.early ? parameters.contamination : parameters.contamination * 1.5);
    result.essenceLoss = result.late ? 0.2 + parameters.volatility * 0.02 : 0.0;
    result.brittleness = result.late ? 0.15 + parameters.volatility * 0.02
        : (result.early ? 0.05 : 0.0);
    result.slag = result.early ? parameters.contamination * 0.5
        : (result.late ? parameters.contamination * 0.25 : 0.0);
    return result;
}

core::HammerResult evaluateHammer(const core::HammerParameters& parameters,
                                  int successfulStrikes, int missedStrikes) {
    core::HammerResult result;
    const int required = std::max(1, static_cast<int>(std::round(
        parameters.requiredStrikes - parameters.strength * 0.2)));
    const double raw = required > 0 ? static_cast<double>(successfulStrikes) / required : 0.0;
    result.score = clamp(raw - missedStrikes * parameters.overworkPenalty, 0.0, 1.0);
    result.success = result.score >= 0.5;
    result.impurityRemoved = result.score * (1.0 + parameters.contamination);
    result.hardnessGain = result.impurityRemoved * std::max(0.0, 1.0 - parameters.hardness * 0.05);
    result.brittleness = missedStrikes * parameters.overworkPenalty *
        std::max(0.0, 1.0 - parameters.toughness * 0.05);
    result.structuralDamage = missedStrikes * 0.03 / (1.0 + parameters.toughness);
    return result;
}

core::RuneResult evaluateRune(const core::RuneParameters& parameters) {
    core::RuneResult result;
    const double compatibility = clamp(1.0 - std::abs(parameters.itemResonance -
        parameters.runeResonance) / 10.0, 0.0, 1.0);
    const bool capacity = parameters.runeEssence <= parameters.capacity + 0.0001;
    const double control = parameters.qiBinding * (1.0 - parameters.corruption * 0.05) *
        (1.0 - parameters.volatility * 0.02);
    result.integrity = clamp(compatibility * control, 0.0, 1.0);
    result.bound = capacity && compatibility >= 0.5 && result.integrity >= 0.5;
    result.fractured = parameters.corruption > 5.0 || result.integrity < 0.2;
    if (!capacity) result.failureReason = "Rune essence exceeds the medium capacity";
    else if (compatibility < 0.5) result.failureReason = "Rune resonance is incompatible with the item";
    else if (result.integrity < 0.5) result.failureReason = "Poor Qi channel control";
    return result;
}

core::QuenchResult evaluateQuench(const core::QuenchParameters& parameters) {
    core::QuenchResult result;
    const double window = clamp(0.5 + parameters.heatTolerance * 0.05 -
        parameters.volatility * 0.03, 0.1, 1.0);
    const double timing = clamp(parameters.timingAccuracy, 0.0, 1.0);
    const double score = clamp(timing * parameters.mediumCompatibility, 0.0, 1.0);
    result.cracked = timing < 0.25 || score < 0.2 || window < 0.2;
    result.hardnessLocked = parameters.hardness * score;
    result.overquenchPenalty = std::max(0.0, timing - 0.8) * 0.5;
    result.elasticityLocked = parameters.elasticity * (1.0 - result.overquenchPenalty);
    result.runeIntegrity = parameters.runeBinding * score;
    return result;
}

void ForgingMinigame::begin() {
    result_ = {};
    smeltDone_ = false;
    hammerDone_ = false;
    runeDone_ = false;
    quenchDone_ = false;
}

core::SmeltResult ForgingMinigame::smelt(const core::SmeltParameters& parameters, int timeline,
                                         double fireAffinity, double qiControl) {
    if (smeltDone_) return result_.smelt;
    result_.smelt = evaluateSmelt(parameters, timeline, fireAffinity, qiControl);
    smeltDone_ = true;
    return result_.smelt;
}

core::HammerResult ForgingMinigame::hammer(const core::HammerParameters& parameters,
                                           int successfulStrikes, int missedStrikes) {
    if (hammerDone_) return result_.hammer;
    result_.hammer = evaluateHammer(parameters, successfulStrikes, missedStrikes);
    hammerDone_ = true;
    return result_.hammer;
}

core::RuneResult ForgingMinigame::rune(const core::RuneParameters& parameters) {
    if (runeDone_) return result_.rune;
    result_.rune = evaluateRune(parameters);
    runeDone_ = true;
    return result_.rune;
}

core::QuenchResult ForgingMinigame::quench(const core::QuenchParameters& parameters) {
    if (quenchDone_) return result_.quench;
    result_.quench = evaluateQuench(parameters);
    quenchDone_ = true;
    return result_.quench;
}

core::ForgingResult ForgingMinigame::finish(double quality, const std::string& grade) const {
    core::ForgingResult result = result_;
    result.quality = clamp(quality, 0.0, 1.0);
    result.grade = grade.empty() ? gradeFromValue(result.quality) : grade;
    result.success = result.smelt.inWindow && result.hammer.success &&
        !result.quench.cracked && (!runeDone_ || result.rune.bound || result.rune.integrity >= 0.5);
    result.score = result.quality;
    if (result.hammer.brittleness > 0.2) result.defects.push_back("brittle");
    if (result.quench.cracked) result.defects.push_back("cracked");
    if (result.smelt.slag > 0.1) result.defects.push_back("slagInclusion");
    if (result.rune.fractured) result.defects.push_back("runeFractured");
    return result;
}

} // namespace terra::systems
