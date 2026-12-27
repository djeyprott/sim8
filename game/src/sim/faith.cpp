// Faith (design doc: "Religion"), stage 1: faith belongs to people, not to cultures.
//
// Every group follows a religion. At first it is its people's folk religion, which follows its culture: when a
// people splits or is absorbed, its folk gods go with it. A prophet (court.cpp) founds a new faith with doctrines of
// its own, drawn from his people's ways, his temper and what they had suffered: born of a great plague a faith tends
// to preach salvation and the end of days; of war, holy war or peace; in a market town, a god for all peoples.
//
// Faiths spread person to person, a share of a group at a time:
//   - by presence: the faiths of the cell and its neighbours draw those around them;
//   - by missionaries: a faith that seeks converts travels the roads of trade from the markets where it is strong;
//   - from the top: where the ruler has taken up a faith, its priests have his ear and his roads (more so for a faith
//     with an ordered priesthood, and for one that holds war for it holy, in land newly won);
//   - in hard times: hungry, stressed, plague-struck people turn to new gods, above all to those promising salvation.
// A faith for one people only draws no one from outside that people. A people that has left its folk gods for
// another people's (absorbed, enslaved) drifts back toward its own. Faiths of one god hold their followers hardest.
// Rulers convert too: to a faith strong in their realm or among their priests, more readily if pious (Ashoka,
// Constantine), at a cost in legitimacy if most of their people do not share it.
//
// Stage 2: faith and power.
//   - State religion: a ruler's legitimacy rests partly on how many of his people share his faith, and on his priests
//     (polity.cpp): priests of another faith undermine him. When he converts, his old faith's priests turn against him.
//   - Minorities: each ruler sets how his realm treats those of other faiths: tolerated, taxed (a poll tax; many convert
//     to escape it), or persecuted (forced conversion, massacres, expulsions). Zeal comes from his piety and his faith
//     (one god, missions, holy war), against his compassion and his people's openness; a great dying finds scapegoats.
//   - Holy war (polity.cpp): a faith that holds war for it holy makes its rulers readier to attack those of other
//     faiths, the more so to take its holy city, where its prophet first preached, from unbelievers.
//   - (Stage 3.) Schism: a faith ruled in several realms drifts apart; a realm far from its center (the realm that
//     holds its holy city, or else the one with most of its followers), at odds with it, under an ambitious ruler,
//     breaks away as a church of its own, with its teaching changed in a point or two. Faiths whose priests can write
//     drift slower. Heresies and reforms come from prophets among the faithful (court.cpp): a rich priesthood breeds
//     reformers; a ruler who takes up a heresy or a breakaway church keeps the old temples' lands for the crown.
//   - Temple lands: pious rulers give land to the priesthood of their faith, more where it has monks and an ordered
//     priesthood, and after a great dying. It never dies and never gives land back; its lands pay the priests, not the
//     crown (polity.cpp). A ruler short of silver and of piety may seize them, and his priests will not forgive it. A
//     conqueror of another faith takes them.
#include <algorithm>
#include <cmath>

#include "core/rng.h"
#include "sim/language.h"
#include "sim/simulation.h"

