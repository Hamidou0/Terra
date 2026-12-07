#include "NpcMindEngine.h"

#include "systems/SocietyEngine.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace terra::systems {
namespace {

// Deterministic per-NPC preference jitter in [0.75, 1.25].
double jitterFor(const std::string& npcId, const std::string& intent,
                 long long day, int hour) {
    std::uint64_t hash = 1469598103934665603ull;
    const auto mix = [&hash](char ch) {
        hash ^= static_cast<unsigned char>(ch);
        hash *= 1099511628211ull;
    };
    for (char ch : npcId) mix(ch);
    for (char ch : intent) mix(ch);
    for (int shift = 0; shift < 8; ++shift)
        mix(static_cast<char>((day >> (shift * 8)) & 0xff));
    mix(static_cast<char>(hour));
    const double unit = static_cast<double>(hash % 10000) / 10000.0;
    return 0.75 + unit * 0.5;
}

bool contains(const std::string& text, const char* needle) {
    return text.find(needle) != std::string::npos;
}

} // namespace

NpcMindEngine::NpcMindEngine(const registry::GameDataRegistry& data,
                             const registry::ItemRegistry& items,
                             const config::BalanceConfig& balance)
    : data_(data), items_(items), balance_(balance) {}

std::string NpcMindEngine::deriveDrive(const std::string& occupation, int realmTier,
                                       const std::string& workplaceServiceType,
                                       bool hasFamily) {
    if (contains(occupation, "Healer") || contains(occupation, "Physician") ||
        contains(occupation, "Guard") || contains(occupation, "Captain"))
        return "duty";
    const bool tradeService = workplaceServiceType == "general_store" ||
        workplaceServiceType == "market" || workplaceServiceType == "spirit_market" ||
        workplaceServiceType == "exchange" || workplaceServiceType == "spirit_vendor" ||
        contains(occupation, "Merchant") || contains(occupation, "Shopkeeper") ||
        contains(occupation, "Keeper");
    if (contains(occupation, "Trainer") || contains(occupation, "Master") ||
        contains(occupation, "Elder"))
        return realmTier >= 2 ? "cultivation" : "duty";
    if (tradeService) return "wealth";
    if (realmTier >= 2) return "cultivation";
    if (hasFamily) return "family";
    return "survival";
}

void NpcMindEngine::applyDeathRipple(core::GameState& state, const core::Npc& deceased,
                                     const registry::ItemRegistry& items) {
    const auto isKin = [&deceased](const core::Npc& other) {
        return other.spouseId == deceased.persistentId ||
            other.fatherId == deceased.persistentId ||
            other.motherId == deceased.persistentId ||
            deceased.fatherId == other.persistentId ||
            deceased.motherId == other.persistentId;
    };
    // Grief for living kin.
    for (auto& other : state.world.npcs) {
        if (!other.alive || other.persistentId == deceased.persistentId || !isKin(other))
            continue;
        other.character.needs.mentalFatigue =
            std::max(0.0, other.character.needs.mentalFatigue - 30.0);
        SocietyEngine::recordRelationshipEvent(other.character.society,
            deceased.persistentId, "bereaved",
            deceased.character.name + " has died");
    }
    // Inheritance: spouse takes half the coin, children split much of the rest;
    // a few household stacks pass to the spouse.
    core::Npc* spouse = nullptr;
    std::vector<core::Npc*> children;
    for (auto& other : state.world.npcs) {
        if (!other.alive || other.persistentId == deceased.persistentId) continue;
        if (other.persistentId == deceased.spouseId) spouse = &other;
        if (other.fatherId == deceased.persistentId ||
            other.motherId == deceased.persistentId)
            children.push_back(&other);
    }
    if (spouse != nullptr) {
        spouse->spouseId.clear();
        const int share = deceased.character.goldCoins / 2;
        spouse->character.goldCoins += share;
        int movedStacks = 0;
        for (const auto& stack : deceased.character.inventory.stacks) {
            if (movedStacks >= 3) break;
            const auto defIt = items.items().find(stack.itemId);
            if (defIt == items.items().end()) continue;
            bool added = false;
            if (!stack.instanceId.empty())
                added = spouse->character.inventory.addInstance(defIt->second,
                    stack.instanceId, stack.durability);
            else
                added = spouse->character.inventory.add(defIt->second, stack.quantity);
            if (added) ++movedStacks;
        }
        spouse->character.inventory.carriedWeight =
            spouse->character.inventory.weight(items.items());
    }
    if (!children.empty()) {
        const int perChild = (deceased.character.goldCoins / 4) /
            static_cast<int>(children.size());
        for (auto* child : children) child->character.goldCoins += perChild;
    }
}

