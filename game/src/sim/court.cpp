// Courts: figures and organizations in depth (design doc: "Figures", "Organizations",
// "Internal politics"; Phase 7 of the build plan).
//
// Every year:
//  - relationships fade, and motivations (frustration, fear) cool;
//  - organizations keep their officers, choose new leaders by their own rule (hereditary,
//    elected by the officers, appointed by the ruler), gain or lose members and wealth,
//    weigh their power in the polity, and split when their cohesion breaks;
//  - elites multiply in good times faster than offices do (Turchin's secular cycles), and
//    the disaffected surplus erodes loyalty;
//  - rulers, organization leaders and governors each pick one action by utility: fit with
//    personality x payoff in the situation x talent, plus seeded noise. Their deeds are
//    logged as actions, with the motivations behind them as causes;
//  - in troubled places, prophets arise and found sects that may be banned, go underground,
//    or become the established priesthood.
// All serial, seeded per entity and year.
#include "core/dmath.h"
#include <algorithm>
#include <cmath>

#include "core/rng.h"
#include "sim/simulation.h"

namespace sim8 {

const char* exceptional_name(uint8_t e) {
    static const char* k[] = {"", "prophet", "conqueror", "builder", "reformer"};
    return e < EX_COUNT ? k[e] : "";
}

const char* org_status_name(uint8_t s) {
    static const char* k[] = {"sanctioned", "tolerated", "banned", "underground"};
    return s < 4 ? k[s] : "?";
}

const char* org_rule_name(uint8_t r) {
    static const char* k[] = {"hereditary", "elected by its officers", "appointed by the ruler"};
    return r < 3 ? k[r] : "?";
}

namespace {

bool alive(const Figure& f) { return f.died == kAlive; }
int age(const Figure& f, int32_t yr) { return yr - f.born; }
float p01(int8_t v) { return (float(v) + 100.0f) / 200.0f; }   // personality -100..100 -> 0..1
float t01(uint8_t v) { return float(v) / 100.0f; }             // talent ~0..2.5

}  // namespace

// ------------------------------------------------------------------ relationships and motivations

float Simulation::opinion(uint32_t a, uint32_t b) const {
    const auto& R = state_.relations;
    auto it = std::lower_bound(R.begin(), R.end(), std::make_pair(a, b), [](const Relation& r, const std::pair<uint32_t, uint32_t>& k) {
        return r.from < k.first || (r.from == k.first && r.to < k.second);
    });
    return it != R.end() && it->from == a && it->to == b ? it->opinion : 0.0f;
}

void Simulation::relate(uint32_t a, uint32_t b, float delta, uint32_t cause) {
    if (a == b) return;
    auto& R = state_.relations;
    auto key = std::make_pair(a, b);
    auto cmp = [](const Relation& r, const std::pair<uint32_t, uint32_t>& k) {
        return r.from < k.first || (r.from == k.first && r.to < k.second);
    };
    auto it = std::lower_bound(R.begin(), R.end(), key, cmp);
    if (it != R.end() && it->from == a && it->to == b) {
        it->opinion = std::clamp(it->opinion + delta, -100.0f, 100.0f);
        if (cause && std::fabs(delta) >= 10.0f) it->cause = cause;
        return;
    }
    // A figure keeps a small list: when it is full, the weakest feeling makes room.
    auto lo = std::lower_bound(R.begin(), R.end(), std::make_pair(a, 0u), cmp);
    size_t count = 0, weakest = SIZE_MAX;
    for (auto j = lo; j != R.end() && j->from == a; ++j) {
        ++count;
        if (weakest == SIZE_MAX || std::fabs(j->opinion) < std::fabs(R[weakest].opinion)) weakest = size_t(j - R.begin());
    }
    if (count >= size_t(kMaxRelations)) {
        if (std::fabs(R[weakest].opinion) >= std::fabs(delta)) return;
        R.erase(R.begin() + ptrdiff_t(weakest));
        it = std::lower_bound(R.begin(), R.end(), key, cmp);
    }
    Relation r;
    r.from = a;
    r.to = b;
    r.opinion = std::clamp(delta, -100.0f, 100.0f);
    r.cause = std::fabs(delta) >= 10.0f ? cause : 0;
    R.insert(it, r);
}

void Simulation::frustrate(uint32_t f, float amount, uint32_t cause) {
    Figure& fg = state_.figures[f];
    fg.frustration = std::min(1.0f, fg.frustration + amount);
    if (cause) fg.frustration_ev = cause;
}

void Simulation::frighten(uint32_t f, float amount, uint32_t cause) {
    Figure& fg = state_.figures[f];
    fg.fear = std::min(1.0f, fg.fear + amount);
    if (cause) fg.fear_ev = cause;
}

// ------------------------------------------------------------------ organizations

void Simulation::index_members() {
    org_members_.assign(state_.orgs.size(), {});
    const auto& F = state_.figures;
    for (const uint32_t f : living_figures())
        if (alive(F[f]) && F[f].org && F[f].org - 1 < org_members_.size()) org_members_[F[f].org - 1].push_back(f);
}

uint32_t Simulation::add_officer(uint32_t o, uint8_t rank) {
    const Organization og = state_.orgs[o];
    const int32_t yr = int32_t(year());
    Rng rng(state_.seed, SYS_COURT, uint64_t(o) * 64 + (org_members_[o].size() & 63), uint64_t(yr - kStartYear));
    const uint8_t sex = og.kind == OK_PRIESTHOOD || og.kind == OK_SECT
                            ? (state_.culture_traits[size_t(og.culture) * kTraits + T_GENDER] > 0.3f && rng.uniform() < 0.4 ? 1 : 0)
                            : 0;
    const uint32_t f = new_figure(og.culture, og.polity, yr - 22 - int32_t(rng.below(28)), sex, 0, 0, 0);
    Figure& fg = state_.figures[f];
    fg.org = o + 1;
    fg.rank = rank;
    if (og.kind == OK_PRIESTHOOD || og.kind == OK_SECT) fg.pers[P_PIETY] = int8_t(std::max<int>(fg.pers[P_PIETY], 30));
    if (og.kind == OK_WARRIOR_BAND) fg.talent[TL_WAR] = uint8_t(std::min(255, fg.talent[TL_WAR] + 30));
    org_members_[o].push_back(f);
    return f;
}

// Officers, for bodies that choose their leaders from them: a few more for a bigger one.
void Simulation::fill_officers(uint32_t o) {
    auto& F = state_.figures;
    size_t officers = 0;
    for (uint32_t f : org_members_[o])
        if (alive(F[f]) && F[f].org == o + 1 && F[f].rank >= 1 && F[f].rank < 3) ++officers;
    const size_t want = state_.orgs[o].members > 2000 ? 4 : state_.orgs[o].members > 300 ? 3 : 2;
    while (officers < want) {
        add_officer(o, officers == 0 ? 2 : 1);
        ++officers;
    }
}

// A new leader by the organization's own rule; the passed-over remember it.
void Simulation::org_succession(uint32_t o, uint32_t cause) {
    auto& F = state_.figures;
    const int32_t yr = int32_t(year());
    Organization& og0 = state_.orgs[o];
    const uint32_t prev = og0.leader;
    Rng rng(state_.seed, SYS_COURT, uint64_t(o) * 64 + 61, uint64_t(yr - kStartYear));
    // A company follows its captain. At his death it holds together under one of his officers if it has an officer
    // and a chest to pay its men the three months they will wait (unpaid longer, they turn: mercenaries.cpp); a hired
    // company is being paid. Otherwise it scatters.
    if (og0.kind == OK_MERCENARIES)
        for (Company& c : state_.companies)
            if (c.org == o && !c.employer &&
                (og0.wealth < 0.25f * kMercPay * c.men ||
                 std::none_of(org_members_[o].begin(), org_members_[o].end(), [&](uint32_t f) {
                     return alive(F[f]) && F[f].org == o + 1 && f + 1 != prev && age(F[f], yr) >= 18 && F[f].role != FR_RULER;
                 }))) {
                const uint32_t top = c.cell < cell_top_.size() ? cell_top_[c.cell] : 0;
                if (top && state_.groups.pop[top - 1] > 0) state_.groups.pop[top - 1] += c.men;   // (they settle where they stand)
                c.men = 0;
                dissolve_org(o, cause);
                return;
            }
    std::vector<uint32_t> officers;
    for (uint32_t f : org_members_[o])
        if (alive(F[f]) && F[f].org == o + 1 && f + 1 != prev && age(F[f], yr) >= 18 && F[f].role != FR_RULER) officers.push_back(f);
    uint32_t chosen = UINT32_MAX;
    const uint8_t rule = og0.rule;
    if (rule == OR_HEREDITARY && prev) {   // the eldest son, if there is one
        for (uint32_t k : children_of(prev - 1))
            if (alive(F[k]) && F[k].sex == 0 && age(F[k], yr) >= 16 && F[k].role != FR_RULER) {
                chosen = k;
                break;
            }
        // No son: a noble line may simply end.
        if (chosen == UINT32_MAX && og0.kind == OK_NOBLE_HOUSE && rng.uniform() < 0.5) {
            dissolve_org(o, cause);
            return;
        }
    }
    if (chosen == UINT32_MAX && !officers.empty()) {
        float best = -1e9f;
        const Polity* po = og0.polity ? &state_.polities[og0.polity - 1] : nullptr;
        const uint32_t ruler = po && !(po->flags & PF_ENDED) ? po->ruler : 0;
        for (uint32_t k : officers) {
            const Figure& c = F[k];
            float s;
            if (rule == OR_APPOINTED && ruler) s = opinion(ruler - 1, k) + c.talent[TL_WAR] * 0.5f + c.pers[P_HONOUR] * 0.2f;
            else s = c.talent[TL_CHARISMA] + c.talent[TL_LEARNING] * 0.5f + c.pers[P_PIETY] * 0.3f + c.rank * 20.0f;
            s += 30.0f * float(rng.normal());
            if (s > best) { best = s; chosen = k; }
        }
    }
    if (chosen == UINT32_MAX) chosen = add_officer(o, 1);
    Organization& og = state_.orgs[o];
    og.leader = chosen + 1;
    Figure& lf = F[chosen];
    lf.org = o + 1;
    lf.rank = 3;
    if (og.kind == OK_WARRIOR_BAND) lf.role = FR_WAR_LEADER;
    else if (og.kind == OK_PRIESTHOOD) lf.role = FR_HIGH_PRIEST;
    if (og.rule == OR_HEREDITARY && og.kind != OK_ROYAL_HOUSE) {
        lf.house = og.kind == OK_NOBLE_HOUSE || og.kind == OK_HOUSEHOLD ? o + 1 : lf.house;
        give_family(chosen);
    }
    uint32_t ev = 0;
    // Logged for bodies that matter: powerful or large ones.
    if (og.kind != OK_ROYAL_HOUSE && og.kind != OK_HOUSEHOLD && (og.power >= 0.15f || og.members >= 1000)) {
        Event e;
        e.year = yr;
        e.type = EV_LEADER;
        e.culture2 = o;
        e.cell = chosen;
        e.cell2 = prev;
        e.flags = og.rule;
        e.cause = cause;
        ev = log_event(e);
    }
    // Ambitious officers passed over remember it.
    for (uint32_t k : officers)
        if (k != chosen && F[k].pers[P_AMBITION] > 20) {
            frustrate(k, 0.25f + 0.002f * F[k].pers[P_AMBITION], ev);
            relate(k, chosen, -25.0f, ev);
        }
}

uint32_t Simulation::found_org(uint8_t kind, uint32_t p1, uint32_t culture, uint32_t leader, uint32_t hq1, uint32_t parent1,
                               std::vector<CauseLink> causes) {
    const uint32_t id = uint32_t(state_.orgs.size());
    const int32_t yr = int32_t(year());
    Rng rng(state_.seed, SYS_COURT, uint64_t(id) * 64 + 62, 0);
    Organization o;
    o.polity = p1;
    o.culture = culture;
    o.leader = leader + 1;
    o.founder = leader + 1;
    o.parent = parent1;
    o.hq = hq1;
    o.founded = yr;
    o.kind = kind;
    const Figure& f = state_.figures[leader];
    const float* t = &state_.culture_traits[size_t(culture) * kTraits];
    auto ag = [&](double base) { return int8_t(std::clamp(base + 35.0 * rng.normal(), -100.0, 100.0)); };
    switch (kind) {
        case OK_NOBLE_HOUSE:
        case OK_HOUSEHOLD:
            o.name_a = f.name_a;
            o.name_b = f.name_b;
            o.rule = OR_HEREDITARY;
            o.status = OS_SANCTIONED;
            o.members = 20;
            o.agenda[AG_WEALTH] = ag(40);
            o.agenda[AG_INFLUENCE] = ag(50);
            o.agenda[AG_PIETY] = ag(100.0 * t[T_RELIGIOSITY] * 0.5);
            o.agenda[AG_INDEPENDENCE] = ag(kind == OK_HOUSEHOLD ? 40 : 10);
            break;
        case OK_SECT:
            o.name_a = f.name_a;
            o.name_b = C_PEOPLE;
            o.rule = OR_ELECTED;
            o.status = OS_TOLERATED;
            o.members = 150;
            o.cohesion = 0.95f;
            o.agenda[AG_WEALTH] = ag(-40);
            o.agenda[AG_INFLUENCE] = ag(30);
            o.agenda[AG_PIETY] = ag(85);
            o.agenda[AG_INDEPENDENCE] = ag(40);
            break;
        case OK_MERCHANTS:
            o.name_a = f.name_a;
            o.name_b = f.name_b;
            o.rule = OR_HEREDITARY;
            o.status = OS_SANCTIONED;
            o.members = 15;
            o.agenda[AG_WEALTH] = ag(80);
            o.agenda[AG_INFLUENCE] = ag(30);
            o.agenda[AG_PIETY] = ag(100.0 * t[T_RELIGIOSITY] * 0.3);
            o.agenda[AG_INDEPENDENCE] = ag(30);
            break;
        case OK_ABOLITIONISTS:   // named for its founder; it chooses its leaders, and lives by conscience, not wealth
            o.name_a = f.name_a;
            o.name_b = f.name_b;
            o.rule = OR_ELECTED;
            o.status = OS_TOLERATED;
            o.members = 50;
            o.power = 0.05f;
            o.agenda[AG_WEALTH] = ag(-60);
            o.agenda[AG_INFLUENCE] = ag(60);
            o.agenda[AG_PIETY] = ag(70);
            o.agenda[AG_INDEPENDENCE] = ag(20);
            break;
        case OK_TRIBE:   // named for its first chief, from whose line the chiefs come
            o.name_a = f.name_a;
            o.name_b = f.name_b;
            o.rule = OR_HEREDITARY;
            o.status = OS_TOLERATED;
            o.agenda[AG_INDEPENDENCE] = ag(60);
            o.agenda[AG_WEALTH] = ag(50);
            break;
        case OK_MERCENARIES:   // named for its first captain; it chooses the next from among its officers
            o.name_a = f.name_a;
            o.name_b = f.name_b;
            o.rule = OR_ELECTED;
            o.status = OS_TOLERATED;
            o.agenda[AG_WEALTH] = ag(90);
            o.agenda[AG_INDEPENDENCE] = ag(70);
            break;
        case OK_REBELS:
            o.name_a = f.name_a;
            o.name_b = C_SPEAR;
            o.rule = OR_APPOINTED;
            o.status = OS_UNDERGROUND;
            o.members = 300;
            o.agenda[AG_INDEPENDENCE] = ag(90);
            break;
        default:
            break;
    }
    state_.orgs.push_back(o);
    if (orgs_built_) living_orgs_.push_back(uint32_t(state_.orgs.size() - 1));
    org_members_.push_back({});
    Figure& lf = state_.figures[leader];
    lf.org = id + 1;
    lf.rank = 3;
    org_members_[id].push_back(leader);
    if (kind == OK_NOBLE_HOUSE || kind == OK_HOUSEHOLD) lf.house = id + 1;
    if (quiet_orgs_) return id;
    Event e;
    e.year = yr;
    e.type = EV_ORG_FOUNDED;
    e.culture = p1 ? p1 - 1 : 0;
    e.culture2 = id;
    e.cell = leader;
    e.cell2 = hq1;           // its seat (settlement + 1), if any
    e.flags = p1 ? 0 : 1;    // 1: under no realm
    log_event(e, causes);
    return id;
}

// The polity's ruling house changed: everyone else in its service now serves a new dynasty.
void Simulation::dynasty_changed(uint32_t p) {
    for (const uint32_t o_k : living_orgs())
        if (Organization& o = state_.orgs[o_k]; true)
        if (o.polity == p + 1 && o.ended == kAlive && o.kind != OK_ROYAL_HOUSE) o.dynasties = uint16_t(std::min(60000, o.dynasties + 1));
}

void Simulation::dissolve_org(uint32_t o, uint32_t cause) {
    Organization& og = state_.orgs[o];
    if (og.ended != kAlive) return;
    og.ended = int32_t(year());
    // Logged when an established body ends (not every short-lived house).
    if (!quiet_orgs_ && og.kind != OK_ROYAL_HOUSE && (og.ended - og.founded >= 40 || og.power >= 0.1f || og.kind == OK_PRIESTHOOD || og.kind == OK_SECT)) {
        Event e;
        e.year = og.ended;
        e.type = EV_ORG_DISSOLVED;
        e.culture2 = o;
        e.cause = cause;
        cause = log_event(e);
    }
    org_knowledge_lost(o, cause);   // what only they knew goes with them
    if (o >= org_members_.size()) org_members_.resize(state_.orgs.size());
    for (uint32_t f : org_members_[o])
        if (state_.figures[f].org == o + 1) {
            state_.figures[f].org = 0;
            state_.figures[f].rank = 0;
            if (state_.figures[f].role == FR_WAR_LEADER || state_.figures[f].role == FR_HIGH_PRIEST) state_.figures[f].role = FR_NONE;
        }
}

// A priesthood coming under a realm that already keeps priests of the same gods is folded into them.
bool Simulation::merge_priesthood(uint32_t o, uint32_t polity1, uint32_t cause) {
    const Organization& og = state_.orgs[o];
    if (og.kind != OK_PRIESTHOOD || !polity1) return false;
    for (uint32_t x = 0; x < state_.orgs.size(); ++x) {
        Organization& h = state_.orgs[x];
        if (x == o || h.ended != kAlive || h.polity != polity1 || h.kind != OK_PRIESTHOOD || h.religion != og.religion) continue;
        h.wealth += og.wealth;
        h.dynasties = std::max(h.dynasties, og.dynasties);
        merge_org_knowledge(o, x);
        std::fill_n(&state_.org_tech[size_t(o) * kMaxSpecialTech], kMaxSpecialTech, uint8_t(0));   // carried over, not lost
        dissolve_org(o, cause);
        return true;
    }
    return false;
}

// ------------------------------------------------------------------ the yearly round

void Simulation::court_year(int32_t yr) {
    {   // (drop the ended from the living organizations)
        living_orgs();
        size_t out = 0;
        for (const uint32_t o : living_orgs_)
            if (state_.orgs[o].ended == kAlive) living_orgs_[out++] = o;
        living_orgs_.resize(out);
    }
    auto& F = state_.figures;
    index_members();
    // Feelings fade; the dead are forgotten.
    {
        auto& R = state_.relations;
        size_t out = 0;
        for (size_t i = 0; i < R.size(); ++i) {
            Relation r = R[i];
            // Close kin keep a settled fondness: warmth fades toward it, not to nothing.
            const Figure& a = F[r.from];
            const bool kin = a.spouse == r.to + 1 || a.father == r.to + 1 || a.mother == r.to + 1 ||
                             F[r.to].father == r.from + 1 || F[r.to].mother == r.from + 1;
            const float floor = kin && r.opinion > 0 ? std::min(r.opinion, 20.0f) : 0.0f;
            r.opinion = floor + (r.opinion - floor) * 0.97f;
            if (std::fabs(r.opinion) < 2.0f || !alive(F[r.from]) || !alive(F[r.to])) continue;
            R[out++] = r;
        }
        R.resize(out);
    }
    for (const uint32_t k : living_figures())
        if (Figure& f = F[k]; alive(f) && (f.frustration > 0 || f.fear > 0)) {
            f.frustration *= 0.93f;
            f.fear *= 0.88f;
            if (f.frustration < 0.02f) { f.frustration = 0; f.frustration_ev = 0; }
            if (f.fear < 0.02f) { f.fear = 0; f.fear_ev = 0; }
        }
    orgs_year(yr);
    if ((yr - kStartYear) % 10 == 0) {   // families with no one left alive are gone
        std::vector<uint8_t> living(state_.orgs.size(), 0);
        for (const uint32_t k : living_figures())
            if (const Figure& f = F[k]; alive(f) && f.house && f.house - 1 < living.size()) living[f.house - 1] = 1;
        for (uint32_t o = 0; o < state_.orgs.size(); ++o) {
            Organization& og = state_.orgs[o];
            if (og.ended == kAlive && (og.kind == OK_ROYAL_HOUSE || og.kind == OK_NOBLE_HOUSE) && !living[o]) {
                if (og.kind == OK_ROYAL_HOUSE && og.polity && !(state_.polities[og.polity - 1].flags & PF_ENDED) &&
                    state_.polities[og.polity - 1].house == o + 1)
                    continue;   // still the ruling house (its ruler's line is followed)
                if (og.kind == OK_NOBLE_HOUSE) dissolve_org(o, 0);
                else og.ended = yr;
            }
        }
    }
    for (uint32_t p = 0; p < state_.polities.size(); ++p) {
        if ((state_.polities[p].flags & PF_ENDED) || state_.polities[p].founded == yr) continue;
        elites_year(p, yr);
        court_feelings(p);
        ruler_decides(p, yr);
    }
    for (uint32_t o = 0; o < state_.orgs.size(); ++o) org_decides(o, yr);
    if ((yr - kStartYear) % 10 == 0) prophets_year(yr);
}

// What an organization lives on, and the armed men it keeps (design doc: "Organizations: means and men"). Every share of
// food it gets is taken from someone who had it: the crown's court pay, a province's dues, the faithful's tithes
// (economy_year), trade (trade.cpp), contracts (mercenaries.cpp). Retainers cost what a warrior costs the crown, a
// person-year of food each, and are kept as far as the income runs.
void Simulation::org_means(uint32_t o, const CourtCount& k, int32_t yr) {
    (void)yr;
    Organization& g = state_.orgs[o];
    const uint32_t p = g.polity - 1;
    Polity& po = state_.polities[p];
    const float pay = p < court_pay_.size() ? court_pay_[p] : 0.0f;
    // The court's pay goes to those who hold its offices: the great houses, the scribes, and the officials and favourites
    // of no house (as many as the realm has offices).
    const float offices = 20.0f * po.level * (1.0f + po.cells / 10.0f);
    const float noble_each = k.nobles ? po.elites / float(k.nobles) : 0.0f;
    const float seats = float(k.nobles) * noble_each + k.scribes + offices;
    float in = g.earned;   // (temple lands, tithes, trade, a governor's skim: paid in through the year)
    float keep = 0;        // the share of its income it spends on armed men
    switch (g.kind) {
        case OK_WARRIOR_BAND: {
            // The captains of the crown's paid host: each band commands its share of the standing troops (the royal guard
            // the rest), and its officers draw the captains' share of their pay.
            const float standing = std::max(0.0f, po.army - (p < levies_.size() ? levies_[p] : 0.0f));
            g.men = standing / float(k.bands + 1);
            g.members = g.men;
            const float cut = std::min(float(pol_.captains_cut) * g.men, std::max(po.treasury, 0.0f));
            po.treasury -= cut;
            in += cut;
            break;
        }
        case OK_PRIESTHOOD:
            keep = float(pol_.temple_guard);   // (tithes and temple lands: economy_year)
            break;
        case OK_NOBLE_HOUSE:
        case OK_SCRIBES: {
            const float m = g.kind == OK_NOBLE_HOUSE ? noble_each : g.members;
            if (g.kind == OK_NOBLE_HOUSE) g.members = noble_each;
            else g.members = 20.0f + po.pop * 0.0004f;
            in += seats > 0 ? pay * m / seats : 0.0f;
            keep = g.kind == OK_NOBLE_HOUSE ? float(pol_.retinue_share) : 0.0f;
            break;
        }
        case OK_HOUSEHOLD: {
            // A governor's own: an appointed man's salary is his to spend (a lord for service or by birth raises his levy
            // with what he keeps, and lays the rest by: Province::levy, purse).
            for (const Province& pr : state_.provinces)
                if (pr.polity == p + 1 && pr.holder == g.leader && pr.tenure == TEN_APPOINTED) in += 0.9f * pr.kept;
            keep = float(pol_.retinue_share);
            g.members = 10.0f + g.men;
            break;
        }
        case OK_SECT:
            if (g.status != OS_BANNED) g.members *= 1.0f + 0.04f * (g.status == OS_UNDERGROUND ? 0.5f : 1.0f);
            g.members = std::min(g.members, po.pop * 0.3f);
            in += float(pol_.alms) * g.members;   // (its followers' gifts)
            keep = float(pol_.sect_guard);
            break;
        case OK_MERCHANTS:
            keep = float(pol_.caravan_guard);   // (trade.cpp pays it in)
            break;
        default:
            break;
    }
    g.wealth += in - g.earned;   // (what was paid in through the year is in its chest already)
    if (g.kind == OK_PRIESTHOOD) {
        // Its clergy are as many as its income keeps, and their keep is spent first.
        g.members = std::max(0.0f, g.members + 0.2f * (in / kClericKeep - g.members));
        g.wealth -= std::min(g.members * kClericKeep, std::max(g.wealth, 0.0f));
    }
    g.income = in;
    g.earned = 0;
    if (g.kind != OK_WARRIOR_BAND) {
        // Retainers: as many as its share of income pays for, if its chest holds; they leave when it cannot.
        g.men = std::max(0.0f, g.men + 0.3f * (keep * in - g.men));
        g.wealth -= g.men;
        if (g.wealth < 0) {
            g.men = std::max(0.0f, g.men + g.wealth);
            g.wealth = 0;
        }
    }
    g.wealth *= 0.92f;
}

void Simulation::orgs_year(int32_t yr) {
    auto& F = state_.figures;
    // Who shares in each realm's court and command this year (org_means).
    std::vector<CourtCount> cnt(state_.polities.size());
    for (const uint32_t o : living_orgs()) {
        const Organization& g = state_.orgs[o];
        if (g.ended != kAlive || !g.polity || g.polity > cnt.size()) continue;
        CourtCount& k = cnt[g.polity - 1];
        if (g.kind == OK_WARRIOR_BAND) ++k.bands;
        else if (g.kind == OK_NOBLE_HOUSE) ++k.nobles;
        else if (g.kind == OK_SCRIBES) k.scribes += g.members;
    }
    for (uint32_t o = 0; o < state_.orgs.size(); ++o) {
        if (state_.orgs[o].ended != kAlive) continue;
        Organization& og0 = state_.orgs[o];
        if (og0.kind == OK_MERCENARIES || og0.kind == OK_TRIBE || og0.kind == OK_ABOLITIONISTS) {
            og0.income = og0.earned;
            og0.earned = 0;   // (abolition societies: slavery.cpp)   // (companies and tribes keep their own counsel: mercenaries.cpp, tribes.cpp) - they only choose leaders here
            if (!og0.leader || !alive(F[og0.leader - 1]) || F[og0.leader - 1].org != o + 1) org_succession(o, og0.leader ? F[og0.leader - 1].death_event : 0);
            if (state_.orgs[o].kind == OK_MERCENARIES && state_.orgs[o].ended == kAlive) fill_officers(o);   // (its captains)
            continue;
        }
        // Free organizations look for a patron: whoever holds their seat now.
        if (og0.kind != OK_ROYAL_HOUSE && (!og0.polity || (state_.polities[og0.polity - 1].flags & PF_ENDED))) {
            uint32_t holder = 0;
            if (og0.hq && og0.hq - 1 < state_.settlements.size()) {
                const uint32_t c = state_.settlements[og0.hq - 1].cell;
                if (c < state_.cell_owner.size()) holder = state_.cell_owner[c];
            }
            if (holder && merge_priesthood(o, holder, og0.polity ? state_.polities[og0.polity - 1].cause : 0)) continue;
            if (holder && (og0.kind == OK_PRIESTHOOD || og0.kind == OK_NOBLE_HOUSE || og0.kind == OK_SECT || og0.kind == OK_SCRIBES)) {
                const uint32_t old = og0.polity;
                og0.polity = holder;
                og0.loyalty = 0.45f;
                og0.dynasties = uint16_t(std::min(60000, og0.dynasties + 1));
                Event e;
                e.year = yr;
                e.type = EV_SERVES_CONQUEROR;
                e.culture2 = o;
                e.culture = holder - 1;
                e.cell = og0.leader ? og0.leader - 1 : 0;
                e.cause = old ? state_.polities[old - 1].cause : 0;
                log_event(e);
            } else if (yr - og0.founded > 5 && (og0.kind == OK_WARRIOR_BAND || og0.kind == OK_HOUSEHOLD ||
                                                Rng(state_.seed, SYS_COURT, uint64_t(o) * 64 + 60, uint64_t(yr - kStartYear)).uniform() < 0.03)) {
                dissolve_org(o, 0);
                continue;
            }
        }
        Organization& og = state_.orgs[o];
        if (og.kind == OK_ROYAL_HOUSE) continue;   // the ruling family follows the ruler
        const bool served = og.polity && !(state_.polities[og.polity - 1].flags & PF_ENDED);
        // A governor's household ends with him.
        if (og.kind == OK_HOUSEHOLD && (!og.leader || !alive(F[og.leader - 1]) || F[og.leader - 1].role != FR_GOVERNOR)) {
            state_.orgs[o].ended = yr;
            for (uint32_t f : org_members_[o])
                if (F[f].org == o + 1) F[f].org = 0;
            continue;
        }
        // Leader and officers.
        if (!og.leader || !alive(F[og.leader - 1]) || F[og.leader - 1].org != o + 1) org_succession(o, og.leader ? F[og.leader - 1].death_event : 0);
        // Officers, for bodies that choose their leaders from them (houses pass it down the family).
        if (state_.orgs[o].rule != OR_HEREDITARY) fill_officers(o);
        Organization& g = state_.orgs[o];
        if (!served) {   // (no court to pay it: it lives on its chest, and its men drift off)
            g.income = g.earned;
            g.earned = 0;
            g.men = std::min(0.8f * g.men, std::max(g.wealth, 0.0f));
            g.wealth = 0.95f * (g.wealth - g.men);
            continue;
        }
        const uint32_t p = g.polity - 1;
        const Polity& po = state_.polities[p];
        const float cohesion_dyn = po.house ? dm::exp(-float(yr - state_.orgs[po.house - 1].founded) / 180.0f) : 0.5f;
        const float offices = 20.0f * po.level * (1.0f + po.cells / 10.0f);
        const float disaffected = std::max(0.0f, po.elites / std::max(offices, 1.0f) - 1.0f);
        // Members, means and men (org_means).
        org_means(o, cnt[p], yr);
        // Loyalty to the ruler: legitimacy, a young dynasty's pull, pay; too many elites sour it.
        float loyal_target = 0.25f + 0.45f * po.legitimacy + 0.15f * cohesion_dyn;
        if (g.kind == OK_WARRIOR_BAND) loyal_target += po.treasury > 0 ? 0.05f : -0.2f;
        if (g.kind == OK_PRIESTHOOD && po.ruler) loyal_target += 0.002f * F[po.ruler - 1].pers[P_PIETY];
        if (g.kind == OK_NOBLE_HOUSE || g.kind == OK_WARRIOR_BAND) loyal_target -= 0.25f * std::min(disaffected, 1.5f);
        if (g.status >= OS_BANNED) loyal_target = 0.0f;
        if (g.leader && po.ruler) loyal_target += 0.002f * opinion(g.leader - 1, po.ruler - 1);
        g.loyalty += 0.08f * (loyal_target - g.loyalty);
        g.loyalty = std::clamp(g.loyalty, 0.0f, 1.0f);
        if (g.loyalty > 0.55f) g.grievance = 0;   // forgiven
        // Cohesion: frustrated officers and too many claimants pull it apart.
        float frustrated = 0;
        for (uint32_t f : org_members_[o])
            if (alive(F[f]) && F[f].org == o + 1 && F[f].rank < 3) frustrated += F[f].frustration;
        const float target = 0.85f - 0.3f * std::min(1.0f, frustrated) - 0.15f * std::min(disaffected, 1.0f);
        g.cohesion += 0.08f * (target - g.cohesion);
    }
    // Power: each one's weight in the polity, against the crown's.
    std::vector<float> total(state_.polities.size(), 0.0f);
    auto weight = [&](const Organization& g) {
        // (armed men count for more than numbers)
        float w = std::sqrt(std::max(g.members, 0.0f) + 2.0f * std::max(g.men, 0.0f)) * (1.0f + g.wealth / 1000.0f);
        if (g.status >= OS_BANNED) w *= 0.3f;
        return w;
    };
    for (const uint32_t g_k : living_orgs())
        if (const Organization& g = state_.orgs[g_k]; true)
        if (g.ended == kAlive && g.polity && g.kind != OK_ROYAL_HOUSE) total[g.polity - 1] += weight(g);
    for (const uint32_t g_k : living_orgs())
        if (Organization& g = state_.orgs[g_k]; true) {
        if (g.ended != kAlive || !g.polity || g.kind == OK_ROYAL_HOUSE) continue;
        const Polity& po = state_.polities[g.polity - 1];
        const float crown = std::sqrt(std::max(po.pop, 1.0f) * 0.01f) * (0.5f + po.legitimacy) * 3.0f;
        const float target = weight(g) / (total[g.polity - 1] + crown);
        g.power += 0.1f * (target - g.power);
        g.power = std::clamp(g.power, 0.01f, 0.95f);
    }
}

void Simulation::elites_year(uint32_t p, int32_t yr) {
    Polity& po = state_.polities[p];
    const float income = p < income_.size() ? income_[p] : 0.0f;
    const float offices = 20.0f * po.level * (1.0f + po.cells / 10.0f);
    if (po.level < 2) {
        po.elites = std::max(po.elites, 0.5f * offices);
        return;
    }
    if (po.elites < 1) po.elites = offices;
    // Prosperity breeds more people of rank than there are offices and estates.
    // People of rank live off the land: their upkeep grows with their numbers per office, so prosperity
    // wears away as they multiply (and they multiply in good times), until hard times thin them.
    po.treasury -= 0.12f * income * (po.elites / std::max(offices, 1.0f));
    if (po.treasury > income && po.legitimacy > 0.3f) po.elites *= 1.008f;
    else po.elites *= 0.985f;
    po.elites = std::min(po.elites, 3.0f * offices);
    // Noble houses crystallize out of the elite of a kingdom.
    int nobles = 0;
    for (const uint32_t o_k : living_orgs())
        if (const Organization& o = state_.orgs[o_k]; true)
        if (o.polity == p + 1 && o.ended == kAlive && o.kind == OK_NOBLE_HOUSE) ++nobles;
    const int target = po.level >= 3 ? 4 + int(po.cells / 25) : 2;
    if (nobles < target) {
        Rng rng(state_.seed, SYS_COURT, uint64_t(p) * 64 + 1, uint64_t(yr - kStartYear));
        if (rng.uniform() < 0.08) {
            // A seat: a town it holds, not the capital if it can help it.
            uint32_t seat = po.capital;
            float best = -1;
            for (uint32_t s = 0; s < state_.settlements.size(); ++s) {
                const Settlement& st = state_.settlements[s];
                if (!st.alive || state_.cell_owner[st.cell] != p + 1) continue;
                const float score = st.pop * float(0.5 + rng.uniform()) * (s == po.capital ? 0.3f : 1.0f);
                if (score > best) { best = score; seat = s; }
            }
            const uint32_t lead = new_figure(po.culture, p + 1, yr - 30 - int32_t(rng.below(20)), 0, 0, 0, 0);
            const uint32_t o = found_org(OK_NOBLE_HOUSE, p + 1, po.culture, lead, seat + 1, 0, {{po.cause, 0.3f}});
            give_family(lead);
            for (uint32_t ch : children_of(lead)) state_.figures[ch].house = o + 1;
        }
    }
}

// Feelings at court drift with loyalty, honour and grievance (and the ruler's with their service).
void Simulation::court_feelings(uint32_t p) {
    auto& F = state_.figures;
    const Polity& po = state_.polities[p];
    if (!po.ruler || !alive(F[po.ruler - 1])) return;
    const uint32_t r = po.ruler - 1;
    for (const uint32_t o : living_orgs()) {
        const Organization& og = state_.orgs[o];
        if (og.polity != p + 1 || og.ended != kAlive || og.kind == OK_ROYAL_HOUSE || !og.leader) continue;
        const uint32_t l = og.leader - 1;
        if (!alive(F[l]) || l == r) continue;
        const float d = 4.0f * (og.loyalty - 0.5f) + 0.02f * F[l].pers[P_HONOUR] - 4.0f * F[l].frustration;
        relate(l, r, d, og.grievance);
        relate(r, l, 3.0f * (og.loyalty - 0.5f) - 0.02f * F[l].pers[P_AMBITION], 0);
    }
}

// The ruler's yearly choice (utility AI).
void Simulation::ruler_decides(uint32_t p, int32_t yr) {
    auto& F = state_.figures;
    Polity& po = state_.polities[p];
    if (!po.ruler || !alive(F[po.ruler - 1])) return;
    const uint32_t r = po.ruler - 1;
    const Figure ru = F[r];   // a copy: the figure table may grow below
    if (age(ru, yr) < 16) return;   // a child reigns; the court decides nothing for them
    Rng rng(state_.seed, SYS_COURT, uint64_t(p) * 64 + 2, uint64_t(yr - kStartYear));
    const float income = p < income_.size() ? income_[p] : 0.0f;
    auto noise = [&] { return float(0.25 * rng.normal()); };
    // A ruler takes a notable step in some years, not every year (diligent ones more often).
    if (rng.uniform() > 0.12 + 0.12 * p01(ru.pers[P_DILIGENCE])) return;
    enum { A_NOTHING, A_MONUMENT, A_REFORM, A_TAX_UP, A_TAX_DOWN, A_EXECUTE, A_DISMISS, A_BAN, A_PATRON, A_COUNT };
    float score[A_COUNT] = {};
    score[A_NOTHING] = 0.6f + noise();
    // Monuments: diligence, a gift for rule, full stores, and a need for legitimacy.
    if (po.level >= 2 && po.treasury > 4.5f * income && income > 0)
        score[A_MONUMENT] = (0.4f + p01(ru.pers[P_DILIGENCE])) * (0.5f + t01(ru.talent[TL_ADMIN])) * (1.3f - po.legitimacy) /
                                (1.0f + 1.5f * ru.monuments) + noise();
    // Administrative reform: talent above all.
    if (po.level >= 2 && po.admin < 1.0f && po.treasury > 0.5f * income)
        score[A_REFORM] = (t01(ru.talent[TL_ADMIN]) - 0.3f) * (0.5f + p01(ru.pers[P_DILIGENCE])) * (1.0f - po.admin) * 1.4f + noise();
    // Taxes: greed and empty stores up; compassion and a hungry land down.
    if (po.tax < 1.6f && (po.treasury < 0 || (po.treasury < 0.3f * income && ru.pers[P_GREED] > 30)))
        score[A_TAX_UP] = (0.3f + p01(ru.pers[P_GREED])) * 0.9f + noise();
    if (po.tax > 1.05f) score[A_TAX_DOWN] = (0.2f + p01(ru.pers[P_COMPASSION])) * (po.legitimacy < 0.4f ? 1.4f : 0.8f) + noise();
    // A rival at court: the most dangerous figure who hates the ruler.
    uint32_t rival = UINT32_MAX, rival_org = UINT32_MAX;
    float threat = 0;
    for (const uint32_t o : living_orgs()) {
        const Organization& og = state_.orgs[o];
        if (og.polity != p + 1 || og.ended != kAlive || og.kind == OK_ROYAL_HOUSE || !og.leader) continue;
        const uint32_t l = og.leader - 1;
        if (!alive(F[l]) || F[l].role == FR_RULER) continue;
        const float hate = std::max(0.0f, -opinion(l, r)) / 100.0f + F[l].frustration * 0.5f;
        const float th = og.power * (0.3f + p01(F[l].pers[P_AMBITION])) * hate * (1.0f - og.loyalty + 0.2f);
        if (th > threat) { threat = th; rival = l; rival_org = o; }
    }
    if (rival != UINT32_MAX) {
        // Execution: cunning and callous rulers who feel threatened (and fear the rival's power less than the threat).
        score[A_EXECUTE] = threat * 3.0f * (0.4f + p01(ru.pers[P_CUNNING]) + 0.6f * (1.0f - p01(ru.pers[P_COMPASSION]))) *
                               (0.6f + 0.4f * (1.0f - p01(ru.pers[P_HONOUR]))) + noise();
        if (state_.orgs[rival_org].kind == OK_WARRIOR_BAND || state_.orgs[rival_org].kind == OK_NOBLE_HOUSE)
            score[A_DISMISS] = threat * 2.5f * (0.5f + p01(ru.pers[P_BOLDNESS])) + noise();
        score[A_PATRON] = threat * 2.0f * (0.4f + t01(ru.talent[TL_CHARISMA])) * (po.treasury > income ? 1.0f : 0.3f) + noise();
    }
    // A sect that troubles the priests: pious rulers (or ones the priests lean on) ban it.
    uint32_t sect = UINT32_MAX;
    for (const uint32_t o : living_orgs()) {
        const Organization& og = state_.orgs[o];
        if (og.polity == p + 1 && og.ended == kAlive && og.kind == OK_SECT && og.status == OS_TOLERATED && og.power > 0.08f) {
            sect = o;
            break;
        }
    }
    if (sect != UINT32_MAX) {
        float priests = 0;
        for (const uint32_t og_k : living_orgs())
            if (const Organization& og = state_.orgs[og_k]; true)
            if (og.polity == p + 1 && og.ended == kAlive && og.kind == OK_PRIESTHOOD) priests = og.power * og.loyalty;
        score[A_BAN] = (0.3f + p01(ru.pers[P_PIETY]) * 0.6f + priests * 2.0f) * (0.4f + state_.orgs[sect].power * 3.0f) *
                           (1.2f - p01(ru.pers[P_COMPASSION]) * 0.5f) + noise();
    }
    int best = A_NOTHING;
    for (int a = 1; a < A_COUNT; ++a)
        if (score[a] > score[best]) best = a;
    if (best == A_NOTHING) return;
    Event e;
    e.year = yr;
    e.culture2 = p;
    e.cell = r;
    switch (best) {
        case A_MONUMENT: {
            const float cost = 2.5f * income;
            po.treasury -= cost;
            po.legitimacy = std::min(1.0f, po.legitimacy + 0.06f);
            e.type = EV_MONUMENT;
            e.cell2 = po.capital;
            e.amount = cost;
            {
                const uint32_t ev = log_event(e);
                realm_shift(p, RF_TREASURY, -cost, ev);
                realm_shift(p, RF_LEGITIMACY, 0.06f, ev);
            }
            F[r].monuments = uint8_t(std::min(255, F[r].monuments + 1));
            if (F[r].monuments >= 2 && ru.talent[TL_ADMIN] >= 90 && !F[r].exceptional) F[r].exceptional = EX_BUILDER;
            break;
        }
        case A_REFORM: {
            const float admin0 = po.admin;
            po.treasury -= 0.5f * income;
            po.admin = std::min(1.0f, po.admin + 0.15f + 0.1f * t01(ru.talent[TL_ADMIN]));
            e.type = EV_REFORM;
            const uint32_t ev = log_event(e);
            realm_shift(p, RF_TREASURY, -0.5f * income, ev);
            realm_shift(p, RF_ADMIN, po.admin - admin0, ev);
            if (ru.talent[TL_ADMIN] >= 140 && !F[r].exceptional) F[r].exceptional = EX_REFORMER;
            break;
        }
        case A_TAX_UP:
        case A_TAX_DOWN: {
            const bool up = best == A_TAX_UP;
            const float tax0 = po.tax;
            po.tax = std::clamp(po.tax + (up ? 0.15f : -0.15f), 1.0f, 1.6f);
            e.type = EV_TAXES;
            e.flags = up ? 0 : 1;
            const uint32_t ev = log_event(e);
            realm_shift(p, RF_TAX, po.tax - tax0, ev);
            if (!up) realm_shift(p, RF_LEGITIMACY, std::min(0.03f, 1.0f - po.legitimacy), ev);
            po.legitimacy = std::clamp(po.legitimacy + (up ? -0.03f : 0.03f), 0.0f, 1.0f);
            if (up) add_legitimacy_cause(p, ev, 0.03f);
            break;
        }
        case A_EXECUTE: {
            e.type = EV_EXECUTION;
            e.cell2 = rival;
            std::vector<CauseLink> causes;
            for (const Relation& rel : state_.relations)
                if (rel.from == rival && rel.to == r && rel.cause) causes.push_back({rel.cause, 0.5f});
            if (F[rival].frustration_ev) causes.push_back({F[rival].frustration_ev, 0.3f});
            const uint32_t ev = log_event(e, causes);
            figure_dies(rival, 2, ev);
            F[r].executions = uint8_t(std::min(255, F[r].executions + 1));
            // Kin hate the ruler for it; the court fears them.
            const Figure& v = F[rival];
            std::vector<uint32_t> kin = children_of(rival);
            if (v.spouse) kin.push_back(v.spouse - 1);
            for (uint32_t k : kin)
                if (alive(F[k])) relate(k, r, -80.0f, ev);
            for (const uint32_t og_k : living_orgs())
                if (const Organization& og = state_.orgs[og_k]; true)
                if (og.polity == p + 1 && og.ended == kAlive && og.leader && og.leader - 1 != rival && alive(F[og.leader - 1]))
                    frighten(og.leader - 1, 0.3f, ev);
            Organization& rog = state_.orgs[rival_org];
            rog.loyalty = std::max(0.0f, rog.loyalty - 0.25f);
            rog.grievance = ev;
            rog.cohesion = std::max(0.0f, rog.cohesion - 0.2f);
            break;
        }
        case A_DISMISS: {
            e.type = EV_DISMISSAL;
            e.cell2 = rival;
            e.culture = rival_org + 1;
            const uint32_t ev = log_event(e);
            frustrate(rival, 0.5f, ev);
            relate(rival, r, -60.0f, ev);
            F[rival].rank = 1;   // stays on, nursing it, unless the organization chooses otherwise
            if (F[rival].role == FR_WAR_LEADER) F[rival].role = FR_NONE;
            Organization& og = state_.orgs[rival_org];
            if (og.rule == OR_APPOINTED || og.kind == OK_WARRIOR_BAND) {
                og.leader = 0;
                org_succession(rival_org, ev);
            }
            state_.orgs[rival_org].loyalty = std::max(0.0f, state_.orgs[rival_org].loyalty - 0.1f);
            break;
        }
        case A_PATRON: {
            po.treasury -= 0.4f * income;
            Organization& og = state_.orgs[rival_org];
            og.loyalty = std::min(1.0f, og.loyalty + 0.2f);
            og.wealth += 0.4f * income;
            relate(rival, r, 25.0f, 0);
            break;
        }
        case A_BAN: {
            Organization& sg = state_.orgs[sect];
            const bool under = rng.uniform() < 0.6;
            sg.status = under ? OS_UNDERGROUND : OS_BANNED;
            sg.loyalty = 0;
            e.type = EV_BANNED;
            e.culture = p;
            e.culture2 = sect;
            e.flags = under ? 1 : 0;
            const uint32_t ev = log_event(e);
            sg.grievance = ev;
            if (sg.leader) relate(sg.leader - 1, r, -80.0f, ev);
            sg.members *= 0.6f;
            break;
        }
        default: break;
    }
}

// Organization leaders' yearly choice: coups, schisms, a sect's bid to become the established priesthood.
void Simulation::org_decides(uint32_t o, int32_t yr) {
    auto& F = state_.figures;
    if (state_.orgs[o].ended != kAlive || state_.orgs[o].kind == OK_ROYAL_HOUSE || !state_.orgs[o].leader) return;
    const Organization og = state_.orgs[o];   // a copy: tables may grow below
    if (!og.polity || (state_.polities[og.polity - 1].flags & PF_ENDED)) return;
    const uint32_t p = og.polity - 1;
    const uint32_t l = og.leader - 1;
    if (!alive(F[l]) || F[l].role == FR_RULER) return;
    const Figure lead = F[l];
    Rng rng(state_.seed, SYS_COURT, uint64_t(o) * 64 + 3, uint64_t(yr - kStartYear));
    const Polity po = state_.polities[p];
    if (!po.ruler) return;
    const uint32_t r = po.ruler - 1;
    const float offices = 20.0f * po.level * (1.0f + po.cells / 10.0f);
    const float disaffected = std::max(0.0f, po.elites / std::max(offices, 1.0f) - 1.0f);

    // A coup: strong, disloyal, ambitious, and the ruler weak.
    if (og.kind != OK_SECT || og.status == OS_UNDERGROUND) {
        const double chance = pol_.coup_rate * og.power * (1.0 - og.loyalty) * (1.0 - og.loyalty) * (1.0 - po.legitimacy) *
                              std::clamp(1.0 + lead.pers[P_AMBITION] / 100.0, 0.2, 2.0) * (1.0 + 1.5 * lead.frustration) *
                              (1.0 + std::min(disaffected, 1.5f)) * (1.0 - 0.6 * lead.fear) * (og.kind == OK_PRIESTHOOD ? 0.4 : 1.0);
        if (rng.uniform() < chance) {
            // Who stands with the ruler: everyone else's loyal power.
            float loyal = 0.3f;
            for (const uint32_t x_k : living_orgs())
                if (const Organization& x = state_.orgs[x_k]; true)
                if (x.polity == p + 1 && x.ended == kAlive && x.kind != OK_ROYAL_HOUSE && &x != &state_.orgs[o]) loyal += x.power * x.loyalty;
            const bool success = rng.uniform() < og.power * (1.5f - po.legitimacy) / (og.power * (1.5f - po.legitimacy) + loyal);
            Event e;
            e.year = yr;
            e.type = EV_COUP;
            e.culture2 = p;
            e.culture = o;
            e.cell = l;
            e.cell2 = r;
            e.flags = success ? 0 : 1;
            std::vector<CauseLink> causes = legitimacy_causes(p);
            if (lead.frustration_ev) causes.push_back({lead.frustration_ev, 0.6f * lead.frustration});
            if (og.grievance) causes.push_back({og.grievance, 0.5f});
            const uint32_t ev = log_event(e, causes);
            Polity& pp = state_.polities[p];
            if (success) {
                if (rng.uniform() < 0.6) figure_dies(r, 2, ev);
                else F[r].role = FR_FORMER_RULER;
                // The plotters' family (or a new one) becomes the ruling house.
                uint32_t house;
                if (og.kind == OK_NOBLE_HOUSE || og.kind == OK_HOUSEHOLD) {
                    house = o;
                    Organization& h = state_.orgs[o];
                    Event t;
                    t.year = yr;
                    t.type = EV_TRANSFORMED;
                    t.culture2 = o;
                    t.amount = OK_ROYAL_HOUSE;
                    t.amount2 = h.kind;
                    t.cause = ev;
                    log_event(t);
                    h.kind = OK_ROYAL_HOUSE;
                    h.loyalty = 1.0f;
                } else {
                    house = new_org(OK_ROYAL_HOUSE, p, l, ev);
                    state_.orgs[o].leader = 0;
                }
                pp.house = house + 1;
                F[l].house = house + 1;
                F[l].org = 0;
                F[l].rank = 0;
                F[l].epithet = EP_USURPER;
                pp.legitimacy = 0.35f;
                pp.elites *= 0.85f;
                set_ruler(p, l, 3, ev);
            } else {
                // Discovered: the plotters die, their body is purged.
                figure_dies(l, 2, ev);
                F[r].executions = uint8_t(std::min(255, F[r].executions + 1));
                Organization& g = state_.orgs[o];
                g.members *= 0.6f;
                g.loyalty = 0.2f;
                g.cohesion = std::max(0.0f, g.cohesion - 0.3f);
                g.grievance = ev;
                g.leader = 0;
                pp.elites *= 0.9f;
                if (g.kind == OK_NOBLE_HOUSE && rng.uniform() < 0.5) dissolve_org(o, ev);   // stripped of everything
                for (const uint32_t x_k : living_orgs())
                    if (const Organization& x = state_.orgs[x_k]; true)
                    if (x.polity == p + 1 && x.ended == kAlive && x.leader && alive(F[x.leader - 1])) frighten(x.leader - 1, 0.25f, ev);
            }
            return;
        }
    }

    // A schism: low cohesion and an ambitious officer who wants his own.
    if (og.cohesion < 0.4f && og.members > 50) {
        uint32_t rebel = UINT32_MAX;
        float best = 0;
        for (uint32_t f : org_members_[o])
            if (alive(F[f]) && F[f].org == o + 1 && F[f].rank < 3) {
                const float s = F[f].frustration + p01(F[f].pers[P_AMBITION]) * 0.5f - opinion(f, l) / 200.0f;
                if (s > best) { best = s; rebel = f; }
            }
        if (rebel != UINT32_MAX && rng.uniform() < 0.15 * (0.4 - og.cohesion) * 10.0 * best) {
            Event e;
            e.year = yr;
            e.type = EV_SCHISM;
            e.culture = o;
            e.cell = rebel;
            e.culture2 = uint32_t(state_.orgs.size());
            std::vector<CauseLink> causes;
            if (F[rebel].frustration_ev) causes.push_back({F[rebel].frustration_ev, 0.6f});
            if (og.grievance) causes.push_back({og.grievance, 0.3f});
            const uint32_t ev = log_event(e, causes);
            uint8_t kind = og.kind == OK_PRIESTHOOD ? uint8_t(OK_SECT) : og.kind;
            const uint32_t n = found_org(kind, og.polity, og.culture, rebel, og.hq, o + 1, {{ev, 1.0f}});
            Organization& a = state_.orgs[o];
            Organization& b = state_.orgs[n];
            b.members = a.members * 0.4f;
            b.wealth = a.wealth * 0.4f;
            b.religion = a.religion;
            b.rule = a.rule;
            b.loyalty = a.loyalty * 0.7f;
            a.members *= 0.6f;
            a.wealth *= 0.6f;
            a.cohesion = 0.7f;
            relate(rebel, l, -50.0f, ev);
            relate(l, rebel, -50.0f, ev);
            return;
        }
    }

    // A sect strong enough, under a ruler who favours it, becomes the established priesthood.
    if (og.kind == OK_SECT && og.status == OS_TOLERATED) {
        uint32_t priests = UINT32_MAX;
        for (const uint32_t x : living_orgs())
            if (state_.orgs[x].polity == p + 1 && state_.orgs[x].ended == kAlive && state_.orgs[x].kind == OK_PRIESTHOOD) priests = x;
        const float rival = priests != UINT32_MAX ? state_.orgs[priests].members : 0.0f;
        const float favour = opinion(r, l) / 100.0f + p01(F[r].pers[P_PIETY]) * 0.3f;
        if (og.members > 0.8f * rival && rng.uniform() < 0.05 * (0.5 + favour)) {
            Event e;
            e.year = yr;
            e.type = EV_TRANSFORMED;
            e.culture2 = o;
            e.amount = OK_PRIESTHOOD;
            e.amount2 = OK_SECT;
            const uint32_t ev = log_event(e);
            Organization& s = state_.orgs[o];
            s.kind = OK_PRIESTHOOD;
            s.status = OS_SANCTIONED;
            s.loyalty = 0.8f;
            if (priests != UINT32_MAX) {
                Organization& old = state_.orgs[priests];
                old.status = OS_TOLERATED;
                old.loyalty = 0.2f;
                old.grievance = ev;
                old.members *= 0.5f;
                if (old.leader) relate(old.leader - 1, r, -60.0f, ev);
            }
        }
    }
}

// Prophets: piety and charisma, in a land that has suffered.
void Simulation::prophets_year(int32_t yr) {
    // Recent suffering per polity: famines, revolts and great dyings in the last decade.
    const size_t np = state_.polities.size();
    std::vector<float> suffering(np, 0.0f), famine(np, 0.0f), strife(np, 0.0f), plague(np, 0.0f);
    for (size_t k = state_.events.size(); k-- > 0;) {
        const Event& e = state_.events[k];
        if (e.year < yr - 10) break;
        if (e.type == EV_FAMINE && e.cell < state_.cell_owner.size() && state_.cell_owner[e.cell])
            famine[state_.cell_owner[e.cell] - 1] += e.amount;
        if ((e.type == EV_REVOLT || e.type == EV_CIVIL_WAR) && e.culture2 < np) strife[e.culture2] += 2000.0f;
        if (e.type == EV_PLAGUE_TOLL && e.culture2 < np) plague[e.culture2] += e.amount;
    }
    for (size_t p = 0; p < np; ++p) suffering[p] = famine[p] + strife[p] + plague[p];
    for (uint32_t p = 0; p < state_.polities.size(); ++p) {
        const Polity& po = state_.polities[p];
        if ((po.flags & PF_ENDED) || po.level < 2) continue;
        const float* t = &state_.culture_traits[size_t(po.culture) * kTraits];
        const float hardship = suffering[p] / std::max(po.pop, 1.0f);
        Rng rng(state_.seed, SYS_COURT, uint64_t(p) * 64 + 4, uint64_t(yr - kStartYear));
        const double chance = 0.012 * (0.4 + std::min(3.0, 40.0 * hardship)) * (1.0 + t[T_RELIGIOSITY]);
        if (rng.uniform() >= chance) continue;
        // Somewhere in its land.
        uint32_t where = po.capital;
        float best = -1;
        for (uint32_t s = 0; s < state_.settlements.size(); ++s) {
            const Settlement& st = state_.settlements[s];
            if (!st.alive || state_.cell_owner[st.cell] != p + 1) continue;
            const float sc = float(rng.uniform()) * (s == po.capital ? 0.5f : 1.0f);
            if (sc > best) { best = sc; where = s; }
        }
        const uint32_t cu = cell_top_[state_.settlements[where].cell] ? state_.groups.culture[cell_top_[state_.settlements[where].cell] - 1]
                                                                       : po.culture;
        const int32_t born = yr - 28 - int32_t(rng.below(15));   // (draws in order: see new_figure's callers)
        const uint8_t sex = rng.uniform() < 0.15 ? 1 : 0;
        const uint32_t f = new_figure(cu, p + 1, born, sex, 0, 0, 0);
        Figure& pf = state_.figures[f];
        pf.pers[P_PIETY] = int8_t(std::max<int>(pf.pers[P_PIETY], 80));
        pf.talent[TL_CHARISMA] = uint8_t(std::max<int>(pf.talent[TL_CHARISMA], 120 + int(rng.below(100))));
        pf.exceptional = EX_PROPHET;
        Event e;
        e.year = yr;
        e.type = EV_PROPHET;
        e.cell = f;
        e.culture = cu;
        e.cell2 = state_.settlements[where].cell;
        std::vector<CauseLink> causes;
        for (size_t k = state_.events.size(); k-- > 0 && causes.size() < 3;) {
            const Event& x = state_.events[k];
            if (x.year < yr - 10) break;
            if ((x.type == EV_FAMINE && x.cell < state_.cell_owner.size() && state_.cell_owner[x.cell] == p + 1) ||
                ((x.type == EV_REVOLT || x.type == EV_CIVIL_WAR) && x.culture2 == p))
                causes.push_back({uint32_t(k) + 1, 1.0f});
        }
        const uint32_t ev = log_event(e, causes);
        const uint32_t sect = found_org(OK_SECT, p + 1, cu, f, where + 1, 0, {{ev, 1.0f}});
        // He founds a faith of his own (faith.cpp), shaped by what his people had suffered, and the first of them follow him.
        // Where they already follow a founded faith, most such prophets preach a heresy of it (a reform, where its
        // temples are rich in land).
        const float pp = std::max(state_.polities[p].pop, 1.0f);
        const uint32_t cell = state_.settlements[where].cell;
        Groups& G = state_.groups;
        uint32_t host = UINT32_MAX;   // (his own people's largest group there; or else the largest)
        float most = 0;
        for (int pass = 0; pass < 2 && host == UINT32_MAX; ++pass)
            for (size_t g = 0; g < G.slots(); ++g)
                if (G.pop[g] > most && G.cell[g] == cell && !G.bond[g] && (pass == 1 || G.culture[g] == cu)) {
                    most = G.pop[g];
                    host = uint32_t(g);
                }
        uint32_t heresy_of = UINT32_MAX;
        float corruption = 0;
        if (host != UINT32_MAX && (state_.religions[G.faith[host]].flags & RF_FOUNDED) && rng.uniform() < 0.7) {
            heresy_of = G.faith[host];
            corruption = temple_share(p);
        }
        // A new faith of his own needs an Axial-Age society: a great literate state at the heart of an old
        // civilization, ruled from the same seat for some two thousand years and more, with priests and scribes to
        // write down and carry a teaching beyond its first followers. Before that a seer preaches within the old
        // gods' worship; his following dies with him or melts back into it (as Akhenaten's Aten cult did).
        const bool axial = po.level >= pol_.axial_level && po.pop >= float(pol_.axial_pop) &&
                           (!pol_.axial_literate || culture_literate(po.culture)) &&
                           state_.rule_years[po.capital_cell] >= float(pol_.axial_tradition);
        if (heresy_of == UINT32_MAX && !axial) {
            if (host != UINT32_MAX) state_.orgs[sect].religion = G.faith[host] + 1;
            continue;
        }
        const uint32_t rel = found_faith(f, cell, ev, std::min(1.0f, 20.0f * famine[p] / pp), std::min(1.0f, 20.0f * strife[p] / pp),
                                         std::min(1.0f, 10.0f * plague[p] / pp), heresy_of, corruption);
        state_.orgs[sect].religion = rel + 1;
        float first = 0;
        if (host != UINT32_MAX) {
            first = std::min(G.pop[host] * 0.5f, std::max(30.0f, 0.05f * G.pop[host]));
            float dev[kTraits];
            std::copy_n(&G.dev[size_t(host) * kTraits], kTraits, dev);
            const uint32_t ng = new_group(cell, G.culture[host], first, G.livelihood[host], G.known[host], G.language[host], dev, host);
            G.faith[ng] = rel;
            G.stress[ng] = G.stress[host];
            G.pop[host] -= first;
        }
        Event fe;
        fe.year = yr;
        fe.type = EV_FAITH_FOUNDED;
        fe.culture = rel;
        fe.cell = f;
        fe.cell2 = cell;
        fe.culture2 = p;
        fe.amount = first;
        state_.religions[rel].cause = log_event(fe, {{ev, 1.0f}});
    }
}

}  // namespace sim8
