#pragma once
// The simulation: state, systems and the monthly tick.
//
// Rules every system follows (see "Performance budget" in the design doc):
//  - randomness only from Rng(seed, system id, entity, tick or year)
//  - parallel work only through JobSystem::parallel_for with a fixed chunk size,
//    writing per-element results or per-chunk Intents applied serially in order
//  - so the same seed gives the same history on any number of threads.
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "core/hash.h"
#include "core/jobs.h"
#include "core/scheduler.h"
#include "world/world.h"

namespace sim8 {

constexpr int64_t kStartYear = -9999;   // 10,000 BCE
constexpr uint32_t kSaveVersion = 1;

struct ClimateParams {
    // Slow regional drift (design doc: "Variance design"): an AR(1) anomaly per
    // region with a ~150-year memory, clamped to +-2 C and +-20% rainfall.
    double memory_years = 150.0;
    double temp_sigma = 0.6;      // C, long-run standard deviation
    double precip_sigma = 0.08;   // in log space (~8%)
    double temp_limit = 2.0;
    double precip_limit = 0.20;
    double strength = 1.0;        // 0 = "Earth as it was"
};

struct SimState {
    int64_t tick = 0;             // months since kStartYear began
    uint64_t seed = 0;

    // climate (per region drift, per cell current values)
    std::vector<float> drift_temp, drift_precip;      // per region
    std::vector<float> temp, precip;                  // per cell, current year
    std::vector<float> land, ice;                     // per cell, current year
    float sea_level = 0;
};

class Simulation {
public:
    Simulation(const World& world, uint64_t seed, int threads, ClimateParams climate = {});

    void step();                              // one month
    void run_years(int years);
    int64_t tick() const { return state_.tick; }
    int64_t year() const { return kStartYear + state_.tick / 12; }
    int month() const { return int(state_.tick % 12); }

    uint64_t hash() const;
    void save(const std::string& path) const;
    void load(const std::string& path);

    const World& world() const { return world_; }
    const SimState& state() const { return state_; }
    const Scheduler& scheduler() const { return scheduler_; }
    JobSystem& jobs() { return jobs_; }

    // Extra systems (tests, later phases). hash_extra lets them join the state hash.
    void add_system(const std::string& name, int period, int phase, std::function<void()> fn) {
        scheduler_.add(name, period, phase, std::move(fn));
    }
    std::function<void(Hasher&)> hash_extra;

private:
    void climate_year();

    const World& world_;
    JobSystem jobs_;
    Scheduler scheduler_;
    ClimateParams climate_;
    SimState state_;
};

}  // namespace sim8
