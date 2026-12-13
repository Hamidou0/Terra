#include "NpcSocialEngine.h"

#include "InformationEngine.h"
#include "SocietyEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace terra::systems {
namespace {

std::uint64_t hashText(const std::string& text) {
    std::uint64_t hash = 1469598103934665603ull;
    for (unsigned char ch : text) {
        hash ^= ch;
        hash *= 1099511628211ull;
    }
    return hash;
}

const core::Relationship* relationshipTo(const core::Character& character,
                                        const std::string& otherId) {
    for (const auto& relationship : character.society.relationships)
        if (relationship.otherCharacterId == otherId) return &relationship;
    return nullptr;
}

double affinityTo(const core::Character& character, const std::string& otherId) {
    const auto* relationship = relationshipTo(character, otherId);
    return relationship == nullptr ? 0.0 : relationship->affinity;
}

int sharedOrganization(const core::Npc& first, const core::Npc& second) {
    for (const auto& left : first.character.society.memberships)
        for (const auto& right : second.character.society.memberships)
            if (left.organizationId == right.organizationId) return 1;
    return 0;
}

bool adult(const core::Npc& npc) {
    return npc.alive && npc.lifeStage != "child" && npc.character.age >= 16;
}

bool single(const core::Npc& npc) {
    return npc.spouseId.empty();
}

} // namespace

std::string NpcSocialEngine::leisureVenue(const core::Npc& npc,
                                          const registry::TownDefinition& town,
                                          int hour, long long day) {
    if (hour < 7 || hour >= 23) return npc.homeId;
    const std::uint64_t salt = hashText(npc.persistentId) ^
        static_cast<std::uint64_t>(day) ^ static_cast<std::uint64_t>(hour * 131);
    const auto pick = [&](const char* serviceType) -> std::string {
        std::vector<std::string> candidates;
        for (const auto& building : town.buildings)
            if (building.serviceType == serviceType) candidates.push_back(building.id);
        if (candidates.empty()) return {};
        return candidates[salt % candidates.size()];
    };
    // Evenings are social; afternoons are errands and training. A third of
    // off-duty people simply stay home with family.
    if (hour >= 17) {
        if (npc.drive == "family" && salt % 3 != 0) return npc.homeId;
        if (npc.drive == "wealth" || npc.drive == "survival")
            if (const auto venue = pick("tavern"); !venue.empty() && salt % 2 == 0)
                return venue;
        if (npc.drive == "cultivation")
            if (const auto venue = pick("library"); !venue.empty() && salt % 2 == 0)
                return venue;
        if (const auto venue = pick("tavern"); !venue.empty()) return venue;
        return npc.homeId;
    }
    if (npc.drive == "cultivation")
        if (const auto venue = pick("library"); !venue.empty() && salt % 3 == 0)
            return venue;
    if (npc.drive == "duty")
        if (const auto venue = pick("training_arena"); !venue.empty() && salt % 3 == 0)
            return venue;
    if (npc.drive == "wealth" || npc.drive == "survival")
        if (const auto venue = pick("market"); !venue.empty() && salt % 3 == 0)
            return venue;
    return npc.homeId;
}

core::Npc* NpcSocialEngine::choosePartner(core::GameState& state, core::Npc& npc,
                                          long long day) {
    core::Npc* best = nullptr;
    double bestScore = -1.0e9;
    for (auto& other : state.world.npcs) {
        if (&other == &npc || !adult(other) || other.settlementId != npc.settlementId)
            continue;
        if (other.lastSocialDay == day) continue;
        const bool sameVenue = !npc.currentLocationId.empty() &&
            npc.currentLocationId == other.currentLocationId;
        if (!sameVenue && npc.settlementId != other.settlementId) continue;
        double score = sameVenue ? 18.0 : 0.0;
        if (!npc.spouseId.empty() && other.persistentId == npc.spouseId) score += 30.0;
        if (!npc.mentorId.empty() && other.persistentId == npc.mentorId) score += 18.0;
        if (!npc.workplaceId.empty() && npc.workplaceId == other.workplaceId) score += 7.0;
        score += 5.0 * sharedOrganization(npc, other);
        if (!npc.drive.empty() && npc.drive == other.drive) score += 3.0;
        score += affinityTo(npc.character, other.persistentId) * 0.25;
        score += static_cast<double>((hashText(npc.persistentId + other.persistentId) ^
            static_cast<std::uint64_t>(day)) % 11) - 5.0;
        score -= std::abs(npc.character.age - other.character.age) * 0.08;
        if (score > bestScore) {
            bestScore = score;
            best = &other;
        }
    }
    return best;
}

