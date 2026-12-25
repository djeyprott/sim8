// Provinces (design doc: "Provinces and client kingdoms").
//
// Every town of a kingdom or state other than its capital is the seat of a province: the land nearer it than any
// other seat of the realm (the land nearest the capital is the crown's own domain). A province has a holder, and a
// tenure:
//   - appointed: a governor the crown chooses and can replace; he keeps a little of what his province pays (the
//     rest goes up). Only a realm that can run governors (reforms, records, a state's ranks of officials) appoints;
//   - granted for service: the crown, short of silver, gives the province to a warrior who keeps much of what it pays
//     and raises men for the king with it (the Islamic iqta, the Byzantine pronoia);
//   - by right of birth: a grant that has passed from father to son twice is his family's; it keeps more, and raises
//     men only as far as its loyalty goes. The family is a noble house at court.
// Tenure drifts: a ruler at war with an empty treasury grants provinces for service; a grant inherited while the
// crown is weak hardens into a fief; a strong, rich ruler takes fiefs back (and a house may rise rather than give up
// its land). Holders who are disloyal, far away and hold by right of birth break away most readily.
#include <algorithm>
#include <cmath>

#include "core/rng.h"
#include "sim/simulation.h"

namespace sim8 {

namespace {
constexpr uint32_t kNone = 0xFFFFFFFFu;
}  // namespace

float Simulation::admin_capacity(uint32_t p) const {
    const Polity& po = state_.polities[p];
    return po.admin + polity_mod(p, TE_ADMIN) + (po.level >= 3 ? 0.3f : 0.0f);
}

void Simulation::end_province(uint32_t k) {
    Province& pr = state_.provinces[k];
    if (pr.holder) {
        Figure& f = state_.figures[pr.holder - 1];
        if (f.died == kAlive && f.role == FR_GOVERNOR) f.role = FR_NONE;
    }
    if (pr.town < state_.governors.size() && state_.governors[pr.town] == pr.holder) state_.governors[pr.town] = 0;
    pr.polity = 0;
}

uint32_t Simulation::province_heir(uint32_t k, int32_t yr) {
    const Province& pr = state_.provinces[k];
    const Figure& old = state_.figures[pr.holder - 1];
    Rng rng(state_.seed, SYS_PROVINCE, uint64_t(k) * 5 + 3, uint64_t(yr - kStartYear));
    const int32_t born = std::min(yr - 16, old.born + 20 + int32_t(rng.below(15)));
    const uint32_t h = new_figure(old.culture, pr.polity, born, 0, pr.holder, 0, old.house);
    state_.figures[h].role = FR_GOVERNOR;
    if (pr.house) {
        Organization& og = state_.orgs[pr.house - 1];
        if (og.ended == kAlive) {
            og.leader = h + 1;
            state_.figures[h].org = pr.house;
            state_.figures[h].rank = 3;
        }
    }
    return h;
}

void Simulation::make_hereditary(uint32_t k, uint32_t cause) {
    Province& pr = state_.provinces[k];
    const int32_t yr = int32_t(year());
    pr.tenure = TEN_HEREDITARY;
    const uint32_t h = pr.holder - 1;
    // His family is a house now: his own household if he had one, or a new noble house.
    uint32_t house = 0;
    Figure& f = state_.figures[h];
    if (f.org && state_.orgs[f.org - 1].ended == kAlive &&
        (state_.orgs[f.org - 1].kind == OK_HOUSEHOLD || state_.orgs[f.org - 1].kind == OK_NOBLE_HOUSE)) {
        house = f.org;
        Organization& og = state_.orgs[house - 1];
        og.kind = OK_NOBLE_HOUSE;
        og.rule = OR_HEREDITARY;
    } else {
        if (org_members_.size() < state_.orgs.size()) index_members();
        house = found_org(OK_NOBLE_HOUSE, pr.polity, f.culture, h, pr.town + 1, 0, {{cause, 1.0f}}) + 1;
    }
    state_.provinces[k].house = house;
    Event e;
    e.year = yr;
    e.type = EV_FIEF_HEREDITARY;
    e.culture2 = state_.provinces[k].polity - 1;
    e.cell = h;
    e.cell2 = state_.provinces[k].town;
    e.culture = house - 1;
    log_event(e, {{cause, 1.0f}});
}

// The holder makes himself a king in his province's seat (as governors broke away before provinces).
// The men a realm keeps under arms are quartered where its people are: the crown's paid troops in a district are their
// share of the standing host (what it fields beyond its lords' levies and retainers).
float Simulation::standing_troops(uint32_t p) const {
    const float lev = p < levies_.size() ? levies_[p] : 0.0f;
    return std::max(0.0f, state_.polities[p].army - lev);
}

float Simulation::province_people(uint32_t k) const {
    const Province& pr = state_.provinces[k];
    float n = 0;
    for (uint32_t c = 0; c < state_.cell_province.size(); ++c)
        if (state_.cell_province[c] == k + 1 && state_.cell_owner[c] == pr.polity && c < cell_people_.size()) n += cell_people_[c];
    return n;
}

float Simulation::garrison(uint32_t p, float people) const {
    return standing_troops(p) * std::clamp(people / std::max(state_.polities[p].pop, 1.0f), 0.0f, 1.0f);
}

// The province a town is the seat of (+1), in its realm.
uint32_t Simulation::province_at(uint32_t p, uint32_t town) const {
    for (uint32_t k = 0; k < state_.provinces.size(); ++k)
        if (state_.provinces[k].polity == p + 1 && state_.provinces[k].town == town) return k + 1;
    return 0;
}

// An organization's armed men, with the levies of the provinces its family holds: (all of them, the part that marches
// for the crown).
std::pair<float, float> Simulation::org_force(uint32_t o) const {
    const Organization& g = state_.orgs[o];
    const float lf = std::clamp((g.loyalty - 0.2f) / 0.5f, 0.0f, 1.0f);
    float all = g.men, in_army = g.kind == OK_WARRIOR_BAND ? g.men : g.men * lf;
    for (const Province& pr : state_.provinces)
        if (pr.polity && pr.polity == g.polity && pr.house == o + 1) {
            all += pr.levy;
            if (!pr.war) in_army += pr.levy * std::clamp((pr.loyalty - 0.2f) / 0.5f, 0.0f, 1.0f);
        }
    return {all, in_army};
}

// A part of a realm goes its own way with the men who are there and the men who follow its leader: they leave the
// realm's host as far as they were in it.
void Simulation::carry_off(uint32_t p, uint32_t np, float men, float in_army, float chest, uint32_t ev) {
    Polity& old = state_.polities[p];
    const float out = std::min(in_army, old.army);
    old.army -= out;
    realm_shift(p, RF_ARMY, -out, ev);
    Polity& nw = state_.polities[np];
    nw.army += men;
    nw.treasury += chest;
}

bool Simulation::province_breaks_away(uint32_t k, uint32_t cause, int32_t yr) {
    auto& F = state_.figures;
    const Province pr = state_.provinces[k];
    const uint32_t p = pr.polity - 1, s = pr.town, gf = pr.holder - 1;
    if (F[gf].died != kAlive) return false;
    const Figure gov = F[gf];
    Event e;
    e.year = yr;
    e.type = EV_BREAKAWAY;
    e.culture = p;
    e.cell = gf;
    e.cell2 = state_.settlements[s].cell;
    e.culture2 = uint32_t(state_.polities.size());
    std::vector<CauseLink> causes = legitimacy_causes(p);
    if (gov.frustration_ev) causes.push_back({gov.frustration_ev, gov.frustration});
    if (cause) causes.push_back({cause, 1.0f});
    const uint32_t ev = log_event(e, causes);
    // What goes with him: the crown's troops quartered in his province, the men his lands raise, his family's or his
    // household's retainers, and what he has laid by.
    const float here = garrison(p, province_people(k));
    const float lf = pr.war ? 0.0f : std::clamp((pr.loyalty - 0.2f) / 0.5f, 0.0f, 1.0f);
    float men = here + pr.levy, in_army = here + pr.levy * lf;
    const uint32_t follow = pr.house ? pr.house : (gov.org && state_.orgs[gov.org - 1].kind == OK_HOUSEHOLD ? gov.org : 0);
    if (follow && state_.orgs[follow - 1].ended == kAlive) {
        const Organization& h = state_.orgs[follow - 1];
        men += h.men;
        in_army += h.men * std::clamp((h.loyalty - 0.2f) / 0.5f, 0.0f, 1.0f);
    }
    const float chest = std::max(pr.purse, 0.0f) + (follow ? std::max(state_.orgs[follow - 1].wealth, 0.0f) : 0.0f);
    end_province(k);
    F[gf].role = FR_NONE;
    const uint8_t lvl = uint8_t(std::max(1, state_.polities[p].level - 1));
    const uint32_t cu = state_.polities[p].culture;
    const uint32_t np = new_polity(cu, s, gf, p + 1, 2, {{ev, 1.0f}}, lvl);
    // His household, or his noble house, becomes the new ruling house.
    const uint32_t hh1 = pr.house ? pr.house : (gov.org && state_.orgs[gov.org - 1].kind == OK_HOUSEHOLD ? gov.org : 0);
    if (hh1 && state_.orgs[hh1 - 1].ended == kAlive) {
        const uint32_t hh = hh1 - 1;
        Polity& npp = state_.polities[np];
        if (npp.house) state_.orgs[npp.house - 1].ended = yr;
        Organization& h = state_.orgs[hh];
        Event t;
        t.year = yr;
        t.type = EV_TRANSFORMED;
        t.culture2 = hh;
        t.amount = OK_ROYAL_HOUSE;
        t.amount2 = h.kind;
        t.cause = ev;
        log_event(t);
        h.kind = OK_ROYAL_HOUSE;
        h.polity = np + 1;
        h.loyalty = 1.0f;
        h.men = 0;   // (its retainers are the new realm's host now)
        h.wealth = 0;
        npp.house = hh + 1;
        F[gf].house = hh + 1;
        F[gf].org = 0;
    }
    carry_off(p, np, men, in_army, chest, ev);
    if (follow && state_.orgs[follow - 1].kind != OK_ROYAL_HOUSE) {   // (a household that did not take the throne goes with him all the same)
        state_.orgs[follow - 1].men = 0;
        state_.orgs[follow - 1].wealth = 0;
    }
    Polity& pp = state_.polities[p];
    pp.legitimacy = std::max(0.0f, pp.legitimacy - 0.08f);
    add_legitimacy_cause(p, ev, 0.08f);
    Rng rng(state_.seed, SYS_PROVINCE, uint64_t(k) * 5 + 4, uint64_t(yr - kStartYear));
    if (crown_fights(p, np, rng.uniform())) rebellion_war(p, np, false, ev, yr);   // to win it back
    return true;
}

void Simulation::provinces_year(int32_t yr) {
    const World& w = world_;
    auto& PR = state_.provinces;
    auto& S = state_.settlements;
    auto& F = state_.figures;
    const uint32_t n = w.n;
    if (state_.governors.size() < S.size()) state_.governors.resize(S.size(), 0);
    auto eligible = [&](uint32_t p1) {
        if (!p1) return false;
        const Polity& po = state_.polities[p1 - 1];
        return !(po.flags & (PF_ENDED | PF_NOMAD)) && po.level >= 2;
    };

    // Whether the crown can send a governor of its own: the more provinces it has and the farther this one lies (in
    // days' march), the more running them takes (beyond that, it pays men with the land instead).
    std::vector<uint32_t> nprov(state_.polities.size(), 0);
    for (const Province& pr : PR)
        if (pr.polity) ++nprov[pr.polity - 1];
    auto can_appoint = [&](uint32_t p, uint32_t town) {
        const Polity& po = state_.polities[p];
        const double far = capital_days(S[town].cell, p) / pol_.campaign_days;   // (in seasons' half-marches)
        const double need = 0.3 + 0.02 * nprov[p] + 0.5 * std::min(1.5, far);
        return admin_capacity(p) >= need && po.treasury > 0;
    };
    // End provinces whose seat is gone, lost, or has become its realm's capital; found new ones.
    std::vector<uint32_t> by_town(S.size(), 0);
    for (uint32_t k = 0; k < PR.size(); ++k) {
        Province& pr = PR[k];
        if (!pr.polity) continue;
        const uint32_t p1 = pr.polity;
        if (!S[pr.town].alive || state_.cell_owner[S[pr.town].cell] != p1 || !eligible(p1) || state_.polities[p1 - 1].capital == pr.town ||
            by_town[pr.town]) {
            end_province(k);
            continue;
        }
        by_town[pr.town] = k + 1;
    }
    for (uint32_t s = 0; s < S.size(); ++s) {
        if (!S[s].alive || by_town[s]) continue;
        const uint32_t o = state_.cell_owner[S[s].cell];
        if (!eligible(o) || state_.polities[o - 1].capital == s) continue;
        const uint32_t p = o - 1;
        const Polity& po = state_.polities[p];
        Province pr;
        pr.polity = o;
        pr.town = s;
        pr.founded = pr.since = yr;
        // A realm that can run governors appoints one; one that cannot (or has no silver) grants the land for service.
        pr.tenure = can_appoint(p, s) ? TEN_APPOINTED : TEN_SERVICE;
        ++nprov[p];
        const uint32_t g = state_.governors[s];
        uint32_t holder;
        if (g && F[g - 1].died == kAlive && F[g - 1].polity == o && F[g - 1].role == FR_GOVERNOR) holder = g - 1;   // (the old governor)
        else {
            Rng rng(state_.seed, SYS_PROVINCE, uint64_t(s) * 5 + 1, uint64_t(yr - kStartYear));
            holder = new_figure(po.culture, o, yr - 30 - int32_t(rng.below(20)), 0, 0, 0, 0);
            F[holder].role = FR_GOVERNOR;
        }
        pr.holder = holder + 1;
        state_.governors[s] = holder + 1;
        PR.push_back(pr);
        by_town[s] = uint32_t(PR.size());
    }

    // The land: each cell of a realm with provinces goes to its nearest seat (in steps through the realm's own land);
    // the capital's is the crown's domain.
    state_.cell_province.assign(n, 0);
    {
        std::vector<int32_t> seat(n, -1);   // province + 1 at a seat, 0 at a capital
        std::vector<uint32_t> frontier, next;
        for (uint32_t p = 0; p < state_.polities.size(); ++p)
            if (eligible(p + 1)) {
                const uint32_t c = state_.polities[p].capital_cell;
                if (state_.cell_owner[c] == p + 1 && seat[c] < 0) { seat[c] = 0; frontier.push_back(c); }
            }
        for (uint32_t k = 0; k < PR.size(); ++k)
            if (PR[k].polity) {
                const uint32_t c = S[PR[k].town].cell;
                if (seat[c] < 0) { seat[c] = int32_t(k) + 1; frontier.push_back(c); }
            }
        while (!frontier.empty()) {
            next.clear();
            for (uint32_t c : frontier)
                for (int k = 0; k < w.neighbour_count(c); ++k) {
                    const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
                    if (m < 0 || seat[m] >= 0 || state_.cell_owner[m] != state_.cell_owner[c]) continue;
                    seat[m] = seat[c];
                    next.push_back(uint32_t(m));
                }
            frontier.swap(next);
        }
        for (uint32_t c = 0; c < n; ++c)
            if (seat[c] > 0) state_.cell_province[c] = uint32_t(seat[c]);
        for (Province& pr : PR) pr.cells = 0;
        for (uint32_t c = 0; c < n; ++c)
            if (state_.cell_province[c]) ++PR[state_.cell_province[c] - 1].cells;
    }

    // Holders: their deaths and heirs, their loyalty, and the drift of tenure.
    const size_t np = state_.polities.size();
    std::vector<uint8_t> at_war(np, 0);
    for (const War& wr : state_.wars)
        if (wr.ended == kAlive) {
            if (wr.side[0] < np) at_war[wr.side[0]] = 1;
            if (wr.side[1] < np) at_war[wr.side[1]] = 1;
        }
    std::vector<uint32_t> granted(np, 0), grant_cause(np, 0);
    for (uint32_t k = 0; k < PR.size(); ++k) {
        if (!PR[k].polity) continue;
        const uint32_t p = PR[k].polity - 1;
        Rng rng(state_.seed, SYS_PROVINCE, uint64_t(k) * 5 + 2, uint64_t(yr - kStartYear));
        const float leg = state_.polities[p].legitimacy;
        const bool appoint = can_appoint(p, PR[k].town);
        // The holder is dead: who holds it now.
        if (!PR[k].holder || F[PR[k].holder - 1].died != kAlive || F[PR[k].holder - 1].polity != PR[k].polity) {
            const bool had = PR[k].holder && F[PR[k].holder - 1].polity == PR[k].polity;   // (died, rather than gone over)
            const uint32_t cause = had ? F[PR[k].holder - 1].death_event : 0;
            if (had && PR[k].tenure == TEN_HEREDITARY) {
                PR[k].holder = province_heir(k, yr) + 1;
                PR[k].heirs = uint8_t(std::min(255, PR[k].heirs + 1));
            } else if (had && PR[k].tenure == TEN_SERVICE &&
                       rng.uniform() < 0.3 + 0.5 * (1.0 - leg) + (at_war[p] ? 0.2 : 0.0) - (appoint ? 0.2 : 0.0) + 0.25 * custom(p)) {
                // The crown lets his son have it; the second time (the first, where custom has made it law), it is his
                // family's.
                PR[k].holder = province_heir(k, yr) + 1;
                PR[k].heirs = uint8_t(std::min(255, PR[k].heirs + 1));
                if (PR[k].heirs >= (custom(p) >= 0.6f ? 1 : 2)) make_hereditary(k, cause);
            } else {
                // A new man: a governor if the crown can run one, else a grant to another warrior.
                if (PR[k].holder && F[PR[k].holder - 1].died == kAlive && F[PR[k].holder - 1].role == FR_GOVERNOR)
                    F[PR[k].holder - 1].role = FR_NONE;
                const uint32_t h = new_figure(state_.polities[p].culture, p + 1, yr - 30 - int32_t(rng.below(20)), 0, 0, 0, 0);
                F[h].role = FR_GOVERNOR;
                PR[k].holder = h + 1;
                PR[k].house = 0;
                PR[k].heirs = 0;
                PR[k].since = yr;
                PR[k].purse = 0;
                PR[k].tenure = appoint ? TEN_APPOINTED : TEN_SERVICE;
                // Where custom is strong, a new grant is his family's from the first.
                const float cu = custom(p);
                if (PR[k].tenure == TEN_SERVICE && cu > 0 && rng.uniform() < 0.5 * cu * cu) make_hereditary(k, cause);
            }
            state_.governors[PR[k].town] = PR[k].holder;
        }
        Province& pr = PR[k];
        const Figure& hf = F[pr.holder - 1];
        const Polity& po = state_.polities[p];
        // Loyalty: to a strong ruler he likes, near at hand; less for a man who holds by right of birth.
        const double km = km_between(S[pr.town].cell, po.capital_cell);
        const float like = po.ruler ? std::clamp(opinion(pr.holder - 1, po.ruler - 1) / 100.0f, -1.0f, 1.0f) : 0.0f;
        const float target = std::clamp(0.55f + 0.5f * (leg - 0.5f) + 0.2f * like - (pr.tenure == TEN_HEREDITARY ? 0.15f : pr.tenure == TEN_SERVICE ? 0.05f : 0.0f) -
                                            0.2f * std::min(1.0f, capital_days(S[pr.town].cell, p) / float(pol_.campaign_days)) - (hf.culture != po.culture ? 0.1f : 0.0f), 0.0f, 1.0f);
        pr.loyalty += 0.25f * (target - pr.loyalty);
        // Short of silver at war: provinces go to warriors for their service.
        if (pr.tenure == TEN_APPOINTED && at_war[p] && po.treasury < 0 && rng.uniform() < 0.15) {
            pr.tenure = TEN_SERVICE;
            pr.heirs = 0;
            ++granted[p];
            continue;
        }
        // A strong, rich ruler takes back what was granted near at hand: a fief's house may rise rather than give up its
        // land.
        if (pr.tenure != TEN_APPOINTED && po.ruler && leg > 0.65f && appoint && km < 800.0 && po.treasury > 2.0f * std::max(pr.revenue, 1.0f) &&
            rng.uniform() < 0.006 * (F[po.ruler - 1].pers[P_AMBITION] > 30 ? 1.5 : 1.0) * (1.0 - custom(p))) {
            const bool rises = pr.tenure == TEN_HEREDITARY && pr.loyalty < 0.5f &&
                               rng.uniform() < 0.4 + 0.3 * custom(p);
            Event e;
            e.year = yr;
            e.type = EV_FIEF_REVOKED;
            e.culture2 = p;
            e.cell = po.ruler - 1;
            e.cell2 = pr.town;
            e.flags = rises ? 1 : 0;
            const uint32_t ev = log_event(e);
            if (rises && province_breaks_away(k, ev, yr)) continue;
            Province& q = PR[k];
            if (q.holder && F[q.holder - 1].died == kAlive) {
                Figure& old = F[q.holder - 1];
                old.role = FR_NONE;
                old.frustration = std::min(1.0f, old.frustration + 0.5f);
                old.frustration_ev = ev;
            }
            const uint32_t h = new_figure(state_.polities[p].culture, p + 1, yr - 30 - int32_t(rng.below(20)), 0, 0, 0, 0);
            F[h].role = FR_GOVERNOR;
            q.holder = h + 1;
            q.house = 0;
            q.heirs = 0;
            q.since = yr;
            q.purse = 0;
            q.tenure = TEN_APPOINTED;
            state_.governors[q.town] = q.holder;
        }
    }
    for (uint32_t p = 0; p < np; ++p) {
        if (!granted[p]) continue;
        Event e;
        e.year = yr;
        e.type = EV_LANDS_GRANTED;
        e.culture2 = p;
        e.cell = state_.polities[p].ruler ? state_.polities[p].ruler - 1 : 0;
        e.amount = float(granted[p]);
        log_event(e, legitimacy_causes(p));
    }
    (void)kNone;
}

}  // namespace sim8
