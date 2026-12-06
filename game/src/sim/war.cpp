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
    for (const Organization& o : state_.orgs)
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

void Simulation::declare_war(uint32_t a, uint32_t d, bool claim, std::vector<CauseLink> causes, int32_t yr) {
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
    Event e;
    e.year = yr;
    e.type = EV_WAR_DECLARED;
    e.culture = a;
    e.culture2 = d;
    e.cell = W.commander[0] ? W.commander[0] - 1 : 0;
    e.flags = W.aim;
    W.declared = log_event(e, causes);
    state_.wars.push_back(W);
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
    auto cost = [&](uint32_t a, uint32_t b, int k) -> float {   // as in territory_year
        float cst = 1.0f + std::fabs(float(std::max<int16_t>(w.elev[a], 0) - std::max<int16_t>(w.elev[b], 0))) / 800.0f +
                    float(w.rugg[b]) / 1500.0f;
        const uint8_t f = w.eflg[size_t(w.nedg[6 * a + k])];
        if (f & 4) cst = std::min(cst, 1.5f);
        if (f & 2) cst *= 0.35f;
        else if (f & 1) cst += 0.3f;
        return cst;
    };
    if (war_dist_.size() != w.n) war_dist_.assign(w.n, kInf);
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
            if (W.began < yr) {   // a new year's levies fill the ranks
                W.men[0] = std::max(W.men[0], 0.5f * A.army);
                W.men[1] = std::max(W.men[1], 0.5f * D.army);
                W.men[0] = std::min(W.men[0], 0.85f * A.army);
                W.men[1] = std::min(W.men[1], 0.85f * D.army);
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
        // Keeping an army in the field costs grain and silver; a long war wears both sides down.
        A.treasury -= 0.04f * W.men[0];
        D.treasury -= 0.02f * W.men[1];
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
            float budget = 3.0f;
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
        } else {
            // At the walls: starve them out, or storm them.
            W.siege++;
            W.men[0] *= 0.97f;   // sickness in the camp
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
        const bool swallow = D.level == 1 || (A.level >= D.level && A.pop >= 2.0f * D.pop);
        war_ends(wi, W.aim == WA_CONQUEST && swallow ? WR_CONQUERED : WR_TRIBUTE, yr, 0);
    }
    else if (W.score >= 0.6f) war_ends(wi, W.aim == WA_CONQUEST && (W.flags & WF_CAPITAL_TAKEN) ? WR_CONQUERED : WR_TRIBUTE, yr, 0);
    else if (W.score <= -0.5f) war_ends(wi, WR_FAILED, yr, 0);
    else if (W.exhaustion[0] >= 1.0f) war_ends(wi, W.score > 0.25f ? WR_TRIBUTE : W.score < -0.1f ? WR_FAILED : WR_EXHAUSTED, yr, 0);
    else if (W.exhaustion[1] >= 1.2f) war_ends(wi, W.score > -0.1f ? WR_TRIBUTE : WR_EXHAUSTED, yr, 0);
    else if (W.months >= 72) war_ends(wi, WR_EXHAUSTED, yr, 0);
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
    const bool river = w.upar[where] >= farm_.flood_catchment;
    const float ground = 1.0f + float(w.rugg[where]) / 1500.0f + (river && !assault ? 0.15f : 0.0f);
    const float walls = assault ? 1.8f + 1.0f * float(D.level - 1) + 3.0f * polity_mod(d, TE_DEFENCE) : 1.0f;
    const float sa = W.men[0] * W.morale[0] * ta * (1.0f + polity_mod(a, TE_WAR)) * float(dm::exp(0.25 * rng.normal()));
    const float sd = W.men[1] * W.morale[1] * td * (1.0f + polity_mod(d, TE_WAR)) * ground * walls *
                     float(dm::exp(0.25 * rng.normal()));
    const bool won = rng.uniform() < double(sa) * sa / (double(sa) * sa + double(sd) * sd + 1.0);
    const float ratio = won ? sa / std::max(sd, 1.0f) : sd / std::max(sa, 1.0f);
    const bool rout = ratio > 1.6f || rng.uniform() < 0.25;
    const float lose = rout ? 0.25f + 0.2f * float(rng.uniform()) : 0.1f + 0.1f * float(rng.uniform());
    const float win = (assault ? 0.08f : 0.03f) + 0.06f * float(rng.uniform());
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
    }
    // The sack: what the victor does with a taken city is the commander's choice.
    float sacked = 0;
    uint8_t sack = 0;
    if (assault && won) {
        const Figure* cf = ca ? &F[ca - 1] : nullptr;
        if (cf && cf->pers[P_COMPASSION] > 40) sack = 3;
        else if (cf && cf->pers[P_GREED] > 30 && rng.uniform() < 0.5) sack = 2;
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
        if (sack == 2 && taker && G.pop[taker - 1] > 0) G.pop[taker - 1] += sacked;   // carried off as slaves
        const float loot = std::max(D.treasury, 0.0f) * (sack == 3 ? 0.15f : 0.4f);
        D.treasury -= loot;
        A.treasury += loot;
        e.amount = sacked;
        e.flags |= uint16_t(sack << 2);
    }
    const uint32_t ev = log_event(e, {{W.declared, 1.0f}});
    A.army = std::max(0.0f, A.army - dead_a);
    D.army = std::max(0.0f, D.army - dead_d);
    realm_shift(a, RF_ARMY, -dead_a, ev);
    realm_shift(d, RF_ARMY, -dead_d, ev);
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
            succession(fp - 1, F[f].death_event);
        W.commander[0] = W.commander[0] == fallen ? war_commander(a) : W.commander[0];
        W.commander[1] = W.commander[1] == fallen ? war_commander(d) : W.commander[1];
    }
    if (W.men[0] < 50.0f) W.exhaustion[0] += 0.3f;   // no army left to fight with
    if (W.men[1] < 50.0f && !(W.flags & WF_CAPITAL_TAKEN)) W.exhaustion[1] += 0.3f;
    return won;
}