NpcSocialEngine::Result NpcSocialEngine::socialize(core::GameState& state,
                                                   core::Npc& first,
                                                   core::Npc& second,
                                                   const config::BalanceConfig& balance,
                                                   long long day) {
    Result result;
    if (!adult(first) || !adult(second) || first.persistentId == second.persistentId)
        return result;
    const double before = affinityTo(first.character, second.persistentId);
    const std::string venue = first.currentLocationId;
    const bool kin = first.spouseId == second.persistentId ||
        second.spouseId == first.persistentId;
    const bool mentor = first.mentorId == second.persistentId ||
        second.mentorId == first.persistentId;
    const bool sharedOrg = sharedOrganization(first, second) != 0;
    const bool sameWork = !first.workplaceId.empty() &&
        first.workplaceId == second.workplaceId;
    const double moodPenalty =
        (first.character.needs.hunger >= 75.0 ? 1.5 : 0.0) +
        (first.character.needs.mentalFatigue >= 80.0 ? 1.0 : 0.0) +
        (second.character.needs.hunger >= 75.0 ? 1.5 : 0.0) +
        (second.character.needs.mentalFatigue >= 80.0 ? 1.0 : 0.0);
    double delta = 2.4 + (sharedOrg ? 1.2 : 0.0) + (sameWork ? 0.8 : 0.0) +
        (kin ? 2.0 : 0.0) - moodPenalty;
    const std::uint64_t salt = hashText(first.persistentId + second.persistentId) ^
        static_cast<std::uint64_t>(day);
    if (salt % 7 == 0) delta -= 4.5; // a quarrel or a bad day
    if (delta < -2.0) delta = -2.0;

    std::string stateHint;
    if (kin) stateHint = "kin";
    else if (mentor) stateHint = "mentor";
    else if (before + delta <= -25.0) stateHint = "rival";
    else if (before + delta >= 55.0) stateHint = "friend";

    const bool caring = !second.character.injuries.empty() ||
        !second.character.ailments.empty();
    const bool grieving = second.character.needs.mentalFatigue >= 70.0;
    const bool teaching = !first.mentorId.empty() &&
        first.mentorId == second.persistentId;
    const std::string action = caring ? "tends " + second.character.name + "'s wounds"
        : grieving ? "consoles " + second.character.name
        : teaching ? "studies under " + second.character.name
        : delta < 0.0 ? "argues with " + second.character.name
        : "shares time with " + second.character.name;
    if (caring) delta += 2.0;
    if (grieving) delta += 1.0;
    const std::string description = first.character.name + " " + action +
        (venue.empty() ? " in town." : ".");
    SocietyEngine::adjustRelationship(first.character.society, second.persistentId,
        delta, 3.5, day, description, stateHint);
    SocietyEngine::adjustRelationship(second.character.society, first.persistentId,
        delta, 3.5, day, description, stateHint);
    first.character.needs.mentalFatigue =
        std::max(0.0, first.character.needs.mentalFatigue - 4.0);
    second.character.needs.mentalFatigue =
        std::max(0.0, second.character.needs.mentalFatigue - 4.0);
    first.lastSocialDay = day;
    second.lastSocialDay = day;
    first.socialVenueId = venue;
    second.socialVenueId = venue;

    // Gossip carries one fact, and the fact now changes the listener's opinion
    // of its subject instead of only sitting in a list.
    if (const auto* fact = InformationEngine::mostShareable(first)) {
        InformationEngine::learn(second, *fact, balance.society.maxKnownFactsPerNpc);
        if (fact->subjectId != second.persistentId && !fact->subjectId.empty()) {
            double opinion = static_cast<double>(fact->sentiment) * 2.0 *
                std::clamp(fact->confidence, 0.0, 1.0);
            if (opinion != 0.0)
                SocietyEngine::adjustRelationship(second.character.society,
                    fact->subjectId, opinion, 0.5, day,
                    "heard gossip about " + fact->subjectId);
        }
    }

    const double after = affinityTo(first.character, second.persistentId);
    result.occurred = true;
    result.description = description;
    result.notable = (before < 25.0 && after >= 25.0) ||
        (before > -25.0 && after <= -25.0) ||
        (before < 55.0 && after >= 55.0);
    return result;
}

