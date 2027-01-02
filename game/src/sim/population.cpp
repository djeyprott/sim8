// Population: forager groups, carrying capacity, growth and famine, drift and
// folk migrations, and the starting population of 10,000 BCE.
// (design doc: "Population and migration")
#include "core/dmath.h"
#include <algorithm>
#include <queue>
#include <bit>
#include <cmath>

#include "core/rng.h"
#include "sim/simulation.h"

namespace sim8 {

namespace {
constexpr size_t kCellChunk = 2048;
constexpr size_t kGroupChunk = 1024;
constexpr uint32_t kNone = 0xFFFFFFFFu;

struct Box { float lat0, lat1, lon0, lon1; };
// Landmasses with nobody on them in 10,000 BCE (design doc: "Starting conditions").
// Applied only to small landmasses, so a box never empties part of a continent.
const Box kEmptyAtStart[] = {
    {-26.5f, -11.5f, 42.5f, 51.0f},    // Madagascar
    {-13.0f, -11.0f, 43.0f, 45.5f},    // Comoros
    {-22.0f, -19.0f, 55.0f, 64.0f},    // Mascarenes
    {-10.0f, -3.0f, 46.0f, 56.5f},     // Seychelles
    {11.5f, 13.5f, 52.0f, 55.0f},      // Socotra
    {-48.0f, -33.0f, 165.0f, 180.0f},  // New Zealand
    {-60.0f, 30.0f, 165.5f, 180.0f},   // Remote Oceania (west of the dateline)
    {-60.0f, 30.0f, -180.0f, -120.0f}, // Remote Oceania (east of the dateline), Hawaii
    {62.0f, 68.0f, -25.0f, -12.0f},    // Iceland
    {61.0f, 63.0f, -8.0f, -6.0f},      // Faroes
    {58.0f, 84.0f, -74.0f, -10.0f},    // Greenland
    {36.0f, 40.5f, -32.0f, -24.0f},    // Azores
    {27.0f, 33.5f, -19.0f, -13.0f},    // Madeira, Canaries
    {14.0f, 17.5f, -26.0f, -22.0f},    // Cape Verde
    {32.0f, 33.0f, -65.5f, -64.0f},    // Bermuda
    {10.5f, 27.0f, -86.0f, -59.0f},    // Caribbean islands
    {-1.5f, 1.0f, -92.0f, -89.0f},     // Galapagos
    {-53.5f, -51.0f, -62.0f, -57.0f},  // Falklands
    {38.5f, 40.2f, 1.0f, 4.5f},        // Balearics
    {34.8f, 35.8f, 23.4f, 26.4f},      // Crete
    {34.5f, 35.8f, 32.0f, 34.7f},      // Cyprus
};
constexpr uint32_t kSmallLandmass = 2000;   // cells

// Where the people of 10,000 BCE are: one seed point per settled landmass.
struct Seed { float lat, lon; };
const Seed kSettledSeeds[] = {
    {5, 20},      // Africa
    {50, 80},     // Eurasia
    {-25, 135},   // Sahul (Australia and New Guinea)
    {40, -100},   // North America
    {-10, -60},   // South America
    {36, 138},    // Japan
    {-2, 115},    // Sunda / Borneo
    {7, 125},     // Philippines
    {-8, 160},    // Solomons
};
}  // namespace

float Simulation::cell_capacity(uint32_t c, bool* aquatic) const {
    const World& w = world_;
    const float ice = state_.ice[c];
    const float land = state_.land[c] * (1.0f - ice);
    if (aquatic) *aquatic = false;
    if (land < 0.02f || ice > 0.9f) return 0.0f;
    // Plant productivity (Miami model, g/m^2/yr) from this year's climate.
    const double T = state_.temp[c], P = std::max(0.0f, state_.precip[c]);
    const double npp = std::min(3000.0 * (1.0 - dm::exp(-0.000664 * P)), 3000.0 / (1.0 + dm::exp(1.315 - 0.119 * T)));
    const double x = npp / (npp + 900.0);
    const double terrestrial = pop_.terrestrial_density * x * std::sqrt(x);
    // Coasts: sea neighbours (not ice-covered), or the cell's own shore.
    int sea = 0;
    const int k = w.neighbour_count(c);
    for (int i = 0; i < k; ++i) {
        int32_t n = w.nbrs[6 * c + i];
        if (n >= 0 && state_.land[n] < 0.5f && state_.ice[n] < 0.5f) ++sea;
    }
    double coast = std::max(std::min(1.0, sea / 3.0), std::min(1.0, 2.0 * (1.0 - state_.land[c])));
    const double cold_sea = std::clamp((T + 10.0) / 20.0, 0.5, 1.0);
    const double coastal = pop_.coastal_density * coast * cold_sea;
    const double river = pop_.river_density * std::clamp(dm::log10(std::max(1.0f, w.upar[c]) / 1e4) / 2.0, 0.0, 1.0);
    if (aquatic) *aquatic = coastal + river > terrestrial;
    return float(w.area[c] * land * (terrestrial + coastal + river));
}

void Simulation::compute_capacity() {
    const uint32_t n = world_.n;
    state_.capacity.resize(n);
    if (state_.cell_fields.size() != n) state_.cell_fields.assign(n, 0.0f);
    if (state_.cell_cleared.size() != n) state_.cell_cleared.assign(n, 0.0f);
    if (state_.cell_salt.size() != n) state_.cell_salt.assign(n, 0.0f);
    cell_aquatic_.resize(n);
    jobs_.parallel_for(n, kCellChunk, [&](size_t b, size_t e, size_t) {
        for (size_t c = b; c < e; ++c) {
            bool aq = false;
            state_.capacity[c] = cell_capacity(uint32_t(c), &aq);
            cell_aquatic_[c] = aq ? LV_AQUATIC : LV_FORAGING;
        }
    });
}

const char* livelihood_name(uint8_t lv) {
    switch (lv) {
        case LV_FORAGING: return "foragers";
        case LV_AQUATIC: return "fishers and foragers";
        case LV_FARMING: return "farmers";
        case LV_HERDING: return "herders";
        default: return "?";
    }
}

namespace {
// What two groups know when they become one: the better of each.
// Two groups become one: each craft's skill is shared out by their numbers (a handful of newcomers who know a craft
// do not make a whole people masters of it; below a learner's grasp it is not passed on at all, and the people must
// learn it from teachers around them, technology.cpp). wd, ws: the people of each.
constexpr uint8_t kMergeGrasp = 50;   // skill a merged group must reach in a craft it lacked to hold it at all (as a learner)
inline void merge_tech(uint8_t* __restrict dst, const uint8_t* __restrict src, float wd, float ws) {
    const float sum = wd + ws;
    if (!(sum > 0)) return;
    const float fs = ws / sum;
    for (int k = 0; k < kMaxCommonTech; ++k) {
        if (src[k] <= dst[k]) continue;
        const float v = float(dst[k]) + fs * float(src[k] - dst[k]);
        if (v >= float(kMergeGrasp) || dst[k]) dst[k] = uint8_t(v + 0.5f);
    }
}
}  // namespace

uint32_t Simulation::new_group(uint32_t cell, uint32_t culture, float pop, uint8_t livelihood, uint64_t known,
                               uint32_t language, const float* dev, uint32_t from) {
    Groups& g = state_.groups;
    uint32_t i;
    if (!g.free.empty()) {
        i = g.free.back();
        g.free.pop_back();
    } else {
        i = uint32_t(g.pop.size());
        g.cell.push_back(0);
        g.culture.push_back(0);
        g.pop.push_back(0);
        g.stores.push_back(0);
        g.stress.push_back(0);
        g.livelihood.push_back(0);
        g.staple.push_back(-1);
        g.known.push_back(0);
        g.last_famine.push_back(0);
        g.language.push_back(0);
        g.bond.push_back(0);
        g.tribe.push_back(0);
        g.faith.push_back(0);
        g.dev.resize(g.dev.size() + kTraits, 0.0f);
        g.stress_ev.resize(g.stress_ev.size() + 3, 0);
        g.stress_amt.resize(g.stress_amt.size() + 3, 0.0f);
    }
    for (int k = 0; k < 3; ++k) {
        g.stress_ev[size_t(i) * 3 + k] = 0;
        g.stress_amt[size_t(i) * 3 + k] = 0.0f;
    }
    g.cell[i] = cell;
    g.culture[i] = culture;
    g.pop[i] = pop;
    g.stores[i] = 0;
    g.stress[i] = 0;
    g.livelihood[i] = livelihood;
    g.staple[i] = -1;
    g.known[i] = known;
    g.last_famine[i] = 0;
    g.language[i] = language;
    g.bond[i] = 0;
    g.tribe[i] = from != UINT32_MAX && from < g.tribe.size() ? g.tribe[from] : 0;   // (kin stay kin)
    g.faith[i] = from != UINT32_MAX && from < g.faith.size() ? g.faith[from]           // (they keep their gods)
                 : culture < state_.cultures.size() ? state_.cultures[culture].religion : 0;
    for (int k = 0; k < kTraits; ++k) g.dev[size_t(i) * kTraits + k] = dev ? dev[k] : 0.0f;
    // Knowledge goes with the people who carry it.
    if (g.tech.size() < g.pop.size() * kMaxCommonTech) g.tech.resize(g.pop.size() * kMaxCommonTech, 0);
    if (from != UINT32_MAX) std::copy_n(&g.tech[size_t(from) * kMaxCommonTech], kMaxCommonTech, &g.tech[size_t(i) * kMaxCommonTech]);
    else std::fill_n(&g.tech[size_t(i) * kMaxCommonTech], kMaxCommonTech, uint8_t(0));
    if (group_next_.size() < g.pop.size()) group_next_.resize(g.pop.size(), kNone);
    if (!cell_head_.empty()) {
        group_next_[i] = cell_head_[cell];
        cell_head_[cell] = i;
    }
    return i;
}

void Simulation::add_stress_cause(uint32_t g, uint32_t event, float amount) {
    if (!event || amount <= 0) return;
    uint32_t* ev = &state_.groups.stress_ev[size_t(g) * 3];
    float* am = &state_.groups.stress_amt[size_t(g) * 3];
    int weakest = 0;
    for (int k = 0; k < 3; ++k) {
        if (ev[k] == event) { am[k] += amount; return; }
        if (am[k] < am[weakest]) weakest = k;
    }
    if (amount > am[weakest]) { ev[weakest] = event; am[weakest] = amount; }
}

void Simulation::mark_landmass(uint32_t start) {
    const World& w = world_;
    std::vector<uint32_t> stack{start};
    state_.settled_landmass[start] = 1;
    while (!stack.empty()) {
        uint32_t c = stack.back();
        stack.pop_back();
        for (int i = 0; i < w.neighbour_count(c); ++i) {
            int32_t n = w.nbrs[6 * c + i];
            if (n < 0 || state_.settled_landmass[n] || state_.land[n] < 0.1f) continue;
            state_.settled_landmass[n] = 1;
            stack.push_back(uint32_t(n));
        }
    }
}

void Simulation::arrive(uint32_t g, uint32_t c, uint32_t cause) {
    if (state_.settled_landmass[c]) return;
    const World& w = world_;
    for (int i = 0; i < w.neighbour_count(c); ++i) {
        int32_t n = w.nbrs[6 * c + i];
        if (n >= 0 && state_.settled_landmass[n] && state_.land[n] >= 0.1f) {
            state_.settled_landmass[c] = 1;   // the same landmass, spreading
            return;
        }
    }
    mark_landmass(c);                         // first people on a landmass that was empty
    Event e;
    e.year = int32_t(year());
    e.type = EV_ISLAND_SETTLED;
    e.cell = c;
    e.culture = state_.groups.culture[g];
    e.amount = state_.groups.pop[g];
    e.cause = cause;
    log_event(e);
}

void Simulation::population_init() {
    const World& w = world_;
    const uint32_t n = w.n;
    compute_capacity();
    state_.settled_landmass.assign(n, 0);

    // Landmasses (connected cells with people-supporting land) and their sizes.
    std::vector<uint8_t> ok(n);
    for (uint32_t c = 0; c < n; ++c) ok[c] = state_.capacity[c] > 0 && state_.land[c] * (1 - state_.ice[c]) >= 0.1f;
    std::vector<uint32_t> comp(n, kNone), comp_size;
    for (uint32_t s = 0; s < n; ++s) {
        if (!ok[s] || comp[s] != kNone) continue;
        uint32_t id = uint32_t(comp_size.size()), size = 0;
        std::vector<uint32_t> stack{s};
        comp[s] = id;
        while (!stack.empty()) {
            uint32_t c = stack.back();
            stack.pop_back();
            ++size;
            for (int i = 0; i < w.neighbour_count(c); ++i) {
                int32_t m = w.nbrs[6 * c + i];
                if (m >= 0 && ok[m] && comp[m] == kNone) { comp[m] = id; stack.push_back(uint32_t(m)); }
            }
        }
        comp_size.push_back(size);
    }
    for (uint32_t c = 0; c < n; ++c) {
        if (!ok[c] || comp_size[comp[c]] >= kSmallLandmass) continue;
        for (const Box& b : kEmptyAtStart)
            if (w.lat[c] >= b.lat0 && w.lat[c] <= b.lat1 && w.lon[c] >= b.lon0 && w.lon[c] <= b.lon1) ok[c] = 0;
    }

    // Spread from the seed points over land and single-cell sea gaps.
    std::vector<uint8_t> reached(n, 0);
    std::vector<uint32_t> queue;
    for (const Seed& sd : kSettledSeeds) {
        const double la = sd.lat * 3.14159265358979 / 180, lo = sd.lon * 3.14159265358979 / 180;
        const double x = dm::cos(la) * dm::cos(lo), y = dm::cos(la) * dm::sin(lo), z = dm::sin(la);
        uint32_t best = kNone;
        double bd = -2;
        for (uint32_t c = 0; c < n; ++c) {
            if (!ok[c]) continue;
            double d = x * w.pos[3 * c] + y * w.pos[3 * c + 1] + z * w.pos[3 * c + 2];
            if (d > bd) { bd = d; best = c; }
        }
        if (best != kNone && !reached[best]) { reached[best] = 1; queue.push_back(best); }
    }
    for (size_t q = 0; q < queue.size(); ++q) {
        uint32_t c = queue[q];
        for (int i = 0; i < w.neighbour_count(c); ++i) {
            int32_t m = w.nbrs[6 * c + i];
            if (m < 0) continue;
            if (ok[m]) {
                if (!reached[m]) { reached[m] = 1; queue.push_back(uint32_t(m)); }
            } else if (state_.land[m] < 0.5f) {   // one sea cell: look across it
                for (int j = 0; j < w.neighbour_count(uint32_t(m)); ++j) {
                    int32_t t = w.nbrs[6 * m + j];
                    if (t >= 0 && ok[t] && !reached[t]) { reached[t] = 1; queue.push_back(uint32_t(t)); }
                }
            }
        }
    }

    // The peoples of 10,000 BCE: each game draws its own. Culture homelands grow outward from seeded
    // centres at their own pace, so borders differ from game to game; families of languages the same way.
    std::vector<uint32_t> home;   // cells people can live in
    for (uint32_t c = 0; c < n; ++c)
        if (reached[c]) home.push_back(c);
    auto tile = [&](size_t want, uint64_t salt, std::vector<uint32_t>& owner) -> std::vector<uint32_t> {
        Rng rng(state_.seed, SYS_POPULATION, salt, 0);
        std::vector<uint32_t> centres;
        std::vector<uint8_t> taken(n, 0);
        double total = 0;
        for (uint32_t c : home) total += std::sqrt(std::max(state_.capacity[c], 0.0f)) + 1e-3;
        for (size_t tries = 0; centres.size() < want && tries < want * 50; ++tries) {
            // A centre drawn in proportion to how many people the land could feed (softened), not too near another.
            double u = rng.uniform() * total;
            uint32_t pick = home.back();
            for (uint32_t c : home) {
                u -= std::sqrt(std::max(state_.capacity[c], 0.0f)) + 1e-3;
                if (u <= 0) { pick = c; break; }
            }
            if (taken[pick]) continue;
            centres.push_back(pick);
            taken[pick] = 1;
            for (int i = 0; i < w.neighbour_count(pick); ++i) {
                const int32_t m = w.nbrs[6 * pick + i];
                if (m >= 0) taken[m] = 1;
            }
        }
        // Grow them outward; each has its own pace, and rough or high ground slows everyone.
        std::vector<float> pace(centres.size()), dist(n, 1e30f);
        owner.assign(n, kNone);
        using Item = std::pair<float, uint32_t>;
        std::priority_queue<Item, std::vector<Item>, std::greater<Item>> q;
        for (size_t k = 0; k < centres.size(); ++k) {
            pace[k] = float(dm::exp(0.35 * rng.normal()));
            dist[centres[k]] = 0;
            owner[centres[k]] = uint32_t(k);
            q.push({0.0f, centres[k]});
        }
        while (!q.empty()) {
            const auto [d, c] = q.top();
            q.pop();
            if (d > dist[c]) continue;
            for (int i = 0; i < w.neighbour_count(c); ++i) {
                const int32_t m = w.nbrs[6 * c + i];
                if (m < 0) continue;
                float step = 1.0f + float(w.rugg[m]) / 600.0f;
                uint32_t to = uint32_t(m);
                if (!reached[m]) {   // across one cell of sea, at a price
                    if (state_.land[m] >= 0.5f) continue;
                    step = 4.0f;
                    to = kNone;
                    for (int j = 0; j < w.neighbour_count(uint32_t(m)); ++j) {
                        const int32_t t = w.nbrs[6 * m + j];
                        if (t >= 0 && reached[t] && owner[t] == kNone && dist[t] > d + step * 2 / pace[owner[c]]) {
                            dist[t] = d + step * 2 / pace[owner[c]];
                            owner[t] = owner[c];
                            q.push({dist[t], uint32_t(t)});
                        }
                    }
                    continue;
                }
                const float nd = d + step / pace[owner[c]];
                if (nd < dist[to]) {
                    dist[to] = nd;
                    owner[to] = owner[c];
                    q.push({nd, to});
                }
            }
        }
        return centres;
    };
    // As many peoples as the inhabited regions, and families as the inhabited macro-regions.
    std::vector<uint8_t> reg_seen(size_t(std::max(1, w.regions())), 0), mac_seen(w.rgmr.size() + 64, 0);
    size_t n_reg = 0, n_mac = 0;
    for (uint32_t c : home) {
        const int32_t r = w.rgid[c];
        if (r < 0) continue;
        if (!reg_seen[size_t(r)]) { reg_seen[size_t(r)] = 1; ++n_reg; }
        const int32_t mr = w.rgmr[size_t(r)];
        if (mr >= 0 && size_t(mr) < mac_seen.size() && !mac_seen[size_t(mr)]) { mac_seen[size_t(mr)] = 1; ++n_mac; }
    }
    std::vector<uint32_t> cult_of, fam_of;
    const std::vector<uint32_t> centres = tile(std::max<size_t>(1, n_reg), 0x4355u, cult_of);
    tile(std::max<size_t>(8, n_mac), 0x464Du, fam_of);
    state_.cultures.assign(centres.size(), Culture{});
    start_family_.assign(centres.size(), 0);
    for (size_t k = 0; k < centres.size(); ++k) {
        state_.cultures[k].origin_cell = centres[k];
        state_.cultures[k].founded = int32_t(kStartYear);
        start_family_[k] = fam_of[centres[k]] == kNone ? 0 : fam_of[centres[k]];
    }
    // People: the land's capacity, unevenly filled (some peoples thriving, some thin on the ground).
    std::vector<float> thrive(centres.size());
    {
        Rng rng(state_.seed, SYS_POPULATION, 0x5448u, 0);
        for (float& t : thrive) t = float(dm::exp(0.3 * rng.normal()));
    }
    for (uint32_t c : home) {
        if (cult_of[c] == kNone) continue;
        Rng rng(state_.seed, SYS_POPULATION, c, 1);
        const float f = std::clamp(thrive[cult_of[c]] * float(dm::exp(0.2 * rng.normal())), 0.3f, 1.6f);
        float p = float(pop_.start_fill) * state_.capacity[c] * f;
        if (p < 1.0f) continue;
        uint32_t g = new_group(c, cult_of[c], p, cell_aquatic_[c], species_.start_known(), 0);
        state_.groups.stores[g] = 0.5f * float(pop_.store_years) * p;
    }
    for (uint32_t c = 0; c < n; ++c)
        if (reached[c] && !state_.settled_landmass[c]) mark_landmass(c);
    state_.dom_progress.assign(state_.cultures.size() * 64, 0.0f);
    culture_init();
}

void Simulation::population_year() {
    const World& w = world_;
    const int64_t yr = year();
    const uint32_t n = w.n;
    Groups& G = state_.groups;
    const PopulationParams& P = pop_;
    update_adaptation(yr);   // the latitudes each crop and herd is bred for by now
    compute_capacity();   // wild food per cell (foragers)
    compute_cell_geo();   // coasts, rivers, dry land, metals within reach (for what people can know and do)

    // Index: groups in each cell (ascending slot order) and people per cell at the start of the year.
    const size_t slots = G.slots();
    cell_head_.assign(n, kNone);
    group_next_.assign(slots, kNone);
    cell_pop_.assign(n, 0.0f);
    for (size_t i = slots; i-- > 0;) {
        if (G.pop[i] <= 0) continue;
        uint32_t c = G.cell[i];
        group_next_[i] = cell_head_[c];
        cell_head_[c] = uint32_t(i);
    }
    for (size_t i = 0; i < slots; ++i)
        if (G.pop[i] > 0) cell_pop_[G.cell[i]] += G.pop[i];
    // Farmers and foragers per cell as the year begins (how much foragers see of farming).
    std::vector<float> farm0(n, 0.0f), forage0(n, 0.0f);
    for (size_t i = 0; i < slots; ++i) {
        if (G.pop[i] <= 0) continue;
        if (G.livelihood[i] == LV_FARMING || G.livelihood[i] == LV_HERDING) farm0[G.cell[i]] += G.pop[i];
        else forage0[G.cell[i]] += G.pop[i];
    }

    const size_t chunks = JobSystem::chunk_count(slots, kGroupChunk);
    farm_cap_.assign(slots, 0.0f);
    herd_cap_.assign(slots, 0.0f);
    share_.assign(slots, 0.0f);
    known_next_ = G.known;
    lv_next_ = G.livelihood;
    staple_next_ = G.staple;
    const float stability = std::clamp((state_.global.glacial - 0.6f) / 0.3f, 0.0f, 1.0f);

    // --- Pass 1: what each group could do here, which way of life it picks, what it learns,
    //     and how close it is to domesticating the wild species around it.
    struct Cultivation { uint32_t culture; uint32_t bit; float condition; };
    Intents<Cultivation> cultivation;
    cultivation.reset(chunks);
    jobs_.parallel_for(slots, kGroupChunk, [&](size_t b, size_t e, size_t ci) {
        for (size_t g = b; g < e; ++g) {
            const float p = G.pop[g];
            if (p <= 0) continue;
            const uint32_t c = G.cell[g];
            const float T = state_.temp[c], R = state_.precip[c], L = state_.land[c], I = state_.ice[c];
            int crop = -1, animal = -1;
            // What the group knows (ploughs, irrigation, terraces) raises what the land yields.
            // (A floodplain's fields improve as others do, as far as the best-worked land: iron's further reach is for
            // cleared land. Its full yield needs irrigation: without basins and canals, farmers sow the mud the flood
            // leaves, FarmParams::flood_bare. Taking it as long-worked from the first year put chiefdoms in Sumer by
            // 7700 BCE and states by 6300 BCE, some 3,000 years early.)
            const float fields = float(P.field_start) + float(P.field_full - P.field_start) * state_.cell_fields[c];
            float flood_part = 0;
            const float canals = canals_slot_ >= 0 ? float(G.tech[size_t(g) * kMaxCommonTech + size_t(canals_slot_)]) / 255.0f : 0.0f;
            float fraw = farm_capacity(w, species_, farm_, c, T, R, L, I, G.known[g], &crop, state_.cell_salt[c], &flood_part, canals);
            if (flood_part > 0) {
                const float irr = irrigation_slot_ >= 0 ? float(G.tech[size_t(g) * kMaxCommonTech + size_t(irrigation_slot_)]) / 255.0f : 0.0f;
                const float keep = float(farm_.flood_bare) + (1.0f - float(farm_.flood_bare)) * irr;
                fraw -= flood_part * (1.0f - keep);
                flood_part *= keep;
            }
            if (const float sod = sod_share(T, R); sod > 0 && (heavy_plough_slot_ < 0 || G.tech[size_t(g) * kMaxCommonTech + size_t(heavy_plough_slot_)] == 0))
                fraw -= (fraw - flood_part) * float(farm_.sod_loss) * sod;   // (the ard cannot break the steppe's sod)
            fraw += (fraw - flood_part) * state_.cell_cleared[c] * float(P.clear_full / farm_.arable_share - 1.0);   // (cleared for the market)
            const float fc = ((fraw - flood_part) * fields + flood_part * std::min(fields, float(P.field_full))) *
                             (1.0f + group_mod(uint32_t(g), TE_FARM));
            const bool riders = horse_archery_slot_ >= 0 && size_t(g) * kMaxCommonTech + size_t(horse_archery_slot_) < G.tech.size() &&
                                G.tech[size_t(g) * kMaxCommonTech + size_t(horse_archery_slot_)] > 0;
            const float hc = herd_capacity(w, species_, farm_, c, T, R, L, I, G.known[g], &animal, riders) * (1.0f + group_mod(uint32_t(g), TE_HERD));
            const float wild = state_.capacity[c];
            farm_cap_[g] = fc;
            herd_cap_[g] = hc;
            // Choose a way of life: the one this land feeds best, with some reluctance to change. Farming is judged by
            // the fields there are (a first year's clearings feed few). (Judging it by long-worked fields, 1.0, let
            // farming beat foraging and herding on far more land: the world held about twice its people by 1000 BCE,
            // Europe three to six times, and empires grew across the farmland. It was added when every herder grazed
            // at the horse archers' density; now only horse archers do.)
            const uint8_t cur = G.livelihood[g];
            // Raiders take a share of what is sown where they ride often: each raid or pillage carries off 30-40% of the
            // stores (conflict.cpp, war.cpp), and a cell's raid pressure (+1 a raid, keeping 85% a year) is about
            // 1/0.15 of its raids a year, so the share lost is about 0.4 * 0.15 = 0.06 of the harvest per unit of
            // pressure. Herds can be driven off out of reach; fields cannot.
            const float raided = c < state_.raid_pressure.size() ? state_.raid_pressure[c] : 0.0f;
            float fc_worked = fc * std::max(0.1f, 1.0f - 0.06f * raided);
            // While a confederation holds the land, its pasture is not ploughed up by its own herders.
            {   const uint32_t o = c < state_.cell_owner.size() ? state_.cell_owner[c] : 0;
                if (o && (state_.polities[o - 1].flags & (PF_NOMAD | PF_ENDED)) == PF_NOMAD && G.livelihood[g] == LV_HERDING)
                    fc_worked = 0.0f; }
            const float now = cur == LV_FARMING ? fc_worked : cur == LV_HERDING ? hc : wild;
            uint8_t best = cell_aquatic_[c];
            float bv = wild;
            if (fc_worked > bv) { best = LV_FARMING; bv = fc_worked; }
            // Herders take the land where herds feed more people than fields (dry grassland, cold steppe);
            // elsewhere herds are part of mixed farming.
            if (hc > bv) { best = LV_HERDING; bv = hc; }
            uint8_t next = cur;
            if (now <= 0 || (best != cur && bv > 1.25f * now)) next = best;
            if (next == LV_FORAGING || next == LV_AQUATIC) next = cell_aquatic_[c];
            // (committed after the pass: other groups in the cell read this year's starting way of life)
            lv_next_[g] = next;
            staple_next_[g] = int8_t(next == LV_FARMING ? crop : next == LV_HERDING ? animal : -1);

            // Learning from other groups in the same cell.
            // Only people who farm or herd can show others how.
            uint64_t others = 0;
            for (uint32_t i = cell_head_[c]; i != kNone; i = group_next_[i])
                if (i != g && G.pop[i] > 0 && (G.livelihood[i] == LV_FARMING || G.livelihood[i] == LV_HERDING))
                    others |= G.known[i];
            if (others & ~G.known[g]) {
                Rng rng(state_.seed, SYS_LEARNING, g, yr);
                // Foragers take up farming slowly while the farmers among them are few: where farmers come,
                // they mostly grow, spread and take the foragers in, rather than teach them.
                double chance = P.learn_chance;
                if ((cur == LV_FORAGING || cur == LV_AQUATIC) && forage0[c] > 0)
                    chance *= std::min(1.0, double(farm0[c]) / double(forage0[c]));
                // Farmers with crops that work take a new one up slowly: it needs local varieties bred for it.
                else if (cur == LV_FARMING || cur == LV_HERDING)
                    chance *= P.farmer_learn_factor;
                // Only what can be raised here is taken up (wheat seed means nothing in the rainforest).
                if (rng.uniform() < chance) known_next_[g] = G.known[g] | usable_near(c, others);
            }
            // Seed and stock also pass slowly between neighbouring bands (trade, marriage), from anyone who has them,
            // farming or not: how a crop tamed on the desert's edge reaches the river people next door.
            {
                Rng rng(state_.seed, SYS_LEARNING, g | (1ull << 41), yr);
                const double chance = P.neighbour_learn_chance * (cur == LV_FARMING || cur == LV_HERDING ? P.farmer_learn_factor : 1.0);
                if (rng.uniform() < chance) {   // (drawn first: the neighbours are only looked at in a lucky year)
                    uint64_t near = 0;
                    for (uint32_t i = cell_head_[c]; i != kNone; i = group_next_[i])
                        if (i != g && G.pop[i] > 0) near |= G.known[i];
                    for (int k = 0; k < w.neighbour_count(c); ++k) {
                        const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
                        if (m < 0) continue;
                        for (uint32_t i = cell_head_[uint32_t(m)]; i != kNone; i = group_next_[i])
                            if (G.pop[i] > 0) near |= G.known[i];
                    }
                    near &= ~known_next_[g];
                    if (near) known_next_[g] |= usable_near(c, near);
                }
            }
            // ...and what is never raised here is lost within a few generations (seed and stock not kept).
            if (G.known[g] & ~species_.start_known()) {
                Rng rng(state_.seed, SYS_LEARNING, g | (1ull << 40), yr);
                if (rng.uniform() < P.forget_chance) {
                    uint64_t lost = G.known[g] & ~usable_near(c, G.known[g]);
                    if (staple_next_[g] >= 0) lost &= ~(1ull << staple_next_[g]);   // never what they live on now
                    known_next_[g] &= ~lost;
                }
            }

            // Cultivation: rich land lets foragers stay put, crowding pushes them to tend wild plants
            // and herds, and a stable warm climate lets the effort pay off.
            uint64_t wild_here = w.spcm[c] & ~G.known[g];
            if (!(G.known[g] & (species_.mask(ROLE_STAPLE) | species_.mask(ROLE_HERD))))
                wild_here &= ~species_.needs_farmers();   // livestock needs people who already farm or herd
            if (wild_here && stability > 0) {
                const float area = w.area[c] * std::max(L * (1 - I), 0.02f);
                const float settled = next == LV_FARMING ? 1.0f
                                      : std::clamp(wild / area / float(P.settled_density), 0.0f, 1.0f);
                const float share = cell_pop_[c] > 0 ? std::max(wild * p / cell_pop_[c], 1e-3f) : 1e-3f;
                const float pressure = next == LV_FARMING ? 1.0f : std::clamp((p / share - 0.7f) / 0.3f, 0.0f, 1.0f);
                const float cond = std::sqrt(settled) * pressure * stability * std::min(1.0f, p / 100.0f);
                if (cond > 0)
                    for (uint64_t m = wild_here; m; m &= m - 1)
                        cultivation.chunks[ci].push_back({G.culture[g], uint32_t(std::countr_zero(m)), cond});
            }
        }
    });
    G.livelihood = lv_next_;
    G.staple = staple_next_;
    G.known.swap(known_next_);

    // Domestication: progress per culture and species, at the pace of its best-placed group.
    {
        std::vector<float> best(state_.cultures.size() * 64, 0.0f);
        cultivation.apply([&](const Cultivation& c) {
            float& x = best[size_t(c.culture) * 64 + c.bit];
            x = std::max(x, c.condition);
        });
        domestication_year(best);
    }

    // A culture's first farmers and herders.
    for (size_t g = 0; g < slots; ++g) {
        if (G.pop[g] <= 0) continue;
        const uint8_t lv = G.livelihood[g];
        if (lv != LV_FARMING && lv != LV_HERDING) continue;
        Culture& cu = state_.cultures[G.culture[g]];
        const uint32_t flag = lv == LV_FARMING ? CF_FARMED : CF_HERDED;
        if (cu.flags & flag) continue;
        cu.flags |= flag;
        Event e;
        e.year = int32_t(yr);
        e.type = lv == LV_FARMING ? EV_FARMING_BEGINS : EV_HERDING_BEGINS;
        e.cell = G.cell[g];
        e.culture = G.culture[g];
        e.culture2 = uint32_t(std::max<int8_t>(G.staple[g], 0));
        e.amount = G.pop[g];
        // Its cause: the domestication of that crop or animal (by this culture if it did it, else the first).
        uint32_t own = 0, first = 0;
        for (uint32_t d : state_.dom_events) {
            const Event& de = state_.events[d];
            if (de.culture2 != e.culture2) continue;
            if (!first) first = d + 1;
            if (de.culture == e.culture) own = d + 1;
        }
        e.cause = own ? own : first;
        const uint32_t idx = log_event(e);
        if (!cu.first_farming) cu.first_farming = idx;
    }

    // Land in use per cell: farmers take the arable land, herders the pasture, foragers what's left.
    cell_u_.assign(n, 0.0f);
    cell_v_.assign(n, 0.0f);
    cell_pfor_.assign(n, 0.0f);
    cell_pfarm_.assign(n, 0.0f);
    cell_firon_.assign(n, 0.0f);   // the farmers' skill with iron, weighted by their numbers (summed, then divided)
    cell_price_.assign(n, 0.0f);   // farmers whose staple is wet rice
    const int iron_slot = techs().iron >= 0 ? techs()[size_t(techs().iron)].slot : -1;
    for (size_t g = 0; g < slots; ++g) {
        const float p = G.pop[g];
        if (p <= 0) continue;
        const uint32_t c = G.cell[g];
        if (G.livelihood[g] == LV_FARMING && farm_cap_[g] > 0) {
            cell_u_[c] += p / farm_cap_[g];
            cell_pfarm_[c] += p;
            if (iron_slot >= 0) cell_firon_[c] += p * float(G.tech[g * kMaxCommonTech + size_t(iron_slot)]) / 255.0f;
            // (paddies where the rains water them, or canals do on a rainy river plain: monsoon Asia; a dry flood valley's
            // rice is one flood crop)
            const bool canal_fed = canals_slot_ >= 0 && G.tech[g * kMaxCommonTech + size_t(canals_slot_)] > 0 && big_river(w, farm_, c) &&
                                   state_.precip[c] >= 500.0f;
            if (staple_next_[g] >= 0 && species_[size_t(staple_next_[g])].irrigable && (state_.precip[c] >= species_[size_t(staple_next_[g])].pmin || canal_fed))
                cell_price_[c] += p;
        } else if (G.livelihood[g] != LV_HERDING || herd_cap_[g] <= 0) {
            cell_pfor_[c] += p;
        }
    }
    state_.cell_crowd = cell_u_;
    // Salt on irrigated floodplains (FarmParams::salt_in): it builds where a winter-fed river's water is led to fields
    // all year in a dry land, as much as the land is worked and as far as its canals are built (the fields' improvement:
    // the early villages' flood-recession plots little, a state's canal network fully), and leaches slowly away everywhere.
    for (uint32_t c = 0; c < n; ++c) {
        float& s = state_.cell_salt[c];
        float add = 0;
        if (cell_pfarm_[c] > 0 && big_river(w, farm_, c) && !w.fsum.empty()) {
            const float winter = std::clamp((float(farm_.salt_summer_full) - w.fsum[c] / 255.0f) / float(farm_.salt_summer_span), 0.0f, 1.0f);
            const float dry = std::clamp((1000.0f - state_.precip[c]) / 700.0f, 0.0f, 1.0f);
            add = float(farm_.salt_in) * std::min(cell_u_[c], 1.0f) * std::min(state_.cell_fields[c], 1.0f) * dry * winter;
        }
        s += add - float(farm_.salt_leach) * s;
    }
    // Fields improve under the pressure of the farmers working them (PopulationParams::field_rate), faster near a market.
    const int coin_slot = [] { const int id = techs().find("coinage"); return id >= 0 ? techs()[size_t(id)].slot : -1; }();
    for (uint32_t c = 0; c < n; ++c) {
        float& fl = state_.cell_fields[c];
        if (cell_pfarm_[c] <= 0) {
            fl *= 1.0f - float(P.field_decay);
            state_.cell_cleared[c] *= 1.0f - float(P.field_decay);
            continue;
        }
        float muster = 1.0f;
        if (c < state_.cell_market.size() && state_.cell_market[c] >= 0) muster *= 1.5f;   // (a market to sell to)
        const float pressure = std::min(cell_u_[c], 1.0f);
        if (coin_slot >= 0 && c < state_.cell_market.size() && state_.cell_market[c] >= 0 && state_.cell_owner[c] &&
            polity_knows(state_.cell_owner[c] - 1, coin_slot) >= 64) {   // (a money economy: PopulationParams::clear_rate)
            float& cl = state_.cell_cleared[c];
            cl = std::min(1.0f, cl + float(P.clear_rate) * pressure * (1.0f - cl));
        }
        // How far the land can be worked: with iron (axes for the woods and the heavy soils, ploughshares, spades
        // for drains and terraces) farmers pressed for land go on past the best of the bronze-age field.
        // Paddies take rice fields further still, iron or none (the works are earth, water and labour).
        const float paddy = c < cell_price_.size() ? cell_price_[c] / cell_pfarm_[c] : 0.0f;
        const float most = (1.0f + float(P.field_iron) * cell_firon_[c] / cell_pfarm_[c]) * (1.0f + float(farm_.paddy_extra) * paddy);
        if (fl > most) {   // (the skill was lost: the works fall back as abandoned land does)
            fl = std::max(most, fl * (1.0f - float(P.field_decay)));
            continue;
        }
        // (Slow at first, then faster: methods that work spread from field to field and village to village.)
        fl = std::min(most, fl + float(P.field_rate) * muster * pressure * (float(P.field_seed) + fl) * (most - fl) / most);
    }
    auto pasture_left = [&](uint32_t c) { return 1.0f - 0.8f * std::min(cell_u_[c], 1.0f); };
    for (size_t g = 0; g < slots; ++g) {
        const float p = G.pop[g];
        if (p <= 0 || G.livelihood[g] != LV_HERDING || herd_cap_[g] <= 0) continue;
        const uint32_t c = G.cell[g];
        cell_v_[c] += p / std::max(herd_cap_[g] * pasture_left(c), 1e-3f);
    }
    auto wild_left = [&](uint32_t c) {
        return state_.capacity[c] * (1.0f - 0.8f * std::min(cell_u_[c], 1.0f)) * (1.0f - 0.4f * std::min(cell_v_[c], 1.0f));
    };

    auto cost = [&](uint32_t a, uint32_t b, int k) -> float {
        float cst = 1.0f + std::fabs(float(std::max<int16_t>(w.elev[a], 0) - std::max<int16_t>(w.elev[b], 0))) / 800.0f +
                    float(w.rugg[b]) / 1500.0f;
        uint8_t f = w.eflg[size_t(w.nedg[6 * a + k])];
        if (f & 4) cst = std::min(cst, 1.5f);           // a pass
        if ((f & 1) && !(f & 2)) cst += 0.3f;            // fording a large river
        return cst;
    };
    // Grain shipped in for a capital's people (economy_year), shared by their numbers: food on top of their own.
    const bool doled = state_.cell_dole.size() == n;
    std::vector<float> cell_all;
    if (doled) {
        cell_all.assign(n, 0.0f);
        for (size_t g = 0; g < slots; ++g)
            if (G.pop[g] > 0) cell_all[G.cell[g]] += G.pop[g];
    }
    auto dole_of = [&](size_t g) {
        const uint32_t c = G.cell[g];
        return doled && state_.cell_dole[c] > 0 && cell_all[c] > 0 ? state_.cell_dole[c] * G.pop[g] / cell_all[c] : 0.0f;
    };
    // How much room a destination offers to a group with this way of life and knowledge.
    auto pull = [&](uint32_t m, uint8_t lv, uint64_t known) -> float {
        const float T = state_.temp[m], R = state_.precip[m], L = state_.land[m], I = state_.ice[m];
        if (lv == LV_FARMING) {
            const float f = farm_capacity(w, species_, farm_, m, T, R, L, I, known, nullptr, state_.cell_salt[m]);
            float u = cell_u_[m];
            if (doled && state_.cell_dole_room.size() == n && state_.cell_dole_room[m] > 0 && u > 0)   // (a fed city has room
                u = cell_pfarm_[m] / (cell_pfarm_[m] / u + state_.cell_dole_room[m]);              //  for what the crown can buy)
            return f > 0 ? std::max(0.02f, 1.0f - u) : 0.0f;
        }
        if (lv == LV_HERDING) {
            const float h = herd_capacity(w, species_, farm_, m, T, R, L, I, known);
            return h > 0 ? std::max(0.02f, 1.0f - cell_v_[m]) : 0.0f;
        }
        const float cap = wild_left(m);
        if (cap <= 0) return 0.0f;
        return std::max(0.02f, (cap - cell_pfor_[m]) / cap);
    };

    struct Move { uint32_t group, to; float amount; uint32_t kind; };   // 0 drift, 1 folk migration, 2 absorbed (to = group)
    struct Famine { uint32_t group; float deaths, share; };
    Intents<Move> moves;
    Intents<Famine> famines;
    moves.reset(chunks);
    famines.reset(chunks);

    // --- Pass 2: food, growth, famine, stress, and movement.
    pop_start_ = G.pop;   // others are read as they were at the start of the pass
    // Grain in the market: the hungry may buy up to their share of it (by their numbers) when their own stores run out.
    const bool markets = state_.cell_market.size() == n && !state_.market_stock.empty();
    std::vector<float> grain_share(slots, 0.0f), grain_drawn(slots, 0.0f), grain_sold(slots, 0.0f);
    if (markets) {
        std::vector<float> mpop(state_.settlements.size(), 0.0f);
        for (size_t g = 0; g < slots; ++g)
            if (G.pop[g] > 0 && state_.cell_market[G.cell[g]] >= 0) mpop[size_t(state_.cell_market[G.cell[g]])] += G.pop[g];
        for (size_t g = 0; g < slots; ++g) {
            if (G.pop[g] <= 0) continue;
            const int32_t m = state_.cell_market[G.cell[g]];
            if (m < 0 || size_t(m) * kGoods >= state_.market_stock.size() || mpop[size_t(m)] <= 0) continue;
            grain_share[g] = state_.market_stock[size_t(m) * kGoods + GD_GRAIN] * G.pop[g] / mpop[size_t(m)];
        }
    }
    // What each group owes from its harvest this year (economy_year assessed it on 1 January): its share of the crown's
    // dues, its lord's labour, the tithe; the masters' take of what the enslaved grow.
    const bool assessed = state_.cell_dues.size() == n && state_.cell_dues_bond.size() == n;
    std::vector<float> owed(slots, 0.0f), paid(slots, 0.0f);
    jobs_.parallel_for(slots, kGroupChunk, [&](size_t b, size_t e, size_t ci) {
        uint32_t tgt[48];
        float wt[48];
        for (size_t g = b; g < e; ++g) {
            float p = G.pop[g];
            if (p <= 0) continue;
            const uint32_t c = G.cell[g];
            const uint8_t lv = G.livelihood[g];
            const uint64_t known = G.known[g];
            float share;
            if (lv == LV_FARMING && farm_cap_[g] > 0) share = std::min(farm_cap_[g], p / std::max(cell_u_[c], 1e-6f));
            else if (lv == LV_HERDING && herd_cap_[g] > 0)
                share = std::min(herd_cap_[g] * pasture_left(c), p / std::max(cell_v_[c], 1e-6f));
            else share = cell_pfor_[c] > 0 ? wild_left(c) * p / cell_pfor_[c] : 0.0f;
            share += dole_of(g);   // (the capital's grain)
            share_[g] = share;
            const float growth_max = float(lv == LV_FARMING ? P.farm_max_growth : lv == LV_HERDING ? P.herd_max_growth
                                                                                                    : P.max_growth);
            const float store_years = (1.0f + group_mod(uint32_t(g), TE_STORES)) * float(lv == LV_FARMING ? P.farm_store_years : lv == LV_HERDING ? P.herd_store_years
                                                                                                     : P.store_years);
            // A people's own restlessness, measured against what its way of life makes usual (foragers and herders
            // move a lot, farmers little): a restless people moves up to about twice as readily, a rooted one half.
            const float usual = lv == LV_FARMING ? -0.6f : lv == LV_HERDING ? 0.6f : lv == LV_AQUATIC ? -0.1f : 0.4f;
            const float own = std::clamp(state_.culture_traits[size_t(G.culture[g]) * kTraits + T_MOBILITY] +
                                             G.dev[size_t(g) * kTraits + T_MOBILITY], -1.0f, 1.0f);
            const float restless = dm::exp(0.7f * (own - usual));
            const float mobility = float(P.mobility) * restless * (lv == LV_FARMING ? float(P.farm_mobility)
                                                                   : lv == LV_HERDING ? float(P.herd_mobility)
                                                                   : lv == LV_AQUATIC ? 0.5f : 1.0f);

            // This year's luck: harvests, game and fish swing from year to year.
            Rng luck(state_.seed, SYS_POPULATION, g, yr);
            float harvest = share * dm::exp(float(P.harvest_sigma * luck.normal()));
            // The collector takes his share at the threshing floor, and from the granary when the harvest falls short;
            // what is not there cannot be taken.
            if (assessed && (lv == LV_FARMING || lv == LV_HERDING)) {
                const float due = (G.bond[g] ? state_.cell_dues_bond[c] : state_.cell_dues[c]) * p;
                if (due > 0) {
                    const float from_h = std::min(due, harvest);
                    const float from_s = std::min(due - from_h, G.stores[g]);
                    harvest -= from_h;
                    G.stores[g] -= from_s;
                    owed[g] = due;
                    paid[g] = from_h + from_s;
                }
            }

            // Food: growth when there is enough, stores in good years, famine when stores run out.
            float growth = 0, famine = 0, residual = 0;
            if (harvest >= p) {
                // Into the stores; once the granaries are full, farmers take half of what is left to market.
                const float add = 0.5f * (harvest - p), room = std::max(0.0f, store_years * p - G.stores[g]);
                G.stores[g] = std::min(G.stores[g] + add, store_years * p);
                if (lv == LV_FARMING && add > room) grain_sold[g] = 0.5f * (add - room);
                // near-full growth until food gets tight: populations press on what the land can feed
                growth = growth_max * p * std::clamp(4.0f * (share / p - 1.0f), 0.0f, 1.0f);
            } else {
                float deficit = p - harvest, take = std::min(G.stores[g], deficit);
                G.stores[g] -= take;
                residual = deficit - take;
                const float bought = std::min(residual, grain_share[g]);   // grain brought in from the market
                grain_drawn[g] = bought;
                residual -= bought;
                famine = float(P.famine_deaths) * residual;
            }
            const float crowd = share > 0 ? std::max(0.0f, p / share - 1.0f) : 1.0f;
            // (serfs bear their lord's labour dues on top: serfdom.cpp)
            const float bound = !G.bond[g] && lv == LV_FARMING ? serf_share(c) : 0.0f;
            G.stress[g] = 0.8f * G.stress[g] + 0.2f * std::clamp(6.0f * residual / p + crowd + 0.25f * bound, 0.0f, 1.0f);
            // Who is to blame: contributions decay with the stress; a shortfall under a drought or an eruption
            // is put down to it (and later to the famine it causes).
            for (int k = 0; k < 3; ++k) {
                G.stress_amt[g * 3 + k] *= 0.8f;
                if (G.stress_amt[g * 3 + k] < 0.005f) { G.stress_amt[g * 3 + k] = 0; G.stress_ev[g * 3 + k] = 0; }
            }
            if (residual > 0 && state_.climate_cause[c])
                add_stress_cause(uint32_t(g), state_.climate_cause[c], 0.2f * std::clamp(6.0f * residual / p, 0.0f, 1.0f));
            // only famines worth a chronicle line
            if (famine >= 30.0f && famine >= 0.15f * p) famines.chunks[ci].push_back({uint32_t(g), famine, famine / p});
            // The enslaved work hard and die young, and raise fewer children (design doc: "Slavery"); they go nowhere
            // of their own will (flight, freedom and revolt are settled in slavery_year).
            if (G.bond[g]) {
                p = std::max(0.0f, p + 0.6f * growth - famine - kSlaveDeaths * p);
                G.pop[g] = p;
                continue;
            }
            p = std::max(0.0f, p + growth - famine);
            const float stress = G.stress[g];

            // Foragers outnumbered by farmers in their own cell marry into them, a little each year.
            if ((lv == LV_FORAGING || lv == LV_AQUATIC) && cell_pfarm_[c] > 2.0f * cell_pfor_[c] && p > 0) {
                uint32_t host = kNone;
                for (uint32_t i = cell_head_[c]; i != kNone; i = group_next_[i])
                    if (pop_start_[i] > 0 && G.livelihood[i] == LV_FARMING && !G.bond[i] && (host == kNone || pop_start_[i] > pop_start_[host])) host = i;
                if (host != kNone) {
                    const float a = p * float(P.absorb_rate);
                    moves.chunks[ci].push_back({uint32_t(g), host, a, 2});
                    p -= a;
                }
            }

            // Slow drift into neighbouring cells, weighted by room to spare and the cost of the way.
            const float sea_skill = group_mod(uint32_t(g), TE_SEA);   // boats, sails, outriggers
            int nt = 0;
            float W = 0;
            const int k = w.neighbour_count(c);
            for (int i = 0; i < k; ++i) {
                int32_t m = w.nbrs[6 * c + i];
                if (m < 0) continue;
                float pl = pull(uint32_t(m), lv, known);
                if (pl > 0) {
                    // (farmers shun land the raiders ride over: they go where it is safer)
                    if (lv == LV_FARMING && uint32_t(m) < state_.raid_pressure.size())
                        pl /= 1.0f + state_.raid_pressure[m] / 10.0f;
                    tgt[nt] = uint32_t(m);
                    wt[nt] = pl / cost(c, uint32_t(m), i);
                    W += wt[nt++];
                } else if ((lv == LV_AQUATIC || sea_skill >= 0.4f) && state_.land[m] < 0.5f && state_.ice[m] < 0.5f) {
                    // coastal foragers, and anyone with boats, can cross one cell of sea
                    for (int j = 0; j < w.neighbour_count(uint32_t(m)) && nt < 48; ++j) {
                        int32_t t = w.nbrs[6 * m + j];
                        if (t < 0 || uint32_t(t) == c) continue;
                        bool dup = false;
                        for (int q = 0; q < nt; ++q) dup = dup || tgt[q] == uint32_t(t);
                        for (int q = 0; q < k && !dup; ++q) dup = w.nbrs[6 * c + q] == t;
                        float pt = dup ? 0.0f : pull(uint32_t(t), lv, known) * std::min(1.0f, state_.capacity[t] / 300.0f);
                        if (pt <= 0) continue;
                        tgt[nt] = uint32_t(t);
                        wt[nt] = pt / float(P.sea_hop_cost) * (1.0f + sea_skill);
                        W += wt[nt++];
                    }
                }
            }
            if (W > 0 && p > 0) {
                const float crowding = std::max(0.0f, p / std::max(share, 1e-3f) - 0.7f);
                // Farmers seldom wander, but a crowded village sends its young to clear new fields nearby. Raiders drive
                // farmers off open land: where they come often, villages empty toward safer ground and walled towns.
                // At a raid pressure of 10 (about 1.5 raids a year: the Wild Fields of 1600-1647, seventy recorded Tatar
                // raids, when the open steppe stayed empty and its farmers fled to fortified towns) it moves them as
                // much as hunger does; less in proportion below, and not where rough ground or a castle shelters them.
                float fear = 0;
                if (lv == LV_FARMING && c < state_.raid_pressure.size()) {
                    const bool castle = c < state_.cell_castle.size() && state_.cell_castle[c];
                    const float open = std::clamp(1.0f - float(w.rugg[c]) / 600.0f, 0.0f, 1.0f) * (castle ? 0.5f : 1.0f);
                    fear = std::min(1.0f, state_.raid_pressure[c] / 10.0f) * open;
                }
                float drive = lv == LV_FARMING ? float(P.mobility) * restless * (0.05f + 1.5f * (stress + fear) + 3.0f * crowding)
                                               : mobility * (0.15f + 1.5f * stress + 0.5f * crowding);
                float m = p * std::min(drive, 0.3f) * W / (W + 0.5f) * (1.0f - bound);   // (serfs may not leave their lord's land)
                if (m >= 0.5f) {
                    float sent = 0;
                    for (int i = 0; i < nt; ++i) {
                        float a = m * wt[i] / W;
                        if (a < 0.25f) continue;
                        moves.chunks[ci].push_back({uint32_t(g), tgt[i], a, 0});
                        sent += a;
                    }
                    p -= sent;
                }
            }

            // Folk migration: under long stress, part of the group leaves for good, several cells away.
            // (foragers whose land farmers are taking drift away or marry in rather than set off as a new people)
            bool squeezed = false;
            if (lv == LV_FORAGING || lv == LV_AQUATIC) {
                squeezed = cell_pfarm_[c] > 0;
                for (int i = 0; i < k && !squeezed; ++i) {
                    int32_t m = w.nbrs[6 * c + i];
                    squeezed = m >= 0 && cell_pfarm_[m] > 0;
                }
            }
            if (!squeezed && stress > P.migration_stress && p > 100.0f) {
                Rng rng(state_.seed, SYS_MIGRATION, g, yr);
                const double lv_factor = (lv == LV_FARMING ? P.farm_mobility : lv == LV_HERDING ? 0.5 : 1.0) * double(restless);
                if (rng.uniform() < P.migration_chance * lv_factor * (1.0 - bound) * (stress - P.migration_stress) / (1.0 - P.migration_stress)) {
                    float frac = float(0.25 + 0.25 * rng.uniform());
                    int steps = 2 + int(rng.below(5));
                    uint32_t cur = c, visited[8] = {c};
                    int nv = 1;
                    for (int s = 0; s < steps; ++s) {
                        uint32_t bestc = kNone;
                        float bw = 0;
                        for (int i = 0; i < w.neighbour_count(cur); ++i) {
                            int32_t m = w.nbrs[6 * cur + i];
                            if (m < 0) continue;
                            bool seen = false;
                            for (int q = 0; q < nv; ++q) seen = seen || visited[q] == uint32_t(m);
                            float pl = seen ? 0.0f : pull(uint32_t(m), lv, known);
                            if (pl <= 0) continue;
                            float x = pl / cost(cur, uint32_t(m), i) * float(0.5 + rng.uniform());
                            if (x > bw) { bw = x; bestc = uint32_t(m); }
                        }
                        if (bestc == kNone) break;
                        cur = bestc;
                        if (nv < 8) visited[nv++] = cur;
                    }
                    if (cur != c) {
                        float a = p * frac;
                        moves.chunks[ci].push_back({uint32_t(g), cur, a, 1});
                        p -= a;
                    }
                }
            }
            G.pop[g] = p;
        }
    });
    // How fully each cell paid what it owed (the collectors' tallies: economy_year counts only what came in).
    if (assessed) {
        std::vector<float> o_c(n, 0.0f), p_c(n, 0.0f);
        for (size_t g = 0; g < slots; ++g)
            if (owed[g] > 0) { o_c[G.cell[g]] += owed[g]; p_c[G.cell[g]] += paid[g]; }
        state_.cell_paid.assign(n, 1.0f);
        for (uint32_t c = 0; c < n; ++c)
            if (o_c[c] > 0) state_.cell_paid[c] = p_c[c] / o_c[c];
    }

    // What the hungry bought comes out of the markets, and what full granaries could not hold goes in (in group order).
    if (markets) {
        // A market whose grain fed many hungry this year is remembered for it.
        std::vector<float> relief(state_.settlements.size(), 0.0f);
        for (size_t g = 0; g < slots; ++g) {
            const int32_t m = state_.cell_market[G.cell[g]];
            if (m >= 0 && size_t(m) < relief.size()) relief[size_t(m)] += grain_drawn[g];
        }
        // Only the year's greatest relief makes the chronicle, and only when it fed a multitude.
        size_t best = relief.size();
        for (size_t m = 0; m < relief.size(); ++m)
            if (relief[m] >= 10000.0f && state_.settlements[m].alive && (best == relief.size() || relief[m] > relief[best]))
                best = m;
        if (best < relief.size()) {
            Event e;
            e.year = int32_t(yr);
            e.type = EV_GRAIN_RELIEF;
            e.cell = uint32_t(best);
            e.amount = relief[best];
            log_event(e);
        }
    }
    if (markets)
        for (size_t g = 0; g < slots; ++g) {
            const int32_t m = state_.cell_market[G.cell[g]];
            if (m < 0 || size_t(m + 1) * kGoods > state_.market_stock.size()) continue;
            float& st = state_.market_stock[size_t(m) * kGoods + GD_GRAIN];
            st = std::max(0.0f, st - grain_drawn[g]) + grain_sold[g];
        }
    // Serial, in chunk order: famines, then arrivals.
    famines.apply([&](const Famine& f) {
        Event e;
        e.year = int32_t(yr);
        e.type = EV_FAMINE;
        e.cell = G.cell[f.group];
        e.culture = G.culture[f.group];
        e.amount = f.deaths;
        e.amount2 = f.share;
        e.cause = state_.climate_cause[e.cell];
        // One people's hunger in one crisis is one famine: join a famine of the same people from the last
        // few years (same cause) rather than logging each band's.
        uint32_t idx = 0xFFFFFFFFu;
        for (size_t k = state_.events.size(); k-- > 0;) {
            Event& o = state_.events[k];
            if (o.year < e.year - 4) break;
            if (o.type == EV_FAMINE && o.culture == e.culture && o.cause == e.cause) {
                o.amount += e.amount;
                o.amount2 = std::max(o.amount2, e.amount2);
                idx = uint32_t(k) + 1;   // (index + 1, as log_event returns)
                break;
            }
        }
        if (idx == 0xFFFFFFFFu) idx = log_event(e);
        G.last_famine[f.group] = idx;
        // The hardship that was the drought's is now the famine's (which the drought caused).
        bool moved = false;
        for (int k = 0; k < 3; ++k)
            if (G.stress_ev[size_t(f.group) * 3 + k] == e.cause && e.cause) { G.stress_ev[size_t(f.group) * 3 + k] = idx; moved = true; }
        if (!moved) add_stress_cause(f.group, idx, 0.2f * std::min(1.0f, 6.0f * f.share));
    });
    moves.apply([&](const Move& mv) {
        const uint32_t culture = G.culture[mv.group];
        // Movers take the seed and stock they will raise where they go; the rest is left behind.
        const uint32_t dest = mv.kind == 2 ? G.cell[mv.to] : mv.to;
        // (drifters to the next cell also keep what grows where they came from; the rare long migrations
        // look around where they arrive)
        const uint32_t from = G.cell[mv.group];
        uint64_t known = mv.kind == 1 ? usable_near(dest, G.known[mv.group])
                                      : usable_species(w, species_, farm_, dest, state_.temp[dest], state_.precip[dest], G.known[mv.group]);
        if (mv.kind != 1 && (G.known[mv.group] & ~known) && from != dest)
            known |= usable_species(w, species_, farm_, from, state_.temp[from], state_.precip[from], G.known[mv.group] & ~known);
        if (G.staple[mv.group] >= 0) known |= G.known[mv.group] & (1ull << G.staple[mv.group]);   // and what they live on
        const uint8_t lv = G.livelihood[mv.group];
        if (mv.kind == 2) {          // absorbed into the farmers of the same cell
            G.pop[mv.to] += mv.amount;
            G.known[mv.to] |= known;
            merge_tech(&G.tech[size_t(mv.to) * kMaxCommonTech], &G.tech[size_t(mv.group) * kMaxCommonTech], G.pop[mv.to] - mv.amount, mv.amount);
            return;
        }
        if (mv.kind == 0) {
            uint32_t largest = kNone;
            for (uint32_t i = cell_head_[mv.to]; i != kNone; i = group_next_[i]) {
                if (G.pop[i] <= 0) continue;
                if (G.bond[i]) continue;   // (free newcomers do not join the enslaved)
                if (G.culture[i] == culture && G.livelihood[i] == lv) {
                    G.pop[i] += mv.amount;
                    if (lv == LV_FARMING || lv == LV_HERDING) G.known[i] |= known;   // farmers bring their crops
                    merge_tech(&G.tech[size_t(i) * kMaxCommonTech], &G.tech[size_t(mv.group) * kMaxCommonTech], G.pop[i] - mv.amount, mv.amount);
                    return;
                }
                if (largest == kNone || G.pop[i] > G.pop[largest]) largest = i;
            }
            if (largest != kNone && mv.amount < 5.0f) {   // absorbed: a handful of newcomers don't change how a group lives
                G.pop[largest] += mv.amount;
                return;
            }
            if (largest == kNone && mv.amount < 2.0f) { G.pop[mv.group] += mv.amount; return; }  // too few to settle
            float dev[kTraits];
            std::copy_n(&G.dev[size_t(mv.group) * kTraits], kTraits, dev);
            uint32_t g = new_group(mv.to, culture, mv.amount, lv, known, G.language[mv.group], dev, mv.group);
            arrive(g, mv.to, 0);
            return;
        }
        // Colonists stay who they are: a small band, or one settling among its own people, joins them.
        bool kin_near = false;
        for (uint32_t i = cell_head_[mv.to]; i != kNone; i = group_next_[i])
            if (G.pop[i] > 0 && G.culture[i] == culture && !G.bond[i]) { kin_near = true; break; }
        // (foraging bands are small, so a hundred is already a people on the move)
        const float need = float(P.folk_culture_min) * (lv == LV_FORAGING || lv == LV_AQUATIC ? 0.33f : 1.0f);
        if (kin_near || mv.amount < need) {
            for (uint32_t i = cell_head_[mv.to]; i != kNone; i = group_next_[i])
                if (G.pop[i] > 0 && G.culture[i] == culture && G.livelihood[i] == lv && !G.bond[i]) {
                    G.pop[i] += mv.amount;
                    G.known[i] |= known;
                    merge_tech(&G.tech[size_t(i) * kMaxCommonTech], &G.tech[size_t(mv.group) * kMaxCommonTech], G.pop[i] - mv.amount, mv.amount);
                    return;
                }
            float dev[kTraits];
            std::copy_n(&G.dev[size_t(mv.group) * kTraits], kTraits, dev);
            const uint32_t g = new_group(mv.to, culture, mv.amount, lv, known, G.language[mv.group], dev, mv.group);
            arrive(g, mv.to, 0);
            return;
        }
        // A large folk migration into land beyond its own people's: the migrants stay who they are (they may
        // drift into a people of their own later, as any distant branch does). Its causes: whatever built up the
        // group's stress, weighted.
        std::vector<CauseLink> causes;
        for (int k = 0; k < 3; ++k) {
            const uint32_t ce = G.stress_ev[size_t(mv.group) * 3 + k];
            const float ca = G.stress_amt[size_t(mv.group) * 3 + k];
            if (ce && ca >= 0.02f) causes.push_back({ce, ca});
        }
        if (causes.empty()) {
            uint32_t lf = G.last_famine[mv.group];
            uint32_t fallback = lf && state_.events[lf - 1].year >= yr - 10 ? lf : state_.climate_cause[G.cell[mv.group]];
            if (fallback) causes.push_back({fallback, 1.0f});
        }
        Event e;
        e.year = int32_t(yr);
        e.type = EV_MIGRATION;
        e.cell = G.cell[mv.group];
        e.cell2 = mv.to;
        e.culture = culture;
        e.culture2 = culture;   // (the same people)
        e.amount = mv.amount;
        e.flags = lv;
        uint32_t ev = log_event(e, causes);
        float dev[kTraits];
        std::copy_n(&G.dev[size_t(mv.group) * kTraits], kTraits, dev);
        uint32_t g = new_group(mv.to, culture, mv.amount, lv, known, G.language[mv.group], dev, mv.group);
        arrive(g, mv.to, ev);
    });

    // Groups of one culture with the same way of life (and the same freedom) in the same cell become one group.
    for (uint32_t c = 0; c < n; ++c) {
        for (uint32_t a = cell_head_[c]; a != kNone; a = group_next_[a]) {
            if (G.pop[a] <= 0) continue;
            for (uint32_t b = group_next_[a]; b != kNone; b = group_next_[b]) {
                if (G.pop[b] <= 0 || G.culture[b] != G.culture[a] || G.livelihood[b] != G.livelihood[a] || G.bond[b] != G.bond[a] ||
                    G.faith[b] != G.faith[a])
                    continue;
                if (G.tribe[a] && G.tribe[b] && G.tribe[a] != G.tribe[b]) continue;   // (two tribes stay two; with kin of none, the larger part names it)
                const uint32_t keep = std::min(a, b), drop = std::max(a, b);
                G.stores[keep] += G.stores[drop];
                G.stress[keep] = (G.stress[keep] * G.pop[keep] + G.stress[drop] * G.pop[drop]) / (G.pop[keep] + G.pop[drop]);
                const float wk = G.pop[keep] / (G.pop[keep] + G.pop[drop]);
                for (int k = 0; k < kTraits; ++k)
                    G.dev[size_t(keep) * kTraits + k] = wk * G.dev[size_t(keep) * kTraits + k] + (1 - wk) * G.dev[size_t(drop) * kTraits + k];
                if (G.pop[drop] > G.pop[keep]) G.language[keep] = G.language[drop];
                for (int k = 0; k < 3; ++k)
                    add_stress_cause(keep, G.stress_ev[size_t(drop) * 3 + k], G.stress_amt[size_t(drop) * 3 + k]);
                if (G.pop[drop] > G.pop[keep]) G.tribe[keep] = G.tribe[drop];
                merge_tech(&G.tech[size_t(keep) * kMaxCommonTech], &G.tech[size_t(drop) * kMaxCommonTech], G.pop[keep], G.pop[drop]);
                G.pop[keep] += G.pop[drop];
                G.known[keep] |= G.known[drop];
                G.pop[drop] = 0;   // freed below
            }
        }
    }

    // Groups that dwindle away free their slot.
    for (size_t i = 0; i < G.slots(); ++i) {
        if (G.pop[i] >= 0 && G.pop[i] < 1.0f) {
            G.pop[i] = -1.0f;   // marks a free slot
            G.free.push_back(uint32_t(i));
        }
    }

    // Settlements: settled people per cell (farmers, and half of the fishing villages).
    std::vector<float> settled(n, 0.0f), top_pop(n, 0.0f);
    std::vector<uint32_t> top(n, kNone);
    for (size_t i = 0; i < G.slots(); ++i) {
        const float p = G.pop[i];
        if (p <= 0) continue;
        const uint32_t c = G.cell[i];
        const float s = G.livelihood[i] == LV_FARMING ? p : G.livelihood[i] == LV_AQUATIC ? 0.5f * p : 0.0f;
        settled[c] += s;
        if (s > top_pop[c] && !G.bond[i]) { top_pop[c] = s; top[c] = G.culture[i]; }   // (a town is named by its free people)
    }
    settlements_year(settled, top);
}

uint64_t Simulation::usable_near(uint32_t c, uint64_t known) const {
    // Usable here or in a neighbouring cell: people by the desert's edge know what grows down by the river,
    // and carry it across a day or two of empty land; a wide desert still parts them from it.
    const World& w = world_;
    uint64_t u = usable_species(w, species_, farm_, c, state_.temp[c], state_.precip[c], known);
    for (int k = 0; k < w.neighbour_count(c) && (known & ~u); ++k) {
        const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
        if (m >= 0) u |= usable_species(w, species_, farm_, uint32_t(m), state_.temp[m], state_.precip[m], known & ~u);
    }
    return u;
}

void Simulation::update_adaptation(int64_t yr) {
    const auto& ev = state_.events;
    if (dom_scanned_ > ev.size()) {
        dom_scanned_ = 0;
        for (auto& o : dom_origins_) o.clear();
    }
    for (; dom_scanned_ < ev.size(); ++dom_scanned_) {
        const Event& e = ev[dom_scanned_];
        if (e.type == EV_DOMESTICATION && e.culture2 < 64 && e.cell < world_.n)
            dom_origins_[e.culture2].push_back({world_.lat[e.cell], e.year});
    }
    for (size_t b = 0; b < species_.size() && b < 64; ++b) {
        if (dom_origins_[b].empty()) continue;   // never tamed (or known from the start): no limit
        float lo = 90, hi = -90;
        for (const auto& [lat, y] : dom_origins_[b]) {
            const float r = float(pop_.adapt_degrees + double(yr - y) / pop_.adapt_years_per_degree);
            lo = std::min(lo, lat - r);
            hi = std::max(hi, lat + r);
        }
        species_.set_adapted(b, lo, hi);
    }
}

void Simulation::domestication_year(const std::vector<float>& best) {
    const Groups& G = state_.groups;
    const int64_t yr = year();
    std::vector<std::pair<uint32_t, uint32_t>> done;   // (culture, bit)
    for (size_t k = 0; k < best.size(); ++k) {
        if (best[k] <= 0) continue;
        const uint32_t culture = uint32_t(k / 64), bit = uint32_t(k % 64);
        if (bit >= species_.size()) continue;
        const float diff = species_[bit].difficulty;
        if (diff <= 0) continue;
        // Each culture has its own luck with each species (seeded): some take far longer.
        Rng rng(state_.seed, SYS_DOMESTICATION, k, 0);
        const float luck = float(dm::exp(0.5 * rng.normal()));
        float& prog = state_.dom_progress[k];
        prog += best[k] / diff * luck * float(pop_.domestication_pace);
        if (prog >= 1.0f) done.push_back({culture, bit});
    }
    for (auto [culture, bit] : done) {
        state_.dom_progress[size_t(culture) * 64 + bit] = 0.0f;
        // Every group of the culture living among the wild species now knows the domestic one.
        uint32_t where = kNone;
        float most = 0;
        for (size_t g = 0; g < G.slots(); ++g) {
            if (G.pop[g] <= 0 || G.culture[g] != culture || !(world_.spcm[G.cell[g]] >> bit & 1)) continue;
            state_.groups.known[g] |= 1ull << bit;
            if (G.pop[g] > most) { most = G.pop[g]; where = G.cell[g]; }
        }
        if (where == kNone) continue;
        Event e;
        e.year = int32_t(yr);
        e.type = EV_DOMESTICATION;
        e.cell = where;
        e.culture = culture;
        e.culture2 = bit;
        e.flags = (state_.world_domesticated >> bit & 1) ? 0 : 1;
        state_.world_domesticated |= 1ull << bit;
        state_.dom_events.push_back(log_event(e) - 1);
    }
}

void Simulation::settlements_year(const std::vector<float>& settled, const std::vector<uint32_t>& top) {
    const uint32_t n = world_.n;
    const int64_t yr = year();
    std::vector<int32_t> at(n, -1);
    for (size_t i = 0; i < state_.settlements.size(); ++i)
        if (state_.settlements[i].alive) at[state_.settlements[i].cell] = int32_t(i);
    std::vector<uint8_t> camp(state_.settlements.size(), 0);   // a confederation's camp stands while it lasts
    for (const Polity& po : state_.polities)
        if ((po.flags & (PF_NOMAD | PF_ENDED)) == PF_NOMAD && po.capital < camp.size()) camp[po.capital] = 1;
    for (uint32_t c = 0; c < n; ++c) {
        const float s = settled[c];
        // Rank-size among villages of ~150 people, flattened for early farming societies (few places
        // stand out until later technology and states concentrate people).
        float largest = 0;
        if (s >= 300.0f) {
            const float villages = s / 150.0f;
            largest = s / (dm::log(villages) + 0.5772f) * float(pop_.settlement_primacy);
        } else {
            largest = 0.5f * s;
        }
        if (at[c] >= 0) {
            Settlement& st = state_.settlements[size_t(at[c])];
            if (camp[size_t(at[c])]) continue;
            st.pop = largest;
            st.peak = std::max(st.peak, largest);
            if (largest < pop_.settlement_lost) {
                st.alive = 0;
                Event e;
                e.year = int32_t(yr);
                e.type = EV_SETTLEMENT_ABANDONED;
                e.cell = c;
                e.culture = st.culture;
                e.culture2 = uint32_t(at[c]);
                e.amount = st.peak;
                log_event(e);
            }
        } else if (largest >= pop_.settlement_size && top[c] != kNone) {
            Settlement st;
            st.cell = c;
            st.culture = top[c];
            st.founded = int32_t(yr);
            st.pop = st.peak = largest;
            name_settlement(st);
            state_.settlements.push_back(st);
            Event e;
            e.year = int32_t(yr);
            e.type = EV_SETTLEMENT_FOUNDED;
            e.cell = c;
            e.culture = top[c];
            e.culture2 = uint32_t(state_.settlements.size() - 1);
            e.amount = largest;
            // Its cause: farming came to its people (or to the people they came from).
            for (uint32_t k = top[c]; k < state_.cultures.size();) {
                if (state_.cultures[k].first_farming) { e.cause = state_.cultures[k].first_farming; break; }
                if (!state_.cultures[k].parent) break;
                k = state_.cultures[k].parent - 1;
            }
            log_event(e);
        }
    }
}

double Simulation::total_population() const {
    double t = 0;
    for (float p : state_.groups.pop) t += p > 0 ? p : 0;
    return t;
}

size_t Simulation::live_groups() const {
    size_t k = 0;
    for (float p : state_.groups.pop) k += p > 0;
    return k;
}

void Simulation::cell_totals(std::vector<float>& pop, std::vector<uint32_t>& top) const {
    const Groups& G = state_.groups;
    pop.assign(world_.n, 0.0f);
    top.assign(world_.n, kNone);
    std::vector<float> best(world_.n, 0.0f);
    for (size_t i = 0; i < G.slots(); ++i) {
        float p = G.pop[i];
        if (p <= 0) continue;
        uint32_t c = G.cell[i];
        pop[c] += p;
        if (p > best[c] && !G.bond[i]) { best[c] = p; top[c] = G.culture[i]; }   // (the people of a cell are its free people)
    }
}

}  // namespace sim8
