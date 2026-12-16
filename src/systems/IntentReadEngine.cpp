#include "IntentReadEngine.h"

#include "systems/AnatomyOutput.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {

IntentRead IntentReadEngine::read(const core::Character& observer,
                                  const core::Combatant& target,
                                  const IntentAction& predicted, bool dark,
                                  bool hasLight) const {
    const auto& combat = balance_.combat;
    const double observerScore =
        core::effectiveAttributeValue(observer, "insight") * combat.intentInsightWeight +
        core::effectiveAttributeValue(observer, "divine_sense") * combat.intentDivineSenseWeight +
        weightedOutput(observer, {}, stealthDexterityWeights()).dexterity *
            combat.intentDexterityWeight +
        core::effectiveAttributeValue(observer, "qi_control") * combat.intentQiControlWeight +
        core::effectiveAttributeValue(observer, "spiritual_essence") *
            combat.intentEssenceWeight;
    double concealment = meanCombatantOutput(target, false) * combat.intentTargetDexterityWeight +
        target.speed * combat.intentTargetSpeedWeight +
        target.powerRating * combat.intentTargetPowerWeight;
    concealment = std::max(1.0, concealment);
    const bool injured = target.maximumPhysicalHp > 0.0 &&
        target.physicalHp < target.maximumPhysicalHp * 0.8;
    if (injured) concealment *= combat.intentInjuredConcealScale;
    if (predicted.fleeing) concealment *= combat.intentFleeingConcealScale;
    double readScore = observerScore;
    if (dark && !hasLight) readScore *= combat.intentDarkReadScale;
    const double ratio = readScore / concealment;
    int tier = 0;
    for (std::size_t i = 0; i < combat.intentTierThresholds.size(); ++i)
        if (ratio >= combat.intentTierThresholds[i]) tier = static_cast<int>(i) + 1;
    return {tier, ratio};
}

std::string IntentReadEngine::describe(const IntentRead& read,
                                       const IntentAction& predicted) const {
    if (read.tier <= 0) return "Their intent is hidden.";
    const std::string stance = predicted.fleeing ? "looking for a way out"
        : predicted.defending ? "settling into a guard"
                              : "coiling to strike";
    if (read.tier == 1) return "They seem to be " + stance + ".";
    const std::string category = predicted.fleeing ? "prepare to flee"
        : predicted.defending ? "prepare to defend"
                              : "prepare to attack";
    if (read.tier == 2) return "You read them well enough: they " + category + ".";
    const std::string pace = predicted.speed >= 1.5 ? "swift"
        : predicted.speed >= 0.8 ? "measured"
                                : "heavy";
    if (read.tier == 3)
        return "They " + category + " - a " + pace + " move" +
            (predicted.qiCost > 0.0 ? ", Qi gathering around it." : ".");
    const std::string name = predicted.techniqueName.empty()
        ? "a " + pace + (predicted.defending ? " defense" : " attack")
        : predicted.techniqueName;
    return "You are nearly certain: " + name + " (Qi ~" +
        std::to_string(static_cast<int>(std::lround(predicted.qiCost))) + ").";
}

} // namespace terra::systems
