// Phase 9: war (design doc: Conflict).
//
// A war is declared on 1 January (the ruler's yearly decision, in wars_year) and fought month by month: the
// attacker's army marches on the defender's capital along the map's travel costs, living off the land it crosses
// (big armies starve in empty country); the defender holds its capital or comes out to fight; battles are decided
// by numbers, arms, drill, the ground and the commanders; a capital is starved out or stormed and then sacked; and
// peace comes when one side has won enough, or both are worn out. The war system plays out each coming year's
// months on 1 January and dates what happens, so the app shows each battle on its day.
#include <algorithm>
#include <cmath>
#include <queue>

#include "core/dmath.h"
#include "core/rng.h"
#include "sim/simulation.h"

namespace sim8 {

namespace {
constexpr uint16_t kMonthDay[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
constexpr float kInf = 1e30f;
}  // namespace

uint32_t Simulation::war_commander(uint32_t p) const {
    // The ruler leads if bold or if there is no war leader; otherwise the warrior band's leader does.
    const Polity& po = state_.polities[p];
    const Figure* ruler = po.ruler ? &state_.figures[po.ruler - 1] : nullptr;
    if (ruler && ruler->pers[P_BOLDNESS] > 30) return po.ruler;
    for (const uint32_t o_k : living_orgs())
        if (const Organization& o = state_.orgs[o_k]; true)
        if (o.polity == p + 1 && o.ended == kAlive && o.kind == OK_WARRIOR_BAND && o.leader &&
            state_.figures[o.leader - 1].died == kAlive)
            return o.leader;
    return po.ruler;
}

// The nearest town (settlement + 1) within about 250 km, to name a battle after; 0 for none.
uint32_t Simulation::nearest_town(uint32_t c) const {
    const World& w = world_;
    const double la = double(w.lat[c]) * 0.017453292519943295, lo = double(w.lon[c]) * 0.017453292519943295;
    double best = 0.04;   // (radians: about 250 km)
    uint32_t pick = 0;
    for (uint32_t s = 0; s < state_.settlements.size(); ++s) {
        const Settlement& st = state_.settlements[s];
        if (!st.alive) continue;
        const uint32_t o = state_.cell_owner[st.cell];   // (not a confederation's camp)
        if (o && (state_.polities[o - 1].flags & PF_NOMAD) && state_.polities[o - 1].capital == s) continue;
        const double sla = double(w.lat[st.cell]) * 0.017453292519943295, slo = double(w.lon[st.cell]) * 0.017453292519943295;
        double dl = std::fabs(slo - lo);
        if (dl > 3.141592653589793) dl = 6.283185307179586 - dl;
        const double dx = dl * dm::cos(0.5 * (la + sla)), dy = sla - la;
        const double d2 = dx * dx + dy * dy;
        if (d2 < best * best) {
            best = std::sqrt(d2);
            pick = s + 1;
        }
    }
    return pick < 65535 ? pick : 0;
}

bool Simulation::campaigning(uint32_t c, int month) const {
    // Winter in cold lands and the monsoon rains in the hot, wet ones keep armies in camp.
    const float t = state_.temp[c], r = state_.precip[c];
    const bool north = world_.lat[c] >= 0;
    const int m = north ? month : (month + 6) % 12;   // the same season, south of the equator
    if (t < 8.0f && (m < 3 || m > 9)) return false;
    if (t > 22.0f && r > 1500.0f && m >= 5 && m <= 8) return false;
    return true;
}

void Simulation::declare_war(uint32_t a, uint32_t d, bool claim, std::vector<CauseLink> causes, int32_t yr, uint8_t aim,
                             int day) {
    Polity& A = state_.polities[a];
    Polity& D = state_.polities[d];
    War W;
    W.side[0] = a;
    W.side[1] = d;
    W.commander[0] = war_commander(a);
    W.commander[1] = war_commander(d);
    W.cell[0] = A.capital_cell;
    W.cell[1] = D.capital_cell;
    W.men[0] = 0.85f * A.army;   // the rest guard the realm
    W.men[1] = 0.85f * D.army;
    W.began = yr;
    Rng rng(state_.seed, SYS_WAR, uint64_t(state_.wars.size()) * 5 + 1, uint64_t(yr - kStartYear));
    const bool strong = A.army > 2.0f * D.army || (D.pop < 0.5f * A.pop && D.level <= A.level);
    W.aim = (strong || (claim && rng.uniform() < 0.5)) && rng.uniform() < 0.7 ? WA_CONQUEST : WA_TRIBUTE;
    if (aim != 255) W.aim = aim;
    if (W.aim == WA_THRONE) W.men[0] = 0.95f * A.army;   // rebels have nothing to keep back
    Event e;
    e.year = yr;
    e.type = EV_WAR_DECLARED;
    e.culture = a;
    e.culture2 = d;
    e.cell = W.commander[0] ? W.commander[0] - 1 : 0;
    e.flags = W.aim;
    if ((A.flags & PF_NOMAD) && W.aim == WA_CONQUEST) e.flags = 5;   // a horse people comes to conquer
    const int keep = forced_day_;
    if (day >= 0) forced_day_ = std::min(day, kDaysPerYear - 1);
    W.declared = log_event(e, causes);
    forced_day_ = keep;
    state_.wars.push_back(W);
}

// A rising becomes a war: the rebels march on the capital for the throne, or the realm marches on them.
void Simulation::rebellion_war(uint32_t crown, uint32_t rebels, bool for_throne, uint32_t cause, int32_t yr) {
    Rng rng(state_.seed, SYS_WAR, uint64_t(rebels) * 5 + 4, uint64_t(yr - kStartYear));
    const int day = (cause ? int(state_.events[cause - 1].day) : 0) + 3 + int(rng.below(25));
    if (for_throne) declare_war(rebels, crown, false, {{cause, 1.0f}}, yr, WA_THRONE, day);
    else declare_war(crown, rebels, false, {{cause, 1.0f}}, yr, WA_SUBDUE, day);
    // A contested ruler's men fight only as hard as his hold on the throne; a peasant host is brave but untrained.
    War& W = state_.wars.back();
    const int cs = for_throne ? 1 : 0, rs = 1 - cs;
    if (for_throne) W.morale[cs] = 0.45f + 0.55f * state_.polities[crown].legitimacy;
    const Polity& R = state_.polities[rebels];
    if (R.cause && state_.events[R.cause - 1].flags == 4) W.morale[rs] = 0.6f;
}

// The provinces a victor's army holds at the peace: those whose seats lie no farther from its own capital than the
// ground it has reached (it marched through them, or stands in them).
void Simulation::cede_provinces(uint32_t d, uint32_t a, uint32_t war_ev, int32_t yr, uint32_t front) {
    const auto& PR = state_.provinces;
    const uint32_t acap = state_.polities[a].capital_cell;
    std::vector<std::pair<double, uint32_t>> near;   // km from the victor's capital, province
    for (uint32_t k = 0; k < PR.size(); ++k)
        if (PR[k].polity == d + 1 && PR[k].town < state_.settlements.size())
            near.push_back({km_between(state_.settlements[PR[k].town].cell, acap), k});
    if (near.empty()) return;
    std::sort(near.begin(), near.end());
    const size_t n = state_.cell_owner.size();
    std::vector<uint8_t> take(PR.size() + 1, 0);
    uint32_t cells = 0, count = 0;
    const double reached = km_between(front, acap);
    for (const auto& [km, k] : near) {
        if (km > reached) break;
        take[k + 1] = 1;
        cells += PR[k].cells;
        ++count;
    }
    if (!count) return;
    float area = 0;
    const float held = float(pol_.garrison_rule);
    for (size_t c = 0; c < n; ++c)
        if (state_.cell_owner[c] == d + 1 && state_.cell_province[c] < take.size() && take[state_.cell_province[c]]) {
            state_.cell_owner[c] = a + 1;
            state_.cell_control[c] = std::min(state_.cell_control[c], held);
            area += world_.area[c];
        }
    Event e;
    e.year = yr;
    e.type = EV_CEDES;
    e.culture = d;
    e.culture2 = a;
    e.cell = state_.settlements[PR[near[0].second].town].cell;
    e.amount = float(count);
    e.amount2 = area;
    log_event(e, {{war_ev, 1.0f}});
}

// Does a realm march to win back a province that broke away? If its ruler dares and its army is up to it.
bool Simulation::crown_fights(uint32_t crown, uint32_t rebels, double roll) const {
    const Polity& C = state_.polities[crown];
    const Polity& R = state_.polities[rebels];
    if (!C.ruler || (C.flags & PF_ENDED) || C.army < 0.6f * R.army || C.army < 100.0f) return false;
    const Figure& r = state_.figures[C.ruler - 1];
    return roll < 0.5 + r.pers[P_BOLDNESS] / 200.0 + r.pers[P_AMBITION] / 400.0 - (C.army < R.army ? 0.2 : 0.0);
}

// A town of the realm's own to raise a rebellion in: the nearest to a place, or else the largest.
uint32_t Simulation::province_town(uint32_t p, uint32_t near_cell) const {
    const World& w = world_;
    const Polity& po = state_.polities[p];
    uint32_t pick = 0;
    double best = 1e30;
    for (uint32_t s = 0; s < state_.settlements.size(); ++s) {
        const Settlement& st = state_.settlements[s];
        if (!st.alive || s == po.capital || st.cell == po.capital_cell || state_.cell_owner[st.cell] != p + 1) continue;
        double score;
        if (near_cell < w.n) {
            double dl = std::fabs(double(w.lon[st.cell]) - double(w.lon[near_cell]));
            if (dl > 180.0) dl = 360.0 - dl;
            const double dy = double(w.lat[st.cell]) - double(w.lat[near_cell]);
            dl *= dm::cos(double(w.lat[near_cell]) * 0.017453292519943295);
            score = dl * dl + dy * dy;
            if (score > 25.0) continue;   // (about 500 km)
        } else {
            score = -double(st.pop);
        }
        if (score < best) {
            best = score;
            pick = s + 1;
        }
    }
    return pick;
}

// A conqueror holds a fallen realm's land, lightly, until its rule reaches it properly: the part that joins its
// own land, never pieces beyond (those are left to whoever reaches them next year).
void Simulation::annex_land(uint32_t a, const std::vector<uint32_t>& land) {
    const World& w = world_;
    std::vector<uint8_t> theirs(w.n, 0);
    for (uint32_t c : land) theirs[c] = 1;
    std::vector<uint32_t> front;
    for (uint32_t c : land)
        for (int k = 0; k < w.neighbour_count(c); ++k) {
            const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
            if (m >= 0 && state_.cell_owner[m] == a + 1) {
                front.push_back(c);
                theirs[c] = 2;
                break;
            }
        }
    for (size_t q = 0; q < front.size(); ++q) {
        const uint32_t c = front[q];
        state_.cell_owner[c] = a + 1;
        state_.cell_control[c] = kHeldControl;
        for (int k = 0; k < w.neighbour_count(c); ++k) {
            const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
            if (m >= 0 && theirs[m] == 1) {
                theirs[m] = 2;
                front.push_back(uint32_t(m));
            }
        }
    }
}

void Simulation::army_step(uint32_t wi, uint8_t side, uint8_t doing) {
    const War& W = state_.wars[wi];
    ArmyStep s;
    s.war = wi;
    s.cell = W.cell[side];
    s.men = std::max(W.men[side], 0.0f);
    s.day = uint16_t(std::max(forced_day_, 0));
    s.side = side;
    s.doing = doing;
    state_.army_steps.push_back(s);
}

void Simulation::war_year(int32_t yr) {
    const World& w = world_;
    state_.army_steps.clear();   // (last year's marches are in the chronicle)
    auto land = [&](uint32_t c) { return state_.land[c] >= 0.5f && state_.ice[c] < 0.5f; };
    auto cost = [&](uint32_t a, uint32_t b, int k) -> float { return way_cost(a, b, k); };   // (roads speed armies too)
    if (war_dist_.size() != w.n) war_dist_.assign(w.n, kInf);
    // Client kings send a third of their warriors to their overlord's wars.
    std::vector<float> clients(state_.polities.size(), 0.0f);
    for (const Polity& c : state_.polities)
        if ((c.flags & PF_CLIENT) && !(c.flags & PF_ENDED) && c.overlord) clients[c.overlord - 1] += 0.33f * c.army;
    std::vector<uint32_t> touched;
    for (uint32_t i = 0; i < state_.wars.size(); ++i) {
        if (state_.wars[i].ended != kAlive) continue;
        {
            War& W = state_.wars[i];
            const Polity& A = state_.polities[W.side[0]];
            const Polity& D = state_.polities[W.side[1]];
            if ((A.flags & PF_ENDED) || (D.flags & PF_ENDED)) {
                war_ends(i, WR_GONE, yr, 0);
                continue;
            }
            if (W.began < yr && (W.aim == WA_THRONE || W.aim == WA_SUBDUE)) {
                // Among their own, the armies carry on as they stand (a rebel town could not levy a new one),
                // and a contested ruler's men stay half-hearted.
                const int cs = W.aim == WA_THRONE ? 1 : 0;
                for (int s = 0; s < 2; ++s) W.morale[s] = std::min(1.0f, W.morale[s] + 0.1f);
                if (W.aim == WA_THRONE) W.morale[cs] = std::min(W.morale[cs], 0.45f + 0.55f * state_.polities[W.side[cs]].legitimacy);
                W.cell[1] = D.capital_cell;
            } else if (W.began < yr) {   // a new year's levies fill the ranks (the hired men are counted apart)
                merc_sync(i);
                const float h0 = merc_men(i, 0), h1 = merc_men(i, 1);
                W.men[0] -= h0;
                W.men[1] -= h1;
                const float a_men = A.army + (W.side[0] < clients.size() ? clients[W.side[0]] : 0.0f);
                const float d_men = D.army + (W.side[1] < clients.size() ? clients[W.side[1]] : 0.0f);
                W.men[0] = std::max(W.men[0], 0.5f * a_men);
                W.men[1] = std::max(W.men[1], 0.5f * d_men);
                W.men[0] = std::min(W.men[0], 0.85f * a_men);
                W.men[1] = std::min(W.men[1], 0.85f * d_men);
                W.men[0] += h0;
                W.men[1] += h1;
                merc_reshare(i);
                W.morale[0] = std::min(1.0f, W.morale[0] + 0.2f);
                W.morale[1] = std::min(1.0f, W.morale[1] + 0.2f);
                W.cell[1] = D.capital_cell;
            }
        }
        // How far every cell is from the defender's capital, over land (the attacker's road).
        for (uint32_t c : touched) war_dist_[c] = kInf;
        touched.clear();
        {
            const uint32_t goal = state_.polities[state_.wars[i].side[1]].capital_cell;
            using Item = std::pair<float, uint32_t>;
            std::priority_queue<Item, std::vector<Item>, std::greater<Item>> q;
            war_dist_[goal] = 0;
            touched.push_back(goal);
            q.push({0.0f, goal});
            while (!q.empty()) {
                const auto [dd, c] = q.top();
                q.pop();
                if (dd > war_dist_[c] || dd > 60.0f) continue;
                for (int k = 0; k < w.neighbour_count(c); ++k) {
                    const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
                    if (m < 0 || !land(uint32_t(m))) continue;
                    const float nd = dd + cost(c, uint32_t(m), k);
                    if (nd >= war_dist_[m]) continue;
                    if (war_dist_[m] >= kInf) touched.push_back(uint32_t(m));
                    war_dist_[m] = nd;
                    q.push({nd, uint32_t(m)});
                }
            }
        }
        int first = 0;
        if (state_.wars[i].began == yr && state_.wars[i].declared)
            for (int m = 0; m < 12; ++m)
                if (kMonthDay[m] <= state_.events[state_.wars[i].declared - 1].day) first = m;
        for (int m = first; m < 12 && state_.wars[i].ended == kAlive; ++m) war_month(i, m, yr);
    }
    for (uint32_t c : touched) war_dist_[c] = kInf;
    forced_day_ = -1;
}

void Simulation::war_month(uint32_t wi, int month, int32_t yr) {
    const World& w = world_;
    Rng rng(state_.seed, SYS_WAR, uint64_t(wi) * 13 + 2, uint64_t(yr - kStartYear) * 12 + uint64_t(month));
    forced_day_ = kMonthDay[month] + int(rng.below(28));
    if (state_.wars[wi].began == yr && state_.wars[wi].declared)   // never before it was declared
        forced_day_ = std::max(forced_day_, std::min(int(state_.events[state_.wars[wi].declared - 1].day) + 1 + int(rng.below(10)),
                                                     kDaysPerYear - 1));
    if (state_.wars[wi].aim != WA_RAID) {   // the hired men: paid, or not (and then they may turn)
        merc_month(wi, month, yr);
        if (state_.wars[wi].ended != kAlive) return;
    }
    {
        War& W = state_.wars[wi];
        const uint32_t a = W.side[0], d = W.side[1];
        Polity& A = state_.polities[a];
        Polity& D = state_.polities[d];
        if ((A.flags & PF_ENDED) || (D.flags & PF_ENDED)) {
            war_ends(wi, WR_GONE, yr, 0);
            return;
        }
        W.months++;
        W.commander[0] = W.commander[0] && state_.figures[W.commander[0] - 1].died == kAlive ? W.commander[0] : war_commander(a);
        W.commander[1] = W.commander[1] && state_.figures[W.commander[1] - 1].died == kAlive ? W.commander[1] : war_commander(d);
        if (W.aim == WA_RAID) {
            raid_month(wi, month, yr);
            return;
        }
        // Keeping an army in the field costs grain and silver; a long war wears both sides down. A month in the field
        // with the whole field army costs a twelfth of PolityParams::war_cost years of income (Athens's first year of
        // the Archidamian War), in proportion to the men out.
        {
            Polity* side_pol[2] = {&A, &D};
            const uint32_t side_id[2] = {a, d};
            for (int s = 0; s < 2; ++s) {
                Polity& Q = *side_pol[s];
                if (Q.flags & PF_NOMAD) {   // (a horde's leader feeds his riders from his store of plunder, as before)
                    Q.treasury -= (s == 0 ? 0.04f : 0.02f) * W.men[s];
                    continue;
                }
                const float inc = side_id[s] < income_.size() ? std::max(income_[side_id[s]], 0.0f) : 0.0f;
                const float full = 0.85f * std::max(Q.army, 1.0f);
                Q.treasury -= float(pol_.war_cost) / 12.0f * inc * std::min(W.men[s] / full, 1.0f);
            }
        }
        W.exhaustion[0] += 0.012f + (A.treasury < 0 ? 0.02f : 0.0f);
        W.exhaustion[1] += 0.008f + (D.treasury < 0 ? 0.02f : 0.0f);
        const bool season = campaigning(W.cell[0], month);
        // Living off the land: a cell and its neighbours feed so many soldiers; the rest go hungry and fall sick.
        uint32_t c = W.cell[0];
        float feed = 0.2f * (c < cell_people_.size() ? cell_people_[c] : 0.0f) + 50.0f;
        for (int k = 0; k < w.neighbour_count(c); ++k) {
            const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
            if (m >= 0 && size_t(m) < cell_people_.size()) feed += 0.1f * cell_people_[m];
        }
        const float hungry = std::clamp(1.0f - feed / std::max(W.men[0], 1.0f), 0.0f, 1.0f);
        const float lost = W.men[0] * ((season ? 0.01f : 0.004f) + 0.08f * hungry);
        W.men[0] -= lost;
        A.army = std::max(0.0f, A.army - lost);
        W.dead += lost;
        if (!season) {
            if (W.siege) W.siege++;   // a siege goes on through the winter
        } else if (W.cell[0] != D.capital_cell) {
            // March on the capital (halting on crossing into their land: the defender's chance to meet them).
            float budget = 3.0f * ((A.flags & PF_NOMAD) ? 1.0f + polity_mod(a, TE_RAID) : 1.0f);   // horsemen ride fast
            while (budget > 0 && W.cell[0] != D.capital_cell) {
                uint32_t best = W.cell[0];
                float bd = war_dist_[W.cell[0]], step = 0;
                for (int k = 0; k < w.neighbour_count(W.cell[0]); ++k) {
                    const int32_t m = w.nbrs[6 * size_t(W.cell[0]) + size_t(k)];
                    if (m >= 0 && war_dist_[m] < bd) {
                        bd = war_dist_[m];
                        best = uint32_t(m);
                        step = war_dist_[W.cell[0]] - war_dist_[m];
                    }
                }
                if (best == W.cell[0]) break;   // no road on (across the sea, or beyond reach)
                const bool crossing = state_.cell_owner[W.cell[0]] != d + 1 && state_.cell_owner[best] == d + 1;
                W.cell[0] = best;
                budget -= std::max(step, 0.3f);
                if (crossing) break;
            }
            if (war_dist_[W.cell[0]] >= kInf) W.exhaustion[0] += 0.05f;   // no way to reach them
            // In the enemy's land, the defender may come out to fight.
            const uint32_t here = W.cell[0];
            if (here != D.capital_cell && here < state_.cell_owner.size() && state_.cell_owner[here] == d + 1 && W.men[1] > 0) {
                const Figure* cd = W.commander[1] ? &state_.figures[W.commander[1] - 1] : nullptr;
                const float bold = cd ? float(cd->pers[P_BOLDNESS]) / 200.0f : 0.0f;
                if (W.men[1] * W.morale[1] >= (0.8f - bold) * W.men[0] * W.morale[0] && rng.uniform() < 0.6) {
                    W.cell[1] = here;
                    war_battle(wi, month, yr, false);
                    if (state_.wars[wi].ended != kAlive) return;
                }
                if (state_.wars[wi].ended == kAlive)   // an army loose in their land counts for something
                    state_.wars[wi].score = std::min(1.0f, state_.wars[wi].score + 0.03f);
            }
        } else if (D.flags & PF_NOMAD) {
            // A confederation's camp has no walls, but its people can ride away: unless the warriors choose to stand
            // or are caught, the army finds an empty camp and wears itself out on the open grassland.
            const double catch_chance = 0.5 / (1.0 + 1.5 * double(polity_mod(d, TE_RAID)));
            if (W.men[1] >= 0.8f * W.men[0] || rng.uniform() < catch_chance) {
                W.siege = 1;
                war_battle(wi, month, yr, true);
                if (state_.wars[wi].ended != kAlive) return;
            } else {
                W.exhaustion[0] += 0.15f;
            }
        } else {
            // At the walls: starve them out, or storm them.
            W.siege++;
            W.men[0] *= 0.97f;   // sickness in the camp
            if (W.siege >= 3) {
                // ...and in the crowded, hungry town.
                const float rate = W.siege >= 6 ? 0.01f : 0.005f;
                Groups& G = state_.groups;
                float sick = 0;
                for (size_t g = 0; g < G.slots(); ++g)
                    if (G.pop[g] > 0 && G.cell[g] == D.capital_cell) {
                        const float dd = G.pop[g] * rate;
                        G.pop[g] = std::max(1.0f, G.pop[g] - dd);
                        sick += dd;
                    }
                if (W.siege % 6 == 0 && sick >= 100.0f) {
                    Event e;
                    e.year = yr;
                    e.type = EV_PESTILENCE;
                    e.culture = a;
                    e.culture2 = d;
                    e.cell = D.capital_cell;
                    e.amount = sick;
                    e.amount2 = W.siege;
                    e.spare = uint16_t(D.capital < 65534 ? D.capital + 1 : 0);
                    log_event(e, {{W.declared, 1.0f}});
                }
            }
            // A garrison that clearly outnumbers the besiegers comes out to fight them under the walls.
            {
                const Figure* cd = W.commander[1] ? &state_.figures[W.commander[1] - 1] : nullptr;
                const float bold = cd ? float(cd->pers[P_BOLDNESS]) / 200.0f : 0.0f;
                if (W.men[1] * W.morale[1] >= (1.4f - bold) * W.men[0] * W.morale[0] && rng.uniform() < 0.5) {
                    W.cell[1] = W.cell[0];
                    war_battle(wi, month, yr, false);
                    if (state_.wars[wi].ended != kAlive) return;
                    state_.wars[wi].cell[1] = state_.polities[d].capital_cell;
                    if (state_.wars[wi].cell[0] != state_.polities[d].capital_cell) goto done;   // driven off
                }
            }
            const float fort = float(D.level - 1) + 4.0f * polity_mod(d, TE_DEFENCE);
            const float need = 3.0f + 3.0f * fort + 3.0f * W.men[1] / std::max(W.men[0], 1.0f);
            const Figure* ca = W.commander[0] ? &state_.figures[W.commander[0] - 1] : nullptr;
            const bool storm = W.men[1] > 0 && ca && ((ca->pers[P_BOLDNESS] > 40 && W.siege >= 3) || W.siege >= need + 3);
            if (storm) {
                war_battle(wi, month, yr, true);
                if (state_.wars[wi].ended != kAlive) return;
            } else if (W.siege >= need) {
                state_.wars[wi].men[1] *= 0.3f;   // the starving garrison gives up
                war_battle(wi, month, yr, true);   // (the gates open: resolved as a fall, see war_battle)
                if (state_.wars[wi].ended != kAlive) return;
            }
        }
    }
done:
    War& W = state_.wars[wi];
    {   // Where the armies stand this month.
        const Polity& D = state_.polities[W.side[1]];
        const bool season = campaigning(W.cell[0], month);
        army_step(wi, 0, W.cell[0] == D.capital_cell ? AD_SIEGE : season ? AD_MARCHING : AD_CAMP);
        army_step(wi, 1, W.cell[1] == D.capital_cell ? AD_GARRISON : AD_FIELD);
    }
    // Peace: the capital taken, enough won, or too worn out to go on.
    if (W.flags & WF_CAPITAL_TAKEN) {
        // Swallowing a kingdom whole takes a clear edge; otherwise its rulers bow and pay.
        const Polity& A = state_.polities[W.side[0]];
        const Polity& D = state_.polities[W.side[1]];
        const bool swallow = D.level == 1 || (A.level >= D.level && A.pop >= float(pol_.swallow_ratio) * D.pop) || (A.flags & PF_NOMAD);
        war_ends(wi, W.aim == WA_CONQUEST && swallow ? WR_CONQUERED : WR_TRIBUTE, yr, 0);
    }
    else if (W.score >= 0.6f) war_ends(wi, W.aim == WA_CONQUEST && (W.flags & WF_CAPITAL_TAKEN) ? WR_CONQUERED : WR_TRIBUTE, yr, 0);
    else if (W.score <= -0.5f) war_ends(wi, WR_FAILED, yr, 0);
    else if (W.exhaustion[0] >= 1.0f) war_ends(wi, W.score > 0.25f ? WR_TRIBUTE : W.score < -0.1f ? WR_FAILED : WR_EXHAUSTED, yr, 0);
    else if (W.exhaustion[1] >= 1.2f) war_ends(wi, W.score > -0.1f ? WR_TRIBUTE : WR_EXHAUSTED, yr, 0);
    else if (W.months >= 72) war_ends(wi, WR_EXHAUSTED, yr, 0);
}

// What a battle costs: the beaten lose a tenth to a fifth of their men, a quarter to nearly half in a rout (a rout is
// likelier the more lopsided the fight), the victors 3-9% (more storming walls). Pre-modern battle tolls: Bodart's and
// Clodfelter's tallies put victors' losses near 5-10% and the beaten's at 15-30% or more once they broke.
void Simulation::battle_toll(Rng& rng, float ratio, bool assault, float& lose, float& win, bool& rout) {
    rout = ratio > 1.6f || rng.uniform() < 0.25;
    lose = rout ? 0.25f + 0.2f * float(rng.uniform()) : 0.1f + 0.1f * float(rng.uniform());
    win = (assault ? 0.08f : 0.03f) + 0.06f * float(rng.uniform());
}

// A fight off the campaign trail (a revolt against the troops on the spot, a civil war at court), decided as battles
// are: numbers times quality, squared (Lanchester), with the day's luck; bled as battles are.
Simulation::Clash Simulation::clash(float men_a, float qual_a, float men_b, float qual_b, Rng& rng) {
    const float sa = men_a * qual_a * float(dm::exp(0.25 * rng.normal()));
    const float sb = men_b * qual_b * float(dm::exp(0.25 * rng.normal()));
    Clash r;
    r.a_wins = rng.uniform() < double(sa) * sa / (double(sa) * sa + double(sb) * sb + 1.0);
    const float ratio = r.a_wins ? sa / std::max(sb, 1.0f) : sb / std::max(sa, 1.0f);
    float lose, win;
    bool rout;
    battle_toll(rng, ratio, false, lose, win, rout);
    r.dead_a = men_a * (r.a_wins ? win : lose);
    r.dead_b = men_b * (r.a_wins ? lose : win);
    return r;
}

bool Simulation::war_battle(uint32_t wi, int month, int32_t yr, bool assault) {
    const World& w = world_;
    auto& F = state_.figures;
    War& W = state_.wars[wi];
    const uint32_t a = W.side[0], d = W.side[1];
    Polity& A = state_.polities[a];
    Polity& D = state_.polities[d];
    Rng rng(state_.seed, SYS_WAR, uint64_t(wi) * 13 + 3, uint64_t(yr - kStartYear) * 12 + uint64_t(month));
    const uint32_t where = assault ? D.capital_cell : W.cell[0];
    const uint32_t ca = W.commander[0], cd = W.commander[1];
    // Numbers, spirit, the commanders' skill, arms and drill; the ground and walls favour the defender.
    const float ta = 1.0f + float(ca ? F[ca - 1].talent[TL_WAR] : 40) / 200.0f;
    const float td = 1.0f + float(cd ? F[cd - 1].talent[TL_WAR] : 40) / 200.0f;
    const bool river = big_river(w, farm_, where);
    const float ground = 1.0f + float(w.rugg[where]) / 1500.0f + (river && !assault ? 0.15f : 0.0f);
    const float walls = assault && !(D.flags & PF_NOMAD) ? 1.8f + 1.0f * float(D.level - 1) + 3.0f * polity_mod(d, TE_DEFENCE) : 1.0f;
    const float sa = W.men[0] * W.morale[0] * ta * (1.0f + polity_mod(a, TE_WAR)) *
                     (W.aim == WA_RAID ? 1.0f + polity_mod(a, TE_RAID) : 1.0f) * float(dm::exp(0.25 * rng.normal()));
    const float sd = W.men[1] * W.morale[1] * td * (1.0f + polity_mod(d, TE_WAR)) * ground * walls *
                     float(dm::exp(0.25 * rng.normal()));
    // Horsemen of the grasslands are terrible on open ground (not at a city's walls).
    const float open = std::clamp(1.0f - float(w.rugg[where]) / 800.0f, 0.0f, 1.0f);
    const float ha = (A.flags & PF_NOMAD) && !assault ? 1.0f + 0.75f * polity_mod(a, TE_RAID) * open : 1.0f;
    const float hd = (D.flags & PF_NOMAD) && !assault ? 1.0f + 0.75f * polity_mod(d, TE_RAID) * open : 1.0f;
    const bool won = rng.uniform() < double(sa) * ha * sa * ha / (double(sa) * ha * sa * ha + double(sd) * hd * sd * hd + 1.0);
    const float ratio = won ? sa / std::max(sd, 1.0f) : sd / std::max(sa, 1.0f);
    float lose, win;
    bool rout;
    battle_toll(rng, ratio, assault, lose, win, rout);
    const float dead_a = W.men[0] * (won ? win : lose), dead_d = W.men[1] * (won ? lose : win);
    W.men[0] -= dead_a;
    W.men[1] -= dead_d;
    W.dead += dead_a + dead_d;
    W.battles++;
    // The commanders: the beaten one may fall, a bold one more often.
    uint32_t fallen = 0;
    {
        const uint32_t lc = won ? cd : ca;
        if (lc && F[lc - 1].died == kAlive) {
            const double risk = (rout ? 0.12 : 0.05) + std::max(0, int(F[lc - 1].pers[P_BOLDNESS])) / 1000.0;
            if (rng.uniform() < risk) fallen = lc;
        }
        const uint32_t wc = won ? ca : cd;
        if (!fallen && wc && F[wc - 1].died == kAlive && rng.uniform() < 0.02) fallen = wc;
    }
    Event e;
    e.year = yr;
    e.type = assault ? EV_SIEGE : EV_BATTLE;
    e.culture = a;
    e.culture2 = d;
    e.cell = where;
    e.cell2 = won ? ca : cd;
    e.spare = uint16_t(assault ? (D.capital < 65534 ? D.capital + 1 : 0) : nearest_town(where));
    if (assault) {
        e.amount2 = W.siege;
        e.flags = won ? 1 | (W.men[1] > 0.5f * dead_d ? 2 : 0) : 0;   // (a starved garrison opens the gates)
    } else {
        e.amount = dead_a;
        e.amount2 = dead_d;
        e.flags = (won ? 1 : 0) | (rout ? 2 : 0) | (fallen ? 4 : 0) | 8;
        // A beaten army leaves men behind, a routed one many: those caught are led away as slaves (not in a war among a realm's
        // own people). They are men of the beaten realm's heartland.
        const uint32_t victor = won ? a : d, beaten = won ? d : a;
        if (W.aim != WA_THRONE && W.aim != WA_SUBDUE && slavery_lawful(victor)) {
            Groups& G = state_.groups;
            const float taken = (rout ? 0.5f : 0.2f) * (won ? dead_d : dead_a);
            const uint32_t bc = state_.polities[beaten].capital_cell;
            const uint32_t from = bc < cell_top_.size() ? cell_top_[bc] : 0;
            if (from && taken >= 100.0f && G.pop[from - 1] > 3.0f * taken) {
                G.pop[from - 1] -= taken;
                enslave_in(victor, from - 1, taken, uint32_t(state_.events.size()) + 1);   // (this battle, logged below)
                e.flags |= uint16_t(std::min(4095, int(taken / 100.0f)) << 4);       // captives, in hundreds
            }
        }
    }
    // The sack: what the victor does with a taken city is the commander's choice.
    float sacked = 0;
    uint8_t sack = 0;
    if (assault && won) {
        const Figure* cf = ca ? &F[ca - 1] : nullptr;
        // (a realm whose law forbids slavery cannot sell the people of the town; its greedy commanders plunder instead)
        if (cf && cf->pers[P_COMPASSION] > 40) sack = 3;
        else if (cf && cf->pers[P_GREED] > 30 && slavery_lawful(a) && rng.uniform() < 0.5) sack = 2;
        else if (cf && cf->pers[P_COMPASSION] < -30 && rng.uniform() < 0.4) sack = 1;
        const float share = sack == 1 ? 0.25f : sack == 2 ? 0.15f : sack == 3 ? 0.0f : 0.03f;
        Groups& G = state_.groups;
        const uint32_t taker = A.capital_cell < cell_top_.size() ? cell_top_[A.capital_cell] : 0;
        for (size_t g = 0; g < G.slots(); ++g) {
            if (G.pop[g] <= 0 || G.cell[g] != where) continue;
            const float gone = G.pop[g] * share;
            G.pop[g] -= gone;
            sacked += gone;
        }
        uint32_t teacher = UINT32_MAX;
        float most = 0;
        for (size_t g = 0; g < G.slots(); ++g)
            if (G.pop[g] > most && G.cell[g] == where) {
                most = G.pop[g];
                teacher = uint32_t(g);
            }
        if (sack == 2 && taker && G.pop[taker - 1] > 0 && teacher != UINT32_MAX) {   // carried off as slaves, with their crafts
            enslave_in(a, teacher, sacked, uint32_t(state_.events.size()) + 1);   // (the sack, logged below)
            teach(taker - 1, teacher, 10.0f * sacked / G.pop[taker - 1]);
        }
        const float loot = std::max(D.treasury, 0.0f) * (sack == 3 ? 0.15f : 0.4f);
        D.treasury -= loot;
        A.treasury += loot;
        e.amount = sacked;
        e.flags |= uint16_t(sack << 2);
    }
    const uint32_t ev = log_event(e, {{W.declared, 1.0f}});
    // The people of the place flee the fighting (and the sack).
    if (state_.cell_owner[where] == d + 1) flee(where, assault ? (won ? 0.1f : 0.03f) : 0.05f, a, ev, yr);
    else if (state_.cell_owner[where] == a + 1) flee(where, 0.05f, d, ev, yr);
    A.army = std::max(0.0f, A.army - dead_a);
    D.army = std::max(0.0f, D.army - dead_d);
    realm_shift(a, RF_ARMY, -dead_a, ev);
    realm_shift(d, RF_ARMY, -dead_d, ev);
    if (W.aim == WA_THRONE || W.aim == WA_SUBDUE) {
        // In a war among their own, men go over to whichever side fortune favours.
        const int lo = won ? 1 : 0;
        const float turn = (rout ? 0.2f : 0.1f) * std::max(W.men[lo], 0.0f);
        W.men[lo] -= turn;
        W.men[1 - lo] += turn;
        Polity& L = lo ? D : A;
        Polity& Wn = lo ? A : D;
        const float t = std::min(turn, L.army);
        L.army -= t;
        Wn.army += t;
        realm_shift(lo ? d : a, RF_ARMY, -t, ev);
        realm_shift(lo ? a : d, RF_ARMY, t, ev);
    }
    if (won) {
        if (ca) F[ca - 1].victories++;
        if (cd) F[cd - 1].defeats++;
        W.morale[0] = std::min(1.2f, W.morale[0] + 0.1f);
        W.morale[1] = std::max(0.2f, W.morale[1] - 0.25f);
        W.score = std::min(1.0f, W.score + (assault ? 0.5f : 0.2f) + (rout ? 0.15f : 0.0f));
        W.cell[1] = D.capital_cell;   // what is left falls back behind the walls
        if (assault) {
            W.flags |= WF_CAPITAL_TAKEN;
            W.men[1] = 0;
        }
        D.legitimacy = std::max(0.0f, D.legitimacy - 0.04f);
        add_legitimacy_cause(d, ev, 0.04f);
    } else {
        if (cd) F[cd - 1].victories++;
        if (ca) F[ca - 1].defeats++;
        W.morale[1] = std::min(1.2f, W.morale[1] + 0.1f);
        W.morale[0] = std::max(0.2f, W.morale[0] - 0.25f);
        W.score = std::max(-1.0f, W.score - 0.25f - (rout ? 0.15f : 0.0f));
        if (rout || assault) {   // broken, they go home to regroup; the siege is lifted
            W.cell[0] = A.capital_cell;
            W.siege = 0;
        }
        A.legitimacy = std::max(0.0f, A.legitimacy - 0.04f);
        add_legitimacy_cause(a, ev, 0.04f);
    }
    if (fallen) {
        const uint32_t f = fallen - 1;
        const uint32_t fp = F[f].polity;
        figure_dies(f, 1, ev);
        if (fp && !(state_.polities[fp - 1].flags & PF_ENDED) && state_.polities[fp - 1].ruler == f + 1)
            succession(fp - 1, F[f].death_event);   // (may start a civil war: a new war on the list)
        War& W2 = state_.wars[wi];
        W2.commander[0] = W2.commander[0] == fallen ? war_commander(a) : W2.commander[0];
        W2.commander[1] = W2.commander[1] == fallen ? war_commander(d) : W2.commander[1];
    }
    War& W3 = state_.wars[wi];
    if (W3.men[0] < 50.0f) W3.exhaustion[0] += 0.3f;   // no army left to fight with
    if (W3.men[1] < 50.0f && !(W3.flags & WF_CAPITAL_TAKEN)) W3.exhaustion[1] += 0.3f;
    return won;
}

int Simulation::truce_length(uint32_t wi, int32_t ended) const {
    Rng rng(state_.seed, SYS_WAR, uint64_t(wi) * 13 + 9, uint64_t(ended - kStartYear));
    return pol_.truce_years + int(rng.below(uint32_t(pol_.truce_more + 1)));
}

void Simulation::war_ends(uint32_t wi, uint8_t result, int32_t yr, uint32_t) {
    War& W = state_.wars[wi];
    // A rising ends its own ways: the throne taken, the rebels crushed, or their land kept as a realm of their own.
    if (W.aim == WA_THRONE && result != WR_GONE) {
        if (W.flags & WF_CAPITAL_TAKEN) result = WR_USURPED;
        else if (result == WR_TRIBUTE) result = WR_INDEPENDENT;
        else if ((result == WR_FAILED && W.score <= -0.3f) || (result == WR_EXHAUSTED && W.score < -0.1f)) result = WR_CRUSHED;
        else result = WR_INDEPENDENT;
    } else if (W.aim == WA_SUBDUE && result != WR_GONE) {
        if ((W.flags & WF_CAPITAL_TAKEN) || result == WR_CONQUERED) result = WR_CRUSHED;
        else if (result != WR_TRIBUTE) result = WR_INDEPENDENT;
    }
    merc_release(wi, result);   // (the companies go: their contract is over)
    W.ended = yr;
    W.result = result;
    army_step(wi, 0, AD_DISBANDED);
    army_step(wi, 1, AD_DISBANDED);
    if (result == WR_GONE) return;   // one side is no more (some other way)
    const uint32_t a = W.side[0], d = W.side[1];
    Polity& A = state_.polities[a];
    Polity& D = state_.polities[d];
    Event e;
    e.year = yr;
    e.type = EV_PEACE;
    e.culture = a;
    e.culture2 = d;
    e.amount = W.dead;
    e.amount2 = W.months;
    e.flags = result == WR_FAILED ? 0 : result == WR_TRIBUTE ? 1 : result == WR_CONQUERED ? 2 : result == WR_RAIDED ? 7 : 3;
    // A war of realms that ends with neither beaten ends in a sworn peace (the Egyptian-Hittite treaty, the Thirty Years'
    // Peace of Athens and Sparta), kept or broken by the rulers who come after (wars_year).
    if ((result == WR_FAILED || result == WR_EXHAUSTED) && (W.aim == WA_CONQUEST || W.aim == WA_TRIBUTE))
        e.spare = uint16_t(truce_length(wi, yr));
    const bool rising = result == WR_CRUSHED || result == WR_USURPED || result == WR_INDEPENDENT;
    const uint32_t crown = W.aim == WA_THRONE ? d : a, reb = W.aim == WA_THRONE ? a : d;
    if (rising) {   // (always told as the rebels against the realm)
        e.culture = reb;
        e.culture2 = crown;
        e.flags = result == WR_CRUSHED ? 4 : result == WR_USURPED ? 5 : 6;
        e.cell = state_.polities[reb].ruler ? state_.polities[reb].ruler - 1 : 0;
    }
    std::vector<CauseLink> causes{{W.declared, 1.0f}};
    for (size_t k = state_.events.size(); k-- > 0 && causes.size() < 4;) {   // its last battle or siege
        const Event& x = state_.events[k];
        if (x.year < W.began) break;
        if (forced_day_ >= 0 && x.year == yr && int(x.day) > forced_day_) continue;   // (another war's, fought later this year)
        if ((x.type == EV_BATTLE || x.type == EV_SIEGE) && x.culture == a && x.culture2 == d) causes.push_back({uint32_t(k) + 1, 0.8f});
    }
    const uint32_t ev = log_event(e, causes);
    auto& F = state_.figures;
    if (rising) {
        Polity& C = state_.polities[crown];
        Polity& R = state_.polities[reb];
        Rng rng(state_.seed, SYS_WAR, uint64_t(wi) * 13 + 4, uint64_t(yr - kStartYear));
        const uint32_t leader = R.ruler ? R.ruler - 1 : UINT32_MAX;
        if (result == WR_INDEPENDENT) {
            R.overlord = 0;
            R.flags &= uint8_t(~PF_CLIENT);
            realm_shift(reb, RF_LEGITIMACY, std::min(0.15f, 1.0f - R.legitimacy), ev);
            R.legitimacy = std::min(1.0f, R.legitimacy + 0.15f);
            C.legitimacy = std::max(0.0f, C.legitimacy - 0.1f);
            add_legitimacy_cause(crown, ev, 0.1f);
            return;
        }
        std::vector<uint32_t> land;
        for (uint32_t c = 0; c < state_.cell_owner.size(); ++c)
            if (state_.cell_owner[c] == reb + 1) land.push_back(c);
        const uint32_t house = R.house;
        end_polity(reb, crown + 1, {{ev, 1.0f}});
        annex_land(crown, land);
        Polity& C2 = state_.polities[crown];
        if (result == WR_CRUSHED) {
            realm_shift(crown, RF_LEGITIMACY, std::min(0.06f, 1.0f - C2.legitimacy), ev);
            C2.legitimacy = std::min(1.0f, C2.legitimacy + 0.06f);
            // The rebels' leader: put to death, unless the ruler is merciful (or he got away).
            const uint32_t judge = C2.ruler ? C2.ruler - 1 : UINT32_MAX;
            const double mercy = judge != UINT32_MAX ? std::clamp(0.15 + F[judge].pers[P_COMPASSION] / 200.0, 0.0, 0.6) : 0.3;
            if (leader != UINT32_MAX && F[leader].died == kAlive && rng.uniform() > mercy + 0.15) {
                Event x;
                x.year = yr;
                x.type = EV_EXECUTION;
                x.culture2 = crown;
                x.cell = judge != UINT32_MAX ? judge : leader;
                x.cell2 = leader;
                const uint32_t xe = log_event(x, {{ev, 1.0f}});
                figure_dies(leader, 2, xe);
                if (judge != UINT32_MAX) F[judge].executions = uint8_t(std::min(255, F[judge].executions + 1));
            }
            // A cruel ruler takes revenge on the people who rose: the rebels' town pays in blood.
            if (judge != UINT32_MAX && F[judge].pers[P_COMPASSION] < -30 && R.capital_cell < state_.cell_owner.size()) {
                Groups& G = state_.groups;
                for (size_t g = 0; g < G.slots(); ++g)
                    if (G.pop[g] > 0 && G.cell[g] == R.capital_cell) {
                        const float gone = G.pop[g] * 0.15f;
                        G.pop[g] -= gone;
                        state_.events[ev - 1].amount += gone;
                    }
            }
        } else {   // WR_USURPED: the rebels' leader takes the throne; the old ruler dies or is cast aside
            const uint32_t old = C2.ruler ? C2.ruler - 1 : UINT32_MAX;
            if (old != UINT32_MAX && F[old].died == kAlive && rng.uniform() < 0.6) figure_dies(old, 3, ev);
            if (leader != UINT32_MAX && F[leader].died == kAlive) {
                if (house) {
                    state_.orgs[house - 1].polity = crown + 1;
                    state_.polities[crown].house = house;
                }
                Polity& C3 = state_.polities[crown];
                C3.legitimacy = std::max(0.0f, std::min(C3.legitimacy, 0.45f));
                set_ruler(crown, leader, 3, ev);
            } else if (old != UINT32_MAX && F[old].died != kAlive) {
                succession(crown, ev);
            }
        }
        return;
    }
    if (result == WR_TRIBUTE || result == WR_CONQUERED) {
        realm_shift(a, RF_LEGITIMACY, std::min(0.08f, 1.0f - A.legitimacy), ev);
        A.legitimacy = std::min(1.0f, A.legitimacy + 0.08f);
        D.legitimacy = std::max(0.0f, D.legitimacy - 0.12f);
        add_legitimacy_cause(d, ev, 0.12f);
        if (A.ruler) {
            Figure& cq = F[A.ruler - 1];
            if (cq.victories >= 3 && cq.talent[TL_WAR] >= 70 && cq.pers[P_BOLDNESS] >= 20 && !cq.exceptional)
                cq.exceptional = EX_CONQUEROR;
        }
        // A conqueror may keep a beaten kingdom far from home, or of another people, as a client rather than swallow it:
        // its king keeps his throne, pays tribute and sends men to his overlord's wars (the vassal kings of the Hittites,
        // of Assyria in its early centuries, of Rome's East). One who wants it all, takes it all.
        if (result == WR_CONQUERED && A.level >= 2 && D.level >= 2 && !(A.flags & PF_NOMAD) && !(D.flags & PF_NOMAD) && !D.overlord &&
            D.ruler && F[D.ruler - 1].died == kAlive) {
            Rng rng(state_.seed, SYS_WAR, uint64_t(wi) * 13 + 8, uint64_t(yr - kStartYear));
            const double km = km_between(A.capital_cell, D.capital_cell);
            const bool foreign = D.culture != A.culture;
            double chance = pol_.client_base + (km > 600.0 ? 0.25 : 0.0) + (foreign ? 0.2 : 0.0);
            if (A.level < 3) chance = std::max(chance, pol_.client_kingdom);   // (no governors to rule it with)
            if (A.ruler && F[A.ruler - 1].pers[P_AMBITION] > 50) chance *= 0.5;
            if (rng.uniform() < chance) {
                W.result = WR_CLIENT;
                state_.events[ev - 1].flags = 8;
                D.overlord = a + 1;
                D.flags |= PF_CLIENT;
                return;
            }
        }
        if (result == WR_CONQUERED) {
            {   // The fallen capital's craftsmen and scribes now work for the conqueror.
                const uint32_t tg = D.capital_cell < cell_top_.size() ? cell_top_[D.capital_cell] : 0;
                const uint32_t lg = A.capital_cell < cell_top_.size() ? cell_top_[A.capital_cell] : 0;
                if (tg && lg) teach(lg - 1, tg - 1, 0.75f);
            }
            std::vector<uint32_t> land;
            for (uint32_t c = 0; c < state_.cell_owner.size(); ++c)
                if (state_.cell_owner[c] == d + 1) land.push_back(c);
            // The conqueror carries off part of the conquered as slaves, to work the estates of his heartland (the
            // fallen capital and its district hardest hit; more under a greedy ruler).
            // What is left of its army does not go home: under its commander it sells its swords.
            if (W.men[1] >= 600.0f) {
                const uint32_t cm = W.commander[1] && F[W.commander[1] - 1].died == kAlive && F[W.commander[1] - 1].role != FR_RULER
                                        ? W.commander[1] - 1
                                        : new_figure(D.culture, 0, yr - 30, 0, 0, 0, 0);
                const float chest = 0.5f * std::max(D.treasury, 0.0f);   // (they carry off what is left of the war chest)
                D.treasury -= chest;
                found_company(D.culture, cm, 0.5f * W.men[1], chest, D.capital_cell, {{ev, 1.0f}});
            }
            if (slavery_lawful(a) && !land.empty()) {
                Groups& G = state_.groups;
                const Figure* rf = A.ruler ? &F[A.ruler - 1] : nullptr;
                const float share = kConquestSlaves * (rf && rf->pers[P_GREED] > 30 ? 2.0f : 1.0f) *
                                    (rf && rf->pers[P_COMPASSION] > 40 ? 0.25f : 1.0f);
                std::vector<uint8_t> in(state_.cell_owner.size(), 0);
                for (uint32_t c : land) in[c] = c == D.capital_cell ? 3 : 1;
                float taken = 0, most = 0;
                uint32_t from = UINT32_MAX;
                for (size_t g = 0; g < G.slots(); ++g) {
                    if (G.pop[g] <= 0 || G.bond[g] || !in[G.cell[g]]) continue;
                    const float t = G.pop[g] * share * float(in[G.cell[g]]);
                    G.pop[g] -= t;
                    taken += t;
                    if (t > most) { most = t; from = uint32_t(g); }
                }
                if (from != UINT32_MAX && taken >= 1.0f) {
                    enslave_in(a, from, taken, ev);
                    state_.events[ev - 1].spare = uint16_t(std::min(65535.0f, taken / 100.0f));   // (in hundreds)
                }
            }
            end_polity(d, a + 1, {{ev, 1.0f}});
            annex_land(a, land);
            if (state_.polities[a].flags & PF_NOMAD) {
                // The conquerors settle: they rule from the fallen capital, as kings, and strike their camp.
                Polity& A2 = state_.polities[a];
                const Polity& D2 = state_.polities[d];
                if (A2.capital < state_.settlements.size()) state_.settlements[A2.capital].alive = 0;
                A2.flags &= uint8_t(~PF_NOMAD);
                A2.capital = D2.capital;
                A2.capital_cell = D2.capital_cell;
                state_.cell_owner[A2.capital_cell] = a + 1;
                state_.cell_control[A2.capital_cell] = 1.0f;
                if (D2.level > A2.level) {
                    realm_shift(a, RF_LEVEL, float(D2.level) - float(A2.level), ev);
                    A2.level = D2.level;
                    A2.peak_level = std::max(A2.peak_level, A2.level);
                }
            }
            // Some will not submit: the fallen ruler leads his house and part of his people away to found a realm
            // in unclaimed land.
            const Polity& Df = state_.polities[d];
            const uint32_t king = Df.ruler ? Df.ruler - 1 : UINT32_MAX;
            if (!(Df.flags & PF_NOMAD) && king != UINT32_MAX && F[king].died == kAlive) {
                Rng rng(state_.seed, SYS_WAR, uint64_t(wi) * 13 + 6, uint64_t(yr - kStartYear));
                const double chance = 0.25 * (Df.level >= 2 ? 1.0 : 0.5) *
                                      std::clamp(1.0 + F[king].pers[P_BOLDNESS] / 100.0 + F[king].pers[P_HONOUR] / 200.0, 0.3, 2.0);
                if (rng.uniform() < chance) {
                    const World& w = world_;
                    const uint32_t from = Df.capital_cell;
                    std::vector<int32_t> town(w.n, -1);
                    for (uint32_t s = 0; s < state_.settlements.size(); ++s)
                        if (state_.settlements[s].alive && !state_.cell_owner[state_.settlements[s].cell]) town[state_.settlements[s].cell] = int32_t(s);
                    std::vector<int8_t> steps(w.n, -1);
                    std::vector<uint32_t> frontier{from}, next;
                    steps[from] = 0;
                    int32_t refuge = -1;
                    double best = -1e30;
                    for (int s = 1; s <= 15 && !frontier.empty(); ++s) {
                        next.clear();
                        for (uint32_t c : frontier)
                            for (int k = 0; k < w.neighbour_count(c); ++k) {
                                const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
                                if (m < 0 || steps[m] >= 0 || state_.land[m] < 0.5f || state_.ice[m] >= 0.5f) continue;
                                steps[m] = int8_t(s);
                                next.push_back(uint32_t(m));
                                if (s >= 3 && town[m] >= 0) {
                                    const double score = double(state_.settlements[size_t(town[m])].pop) / 5000.0 - 0.1 * s + rng.uniform();
                                    if (score > best) {
                                        best = score;
                                        refuge = town[m];
                                    }
                                }
                            }
                        frontier.swap(next);
                    }
                    if (refuge >= 0) {
                        const uint32_t to = state_.settlements[size_t(refuge)].cell;
                        const float went = move_people(from, to, 0.15f, -1);
                        if (went >= 300.0f) {
                            Event x;
                            x.year = yr;
                            x.type = EV_REFUGEES;
                            x.culture = Df.culture;
                            x.culture2 = d;
                            x.cell = from;
                            x.cell2 = to;
                            x.amount = went;
                            const uint32_t xe = log_event(x, {{ev, 1.0f}});
                            const uint32_t old_house = Df.house;
                            const uint32_t cu = Df.culture;
                            const uint8_t lvl = uint8_t(std::max(1, int(Df.level) - 1));
                            const uint32_t np = new_polity(cu, uint32_t(refuge), king, d + 1, 6, {{xe, 1.0f}}, lvl);
                            Polity& Np = state_.polities[np];
                            if (old_house && old_house - 1 < state_.orgs.size()) {   // the old ruling house goes on, in exile
                                if (Np.house && Np.house != old_house) state_.orgs[Np.house - 1].ended = yr;
                                Np.house = old_house;
                                state_.orgs[old_house - 1].polity = np + 1;
                                F[king].house = old_house;
                            }
                        }
                    }
                }
            }
        } else {
            D.overlord = a + 1;
            // A war of conquest won without swallowing the realm: the beaten king pays, and gives up the provinces the
            // victor's army stands in.
            if (W.aim == WA_CONQUEST && A.level >= 2 && D.level >= 2 && !((A.flags | D.flags) & PF_NOMAD)) cede_provinces(d, a, ev, yr, W.cell[0]);
        }
    } else if (result == WR_RAIDED) {
        realm_shift(a, RF_LEGITIMACY, std::min(0.05f, 1.0f - A.legitimacy), ev);
        A.legitimacy = std::min(1.0f, A.legitimacy + 0.05f);
        D.legitimacy = std::max(0.0f, D.legitimacy - 0.04f);
        add_legitimacy_cause(d, ev, 0.04f);
    } else if (result == WR_FAILED) {
        const float cost = W.aim == WA_RAID ? 0.05f : 0.1f;   // (a raid that comes home empty is soon forgotten)
        A.legitimacy = std::max(0.0f, A.legitimacy - cost);
        add_legitimacy_cause(a, ev, cost);
        realm_shift(d, RF_LEGITIMACY, std::min(0.05f, 1.0f - D.legitimacy), ev);
        D.legitimacy = std::min(1.0f, D.legitimacy + 0.05f);
    } else {
        A.legitimacy = std::max(0.0f, A.legitimacy - 0.03f);
        add_legitimacy_cause(a, ev, 0.03f);
    }
}

// A raid: the raiders ride fast into a settled realm's land, ravage district after district for grain, herds and
// captives, slip away from armies when they can, and go home laden; a realm too weak to stop them may buy peace
// with tribute, and one with no army left may lose its capital, and its throne, to them.
void Simulation::raid_month(uint32_t wi, int month, int32_t yr) {
    const World& w = world_;
    Rng rng(state_.seed, SYS_NOMAD, uint64_t(wi) * 13 + 5, uint64_t(yr - kStartYear) * 12 + uint64_t(month));
    uint8_t doing = AD_MARCHING;
    {
        War& W = state_.wars[wi];
        const uint32_t a = W.side[0], d = W.side[1];
        W.exhaustion[0] += 0.01f;
        W.exhaustion[1] += 0.015f;
        const bool season = campaigning(W.cell[0], month);
        const bool laden = W.score >= 0.6f || W.months > 7;
        const float horses = polity_mod(a, TE_RAID);   // riding and the bow make raiders fast and hard to catch
        if (!season) {
            doing = AD_CAMP;
        } else if (!laden) {
            // Ride: to the border, then on into their land.
            const bool inside = state_.cell_owner[W.cell[0]] == d + 1;
            float budget = (inside ? 2.5f : 6.0f) * (1.0f + horses);
            while (budget > 0 && W.cell[0] != state_.polities[d].capital_cell) {
                uint32_t best = W.cell[0];
                float bd = war_dist_[W.cell[0]], step = 0;
                for (int k = 0; k < w.neighbour_count(W.cell[0]); ++k) {
                    const int32_t m = w.nbrs[6 * size_t(W.cell[0]) + size_t(k)];
                    if (m >= 0 && war_dist_[m] < bd) {
                        bd = war_dist_[m];
                        best = uint32_t(m);
                        step = war_dist_[W.cell[0]] - war_dist_[m];
                    }
                }
                if (best == W.cell[0]) break;
                const bool crossing = state_.cell_owner[W.cell[0]] != d + 1 && state_.cell_owner[best] == d + 1;
                W.cell[0] = best;
                budget -= std::max(step, 0.3f);
                if (crossing) break;
            }
            if (war_dist_[W.cell[0]] >= kInf) W.exhaustion[0] += 0.1f;   // no way to them
            const uint32_t here = W.cell[0];
            if (state_.cell_owner[here] == d + 1) {
                // The realm's army may catch them; mounted raiders are hard to bring to battle.
                const double catch_chance = 0.5 / (1.0 + 1.5 * double(horses));
                if (W.men[1] > 0 && W.men[1] * W.morale[1] >= 0.6f * W.men[0] * W.morale[0] && rng.uniform() < catch_chance) {
                    W.cell[1] = here;
                    war_battle(wi, month, yr, false);
                    if (state_.wars[wi].ended != kAlive) return;
                }
                War& W2 = state_.wars[wi];
                const Polity& D = state_.polities[d];
                if (state_.cell_owner[W2.cell[0]] == d + 1 && W2.cell[0] == D.capital_cell && W2.men[1] < 0.3f * W2.men[0] &&
                    rng.uniform() < 0.6) {
                    war_battle(wi, month, yr, true);   // the capital lies open: they storm it
                    if (state_.wars[wi].ended != kAlive) return;
                }
                War& W3 = state_.wars[wi];
                if (state_.cell_owner[W3.cell[0]] == d + 1 && !(W3.flags & WF_CAPITAL_TAKEN)) {
                    // Pillage the district: grain and herds, people killed and people carried off as slaves.
                    doing = AD_PILLAGE;
                    const uint32_t at = W3.cell[0];
                    std::vector<uint32_t> cells{at};
                    for (int k = 0; k < w.neighbour_count(at); ++k) {
                        const int32_t m = w.nbrs[6 * size_t(at) + size_t(k)];
                        if (m >= 0 && state_.cell_owner[m] == d + 1) cells.push_back(uint32_t(m));
                    }
                    const Figure* cf = W3.commander[0] ? &state_.figures[W3.commander[0] - 1] : nullptr;
                    const float take = 0.03f + (cf && cf->pers[P_GREED] > 30 ? 0.03f : 0.0f);
                    const float kill = 0.01f + (cf && cf->pers[P_COMPASSION] < -30 ? 0.03f : 0.0f);
                    Groups& G = state_.groups;
                    float loot = 0, taken = 0, killed = 0, most = 0;
                    uint32_t teacher = UINT32_MAX;
                    const float can_carry = 0.5f * W3.men[0];   // captives are driven home by the raiders
                    for (uint32_t pc : cells)   // (the land remembers: farmers weigh it before they sow there again)
                        if (pc < state_.raid_pressure.size()) state_.raid_pressure[pc] += 1.0f;
                    for (size_t g = 0; g < G.slots(); ++g) {
                        if (G.pop[g] <= 0 || std::find(cells.begin(), cells.end(), G.cell[g]) == cells.end()) continue;
                        const float st = G.stores[g] * 0.4f;
                        G.stores[g] -= st;
                        loot += st;
                        const float shelter = G.cell[g] < state_.cell_castle.size() && state_.cell_castle[G.cell[g]] ? 0.5f : 1.0f;   // (in the castle)
                        const float tk = std::min(G.pop[g] * take * shelter, std::max(0.0f, can_carry - taken));
                        const float kl = G.pop[g] * kill * shelter;
                        G.pop[g] = std::max(1.0f, G.pop[g] - tk - kl);
                        taken += tk;
                        killed += kl;
                        if (tk > most) {
                            most = tk;
                            teacher = uint32_t(g);
                        }
                    }
                    Polity& A = state_.polities[a];
                    const uint32_t home = A.capital_cell < cell_top_.size() ? cell_top_[A.capital_cell] : 0;
                    if (home && G.pop[home - 1] > 0 && teacher != UINT32_MAX) {
                        enslave_in(a, teacher, taken, uint32_t(state_.events.size()) + 1);   // slaves in the camps (the pillage, below)
                        teach(home - 1, teacher, 10.0f * taken / G.pop[home - 1]);
                    } else {
                        taken = 0;
                    }
                    Event e;
                    e.year = yr;
                    e.type = EV_PILLAGE;
                    e.culture = a;
                    e.culture2 = d;
                    e.cell = at;
                    e.amount = killed;
                    e.amount2 = taken;
                    e.spare = uint16_t(nearest_town(at));
                    const uint32_t ev = log_event(e, {{W3.declared, 1.0f}});
                    A.treasury += loot;
                    realm_shift(a, RF_TREASURY, loot, ev);
                    Polity& Dm = state_.polities[d];
                    Dm.legitimacy = std::max(0.0f, Dm.legitimacy - 0.02f);
                    add_legitimacy_cause(d, ev, 0.02f);
                    W3.dead += killed;
                    W3.score = std::min(1.0f, W3.score + 0.15f + std::min(0.25f, loot / (W3.men[0] + 1.0f)));
                    flee(at, 0.12f, a, ev, yr);   // the country empties before them
                }
            }
        }
    }
    War& W = state_.wars[wi];
    army_step(wi, 0, doing);
    army_step(wi, 1, W.cell[1] == state_.polities[W.side[1]].capital_cell ? AD_GARRISON : AD_FIELD);
    const Polity& A = state_.polities[W.side[0]];
    const Polity& D = state_.polities[W.side[1]];
    if (W.flags & WF_CAPITAL_TAKEN) war_ends(wi, A.army >= D.army || D.level <= A.level + 1 ? WR_CONQUERED : WR_TRIBUTE, yr, 0);
    else if (W.score <= -0.4f || W.men[0] < 30.0f) war_ends(wi, WR_FAILED, yr, 0);
    else if (W.score >= 0.6f || W.months > 7 || W.exhaustion[0] >= 1.0f || W.exhaustion[1] >= 1.0f) {
        // Home with the plunder; a realm that cannot stop them may pay to be left alone.
        const bool pays = W.score > 0.3f && D.army < 0.7f * A.army && rng.uniform() < 0.5;
        war_ends(wi, pays ? WR_TRIBUTE : WR_RAIDED, yr, 0);
    }
}

// People flee the war: a share of everyone in a cell leaves for the safest land next to it (their own realm's,
// away from the enemy, and the least crowded). Returns how many fled.
float Simulation::flee(uint32_t cell, float share, uint32_t enemy, uint32_t cause, int32_t yr) {
    const World& w = world_;
    if (cell >= w.n) return 0;
    const uint32_t home = state_.cell_owner[cell];
    uint32_t to = UINT32_MAX;
    float best = -1e30f;
    for (int k = 0; k < w.neighbour_count(cell); ++k) {
        const int32_t m = w.nbrs[6 * size_t(cell) + size_t(k)];
        if (m < 0 || state_.land[m] < 0.5f || state_.ice[m] >= 0.5f) continue;
        const uint32_t o = state_.cell_owner[m];
        if (enemy != UINT32_MAX && o == enemy + 1) continue;
        float score = (o == home ? 2.0f : 0.0f) - (size_t(m) < cell_people_.size() ? cell_people_[m] : 0.0f) / 20000.0f;
        for (const War& wr : state_.wars)   // (not toward an army)
            if (wr.ended == kAlive && (wr.cell[0] == uint32_t(m) || wr.cell[1] == uint32_t(m))) score -= 5.0f;
        if (score > best) {
            best = score;
            to = uint32_t(m);
        }
    }
    if (to == UINT32_MAX) return 0;
    Groups& G = state_.groups;
    float moved = 0, most = 0;
    uint32_t main_culture = 0;
    const size_t slots = G.slots();
    for (size_t g = 0; g < slots; ++g) {
        if (G.pop[g] <= 0 || G.cell[g] != cell) continue;
        const float go = G.pop[g] * share;
        if (go < 1.0f) continue;
        G.pop[g] -= go;
        float dev[kTraits];
        std::copy_n(&G.dev[g * kTraits], kTraits, dev);
        const uint32_t ng = new_group(to, G.culture[g], go, G.livelihood[g], G.known[g], G.language[g], dev, uint32_t(g));
        G.stress[ng] = std::min(1.0f, G.stress[g] + 0.2f);   // they arrive with nothing (the enslaved among them, free)
        moved += go;
        if (go > most) {
            most = go;
            main_culture = G.culture[g];
        }
    }
    if (moved >= 200.0f) {
        Event e;
        e.year = yr;
        e.type = EV_REFUGEES;
        e.culture = main_culture;
        e.culture2 = home ? home - 1 : UINT32_MAX;
        e.cell = cell;
        e.cell2 = to;
        e.amount = moved;
        log_event(e, {{cause, 1.0f}});
    }
    return moved;
}

// A share of the people of a cell go to another (far) cell, keeping who they are and what they know.
float Simulation::move_people(uint32_t from, uint32_t to, float share, int lv_only) {
    Groups& G = state_.groups;
    float moved = 0;
    const size_t slots = G.slots();
    for (size_t g = 0; g < slots; ++g) {
        if (G.pop[g] <= 0 || G.cell[g] != from || (lv_only >= 0 && G.livelihood[g] != lv_only)) continue;
        const float go = G.pop[g] * share;
        if (go < 1.0f) continue;
        G.pop[g] -= go;
        float dev[kTraits];
        std::copy_n(&G.dev[g * kTraits], kTraits, dev);
        const uint32_t ng = new_group(to, G.culture[g], go, G.livelihood[g], G.known[g], G.language[g], dev, uint32_t(g));
        G.bond[ng] = G.bond[g];   // (masters take their slaves with them)
        moved += go;
    }
    return moved;
}

// What the teachers know well, the learners pick up as far as their numbers allow (captives among their masters,
// a conquered city's craftsmen in the conqueror's capital).
void Simulation::teach(uint32_t learner, uint32_t teacher, float strength) {
    Groups& G = state_.groups;
    if (learner >= G.slots() || teacher >= G.slots() || learner == teacher || strength <= 0) return;
    if (G.tech.size() < G.slots() * kMaxCommonTech) return;
    const float s = std::min(1.0f, strength);
    uint8_t* dst = &G.tech[size_t(learner) * kMaxCommonTech];
    const uint8_t* src = &G.tech[size_t(teacher) * kMaxCommonTech];
    for (int k = 0; k < kMaxCommonTech; ++k) {
        const uint8_t v = uint8_t(float(src[k]) * s);
        if (v > dst[k]) dst[k] = v;
    }
}

}  // namespace sim8
