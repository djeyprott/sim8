// Tribes (design doc: "Tribes").
//
// A confederation is made of tribes: herders of one people under a chief whose line leads them. Herding clans in a
// confederation's land belong to the tribe of their kin nearby, or found one. Each tribe holds to the confederation's
// leader as far as he is strong, rich and of its own people, and it is fed and near his camp; a tribe that loses
// faith leaves, and a tribe on its own may join a confederation nearby. When the confederation moves, each tribe
// decides whether to follow (design doc, after the Kalmyks of 1771, the Yuezhi and the Oirats); when its leader dies,
// each decides whether to hold to his heir, and a strong tribe that will not may raise a confederation of its own
// (the Bulgar hordes after Kubrat). A confederation can only hold the land of its own tribes.
#include <algorithm>
#include <cmath>

#include "core/rng.h"
#include "sim/simulation.h"

namespace sim8 {

namespace {
constexpr uint32_t kNone = 0xFFFFFFFFu;
}  // namespace

uint32_t Simulation::found_tribe(uint32_t culture, uint32_t cell, uint32_t polity1, uint32_t chief) {
    const int32_t yr = int32_t(year());
    if (chief == kNone) {
        Rng rng(state_.seed, SYS_TRIBES, uint64_t(state_.tribes.size()) * 7 + 5, uint64_t(yr - kStartYear));
        chief = new_figure(culture, 0, yr - 28 - int32_t(rng.below(20)), 0, 0, 0, 0);
    }
    quiet_orgs_ = true;   // (a clan founding its tribe is not news; its deeds are)
    const uint32_t o = found_org(OK_TRIBE, 0, culture, chief, 0, 0, {});
    quiet_orgs_ = false;
    Tribe t;
    t.org = o;
    t.polity = polity1;
    t.home = cell;
    t.loyalty = 0.6f;
    t.since = yr;
    state_.tribes.push_back(t);
    return uint32_t(state_.tribes.size() - 1);
}

void Simulation::end_tribe(uint32_t t) {
    Tribe& tr = state_.tribes[t];
    if (state_.orgs[tr.org].ended == kAlive) {
        quiet_orgs_ = true;
        dissolve_org(tr.org, 0);
        quiet_orgs_ = false;
    }
    tr.polity = 0;
    Groups& G = state_.groups;
    for (size_t g = 0; g < G.slots(); ++g)
        if (G.tribe[g] == t + 1) G.tribe[g] = 0;
}

uint32_t Simulation::royal_tribe(uint32_t p) const {
    const Polity& po = state_.polities[p];
    const uint32_t c = po.capital_cell;
    if (c >= cell_top_.size() || !cell_top_[c]) return 0;
    const uint32_t t = state_.groups.tribe[cell_top_[c] - 1];
    return t && state_.tribes[t - 1].polity == p + 1 ? t : 0;
}

void Simulation::tribes_join_around(uint32_t p, uint32_t cell, int steps) {
    const World& w = world_;
    std::vector<uint32_t> ring{cell};
    for (int s = 0; s < steps; ++s) {
        const size_t end = ring.size();
        for (size_t i = 0; i < end; ++i)
            for (int k = 0; k < w.neighbour_count(ring[i]); ++k) {
                const int32_t m = w.nbrs[6 * size_t(ring[i]) + size_t(k)];
                if (m >= 0 && std::find(ring.begin(), ring.end(), uint32_t(m)) == ring.end()) ring.push_back(uint32_t(m));
            }
    }
    const int32_t yr = int32_t(year());
    for (Tribe& t : state_.tribes)
        if (!t.polity && state_.orgs[t.org].ended == kAlive && std::find(ring.begin(), ring.end(), t.home) != ring.end()) {
            t.polity = p + 1;
            t.loyalty = 0.6f;
            t.since = yr;
        }
}

// A war leader's camp, and his confederation: the founding of the herders' realm (also for a horde that breaks away).
uint32_t Simulation::found_confederation(uint32_t c, uint32_t leader, std::vector<CauseLink> causes, uint32_t parent1, uint8_t route,
                                         float herders) {
    const int32_t yr = int32_t(year());
    Settlement st;
    st.cell = c;
    st.culture = state_.figures[leader].culture;
    st.founded = yr;
    st.pop = st.peak = std::max(0.3f * (c < cell_people_.size() ? cell_people_[c] : 0.0f), 300.0f);
    name_settlement(st);
    state_.settlements.push_back(st);
    const uint32_t camp = uint32_t(state_.settlements.size() - 1);
    if (state_.governors.size() < state_.settlements.size()) state_.governors.resize(state_.settlements.size(), 0);
    if (state_.circumscription.size() < state_.settlements.size()) state_.circumscription.resize(state_.settlements.size(), -1.0f);
    const uint32_t np = new_polity(st.culture, camp, leader, parent1, route, std::move(causes), 1);
    Polity& po = state_.polities[np];
    po.flags |= PF_NOMAD;
    po.army = 0.08f * herders;
    po.legitimacy = 0.5f;
    if (state_.slave_law.size() <= np) state_.slave_law.resize(np + 1, SLAW_LAWFUL);
    return np;
}

void Simulation::tribes_year(int32_t yr) {
    const World& w = world_;
    auto& T = state_.tribes;
    Groups& G = state_.groups;
    const uint32_t n = w.n;
    auto alive_t = [&](uint32_t t) { return state_.orgs[T[t].org].ended == kAlive; };
    auto confed = [&](uint32_t p1) {   // a living confederation
        return p1 && (state_.polities[p1 - 1].flags & (PF_NOMAD | PF_ENDED)) == PF_NOMAD;
    };

    // Count each tribe: its people (with their slaves), where most of them are, how hungry they are.
    const size_t nt = T.size();
    std::vector<float> people(nt, 0.0f), hunger(nt, 0.0f), most(nt, 0.0f);
    for (size_t g = 0; g < G.slots(); ++g) {
        if (G.pop[g] <= 0 || !G.tribe[g]) continue;
        if (G.livelihood[g] != LV_HERDING && !G.bond[g]) {   // (herders who settle to farm, or take to the hunt, leave their tribe)
            G.tribe[g] = 0;
            continue;
        }
        const uint32_t t = G.tribe[g] - 1;
        people[t] += G.pop[g];
        hunger[t] += G.stress[g] * G.pop[g];
        if (G.pop[g] > most[t]) {
            most[t] = G.pop[g];
            T[t].home = G.cell[g];
        }
    }
    for (uint32_t t = 0; t < nt; ++t) {
        if (!alive_t(t)) continue;
        T[t].people = people[t];
        state_.orgs[T[t].org].men = 0.1f * people[t];   // (its fighting men: a herdsman is a warrior, as in its confederation)
        if (people[t] > 0) hunger[t] /= people[t];
        // Too few to be a tribe, or long on their own and scattered among their kin: the name is forgotten.
        if (people[t] < 100.0f || (!T[t].polity && yr - T[t].since > 150)) {
            end_tribe(t);
            continue;
        }
        if (T[t].polity && !confed(T[t].polity)) {   // its confederation is gone (or settled down as a kingdom)
            T[t].polity = 0;
            T[t].since = yr;
        }
    }

    // Herding clans in a confederation's land with no tribe join their kin's tribe nearby, or found one.
    std::vector<uint32_t> cell_tribe(n, 0);
    std::vector<float> cell_best(n, 0.0f);
    for (size_t g = 0; g < G.slots(); ++g)
        if (G.pop[g] > 0 && G.tribe[g] && !G.bond[g] && G.livelihood[g] == LV_HERDING && G.pop[g] > cell_best[G.cell[g]]) {
            cell_best[G.cell[g]] = G.pop[g];
            cell_tribe[G.cell[g]] = G.tribe[g];
        }
    const size_t slots = G.slots();
    std::vector<uint32_t> near;
    for (size_t g = 0; g < slots; ++g) {
        if (G.pop[g] <= 0 || G.tribe[g] || G.bond[g] || G.livelihood[g] != LV_HERDING) continue;
        const uint32_t c = G.cell[g], o = state_.cell_owner[c];
        if (!confed(o)) continue;
        near.assign(1, c);
        for (size_t i = 0; i < near.size() && i < 7; ++i)   // (the cell, and two rings around it)
            for (int k = 0; k < w.neighbour_count(near[i]); ++k) {
                const int32_t m = w.nbrs[6 * size_t(near[i]) + size_t(k)];
                if (m >= 0 && std::find(near.begin(), near.end(), uint32_t(m)) == near.end()) near.push_back(uint32_t(m));
            }
        uint32_t join = 0;
        for (uint32_t m : near) {
            const uint32_t x = cell_tribe[m];
            if (x && T[x - 1].polity == o && state_.orgs[T[x - 1].org].culture == G.culture[g] && alive_t(x - 1)) {
                join = x;
                break;
            }
        }
        if (!join && G.pop[g] >= 200.0f) {
            join = found_tribe(G.culture[g], c, o, kNone) + 1;
            cell_tribe[c] = join;
        }
        G.tribe[g] = join;
    }
    // Their slaves belong with their masters' tribe.
    for (size_t g = 0; g < G.slots(); ++g) {
        if (G.pop[g] <= 0 || !G.bond[g] || G.tribe[g]) continue;
        const uint32_t c = G.cell[g];
        if (!confed(state_.cell_owner[c]) || !cell_top_[c]) continue;
        G.tribe[g] = G.tribe[cell_top_[c] - 1];
    }

    // Loyalty: a tribe holds to a leader who is strong, rich and of its own people, while it is fed and near his camp.
    const size_t np = state_.polities.size();
    std::vector<uint32_t> royal(np, 0);
    for (uint32_t p = 0; p < np; ++p)
        if (confed(p + 1)) royal[p] = royal_tribe(p);
    for (uint32_t t = 0; t < T.size(); ++t) {
        if (!alive_t(t) || !T[t].polity) continue;
        const uint32_t p = T[t].polity - 1;
        if (royal[p] == t + 1) {
            T[t].loyalty = 1.0f;
            continue;
        }
        const Polity& po = state_.polities[p];
        const bool kin = state_.orgs[T[t].org].culture == po.culture;
        const double km = km_between(T[t].home, po.capital_cell);
        const double h = t < hunger.size() ? hunger[t] : 0.0;
        const double target = 0.45 + (kin ? 0.2 : 0.0) + 0.5 * (po.legitimacy - 0.5) + (po.treasury > 0 ? 0.1 : -0.1) -
                              0.8 * std::max(0.0, h - 0.15) - 0.25 * std::min(1.0, km / 1200.0);
        T[t].loyalty = float(T[t].loyalty + 0.25 * (target - T[t].loyalty));
        Rng rng(state_.seed, SYS_TRIBES, uint64_t(t) * 7 + 2, uint64_t(yr - kStartYear));
        if (T[t].loyalty < 0.3f && rng.uniform() < 0.15) {
            T[t].polity = 0;
            T[t].since = yr;
            T[t].loyalty = 0.5f;
            if (T[t].people >= 500.0f) {
                Event e;
                e.year = yr;
                e.type = EV_TRIBE_LEAVES;
                e.culture2 = p;
                e.culture = T[t].org;
                e.cell = T[t].home;
                e.amount = T[t].people;
                log_event(e, legitimacy_causes(p));
            }
        }
    }

    // A tribe on its own, at the edge of a confederation's land, may join it: for its plunder, or for safety.
    for (uint32_t t = 0; t < T.size(); ++t) {
        if (!alive_t(t) || T[t].polity || yr - T[t].since < 10 || T[t].people < 100.0f) continue;
        const uint32_t c = T[t].home;
        uint32_t q = 0;
        for (int k = -1; k < w.neighbour_count(c) && !q; ++k) {
            const int32_t m = k < 0 ? int32_t(c) : w.nbrs[6 * size_t(c) + size_t(k)];
            if (m >= 0 && confed(state_.cell_owner[m])) q = state_.cell_owner[m];
        }
        if (!q) continue;
        const Polity& qo = state_.polities[q - 1];
        const bool kin = state_.orgs[T[t].org].culture == qo.culture;
        const double h = t < hunger.size() ? hunger[t] : 0.0;
        Rng rng(state_.seed, SYS_TRIBES, uint64_t(t) * 7 + 3, uint64_t(yr - kStartYear));
        if (rng.uniform() >= 0.05 * (0.5 + qo.legitimacy) * (kin ? 1.5 : 1.0) * (1.0 + h)) continue;
        T[t].polity = q;
        T[t].since = yr;
        T[t].loyalty = 0.5f;
        if (T[t].people >= 1000.0f) {
            Event e;
            e.year = yr;
            e.type = EV_TRIBE_JOINS;
            e.culture2 = q - 1;
            e.culture = T[t].org;
            e.cell = c;
            e.amount = T[t].people;
            log_event(e);
        }
    }
}

// The leader is dead. First, whether his heir can hold the confederation at all: only if it was going well (as
// before tribes). If he cannot, it falls apart along its tribes. If he can, each tribe still decides whether to hold
// to him: his own tribe does; the others as he was strong and they loyal and kin; if too few hold, it falls apart
// all the same. A strong tribe that will not hold may raise a confederation of its own under its chief.
bool Simulation::tribes_succession(uint32_t p, uint32_t cause) {
    const int32_t yr = int32_t(year());
    auto& T = state_.tribes;
    const Polity& po = state_.polities[p];
    const float leg = po.legitimacy;
    const uint32_t pc = po.culture, capital = po.capital_cell;
    Rng rng(state_.seed, SYS_TRIBES, uint64_t(p) * 7 + 1, uint64_t(yr - kStartYear));
    std::vector<uint32_t> members;
    for (uint32_t t = 0; t < T.size(); ++t)
        if (T[t].polity == p + 1 && state_.orgs[T[t].org].ended == kAlive) members.push_back(t);
    if (members.empty()) {   // (a confederation of no tribes: it holds as it was going)
        if (rng.uniform() >= 0.25 + 0.7 * double(leg)) {
            end_polity(p, 0, {{cause, 1.0f}});
            return true;
        }
        return false;
    }
    const uint32_t royal = royal_tribe(p);
    const bool holds = rng.uniform() < 0.25 + 0.7 * double(leg);
    float total = 0, gone = 0;
    std::vector<uint32_t> leave;
    for (uint32_t t : members) {
        total += T[t].people;
        if (holds && t + 1 == royal) continue;
        const bool kin = state_.orgs[T[t].org].culture == pc;
        const double stay = std::clamp(0.5 + 0.5 * leg + 0.3 * (T[t].loyalty - 0.5) + (kin ? 0.1 : -0.1), 0.02, 0.98);
        if (holds && rng.uniform() < stay) continue;
        leave.push_back(t);
        gone += T[t].people;
    }
    if (leave.empty()) return false;
    for (uint32_t t : leave) {
        T[t].polity = 0;
        T[t].since = yr;
        T[t].loyalty = 0.3f;
    }
    const bool falls = !holds || total - gone < 0.4f * total;
    Event e;
    e.year = yr;
    e.type = EV_HORDE_SPLITS;
    e.culture2 = p;
    e.amount = gone;
    e.amount2 = float(leave.size());
    e.flags = falls ? 1 : 0;
    const uint32_t ev = log_event(e, {{cause, 1.0f}});
    if (falls) end_polity(p, 0, {{ev, 1.0f}});
    // The strongest tribes that would not hold: their chiefs may proclaim hordes of their own.
    std::sort(leave.begin(), leave.end(), [&](uint32_t a, uint32_t b) {
        return T[a].people != T[b].people ? T[a].people > T[b].people : a < b;
    });
    int made = 0;
    for (uint32_t t : leave) {
        // (a tribe strong enough to stand against the heir: 2,000 people, and a fifth of the confederation)
        if (made >= 2 || T[t].people < std::max(2000.0f, 0.2f * total)) break;
        const Organization& og = state_.orgs[T[t].org];
        if (!og.leader || state_.figures[og.leader - 1].died != kAlive || state_.figures[og.leader - 1].role == FR_RULER) continue;
        const uint32_t home = T[t].home;
        if (home == capital || (state_.cell_owner[home] && state_.polities[state_.cell_owner[home] - 1].capital_cell == home)) continue;
        if (rng.uniform() >= 0.5) continue;
        const uint32_t np = found_confederation(home, og.leader - 1, {{ev, 1.0f}}, p + 1, 8, T[t].people);
        T[t].polity = np + 1;
        T[t].loyalty = 1.0f;
        T[t].since = yr;
        ++made;
    }
    return falls;
}

}  // namespace sim8