int NpcSocialEngine::advanceCourtship(core::GameState& state, long long day,
                                      core::SeededRng& rng) {
    int marriages = 0;
    for (auto& npc : state.world.npcs) {
        if (!adult(npc) || !single(npc)) continue;
        core::Npc* best = nullptr;
        double bestAffinity = 30.0;
        for (auto& other : state.world.npcs) {
            if (&other == &npc || !adult(other) || !single(other) ||
                other.settlementId != npc.settlementId)
                continue;
            const double a = affinityTo(npc.character, other.persistentId);
            const double b = affinityTo(other.character, npc.persistentId);
            const double mutual = a + b;
            if (mutual > bestAffinity) {
                bestAffinity = mutual;
                best = &other;
            }
        }
        if (best == nullptr) continue;
        if (npc.courtshipTargetId != best->persistentId) {
            npc.courtshipTargetId = best->persistentId;
            npc.npcCourtship = 0;
        }
        if (rng.chance(0.55)) ++npc.npcCourtship;
        if (npc.npcCourtship < 3) continue;
        npc.spouseId = best->persistentId;
        best->spouseId = npc.persistentId;
        npc.courtshipTargetId.clear();
        best->courtshipTargetId.clear();
        npc.npcCourtship = 0;
        best->npcCourtship = 0;
        if (npc.character.familyId.empty())
            npc.character.familyId = best->character.familyId.empty()
                ? "family_" + npc.persistentId : best->character.familyId;
        if (best->character.familyId.empty())
            best->character.familyId = npc.character.familyId;
        state.chronicle.push_back({day,
            static_cast<int>(std::floor(state.hoursIntoDay)),
            npc.settlementId, "life",
            npc.character.name + " and " + best->character.name +
                " were married after a courtship.",
            1});
        ++marriages;
    }
    return marriages;
}

int NpcSocialEngine::assignMentors(core::GameState& state, long long day,
                                   core::SeededRng& rng) {
    int assigned = 0;
    for (auto& npc : state.world.npcs) {
        if (!adult(npc) || !npc.mentorId.empty()) continue;
        if (npc.character.age < 16 || npc.character.age > 35) continue;
        if (rng.chance(0.75)) continue;
        core::Npc* mentor = nullptr;
        int best = -1;
        for (auto& other : state.world.npcs) {
            if (&other == &npc || !adult(other) || other.settlementId != npc.settlementId)
                continue;
            if (other.character.age <= npc.character.age + 5) continue;
            int score = other.realmTier * 10 + other.character.age / 10;
            for (const auto& entry : npc.character.society.memberships)
                for (const auto& otherEntry : other.character.society.memberships)
                    if (entry.organizationId == otherEntry.organizationId) score += 6;
            if (score > best) {
                best = score;
                mentor = &other;
            }
        }
        if (mentor == nullptr) continue;
        npc.mentorId = mentor->persistentId;
        if (std::find(mentor->apprenticeIds.begin(), mentor->apprenticeIds.end(),
                npc.persistentId) == mentor->apprenticeIds.end())
            mentor->apprenticeIds.push_back(npc.persistentId);
        SocietyEngine::recordRelationshipEvent(npc.character.society,
            mentor->persistentId, "mentor", "accepted as an apprentice");
        SocietyEngine::recordRelationshipEvent(mentor->character.society,
            npc.persistentId, "student", "took on an apprentice");
        state.chronicle.push_back({day,
            static_cast<int>(std::floor(state.hoursIntoDay)),
            npc.settlementId, "life",
            mentor->character.name + " takes " + npc.character.name +
                " as an apprentice.", 1});
        ++assigned;
    }
    return assigned;
}

int NpcSocialEngine::advancePublicBout(core::GameState& state, long long day,
                                       core::SeededRng& rng) {
    std::vector<core::Npc*> fighters;
    for (auto& npc : state.world.npcs) {
        if (!adult(npc) || npc.settlementId != state.currentTownId) continue;
        if (npc.fightingGroup.empty() && npc.realmTier < 1 &&
            npc.drive != "duty" && npc.drive != "cultivation")
            continue;
        fighters.push_back(&npc);
    }
    if (fighters.size() < 2) return 0;
    const int firstIndex = rng.rangeInt(0, static_cast<int>(fighters.size()) - 1);
    int secondIndex = rng.rangeInt(0, static_cast<int>(fighters.size()) - 2);
    if (secondIndex >= firstIndex) ++secondIndex;
    core::Npc* first = fighters[static_cast<std::size_t>(firstIndex)];
    core::Npc* second = fighters[static_cast<std::size_t>(secondIndex)];
    auto score = [&rng](const core::Npc& npc) {
        return core::effectiveAttributeValue(npc.character, "strength") +
            core::effectiveAttributeValue(npc.character, "speed") * 0.8 +
            npc.realmTier * 12.0 + rng.rangeInt(0, 12);
    };
    const double firstScore = score(*first);
    const double secondScore = score(*second);
    core::Npc* winner = firstScore >= secondScore ? first : second;
    core::Npc* loser = winner == first ? second : first;
    winner->character.fame += 1;
    SocietyEngine::adjustRelationship(winner->character.society,
        loser->persistentId, 6.0, 5.0, day, "met in an exhibition bout", "rival");
    SocietyEngine::adjustRelationship(loser->character.society,
        winner->persistentId, 4.0, 5.0, day, "met in an exhibition bout", "rival");
    state.chronicle.push_back({day,
        static_cast<int>(std::floor(state.hoursIntoDay)),
        state.currentTownId, "arena",
        winner->character.name + " defeats " + loser->character.name +
            " in an exhibition bout.", 1});
    return 1;
}

} // namespace terra::systems
