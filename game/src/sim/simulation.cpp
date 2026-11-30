#include "sim/simulation.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "core/binio.h"
#include "core/hash.h"
#include "core/rng.h"

namespace sim8 {

namespace {
constexpr char kSaveMagic[8] = {'S', 'I', 'M', '8', 'S', 'A', 'V', 'E'};
constexpr size_t kCellChunk = 2048;
constexpr size_t kRegionChunk = 64;
}  // namespace

Simulation::Simulation(const World& world, uint64_t seed, int threads, ClimateParams climate)
    : world_(world), jobs_(threads), climate_(climate) {
    state_.seed = seed;
    int regions = world_.regions();
    state_.drift_temp.assign(regions, 0.0f);
    state_.drift_precip.assign(regions, 0.0f);
    state_.temp.assign(world_.n, 0.0f);
    state_.precip.assign(world_.n, 0.0f);
    state_.land.assign(world_.n, 0.0f);
    state_.ice.assign(world_.n, 0.0f);
    scheduler_.add("climate", 12, 0, [this] { climate_year(); });
    climate_year();   // initial state for year 0 of the game
}

void Simulation::climate_year() {
    const double year = double(this->year());
    const double phi = std::exp(-1.0 / climate_.memory_years);
    const double innov = std::sqrt(1.0 - phi * phi);
    const double s = climate_.strength;

    // regional drift: one stream per (region, year), so any thread order gives the same values
    const size_t regions = state_.drift_temp.size();
    jobs_.parallel_for(regions, kRegionChunk, [&](size_t b, size_t e, size_t) {
        for (size_t r = b; r < e; ++r) {
            Rng rng(state_.seed, SYS_CLIMATE, r, int64_t(year));
            double t = phi * state_.drift_temp[r] + innov * climate_.temp_sigma * rng.normal();
            double p = phi * state_.drift_precip[r] + innov * climate_.precip_sigma * rng.normal();
            state_.drift_temp[r] = float(std::clamp(t, -climate_.temp_limit, climate_.temp_limit));
            state_.drift_precip[r] = float(std::clamp(p, -climate_.precip_limit, climate_.precip_limit));
        }
    });

    state_.sea_level = world_.sea_level_at(year);
    jobs_.parallel_for(world_.n, kCellChunk, [&](size_t b, size_t e, size_t) {
        for (size_t c = b; c < e; ++c) {
            auto cl = world_.climate_at(uint32_t(c), year);
            int32_t r = world_.rgid[c];
            float dt = r >= 0 ? state_.drift_temp[r] : 0.0f;
            float dp = r >= 0 ? state_.drift_precip[r] : 0.0f;
            state_.temp[c] = cl.temp + float(s) * dt;
            state_.precip[c] = cl.precip * std::exp(float(s) * dp);
            state_.land[c] = world_.land_fraction(uint32_t(c), state_.sea_level);
            state_.ice[c] = world_.ice_at(uint32_t(c), year);
        }
    });
}

void Simulation::step() {
    ++state_.tick;
    scheduler_.tick(state_.tick);
}

void Simulation::run_years(int years) {
    for (int i = 0; i < years * 12; ++i) step();
}

uint64_t Simulation::hash() const {
    Hasher h;
    h.value(state_.tick);
    h.value(state_.seed);
    h.vec(state_.drift_temp);
    h.vec(state_.drift_precip);
    h.vec(state_.temp);
    h.vec(state_.precip);
    h.vec(state_.land);
    h.vec(state_.ice);
    h.value(state_.sea_level);
    if (hash_extra) hash_extra(h);
    return h.h;
}

void Simulation::save(const std::string& path) const {
    SectionWriter w;
    w.put_value("WRLD", world_.file_hash);
    w.put_value("TICK", state_.tick);
    w.put_value("SEED", state_.seed);
    w.put("CLDT", state_.drift_temp);
    w.put("CLDP", state_.drift_precip);
    w.put("CTEM", state_.temp);
    w.put("CPRE", state_.precip);
    w.put("LAND", state_.land);
    w.put("ICEC", state_.ice);
    w.put_value("SEAL", state_.sea_level);
    w.write(path, kSaveMagic, kSaveVersion);
}

void Simulation::load(const std::string& path) {
    SectionReader r(path, kSaveMagic, kSaveVersion);
    if (r.get_value<uint64_t>("WRLD") != world_.file_hash)
        throw std::runtime_error("this save was made with a different world file");
    state_.tick = r.get_value<int64_t>("TICK");
    state_.seed = r.get_value<uint64_t>("SEED");
    state_.drift_temp = r.get<float>("CLDT");
    state_.drift_precip = r.get<float>("CLDP");
    state_.temp = r.get<float>("CTEM");
    state_.precip = r.get<float>("CPRE");
    state_.land = r.get<float>("LAND");
    state_.ice = r.get<float>("ICEC");
    state_.sea_level = r.get_value<float>("SEAL");
}

}  // namespace sim8
