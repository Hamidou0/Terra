#pragma once

#include <cstdint>

namespace terra::core {

// Splitmix64 counter-based RNG. Satisfies the URBG concept so stdlib
// distributions (bernoulli, uniform_*, shuffle) work with it directly.
// The 64-bit state is serializable, making runs reproducible across saves.
struct SeededRng {
    using result_type = std::uint64_t;
    std::uint64_t state{0x9E3779B97F4A7C15ull};

    SeededRng() = default;
    explicit SeededRng(std::uint64_t seed) : state(seed) {}

    static constexpr result_type min() { return 0; }
    static constexpr result_type max() { return UINT64_MAX; }

    result_type operator()() {
        state += 0x9E3779B97F4A7C15ull;
        std::uint64_t z = state;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }

    double nextDouble() {
        return static_cast<double>((*this)() >> 11) * (1.0 / 9007199254740992.0);
    }

    bool chance(double probability) { return nextDouble() < probability; }

    int rangeInt(int low, int high) {
        if (high <= low) return low;
        return low + static_cast<int>(
            (*this)() % static_cast<std::uint64_t>(high - low + 1));
    }
};

} // namespace terra::core
