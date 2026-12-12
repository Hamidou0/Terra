#include "InformationEngine.h"

#include <algorithm>

namespace terra::systems {

core::KnownFact InformationEngine::makeFact(const std::string& id,
                                            const std::string& subjectId,
                                            const std::string& text, long long day,
                                            int sentiment) {
    core::KnownFact fact;
    fact.id = id;
    fact.subjectId = subjectId;
    fact.text = text;
    fact.learnedDay = day;
    fact.confidence = 1.0;
    fact.sentiment = std::clamp(sentiment, -2, 2);
    return fact;
}

void InformationEngine::learn(core::Npc& npc, const core::KnownFact& fact, int maxFacts) {
    if (fact.id.empty()) return;
    const auto found = std::find_if(npc.knownFacts.begin(), npc.knownFacts.end(),
        [&fact](const auto& known) { return known.id == fact.id; });
    if (found != npc.knownFacts.end()) {
        found->confidence = std::min(1.0, std::max(found->confidence, fact.confidence) + 0.1);
        found->learnedDay = std::max(found->learnedDay, fact.learnedDay);
        for (const auto& source : fact.sourceIds)
            if (std::find(found->sourceIds.begin(), found->sourceIds.end(), source) ==
                found->sourceIds.end())
                found->sourceIds.push_back(source);
        return;
    }
    npc.knownFacts.push_back(fact);
    const int cap = std::max(1, maxFacts);
    while (static_cast<int>(npc.knownFacts.size()) > cap) {
        auto weakest = npc.knownFacts.begin();
        for (auto it = npc.knownFacts.begin(); it != npc.knownFacts.end(); ++it) {
            if (it->confidence < weakest->confidence ||
                (it->confidence == weakest->confidence && it->learnedDay < weakest->learnedDay))
                weakest = it;
        }
        npc.knownFacts.erase(weakest);
    }
}

bool InformationEngine::knows(const core::Npc& npc, const std::string& id) {
    return std::any_of(npc.knownFacts.begin(), npc.knownFacts.end(),
        [&id](const auto& fact) { return fact.id == id; });
}

void InformationEngine::decay(core::Npc& npc, double decayPerDay,
                              double minimumConfidence) {
    for (auto& fact : npc.knownFacts) fact.confidence -= decayPerDay;
    npc.knownFacts.erase(
        std::remove_if(npc.knownFacts.begin(), npc.knownFacts.end(),
            [minimumConfidence](const auto& fact) {
                return fact.confidence < minimumConfidence;
            }),
        npc.knownFacts.end());
}

const core::KnownFact* InformationEngine::mostShareable(const core::Npc& npc) {
    const core::KnownFact* best = nullptr;
    for (const auto& fact : npc.knownFacts)
        if (best == nullptr || fact.confidence > best->confidence) best = &fact;
    return best;
}

} // namespace terra::systems
