#include "AncestryEngine.h"

#include "core/Rng.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>
#include <vector>

namespace terra::systems {
namespace {
core::SeededRng& rng() {
    static core::SeededRng engine{0xA11CE5ull};
    return engine;
}

const registry::SubraceDefinition* findSubrace(const registry::RaceDefinition& race, const std::string& id) {
    const auto found = std::find_if(race.subraces.begin(), race.subraces.end(),
        [&id](const auto& subrace) { return subrace.id == id; });
    return found == race.subraces.end() ? nullptr : &*found;
}
}

AncestryEngine::AncestryEngine(const registry::GameDataRegistry& data, const config::BalanceConfig& balance)
    : data_(data), balance_(balance) {}

bool AncestryEngine::canPair(const std::string& raceIdA, const std::string& raceIdB) const {
    if (raceIdA == raceIdB) return true;
    const auto* raceA = data_.race(raceIdA);
    const auto* raceB = data_.race(raceIdB);
    if (!raceA || !raceB) return false;
    const bool aRejectsB = std::find(raceA->incompatibleRaceIds.begin(), raceA->incompatibleRaceIds.end(), raceIdB)
        != raceA->incompatibleRaceIds.end();
    const bool bRejectsA = std::find(raceB->incompatibleRaceIds.begin(), raceB->incompatibleRaceIds.end(), raceIdA)
        != raceB->incompatibleRaceIds.end();
    return !aRejectsB && !bRejectsA;
}

core::OutlierTier AncestryEngine::rollOutlier() const {
    std::uniform_real_distribution<double> unit(0.0, 1.0);
    const double roll = unit(rng());
    if (roll < balance_.character.heavenlyOutlierChance) return core::OutlierTier::Heavenly;
    if (roll < balance_.character.bigOutlierChance) return core::OutlierTier::Big;
    if (roll < balance_.character.smallOutlierChance) return core::OutlierTier::Small;
    return core::OutlierTier::None;
}

std::string AncestryEngine::inheritGrade(const std::string& motherGrade, const std::string& fatherGrade,
                                         bool skipGeneration) const {
    const auto& grades = data_.grades();
    if (grades.empty()) return "C";
    if (skipGeneration || (motherGrade.empty() && fatherGrade.empty())) {
        return shiftedGrade(1.0);
    }
    const int motherRank = data_.gradeRank(motherGrade);
    const int fatherRank = data_.gradeRank(fatherGrade);
    const int maximumParentRank = std::max(motherRank, fatherRank);
    std::vector<double> weights;
    weights.reserve(grades.size());
    for (std::size_t i = 0; i < grades.size(); ++i) {
        double weight = static_cast<double>(grades[i].weight);
        const int rank = static_cast<int>(i);
        if (rank >= maximumParentRank && maximumParentRank >= 0) {
            weight *= 1.0 + balance_.character.parentGradeWeight;
        } else {
            weight *= std::max(0.01, 1.0 - balance_.character.parentGradePenalty * 0.5);
        }
        weights.push_back(std::max(0.0001, weight));
    }
    std::discrete_distribution<std::size_t> distribution(weights.begin(), weights.end());
    return grades[distribution(rng())].id;
}

std::string AncestryEngine::shiftedGrade(double shift) const {
    const auto& grades = data_.grades();
    if (grades.empty()) return "C";
    if (!std::isfinite(shift) || shift <= 0.0) shift = 1.0;
    std::vector<double> weights;
    weights.reserve(grades.size());
    for (std::size_t i = 0; i < grades.size(); ++i) {
        const double weight = i == 0
            ? static_cast<double>(grades[i].weight) / shift
            : static_cast<double>(grades[i].weight) * std::pow(shift, static_cast<double>(i));
        weights.push_back(std::max(0.0001, weight));
    }
    std::discrete_distribution<std::size_t> distribution(weights.begin(), weights.end());
    return grades[distribution(rng())].id;
}

core::AncestryState AncestryEngine::resolve(const core::ParentProfile& mother,
                                            const core::ParentProfile& father) const {
    const auto* motherRace = data_.race(mother.record.raceId);
    const auto* fatherRace = data_.race(father.record.raceId);
    if (!motherRace || !fatherRace)
        throw std::invalid_argument("Ancestry references an unknown race");
    if (!findSubrace(*motherRace, mother.record.subraceId) || !findSubrace(*fatherRace, father.record.subraceId))
        throw std::invalid_argument("Ancestry references an unknown subrace");
    if (!canPair(mother.record.raceId, father.record.raceId))
        throw std::invalid_argument("These two lineages cannot produce a child");

    core::AncestryState state;
    state.mother = mother.record;
    state.father = father.record;
    state.parentRoll = true;
    state.mixedAncestry = mother.record.raceId != father.record.raceId;

    const bool motherDominant = std::bernoulli_distribution(0.5)(rng());
    const auto& dominantRecord = motherDominant ? mother.record : father.record;
    state.dominantRaceId = dominantRecord.raceId;
    state.dominantRaceName = dominantRecord.raceName;
    state.dominantSubraceId = dominantRecord.subraceId;
    state.dominantSubraceName = dominantRecord.subraceName;

    for (const auto& attribute : data_.attributes()) {
        const double motherChance = motherDominant
            ? balance_.character.traitSourceBias
            : 1.0 - balance_.character.traitSourceBias;
        const bool fromMother = std::bernoulli_distribution(motherChance)(rng());
        state.traitSources[attribute.id] = fromMother ? "mother" : "father";
    }

    state.outlierTier = rollOutlier();
    state.summary = "Mother " + mother.record.name + " (" + mother.record.subraceName + "), father " +
        father.record.name + " (" + father.record.subraceName + "). Dominant lineage: " +
        state.dominantSubraceName + (state.mixedAncestry ? "; mixed ancestry." : ".");
    if (state.outlierTier != core::OutlierTier::None)
        state.summary += std::string(" ") + core::outlierTierName(state.outlierTier) + ".";
    return state;
}

} // namespace terra::systems
