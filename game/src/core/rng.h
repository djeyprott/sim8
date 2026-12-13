#pragma once
// Counter-based random numbers.
//
// A stream is identified by (seed, system, entity, tick). The same key always
// produces the same sequence, whichever thread runs it and in whatever order,
// which is what keeps the simulation deterministic across thread counts.
#include "core/dmath.h"
#include <cmath>
#include <cstdint>

namespace sim8 {

inline uint64_t mix64(uint64_t z) {
    z += 0x9E3779B97F4A7C15ull;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

class Rng {
public:
    Rng(uint64_t seed, uint32_t system, uint64_t entity, int64_t tick)
        : state_(mix64(seed ^ mix64(uint64_t(system) * 0x100000001B3ull ^ mix64(entity ^ mix64(uint64_t(tick)))))) {}

    uint64_t next() {                       // splitmix64
        uint64_t z = (state_ += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    double uniform() { return double(next() >> 11) * 0x1.0p-53; }          // [0, 1)
    uint32_t below(uint32_t n) { return uint32_t((next() >> 32) * n >> 32); }
    double normal() {                        // Box-Muller; uses two draws, no cached state
        double u1 = uniform(), u2 = uniform();
        if (u1 < 1e-300) u1 = 1e-300;
        return std::sqrt(-2.0 * dm::log(u1)) * dm::cos(6.283185307179586 * u2);
    }

private:
    uint64_t state_;
};

// System ids used as RNG stream keys. Never renumber: saves and seeds depend on them.
enum SystemId : uint32_t {
    SYS_CLIMATE = 1,
    SYS_WEATHER = 2,
    SYS_DROUGHT = 3,
    SYS_VOLCANO = 4,
    SYS_OSCILLATION = 5,
    SYS_POPULATION = 6,
    SYS_MIGRATION = 7,
    SYS_GLOBAL_CLIMATE = 8,
    SYS_DOMESTICATION = 9,
    SYS_LEARNING = 10,
    SYS_LANGUAGE = 11,
    SYS_CULTURE = 12,
    SYS_RELIGION = 13,
    SYS_RAID = 14,
    SYS_POLITY = 15,
    SYS_FIGURE = 16,
    SYS_DATES = 17,
    SYS_COURT = 18,
    SYS_TECH = 19,
    SYS_WAR = 20,
    SYS_NOMAD = 21,
    SYS_TRADE = 22,
    SYS_SLAVERY = 23,
    SYS_MERCS = 24,
    SYS_TRIBES = 25,
    SYS_PROVINCE = 26,
    SYS_FEUDAL = 27,
    SYS_SERFDOM = 28,
    SYS_EPIDEMIC = 29,
    SYS_FAITH = 30,
    SYS_TEST = 1000,
};

}  // namespace sim8
