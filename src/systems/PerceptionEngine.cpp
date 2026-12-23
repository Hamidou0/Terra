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
    profile.readIntent = canReadIntent(observer, 0.0) &&
        profile.insight + profile.divineSense >= perception.intentConcealmentThreshold;
    return profile;
}

double PerceptionEngine::discoverScore(const core::Character& observer) const {
    double weight = 1.0;
    for (const auto& skill : data_.utilitySkills())
        if (skill.id == "discover") weight = std::max(0.0, skill.discoverWeight);
    return balance_.perception.discoverBaseScore +
        (core::effectiveAttributeValue(observer, "insight") +
         core::effectiveAttributeValue(observer, "divine_sense")) * weight;
}

bool PerceptionEngine::canReadIntent(const core::Character& observer,
                                     double concealment) const {
    const double score = core::effectiveAttributeValue(observer, "insight") +
        core::effectiveAttributeValue(observer, "divine_sense");
    return score >= concealment && score >= balance_.perception.intentConcealmentThreshold;
}

DiscoverResult PerceptionEngine::discover(const core::Character& observer, double difficulty,
                                          const std::string& targetName,
                                          const std::vector<std::string>& facts,
                                          double targetDiscoverScore) const {
    DiscoverResult result;
    result.score = discoverScore(observer);
    result.difficulty = std::max(1.0, difficulty);
    result.ratio = result.score / result.difficulty;
    if (result.ratio >= balance_.perception.discoverBroadClueRatio) result.tier = 2;
    else if (result.ratio >= 0.5) result.tier = 1;
    else result.tier = 0;
    if (result.tier == 0) {
        result.alerted = targetDiscoverScore > 0.0 &&
            targetDiscoverScore >= result.score * balance_.perception.discoverAlertRatio;
        result.message = "You notice nothing unusual about " + targetName + "." +
            (result.alerted ? " They seem to have noticed your curiosity." : "");
        return result;
    }
    result.success = true;
    const std::size_t clueCount = result.tier >= 2 ? facts.size() : std::min<std::size_t>(1, facts.size());
    for (std::size_t i = 0; i < clueCount && i < facts.size(); ++i)
        result.clues.push_back(facts[i]);
    result.message = "Discovery about " + targetName + ":";
    for (const auto& clue : result.clues) result.message += " " + clue;
    if (result.clues.empty()) result.message += " something feels off, but nothing conclusive.";
    return result;
}

DiscoverResult PerceptionEngine::discoverObserved(const core::Character& observer,
                                                  double difficulty,
                                                  const std::string& targetName,
                                                  const std::vector<ObservationFact>& facts,
                                                  const PerceptionProfile& profile,
                                                  double targetDiscoverScore) const {
    DiscoverResult result;
    result.score = discoverScore(observer);
    result.difficulty = std::max(1.0, difficulty);
    result.ratio = result.score / result.difficulty;
    if (result.ratio >= balance_.perception.discoverBroadClueRatio) result.tier = 2;
    else if (result.ratio >= 0.5) result.tier = 1;
    else result.tier = 0;
    if (profile.outclassed) result.tier = 0;
    if (result.tier == 0) {
        result.alerted = targetDiscoverScore > 0.0 &&
            targetDiscoverScore >= result.score * balance_.perception.discoverAlertRatio;
        result.message = "You notice nothing unusual about " + targetName + "." +
            (result.alerted ? " They seem to have noticed your curiosity." : "");
        return result;
    }
    const double insight = core::effectiveAttributeValue(observer, "insight");
    const double divine = core::effectiveAttributeValue(observer, "divine_sense");
    std::vector<const ObservationFact*> eligible;
    for (const auto& fact : facts) {
        if (fact.channel == ObservationChannel::Mundane) {
            eligible.push_back(&fact);
            continue;
        }
        if (fact.channel == ObservationChannel::Detailed) {
            // Exact gear/band/technique facts need a solid Insight foundation;
            // strong Divine Sense can only partly substitute for it.
            if (insight + divine * 0.5 < difficulty * 0.55) continue;
            if (fact.needsTechniqueDetails && !profile.seeTechniqueDetails) continue;
            eligible.push_back(&fact);
            continue;
        }
        // Esoteric facts are Divine-Sense led and additionally require the
        // matching perception profile flags.
        if (divine < difficulty * 0.55) continue;
        if (fact.needsTechniqueDetails && !profile.seeTechniqueDetails) continue;
        if (fact.needsMagicalDetails && !profile.seeMagicalDetails) continue;
        eligible.push_back(&fact);
    }
    result.success = true;
    const std::size_t clueCount = result.tier >= 2 ? eligible.size()
        : std::min<std::size_t>(1, eligible.size());
    for (std::size_t i = 0; i < clueCount; ++i) {
        result.clues.push_back(eligible[i]->text);
        if (!eligible[i]->itemId.empty())
            result.observedItemIds.push_back(eligible[i]->itemId);
        if (!eligible[i]->techniqueId.empty())
            result.observedTechniqueIds.push_back(eligible[i]->techniqueId);
    }
    std::sort(result.observedItemIds.begin(), result.observedItemIds.end());
    result.observedItemIds.erase(std::unique(result.observedItemIds.begin(),
        result.observedItemIds.end()), result.observedItemIds.end());
    std::sort(result.observedTechniqueIds.begin(), result.observedTechniqueIds.end());
    result.observedTechniqueIds.erase(std::unique(result.observedTechniqueIds.begin(),
        result.observedTechniqueIds.end()), result.observedTechniqueIds.end());
    result.message = "Discovery about " + targetName + ":";
    for (const auto& clue : result.clues) result.message += " " + clue;
    if (result.clues.empty()) result.message += " something feels off, but nothing conclusive.";
    return result;
}

} // namespace terra::systems
