#pragma once

#include <algorithm>
#include <string>
#include <unordered_map>

namespace terra::core {

struct AnatomyNodeState {
    std::string id;
    std::string name;
    std::string category;
    double weight{1.0};
    bool soulNode{false};
    double integrity{100.0};
    double maximumIntegrity{100.0};
    double efficiency{1.0};
    std::unordered_map<std::string, double> effects;
    // v48 anatomy model: vitality weight for the physical-health formula,
    // per-part strength/dexterity output (presentation globals are means of
    // physical parts), accumulated health training, dismemberment at 0 HP.
    double vitality{0.0};
    bool vitalityDefined{false};
    bool bloodNode{false};
    double strengthOutput{0.0};
    double dexterityOutput{0.0};
    // Sensory/soul trainable channels. Perception outputs live on Head and
    // are gated by the Head/eyes/ears condition; soulOutput is consumed by
    // soul Parry/Evade weights (Soul Sea).
    double visualOutput{0.0};
    double auditoryOutput{0.0};
    double soulOutput{0.0};
    double healthTraining{0.0};
    // Data-derived growth metadata copied onto the state so recompute works
    // from a character alone and remains migration-safe.
    double baseHealth{50.0};
    double healthGrowthRate{0.004};
    bool secondary{false};
    bool dismembered{false};
    bool destroyed{false};
    // Per-node defense/pool metadata. defenseAllocation is the fraction of
    // the node's defense pool used for this part (values are independent and
    // need not sum to 1); race/subrace definitions may override it.
    double defenseAllocation{0.5};
    std::string protectedBy;
    bool healthPool{true};
    bool targetable{true};
    bool meridianChannel{false};
    // Meridian starts near 1.0 and is improved by methods, techniques, and
    // rare medicines/plants.
    double baseMeridianQuality{1.0};
    double meridianQuality{1.0};

    bool incapacitated() const { return dismembered || destroyed; }
};

inline bool anatomyRegionId(const std::string& id) {
    return id == "torso" || id == "head";
}

inline double defaultAnatomyDefenseAllocation(const std::string& id) {
    if (id == "torso") return 0.75;
    if (id == "left_arm" || id == "right_arm") return 0.50;
    if (id == "left_leg" || id == "right_leg") return 0.60;
    if (id == "head") return 0.20;
    if (id == "heart") return 0.30;
    if (id == "lungs") return 0.25;
    if (id == "lower_dantian") return 0.25;
    if (id == "central_dantian") return 0.20;
    if (id == "eyes" || id == "ears") return 0.05;
    if (id == "meridians") return 0.0;
    if (id == "soul_sea") return 1.0;
    if (id == "third_eye") return 0.50;
    if (id == "tail" || id == "wings") return 0.35;
    if (id == "horns") return 0.15;
    return 0.25;
}

inline bool defaultAnatomyHealthPool(const std::string& id) {
    return id != "meridians";
}

inline bool defaultAnatomyTargetable(const std::string& id) {
    return id != "meridians";
}

inline std::string defaultAnatomyProtectedBy(const std::string& id) {
    if (id == "eyes" || id == "ears") return "head";
    if (id == "heart" || id == "lungs" || id == "lower_dantian" ||
        id == "central_dantian")
        return "torso";
    return {};
}

inline bool anatomyDismemberableId(const std::string& id) {
    return id == "left_arm" || id == "right_arm" || id == "left_leg" ||
        id == "right_leg" || id == "tail" || id == "wings";
}

// Fixed vitality table for the physical-health formula (plan v4 §2.1).
// Soul nodes return 0: they are excluded from physical health entirely.
inline double anatomyVitalityFor(const std::string& id) {
    if (id == "heart") return 2.0;
    if (id == "head" || id == "lungs" || id == "lower_dantian") return 1.0;
    if (id == "torso") return 0.5;
    if (id == "central_dantian" || id == "meridians") return 0.25;
    if (id == "left_arm" || id == "right_arm") return 0.1;
    if (id == "left_leg" || id == "right_leg") return 0.15;
    if (id == "tail") return 0.05;
    if (id == "wings" || id == "horns") return 0.1;
    if (id == "soul_sea" || id == "third_eye" || id == "eyes" || id == "ears") return 0.0;
    if (id == "blood") return 0.0;
    return 0.25;
}

struct AnatomyState {
    std::unordered_map<std::string, AnatomyNodeState> nodes;

