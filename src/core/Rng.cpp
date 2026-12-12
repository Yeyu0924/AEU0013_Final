#include "core/Rng.hpp"

#include <cmath>

namespace pz {

Rng::Rng(std::uint32_t seed)
    : engine_(seed) {
}

Rng::Rng(const std::string& seed) {
    const std::uint64_t hash = HashString(seed);
    std::seed_seq sequence{
        static_cast<std::uint32_t>(hash),
        static_cast<std::uint32_t>(hash >> 32U)
    };
    engine_.seed(sequence);
}

std::uint64_t Rng::HashString(const std::string& value) {
    constexpr std::uint64_t offsetBasis = 14695981039346656037ULL;
    constexpr std::uint64_t prime = 1099511628211ULL;
    std::uint64_t hash = offsetBasis;
    for (unsigned char byte : value) {
        hash ^= byte;
        hash *= prime;
    }
    return hash;
}

int Rng::UniformInt(int min, int max) {
    if (min > max) {
        throw std::invalid_argument("minimum must not exceed maximum");
    }

    const std::uint64_t range = static_cast<std::uint64_t>(
        static_cast<std::int64_t>(max) - static_cast<std::int64_t>(min)) + 1ULL;
    constexpr std::uint64_t engineRange = (1ULL << 32U);
    std::uint64_t raw = 0;

    if (range == engineRange) {
        raw = engine_();
    } else {
        const std::uint64_t limit = (engineRange / range) * range;
        do {
            raw = engine_();
        } while (raw >= limit);
        raw %= range;
    }

    return static_cast<int>(static_cast<std::int64_t>(min) + static_cast<std::int64_t>(raw));
}

float Rng::UniformFloat() {
    // Use the upper 24 bits so the result is exactly representable as float.
    return static_cast<float>(engine_() >> 8U) * (1.0f / 16777216.0f);
}

bool Rng::Chance(double chance) {
    if (std::isnan(chance) || chance <= 0.0) {
        return false;
    }
    if (chance >= 1.0) {
        return true;
    }
    const std::uint32_t sample = engine_();
    const double normalized = static_cast<double>(sample) / 4294967296.0;
    return normalized < chance;
}

} // namespace pz