MindDecision NpcMindEngine::evaluate(const core::GameState& state, const core::Npc& npc,
                                     long long day, int hour) const {
    const auto& character = npc.character;
    config::MindBalance::DriveWeights weights;
    if (const auto found = balance_.mind.drives.find(npc.drive);
        found != balance_.mind.drives.end())
        weights = found->second;

    const double hungerPressure = std::clamp(
        (character.needs.hunger - weights.eatThreshold) / 50.0, 0.0, 1.0);
    const double fatiguePressure = std::clamp(
        (50.0 - character.needs.limitingFatigue()) / 50.0, 0.0, 1.0);
    double healthPressure = 0.0;
    for (const auto& injury : character.injuries)
        if (injury.healingHoursRemaining > 0.0) healthPressure = std::max(healthPressure, 0.8);
    for (const auto& ailment : character.ailments)
        healthPressure = std::max(healthPressure, 1.0);
    const double brokePressure = character.goldCoins < 20 ? 0.6 : 0.0;
    bool hasFamily = !npc.spouseId.empty() || !npc.fatherId.empty() ||
        !npc.motherId.empty();
    if (!hasFamily) {
        for (const auto& other : state.world.npcs)
            if (other.persistentId == npc.spouseId) hasFamily = true;
    }
    const bool canCultivate = npc.realmTier >= 1;
    const bool hasWorkplace = !npc.workplaceId.empty();

    struct Option {
        std::string intent;
        double score;
    };
    const auto jitter = [&](const std::string& intent) {
        return jitterFor(npc.persistentId, intent, day, hour);
    };
    std::vector<Option> options;
    options.push_back({"eat", hungerPressure * 3.0 * weights.eat * jitter("eat")});
    options.push_back({"sleep", fatiguePressure * 3.0 * weights.sleep * jitter("sleep")});
    options.push_back({"treat", healthPressure * 3.0 * weights.treat * jitter("treat")});
    const std::string workIntent = npc.goal == "teach" ? "teach"
        : npc.goal == "serve" ? "serve"
        : npc.goal == "guard" ? "guard" : "work";
    options.push_back({workIntent,
        (brokePressure * 2.0 + (hasWorkplace ? 0.5 : 0.0)) * weights.work * jitter(workIntent)});
    options.push_back({"cultivate",
        (canCultivate ? 1.2 : 0.15) * weights.cultivate * jitter("cultivate")});
    options.push_back({"socialize",
        (hasFamily ? 0.4 : 0.15) * weights.social * jitter("socialize")});
    options.push_back({"rest", 0.3});

    // Memory of the player (Phase M2): gratitude draws NPCs out socially;
    // grudges make them keep to work and avoid company.
    const auto favorIt = state.npcFavor.find(npc.persistentId);
    const int favor = favorIt == state.npcFavor.end() ? 0 : favorIt->second;
    if (favor >= 20 || favor <= -20) {
        for (auto& option : options) {
            if (option.intent == "socialize")
                option.score *= favor >= 20 ? 1.5 : 0.3;
            if (favor <= -20 && (option.intent == workIntent))
                option.score *= 1.2;
        }
    }

    // Wealth satiation (Phase M4): the rich stop grinding and look outward.
    if (npc.drive == "wealth" && character.goldCoins >= 500) {
        for (auto& option : options) {
            if (option.intent == workIntent) option.score *= 0.4;
            if (option.intent == "cultivate" || option.intent == "socialize")
                option.score *= 1.3;
        }
    }

    MindDecision best{"rest", 0.3};
    for (const auto& option : options) {
        if (option.score > best.score) best = {option.intent, option.score};
    }
    return best;
}

} // namespace terra::systems
