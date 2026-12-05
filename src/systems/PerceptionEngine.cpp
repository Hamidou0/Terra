#include "PerceptionEngine.h"

#include <algorithm>
#include <cmath>

namespace terra::systems {

PerceptionEngine::PerceptionEngine(const registry::GameDataRegistry& data,
                                   const config::BalanceConfig& balance)
    : data_(data), balance_(balance) {}

PerceptionProfile PerceptionEngine::evaluate(const core::Character& observer,
                                             double observerPower,
                                             const core::Combatant& target) const {
    PerceptionProfile profile;
    profile.insight = static_cast<int>(std::lround(
        core::effectiveAttributeValue(observer, "insight")));
    profile.divineSense = static_cast<int>(std::lround(
        core::effectiveAttributeValue(observer, "divine_sense")));
    int observerRealmRank = 0;
    for (std::size_t i = 0; i < data_.realms().size(); ++i)
        if (data_.realms()[i].id == observer.cultivation.realmId)
            observerRealmRank = static_cast<int>(i);
    const bool realmConcealed = target.realmRank >
        observerRealmRank + std::max(0, balance_.perception.realmHideGap);
    const bool powerConcealed = observerPower > 0.0 && target.powerRating >
        observerPower * std::max(1.0, balance_.perception.powerHideRatio);
    profile.outclassed = realmConcealed || powerConcealed;
    if (profile.outclassed) return profile;

    const auto& perception = balance_.perception;
    profile.seeEnemyHp = profile.insight >= perception.enemyHpInsight;
    profile.seeExternalAnatomy = profile.insight >= perception.externalAnatomyInsight;
    profile.seeInternalAnatomy = profile.insight >= perception.internalAnatomyInsight &&
        profile.divineSense >= perception.internalDivineSense;
    profile.seeTechniqueDetails = profile.insight >= perception.techniqueInsight;
    const double magicalScore = profile.insight + profile.divineSense *
        perception.magicalDivineSenseWeight;
    profile.seeMagicalDetails = magicalScore >= perception.magicalInsight;
    return profile;
}

} // namespace terra::systems