    bool empty() const { return nodes.empty(); }

    double weightOf(bool soulNodes) const {
        double total = 0.0;
        for (const auto& [id, node] : nodes) {
            (void)id;
            if (node.soulNode == soulNodes && node.healthPool) total += node.weight;
        }
        return total;
    }

    // Weighted functional efficiency across the body (or across soul nodes).
    double efficiency(bool soulNodes) const {
        const double total = weightOf(soulNodes);
        if (total <= 0.0) return 1.0;
        double weighted = 0.0;
        for (const auto& [id, node] : nodes) {
            (void)id;
            if (node.soulNode != soulNodes || !node.healthPool || node.bloodNode) continue;
            weighted += node.weight * (node.maximumIntegrity > 0.0
                ? node.integrity / node.maximumIntegrity : 0.0);
        }
        return weighted / total;
    }

    // physical% = clamp(1 - sum over physical nodes of lostFraction_i *
    // vitality_i). Heart at <=50% is lethal (vitality 2.0).
    double physicalHealthFraction() const {
        double loss = 0.0;
        bool any = false;
        for (const auto& [id, node] : nodes) {
            if (node.soulNode || !node.healthPool || node.bloodNode) continue;
            any = true;
            const double maximum = std::max(0.001, node.maximumIntegrity);
            const double fraction = std::clamp(
                1.0 - node.integrity / maximum, 0.0, 1.0);
            const double vitality = node.vitalityDefined ? node.vitality
                : (node.vitality > 0.0 ? node.vitality : anatomyVitalityFor(id));
            loss += fraction * vitality;
        }
        if (!any) return 1.0;
        return std::clamp(1.0 - loss, 0.0, 1.0);
    }

    // Presentation-only mean of a physical attribute across present
    // physical parts; -1 when the attribute is not a physical summary.
    double presentationAttribute(const std::string& attributeId) const {
        // Dismembered parts contribute zero output and zero health pool.
        if (attributeId == "strength" || attributeId == "dexterity") {
            double total = 0.0;
            int count = 0;
            for (const auto& [id, node] : nodes) {
                (void)id;
                if (node.soulNode || node.secondary || !node.healthPool || node.bloodNode) continue;
                if (!node.incapacitated())
                    total += attributeId == "strength" ? node.strengthOutput
                                                       : node.dexterityOutput;
                ++count;
            }
            if (count == 0 || total <= 0.0) return -1.0;
            return total / static_cast<double>(count);
        }
        if (attributeId == "constitution") {
            double total = 0.0;
            int count = 0;
            for (const auto& [id, node] : nodes) {
                (void)id;
                if (node.soulNode || node.secondary || !node.healthPool || node.bloodNode) continue;
                if (!node.incapacitated()) total += node.maximumIntegrity;
                ++count;
            }
            if (count == 0) return -1.0;
            return (total / static_cast<double>(count)) / 5.0;
        }
        if (attributeId == "physical_stamina") {
            double total = 0.0;
            int count = 0;
            for (const auto& [id, node] : nodes) {
                (void)id;
                if (node.soulNode || node.secondary || !node.healthPool || node.bloodNode) continue;
                if (!node.incapacitated())
                    total += (node.strengthOutput + node.dexterityOutput) * 0.5;
                ++count;
            }
            if (count == 0 || total <= 0.0) return -1.0;
            return total / static_cast<double>(count);
        }
        return -1.0;
    }

    double bloodPercent() const {
        const auto found = nodes.find("blood");
        if (found == nodes.end() || found->second.maximumIntegrity <= 0.0) return 1.0;
        return std::clamp(found->second.integrity / found->second.maximumIntegrity, 0.0, 1.0);
    }

    double effect(const std::string& stat, bool soulNodes = false) const {
        double total = 0.0;
        for (const auto& [id, node] : nodes) {
            (void)id;
            if (node.soulNode != soulNodes || !node.healthPool || node.bloodNode) continue;
            const auto found = node.effects.find(stat);
            if (found == node.effects.end()) continue;
            const double condition = node.maximumIntegrity > 0.0
                ? std::clamp(node.integrity / node.maximumIntegrity, 0.0, 1.0) : 0.0;
            total += found->second * (1.0 - condition);
        }
        return total;
    }
};

} // namespace terra::core
