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

core::NpcPlanState NpcMindEngine::buildPlan(const core::Npc& npc,
                                            const std::string& intent, long long day,
                                            int hour, int maxSteps) {
    core::NpcPlanState plan;
    plan.goal = intent;
    plan.createdDay = day;
    plan.reason = npc.drive.empty() ? "need" : "drive: " + npc.drive;
    const int cap = std::max(1, maxSteps);
    const auto add = [&plan, hour, day, cap](const std::string& action, int offsetHours) {
        if (static_cast<int>(plan.steps.size()) >= cap) return;
        core::NpcPlanStep step;
        step.action = action;
        step.dueHour = (hour + offsetHours) % 24;
        step.dueDay = day + (hour + offsetHours) / 24;
        plan.steps.push_back(std::move(step));
    };
    if (intent == "eat") {
        add("eat", 0);
        add("socialize", 2);
    } else if (intent == "treat") {
        add("treat", 0);
        add("rest", 2);
    } else if (intent == "socialize") {
        add("socialize", 0);
        add("socialize", 2);
    } else if (intent == "organize") {
        add("organize", 0);
        add("socialize", 2);
    } else if (intent == "care") {
        add("care", 0);
        add("socialize", 3);
    } else if (intent == "trade") {
        add("trade", 0);
        add("eat", 3);
    } else if (intent == "work" || intent == "serve" || intent == "guard" ||
               intent == "teach") {
        add("work", 0);
        add("eat", 4);
    } else if (intent == "cultivate") {
        add("cultivate", 0);
        add("rest", 3);
    } else {
        add(intent, 0);
        add("rest", 3);
    }
    return plan;
}

std::string NpcMindEngine::nextPlanAction(core::Npc& npc,
                                          const std::string& fallbackIntent,
                                          long long day, int hour, int maxSteps) {
    const bool survival = fallbackIntent == "eat" || fallbackIntent == "treat" ||
        fallbackIntent == "sleep";
    const bool stale = !npc.plan.active() || day > npc.plan.createdDay + 1;
    if (stale || (survival && npc.plan.goal != fallbackIntent))
        npc.plan = buildPlan(npc, fallbackIntent, day, hour, maxSteps);
    if (!npc.plan.active()) return fallbackIntent;
    const std::string action = npc.plan.steps[npc.plan.current].action;
    ++npc.plan.current;
    return action;
}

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
        core::credit(spouse->character, {share, core::Currency::Gold});
        int movedStacks = 0;
        for (const auto& stack : deceased.character.inventory.stacks) {
            if (movedStacks >= 3) break;
            if (stack.itemId == core::GoldCoinItemId) continue;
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
        for (auto* child : children)
            core::credit(child->character, {perChild, core::Currency::Gold});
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
    const bool hasMembership = !character.society.memberships.empty();
    bool hasChildren = false;
    for (const auto& other : state.world.npcs)
        if (other.alive && (other.fatherId == npc.persistentId ||
                other.motherId == npc.persistentId)) {
            hasChildren = true;
            break;
        }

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
    // Autonomous social/political choices (v4): organization politicking,
    // family care, and independent side trade when work is thin or wealth-driven.
    if (hasMembership)
        options.push_back({"organize",
            (0.35 + (npc.drive == "duty" ? 0.25 : 0.0) +
                (npc.drive == "wealth" ? 0.15 : 0.0)) *
                weights.social * jitter("organize")});
    if (hasFamily)
        options.push_back({"care",
            (0.45 + (hasChildren ? 0.25 : 0.0)) *
                weights.social * jitter("care")});
    if (!hasWorkplace || npc.drive == "wealth" ||
        npc.occupation == "Resident")
        options.push_back({"trade",
            (0.25 + brokePressure + (npc.drive == "wealth" ? 0.35 : 0.0)) *
                weights.work * jitter("trade")});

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
