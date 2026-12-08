// Raids and feuds between peoples (design doc: "Conflict", "Feuds and raids").
//
// Every year each pair of neighbouring cells held by different peoples may see a raid
// either way. The chance rises with the raiders' hunger, the victims' stores, a martial
// culture, a herder-farmer frontier and old grudges; it falls between kin and inside a
// polity that holds the land firmly. Raids are resolved statistically: a few dead, stores
// carried off, and a grudge between the two peoples. Grudges past a threshold become a
// feud (an event), which ends when the grudge fades or the two make peace. Only notable
// raids and massacres are logged one by one.
#include <algorithm>
#include <cmath>

#include "core/rng.h"
#include "sim/simulation.h"

namespace sim8 {

Grudge* Simulation::grudge(uint32_t a, uint32_t b, bool create) {
    if (a > b) std::swap(a, b);
    auto& v = state_.grudges;
    auto it = std::lower_bound(v.begin(), v.end(), std::make_pair(a, b),
                               [](const Grudge& g, const std::pair<uint32_t, uint32_t>& k) {
                                   return g.a < k.first || (g.a == k.first && g.b < k.second);
                               });
    if (it != v.end() && it->a == a && it->b == b) return &*it;
    if (!create) return nullptr;
    Grudge g;
    g.a = a;
    g.b = b;
    it = v.insert(it, g);
    return &*it;
}

void Simulation::build_cell_people() {
    const uint32_t n = world_.n;
    const Groups& G = state_.groups;
    cell_top_.assign(n, 0);
    cell_people_.assign(n, 0.0f);
    cell_tilled_.assign(n, 0.0f);
    cell_bond_.assign(n, 0.0f);
    for (size_t g = 0; g < G.slots(); ++g) {
        const float p = G.pop[g];
        if (p <= 0) continue;
        const uint32_t c = G.cell[g];
        cell_people_[c] += p;
        if (G.livelihood[g] == LV_FARMING || G.livelihood[g] == LV_HERDING) cell_tilled_[c] += p;
        if (G.bond[g]) { cell_bond_[c] += p; continue; }   // (the people of a cell are its free people)
        if (!cell_top_[c] || p > G.pop[cell_top_[c] - 1]) cell_top_[c] = uint32_t(g) + 1;
    }
}

void Simulation::raids_year() {
    const World& w = world_;
    const uint32_t n = w.n;
    Groups& G = state_.groups;
    const int32_t yr = int32_t(year());
    if (state_.raid_pressure.size() != n) state_.raid_pressure.assign(n, 0.0f);
    if (state_.cell_owner.size() != n) {
        state_.cell_owner.assign(n, 0);
        state_.cell_control.assign(n, 0.0f);
    }

    build_cell_people();   // who lives where this year (shared with the polity system)
    for (float& r : state_.raid_pressure) r *= 0.85f;

    auto martial = [&](uint32_t cu) { return state_.culture_traits[size_t(cu) * kTraits + T_MARTIAL]; };
    const PolityParams& P = pol_;
    const size_t edges = w.edges.size() / 2;
    for (size_t e = 0; e < edges; ++e) {
        const uint32_t a = uint32_t(w.edges[2 * e]), b = uint32_t(w.edges[2 * e + 1]);
        if (cell_people_[a] < 50 || cell_people_[b] < 50 || !cell_top_[a] || !cell_top_[b]) continue;
        for (int dir = 0; dir < 2; ++dir) {
            const uint32_t ca = dir ? b : a, cv = dir ? a : b;   // raiders' cell, victims' cell
            const uint32_t ga = cell_top_[ca] - 1, gv = cell_top_[cv] - 1;
            const uint32_t ka = G.culture[ga], kv = G.culture[gv];
            const bool same = ka == kv;
            const Grudge* gr = same ? nullptr : grudge(ka, kv, false);
            const float bad_blood = gr ? gr->value : 0.0f;
            double p = P.raid_rate;
            p *= 1.0 + 3.0 * std::max(0.0f, G.stress[ga] - 0.15f);                       // hunger
            p *= 1.0 + std::min(2.0f, 2.0f * G.stores[gv] / std::max(G.pop[gv], 1.0f));   // something to take
            p *= 1.0 + martial(ka);                                                        // raiding brings prestige
            const uint8_t la = G.livelihood[ga], lv = G.livelihood[gv];
            p *= la == LV_HERDING && lv == LV_FARMING ? 3.0 : la != lv ? 1.5 : 1.0;      // frontiers
            p *= same ? 0.15 : 1.0;                                                        // kin rarely raid kin
            p *= 1.0 + std::min(3.0f, bad_blood);
            // Inside a polity the ruler claims a monopoly on violence.
            if (state_.cell_owner[ca] && state_.cell_owner[ca] == state_.cell_owner[cv])
                p *= 1.0 - std::min(state_.cell_control[ca], state_.cell_control[cv]);
            Rng rng(state_.seed, SYS_RAID, uint64_t(e) * 2 + uint64_t(dir), uint64_t(yr - kStartYear));
            if (rng.uniform() >= p) continue;

            // Resolve: raiding party against defenders, on the defenders' ground.
            const float raiders = G.pop[ga] * 0.04f * (1.0f + 0.5f * martial(ka)) * (1.0f + group_mod(ga, TE_RAID));
            const float defenders = G.pop[gv] * 0.04f * (1.0f + 0.5f * martial(kv)) * (1.0f + float(w.rugg[cv]) / 1500.0f) *
                                    (1.0f + group_mod(gv, TE_DEFENCE));
            const bool won = rng.uniform() < raiders / std::max(raiders + defenders, 1.0f);
            float dead = (won ? 0.03f : 0.015f) * (raiders + defenders) * float(0.5 + rng.uniform());
            bool massacre = false;
            if (won && bad_blood > P.feud_threshold && martial(ka) > 0.3f && rng.uniform() < 0.03) {
                massacre = true;
                dead = G.pop[gv] * float(0.15 + 0.2 * rng.uniform());
            }
            float taken = 0;
            if (won) {
                taken = G.stores[gv] * 0.3f;
                G.stores[gv] -= taken;
                G.stores[ga] += taken;
            }
            // The losing side bears most of the dead.
            const float dv = std::min(G.pop[gv] - 1.0f, dead * (won ? 0.8f : 0.3f));
            const float da = std::min(G.pop[ga] - 1.0f, dead - std::max(dv, 0.0f));
            if (dv > 0) G.pop[gv] -= dv;
            if (da > 0) G.pop[ga] -= da;
            state_.raid_pressure[cv] += 1.0f;
            if (same) continue;
            Grudge* g = grudge(ka, kv, true);
            g->value += massacre ? 4.0f : won ? 1.0f : 0.6f;
            if (massacre || dead >= 150) {
                Event ev;
                ev.year = yr;
                ev.type = EV_RAID;
                ev.cell = cv;
                ev.culture = ka;
                ev.culture2 = kv;
                ev.amount = std::max(dv, 0.0f) + std::max(da, 0.0f);
                ev.amount2 = taken;
                ev.flags = massacre ? 1 : 0;
                std::vector<CauseLink> causes;
                if (g->feud) causes.push_back({g->feud, 0.6f});
                for (int k = 0; k < 3; ++k)
                    if (G.stress_ev[size_t(ga) * 3 + k])
                        causes.push_back({G.stress_ev[size_t(ga) * 3 + k], 0.4f * G.stress_amt[size_t(ga) * 3 + k] /
                                                                              std::max(G.stress[ga], 0.05f)});
                log_event(ev, causes);
            }
            if (!g->feud && g->value >= P.feud_threshold) {
                Event ev;
                ev.year = yr;
                ev.type = EV_FEUD_BEGINS;
                ev.cell = cv;
                ev.culture = ka;
                ev.culture2 = kv;
                std::vector<CauseLink> causes;
                for (int k = 0; k < 3; ++k)
                    if (G.stress_ev[size_t(ga) * 3 + k]) causes.push_back({G.stress_ev[size_t(ga) * 3 + k], G.stress_amt[size_t(ga) * 3 + k]});
                g = grudge(ka, kv, true);   // (the log may not move the grudge list, but be safe)
                g->feud = log_event(ev, causes);
            }
        }
    }

    // Grudges fade; feuds end when they do, or when the two peoples make peace.
    auto& v = state_.grudges;
    size_t out = 0;
    for (size_t i = 0; i < v.size(); ++i) {
        Grudge g = v[i];
        g.value *= float(pol_.grudge_decay);
        if (g.feud) {
            const float order = 0.5f * (state_.culture_traits[size_t(g.a) * kTraits + T_ORDER] +
                                        state_.culture_traits[size_t(g.b) * kTraits + T_ORDER]);
            Rng rng(state_.seed, SYS_RAID, uint64_t(g.a) * 1000003u + g.b, uint64_t(yr - kStartYear) + (1ull << 40));
            const bool peace = rng.uniform() < 0.01 * (1.0 + order);   // marriages and blood-price; easier under law
            if (peace || g.value < 0.25f * float(pol_.feud_threshold)) {
                Event ev;
                ev.year = yr;
                ev.type = EV_FEUD_ENDS;
                ev.culture = g.a;
                ev.culture2 = g.b;
                const Event& start = state_.events[g.feud - 1];
                ev.cell = start.cell;
                ev.amount = float(yr - start.year);
                ev.flags = peace ? 1 : 0;
                ev.cause = g.feud;
                log_event(ev);
                g.feud = 0;
                if (peace) g.value *= 0.3f;
            }
        }
        if (g.value < 0.05f && !g.feud) continue;
        v[out++] = g;
    }
    v.resize(out);
}

}  // namespace sim8
