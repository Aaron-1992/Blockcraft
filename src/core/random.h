// Stateless hashes for world generation (the same position always gives the same value) and a small fast generator.
#pragma once
#include <cstdint>

namespace bc {

constexpr uint32_t mix32(uint32_t h) {
    h ^= h >> 16; h *= 0x7FEB352Du;
    h ^= h >> 15; h *= 0x846CA68Bu;
    return h ^ (h >> 16);
}
constexpr uint32_t hash2(int x, int y, uint32_t seed) {
    return mix32(seed ^ (uint32_t(x) * 0x9E3779B1u) ^ ((uint32_t(y) * 0x85EBCA77u) << 1 | (uint32_t(y) * 0x85EBCA77u) >> 31));
}
constexpr uint32_t hash3(int x, int y, int z, uint32_t seed) {
    return mix32(hash2(x, y, seed) ^ (uint32_t(z) * 0xC2B2AE3Du));
}
constexpr float hashFloat(uint32_t h) { return float(h >> 8) * (1.f / 16777216.f); }   // [0, 1)

class Rng {
public:
    explicit constexpr Rng(uint64_t seed) : s_(seed * 0x9E3779B97F4A7C15ull + 0x2545F4914F6CDD1Dull) { next(); next(); }
    constexpr Rng(uint32_t seed, int x, int z, uint32_t salt) : Rng((uint64_t(hash2(x, z, seed)) << 32) | hash2(z, x, seed ^ salt)) {}

    constexpr uint32_t next() {   // SplitMix64, upper half
        s_ += 0x9E3779B97F4A7C15ull;
        uint64_t z = s_;
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return uint32_t((z ^ (z >> 31)) >> 32);
    }
    constexpr float unit() { return hashFloat(next()); }
    constexpr float range(float a, float b) { return a + (b - a) * unit(); }
    constexpr int range(int a, int b) { return a + int((uint64_t(next()) * uint64_t(b - a + 1)) >> 32); }   // inclusive
    constexpr bool chance(float p) { return unit() < p; }

private:
    uint64_t s_;
};

}  // namespace bc
