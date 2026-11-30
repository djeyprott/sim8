// Population: forager groups, carrying capacity, growth and famine, drift and
// folk migrations, and the starting population of 10,000 BCE.
// (design doc: "Population and migration")
#include <algorithm>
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
    const double npp = std::min(3000.0 * (1.0 - std::exp(-0.000664 * P)), 3000.0 / (1.0 + std::exp(1.315 - 0.119 * T)));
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
    const double river = pop_.river_density * std::clamp(std::log10(std::max(1.0f, w.upar[c]) / 1e4) / 2.0, 0.0, 1.0);
    if (aquatic) *aquatic = coastal + river > terrestrial;
    return float(w.area[c] * land * (terrestrial + coastal + river));
}

void Simulation::compute_capacity() {
    const uint32_t n = world_.n;
    state_.capacity.resize(n);
    cell_aquatic_.resize(n);
    jobs_.parallel_for(n, kCellChunk, [&](size_t b, size_t e, size_t) {
        for (size_t c = b; c < e; ++c) {
            bool aq = false;
            state_.capacity[c] = cell_capacity(uint32_t(c), &aq);
            cell_aquatic_[c] = aq ? LV_AQUATIC : LV_FORAGING;
        }
    });
}

uint32_t Simulation::new_group(uint32_t cell, uint32_t culture, float pop, uint8_t livelihood) {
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
        g.last_famine.push_back(0);
    }
    g.cell[i] = cell;
    g.culture[i] = culture;
    g.pop[i] = pop;
    g.stores[i] = 0;
    g.stress[i] = 0;
    g.livelihood[i] = livelihood;
    g.last_famine[i] = 0;
    if (group_next_.size() < g.pop.size()) group_next_.resize(g.pop.size(), kNone);
    if (!cell_head_.empty()) {
        group_next_[i] = cell_head_[cell];
        cell_head_[cell] = i;
    }
    return i;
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
        const double x = std::cos(la) * std::cos(lo), y = std::cos(la) * std::sin(lo), z = std::sin(la);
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

    // One group per settled cell; its culture is its region's.
    const int regions = w.regions();
    state_.cultures.assign(size_t(regions), Culture{});
    std::vector<uint8_t> culture_seen(size_t(regions), 0);
    for (uint32_t c = 0; c < n; ++c) {
        if (!reached[c]) continue;
        int32_t r = w.rgid[c];
        if (r < 0) continue;
        if (!culture_seen[r]) {
            culture_seen[r] = 1;
            state_.cultures[r].origin_cell = c;
            state_.cultures[r].founded = int32_t(kStartYear);
        }
        float p = float(pop_.start_fill) * state_.capacity[c];
        if (p < 1.0f) continue;
        uint32_t g = new_group(c, uint32_t(r), p, cell_aquatic_[c]);
        state_.groups.stores[g] = 0.5f * float(pop_.store_years) * p;
    }
    for (uint32_t c = 0; c < n; ++c)
        if (reached[c] && !state_.settled_landmass[c]) mark_landmass(c);
}

