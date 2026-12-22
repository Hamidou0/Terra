#include "WildernessMotion.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace terra::systems {
namespace {

std::uint64_t mix64(std::uint64_t value) {
    value += 0x9E3779B97F4A7C15ull;
    value = (value ^ (value >> 30)) * 0xBF58476D1CE4E5B9ull;
    value = (value ^ (value >> 27)) * 0x94D049BB133111EBull;
    return value ^ (value >> 31);
}

std::uint64_t hashString(const std::string& text) {
    std::uint64_t value = 1469598103934665603ull;
    for (const unsigned char c : text) {
        value ^= c;
        value *= 1099511628211ull;
    }
    return value;
}

double unit(std::uint64_t value) {
    return static_cast<double>(mix64(value) >> 11) *
        (1.0 / 9007199254740992.0);
}

} // namespace

void WildernessMotion::sync(const WildernessArea& area,
                            const std::vector<WildernessMoverSeed>& seeds) {
    if (area.id != areaId_) {
        areaId_ = area.id;
        areaSeed_ = area.seed != 0 ? area.seed : hashString(area.id);
        width_ = area.width;
        height_ = area.height;
        allowedMask_.assign(static_cast<std::size_t>(area.width) *
                                static_cast<std::size_t>(area.height), 0);
        for (int y = 0; y < area.height; ++y) {
            for (int x = 0; x < area.width; ++x) {
                const auto* cell = area.cell(x, y);
                if (cell == nullptr || !cell->walkable) continue;
                if (!area.reachableMask.empty() && !area.reachable(x, y)) continue;
                allowedMask_[static_cast<std::size_t>(y) * area.width + x] = 1;
            }
        }
        movers_.clear();
    }

    std::unordered_map<std::string, bool> seen;
    seen.reserve(seeds.size());
    for (const auto& seed : seeds) {
        if (seed.id.empty()) continue;
        seen.emplace(seed.id, true);
        if (!movers_.contains(seed.id)) {
            Mover mover;
            mover.id = seed.id;
            mover.current = seed.cell;
            mover.from = seed.cell;
            mover.to = seed.cell;
            mover.secondsPerCell = std::max(0.35, seed.secondsPerCell);
            mover.segmentSeconds = mover.secondsPerCell;
            mover.rng = mix64(areaSeed_ ^ hashString(seed.id));
            mover.pauseRemaining = 0.15 + unit(mover.rng ^ 0x51ED270Bull) * 1.15;
            movers_.emplace(seed.id, std::move(mover));
        } else {
            auto& mover = movers_.at(seed.id);
            mover.secondsPerCell = std::max(0.35, seed.secondsPerCell);
        }
    }
    for (auto it = movers_.begin(); it != movers_.end();) {
        if (!seen.contains(it->first)) it = movers_.erase(it);
        else ++it;
    }
}

bool WildernessMotion::allowed(int x, int y) const {
    if (x < 0 || y < 0 || x >= width_ || y >= height_) return false;
    const std::size_t index = static_cast<std::size_t>(y) * width_ + x;
    return index < allowedMask_.size() && allowedMask_[index] != 0;
}

bool WildernessMotion::chooseNext(Mover& mover) const {
    static constexpr std::array<GridPoint, 4> kDirections{{
        {1, 0}, {-1, 0}, {0, 1}, {0, -1}}};
    std::array<GridPoint, 4> candidates{};
    int count = 0;
    std::array<GridPoint, 4> fallback{};
    int fallbackCount = 0;
    for (const auto& dir : kDirections) {
        const GridPoint next{mover.current.x + dir.x, mover.current.y + dir.y};
        if (!allowed(next.x, next.y)) continue;
        candidates[static_cast<std::size_t>(count++)] = next;
        if (!(next == mover.previous)) {
            fallback[static_cast<std::size_t>(fallbackCount++)] = next;
        }
    }
    if (count == 0) return false;
    // Backtracking only when the cell is a dead end; otherwise roam forwards.
    const auto& pool = fallbackCount > 0 ? fallback : candidates;
    const int poolCount = fallbackCount > 0 ? fallbackCount : count;
    const std::uint64_t pick = mix64(mover.rng ^
        ((mover.step + 1) * 0x9E3779B97F4A7C15ull) ^
        (static_cast<std::uint64_t>(mover.current.x) << 32) ^
        static_cast<std::uint64_t>(mover.current.y));
    const GridPoint next = pool[static_cast<std::size_t>(pick) %
                                static_cast<std::size_t>(poolCount)];
    mover.from = mover.current;
    mover.to = next;
    mover.progress = 0.0;
    mover.segmentSeconds = mover.secondsPerCell *
        (0.80 + unit(pick ^ 0x2545F4914F6CDD1Dull) * 0.40);
    return true;
}

void WildernessMotion::advance(double seconds) {
    if (!(seconds > 0.0)) return;
    double remaining = std::min(seconds, 0.75);
    for (auto& [id, mover] : movers_) {
        (void)id;
        double left = remaining;
        while (left > 1.0e-9) {
            if (mover.pauseRemaining > 0.0) {
                const double used = std::min(left, mover.pauseRemaining);
                mover.pauseRemaining -= used;
                left -= used;
                if (mover.pauseRemaining > 1.0e-9) break;
                continue;
            }
            if (mover.progress <= 0.0 && mover.from == mover.to) {
                if (!chooseNext(mover)) {
                    mover.pauseRemaining = 1.0;
                    break;
                }
            }
            const double duration = std::max(0.05, mover.segmentSeconds);
            const double needed = (1.0 - mover.progress) * duration;
            if (left < needed) {
                mover.progress += left / duration;
                left = 0.0;
                break;
            }
            left -= needed;
            mover.current = mover.to;
            mover.previous = mover.from;
            mover.from = mover.to;
            mover.progress = 0.0;
            ++mover.step;
            mover.pauseRemaining = 0.35 +
                unit(mover.rng ^ (mover.step * 0xBF58476D1CE4E5B9ull)) * 1.65;
        }
    }
}

bool WildernessMotion::contains(const std::string& id) const {
    return movers_.contains(id);
}

GridPoint WildernessMotion::nearestCell(const std::string& id) const {
    const auto found = movers_.find(id);
    if (found == movers_.end()) return {0, 0};
    return found->second.progress >= 0.5 ? found->second.to : found->second.from;
}

bool WildernessMotion::visualPosition(const std::string& id, double& x,
                                      double& y) const {
    const auto found = movers_.find(id);
    if (found == movers_.end()) return false;
    const auto& mover = found->second;
    const double t = std::clamp(mover.progress, 0.0, 1.0);
    x = static_cast<double>(mover.from.x) +
        (static_cast<double>(mover.to.x - mover.from.x)) * t;
    y = static_cast<double>(mover.from.y) +
        (static_cast<double>(mover.to.y - mover.from.y)) * t;
    return true;
}

} // namespace terra::systems