void Simulation::war_ends(uint32_t wi, uint8_t result, int32_t yr, uint32_t) {
    War& W = state_.wars[wi];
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
    e.flags = result == WR_FAILED ? 0 : result == WR_TRIBUTE ? 1 : result == WR_CONQUERED ? 2 : 3;
    std::vector<CauseLink> causes{{W.declared, 1.0f}};
    for (size_t k = state_.events.size(); k-- > 0 && causes.size() < 4;) {   // its last battle or siege
        const Event& x = state_.events[k];
        if (x.year < W.began) break;
        if ((x.type == EV_BATTLE || x.type == EV_SIEGE) && x.culture == a && x.culture2 == d) causes.push_back({uint32_t(k) + 1, 0.8f});
    }
    const uint32_t ev = log_event(e, causes);
    auto& F = state_.figures;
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
        if (result == WR_CONQUERED) {
            std::vector<uint32_t> land;
            for (uint32_t c = 0; c < state_.cell_owner.size(); ++c)
                if (state_.cell_owner[c] == d + 1) land.push_back(c);
            end_polity(d, a + 1, {{ev, 1.0f}});
            // The conqueror holds it, lightly, until its rule reaches it properly: the part that joins its own
            // land, never pieces beyond (those are left to whoever reaches them next year).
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
        } else {
            D.overlord = a + 1;
        }
    } else if (result == WR_FAILED) {
        A.legitimacy = std::max(0.0f, A.legitimacy - 0.1f);
        add_legitimacy_cause(a, ev, 0.1f);
        realm_shift(d, RF_LEGITIMACY, std::min(0.05f, 1.0f - D.legitimacy), ev);
        D.legitimacy = std::min(1.0f, D.legitimacy + 0.05f);
    } else {
        A.legitimacy = std::max(0.0f, A.legitimacy - 0.03f);
        add_legitimacy_cause(a, ev, 0.03f);
    }
}

}  // namespace sim8