void Simulation::population_year() {
    const World& w = world_;
    const int64_t yr = year();
    const uint32_t n = w.n;
    Groups& G = state_.groups;
    compute_capacity();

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

    auto pull = [&](uint32_t m) -> float {
        float cap = state_.capacity[m];
        if (cap <= 0) return 0.0f;
        return std::max(0.02f, (cap - cell_pop_[m]) / cap);
    };
    auto cost = [&](uint32_t a, uint32_t b, int k) -> float {
        float cst = 1.0f + std::fabs(float(std::max<int16_t>(w.elev[a], 0) - std::max<int16_t>(w.elev[b], 0))) / 800.0f +
                    float(w.rugg[b]) / 1500.0f;
        uint8_t f = w.eflg[size_t(w.nedg[6 * a + k])];
        if (f & 4) cst = std::min(cst, 1.5f);           // a pass
        if ((f & 1) && !(f & 2)) cst += 0.3f;            // fording a large river
        return cst;
    };

    struct Move { uint32_t group, to; float amount; uint32_t kind; };   // kind 0 drift, 1 folk migration
    struct Famine { uint32_t group; float deaths, share; };
    Intents<Move> moves;
    Intents<Famine> famines;
    const size_t chunks = JobSystem::chunk_count(slots, kGroupChunk);
    moves.reset(chunks);
    famines.reset(chunks);
    const PopulationParams& P = pop_;

    jobs_.parallel_for(slots, kGroupChunk, [&](size_t b, size_t e, size_t ci) {
        uint32_t tgt[48];
        float wt[48];
        for (size_t g = b; g < e; ++g) {
            float p = G.pop[g];
            if (p <= 0) continue;
            const uint32_t c = G.cell[g];
            const float share = cell_pop_[c] > 0 ? state_.capacity[c] * p / cell_pop_[c] : 0.0f;
            G.livelihood[g] = cell_aquatic_[c];
            // This year's luck: game, fish and plant harvests swing locally from year to year.
            Rng luck(state_.seed, SYS_POPULATION, g, yr);
            const float harvest = share * std::exp(float(P.harvest_sigma * luck.normal()));

            // Food: growth when there is enough, stores in good years, famine when stores run out.
            float growth = 0, famine = 0, residual = 0;
            if (harvest >= p) {
                G.stores[g] = std::min(G.stores[g] + 0.5f * (harvest - p), float(P.store_years) * p);
                // near-full growth until food gets tight: populations press on what the land can feed
                growth = float(P.max_growth) * p * std::clamp(4.0f * (share / p - 1.0f), 0.0f, 1.0f);
            } else {
                float deficit = p - harvest, take = std::min(G.stores[g], deficit);
                G.stores[g] -= take;
                residual = deficit - take;
                famine = float(P.famine_deaths) * residual;
            }
            const float crowd = share > 0 ? std::max(0.0f, p / share - 1.0f) : 1.0f;
            G.stress[g] = 0.8f * G.stress[g] + 0.2f * std::clamp(6.0f * residual / p + crowd, 0.0f, 1.0f);
            // only famines worth a chronicle line
            if (famine >= 30.0f && famine >= 0.15f * p) famines.chunks[ci].push_back({uint32_t(g), famine, famine / p});
            p = std::max(0.0f, p + growth - famine);
            const float stress = G.stress[g];

            // Slow drift into neighbouring cells, weighted by room to spare and the cost of the way.
            int nt = 0;
            float W = 0;
            const int k = w.neighbour_count(c);
            for (int i = 0; i < k; ++i) {
                int32_t m = w.nbrs[6 * c + i];
                if (m < 0) continue;
                float pl = pull(uint32_t(m));
                if (pl > 0) {
                    tgt[nt] = uint32_t(m);
                    wt[nt] = pl / cost(c, uint32_t(m), i);
                    W += wt[nt++];
                } else if (G.livelihood[g] == LV_AQUATIC && state_.land[m] < 0.5f && state_.ice[m] < 0.5f) {
                    // coastal foragers can cross one cell of sea
                    for (int j = 0; j < w.neighbour_count(uint32_t(m)) && nt < 48; ++j) {
                        int32_t t = w.nbrs[6 * m + j];
                        if (t < 0 || uint32_t(t) == c) continue;
                        bool dup = false;
                        for (int q = 0; q < nt; ++q) dup = dup || tgt[q] == uint32_t(t);
                        for (int q = 0; q < k && !dup; ++q) dup = w.nbrs[6 * c + q] == t;
                        float pt = dup ? 0.0f : pull(uint32_t(t)) * std::min(1.0f, state_.capacity[t] / 300.0f);
                        if (pt <= 0) continue;
                        tgt[nt] = uint32_t(t);
                        wt[nt] = pt / float(P.sea_hop_cost);
                        W += wt[nt++];
                    }
                }
            }
            if (W > 0 && p > 0) {
                float drive = float(P.mobility) * (G.livelihood[g] == LV_AQUATIC ? 0.5f : 1.0f) *
                              (0.15f + 1.5f * stress + 0.5f * std::max(0.0f, p / std::max(share, 1e-3f) - 0.7f));
                float m = p * std::min(drive, 0.3f) * W / (W + 0.5f);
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
            if (stress > P.migration_stress && p > 60.0f) {
                Rng rng(state_.seed, SYS_MIGRATION, g, yr);
                if (rng.uniform() < P.migration_chance * (stress - P.migration_stress) / (1.0 - P.migration_stress)) {
                    float frac = float(0.25 + 0.25 * rng.uniform());
                    int steps = 2 + int(rng.below(5));
                    uint32_t cur = c, visited[8] = {c};
                    int nv = 1;
                    for (int s = 0; s < steps; ++s) {
                        uint32_t best = kNone;
                        float bw = 0;
                        for (int i = 0; i < w.neighbour_count(cur); ++i) {
                            int32_t m = w.nbrs[6 * cur + i];
                            if (m < 0) continue;
                            bool seen = false;
                            for (int q = 0; q < nv; ++q) seen = seen || visited[q] == uint32_t(m);
                            float pl = seen ? 0.0f : pull(uint32_t(m));
                            if (pl <= 0) continue;
                            float x = pl / cost(cur, uint32_t(m), i) * float(0.5 + rng.uniform());
                            if (x > bw) { bw = x; best = uint32_t(m); }
                        }
                        if (best == kNone) break;
                        cur = best;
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
        G.last_famine[f.group] = log_event(e);
    });
    moves.apply([&](const Move& mv) {
        const uint32_t culture = G.culture[mv.group];
        if (mv.kind == 0) {
            uint32_t largest = kNone;
            for (uint32_t i = cell_head_[mv.to]; i != kNone; i = group_next_[i]) {
                if (G.pop[i] <= 0) continue;
                if (G.culture[i] == culture) { G.pop[i] += mv.amount; return; }
                if (largest == kNone || G.pop[i] > G.pop[largest]) largest = i;
            }
            if (largest != kNone && mv.amount < 5.0f) { G.pop[largest] += mv.amount; return; }   // absorbed
            if (largest == kNone && mv.amount < 2.0f) { G.pop[mv.group] += mv.amount; return; }  // too few to settle
            uint32_t g = new_group(mv.to, culture, mv.amount, cell_aquatic_[mv.to]);
            arrive(g, mv.to, 0);
            return;
        }
        // A folk migration founds a daughter culture.
        uint32_t lf = G.last_famine[mv.group];
        uint32_t cause = lf && state_.events[lf - 1].year >= yr - 10 ? lf : state_.climate_cause[G.cell[mv.group]];
        Event e;
        e.year = int32_t(yr);
        e.type = EV_MIGRATION;
        e.cell = G.cell[mv.group];
        e.cell2 = mv.to;
        e.culture = culture;
        e.culture2 = uint32_t(state_.cultures.size());
        e.amount = mv.amount;
        e.cause = cause;
        uint32_t ev = log_event(e);
        Culture cu;
        cu.parent = culture + 1;
        cu.origin_cell = mv.to;
        cu.founded = int32_t(yr);
        cu.cause = ev;
        state_.cultures.push_back(cu);
        uint32_t g = new_group(mv.to, e.culture2, mv.amount, cell_aquatic_[mv.to]);
        arrive(g, mv.to, ev);
    });

    // Groups that dwindle away free their slot.
    for (size_t i = 0; i < G.slots(); ++i) {
        if (G.pop[i] >= 0 && G.pop[i] < 1.0f) {
            G.pop[i] = -1.0f;   // marks a free slot
            G.free.push_back(uint32_t(i));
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
        if (p > best[c]) { best[c] = p; top[c] = G.culture[i]; }
    }
}

}  // namespace sim8
