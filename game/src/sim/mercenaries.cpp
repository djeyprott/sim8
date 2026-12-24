// Mercenary companies (design doc: "Mercenary companies").
//
// A company is soldiers who fight for pay under a captain they choose. It forms from the remnant of a conquered realm's
// army, or is raised among a warlike people when a realm at war wants men and has silver. Realms at war hire the
// companies within reach that they can pay a year for. A hired company marches with its paymaster's army, shares its
// losses and its plunder. Paid each month, it fights; unpaid for three months, it turns: it deserts and plunders its
// paymaster on the way, or goes over to the enemy for better pay, or, stronger than the loyal troops beside it, seizes
// a town and rules it. Between wars a company lives on its chest; when that is gone it lives off the land around it,
// and its men drift away, until the last of them settle where they stand.
#include <algorithm>
#include <cmath>

#include "core/rng.h"
#include "sim/simulation.h"

namespace sim8 {

namespace {
constexpr uint32_t kNone = 0xFFFFFFFFu;
constexpr double kReachKm = 1500.0;     // how far a company will march for a contract
constexpr double kRecruitKm = 1200.0;   // how far a realm sends to raise one among a warlike people
}  // namespace

// The young men of a people who would sign on with a company: those the land pushes off it (hunger, crowding, a lord's
// dues: the group's stress), the more readily the more warlike their people. Poor, crowded, warlike hills fill
// companies (the Swiss, Cretans, Arcadians); a fed plain sends few.
float Simulation::willing_men(uint32_t g) const {
    const Groups& G = state_.groups;
    if (G.pop[g] <= 0 || G.bond[g]) return 0.0f;
    const float martial = state_.culture_traits[size_t(G.culture[g]) * kTraits + T_MARTIAL];
    return kFightingMen * G.pop[g] * std::clamp(G.stress[g], 0.0f, 1.0f) * 0.5f * (1.0f + martial);
}

uint32_t Simulation::found_company(uint32_t culture, uint32_t captain, float men, float chest, uint32_t cell, std::vector<CauseLink> causes) {
    const uint32_t o = found_org(OK_MERCENARIES, 0, culture, captain, 0, 0, std::move(causes));
    Organization& og = state_.orgs[o];
    og.members = og.men = men;
    og.wealth = chest;   // (what they carry: a beaten army's war chest; a new company lives on its advance)
    Figure& f = state_.figures[captain];
    f.talent[TL_WAR] = uint8_t(std::min(255, f.talent[TL_WAR] + 40));
    f.role = FR_WAR_LEADER;
    Company c;
    c.org = o;
    c.cell = cell;
    c.men = c.muster = men;
    state_.companies.push_back(c);
    return uint32_t(state_.companies.size() - 1);
}

void Simulation::merc_sync(uint32_t wi) {
    const War& W = state_.wars[wi];
    for (Company& c : state_.companies)
        if (c.war == wi + 1) c.men = c.share * W.men[c.side];
}

void Simulation::merc_reshare(uint32_t wi) {
    const War& W = state_.wars[wi];
    for (Company& c : state_.companies)
        if (c.war == wi + 1) c.share = W.men[c.side] > 0 ? std::min(1.0f, c.men / W.men[c.side]) : 0.0f;
}

float Simulation::merc_men(uint32_t wi, int side) const {
    float m = 0;
    for (const Company& c : state_.companies)
        if (c.war == wi + 1 && c.side == side) m += c.share * state_.wars[wi].men[side];
    return m;
}

void Simulation::merc_release(uint32_t wi, uint8_t result) {
    merc_sync(wi);
    const War& W = state_.wars[wi];
    for (Company& c : state_.companies) {
        if (c.war != wi + 1) continue;
        // The winners' companies share the spoils.
        const bool won = (c.side == 0 && (result == WR_TRIBUTE || result == WR_CONQUERED)) || (c.side == 1 && result == WR_FAILED);
        if (won) {   // (out of the beaten side's treasury, as far as it goes)
            Polity& L = state_.polities[W.side[1 - c.side]];
            const float spoils = std::min(0.3f * c.men, std::max(L.treasury, 0.0f));
            L.treasury -= spoils;
            state_.orgs[c.org].wealth += spoils;
            state_.orgs[c.org].earned += spoils;
        }
        state_.orgs[c.org].members = state_.orgs[c.org].men = c.men;
        c.cell = W.cell[c.side];
        c.employer = c.war = 0;
        c.share = 0;
        c.unpaid = 0;
        c.idle = 0;
    }
}

void Simulation::merc_month(uint32_t wi, int month, int32_t yr) {
    bool any = false;
    for (const Company& c : state_.companies) any |= c.war == wi + 1;
    if (!any) return;
    merc_sync(wi);
    for (size_t k = 0; k < state_.companies.size(); ++k) {
        if (state_.companies[k].war != wi + 1) continue;
        Company& c = state_.companies[k];
        // Not yet come: hired later this year than this month's fighting.
        if (c.contract && c.contract <= state_.events.size()) {
            const Event& h = state_.events[c.contract - 1];
            if (h.year == yr && forced_day_ >= 0 && int(h.day) >= forced_day_) continue;
        }
        Organization& og = state_.orgs[c.org];
        Polity& P = state_.polities[c.employer - 1];
        const float monthly = c.pay / 12.0f;
        if (P.treasury >= monthly) {
            P.treasury -= monthly;
            og.wealth += monthly;
            og.earned += monthly;
            c.unpaid = 0;
        } else {
            c.unpaid = uint8_t(std::min(255, c.unpaid + 1));
        }
        og.members = og.men = c.men;
        if (c.unpaid < 2) continue;
        Rng rng(state_.seed, SYS_MERCS, uint64_t(k) * 4 + 3, uint64_t(yr - kStartYear) * 12 + uint64_t(month));
        if (rng.uniform() >= 0.4) continue;
        // Unpaid too long: they turn.
        War& W = state_.wars[wi];
        const int s = c.side;
        const uint32_t p = c.employer - 1, en = W.side[1 - s];
        Polity& E = state_.polities[en];
        Event e;
        e.year = yr;
        e.type = EV_MERC_TURNS;
        e.culture2 = c.org;
        e.culture = p;
        e.cell = W.cell[s];
        e.amount = c.men;
        const float loyal = std::max(0.0f, W.men[s] - c.men);
        if (!(E.flags & PF_NOMAD) && E.treasury >= 0.5f * c.pay && rng.uniform() < 0.4) {
            // The enemy pays better.
            W.men[s] = std::max(0.0f, W.men[s] - c.men);
            W.men[1 - s] += c.men;
            c.side = uint8_t(1 - s);
            c.employer = en + 1;
            c.unpaid = 0;
            E.treasury -= 0.25f * c.pay;
            og.wealth += 0.25f * c.pay;
            e.flags = 1;
            e.cell2 = en + 1;
            c.contract = log_event(e, {{c.contract, 1.0f}});
            merc_reshare(wi);
            continue;
        }
        const uint32_t town = c.men >= 500.0f && c.men >= loyal && rng.uniform() < 0.6 ? province_town(p, W.cell[s]) : 0;
        W.men[s] = loyal;
        const uint32_t cell = W.cell[s];
        if (!town) {
            // They desert, and help themselves to what they were owed on the way.
            const float plunder = 0.3f * c.men;
            P.treasury -= plunder;
            P.legitimacy = std::max(0.0f, P.legitimacy - 0.03f);
            og.wealth += plunder;
            e.flags = 0;
            e.amount2 = plunder;
            const uint32_t ev = log_event(e, {{c.contract, 1.0f}});
            add_legitimacy_cause(p, ev, 0.03f);
            c.employer = c.war = 0;
            c.share = 0;
            c.unpaid = 0;
            c.cell = cell;
            merc_reshare(wi);
            continue;
        }
        // Stronger than the loyal troops beside them: they take a town, and their captain rules it.
        e.flags = 2;
        const uint32_t ev = log_event(e, {{c.contract, 1.0f}});
        const float men = c.men, chest = og.wealth;
        const uint32_t cu = og.culture, org = c.org;
        uint32_t cap = og.leader && state_.figures[og.leader - 1].died == kAlive ? og.leader - 1 : kNone;
        c.employer = c.war = 0;
        c.share = 0;
        c.men = 0;
        merc_reshare(wi);
        if (cap == kNone) cap = new_figure(cu, 0, yr - 30 - int32_t(rng.below(15)), 0, 0, 0, 0);
        dissolve_org(org, ev);
        const uint32_t nr = new_polity(cu, town - 1, cap, p + 1, 7, {{ev, 1.0f}}, 1);
        state_.events[ev - 1].cell2 = nr + 1;
        state_.polities[nr].army = men;
        state_.polities[nr].treasury = chest;
        rebellion_war(p, nr, false, ev, yr);   // (the war list may grow: nothing above is held by reference)
        if (state_.wars[wi].ended != kAlive) return;
    }
}

void Simulation::mercs_year(int32_t yr) {
    const World& w = world_;
    auto& F = state_.figures;
    Groups& G = state_.groups;

    // The idle: they live on their chest, then off the land; their men drift away; at last they settle.
    struct Ravage { size_t company; uint32_t cell; };
    std::vector<Ravage> ravage;
    for (size_t k = 0; k < state_.companies.size(); ++k) {
        Company& c = state_.companies[k];
        Organization& og = state_.orgs[c.org];
        if (og.ended != kAlive || c.employer) continue;
        Rng rng(state_.seed, SYS_MERCS, uint64_t(k) * 4 + 1, uint64_t(yr - kStartYear));
        c.idle = uint16_t(std::min(65535, c.idle + 1));
        og.wealth -= 0.15f * c.men;   // a quarter of their pay, to live on
        if (og.wealth < 0) {
            og.wealth = 0;
            c.men *= 0.92f;
            if (state_.cell_owner[c.cell] && c.men >= 300.0f && rng.uniform() < 0.6) ravage.push_back({k, c.cell});
        } else if (c.men < c.muster) {
            // It makes up its losses from the young men where it stands, as far as its chest pays their bounties.
            const uint32_t top = c.cell < cell_top_.size() ? cell_top_[c.cell] : 0;
            if (top && G.pop[top - 1] > 0 && !G.bond[top - 1]) {
                const float add = std::min({c.muster - c.men, og.wealth / kMercRecruit, willing_men(top - 1)});
                if (add > 0) {
                    G.pop[top - 1] -= add;
                    c.men += add;
                    og.wealth -= add * kMercRecruit;
                }
            }
        }
        if (c.men < 100.0f || c.idle > 40) {
            // The last of them settle where they stand, among whoever lives there.
            const uint32_t top = c.cell < cell_top_.size() ? cell_top_[c.cell] : 0;
            if (top && G.pop[top - 1] > 0) G.pop[top - 1] += c.men;
            c.men = 0;
            dissolve_org(c.org, 0);
            continue;
        }
        og.members = og.men = c.men;
    }
    if (!ravage.empty()) {
        std::vector<float> dead(ravage.size(), 0.0f), taken(ravage.size(), 0.0f);
        std::vector<uint32_t> at(w.n, kNone);   // (one company to a cell)
        for (size_t r = 0; r < ravage.size(); ++r)
            if (at[ravage[r].cell] == kNone) at[ravage[r].cell] = uint32_t(r);
        for (size_t g = 0; g < G.slots(); ++g) {
            if (G.pop[g] <= 0 || at[G.cell[g]] == kNone || G.bond[g]) continue;
            const uint32_t r = at[G.cell[g]];
            const float d = 0.01f * G.pop[g], t = 0.3f * G.stores[g];
            G.pop[g] = std::max(1.0f, G.pop[g] - d);
            G.stores[g] -= t;
            dead[r] += d;
            taken[r] += t;
        }
        for (size_t r = 0; r < ravage.size(); ++r) {
            Company& c = state_.companies[ravage[r].company];
            state_.orgs[c.org].wealth += taken[r];
            if (dead[r] + taken[r] < 50.0f) continue;
            Event e;
            e.year = yr;
            e.type = EV_MERC_RAVAGES;
            e.culture2 = c.org;
            e.culture = state_.cell_owner[c.cell] - 1;
            e.cell = c.cell;
            e.amount = dead[r];
            e.amount2 = taken[r];
            log_event(e, {{c.contract, 1.0f}});
        }
    }

    // Hiring: a realm at war that is outnumbered, and has silver, sends for men.
    std::vector<uint32_t> grounds;   // where a warlike people could furnish a company (built when first wanted)
    bool grounds_built = false;
    for (uint32_t wi = 0; wi < state_.wars.size(); ++wi) {
        if (state_.wars[wi].ended != kAlive || state_.wars[wi].aim == WA_RAID) continue;
        for (int s = 0; s < 2; ++s) {
            const War& W = state_.wars[wi];
            const uint32_t p = W.side[s], en = W.side[1 - s];
            if (state_.polities[p].flags & (PF_ENDED | PF_NOMAD)) continue;
            Rng rng(state_.seed, SYS_MERCS, uint64_t(wi) * 4 + 2 + uint64_t(s), uint64_t(yr - kStartYear));
            // What it can afford: what it has in hand (keeping a quarter back), and no more than two-fifths of its income on
            // hired men in all (a long war can still empty the treasury: then the hired men go unpaid).
            float paying = 0;
            for (const Company& c : state_.companies)
                if (c.employer == p + 1) paying += c.pay;
            const float income = p < income_.size() ? income_[p] : 0.0f;
            for (int tries = 0; tries < 2; ++tries) {
                const War& W2 = state_.wars[wi];
                const Polity& P = state_.polities[p];
                const float afford = std::min(0.75f * P.treasury, 0.4f * income - paying);   // a year's pay, at most
                if (W2.men[s] >= 1.1f * W2.men[1 - s] || afford < kMercPay * 200.0f) break;
                // The largest free company within reach that it can pay a year for.
                uint32_t best = kNone;
                for (uint32_t k = 0; k < state_.companies.size(); ++k) {
                    const Company& c = state_.companies[k];
                    if (c.employer || c.men < 200.0f || state_.orgs[c.org].ended != kAlive) continue;
                    if (kMercPay * c.men > afford || km_between(c.cell, P.capital_cell) > kReachKm) continue;
                    if (best == kNone || c.men > state_.companies[best].men) best = k;
                }
                if (best == kNone && rng.uniform() < 0.3) {
                    // Raise one among a warlike people nearby.
                    if (!grounds_built) {
                        grounds_built = true;
                        for (uint32_t c = 0; c < w.n && c < cell_top_.size(); ++c) {
                            if (!cell_top_[c]) continue;
                            const uint32_t g = cell_top_[c] - 1;
                            if (!G.bond[g] && willing_men(g) >= 300.0f) grounds.push_back(c);
                        }
                    }
                    uint32_t at = kNone;
                    double near = kRecruitKm;
                    for (uint32_t c : grounds) {
                        const uint32_t o = state_.cell_owner[c];
                        if (o == p + 1 || o == en + 1) continue;
                        const double km = km_between(c, P.capital_cell);
                        if (km < near) { near = km; at = c; }
                    }
                    if (at != kNone) {
                        const uint32_t g = cell_top_[at] - 1;
                        const float men = std::min(willing_men(g), afford / kMercPay);
                        if (men >= 300.0f) {
                            // (each man brings his share of his people's stores)
                            const float kit = G.stores[g] * men / std::max(G.pop[g], 1.0f);
                            G.stores[g] -= kit;
                            G.pop[g] -= men;
                            const uint32_t cu = G.culture[g];
                            const uint32_t cap = new_figure(cu, 0, yr - 25 - int32_t(rng.below(15)), 0, 0, 0, 0);
                            best = found_company(cu, cap, men, kit, at, {{W2.declared, 0.5f}});
                        }
                    }
                }
                if (best == kNone) break;
                // The contract: a quarter of a year's pay in advance, and they march to join the army.
                merc_sync(wi);
                War& W3 = state_.wars[wi];
                Polity& P3 = state_.polities[p];
                Company& c = state_.companies[best];
                c.employer = p + 1;
                c.war = wi + 1;
                c.side = uint8_t(s);
                c.cell = W3.cell[s];
                c.pay = kMercPay * c.men;
                c.unpaid = 0;
                c.idle = 0;
                P3.treasury -= 0.25f * c.pay;
                state_.orgs[c.org].wealth += 0.25f * c.pay;
                W3.men[s] += c.men;
                merc_reshare(wi);
                Event e;
                e.year = yr;
                e.type = EV_MERC_HIRED;
                e.culture2 = c.org;
                e.culture = p;
                e.cell = P3.capital_cell;
                e.cell2 = en + 1;
                e.amount = c.men;
                e.amount2 = c.pay;
                c.contract = log_event(e, {{W3.declared, 1.0f}});
                paying += c.pay;
            }
        }
    }
    (void)F;
}

}  // namespace sim8
