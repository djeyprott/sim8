// Epidemics (design doc: "Epidemics").
//
// Diseases are born where many people live close together with their animals: crowd diseases (the poxes, the
// measles-like fevers) jump from herds and flocks to dense farming peoples. Plagues come out of wild rodents on the dry
// steppes and deserts, carried by their fleas along the roads of trade.
//
// Each cell keeps three masks of up to 64 living diseases: those raging there this year, those its people have met
// and are (for now) immune to, and those that are endemic there. A disease raging in a cell kills a share of its
// people, makes the survivors immune, and passes to neighbouring cells, along trade links and with armies, wherever
// the people have no immunity. Where the people of a cell and its neighbours are numerous enough (a crowd disease's
// critical community size), it never burns out: it becomes endemic, a disease of childhood that kills a few of each
// generation and protects the rest, and from there it spills over into the thinner peoples around. Elsewhere immunity
// fades as a new generation grows up that has never met it, and the next wave finds them defenceless. A people that
// has never met a disease at all (virgin soil) suffers it worst.
//
// Epidemics shake realms: a ruler may die of it, his armies melt away, his legitimacy suffers as the dying blame
// him. Where hands grow scarce, lords try to bind their peasants harder (serfdom.cpp), but near towns and markets the
// survivors can bargain or flee.
#include <algorithm>
#include <bit>
#include <cmath>

#include "core/dmath.h"
#include "core/rng.h"
#include "sim/disease_names.h"
#include "sim/farming.h"
#include "sim/simulation.h"