namespace sim8 {

namespace {
constexpr uint32_t kNone = 0xFFFFFFFFu;
float dv(const Religion& r, int d) { return float(r.doctrine[d]) / 100.0f; }
int8_t clamp_d(double v) { return int8_t(std::clamp(v, -100.0, 100.0)); }
}  // namespace

const char* faith_policy_name(uint8_t p) {
    static const char* k[] = {"tolerated", "taxed", "persecuted"};
    return p < 3 ? k[p] : "?";
}

const char* doctrine_name(int d, bool high) {
    static const char* hi[kDoctrines] = {"for all peoples",  "one god",          "seeks converts",       "an ordered priesthood",
                                         "holy war",         "monks and ascetics", "slaves among its own", "blesses trade",
                                         "salvation and the end of days"};
    static const char* lo[kDoctrines] = {"for one people",   "many gods",        "seeks no converts",    "no priests",
                                         "preaches peace",   "no ascetics",      "no believer a slave",  "condemns trade and lending",
                                         "no afterlife"};
    return d >= 0 && d < kDoctrines ? (high ? hi[d] : lo[d]) : "?";
}

// A folk religion teaches what its people live by: for them alone, many gods, no converts.
void Simulation::folk_doctrines(Religion& r, uint32_t culture) {
    const float* t = &state_.culture_traits[size_t(culture) * kTraits];
    r.doctrine[DO_UNIVERSAL] = -90;
    r.doctrine[DO_ONE_GOD] = r.kind == RK_SKY || r.kind == RK_SUN ? -40 : -70;
    r.doctrine[DO_MISSION] = -80;
    r.doctrine[DO_HIERARCHY] = clamp_d(80.0 * t[T_HIERARCHY]);
    r.doctrine[DO_HOLY_WAR] = clamp_d(60.0 * t[T_MARTIAL]);
    r.doctrine[DO_ASCETIC] = clamp_d(-40.0 + 40.0 * t[T_RELIGIOSITY]);
    r.doctrine[DO_SLAVERY] = 60;
    r.doctrine[DO_TRADE] = clamp_d(60.0 * t[T_TRADE]);
    r.doctrine[DO_SALVATION] = clamp_d(-30.0 + 30.0 * t[T_RELIGIOSITY]);
}

void Simulation::folk_follows(uint32_t g, uint32_t old_culture) {
    Groups& G = state_.groups;
    if (g >= G.faith.size() || old_culture >= state_.cultures.size()) return;
    if (G.faith[g] == state_.cultures[old_culture].religion) G.faith[g] = state_.cultures[G.culture[g]].religion;
}

uint32_t Simulation::faith_root(uint32_t f) const {
    const auto& R = state_.religions;
    for (int k = 0; k < 64 && f < R.size() && (R[f].flags & (RF_HERESY | RF_SCHISM)) && R[f].parent; ++k) f = R[f].parent - 1;
    return f;
}

float Simulation::temple_share(uint32_t p) const {
    double land = 0, cells = 0;
    for (uint32_t c = 0; c < state_.cell_owner.size() && c < state_.cell_church.size(); ++c)
        if (state_.cell_owner[c] == p + 1) { land += state_.cell_church[c]; cells += 1; }
    return cells > 0 ? float(land / cells) : 0.0f;
}

// A prophet founds a faith. Where his people already follow a founded faith, it is a heresy of it (stage 3): its
// teaching starts from the old faith's and departs from it as his own does; against a rich priesthood holding much
// land, a reform: poverty, monks, no hierarchy, no trade in holy things.
uint32_t Simulation::found_faith(uint32_t prophet, uint32_t cell, uint32_t cause, float famine, float war, float plague, uint32_t heresy_of,
                                 float corruption) {
    const Figure& pf = state_.figures[prophet];
    const uint32_t cu = pf.culture;
    const float* t = &state_.culture_traits[size_t(cu) * kTraits];
    const uint32_t id = uint32_t(state_.religions.size());
    Rng rng(state_.seed, SYS_FAITH, id, 0);
    const Religion& folk = state_.religions[state_.cultures[cu].religion];
    Religion r;
    r.parent = state_.cultures[cu].religion + 1;
    r.culture = cu;
    r.founded = int32_t(year());
    r.kind = folk.kind;
    r.founder = prophet + 1;
    r.origin = cell;
    r.cause = cause;
    r.flags = RF_FOUNDED;
    const double market = cell < state_.cell_market.size() && state_.cell_market[cell] >= 0 ? 1.0 : 0.0;
    auto p = [&](int k) { return double(pf.pers[k]) / 100.0; };
    auto noise = [&]() { return 45.0 * rng.normal(); };
    // Drawn in this order (one normal each).
    const double universal = 10 + 40 * t[T_OPENNESS] + 30 * market + 20 * t[T_TRADE] + noise();
    r.doctrine[DO_UNIVERSAL] = clamp_d(universal);
    r.doctrine[DO_ONE_GOD] = clamp_d(-10 + (folk.kind == RK_SKY || folk.kind == RK_SUN ? 30 : 0) + 20 * p(P_PIETY) + noise());
    r.doctrine[DO_MISSION] = clamp_d(0.5 * universal + 30 * p(P_BOLDNESS) + noise());
    r.doctrine[DO_HIERARCHY] = clamp_d(-20 + 60 * t[T_HIERARCHY] + noise());
    r.doctrine[DO_HOLY_WAR] = clamp_d(50 * t[T_MARTIAL] + 60 * war - 40 * p(P_COMPASSION) + noise());
    r.doctrine[DO_ASCETIC] = clamp_d(30 * p(P_PIETY) + 40 * (famine + plague) - 30 * t[T_TRADE] + noise());
    r.doctrine[DO_SLAVERY] = clamp_d(30 - 50 * p(P_COMPASSION) - 0.3 * universal + noise());
    r.doctrine[DO_TRADE] = clamp_d(60 * t[T_TRADE] + 30 * market - 0.3 * r.doctrine[DO_ASCETIC] + noise());
    r.doctrine[DO_SALVATION] = clamp_d(20 + 80 * plague + 40 * famine + noise());
    if (heresy_of != UINT32_MAX && heresy_of < state_.religions.size()) {
        const Religion& old = state_.religions[heresy_of];
        r.parent = heresy_of + 1;
        r.flags |= RF_HERESY;
        r.kind = old.kind;
        for (int d = 0; d < kDoctrines; ++d) r.doctrine[d] = clamp_d(0.6 * old.doctrine[d] + 0.4 * r.doctrine[d]);
        const double k = std::min(1.0, double(corruption) / 0.3);
        if (k > 0.5) {
            r.flags |= RF_REFORM;
            r.doctrine[DO_ASCETIC] = clamp_d(r.doctrine[DO_ASCETIC] + 50 * k);
            r.doctrine[DO_HIERARCHY] = clamp_d(r.doctrine[DO_HIERARCHY] - 60 * k);
            r.doctrine[DO_TRADE] = clamp_d(r.doctrine[DO_TRADE] - 20 * k);
        }
    }
    r.god_a = r.doctrine[DO_ONE_GOD] > 40 ? uint16_t(C_GOD) : folk.god_a;
    // Its name: what it holds highest, and who it is for.
    std::vector<uint16_t> a, b;
    if (r.doctrine[DO_SALVATION] > 30) a.insert(a.end(), {C_DAWN, C_BRIGHT, C_STAR});
    if (r.doctrine[DO_HOLY_WAR] > 30) a.insert(a.end(), {C_SPEAR, C_FIRE, C_STRONG});
    if (r.doctrine[DO_HOLY_WAR] < -30) a.push_back(C_PEACE);
    if (r.doctrine[DO_ASCETIC] > 30) a.insert(a.end(), {C_HOLY, C_WHITE});
    if (r.doctrine[DO_ONE_GOD] > 30) a.insert(a.end(), {C_GOD, C_SUN});
    if (a.empty()) a.insert(a.end(), {C_GOOD, C_HOLY, C_NEW, C_HEART});
    if (r.doctrine[DO_UNIVERSAL] > 0) b.insert(b.end(), {C_PEOPLE, C_GATE});
    else b.insert(b.end(), {C_KIN, C_HEARTH});
    if (r.doctrine[DO_HIERARCHY] > 30) b.push_back(C_HOUSE);
    r.name_a = a[rng.below(uint32_t(a.size()))];
    r.name_b = b[rng.below(uint32_t(b.size()))];
    state_.religions.push_back(r);
    return id;
}

void Simulation::faith_year(int32_t yr) {
    const World& w = world_;
    const uint32_t n = w.n;
    Groups& G = state_.groups;
    auto& R = state_.religions;
    auto& F = state_.figures;
    const size_t np = state_.polities.size();
    if (G.faith.size() < G.slots()) G.faith.resize(G.slots(), 0);
    if (state_.polity_faith.size() < np) state_.polity_faith.resize(np, 0);
    auto& PF = state_.polity_faith;
    auto universal = [&](uint32_t f) { return R[f].doctrine[DO_UNIVERSAL] >= 0; };

    // A folk religion follows its people: when they take up new gods for a new way of life, their groups do too.
    const size_t slots = G.slots();
    for (size_t g = 0; g < slots; ++g) {
        if (G.pop[g] <= 0) continue;
        const uint32_t f = G.faith[g], cu = G.culture[g];
        if (!(R[f].flags & RF_FOUNDED) && R[f].culture == cu && state_.cultures[cu].religion != f) G.faith[g] = state_.cultures[cu].religion;
    }
    // So do the realms and priesthoods that hold it; and how many of each realm's people share its rulers' faith.
    for (uint32_t p = 0; p < np; ++p) {
        if (!PF[p]) continue;
        const Religion& r = R[PF[p] - 1];
        if (!(r.flags & RF_FOUNDED) && state_.cultures[r.culture].religion != PF[p] - 1) PF[p] = state_.cultures[r.culture].religion + 1;
    }
    for (const uint32_t og_k : living_orgs())
        if (Organization& og = state_.orgs[og_k]; true)
        if (og.ended == kAlive && og.religion && (og.kind == OK_PRIESTHOOD || og.kind == OK_SECT)) {
            const Religion& r = R[og.religion - 1];
            if (!(r.flags & RF_FOUNDED) && state_.cultures[r.culture].religion != og.religion - 1) og.religion = state_.cultures[r.culture].religion + 1;
        }
    {
        auto& RS = state_.realm_faith_share;
        RS.assign(np, 0.0f);
        std::vector<float> all(np, 0.0f);
        for (size_t g = 0; g < slots; ++g) {
            if (G.pop[g] <= 0) continue;
            const uint32_t o = state_.cell_owner[G.cell[g]];
            if (!o || o > np) continue;
            all[o - 1] += G.pop[g];
            if (PF[o - 1] && G.faith[g] == PF[o - 1] - 1) RS[o - 1] += G.pop[g];
            else if (PF[o - 1] && kin_faiths(G.faith[g], PF[o - 1] - 1)) RS[o - 1] += 0.5f * G.pop[g];   // (sister churches)
        }
        for (uint32_t p = 0; p < np; ++p) RS[p] = all[p] > 0 ? RS[p] / all[p] : 1.0f;
    }

    // The rest moves at the pace of generations: every five years, at five years' worth.
    constexpr int kStep = 5;
    if ((yr - kStartYear) % kStep != 0) return;
    if (state_.faith_policy.size() < np) state_.faith_policy.resize(np, FP_TOLERATE);
    if (state_.cell_church.size() < n) {
        state_.cell_church.resize(n, 0.0f);
        state_.cell_church_faith.resize(n, 0);
    }
    auto& FP = state_.faith_policy;

    // Each cell's faiths and their people.
    std::vector<uint32_t> start(n + 1, 0), order;
    for (size_t g = 0; g < slots; ++g)
        if (G.pop[g] > 0) ++start[G.cell[g] + 1];
    for (uint32_t c = 0; c < n; ++c) start[c + 1] += start[c];
    order.resize(start[n]);
    {
        std::vector<uint32_t> fill(start.begin(), start.end() - 1);
        for (size_t g = 0; g < slots; ++g)
            if (G.pop[g] > 0) order[fill[G.cell[g]]++] = uint32_t(g);
    }
    std::vector<uint32_t> fstart(n + 1, 0), ff;   // per cell: (faith, people), most first
    std::vector<float> fp, cpop(n, 0.0f);
    for (uint32_t c = 0; c < n; ++c) {
        const size_t at = ff.size();
        for (uint32_t i = start[c]; i < start[c + 1]; ++i) {
            const uint32_t g = order[i];
            cpop[c] += G.pop[g];
            size_t k = at;
            while (k < ff.size() && ff[k] != G.faith[g]) ++k;
            if (k == ff.size()) {
                ff.push_back(G.faith[g]);
                fp.push_back(0.0f);
            }
            fp[k] += G.pop[g];
        }
        fstart[c + 1] = uint32_t(ff.size());
    }
    auto share = [&](uint32_t c, uint32_t f) {
        for (uint32_t k = fstart[c]; k < fstart[c + 1]; ++k)
            if (ff[k] == f) return cpop[c] > 0 ? fp[k] / cpop[c] : 0.0f;
        return 0.0f;
    };

    // A new realm takes the faith of the people of its seat.
    for (uint32_t p = 0; p < np; ++p) {
        const Polity& po = state_.polities[p];
        if ((po.flags & PF_ENDED) || PF[p]) continue;
        const uint32_t c = po.capital_cell;
        float best = -1;
        for (uint32_t k = fstart[c]; k < fstart[c + 1]; ++k)
            if (fp[k] > best) { best = fp[k]; PF[p] = ff[k] + 1; }
        if (!PF[p]) PF[p] = state_.cultures[po.culture].religion + 1;
    }

    // Missionaries: a faith that seeks converts goes out along the roads of trade from the markets where it is strong.
    std::vector<std::pair<uint32_t, uint32_t>> trade;
    for (const TradeLink& l : state_.trade_links) {
        if (l.a >= state_.settlements.size() || l.b >= state_.settlements.size()) continue;
        const uint32_t a = state_.settlements[l.a].cell, b = state_.settlements[l.b].cell;
        if (a == b) continue;
        trade.push_back({a, b});
        trade.push_back({b, a});
    }
    std::sort(trade.begin(), trade.end());
    struct Seed { uint32_t cell, faith; float w; };
    std::vector<Seed> seeds;
    for (uint32_t c = 0; c < n; ++c) {
        if (cpop[c] < 2000.0f) continue;
        for (uint32_t k = fstart[c]; k < fstart[c + 1]; ++k) {
            const Religion& r = R[ff[k]];
            if (!(r.flags & RF_FOUNDED) || r.doctrine[DO_MISSION] <= 0 || fp[k] < 0.2f * cpop[c]) continue;
            const float wgt = 0.05f * dv(r, DO_MISSION) * (1.0f + 0.5f * std::max(0.0f, dv(r, DO_TRADE)));
            for (auto it = std::lower_bound(trade.begin(), trade.end(), std::make_pair(c, 0u)); it != trade.end() && it->first == c; ++it)
                seeds.push_back({it->second, ff[k], wgt});
        }
    }
    std::sort(seeds.begin(), seeds.end(), [](const Seed& x, const Seed& y) { return x.cell != y.cell ? x.cell < y.cell : x.faith < y.faith; });

    // Rulers convert: to a founded faith strong in their realm or among their priests.
    {
        std::vector<std::vector<std::pair<uint32_t, float>>> rf(np);   // per realm: (faith, people)
        std::vector<float> rpop(np, 0.0f);
        for (uint32_t c = 0; c < n; ++c) {
            const uint32_t o = state_.cell_owner[c];
            if (!o || o > np) continue;
            rpop[o - 1] += cpop[c];
            for (uint32_t k = fstart[c]; k < fstart[c + 1]; ++k) {
                if (!(R[ff[k]].flags & RF_FOUNDED)) continue;
                auto& v = rf[o - 1];
                size_t j = 0;
                while (j < v.size() && v[j].first != ff[k]) ++j;
                if (j == v.size()) v.push_back({ff[k], 0.0f});
                v[j].second += fp[k];
            }
        }
        std::vector<uint32_t> court(np, kNone);   // a sect or priesthood of a founded faith at court
        for (const uint32_t og_k : living_orgs())
            if (const Organization& og = state_.orgs[og_k]; true)
            if (og.ended == kAlive && og.polity && og.polity <= np && og.religion && (og.kind == OK_SECT || og.kind == OK_PRIESTHOOD) &&
                (R[og.religion - 1].flags & RF_FOUNDED))
                court[og.polity - 1] = og.religion - 1;
        for (uint32_t p = 0; p < np; ++p) {
            Polity& po = state_.polities[p];
            if ((po.flags & PF_ENDED) || po.level < 2 || !po.ruler || F[po.ruler - 1].died != kAlive || rpop[p] <= 0) continue;
            uint32_t best = kNone;
            float bs = 0;
            for (const auto& [f, pp] : rf[p])
                if (f + 1 != PF[p] && pp > bs) { bs = pp; best = f; }
            if (court[p] != kNone && court[p] + 1 != PF[p] && (best == kNone || court[p] == best)) best = court[p];
            if (best == kNone) continue;
            float s = 0;
            for (const auto& [f, pp] : rf[p])
                if (f == best) s = pp / rpop[p];
            const Figure& ruler = F[po.ruler - 1];
            Rng rng(state_.seed, SYS_FAITH, uint64_t(p) + (1ull << 40), uint64_t(yr - kStartYear));
            const double chance = kStep * 0.004 * (0.2 + 3.0 * s) * (1.0 + ruler.pers[P_PIETY] / 100.0) * (universal(best) ? 1.5 : 1.0) *
                                  (court[p] == best ? 2.0 : 1.0);
            if (rng.uniform() >= chance) continue;
            Event e;
            e.year = yr;
            e.type = EV_RULER_CONVERTS;
            e.culture2 = p;
            e.cell = po.ruler - 1;
            e.culture = best;
            e.amount = s;
            e.cell2 = PF[p] ? PF[p] - 1 : 0;
            const uint32_t ev = log_event(e, R[best].cause ? std::vector<CauseLink>{{R[best].cause, 0.5f}} : std::vector<CauseLink>{});
            const uint32_t old_faith = PF[p];
            PF[p] = best + 1;
            for (const uint32_t og_k : living_orgs())
                if (Organization& og = state_.orgs[og_k]; true)      // (the priests of the faith he left do not forgive it)
                if (og.ended == kAlive && og.polity == p + 1 && og.kind == OK_PRIESTHOOD && og.religion == old_faith) {
                    og.loyalty *= 0.5f;
                    og.grievance = ev;
                }
            const float cost = 0.1f * (1.0f - s);
            po.legitimacy = std::max(0.0f, po.legitimacy - cost);
            add_legitimacy_cause(p, ev, cost);
        }
    }

    // A church of its own: the old faith's teaching, changed in a point or two (stage 3). by = the realm (polity), or
    // kNone for a people's church.
    auto new_church = [&](uint32_t f, uint32_t culture, uint32_t founder, uint32_t by, float followers, Rng& rng) {
        Religion r = R[f];
        r.parent = f + 1;
        r.flags = uint8_t(RF_FOUNDED | RF_SCHISM);
        r.culture = culture;
        r.founded = yr;
        r.founder = founder;
        r.followers = r.peak = 0;
        r.cultures = 0;
        r.ended = 0;
        for (int k = 0; k < 2; ++k) {
            const int d = int(rng.below(kDoctrines));
            r.doctrine[d] = clamp_d(r.doctrine[d] + 40.0 * rng.normal());
        }
        if (by != kNone) r.doctrine[DO_HIERARCHY] = clamp_d(r.doctrine[DO_HIERARCHY] + 20);   // (the king's priests)
        static const uint16_t kinds[] = {C_HOUSE, C_HEARTH, C_GATE, C_KIN, C_PEOPLE, C_HEART};
        do r.name_b = kinds[rng.below(6)]; while (r.name_b == R[f].name_b);
        const uint32_t nf = uint32_t(R.size());
        Event e;
        e.year = yr;
        e.type = EV_FAITH_SCHISM;
        e.culture = nf;
        e.cell = f;
        e.culture2 = by == kNone ? culture : by;
        e.flags = by == kNone ? 1 : 0;
        e.amount = followers;
        r.cause = 0;
        const uint32_t why = R[f].cause;
        R.push_back(r);
        R[nf].cause = log_event(e, why ? std::vector<CauseLink>{{why, 0.3f}} : std::vector<CauseLink>{});
        return nf;
    };

    // Schism: a realm's church breaks with the rest of its faith.
    {
        std::vector<float> held(np, 0.0f);   // each realm's followers of its rulers' faith
        for (size_t g = 0; g < G.slots(); ++g) {
            if (G.pop[g] <= 0) continue;
            const uint32_t o = state_.cell_owner[G.cell[g]];
            if (o && o <= np && PF[o - 1] && G.faith[g] == PF[o - 1] - 1) held[o - 1] += G.pop[g];
        }
        std::vector<std::vector<uint32_t>> ruled(R.size());
        for (uint32_t p = 0; p < np; ++p) {
            const Polity& po = state_.polities[p];
            if ((po.flags & PF_ENDED) || po.level < 2 || !PF[p] || !po.ruler || F[po.ruler - 1].died != kAlive) continue;
            if (R[PF[p] - 1].flags & RF_FOUNDED) ruled[PF[p] - 1].push_back(p);
        }
        const size_t nr = R.size();
        for (uint32_t f = 0; f < nr; ++f) {
            if (ruled[f].size() < 2) continue;
            const uint32_t origin = R[f].origin;
            uint32_t center = kNone;
            for (uint32_t p : ruled[f])
                if (origin < state_.cell_owner.size() && state_.cell_owner[origin] == p + 1) center = p;
            if (center == kNone)
                for (uint32_t p : ruled[f])
                    if (center == kNone || held[p] > held[center]) center = p;
            const double age = std::min(2.0, (yr - R[f].founded) / 800.0);
            const double spread = 1.0 + std::min(3.0, R[f].cultures / 30.0);
            for (uint32_t p : ruled[f]) {
                if (p == center || held[p] < 2000.0f || (p < state_.realm_faith_share.size() && state_.realm_faith_share[p] < 0.3f)) continue;
                const Polity& po = state_.polities[p];
                bool rival = false;
                for (const War& wr : state_.wars)
                    if (wr.ended == kAlive && ((wr.side[0] == p && wr.side[1] == center) || (wr.side[1] == p && wr.side[0] == center))) rival = true;
                Rng rng(state_.seed, SYS_FAITH, uint64_t(p) + (6ull << 40), uint64_t(yr - kStartYear));
                const double chance = kStep * 0.0015 * age * spread * (admin_capacity(p) >= 0.6f ? 0.5 : 1.0) * (rival ? 3.0 : 1.0) *
                                      (F[po.ruler - 1].pers[P_AMBITION] > 30 ? 1.5 : 1.0);
                if (rng.uniform() >= chance) continue;
                const uint32_t nf = new_church(f, po.culture, po.ruler, p, held[p], rng);
                for (size_t g = 0; g < G.slots(); ++g)
                    if (G.pop[g] > 0 && G.faith[g] == f && state_.cell_owner[G.cell[g]] == p + 1) G.faith[g] = nf;
                PF[p] = nf + 1;
                for (const uint32_t og_k : living_orgs())
                    if (Organization& og = state_.orgs[og_k]; true)
                    if (og.ended == kAlive && og.polity == p + 1 && og.religion == f + 1) og.religion = nf + 1;
                for (uint32_t c = 0; c < n && c < state_.cell_church_faith.size(); ++c)
                    if (state_.cell_owner[c] == p + 1 && state_.cell_church_faith[c] == f + 1) state_.cell_church_faith[c] = nf + 1;
                break;   // (one at a time)
            }
        }
    }

    // Where only one faith is held, in a cell and all around it, there is no one to convert anyone (most of the world).
    std::vector<uint32_t> only(n, kNone);   // the one faith of the cell and its neighbours, if there is one
    {
        std::vector<uint32_t> single(n, kNone - 1);   // (kNone - 1: no people; kNone: more than one faith)
        for (uint32_t c = 0; c < n; ++c)
            if (fstart[c + 1] - fstart[c] == 1) single[c] = ff[fstart[c]];
            else if (fstart[c + 1] > fstart[c]) single[c] = kNone;
        for (uint32_t c = 0; c < n; ++c) {
            if (single[c] >= kNone - 1) continue;
            bool one = true;
            for (int k = 0; k < w.neighbour_count(c) && one; ++k) {
                const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
                one = m < 0 || single[m] == kNone - 1 || single[m] == single[c];
            }
            if (one) only[c] = single[c];
        }
        for (const Seed& sd : seeds) only[sd.cell] = kNone;
    }

    // Conversion, a share of a group at a time.
    for (size_t g = 0; g < slots; ++g) {
        if (G.pop[g] <= 0) continue;
        const uint32_t c = G.cell[g], a = G.faith[g], cu = G.culture[g];
        const uint32_t own = state_.cultures[cu].religion;
        const uint32_t o = state_.cell_owner[c];
        const uint32_t ruler_faith = o && o <= np && PF[o - 1] ? PF[o - 1] - 1 : kNone;
        if (only[c] == a && (ruler_faith == kNone || ruler_faith == a) && (a == own || (R[a].flags & RF_FOUNDED) || R[a].culture == cu)) continue;
        uint32_t best = kNone;
        float bscore = 0;
        auto consider = [&](uint32_t b, float presence) {
            if (b == a || presence <= 0) return;
            const Religion& rb = R[b];
            if (!universal(b) && rb.culture != cu) return;   // (a faith for one people draws no one else)
            const float appeal = 1.0f + 0.5f * std::max(0.0f, dv(rb, DO_MISSION)) + ((rb.flags & RF_FOUNDED) ? 0.3f : 0.0f) +
                                 dv(rb, DO_SALVATION) * G.stress[g];
            const float sc = presence * std::max(0.1f, appeal);
            if (sc > bscore) { bscore = sc; best = b; }
        };
        // Presence: this cell, its neighbours, missionaries, the ruler's faith; and their own people's gods.
        auto here_and_around = [&](uint32_t b) {
            float pr = share(c, b);
            for (int k = 0; k < w.neighbour_count(c); ++k) {
                const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
                if (m >= 0) pr += 0.05f * share(uint32_t(m), b);
            }
            return pr;
        };
        for (uint32_t k = fstart[c]; k < fstart[c + 1]; ++k) consider(ff[k], here_and_around(ff[k]));
        for (int j = 0; j < w.neighbour_count(c); ++j) {
            const int32_t m = w.nbrs[6 * size_t(c) + size_t(j)];
            if (m < 0) continue;
            for (uint32_t k = fstart[m]; k < fstart[m + 1]; ++k)
                if (share(c, ff[k]) <= 0) consider(ff[k], 0.05f * fp[k] / std::max(cpop[m], 1.0f) * (1.0f + 0.5f * std::max(0.0f, dv(R[ff[k]], DO_ASCETIC))));
        }
        for (auto it = std::lower_bound(seeds.begin(), seeds.end(), Seed{c, 0, 0}, [](const Seed& x, const Seed& y) { return x.cell < y.cell; });
             it != seeds.end() && it->cell == c; ++it)
            consider(it->faith, here_and_around(it->faith) + it->w);
        if (ruler_faith != kNone) {
            const Religion& rr = R[ruler_faith];
            const float ctl = c < state_.cell_control.size() ? state_.cell_control[c] : 0.0f;
            // A poll tax on unbelievers drives many to convert; persecution forces them.
            const float policy = FP[o - 1] == FP_PERSECUTE ? 4.0f : FP[o - 1] == FP_TAX ? 1.5f : 1.0f;
            consider(ruler_faith, here_and_around(ruler_faith) + 0.15f * ctl * policy * (1.0f + 0.5f * std::max(0.0f, dv(rr, DO_HIERARCHY))) *
                                                                    (1.0f + 0.5f * std::max(0.0f, dv(rr, DO_HOLY_WAR))));
        }
        if (a != own && !(R[a].flags & RF_FOUNDED) && R[a].culture != cu) consider(own, here_and_around(own) + 0.3f);   // (back to their own gods)
        if (best == kNone) continue;
        const Religion& ra = R[a];
        const float resist = (ra.flags & RF_FOUNDED) ? 1.0f + std::max(0.0f, dv(ra, DO_ONE_GOD)) + 0.3f * std::max(0.0f, dv(ra, DO_HIERARCHY)) : 1.3f;
        const bool plagued = c < state_.cell_sick_year.size() && state_.cell_sick_year[c] != kNoSickness && yr - state_.cell_sick_year[c] <= 10;
        const float receptive = 0.4f + G.stress[g] + (plagued ? 0.8f : 0.0f);
        const float rate = std::min(0.6f, kStep * 0.03f * bscore * receptive / resist);
        Rng rng(state_.seed, SYS_FAITH, g, uint64_t(yr - kStartYear));
        const float moving = rate * G.pop[g];
        if (moving >= 0.8f * G.pop[g] || (G.pop[g] < 50.0f && rng.uniform() < rate)) {
            G.faith[g] = best;   // (the whole group)
            continue;
        }
        if (moving < 5.0f) continue;
        float dev[kTraits];
        std::copy_n(&G.dev[g * kTraits], kTraits, dev);
        const uint32_t ng = new_group(c, cu, moving, G.livelihood[g], G.known[g], G.language[g], dev, uint32_t(g));
        G.faith[ng] = best;
        G.bond[ng] = G.bond[g];
        G.stress[ng] = G.stress[g];
        G.stores[ng] = G.stores[g] * moving / G.pop[g];
        G.stores[g] -= G.stores[ng];
        G.pop[g] -= moving;
    }

    // Faith and power, every five years: how each realm treats those of other faiths; persecution; temple lands.
    {
        std::vector<float> all(np, 0.0f), minority(np, 0.0f);
        std::vector<uint32_t> worst_cell(np, kNone);
        std::vector<float> worst(np, 0.0f), cell_min(n, 0.0f);
        for (size_t g = 0; g < G.slots(); ++g) {
            if (G.pop[g] <= 0) continue;
            const uint32_t c = G.cell[g], o = state_.cell_owner[c];
            if (!o || o > np) continue;
            all[o - 1] += G.pop[g];
            if (PF[o - 1] && G.faith[g] != PF[o - 1] - 1) {
                minority[o - 1] += G.pop[g];
                cell_min[c] += G.pop[g];
                if (cell_min[c] > worst[o - 1]) { worst[o - 1] = cell_min[c]; worst_cell[o - 1] = c; }
            }
        }
        std::vector<uint8_t> plagued(np, 0);
        for (size_t k = state_.events.size(); k-- > 0;) {
            const Event& e = state_.events[k];
            if (e.year < yr - 10) break;
            if (e.type == EV_PLAGUE_TOLL && e.culture2 < np) plagued[e.culture2] = 1;
        }
        // Priests follow the crown in time: a sect of the ruler's faith at court becomes his priesthood; or the old
        // priesthood takes up his faith (the loyal sooner); or it holds to its own and stands against him.
        std::vector<uint32_t> priests(np, kNone), other(np, kNone), sect(np, kNone);
        for (uint32_t o = 0; o < state_.orgs.size(); ++o) {
            const Organization& og = state_.orgs[o];
            if (og.ended != kAlive || !og.polity || og.polity > np || !PF[og.polity - 1]) continue;
            if (og.kind == OK_PRIESTHOOD) (og.religion == PF[og.polity - 1] ? priests : other)[og.polity - 1] = o;
            if (og.kind == OK_SECT && og.religion == PF[og.polity - 1]) sect[og.polity - 1] = o;
        }
        for (uint32_t p = 0; p < np; ++p) {
            if (priests[p] != kNone || (sect[p] == kNone && other[p] == kNone)) continue;
            Rng rng(state_.seed, SYS_FAITH, uint64_t(p) + (5ull << 40), uint64_t(yr - kStartYear));
            if (sect[p] != kNone && rng.uniform() < 0.3) {
                Organization& og = state_.orgs[sect[p]];
                og.kind = OK_PRIESTHOOD;
                og.status = OS_SANCTIONED;
                og.loyalty = std::max(og.loyalty, 0.7f);
                priests[p] = sect[p];
                if (other[p] != kNone) state_.orgs[other[p]].loyalty *= 0.5f;   // (the old priests, displaced)
            } else if (other[p] != kNone && rng.uniform() < 0.1 + 0.3 * state_.orgs[other[p]].loyalty) {
                state_.orgs[other[p]].religion = PF[p];
                priests[p] = other[p];
            }
        }
        for (uint32_t p = 0; p < np; ++p) {
            Polity& po = state_.polities[p];
            if ((po.flags & PF_ENDED) || po.level < 2 || !po.ruler || F[po.ruler - 1].died != kAlive || !PF[p]) continue;
            const Figure& ru = F[po.ruler - 1];
            const Religion& rf = R[PF[p] - 1];
            const float* t = &state_.culture_traits[size_t(po.culture) * kTraits];
            Rng rng(state_.seed, SYS_FAITH, uint64_t(p) + (2ull << 40), uint64_t(yr - kStartYear));
            const float m = minority[p] / std::max(all[p], 1.0f);
            // The ruler's policy toward those of other faiths: his own temper (fixed for his reign), his faith, his
            // people's openness, a great dying to blame on someone; slow to change once set.
            if (m >= 0.05f) {
                const double temper = 0.25 * Rng(state_.seed, SYS_FAITH, uint64_t(po.ruler) + (4ull << 40), 0).normal();
                const double zeal = ru.pers[P_PIETY] / 100.0 + 0.5 * dv(rf, DO_ONE_GOD) + 0.3 * dv(rf, DO_MISSION) + 0.3 * dv(rf, DO_HOLY_WAR) -
                                    0.5 * ru.pers[P_COMPASSION] / 100.0 - 0.3 * t[T_OPENNESS] + (plagued[p] ? 0.5 : 0.0) + temper;
                const uint8_t cur = FP[p];
                const double up_p = cur == FP_PERSECUTE ? 1.0 : 1.2, up_t = cur >= FP_TAX ? 0.2 : 0.4;   // (hysteresis)
                const uint8_t want = zeal > up_p ? FP_PERSECUTE : (zeal > up_t || (po.treasury < 0 && zeal > 0.0)) ? FP_TAX : FP_TOLERATE;
                if (want != FP[p]) {
                    FP[p] = want;
                    Event e;
                    e.year = yr;
                    e.type = EV_FAITH_POLICY;
                    e.culture2 = p;
                    e.cell = po.ruler - 1;
                    e.flags = want;
                    e.amount = m;
                    e.culture = PF[p] - 1;
                    std::vector<CauseLink> causes;
                    if (plagued[p] && want == FP_PERSECUTE)
                        if (const uint32_t pe = find_event(EV_PLAGUE_TOLL, p)) causes.push_back({pe, 0.8f});
                    log_event(e, causes);
                }
            }
            if (FP[p] == FP_TAX) {
                po.treasury += kStep * 0.5f * float(pol_.income_rate / pol_.soldier_pay) * minority[p];   // (the poll tax)
            } else if (m >= 0.02f && FP[p] == FP_PERSECUTE && worst_cell[p] != kNone) {
                // A massacre, or a people driven out: where most of the unbelievers live.
                const uint32_t c = worst_cell[p];
                const bool drive = rng.uniform() < 0.35;
                if (rng.uniform() < 0.15) {
                    uint32_t to = kNone;
                    if (drive)
                        for (int k = 0; k < w.neighbour_count(c) && to == kNone; ++k) {
                            const int32_t mm = w.nbrs[6 * size_t(c) + size_t(k)];
                            if (mm >= 0 && state_.cell_owner[mm] != p + 1 && state_.land[mm] >= 0.5f && state_.ice[mm] < 0.5f) to = uint32_t(mm);
                        }
                    const float share = drive ? 0.5f : float(0.05 + 0.1 * rng.uniform());
                    float hit = 0;
                    uint32_t victims = kNone;
                    float vmost = 0;
                    Event e;
                    e.year = yr;
                    e.type = EV_PERSECUTION;
                    e.culture2 = p;
                    e.cell = c;
                    e.flags = drive && to != kNone ? 1 : 0;
                    e.cell2 = to;
                    const uint32_t ev = log_event(e, FP[p] == FP_PERSECUTE ? std::vector<CauseLink>{{find_event(EV_FAITH_POLICY, p), 1.0f}}
                                                                           : std::vector<CauseLink>{});
                    for (uint32_t i = start[c]; i < start[c + 1]; ++i) {   // (the groups of that cell, as they stood)
                        const uint32_t g = order[i];
                        if (G.pop[g] <= 0 || G.faith[g] == PF[p] - 1 || G.cell[g] != c) continue;
                        const float k = share * G.pop[g];
                        if (G.pop[g] > vmost) { vmost = G.pop[g]; victims = G.faith[g]; }
                        if (e.flags & 1) {
                            float dev[kTraits];
                            std::copy_n(&G.dev[size_t(g) * kTraits], kTraits, dev);
                            const uint32_t ng = new_group(to, G.culture[g], k, G.livelihood[g], G.known[g], G.language[g], dev, g);
                            G.faith[ng] = G.faith[g];
                            G.bond[ng] = 0;
                            G.stress[ng] = std::min(1.0f, G.stress[g] + 0.3f);
                        }
                        G.pop[g] = std::max(0.5f, G.pop[g] - k);
                        add_stress_cause(g, ev, 0.4f);
                        hit += k;
                    }
                    state_.events[ev - 1].amount = hit;
                    state_.events[ev - 1].culture = victims == kNone ? 0 : victims;
                }
            }
        }
        // Each cell's temple lands: given by the pious, kept by the priests, taken by a conqueror of another faith.
        std::vector<float> share_sum(np, 0.0f), cells(np, 0.0f), before(np, 0.0f);
        for (uint32_t c = 0; c < n; ++c) {
            const uint32_t o = state_.cell_owner[c];
            float& ch = state_.cell_church[c];
            if (!o || o > np || !PF[o - 1]) { ch = 0; continue; }
            if (ch > 0 && state_.cell_church_faith[c] != PF[o - 1]) {   // (seized by rulers of another faith, for the crown)
                state_.polities[o - 1].treasury += ch * cell_tilled_[c] * float(pol_.income_rate / pol_.soldier_pay) * 10.0f;
                ch = 0;
            }
            before[o - 1] += ch;
            const uint32_t p = o - 1;
            if (priests[p] != kNone && state_.polities[p].ruler) {
                const Religion& rf = R[PF[p] - 1];
                const Figure& ru = F[state_.polities[p].ruler - 1];
                ch = std::min(0.4f, ch + kStep * 0.0015f * std::max(0.0f, 1.0f + ru.pers[P_PIETY] / 100.0f) *
                                             (1.0f + 0.5f * std::max(0.0f, dv(rf, DO_ASCETIC))) * (1.0f + 0.5f * std::max(0.0f, dv(rf, DO_HIERARCHY))) *
                                             (plagued[p] ? 2.0f : 1.0f));
                state_.cell_church_faith[c] = PF[p];
            }
            share_sum[p] += ch;
            cells[p] += 1;
        }
        for (uint32_t p = 0; p < np; ++p) {
            Polity& po = state_.polities[p];
            if ((po.flags & PF_ENDED) || cells[p] <= 0 || !po.ruler || F[po.ruler - 1].died != kAlive) continue;
            const float avg = share_sum[p] / cells[p], was = before[p] / cells[p];
            const Figure& ru = F[po.ruler - 1];
            Rng rng(state_.seed, SYS_FAITH, uint64_t(p) + (3ull << 40), uint64_t(yr - kStartYear));
            if (avg >= 0.1f && ru.pers[P_PIETY] < 20 && (po.treasury < 0 || ru.pers[P_GREED] > 40) && rng.uniform() < kStep * 0.01) {
                float seized = 0;
                for (uint32_t c = 0; c < n; ++c)
                    if (state_.cell_owner[c] == p + 1 && state_.cell_church[c] > 0) {
                        seized += state_.cell_church[c] * cell_tilled_[c] * float(pol_.income_rate / pol_.soldier_pay) * 10.0f;   // (ten years of their rents)
                        state_.cell_church[c] = 0;
                    }
                if (priests[p] != kNone) {
                    Organization& og = state_.orgs[priests[p]];
                    seized += 0.5f * og.wealth;
                    og.wealth *= 0.5f;
                }
                po.treasury += seized;
                Event e;
                e.year = yr;
                e.type = EV_CHURCH_LANDS;
                e.culture2 = p;
                e.cell = po.ruler - 1;
                e.culture = PF[p] - 1;
                e.flags = 1;
                e.amount = avg;
                e.amount2 = seized;
                const uint32_t ev = log_event(e);
                if (priests[p] != kNone) {
                    state_.orgs[priests[p]].loyalty *= 0.4f;
                    state_.orgs[priests[p]].grievance = ev;
                }
            } else if (was < 0.2f && avg >= 0.2f && [&] {   // (the first time, or the first since a seizure)
                           const uint32_t last = find_event(EV_CHURCH_LANDS, p);
                           return !last || (state_.events[last - 1].flags & 1);
                       }()) {
                Event e;
                e.year = yr;
                e.type = EV_CHURCH_LANDS;
                e.culture2 = p;
                e.cell = po.ruler - 1;
                e.culture = PF[p] - 1;
                e.amount = avg;
                log_event(e);
            }
        }
    }

    // Followers, peoples reached, and faiths that die.
    const bool decade = (yr - kStartYear) % 10 == 0;
    for (Religion& r : R) {
        r.followers = 0;
        if (decade) r.cultures = 0;
    }
    std::vector<uint64_t> fc;   // faith << 32 | culture, with people (counted once a decade)
    std::vector<float> fcp;
    for (size_t g = 0; g < G.slots(); ++g)
        if (G.pop[g] > 0) R[G.faith[g]].followers += G.pop[g];
    if ((yr - kStartYear) % 10 == 0) {
        std::vector<std::pair<uint64_t, float>> v;
        v.reserve(G.slots());
        for (size_t g = 0; g < G.slots(); ++g)
            if (G.pop[g] > 0) v.push_back({uint64_t(G.faith[g]) << 32 | G.culture[g], G.pop[g]});
        std::sort(v.begin(), v.end());
        for (size_t i = 0; i < v.size();) {
            size_t j = i;
            float s = 0;
            while (j < v.size() && v[j].first == v[i].first) s += v[j++].second;
            fc.push_back(v[i].first);
            fcp.push_back(s);
            i = j;
        }
    }
    for (size_t i = 0; i < fc.size(); ++i) {
        const uint32_t f = uint32_t(fc[i] >> 32), cu = uint32_t(fc[i] & 0xFFFFFFFFu);
        ++R[f].cultures;
        if (!(R[f].flags & RF_FOUNDED) || fcp[i] < 1000.0f || cu == R[f].culture) continue;
        auto& FR = state_.faith_reached;
        auto it = std::lower_bound(FR.begin(), FR.end(), fc[i]);
        if (it != FR.end() && *it == fc[i]) continue;
        FR.insert(it, fc[i]);
        uint32_t where = R[f].origin;
        float most = 0;
        for (size_t g = 0; g < G.slots(); ++g)
            if (G.pop[g] > most && G.faith[g] == f && G.culture[g] == cu) { most = G.pop[g]; where = G.cell[g]; }
        Event e;
        e.year = yr;
        e.type = EV_FAITH_SPREADS;
        e.culture = f;
        e.culture2 = cu;
        e.cell = where;
        log_event(e, R[f].cause ? std::vector<CauseLink>{{R[f].cause, 0.5f}} : std::vector<CauseLink>{});
    }
    // A people's church: a faith spread over very many peoples drifts apart where no king of the faith holds it
    // together; a great people far from its center keeps the faith its own way (stage 3).
    if (!fc.empty()) {
        std::vector<uint64_t> kept;   // faith << 32 | culture of realms ruled in the faith
        for (uint32_t p = 0; p < np; ++p) {
            const Polity& po = state_.polities[p];
            if (!(po.flags & PF_ENDED) && po.level >= 2 && PF[p]) kept.push_back(uint64_t(PF[p] - 1) << 32 | po.culture);
        }
        std::sort(kept.begin(), kept.end());
        const size_t nfc = fc.size();
        for (size_t i = 0; i < nfc; ++i) {
            const uint32_t f = uint32_t(fc[i] >> 32), cu = uint32_t(fc[i] & 0xFFFFFFFFu);
            const Religion& r = R[f];
            if (!(r.flags & RF_FOUNDED) || r.cultures < 60 || fcp[i] < 15000.0f || cu == r.culture) continue;
            if (std::binary_search(kept.begin(), kept.end(), fc[i])) continue;
            Rng rng(state_.seed, SYS_FAITH, uint64_t(cu) + (7ull << 40), uint64_t(yr - kStartYear));
            if (rng.uniform() >= 0.0008 * std::min(5.0, r.cultures / 60.0)) continue;
            // (Those living under kings of the faith stay with it.)
            auto free_of_kings = [&](size_t g) {
                const uint32_t o = state_.cell_owner[G.cell[g]];
                return !(o && o <= np && PF[o - 1] == f + 1);
            };
            float loose = 0;
            for (size_t g = 0; g < G.slots(); ++g)
                if (G.pop[g] > 0 && G.faith[g] == f && G.culture[g] == cu && free_of_kings(g)) loose += G.pop[g];
            if (loose < 15000.0f) continue;
            const uint32_t nf = new_church(f, cu, 0, kNone, loose, rng);
            float moved = 0;
            for (size_t g = 0; g < G.slots(); ++g)
                if (G.pop[g] > 0 && G.faith[g] == f && G.culture[g] == cu && free_of_kings(g)) {
                    G.faith[g] = nf;
                    moved += G.pop[g];
                }
            R[nf].followers = moved;
            R[f].followers -= moved;
            R[nf].cultures = 1;
            R[f].cultures = R[f].cultures > 0 ? R[f].cultures - 1 : 0;
        }
    }
    for (uint32_t f = 0; f < R.size(); ++f) {
        Religion& r = R[f];
        r.peak = std::max(r.peak, r.followers);
        if (!(r.flags & RF_FOUNDED) || (r.flags & RF_ENDED) || r.followers > 0) continue;
        r.flags |= RF_ENDED;
        r.ended = yr;
        Event e;
        e.year = yr;
        e.type = EV_FAITH_DIES;
        e.culture = f;
        e.amount = r.peak;
        log_event(e, r.cause ? std::vector<CauseLink>{{r.cause, 0.3f}} : std::vector<CauseLink>{});
    }
}

}  // namespace sim8
