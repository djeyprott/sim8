#include "core/dmath.h"
#include "sim/simulation.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "core/binio.h"
#include "core/hash.h"
#include "core/rng.h"
#include "sim/stats.h"

namespace sim8 {

namespace {
constexpr char kSaveMagic[8] = {'S', 'I', 'M', '8', 'S', 'A', 'V', 'E'};
constexpr size_t kCellChunk = 2048;
constexpr size_t kRegionChunk = 64;
constexpr double kEarthRadiusKm = 6371.0;

// Power-law magnitude >= 1 (Pareto with exponent alpha), capped.
double pareto(Rng& rng, double alpha, double cap) {
    double u = 1.0 - rng.uniform();   // (0, 1]
    return std::min(dm::pow(u, -1.0 / alpha), cap);
}
}  // namespace

Simulation::Simulation(const World& world, uint64_t seed, int threads, ClimateParams climate,
                       PopulationParams population)
    : world_(world), jobs_(threads), climate_(climate), palette_(world), pop_(population), species_(world) {
    state_.seed = seed;
    river_q_.assign(world.n, 0.0f);
    farm_.river_flow = river_q_.data();   // (river_q_ is never resized)
    climate_init();
    // The clock counts days; these systems settle a whole year (or more) at once, on its last day.
    constexpr int Y = kDaysPerYear;
    scheduler_.add("climate", Y, 0, [this] { climate_year(); });
    scheduler_.add("population", Y, 0, [this] { population_year(); });
    scheduler_.add("raids", Y, 0, [this] { raids_year(); });
    scheduler_.add("polities", Y, 1, [this] { polity_year(); });            // 1 January; borders move on their days
    scheduler_.add("borders", 1, 0, [this] {
        apply_border_changes(false);
        apply_realm_changes(false);
    });
    scheduler_.add("technology", Y, 0, [this] { tech_year(); });
    scheduler_.add("culture", 5 * Y, 0, [this] { culture_step(); });     // every 5 years
    scheduler_.add("statistics", 10 * Y, 0, [this] { stats_step(); });   // every 10 years
    climate_year();      // the climate of the first year
    population_init();   // people at 10,000 BCE
    polity_init();
    tech_init();
}

uint32_t Simulation::log_event(const Event& e0) {
    // Its date. The yearly systems settle a whole year at once, so each event is given a day within
    // that year: hunger and its flights after the harvest fails, raids and wars in the campaigning
    // season, anything else at any time; and never before a cause from the same year.
    Event e = e0;
    const uint32_t index = uint32_t(state_.events.size());
    Rng rng(state_.seed, SYS_DATES, index, 0);
    int lo = 0, hi = kDaysPerYear - 1;
    switch (e.type) {
        case EV_FAMINE: lo = 150; break;
        case EV_MIGRATION: lo = 120; break;
        case EV_RAID: case EV_WAR: case EV_FEUD_BEGINS: lo = 60; hi = 300; break;
        case EV_WAR_DECLARED: lo = 50; hi = 150; break;   // in spring, for a summer's campaign
        default: break;
    }
    int day = lo + int(rng.below(uint32_t(hi - lo + 1)));
    if (forced_day_ >= 0) {   // a war's month sets its own dates
        e.day = uint16_t(forced_day_);
        state_.events.push_back(e);
        note_event(index);
        return index + 1;
    }
    auto after = [&](uint32_t cause) {
        if (!cause || cause > state_.events.size()) return;
        const Event& c = state_.events[cause - 1];
        if (c.year == e.year) day = std::max(day, std::min(int(c.day) + 1 + int(rng.below(20)), kDaysPerYear - 1));
    };
    after(e.cause);
    const uint32_t off = e.more >> 4, cnt = e.more & 15;
    for (uint32_t k = 0; k < cnt && off + k < state_.cause_pool.size(); ++k) after(state_.cause_pool[off + k].event);
    e.day = uint16_t(day);
    state_.events.push_back(e);
    note_event(index);
    return index + 1;
}

uint32_t Simulation::log_event(Event e, std::vector<CauseLink> causes) {
    causes.erase(std::remove_if(causes.begin(), causes.end(), [](const CauseLink& c) { return c.event == 0; }), causes.end());
    std::stable_sort(causes.begin(), causes.end(), [](const CauseLink& a, const CauseLink& b) { return a.weight > b.weight; });
    e.cause = causes.empty() ? 0 : causes[0].event;
    e.more = 0;
    if (causes.size() > 1) {   // all of them, with their weights, go in the pool (the main one first)
        const size_t k = std::min<size_t>(causes.size(), 15);
        e.more = uint32_t(state_.cause_pool.size()) << 4 | uint32_t(k);
        state_.cause_pool.insert(state_.cause_pool.end(), causes.begin(), causes.begin() + ptrdiff_t(k));
    }
    return log_event(e);
}

void Simulation::stats_step() {
    StatRow r;
    r.year = int32_t(year());
    const Groups& G = state_.groups;
    for (size_t g = 0; g < G.slots(); ++g) {
        const float p = G.pop[g];
        if (p <= 0) continue;
        r.pop += p;
        const uint32_t c = G.cell[g];
        r.continent[continent_of(world_.lat[c], world_.lon[c])] += p;
        r.livelihood[G.livelihood[g] & 3] += p;
    }
    for (const Culture& cu : state_.cultures) r.cultures += cu.pop > 0;
    for (const Language& l : state_.languages) r.languages += l.speakers > 0;
    for (const Settlement& st : state_.settlements) r.settlements += float(st.alive);
    r.sea_level = state_.global.sea_level;
    r.glacial = state_.global.glacial;
    r.monsoon = state_.global.monsoon;
    for (const Polity& p : state_.polities) {
        if (p.flags & PF_ENDED) continue;
        r.polities += 1;
        r.states += p.level >= 3;
        r.ruled_pop += p.pop;
        r.ruled_area += p.area;
    }
    state_.stats.push_back(r);
    if ((year() - kStartYear) % 100 != 0) return;
    for (size_t i = 0; i < state_.cultures.size(); ++i)
        if (state_.cultures[i].pop >= 200) state_.entity_stats.push_back({1, uint32_t(i), r.year, state_.cultures[i].pop});
    for (size_t i = 0; i < state_.settlements.size(); ++i)
        if (state_.settlements[i].alive) state_.entity_stats.push_back({3, uint32_t(i), r.year, state_.settlements[i].pop});
    for (size_t i = 0; i < state_.languages.size(); ++i)
        if (state_.languages[i].speakers >= 100) state_.entity_stats.push_back({2, uint32_t(i), r.year, state_.languages[i].speakers});
    for (size_t i = 0; i < state_.polities.size(); ++i)
        if (!(state_.polities[i].flags & PF_ENDED) && state_.polities[i].pop > 0)
            state_.entity_stats.push_back({7, uint32_t(i), r.year, state_.polities[i].pop});
}

void Simulation::climate_init() {
    const World& w = world_;
    int regions = w.regions();
    state_.drift_temp.assign(regions, 0.0f);
    state_.drift_precip.assign(regions, 0.0f);
    state_.temp.assign(w.n, 0.0f);
    state_.precip.assign(w.n, 0.0f);
    state_.land.assign(w.n, 0.0f);
    state_.ice.assign(w.n, 0.0f);
    state_.climate_cause.assign(w.n, 0);

    // The global dials start where Earth was in 10,000 BCE.
    GlobalClimate& G = state_.global;
    const double start = double(kStartYear);
    G.glacial = earth_glacial(start);
    G.random_glacial = 0;
    G.monsoon = G.random_monsoon = earth_monsoon(start);
    G.sea_level = w.sea_level_at(start);
    G.logged_sea_level = 10.0f * std::floor(G.sea_level / 10.0f);

    for (uint32_t c = 0; c < w.n; ++c) {
        if (w.cflg[c] & 2u) volcano_cells_.push_back(c);
        if (w.rgid[c] >= 0) landish_cells_.push_back(c);
    }

    // Linked oscillations: pairs of regions at least 3,000 km apart.
    std::vector<double> cx(regions, 0), cy(regions, 0), cz(regions, 0);
    for (uint32_t c = 0; c < w.n; ++c) {
        int32_t r = w.rgid[c];
        if (r < 0) continue;
        cx[r] += w.pos[3 * c];
        cy[r] += w.pos[3 * c + 1];
        cz[r] += w.pos[3 * c + 2];
    }
    for (int r = 0; r < regions; ++r) {
        double l = std::sqrt(cx[r] * cx[r] + cy[r] * cy[r] + cz[r] * cz[r]);
        if (l > 0) { cx[r] /= l; cy[r] /= l; cz[r] /= l; }
    }
    const double min_cos = dm::cos(3000.0 / kEarthRadiusKm);
    for (int i = 0; i < climate_.oscillator_pairs && regions > 1; ++i) {
        Rng rng(state_.seed, SYS_OSCILLATION, uint64_t(i), 0);
        Oscillator o;
        for (int tries = 0; tries < 64; ++tries) {
            o.region_a = int32_t(rng.below(uint32_t(regions)));
            o.region_b = int32_t(rng.below(uint32_t(regions)));
            double d = cx[o.region_a] * cx[o.region_b] + cy[o.region_a] * cy[o.region_b] + cz[o.region_a] * cz[o.region_b];
            if (o.region_a != o.region_b && d < min_cos) break;
        }
        state_.oscillators.push_back(o);
    }
}

void Simulation::global_climate_year() {
    const int64_t yr = this->year();
    const double year = double(yr);
    const double s = climate_.strength;
    GlobalClimate& G = state_.global;
    if (s <= 0) {   // "Earth as it was": the real sequence
        G.glacial = earth_glacial(year);
        G.monsoon = earth_monsoon(year);
        G.sea_level = world_.sea_level_at(year);
    } else {
        const double pull = std::clamp(climate_.earth_likeness, 0.0, 1.0), freedom = 1.0 - pull;
        Rng rng(state_.seed, SYS_GLOBAL_CLIMATE, 0, yr);
        auto wander = [&](float& v, double memory, double mean, double sigma, double lo, double hi) {
            const double phi = dm::exp(-1.0 / memory);
            v = float(std::clamp(mean + phi * (v - mean) + std::sqrt(1 - phi * phi) * sigma * rng.normal(), lo, hi));
        };
        // The random part is a slow departure from Earth's own path (warmer or colder), not a different
        // average climate: a less Earth-like game wanders further from Earth, but not always colder.
        wander(G.random_glacial, climate_.random_glacial_memory, 0.0, climate_.random_glacial_sigma, -0.5, 0.5);
        wander(G.random_monsoon, climate_.random_monsoon_memory, climate_.random_monsoon_mean,
               climate_.random_monsoon_sigma, -0.3, 1.3);
        // Abrupt shifts: decades to switch, centuries to a millennium to last.
        if (G.shift != 0 && yr >= G.shift_end) G.shift = 0;
        if (G.shift == 0 && rng.uniform() < climate_.shift_rate * (0.5 + 1.5 * freedom) * s) {
            const bool cold = rng.uniform() < 0.6;
            // Deglaciation can flip hard (Younger Dryas); a settled interglacial wobbles (the 8.2 ka event).
            const bool settled = earth_glacial(year) >= 0.9;
            const float size = float(settled ? 0.04 + 0.12 * rng.uniform() : 0.15 + 0.30 * rng.uniform());
            const int len = int(150 + 1150 * rng.uniform());
            G.shift = cold ? -size : size;
            G.shift_end = int32_t(yr) + len;
            Event e;
            e.year = int32_t(yr);
            e.type = EV_CLIMATE_SHIFT;
            e.amount = G.shift;
            e.culture = uint32_t(len);
            G.shift_event = log_event(e);
        }
        const float tg = float(std::clamp(earth_glacial(year) + freedom * G.random_glacial + G.shift, 0.0, 1.0));
        const float tm = float(pull * earth_monsoon(year) + freedom * G.random_monsoon);
        G.glacial += (tg - G.glacial) * float(1.0 - dm::exp(-1.0 / climate_.glacial_response_years)) +
                     float(0.01 * s * rng.normal());
        G.glacial = std::clamp(G.glacial, 0.0f, 1.0f);
        G.monsoon += (tm - G.monsoon) * float(1.0 - dm::exp(-1.0 / climate_.monsoon_response_years)) +
                     float(0.01 * s * rng.normal());
        G.monsoon = std::clamp(G.monsoon, -0.3f, 1.3f);
        // Ice volume follows the glacial dial: melting is fast, growth is slow.
        const float eq = equilibrium_sea_level(G.glacial);
        const double tau = eq > G.sea_level ? climate_.ice_melt_years : climate_.ice_growth_years;
        G.sea_level += (eq - G.sea_level) * float(1.0 - dm::exp(-1.0 / tau));
        G.sea_level = std::clamp(G.sea_level, -160.0f, 0.0f);
    }
    // Sea level passing a 10 m step goes in the log.
    const float level = 10.0f * std::floor(G.sea_level / 10.0f);
    while (level > G.logged_sea_level || level < G.logged_sea_level) {
        const bool rising = level > G.logged_sea_level;
        G.logged_sea_level += rising ? 10.0f : -10.0f;
        Event e;
        e.year = int32_t(yr);
        e.type = EV_SEA_LEVEL;
        e.amount = rising ? G.logged_sea_level : G.logged_sea_level + 10.0f;
        e.amount2 = rising ? 1.0f : -1.0f;
        e.cause = rising ? 0 : G.shift_event * (G.shift < 0);
        log_event(e);
    }
    state_.hist_glacial.push_back(G.glacial);
    state_.hist_monsoon.push_back(G.monsoon);
    state_.hist_sea.push_back(G.sea_level);
}

World::Climate Simulation::baseline_climate(uint32_t c) const {
    if (climate_.strength <= 0) return world_.climate_at(c, double(year()));
    return palette_.at(c, state_.global.glacial, state_.global.monsoon);
}

void Simulation::climate_year() {
    const World& w = world_;
    const int64_t yr = this->year();
    const double year = double(yr);
    const double s = climate_.strength;
    global_climate_year();
    // Less Earth-like games also get wilder regional climate.
    const double freedom = s > 0 ? 1.0 - std::clamp(climate_.earth_likeness, 0.0, 1.0) : 0.0;
    const double temp_limit = climate_.temp_limit * (1 + 0.5 * freedom);
    const double precip_limit = climate_.precip_limit * (1 + 0.75 * freedom);

    // 1. Slow regional drift: one stream per (region, year), so any thread order gives the same values.
    const double phi = dm::exp(-1.0 / climate_.memory_years);
    const double innov = std::sqrt(1.0 - phi * phi);
    const size_t regions = state_.drift_temp.size();
    std::vector<float> weather_t(regions), weather_p(regions), osc(regions, 0.0f);
    jobs_.parallel_for(regions, kRegionChunk, [&](size_t b, size_t e, size_t) {
        for (size_t r = b; r < e; ++r) {
            Rng rng(state_.seed, SYS_CLIMATE, r, yr);
            double t = phi * state_.drift_temp[r] + innov * climate_.temp_sigma * rng.normal();
            double p = phi * state_.drift_precip[r] + innov * climate_.precip_sigma * rng.normal();
            state_.drift_temp[r] = float(std::clamp(t, -temp_limit, temp_limit));
            state_.drift_precip[r] = float(std::clamp(p, -precip_limit, precip_limit));
            // 2. This year's weather
            Rng wx(state_.seed, SYS_WEATHER, r, yr);
            weather_t[r] = float(climate_.weather_temp_sigma * wx.normal());
            weather_p[r] = float(climate_.weather_precip_sigma * wx.normal());
        }
    });

    // 3. Linked oscillations
    {
        const double ophi = dm::exp(-1.0 / climate_.oscillator_memory_years);
        const double oin = std::sqrt(1.0 - ophi * ophi);
        for (size_t i = 0; i < state_.oscillators.size(); ++i) {
            Oscillator& o = state_.oscillators[i];
            Rng rng(state_.seed, SYS_OSCILLATION, i, yr);
            o.value = float(ophi * o.value + oin * climate_.oscillator_sigma * rng.normal());
            if (size_t(o.region_a) < regions) osc[o.region_a] += o.value;
            if (size_t(o.region_b) < regions) osc[o.region_b] -= o.value;
        }
    }

    // 4. Megadroughts and wet eras: retire finished ones, maybe start one (power-law sizes).
    state_.droughts.erase(std::remove_if(state_.droughts.begin(), state_.droughts.end(),
                                         [&](const Drought& d) { return yr >= d.start + d.length; }),
                          state_.droughts.end());
    if (s > 0 && !landish_cells_.empty()) {
        Rng rng(state_.seed, SYS_DROUGHT, 0, yr);
        if (rng.uniform() < climate_.drought_rate * (1 + freedom)) {
            double m = pareto(rng, 1.5, 10.0);
            Drought d;
            d.cell = landish_cells_[rng.below(uint32_t(landish_cells_.size()))];
            d.radius_km = float(250.0 * std::sqrt(m));
            bool wet = rng.uniform() < 0.3;
            d.severity = float((wet ? 1.0 : -1.0) * 0.12 * dm::pow(m, 0.4));
            d.start = int32_t(yr);
            d.length = int32_t(8 + 10.0 * dm::pow(m, 0.8) * (0.5 + rng.uniform()));
            Event e;
            e.year = int32_t(yr);
            e.type = wet ? EV_WET_ERA : EV_DROUGHT;
            e.cell = d.cell;
            e.amount = d.severity;
            e.amount2 = d.radius_km;
            e.culture = uint32_t(d.length);
            d.event = log_event(e);
            state_.droughts.push_back(d);
        }
    }

    // 5. Volcanic winters: last three years.
    state_.eruptions.erase(std::remove_if(state_.eruptions.begin(), state_.eruptions.end(),
                                          [&](const Eruption& v) { return yr >= v.year + 3; }),
                           state_.eruptions.end());
    if (s > 0 && !volcano_cells_.empty()) {
        Rng rng(state_.seed, SYS_VOLCANO, 0, yr);
        if (rng.uniform() < climate_.volcano_rate) {
            Eruption v;
            v.cell = volcano_cells_[rng.below(uint32_t(volcano_cells_.size()))];
            v.cooling = float(std::min(0.25 * dm::pow(pareto(rng, 1.3, 40.0), 0.8), 2.5));
            v.year = int32_t(yr);
            if (v.cooling >= 0.4f) {
                Event e;
                e.year = int32_t(yr);
                e.type = EV_VOLCANIC_WINTER;
                e.cell = v.cell;
                e.amount = v.cooling;
                v.event = log_event(e);
            }
            state_.eruptions.push_back(v);
        }
    }

    // Per-cell: baked climate + all layers, land and ice.
    state_.sea_level = state_.global.sea_level;
    struct Spot { float x, y, z, cos_r, r_km, eff; uint32_t event; };
    std::vector<Spot> spots;
    for (const Drought& d : state_.droughts) {
        double t = (year - d.start + 0.5) / std::max(1, d.length);
        double env = std::clamp(std::min(t / 0.2, (1.0 - t) / 0.2), 0.0, 1.0);
        spots.push_back({w.pos[3 * d.cell], w.pos[3 * d.cell + 1], w.pos[3 * d.cell + 2],
                         float(dm::cos(d.radius_km / kEarthRadiusKm)), d.radius_km, float(d.severity * env), d.event});
    }
    struct Winter { float lat, cooling; uint32_t event; };
    std::vector<Winter> winters;
    for (const Eruption& v : state_.eruptions) {
        float k = yr == v.year ? 1.0f : yr == v.year + 1 ? 0.5f : 0.2f;
        winters.push_back({w.lat[v.cell], v.cooling * k, v.event});
    }
    const float tl = float(climate_.total_temp_limit * (1 + 0.5 * freedom));
    const float pl = float(climate_.total_precip_limit * (1 + 0.5 * freedom));
    const bool replay = s <= 0;
    jobs_.parallel_for(w.n, kCellChunk, [&](size_t b, size_t e, size_t) {
        for (size_t c = b; c < e; ++c) {
            int32_t r = w.rgid[c];
            if (r < 0 && !replay) {   // open ocean at every sea level: nobody lives there, keep it cheap
                state_.temp[c] = w.tmea[(w.cyrs.size() - 1) * w.n + c] / 100.0f;
                state_.precip[c] = w.pann[(w.cyrs.size() - 1) * w.n + c];
                state_.climate_cause[c] = 0;
                state_.land[c] = 0.0f;
                state_.ice[c] = w.ice_at_sea_level(uint32_t(c), state_.sea_level);
                continue;
            }
            auto cl = replay ? w.climate_at(uint32_t(c), year)
                             : palette_.at(uint32_t(c), state_.global.glacial, state_.global.monsoon);
            float dt = 0, dp = 0, worst = 0;
            uint32_t cause = 0;
            if (r >= 0) {
                dt = state_.drift_temp[r] + weather_t[r];
                dp = state_.drift_precip[r] + weather_p[r] + osc[r];
            }
            const float px = w.pos[3 * c], py = w.pos[3 * c + 1], pz = w.pos[3 * c + 2];
            for (const Spot& sp : spots) {
                float dot = px * sp.x + py * sp.y + pz * sp.z;
                if (dot <= sp.cos_r) continue;
                float d = float(dm::acos(std::min(1.0f, dot)) * kEarthRadiusKm) / sp.r_km;
                float k = (1 - d * d) * (1 - d * d);
                float eff = sp.eff * k;
                dp += eff;
                if (-eff > worst && -eff > 0.05f) { worst = -eff; cause = sp.event; }
            }
            for (const Winter& v : winters) {
                bool same = (v.lat >= 0) == (w.lat[c] >= 0) || std::fabs(v.lat) < 20.0f;
                float cool = v.cooling * (same ? 1.0f : 0.3f);
                dt -= cool;
                dp -= 0.04f * cool;
                if (v.event && cool * 0.08f > worst && cool >= 0.4f) { worst = cool * 0.08f; cause = v.event; }
            }
            dt = std::clamp(float(s) * dt, -tl, tl);
            dp = std::clamp(float(s) * dp, -pl, pl);
            state_.temp[c] = cl.temp + dt;
            state_.precip[c] = cl.precip * dm::exp(dp);
            state_.climate_cause[c] = s > 0 ? cause : 0;
            state_.land[c] = w.land_fraction(uint32_t(c), state_.sea_level);
            state_.ice[c] = replay ? w.ice_at(uint32_t(c), year) : w.ice_at_sea_level(uint32_t(c), state_.sea_level);
        }
    });
    rivers_year();
}

// River flow (design doc: "Rivers that carry water"): runoff from each cell's climate this year, its warmth's
// seasonal swing from the climate snapshots, summed down the river network from source to mouth (the bake's
// discharge_m3s). Droughts dry the rivers that drain them.
void Simulation::rivers_year() {
    const World& w = world_;
    const bool replay = climate_.strength <= 0;
    const double year = double(this->year());
    constexpr double kSecondsPerYear = 365.25 * 86400;
    jobs_.parallel_for(w.n, kCellChunk, [&](size_t b, size_t e, size_t) {
        for (size_t c = b; c < e; ++c) {
            if (state_.land[c] <= 0.0f) { river_q_[c] = 0.0f; continue; }
            const float amp = replay ? w.climate_at(uint32_t(c), year).amp
                                     : palette_.at(uint32_t(c), state_.global.glacial, state_.global.monsoon).amp;
            const double mm = runoff_mm(state_.temp[c], amp, state_.precip[c]);
            river_q_[c] = float(mm / 1000.0 * double(w.area[c]) * double(state_.land[c]) * 1e6 / kSecondsPerYear);
        }
    });
    for (int32_t c : w.topo) {
        const int32_t d = w.down[size_t(c)];
        if (d >= 0) river_q_[size_t(d)] += river_q_[size_t(c)];
    }
}

void Simulation::step() {
    ++state_.tick;
    scheduler_.tick(state_.tick);
}

void Simulation::run_days(int64_t days) {
    for (int64_t i = 0; i < days; ++i) step();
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
    h.vec(state_.climate_cause);
    h.value(state_.sea_level);
    h.value(state_.global);
    h.vec(state_.hist_glacial);
    h.vec(state_.hist_monsoon);
    h.vec(state_.hist_sea);
    h.vec(state_.droughts);
    h.vec(state_.eruptions);
    h.vec(state_.oscillators);
    const Groups& g = state_.groups;
    h.vec(g.cell);
    h.vec(g.culture);
    h.vec(g.pop);
    h.vec(g.stores);
    h.vec(g.stress);
    h.vec(g.livelihood);
    h.vec(g.staple);
    h.vec(g.known);
    h.vec(g.last_famine);
    h.vec(g.language);
    h.vec(g.dev);
    h.vec(g.free);
    h.vec(g.bond);
    h.vec(g.tribe);
    h.vec(g.faith);
    h.vec(state_.cultures);
    h.vec(state_.capacity);
    h.vec(state_.settled_landmass);
    h.vec(state_.dom_progress);
    h.value(state_.world_domesticated);
    h.vec(state_.settlements);
    h.vec(state_.name_layers);
    h.vec(state_.town_tongue);
    h.vec(state_.town_tongue_since);
    h.vec(state_.culture_traits);
    h.vec(state_.languages);
    h.vec(state_.sound_changes);
    h.vec(state_.religions);
    h.vec(state_.events);
    h.vec(state_.cause_pool);
    h.vec(state_.dom_events);
    h.vec(state_.stats);
    h.vec(state_.entity_stats);
    h.vec(g.stress_ev);
    h.vec(g.stress_amt);
    h.vec(state_.grudges);
    h.vec(state_.raid_pressure);
    h.vec(state_.polities);
    h.vec(state_.figures);
    h.vec(state_.orgs);
    h.vec(state_.cell_owner);
    h.vec(state_.cell_control);
    h.vec(state_.governors);
    h.vec(state_.circumscription);
    h.vec(state_.rule_years);
    h.vec(state_.relations);
    h.vec(state_.border_changes);
    h.vec(state_.ruler_changes);
    h.vec(state_.wars);
    h.vec(state_.army_steps);
    h.vec(state_.market_stock);
    h.vec(state_.cell_market);
    h.vec(state_.cell_goods);
    h.vec(state_.trade_posts);
    h.vec(state_.court_luxury);
    h.vec(state_.toll_income);
    h.vec(state_.slave_law);
    h.vec(state_.slave_income);
    h.vec(state_.companies);
    h.vec(state_.tribes);
    h.vec(state_.provinces);
    h.vec(state_.cell_province);
    h.vec(state_.fees);
    h.vec(state_.private_wars);
    h.vec(state_.cell_castle);
    h.vec(state_.feudal_custom);
    h.vec(state_.cell_serf);
    h.vec(state_.serf_law);
    h.vec(state_.diseases);
    h.vec(state_.outbreaks);
    h.vec(state_.disease_slot);
    h.vec(state_.cell_exposed);
    h.vec(state_.cell_endemic);
    h.vec(state_.cell_infected);
    h.vec(state_.cell_sick_year);
    h.vec(state_.cell_met);
    h.vec(state_.polity_faith);
    h.vec(state_.faith_reached);
    h.vec(state_.realm_faith_share);
    h.vec(state_.faith_policy);
    h.vec(state_.cell_church);
    h.vec(state_.cell_fields);
    h.vec(state_.cell_cleared);
    h.vec(state_.cell_salt);
    h.vec(state_.cell_dole);
    h.vec(state_.cell_dole_room);
    h.vec(state_.cell_crowd);
    h.vec(state_.cell_road);
    h.vec(state_.cell_church_faith);
    h.vec(state_.cell_dues);
    h.vec(state_.cell_dues_bond);
    h.vec(state_.cell_paid);
    h.vec(state_.market_through);
    h.vec(state_.region_goods);
    h.vec(state_.region_hub);
    if (!state_.realm_plans.empty()) h.vec(state_.realm_plans);   // (empty on 31 December: year-end hashes unchanged)
    if (!state_.realm_shifts.empty()) h.vec(state_.realm_shifts);
    h.vec(g.tech);
    h.vec(state_.culture_tech);
    h.vec(state_.culture_tech_ev);
    h.vec(state_.org_tech);
    h.vec(state_.org_tech_ev);
    h.vec(state_.org_script);
    h.vec(state_.scripts);
    h.vec(state_.tech_first);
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
    w.put("CCAU", state_.climate_cause);
    w.put_value("SEAL", state_.sea_level);
    w.put_value("GCLM", state_.global);
    w.put("CSET", std::vector<double>{climate_.earth_likeness, climate_.strength});
    w.put("HGLA", state_.hist_glacial);
    w.put("HMON", state_.hist_monsoon);
    w.put("HSEA", state_.hist_sea);
    w.put("DRGT", state_.droughts);
    w.put("ERUP", state_.eruptions);
    w.put("OSCL", state_.oscillators);
    const Groups& g = state_.groups;
    w.put("GCEL", g.cell);
    w.put("GCUL", g.culture);
    w.put("GPOP", g.pop);
    w.put("GSTO", g.stores);
    w.put("GSTR", g.stress);
    w.put("GLIV", g.livelihood);
    w.put("GSTA", g.staple);
    w.put("GKNO", g.known);
    w.put("GLAN", g.language);
    w.put("GDEV", g.dev);
    w.put("GFAM", g.last_famine);
    w.put("GFRE", g.free);
    w.put("GBND", g.bond);
    w.put("GTRB", g.tribe);
    w.put("GFTH", g.faith);
    w.put("CULT", state_.cultures);
    w.put("CAPA", state_.capacity);
    w.put("SLND", state_.settled_landmass);
    w.put("DPRG", state_.dom_progress);
    w.put_value("WDOM", state_.world_domesticated);
    w.put("STLM", state_.settlements);
    w.put("NLAY", state_.name_layers);
    w.put("TTNG", state_.town_tongue);
    w.put("TTSN", state_.town_tongue_since);
    w.put("CTRT", state_.culture_traits);
    w.put("LANG", state_.languages);
    w.put("SNDC", state_.sound_changes);
    w.put("RELG", state_.religions);
    w.put("EVNT", state_.events);
    w.put("CPOL", state_.cause_pool);
    w.put("DEVT", state_.dom_events);
    w.put("STAT", state_.stats);
    w.put("ESTA", state_.entity_stats);
    w.put("GSEV", g.stress_ev);
    w.put("GSAM", g.stress_amt);
    w.put("GRDG", state_.grudges);
    w.put("RAID", state_.raid_pressure);
    w.put("PLTY", state_.polities);
    w.put("FIGS", state_.figures);
    w.put("ORGS", state_.orgs);
    w.put("COWN", state_.cell_owner);
    w.put("CCTL", state_.cell_control);
    w.put("GOVS", state_.governors);
    w.put("CIRC", state_.circumscription);
    w.put("RULE", state_.rule_years);
    w.put("RELS", state_.relations);
    w.put("BRDR", state_.border_changes);
    w.put("RLCH", state_.ruler_changes);
    w.put("WARS", state_.wars);
    w.put("ARMY", state_.army_steps);
    w.put("MKTS", state_.market_stock);
    w.put("CMKT", state_.cell_market);
    w.put("CGDS", state_.cell_goods);
    w.put("TPST", state_.trade_posts);
    w.put("CLUX", state_.court_luxury);
    w.put("TOLL", state_.toll_income);
    w.put("SLAW", state_.slave_law);
    w.put("SINC", state_.slave_income);
    w.put("MERC", state_.companies);
    w.put("TRIB", state_.tribes);
    w.put("PROV", state_.provinces);
    w.put("CPRV", state_.cell_province);
    w.put("FEES", state_.fees);
    w.put("PWAR", state_.private_wars);
    w.put("CCST", state_.cell_castle);
    w.put("FCUS", state_.feudal_custom);
    w.put("CSRF", state_.cell_serf);
    w.put("SRFL", state_.serf_law);
    w.put("DISE", state_.diseases);
    w.put("OUTB", state_.outbreaks);
    w.put("DSLT", state_.disease_slot);
    w.put("CEXP", state_.cell_exposed);
    w.put("CEND", state_.cell_endemic);
    w.put("CINF", state_.cell_infected);
    w.put("CSKY", state_.cell_sick_year);
    w.put("CMET", state_.cell_met);
    w.put("PFTH", state_.polity_faith);
    w.put("FRCH", state_.faith_reached);
    w.put("RFSH", state_.realm_faith_share);
    w.put("FPOL", state_.faith_policy);
    w.put("CCHU", state_.cell_church);
    w.put("CFLD", state_.cell_fields);
    w.put("CCLR", state_.cell_cleared);
    w.put("CSLT", state_.cell_salt);
    w.put("CDOL", state_.cell_dole);
    w.put("CDLR", state_.cell_dole_room);
    w.put("CCRW", state_.cell_crowd);
    w.put("ROAD", state_.cell_road);
    w.put("CCHF", state_.cell_church_faith);
    w.put("CDUE", state_.cell_dues);
    w.put("CDUB", state_.cell_dues_bond);
    w.put("CPAI", state_.cell_paid);
    w.put("MTHR", state_.market_through);
    w.put("RGDS", state_.region_goods);
    w.put("RHUB", state_.region_hub);
    w.put("RPLN", state_.realm_plans);
    w.put("RSHF", state_.realm_shifts);
    w.put("GTEC", g.tech);
    w.put("CTEC", state_.culture_tech);
    w.put("CTEV", state_.culture_tech_ev);
    w.put("OTEC", state_.org_tech);
    w.put("OTEV", state_.org_tech_ev);
    w.put("OSCR", state_.org_script);
    w.put("SCRP", state_.scripts);
    w.put("TFST", state_.tech_first);
    w.write(path, kSaveMagic, kSaveVersion);
}

void Simulation::load(const std::string& path) {
    SectionReader r(path, kSaveMagic, kSaveVersion);
    dom_scanned_ = 0;   // the species' bred-for latitudes are rebuilt from the loaded chronicle
    for (auto& o : dom_origins_) o.clear();
    if (r.version < kSaveVersion)
        throw std::runtime_error("this save is from an older version of sim8");
    if (r.get_value<uint64_t>("WRLD") != world_.file_hash)
        throw std::runtime_error("this save was made with a different world file");
    SimState s;
    s.tick = r.get_value<int64_t>("TICK");
    s.seed = r.get_value<uint64_t>("SEED");
    s.drift_temp = r.get<float>("CLDT");
    s.drift_precip = r.get<float>("CLDP");
    s.temp = r.get<float>("CTEM");
    s.precip = r.get<float>("CPRE");
    s.land = r.get<float>("LAND");
    s.ice = r.get<float>("ICEC");
    s.climate_cause = r.get<uint32_t>("CCAU");
    s.sea_level = r.get_value<float>("SEAL");
    s.global = r.get_value<GlobalClimate>("GCLM");
    s.hist_glacial = r.get<float>("HGLA");
    s.hist_monsoon = r.get<float>("HMON");
    s.hist_sea = r.get<float>("HSEA");
    s.droughts = r.get<Drought>("DRGT");
    s.eruptions = r.get<Eruption>("ERUP");
    s.oscillators = r.get<Oscillator>("OSCL");
    s.groups.cell = r.get<uint32_t>("GCEL");
    s.groups.culture = r.get<uint32_t>("GCUL");
    s.groups.pop = r.get<float>("GPOP");
    s.groups.stores = r.get<float>("GSTO");
    s.groups.stress = r.get<float>("GSTR");
    s.groups.livelihood = r.get<uint8_t>("GLIV");
    s.groups.staple = r.get<int8_t>("GSTA");
    s.groups.known = r.get<uint64_t>("GKNO");
    s.groups.language = r.get<uint32_t>("GLAN");
    s.groups.dev = r.get<float>("GDEV");
    s.groups.last_famine = r.get<uint32_t>("GFAM");
    s.groups.free = r.get<uint32_t>("GFRE");
    s.groups.bond = r.get<uint8_t>("GBND");
    s.groups.tribe = r.get<uint32_t>("GTRB");
    s.groups.faith = r.get<uint32_t>("GFTH");
    s.cultures = r.get<Culture>("CULT");
    s.capacity = r.get<float>("CAPA");
    s.settled_landmass = r.get<uint8_t>("SLND");
    s.dom_progress = r.get<float>("DPRG");
    s.world_domesticated = r.get_value<uint64_t>("WDOM");
    s.settlements = r.get<Settlement>("STLM");
    if (r.has("NLAY")) s.name_layers = r.get<NameLayer>("NLAY");
    if (r.has("TTNG")) s.town_tongue = r.get<uint32_t>("TTNG");
    if (r.has("TTSN")) s.town_tongue_since = r.get<int32_t>("TTSN");
    s.culture_traits = r.get<float>("CTRT");
    s.languages = r.get<Language>("LANG");
    s.sound_changes = r.get<SoundChange>("SNDC");
    s.religions = r.get<Religion>("RELG");
    s.events = r.get<Event>("EVNT");
    s.cause_pool = r.get<CauseLink>("CPOL");
    s.dom_events = r.get<uint32_t>("DEVT");
    s.stats = r.get<StatRow>("STAT");
    s.entity_stats = r.get<EntityStat>("ESTA");
    s.groups.stress_ev = r.get<uint32_t>("GSEV");
    s.groups.stress_amt = r.get<float>("GSAM");
    s.grudges = r.get<Grudge>("GRDG");
    s.raid_pressure = r.get<float>("RAID");
    s.polities = r.get<Polity>("PLTY");
    s.figures = r.get<Figure>("FIGS");
    s.orgs = r.get<Organization>("ORGS");
    s.cell_owner = r.get<uint32_t>("COWN");
    s.cell_control = r.get<float>("CCTL");
    s.governors = r.get<uint32_t>("GOVS");
    s.circumscription = r.get<float>("CIRC");
    s.rule_years = r.get<float>("RULE");
    s.relations = r.get<Relation>("RELS");
    s.border_changes = r.get<BorderChange>("BRDR");
    s.ruler_changes = r.get<RulerChange>("RLCH");
    if (r.has("WARS")) s.wars = r.get<War>("WARS");
    if (r.has("ARMY")) s.army_steps = r.get<ArmyStep>("ARMY");
    if (r.has("MKTS")) s.market_stock = r.get<float>("MKTS");
    if (r.has("CMKT")) s.cell_market = r.get<int32_t>("CMKT");
    if (r.has("CGDS")) s.cell_goods = r.get<uint8_t>("CGDS");
    if (r.has("TPST")) s.trade_posts = r.get<TradePost>("TPST");
    if (r.has("CLUX")) s.court_luxury = r.get<float>("CLUX");
    if (r.has("TOLL")) s.toll_income = r.get<float>("TOLL");
    s.slave_law = r.get<uint8_t>("SLAW");
    s.slave_income = r.get<float>("SINC");
    s.companies = r.get<Company>("MERC");
    s.tribes = r.get<Tribe>("TRIB");
    s.provinces = r.get<Province>("PROV");
    s.cell_province = r.get<uint32_t>("CPRV");
    s.fees = r.get<Fee>("FEES");
    s.private_wars = r.get<PrivateWar>("PWAR");
    s.cell_castle = r.get<uint8_t>("CCST");
    s.feudal_custom = r.get<float>("FCUS");
    s.cell_serf = r.get<float>("CSRF");
    s.serf_law = r.get<uint8_t>("SRFL");
    s.diseases = r.get<Disease>("DISE");
    s.outbreaks = r.get<Outbreak>("OUTB");
    s.disease_slot = r.get<uint32_t>("DSLT");
    s.cell_exposed = r.get<uint64_t>("CEXP");
    s.cell_endemic = r.get<uint64_t>("CEND");
    s.cell_infected = r.get<uint64_t>("CINF");
    s.cell_sick_year = r.get<int32_t>("CSKY");
    s.cell_met = r.get<uint64_t>("CMET");
    s.polity_faith = r.get<uint32_t>("PFTH");
    s.faith_reached = r.get<uint64_t>("FRCH");
    s.realm_faith_share = r.get<float>("RFSH");
    s.faith_policy = r.get<uint8_t>("FPOL");
    s.cell_church = r.get<float>("CCHU");
    s.cell_fields = r.get<float>("CFLD");
    if (r.has("CCLR")) s.cell_cleared = r.get<float>("CCLR");
    s.cell_salt = r.get<float>("CSLT");
    s.cell_dole = r.get<float>("CDOL");
    s.cell_dole_room = r.get<float>("CDLR");
    s.cell_crowd = r.get<float>("CCRW");
    s.cell_road = r.get<float>("ROAD");
    s.cell_church_faith = r.get<uint32_t>("CCHF");
    if (r.has("CDUE")) s.cell_dues = r.get<float>("CDUE");
    if (r.has("CDUB")) s.cell_dues_bond = r.get<float>("CDUB");
    if (r.has("CPAI")) s.cell_paid = r.get<float>("CPAI");
    if (r.has("MTHR")) s.market_through = r.get<float>("MTHR");
    if (r.has("RGDS")) s.region_goods = r.get<uint8_t>("RGDS");
    if (r.has("RHUB")) s.region_hub = r.get<int32_t>("RHUB");
    if (r.has("RPLN")) {
        s.realm_plans = r.get<RealmPlan>("RPLN");
        s.realm_shifts = r.get<RealmShift>("RSHF");
    }
    s.groups.tech = r.get<uint8_t>("GTEC");
    s.culture_tech = r.get<uint64_t>("CTEC");
    s.culture_tech_ev = r.get<uint32_t>("CTEV");
    s.org_tech = r.get<uint8_t>("OTEC");
    s.org_tech_ev = r.get<uint32_t>("OTEV");
    s.org_script = r.get<uint32_t>("OSCR");
    s.scripts = r.get<Script>("SCRP");
    s.tech_first = r.get<uint32_t>("TFST");
    std::vector<double> settings = r.get<double>("CSET");
    if (settings.size() >= 2) {   // the game's climate settings travel with the save
        climate_.earth_likeness = settings[0];
        climate_.strength = settings[1];
    }
    state_ = std::move(s);
    rivers_year();   // derived from the loaded climate
    reset_figure_indexes();
}

}  // namespace sim8