namespace sim8 {

namespace {
constexpr uint32_t kNone = 0xFFFFFFFFu;
constexpr double kContactPeople = 30000.0;   // people in a stricken cell for it to pass a sickness on at the full rate
constexpr double kContactNear = 5000.0;      // ...to a neighbour of at least this many
constexpr float kBusyRoad = 7500.0f;         // trade on a road (a year's value) that carries a sickness at the full rate
constexpr double kPlagueFade = 40.0;         // years over which a plague's pandemic fades (to 1/e)
constexpr double kCrowdMost = 9.0;           // a cell's weight in the birth of crowd diseases stops rising at 60,000 people
constexpr double kNewDiseaseMost = 0.006;     // the world's yearly chance of a new crowd disease never passes this
constexpr double kNewPlagueMost = 0.001;      // ...and of a new plague
// A new plague's yearly chance per 10,000 people of the dry, temperate lands. Fitted so that some 2.5 are born by
// 1000 BCE, the first most often around 3000 BCE: the oldest Yersinia pestis is from the Volga steppe nearly 5,000
// years ago, its common ancestor some 5,800 (Rasmussen et al. 2015), and several lineages were established in the
// Bronze Age (Spyrou et al. 2018). (At 1e-6, with towns' markets required, about 1 was expected by 1000 BCE: a
// third of runs had none.)
constexpr double kNewPlague = 2.5e-6;
constexpr float kPlagueAgain = 0.15f;         // a plague returning where it struck before kills this share of what it did then
constexpr double kPlagueReturn = 0.0007;      // a plague's yearly chance of breaking out of its homeland's rodents again
}  // namespace

void Simulation::epidemic_year(int32_t yr) {
    const World& w = world_;
    const uint32_t n = w.n;
    auto& D = state_.diseases;
    auto& OB = state_.outbreaks;
    Groups& G = state_.groups;
    const size_t np = state_.polities.size();
    if (state_.cell_exposed.size() < n) {
        state_.cell_exposed.resize(n, 0);
        state_.cell_endemic.resize(n, 0);
        state_.cell_infected.resize(n, 0);
        state_.cell_sick_year.resize(n, kNoSickness);
    }
    if (state_.cell_met.size() < n) state_.cell_met.resize(n, 0);
    auto& MET = state_.cell_met;
    if (state_.disease_slot.size() < 64) state_.disease_slot.resize(64, 0);
    auto& EX = state_.cell_exposed;
    auto& EN = state_.cell_endemic;
    auto& IN = state_.cell_infected;
    if (cell_people_.size() != n) build_cell_people();
    const uint64_t stock = species().mask(ROLE_HERD) | species().mask(ROLE_FARM_ANIMAL);

    // A new disease, now and then, where dense farming peoples live with their animals, or out of the rodents of the
    // dry lands where trade passes.
    {
        Rng rng(state_.seed, SYS_EPIDEMIC, 1ull << 40, uint64_t(yr - kStartYear));
        double crowd = 0, plague = 0;
        std::vector<float> wc(n, 0.0f), wp(n, 0.0f);
        for (uint32_t c = 0; c < n; ++c) {
            const float p = cell_people_[c];
            if (p < 5000.0f || !cell_top_[c]) continue;
            const uint32_t top = cell_top_[c] - 1;
            if (G.livelihood[top] == LV_FARMING) {
                const int beasts = std::popcount(G.known[top] & stock);
                if (p >= 10000.0f && beasts)   // (rising with the crowding, up to the critical size of a town's hinterland)
                    crowd += wc[c] = float(std::min(double(p / 20000.0f) * (p / 20000.0f), kCrowdMost) * std::min(beasts, 4) / 4.0);
            }
            // (the rodents of the dry grasslands, among whoever lives there: the oldest plague is among steppe herders,
            // not in market towns)
            if (state_.precip[c] < 500.0f && state_.temp[c] > 0.0f && state_.temp[c] < 22.0f)
                plague += wp[c] = p / 10000.0f;
        }
        int free_slot = -1;
        for (int s = 0; s < 64 && free_slot < 0; ++s)
            if (!state_.disease_slot[size_t(s)]) free_slot = s;
        const double u = rng.uniform();
        // (However many crowded districts there are, a truly new crowd disease is rare: a handful in the classical millennium.)
        const double pc = std::min(5e-6 * crowd, kNewDiseaseMost), pp = std::min(kNewPlague * plague, kNewPlagueMost);
        if (free_slot >= 0 && u < pc + pp) {
            const bool is_plague = u >= pc;
            const auto& wt = is_plague ? wp : wc;
            double pick = rng.uniform() * (is_plague ? plague : crowd);
            uint32_t at = kNone;
            for (uint32_t c = 0; c < n && at == kNone; ++c) {
                pick -= wt[c];
                if (wt[c] > 0 && pick <= 0) at = c;
            }
            if (at != kNone) {
                Disease d;
                d.origin = at;
                d.emerged = yr;
                d.slot = uint8_t(free_slot);
                d.plague = is_plague ? 1 : 0;
                if (is_plague) {
                    d.lethality = float(0.2 + 0.2 * rng.uniform());
                    d.spread = float(0.15 + 0.15 * rng.uniform());
                    d.ccs = 1e12f;   // (never endemic among people: it lives on in the rodents of its homeland)
                    d.waning = float(0.08 + 0.04 * rng.uniform());
                    d.name = uint8_t(rng.below(16) << 4 | (8 + rng.below(4)));
                } else {
                    d.lethality = float(0.06 + 0.16 * rng.uniform());
                    d.spread = float(0.25 + 0.35 * rng.uniform());
                    d.ccs = float(30000.0 + 170000.0 * rng.uniform());
                    d.waning = float(0.02 + 0.02 * rng.uniform());
                    d.name = uint8_t(rng.below(16) << 4 | rng.below(8));
                    const uint64_t b = G.known[cell_top_[at] - 1] & stock;
                    int k = int(rng.below(uint32_t(std::popcount(b))));
                    for (int i = 0; i < 64; ++i)
                        if (b >> i & 1 && k-- == 0) d.host = uint32_t(i) + 1;
                }
                Event e;
                e.year = yr;
                e.type = EV_DISEASE_EMERGES;
                e.culture = uint32_t(D.size());
                e.cell = at;
                e.culture2 = state_.cell_owner[at] ? state_.cell_owner[at] - 1 : kNone;
                e.flags = d.plague;
                e.spare = d.name;
                e.amount = d.lethality;
                d.cause = log_event(e);
                D.push_back(d);
                state_.disease_slot[size_t(free_slot)] = uint32_t(D.size());
                IN[at] |= 1ull << free_slot;
            }
        }
        // Plagues break out of their homeland's rodents again, when none is raging.
        for (uint32_t k = 0; k < D.size(); ++k) {
            Disease& d = D[k];
            if (!d.plague || d.gone || d.wave) continue;
            // (Rarely: pandemics came centuries apart, when the rodents' plague found its way into towns and trade.)
            if (rng.uniform() < kPlagueReturn) IN[d.origin] |= 1ull << d.slot;   // (Justinian's plague, the Black Death: centuries apart)
        }
    }

    // Trade links between cells (both ways), with how much passes along them: a disease travels with traders and their
    // goods, so a busy road carries it far more surely than a track a few pedlars walk.
    struct Road {
        uint32_t from, to;
        float traffic;   // 0..1
        bool operator<(const Road& o) const {   // (a total order: two roads may join the same cells)
            return from != o.from ? from < o.from : to != o.to ? to < o.to : traffic < o.traffic;
        }
    };
    std::vector<Road> trade;
    for (const TradeLink& l : state_.trade_links) {
        if (l.a >= state_.settlements.size() || l.b >= state_.settlements.size()) continue;
        const uint32_t a = state_.settlements[l.a].cell, b = state_.settlements[l.b].cell;
        if (a == b) continue;
        const float traffic = std::min(1.0f, l.flow / kBusyRoad);
        trade.push_back({a, b, traffic});
        trade.push_back({b, a, traffic});
    }
    std::sort(trade.begin(), trade.end());
    std::vector<uint64_t> next(n, 0);
    std::vector<float> rate(n, 0.0f), dom_rate(n, 0.0f);
    std::vector<int8_t> dom(n, -1);
    std::vector<double> epi_dead(64, 0.0);
    std::vector<uint32_t> worst_cell(64, kNone);
    std::vector<float> worst_dead(64, 0.0f);
    std::vector<uint32_t> endemic_cells(64, 0);
    auto immune = [&](uint32_t c, uint64_t bit) { return ((EX[c] | EN[c] | next[c]) & bit) != 0; };
    auto catches = [&](uint32_t m, uint64_t bit) {
        if (state_.land[m] < 0.5f || cell_people_[m] < 50.0f || immune(m, bit)) return;
        next[m] |= bit;
    };
    auto add_rate = [&](uint32_t c, int s, float r) {
        rate[c] = 1.0f - (1.0f - rate[c]) * (1.0f - r);
        if (r > dom_rate[c]) {
            dom_rate[c] = r;
            dom[c] = int8_t(s);
        }
    };
    for (uint32_t c = 0; c < n; ++c) {
        const uint64_t raging = IN[c] & ~EX[c] & ~EN[c], endemic = EN[c];
        if (!raging && !endemic) continue;
        for (uint64_t m = endemic; m; m &= m - 1) ++endemic_cells[size_t(std::countr_zero(m))];
        const float pop = cell_people_[c];
        for (int s = 0; s < 64; ++s) {
            const uint64_t bit = 1ull << s;
            if (!((raging | endemic) & bit) || !state_.disease_slot[size_t(s)]) continue;
            const Disease& d = D[state_.disease_slot[size_t(s)] - 1];
            Rng rng(state_.seed, SYS_EPIDEMIC, uint64_t(c) * 64 + uint64_t(s), uint64_t(yr - kStartYear));
            if (raging & bit) {
                // It sweeps the cell: a share falls sick, and of them a share dies; the rest are immune. Where it has
                // been before, only those born since have no defence (virgin soil suffers it whole).
                const float r = (d.plague ? 0.4f : 0.5f) * d.lethality * ((MET[c] & bit) ? (d.plague ? kPlagueAgain : 0.04f) : 1.0f);
                add_rate(c, s, r);
                epi_dead[size_t(s)] += r * pop;
                if (r * pop > worst_dead[size_t(s)]) {
                    worst_dead[size_t(s)] = r * pop;
                    worst_cell[size_t(s)] = c;
                }
                EX[c] |= bit;
                MET[c] |= bit;
                if (r >= 0.05f) state_.cell_sick_year[c] = yr;   // (a great dying: remembered by the survivors, and their lords)
                // On to the neighbours, along the roads of trade, and with the armies. Contact needs people on both
                // sides: thinly settled lands pass a sickness on slowly, and it may burn out among them. A plague's
                // pandemic fades within a century or two, as the rats and fleas that carry it into towns die back.
                const double fade = d.plague && d.wave ? dm::exp(-double(yr - OB[d.wave - 1].started) / kPlagueFade) : 1.0;
                const double reach = d.spread * std::min(1.0, pop / kContactPeople) * (d.plague ? 0.3 : 1.0) * fade;
                for (int k = 0; k < w.neighbour_count(c); ++k) {
                    const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
                    if (m >= 0 && rng.uniform() < reach * std::min(1.0, cell_people_[size_t(m)] / kContactNear)) catches(uint32_t(m), bit);
                }
                const Road key{c, 0, -1.0f};
                for (auto it = std::lower_bound(trade.begin(), trade.end(), key); it != trade.end() && it->from == c; ++it)
                    if (rng.uniform() < (d.plague ? 0.7 : 0.4) * d.spread * 2.0 * it->traffic * fade) catches(it->to, bit);
            } else {
                // Endemic: a disease of childhood, which kills a few and protects the rest, and spills over into the
                // peoples around who have no immunity.
                add_rate(c, s, 0.001f * d.lethality);
                const double reach = 0.3 * d.spread * std::min(1.0, pop / 20000.0);
                for (int k = 0; k < w.neighbour_count(c); ++k) {
                    const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
                    if (m >= 0 && !(EN[m] & bit) && rng.uniform() < reach * std::min(1.0, cell_people_[size_t(m)] / kContactNear))
                        catches(uint32_t(m), bit);
                }
            }
            // Endemic where the people here and around are many enough to keep it alive; when they are too few, it
            // dies out of them (and they are no longer immune, once a generation has passed).
            if (!d.plague) {
                float cluster = pop;
                for (int k = 0; k < w.neighbour_count(c); ++k) {
                    const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
                    if (m >= 0 && ((EN[m] | EX[m] | IN[m]) & bit)) cluster += cell_people_[m];
                }
                if (cluster >= d.ccs) EN[c] |= bit;
                else if ((EN[c] & bit) && cluster < 0.5f * d.ccs) EN[c] &= ~bit;
            }
        }
    }
    // Armies carry it from camp to camp: a side that stood in a stricken cell brings it to the others it stood in.
    {
        const auto& AS = state_.army_steps;
        for (size_t i = 0; i < AS.size(); ++i) {
            const uint64_t sick = IN[AS[i].cell] & ~(EN[AS[i].cell]);
            if (!sick) continue;
            for (size_t j = 0; j < AS.size(); ++j) {
                if (j == i || AS[j].war != AS[i].war || AS[j].side != AS[i].side) continue;
                Rng rng(state_.seed, SYS_EPIDEMIC, (uint64_t(i) << 20 | j) + (2ull << 40), uint64_t(yr - kStartYear));
                for (int s = 0; s < 64; ++s)
                    if ((sick >> s & 1) && rng.uniform() < 0.5) catches(AS[j].cell, 1ull << s);
            }
        }
    }
    // Immunity fades as new generations grow up (where it is not endemic).
    for (uint32_t c = 0; c < n; ++c) {
        uint64_t fading = EX[c] & ~EN[c];
        if (!fading) continue;
        Rng rng(state_.seed, SYS_EPIDEMIC, uint64_t(c) + (3ull << 40), uint64_t(yr - kStartYear));
        for (int s = 0; s < 64; ++s)
            if ((fading >> s & 1) && state_.disease_slot[size_t(s)] && rng.uniform() < D[state_.disease_slot[size_t(s)] - 1].waning)
                EX[c] &= ~(1ull << s);
    }

    // Waves: when a disease kills many outside the lands where it is endemic, the chronicle opens an epidemic; when it
    // dies down, it closes it with its toll.
    for (int s = 0; s < 64; ++s) {
        if (!state_.disease_slot[size_t(s)]) continue;
        const uint32_t di = state_.disease_slot[size_t(s)] - 1;
        Disease& d = D[di];
        const double dead = epi_dead[size_t(s)];
        if (!d.wave && dead >= 1000.0) {
            Outbreak o;
            o.disease = di;
            o.started = yr;
            o.ended = kAlive;
            o.origin = worst_cell[size_t(s)];
            Event e;
            e.year = yr;
            e.type = EV_EPIDEMIC;
            e.culture = di;
            e.cell = o.origin;
            e.culture2 = state_.cell_owner[o.origin] ? state_.cell_owner[o.origin] - 1 : kNone;
            e.spare = d.name;
            e.flags = d.plague;
            o.cause = log_event(e, {{d.cause, 1.0f}});
            OB.push_back(o);
            d.wave = uint32_t(OB.size());
        }
        if (d.wave) {
            Outbreak& o = OB[d.wave - 1];
            o.dead += float(dead);
            if (dead >= 1.0) ++o.years;
            if (dead < 300.0) {
                o.ended = yr;
                Event e;
                e.year = yr;
                e.type = EV_EPIDEMIC_ENDS;
                e.culture = di;
                e.cell = o.origin;
                e.amount = o.dead;
                e.amount2 = float(yr - o.started);
                e.spare = d.name;
                e.flags = d.plague;
                log_event(e, {{o.cause, 1.0f}});
                d.wave = 0;
            }
        }
        d.dead += float(dead);
        if (dead >= 1.0 || endemic_cells[size_t(s)]) d.last_seen = yr;
        // A crowd disease that has not been seen for three centuries is gone from the world: its slot is freed.
        if (!d.plague && !d.wave && yr - d.last_seen > 300) {
            d.gone = 1;
            state_.disease_slot[size_t(s)] = 0;
            for (uint32_t c = 0; c < n; ++c) {
                EX[c] &= ~(1ull << s);
                EN[c] &= ~(1ull << s);
                MET[c] &= ~(1ull << s);
                next[c] &= ~(1ull << s);
            }
        }
    }

    // The dying, cell by cell, and what it does to the realms.
    std::vector<float> realm_dead(np, 0.0f);
    std::vector<int8_t> realm_dom(np, -1);
    std::vector<float> realm_dom_dead(np, 0.0f);
    bool any = false;
    for (uint32_t c = 0; c < n; ++c) {
        if (rate[c] <= 0) continue;
        any = true;
        const uint32_t o = state_.cell_owner[c];
        const float dead = rate[c] * cell_people_[c];
        if (o && o <= np) {
            realm_dead[o - 1] += dead;
            if (dom[c] >= 0 && dead > realm_dom_dead[o - 1] && dom_rate[c] > 0.005f) {
                realm_dom_dead[o - 1] = dead;
                realm_dom[o - 1] = dom[c];
            }
        }
    }
    if (any) {
        for (size_t g = 0; g < G.slots(); ++g) {
            if (G.pop[g] <= 0) continue;
            const uint32_t c = G.cell[g];
            if (rate[c] <= 0) continue;
            G.pop[g] = std::max(0.5f, G.pop[g] * (1.0f - rate[c]));
            if (dom[c] >= 0 && dom_rate[c] >= 0.01f) {
                const Disease& d = D[state_.disease_slot[size_t(dom[c])] - 1];
                if (d.wave) add_stress_cause(uint32_t(g), OB[d.wave - 1].cause, std::min(0.5f, 2.0f * dom_rate[c]));
            }
        }
    }
    auto& F = state_.figures;
    for (uint32_t p = 0; p < np; ++p) {
        Polity& po = state_.polities[p];
        if ((po.flags & PF_ENDED) || realm_dead[p] <= 0 || realm_dom[p] < 0) continue;
        const float share = realm_dead[p] / std::max(po.pop, 1.0f);
        if (share < 0.05f || realm_dead[p] < 500.0f) continue;
        const uint32_t ds = state_.disease_slot[size_t(realm_dom[p])];
        if (!ds) continue;
        const Disease& d = D[ds - 1];
        Event e;
        e.year = yr;
        e.type = EV_PLAGUE_TOLL;
        e.culture2 = p;
        e.culture = ds - 1;
        e.amount = realm_dead[p];
        e.amount2 = share;
        e.spare = d.name;
        e.flags = d.plague;
        const uint32_t ev = log_event(e, d.wave ? std::vector<CauseLink>{{OB[d.wave - 1].cause, 1.0f}} : std::vector<CauseLink>{{d.cause, 1.0f}});
        const float cost = std::min(0.1f, share);
        po.legitimacy = std::max(0.0f, po.legitimacy - cost);
        add_legitimacy_cause(p, ev, cost);
        po.army *= std::max(0.0f, 1.0f - 0.5f * share);
        Rng rng(state_.seed, SYS_EPIDEMIC, uint64_t(p) + (4ull << 40), uint64_t(yr - kStartYear));
        if (po.ruler && F[po.ruler - 1].died == kAlive && rng.uniform() < std::min(0.5, 1.5 * share)) figure_dies(po.ruler - 1, 4, ev);
    }
    IN.swap(next);
    if (any) build_cell_people();
}

}  // namespace sim8
