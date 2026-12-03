#include "CharacterGenerator.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <stdexcept>
#include <unordered_map>

namespace terra::systems {
namespace {
std::mt19937& randomEngine() {
    static std::mt19937 engine{std::random_device{}()};
    return engine;
}

template <typename T>
const T& findById(const std::vector<T>& values, const std::string& id, const char* kind) {
    const auto found = std::find_if(values.begin(), values.end(), [&id](const T& value) { return value.id == id; });
    if (found == values.end()) throw std::invalid_argument(std::string("Unknown ") + kind + " id: " + id);
    return *found;
}

const registry::SubraceDefinition& findSubrace(const registry::RaceDefinition& race, const std::string& id) {
    return findById(race.subraces, id, "subrace");
}

std::string weightedGrade(const std::vector<registry::GradeDefinition>& grades,
                          const std::unordered_map<std::string, double>* shifts = nullptr) {
    std::vector<double> weights;
    weights.reserve(grades.size());
    for (const auto& grade : grades) {
        double weight = static_cast<double>(grade.weight);
        if (shifts) {
            if (const auto found = shifts->find(grade.id); found != shifts->end()) weight *= found->second;
        }
        weights.push_back(std::max(0.0, weight));
    }
    std::discrete_distribution<std::size_t> distribution(weights.begin(), weights.end());
    return grades[distribution(randomEngine())].id;
}
}

core::Character CharacterGenerator::generate(const std::string& raceId, const std::string& subraceId,
                                               const std::string& backgroundId, int rerollsRemaining) const {
    const auto& race = findById(data_.races(), raceId, "race");
    const auto& subrace = findSubrace(race, subraceId);
    const auto& background = findById(data_.backgrounds(), backgroundId, "background");

    core::Character character;
    character.raceId = race.id;
    character.raceName = race.name;
    character.subraceId = subrace.id;
    character.subraceName = subrace.name;
    character.backgroundId = background.id;
    character.backgroundName = background.name;
    character.rerollsRemaining = std::clamp(rerollsRemaining, 0, 3);

    std::uniform_real_distribution<double> unit(0.0, 1.0);
    for (const auto& definition : data_.attributes()) {
        double minimum = definition.minimum;
        double maximum = definition.maximum;
        if (const auto range = subrace.attributeRanges.find(definition.id); range != subrace.attributeRanges.end()) {
            minimum = range->second.first;
            maximum = range->second.second;
        }
        double value = std::uniform_real_distribution<double>(minimum, maximum)(randomEngine());
        if (const auto bonus = background.attributeBonuses.find(definition.id); bonus != background.attributeBonuses.end())
            value += bonus->second;
        const auto grade = weightedGrade(data_.grades());
        character.attributes.emplace(definition.id, core::AttributeState{definition.id, definition.name, value, grade, 0.0});
    }

    for (const auto& element : data_.elements()) {
        std::unordered_map<std::string, double> shifts;
        if (const auto shift = subrace.affinityGradeWeights.find(element.id); shift != subrace.affinityGradeWeights.end()) {
            // A subrace weight shifts probability toward higher grades while preserving the shared D–S ladder.
            for (std::size_t i = 0; i < data_.grades().size(); ++i)
                shifts[data_.grades()[i].id] = (i == 0) ? 1.0 / shift->second : std::pow(shift->second, static_cast<double>(i));
        }
        const std::string grade = weightedGrade(data_.grades(), shifts.empty() ? nullptr : &shifts);
        const double value = std::uniform_real_distribution<double>(0.0, 10.0)(randomEngine());
        character.affinities.emplace(element.id, core::AffinityState{element.id, grade, value, 0.0, 1.0, 1.0, 1.0});
    }

    character.spiritualRoot.grade = weightedGrade(data_.grades());
    character.spiritualRoot.currentValue = std::uniform_real_distribution<double>(
        data_.spiritualRootRules().minimumValue, data_.spiritualRootRules().maximumValue)(randomEngine());
    std::discrete_distribution<std::size_t> rootComposition(
        data_.spiritualRootRules().compositionWeights.begin(), data_.spiritualRootRules().compositionWeights.end());
    const std::size_t leaningCount = rootComposition(randomEngine());
    character.spiritualRoot.neutral = leaningCount == 0;
    if (leaningCount > 0) {
        std::vector<std::size_t> elementIndices(data_.elements().size());
        for (std::size_t i = 0; i < elementIndices.size(); ++i) elementIndices[i] = i;
        std::shuffle(elementIndices.begin(), elementIndices.end(), randomEngine());
        for (std::size_t i = 0; i < std::min(leaningCount, elementIndices.size()); ++i)
            character.spiritualRoot.elementalLeanings.push_back(data_.elements()[elementIndices[i]].id);
    }
    return character;
}

} // namespace terra::systems
