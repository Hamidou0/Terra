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
};

struct AnatomyState {
    std::unordered_map<std::string, AnatomyNodeState> nodes;

    bool empty() const { return nodes.empty(); }

    double weightOf(bool soulNodes) const {
        double total = 0.0;
        for (const auto& [id, node] : nodes) {
            (void)id;
            if (node.soulNode == soulNodes) total += node.weight;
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
            if (node.soulNode != soulNodes) continue;
            weighted += node.weight * (node.maximumIntegrity > 0.0
                ? node.integrity / node.maximumIntegrity : 0.0);
        }
        return weighted / total;
    }

    double effect(const std::string& stat, bool soulNodes = false) const {
        double total = 0.0;
        for (const auto& [id, node] : nodes) {
            (void)id;
            if (node.soulNode != soulNodes) continue;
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
