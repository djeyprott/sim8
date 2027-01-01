// Polities, the first figures and the first organizations (design doc: "Polities",
// "Figures", "Organizations"; Phase 6 of the build plan).
//
// A polity forms at a settlement when dense farming people live where they cannot
// easily leave (circumscription), and more readily under raiders' pressure. It holds
// the cells its control reaches: control falls off with travel cost from the capital,
// and its reach grows with its tiers of rule and its legitimacy. It takes a share of
// the farmers' and herders' food, keeps warriors, and rises (chiefdom, kingdom, state)
// or declines. Rulers are figures with kin; when one dies, the polity's succession law
// picks the heir, and crises, breakaways, coups, revolts, wars, tribute and collapse
// follow from legitimacy, loyalty and strength. Everything is serial (there are few
// polities), seeded per polity, figure and year.
#include "core/dmath.h"
#include <algorithm>
#include <cmath>
#include <queue>

#include "core/rng.h"
#include "sim/simulation.h"

namespace sim8 {

const char* succession_law_name(uint8_t law) {
    switch (law) {
        case SL_ELDEST_SON: return "the eldest son inherits";
        case SL_BROTHERS: return "brothers before sons";
        case SL_ELECTED: return "chosen by the elders";
        case SL_TANISTRY: return "the strongest kinsman";
        case SL_APPOINTED: return "the ruler names an heir";
        default: return "?";
    }
}

const char* epithet_name(uint8_t e) {
    static const char* k[] = {"", "the Great", "the Conqueror", "the Builder", "the Cruel", "the Unready", "the Pious",
                              "the Old", "the Usurper", "the Young", "the Brief", "the Fair"};
    return e < EP_COUNT ? k[e] : "";
}

const char* personality_name(int p, bool high) {
    static const char* hi[] = {"ambitious", "pious", "bold", "greedy", "honourable", "compassionate", "cunning", "diligent"};
    static const char* lo[] = {"content", "worldly", "cautious", "generous", "faithless", "callous", "guileless", "idle"};
    return p >= 0 && p < kPersonality ? (high ? hi[p] : lo[p]) : "?";
}

const char* talent_name(int t) {
    static const char* k[] = {"rule", "war", "persuasion", "learning"};
    return t >= 0 && t < kTalents ? k[t] : "?";
}

const char* org_kind_name(uint8_t kind) {
    static const char* k[] = {"ruling house", "warrior band", "priesthood", "noble house", "sect", "governor's household", "rebel band", "scribal college", "merchant house", "mercenary company", "tribe", "abolition society"};
    return kind < OK_COUNT ? k[kind] : "?";
}

namespace {

constexpr float kLevelReach[4] = {0.0f, 0.45f, 0.8f, 1.3f};
constexpr float kLevelPop[4] = {0.0f, 0.0f, 15000.0f, 60000.0f};     // people needed to rise to this level

bool alive(const Figure& f) { return f.died == kAlive; }
int age(const Figure& f, int32_t yr) { return yr - f.born; }

// Personal names: what parents call their children.
const uint16_t kManNames[] = {C_WOLF, C_BEAR, C_EAGLE, C_BOAR, C_LION, C_HORSE, C_OX, C_STONE, C_OAK, C_FIRE,
                              C_THUNDER, C_STRONG, C_SWIFT, C_BRIGHT, C_SPEAR, C_SHIELD, C_SUN, C_ELK, C_HAND, C_WAR};
const uint16_t kWomanNames[] = {C_MOON, C_STAR, C_DAWN, C_CRANE, C_DEER, C_SPRING, C_RAIN, C_BRIGHT, C_GOOD,
                                C_HOLY, C_WHITE, C_GREEN, C_SEED, C_MILK, C_RIVER, C_HEART, C_PEACE, C_SWIFT};
const uint16_t kSecond[] = {C_HEART, C_HAND, C_SON, C_DAUGHTER, C_BLOOD, C_FIRE, C_STONE, C_GOOD, C_HOLY, C_STRONG,
                            C_BRIGHT, C_SPEAR, C_GOD, C_PEOPLE};

}  // namespace

// ------------------------------------------------------------------ helpers

const std::vector<uint32_t>& Simulation::living_figures() {
    if (!living_built_) {
        living_.clear();
        for (uint32_t f = 0; f < state_.figures.size(); ++f)
            if (alive(state_.figures[f])) living_.push_back(f);
        living_built_ = true;
    }
    return living_;
}

const std::vector<uint32_t>& Simulation::living_orgs() const {
    if (!orgs_built_) {
        auto& self = const_cast<Simulation&>(*this);
        self.living_orgs_.clear();
        for (uint32_t o = 0; o < state_.orgs.size(); ++o)
            if (state_.orgs[o].ended == kAlive) self.living_orgs_.push_back(o);
        self.orgs_built_ = true;
    }
    return living_orgs_;
}

std::vector<uint32_t> Simulation::children_of(uint32_t f) const {
    auto& self = const_cast<Simulation&>(*this);   // (the index is a cache of the figures, not state)
    const auto& F = state_.figures;
    if (!kids_built_) {
        self.kids_.assign(F.size(), {});
        for (uint32_t k = 0; k < F.size(); ++k) {
            if (F[k].father && F[k].father - 1 < k) self.kids_[F[k].father - 1].push_back(k);
            if (F[k].mother && F[k].mother - 1 < k && F[k].mother != F[k].father) self.kids_[F[k].mother - 1].push_back(k);
        }
        self.kids_built_ = true;
    }
    std::vector<uint32_t> out = f < kids_.size() ? kids_[f] : std::vector<uint32_t>{};   // (children are always created after their parents)
    std::stable_sort(out.begin(), out.end(), [&](uint32_t a, uint32_t b) { return F[a].born < F[b].born; });
    return out;
}

uint32_t Simulation::find_event(uint16_t type, uint32_t culture2) const {
    const auto& ev = state_.events;
    if (!events_built_) {   // (an index of the latest of each, kept as events are logged)
        auto& self = const_cast<Simulation&>(*this);
        self.last_event_.clear();
        for (size_t k = 0; k < ev.size(); ++k) self.last_event_[uint64_t(ev[k].type) << 32 | ev[k].culture2] = uint32_t(k) + 1;
        self.events_built_ = true;
    }
    const auto it = last_event_.find(uint64_t(type) << 32 | culture2);
    return it == last_event_.end() ? 0 : it->second;
}

void Simulation::add_legitimacy_cause(uint32_t p, uint32_t event, float amount) {
    Polity& po = state_.polities[p];
    if (!event) return;
    realm_shift(p, RF_LEGITIMACY, -amount, event);   // shown on the day it happened
    int slot = -1;
    for (int k = 0; k < 3; ++k)
        if (po.leg_ev[k] == event) slot = k;
    if (slot < 0) {
        slot = 0;
        for (int k = 1; k < 3; ++k)
            if (po.leg_amt[k] < po.leg_amt[slot]) slot = k;
        if (po.leg_amt[slot] > amount) return;
        po.leg_ev[slot] = event;
        po.leg_amt[slot] = 0;
    }
    po.leg_amt[slot] += amount;
}

std::vector<CauseLink> Simulation::legitimacy_causes(uint32_t p) const {
    const Polity& po = state_.polities[p];
    std::vector<CauseLink> out;
    for (int k = 0; k < 3; ++k)
        if (po.leg_ev[k] && po.leg_amt[k] > 0.005f) out.push_back({po.leg_ev[k], po.leg_amt[k]});
    return out;
}

uint32_t Simulation::new_figure(uint32_t culture, uint32_t polity1, int32_t born, uint8_t sex, uint32_t father1,
                                uint32_t mother1, uint32_t house1) {
    const uint32_t id = uint32_t(state_.figures.size());
    Rng rng(state_.seed, SYS_FIGURE, id, 0);
    Figure f;
    f.culture = culture;
    f.polity = polity1;
    f.house = house1;
    f.born = born;
    f.sex = sex;
    f.father = father1;
    f.mother = mother1;
    const Figure* fa = father1 ? &state_.figures[father1 - 1] : nullptr;
    const Figure* mo = mother1 ? &state_.figures[mother1 - 1] : nullptr;
    for (int k = 0; k < kPersonality; ++k) {
        double base = 0;
        if (fa && mo) base = 0.25 * (fa->pers[k] + mo->pers[k]);
        else if (fa) base = 0.4 * fa->pers[k];
        f.pers[k] = int8_t(std::clamp(base + 45.0 * rng.normal(), -100.0, 100.0));
    }
    for (int k = 0; k < kTalents; ++k)   // long-tailed: most near 40, a rare few past 200
        f.talent[k] = uint8_t(std::clamp(40.0 * dm::exp(0.5 * rng.normal()), 0.0, 255.0));
    // Names: often a grandparent's. In a ruling line a son is usually named for a forebear who ruled (the Ptolemies,
    // the Capetians' Louis and Philip, Greek papponymy), the grandfather first: a dynasty's names come from a small
    // stock. (Drawn freely, 7,373 reigns of realms with 8 or more rulers had 0.92 names per reign, and 10% of rulers a
    // number; England since 1066 has had some 43 reigns under 14 names, 0.33.) 0.7 a guess, fitted to that.
    const Figure* grand = nullptr;
    if (sex == 0 && fa) {
        const Figure* line[4] = {};
        int n = 0;
        for (const Figure* x = fa; x && n < 4; x = x->father ? &state_.figures[x->father - 1] : nullptr, ++n) line[n] = x;
        const Figure* ruled[4] = {};
        int nr = 0;
        const int order[4] = {1, 2, 0, 3};   // grandfather first, then great-grandfather, the father, his grandfather
        for (int k : order)
            if (k < n && line[k]->sex == 0 && (line[k]->role == FR_RULER || line[k]->role == FR_FORMER_RULER || line[k]->regnal))
                ruled[nr++] = line[k];
        if (nr && rng.uniform() < 0.7) grand = ruled[rng.uniform() < 0.6 ? 0 : rng.below(uint32_t(nr))];
        // (and in a great house, a grandfather's name or the father's own more often than among commoners)
        if (!grand && fa->house) {
            const double u = rng.uniform();
            if (u < 0.45 && fa->father && state_.figures[fa->father - 1].sex == 0) grand = &state_.figures[fa->father - 1];
            else if (u >= 0.45 && u < 0.60) grand = fa;
        }
    }
    if (!grand && fa && fa->father && rng.uniform() < 0.3 && state_.figures[fa->father - 1].sex == sex) grand = &state_.figures[fa->father - 1];
    if (grand) {
        f.name_a = grand->name_a;
        f.name_b = grand->name_b;
    } else {
        if (sex == 0) f.name_a = kManNames[rng.below(uint32_t(std::size(kManNames)))];
        else f.name_a = kWomanNames[rng.below(uint32_t(std::size(kWomanNames)))];
        f.name_b = rng.uniform() < 0.55 ? kSecond[rng.below(uint32_t(std::size(kSecond)))] : uint16_t(C_COUNT);
        if (f.name_b == f.name_a) f.name_b = C_COUNT;
    }
    f.born_day = uint16_t(rng.below(kDaysPerYear));
    state_.figures.push_back(f);
    if (living_built_) living_.push_back(id);
    if (kids_built_) {
        kids_.emplace_back();
        if (father1) kids_[father1 - 1].push_back(id);
        if (mother1 && mother1 != father1) kids_[mother1 - 1].push_back(id);
    }
    return id;
}

void Simulation::give_family(uint32_t f) {
    // A spouse and a few children, so a new ruler's line can go on.
    const int32_t yr = int32_t(year());
    Rng rng(state_.seed, SYS_FIGURE, f, 7);
    if (state_.figures[f].spouse || age(state_.figures[f], yr) < 18) return;
    const Figure me = state_.figures[f];
    const uint32_t sp = new_figure(me.culture, me.polity, me.born + int32_t(rng.below(6)), uint8_t(1 - me.sex), 0, 0, me.house);
    state_.figures[f].spouse = sp + 1;
    state_.figures[sp].spouse = f + 1;
    const uint32_t mother = me.sex ? f : sp, father = me.sex ? sp : f;
    const int kids = int(rng.below(4)) + (age(me, yr) > 30 ? 1 : 0);
    const int span = std::max(1, std::min(20, age(me, yr) - 18));
    for (int k = 0; k < kids; ++k) {
        // draws in their own statements: the order of function arguments differs between compilers
        const int32_t born = yr - int32_t(rng.below(uint32_t(span)));
        const uint8_t sex = rng.uniform() < 0.5 ? 0 : 1;
        new_figure(me.culture, me.polity, born, sex, father + 1, mother + 1, me.house);
    }
}

uint32_t Simulation::new_org(uint8_t kind, uint32_t p, uint32_t leader, uint32_t cause) {
    const uint32_t id = uint32_t(state_.orgs.size());
    Organization o;
    o.polity = p + 1;
    o.culture = state_.polities[p].culture;
    o.leader = leader + 1;
    o.founder = leader + 1;
    o.founded = int32_t(year());
    o.kind = kind;
    const Figure& f = state_.figures[leader];
    Rng rng(state_.seed, SYS_POLITY, uint64_t(id) * 7 + 3, 0);
    switch (kind) {
        case OK_ROYAL_HOUSE:
            o.name_a = f.name_a;
            o.name_b = f.name_b;
            o.power = 0.5f;
            o.loyalty = 1.0f;
            break;
        case OK_WARRIOR_BAND: {
            static const uint16_t k[] = {C_WOLF, C_BEAR, C_EAGLE, C_LION, C_BOAR, C_SPEAR, C_SHIELD, C_THUNDER, C_RED, C_BLACK};
            o.name_a = k[rng.below(10)];
            o.name_b = rng.uniform() < 0.5 ? uint16_t(C_SPEAR) : uint16_t(C_SHIELD);
            if (o.name_a == o.name_b) o.name_b = C_BLOOD;
            o.power = 0.3f;
            o.loyalty = 0.7f;
            break;
        }
        default: {
            const uint32_t cu = state_.polities[p].culture;
            const uint32_t r = cu < state_.cultures.size() ? state_.cultures[cu].religion : 0;
            o.name_a = r < state_.religions.size() ? state_.religions[r].god_a : uint16_t(C_HOLY);
            o.name_b = C_PRIEST;
            o.power = 0.25f;
            o.loyalty = 0.7f;
            break;
        }
    }
    o.rule = kind == OK_WARRIOR_BAND ? OR_APPOINTED : kind == OK_PRIESTHOOD ? OR_ELECTED : OR_HEREDITARY;
    o.hq = state_.polities[p].capital + 1;
    o.members = kind == OK_ROYAL_HOUSE ? 5.0f : 50.0f;
    if (kind == OK_PRIESTHOOD) {
        const uint32_t cu = state_.polities[p].culture;
        o.religion = cu < state_.cultures.size() ? state_.cultures[cu].religion + 1 : 0;
        o.agenda[AG_PIETY] = 80;
        o.agenda[AG_INFLUENCE] = 40;
    } else if (kind == OK_WARRIOR_BAND) {
        o.agenda[AG_WEALTH] = 50;
        o.agenda[AG_INFLUENCE] = 30;
    }
    state_.orgs.push_back(o);
    if (orgs_built_) living_orgs_.push_back(uint32_t(state_.orgs.size() - 1));
    if (org_members_.size() < state_.orgs.size()) org_members_.resize(state_.orgs.size());
    if (kind != OK_ROYAL_HOUSE) {
        state_.figures[leader].org = id + 1;
        state_.figures[leader].rank = 3;
        org_members_[id].push_back(leader);
        Event e;
        e.year = int32_t(year());
        e.type = EV_ORG_FOUNDED;
        e.culture = p;
        e.culture2 = id;
        e.cell = leader;
        e.cause = cause;
        log_event(e);
    }
    return id;
}

void Simulation::set_ruler(uint32_t p, uint32_t f, uint8_t how, uint32_t cause) {
    Polity& po = state_.polities[p];
    const uint32_t prev = po.ruler;
    if (prev && alive(state_.figures[prev - 1])) state_.figures[prev - 1].role = FR_FORMER_RULER;
    if (prev && state_.figures[prev - 1].house != po.house) dynasty_changed(p);   // a new ruling house
    state_.figures[f].polity = p + 1;
    if (po.house) state_.figures[f].house = po.house;   // a ruler belongs to the ruling house
    give_family(f);
    for (uint32_t ch : children_of(f))
        if (alive(state_.figures[ch]) && state_.figures[ch].role != FR_RULER) {
            state_.figures[ch].polity = p + 1;
            state_.figures[ch].house = state_.figures[f].house;
        }
    if (state_.figures[f].spouse && state_.figures[state_.figures[f].spouse - 1].role != FR_RULER)
        state_.figures[state_.figures[f].spouse - 1].polity = p + 1;
    // Family feeling: a ruler's spouse and children start out fond of them, and they of them.
    {
        const Figure me = state_.figures[f];
        if (me.spouse && alive(state_.figures[me.spouse - 1])) {
            relate(me.spouse - 1, f, 40.0f, 0);
            relate(f, me.spouse - 1, 35.0f, 0);
        }
        for (uint32_t ch : children_of(f))
            if (alive(state_.figures[ch])) {
                relate(ch, f, 30.0f, 0);
                relate(f, ch, 30.0f, 0);
            }
    }
    // A ruler leaves the body they served in; it chooses someone else to lead it.
    if (state_.figures[f].org) {
        const uint32_t o = state_.figures[f].org - 1;
        if (o < state_.orgs.size() && state_.orgs[o].leader == f + 1) state_.orgs[o].leader = 0;
        state_.figures[f].org = 0;
        state_.figures[f].rank = 0;
    }
    Figure& fg = state_.figures[f];
    fg.role = FR_RULER;
    po.ruler = f + 1;
    // A regnal number when an earlier ruler of this polity had the same name.
    if (!rulers_built_) {   // (everyone who could count: all who have ruled or bear a number)
        rulers_.clear();
        for (uint32_t k = 0; k < state_.figures.size(); ++k) {
            const Figure& o = state_.figures[k];
            if (k != f && (o.role == FR_RULER || o.role == FR_FORMER_RULER || o.regnal)) rulers_.push_back(k);
        }
        // (and those whose accession or fall waits for its day this year, their roles held back until then)
        for (const RulerChange& rc : state_.ruler_changes)
            for (const uint32_t k1 : {rc.new_fig, rc.old_fig, rc.ruler})
                if (k1 && k1 - 1 != f && std::find(rulers_.begin(), rulers_.end(), k1 - 1) == rulers_.end()) rulers_.push_back(k1 - 1);
        rulers_built_ = true;
    }
    int same = 0;
    for (const uint32_t k : rulers_) {
        const Figure& o = state_.figures[k];
        if (k != f && o.polity == p + 1 && (o.role == FR_RULER || o.role == FR_FORMER_RULER || o.regnal) &&
            o.name_a == fg.name_a && o.name_b == fg.name_b)
            ++same;
    }
    if (std::find(rulers_.begin(), rulers_.end(), f) == rulers_.end()) rulers_.push_back(f);
    fg.regnal = uint8_t(same ? std::min(same + 1, 12) : 0);
    const int32_t yr = int32_t(year());
    if (age(fg, yr) < 16) fg.epithet = EP_YOUNG;
    if (how == 3) fg.epithet = EP_USURPER;
    Event e;
    e.year = yr;
    e.type = EV_RULER;
    e.culture2 = p;
    e.cell = f;
    e.cell2 = prev;
    e.amount = float(age(fg, yr));
    e.flags = how;
    e.cause = cause;
    log_event(e);
}

void Simulation::figure_dies(uint32_t f, uint8_t how, uint32_t cause) {
    Figure& fg = state_.figures[f];
    if (!alive(fg)) return;
    const int32_t yr = int32_t(year());
    fg.died = yr;
    if (fg.role == FR_RULER && fg.polity) {
        const uint32_t p = fg.polity - 1;
        int32_t since = fg.born;
        const uint32_t ev = find_event(EV_RULER, p);
        if (ev && state_.events[ev - 1].cell == f) since = state_.events[ev - 1].year;
        // Epithets from the deeds of a life.
        if (fg.epithet == EP_NONE || fg.epithet == EP_YOUNG) {
            if (fg.victories >= 4) fg.epithet = EP_GREAT;
            else if (fg.victories >= 2) fg.epithet = EP_CONQUEROR;
            else if (fg.executions >= 2) fg.epithet = EP_CRUEL;
            else if (fg.monuments >= 2) fg.epithet = EP_BUILDER;
            else if (fg.defeats >= 2 && !fg.victories) fg.epithet = EP_UNREADY;
            else if (yr - since <= 1 && fg.epithet == EP_NONE) fg.epithet = EP_BRIEF;
            else if (age(fg, yr) >= 80) fg.epithet = EP_OLD;
            else if (fg.pers[P_PIETY] > 75 && fg.epithet == EP_NONE) fg.epithet = EP_PIOUS;
            else if (fg.pers[P_COMPASSION] > 80 && fg.pers[P_HONOUR] > 40 && fg.epithet == EP_NONE) fg.epithet = EP_FAIR;
        }
        Event e;
        e.year = yr;
        e.type = EV_RULER_DIED;
        e.culture2 = p;
        e.cell = f;
        e.amount = float(age(fg, yr));
        e.amount2 = float(yr - since);
        e.flags = how;
        e.cause = cause;
        fg.death_event = log_event(e);
    }
    Figure& fd = state_.figures[f];
    if (fd.death_event) fd.died_day = state_.events[fd.death_event - 1].day;
    else if (cause && cause <= state_.events.size() && state_.events[cause - 1].year == yr) fd.died_day = state_.events[cause - 1].day;
    else fd.died_day = uint16_t(Rng(state_.seed, SYS_FIGURE, f, uint64_t(yr - kStartYear) + (1ull << 32)).below(kDaysPerYear));
    // (never before the day they were born, in the year they were born)
    if (fd.died == fd.born && fd.died_day < fd.born_day) fd.died_day = fd.born_day;
}

float Simulation::measure_circumscription(uint32_t s) {
    // Rings of neighbours out to 5 steps. Core = the settlement's cell and its neighbours;
    // the surroundings = rings 3-5, seas and ice counting as empty. Hemmed in = the
    // surroundings are far emptier than the core.
    const World& w = world_;
    const uint32_t c0 = state_.settlements[s].cell;
    std::vector<uint32_t> frontier = {c0}, next, seen = {c0};
    double core = 0, outer = 0;
    int core_n = 0, outer_n = 0;
    auto dens = [&](uint32_t c) {
        return state_.land[c] < 0.5f || state_.ice[c] >= 0.5f ? 0.0 : double(cell_people_[c]) / w.area[c];
    };
    for (int ring = 0; ring <= 5; ++ring) {
        for (uint32_t c : frontier) {
            if (ring <= 1 && state_.land[c] >= 0.5f) {
                core += dens(c);
                ++core_n;
            } else if (ring >= 3) {
                outer += dens(c);
                ++outer_n;
            }
        }
        next.clear();
        for (uint32_t c : frontier)
            for (int k = 0; k < w.neighbour_count(c); ++k) {
                const int32_t m = w.nbrs[6 * c + k];
                if (m < 0 || std::find(seen.begin(), seen.end(), uint32_t(m)) != seen.end()) continue;
                seen.push_back(uint32_t(m));
                next.push_back(uint32_t(m));
            }
        frontier.swap(next);
    }
    if (core_n == 0 || core <= 0) return 0.0f;
    return float(std::clamp(1.0 - (outer / std::max(outer_n, 1)) / (core / core_n), 0.0, 1.0));
}

uint32_t Simulation::new_polity(uint32_t culture, uint32_t settlement, uint32_t ruler, uint32_t parent1, uint8_t route,
                                std::vector<CauseLink> causes, uint8_t level) {
    const uint32_t id = uint32_t(state_.polities.size());
    if (state_.figures[ruler].role == FR_RULER || state_.figures[ruler].died != kAlive)   // never one who rules elsewhere
        ruler = new_figure(culture, 0, int32_t(year()) - 30, 0, 0, 0, 0);
    Polity po;
    po.parent = parent1;
    po.culture = culture;
    po.capital = settlement;
    po.capital_cell = state_.settlements[settlement].cell;
    po.name_settlement = settlement;
    po.founded = int32_t(year());
    po.level = po.peak_level = level;
    po.legitimacy = route >= 2 ? 0.4f : 0.5f;
    // The succession law follows the people's ways.
    const float* t = &state_.culture_traits[size_t(culture) * kTraits];
    Rng rng(state_.seed, SYS_POLITY, uint64_t(id) * 7 + 1, 0);
    double w[SL_COUNT] = {1.0 + 1.5 * std::max(0.0f, t[T_ORDER]) + std::max(0.0f, t[T_HIERARCHY]),   // eldest son
                          0.6 + std::max(0.0f, t[T_KINSHIP]),                                          // brothers first
                          0.5 + 1.5 * std::max(0.0f, -t[T_HIERARCHY]),                                 // elected
                          0.4 + std::max(0.0f, t[T_MARTIAL]) + 0.5f * std::max(0.0f, t[T_KINSHIP]),    // tanistry
                          0.3 + 0.5 * std::max(0.0f, t[T_HIERARCHY])};                                  // appointed
    double sum = 0;
    for (double x : w) sum += x;
    double u = rng.uniform() * sum;
    po.law = 0;
    for (int k = 0; k < SL_COUNT; ++k) {
        if (u < w[k]) { po.law = uint8_t(k); break; }
        u -= w[k];
        po.law = uint8_t(k);
    }
    // (A breakaway's men and stores are what its people and its leader's followers bring: its makers count them.)
    state_.polities.push_back(po);
    state_.cell_owner[po.capital_cell] = id + 1;   // it holds its capital from the start
    state_.cell_control[po.capital_cell] = 1.0f;
    Figure& rf = state_.figures[ruler];
    rf.polity = id + 1;
    // The ruling house, and the founding.
    const uint32_t house = new_org(OK_ROYAL_HOUSE, id, ruler, 0);
    state_.polities[id].house = house + 1;
    rf.house = house + 1;
    if (rf.spouse && state_.figures[rf.spouse - 1].role != FR_RULER) state_.figures[rf.spouse - 1].polity = id + 1;
    for (uint32_t ch : children_of(ruler))
        if (state_.figures[ch].role != FR_RULER) {
            state_.figures[ch].polity = id + 1;
            state_.figures[ch].house = house + 1;
        }
    Event e;
    e.year = int32_t(year());
    e.type = EV_POLITY_FOUNDED;
    e.culture = culture;
    e.culture2 = id;
    e.cell = po.capital_cell;
    e.cell2 = ruler;
    e.flags = route;
    const uint32_t founding = log_event(e, causes);
    state_.polities[id].cause = founding;
    set_ruler(id, ruler, 4, founding);
    return id;
}

void Simulation::end_polity(uint32_t p, uint32_t conqueror1, std::vector<CauseLink> causes) {
    Polity& po = state_.polities[p];
    if (po.flags & PF_ENDED) return;
    po.flags |= PF_ENDED;
    po.ended = int32_t(year());
    if ((po.flags & PF_NOMAD) && po.capital < state_.settlements.size()) state_.settlements[po.capital].alive = 0;   // the camp is struck
    Event e;
    e.year = po.ended;
    e.type = EV_POLITY_ENDS;
    e.culture2 = p;
    e.culture = conqueror1;
    e.flags = conqueror1 ? 1 : 0;
    const uint32_t ev = log_event(e, causes);
    if (po.ruler && alive(state_.figures[po.ruler - 1])) state_.figures[po.ruler - 1].role = FR_FORMER_RULER;
    // Organizations outlive it: priests, nobles and sects serve the conqueror (or wait for a new patron);
    // its warriors and governors' households scatter.
    if (org_members_.size() < state_.orgs.size()) org_members_.resize(state_.orgs.size());
    for (const uint32_t o : living_orgs()) {
        Organization& og = state_.orgs[o];
        if (og.polity != p + 1 || og.ended != kAlive) continue;
        if (og.kind == OK_ROYAL_HOUSE) {
            og.polity = 0;   // the family lives on without a throne
        } else if (og.kind == OK_WARRIOR_BAND || og.kind == OK_HOUSEHOLD) {
            dissolve_org(o, ev);
        } else if (conqueror1 && merge_priesthood(o, conqueror1, ev)) {
            // folded into the conqueror's own priests
        } else if (conqueror1) {
            Organization& g = state_.orgs[o];
            g.polity = conqueror1;
            g.loyalty = 0.4f;
            g.dynasties = uint16_t(std::min(60000, g.dynasties + 1));
            Event x;
            x.year = po.ended;
            x.type = EV_SERVES_CONQUEROR;
            x.culture2 = o;
            x.culture = conqueror1 - 1;
            x.cell = g.leader ? g.leader - 1 : 0;
            x.cause = ev;
            log_event(x);
        } else {
            og.polity = 0;   // waits for whoever holds its seat
        }
    }
    for (const uint32_t k : living_figures()) {
        Figure& f = state_.figures[k];
        if (alive(f) && f.polity == p + 1 && (f.role == FR_GOVERNOR || f.role == FR_WAR_LEADER || f.role == FR_HIGH_PRIEST))
            f.role = FR_NONE;
    }
    for (Polity& o : state_.polities)
        if (o.overlord == p + 1) {
            o.overlord = 0;
            o.flags &= uint8_t(~PF_CLIENT);
        }
    // Successors: big towns it held may carry on as polities of their own.
    const uint32_t capital = po.capital, ruling = po.culture;
    const uint8_t level = po.level;
    const float stores = std::max(po.treasury, 0.0f), all = std::max(po.pop, 1.0f);   // (new realms move the polity list)
    std::vector<uint32_t> heirs;
    if (!conqueror1 && level >= 2) {
        const int32_t yr = int32_t(year());
        for (uint32_t s = 0; s < state_.settlements.size(); ++s) {
            const Settlement& st = state_.settlements[s];
            if (!st.alive || s == capital || st.cell >= state_.cell_owner.size() || state_.cell_owner[st.cell] != p + 1)
                continue;
            Rng rng(state_.seed, SYS_POLITY, uint64_t(s) * 31 + 5, uint64_t(yr - kStartYear));
            if (st.pop < 1500 || rng.uniform() > 0.3) continue;
            const uint32_t cu = cell_top_[st.cell] ? state_.groups.culture[cell_top_[st.cell] - 1] : ruling;
            const bool gov_ok = state_.governors.size() > s && state_.governors[s] &&
                                alive(state_.figures[state_.governors[s] - 1]) &&
                                state_.figures[state_.governors[s] - 1].role != FR_RULER &&
                                state_.figures[state_.governors[s] - 1].polity == p + 1;
            const uint32_t leader = gov_ok ? state_.governors[s] - 1
                                        : new_figure(cu, 0, yr - 25 - int32_t(rng.below(20)), 0, 0, 0, 0);
            state_.figures[leader].role = FR_NONE;
            if (state_.governors.size() > s) state_.governors[s] = 0;
            // It keeps the troops quartered in its province (or its town), the men its lands raise and its governor's own
            // retainers, and its share of the stores.
            const uint32_t k = province_at(p, s);
            const float people = k ? province_people(k - 1) : st.pop;
            float men = garrison(p, people), chest = stores * std::min(people / all, 1.0f);
            if (k) {
                const Province& pk = state_.provinces[k - 1];
                men += pk.levy;
                chest += std::max(pk.purse, 0.0f);
            }
            const uint32_t gorg = state_.figures[leader].org;
            if (gov_ok && gorg && state_.orgs[gorg - 1].ended == kAlive && state_.orgs[gorg - 1].kind == OK_HOUSEHOLD) {
                men += state_.orgs[gorg - 1].men;
                chest += std::max(state_.orgs[gorg - 1].wealth, 0.0f);
                state_.orgs[gorg - 1].men = state_.orgs[gorg - 1].wealth = 0;
            }
            const uint32_t sp = new_polity(cu, s, leader, p + 1, 3, {{ev, 1.0f}}, uint8_t(std::max(1, level - 1)));
            state_.polities[sp].army = men;
            state_.polities[sp].treasury = chest;
            heirs.push_back(sp);
        }
    }
    // Its land passes to the nearest of its successors (the satraps and generals who carve it up), to hold if they can;
    // with none, it is free until someone else's control reaches it.
    for (uint32_t c = 0; c < state_.cell_owner.size(); ++c)
        if (state_.cell_owner[c] == p + 1) {
            uint32_t to = 0;
            double best = 1e30;
            for (const uint32_t h : heirs)
                if (const double km = km_between(c, state_.polities[h].capital_cell); km < best) {
                    best = km;
                    to = h + 1;
                }
            state_.cell_owner[c] = to;
            state_.cell_control[c] = 0;
        }
}

// ------------------------------------------------------------------ the yearly round

void Simulation::polity_init() {
    const uint32_t n = world_.n;
    state_.cell_owner.assign(n, 0);
    state_.cell_control.assign(n, 0.0f);
    state_.raid_pressure.assign(n, 0.0f);
    state_.rule_years.assign(n, 0.0f);
}

// The year's politics are worked out on 1 January, and the borders they draw move on their days:
// a new realm's lands on the day it is founded, a fallen one's on the day it falls, the rest
// (growth, decline, conquest) on days spread through the year.
namespace {
float realm_get(const Polity& po, int f) {
    switch (f) {
        case RF_TREASURY: return po.treasury;
        case RF_ARMY: return po.army;
        case RF_LEGITIMACY: return po.legitimacy;
        case RF_ELITES: return po.elites;
        case RF_ADMIN: return po.admin;
        case RF_TAX: return po.tax;
        case RF_REACH: return po.reach;
        case RF_LEVEL: return float(po.level);
        case RF_POP: return po.pop;
        case RF_AREA: return po.area;
        default: return float(po.cells);
    }
}
void realm_set(Polity& po, int f, float v) {
    switch (f) {
        case RF_TREASURY: po.treasury = v; break;
        case RF_ARMY: po.army = std::max(v, 0.0f); break;
        case RF_LEGITIMACY: po.legitimacy = std::clamp(v, 0.0f, 1.0f); break;
        case RF_ELITES: po.elites = std::max(v, 0.0f); break;
        case RF_ADMIN: po.admin = std::clamp(v, 0.0f, 1.0f); break;
        case RF_TAX: po.tax = v; break;
        case RF_REACH: po.reach = v; break;
        case RF_LEVEL: po.level = uint8_t(std::clamp(int(std::lround(v)), 1, 3)); break;
        case RF_POP: po.pop = std::max(v, 0.0f); break;
        case RF_AREA: po.area = std::max(v, 0.0f); break;
        default: po.cells = uint32_t(std::max(0L, std::lround(v))); break;
    }
}
constexpr uint16_t kMonthStart[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
}  // namespace

void Simulation::realm_shift(uint32_t p, int field, float amount, uint32_t event) {
    if (!recording_shifts_ || p >= shift_np0_ || !event || amount == 0) return;
    shifts_scratch_.push_back({p, amount, state_.events[event - 1].day, uint8_t(field), 0});
}

void Simulation::apply_realm_changes(bool all) {
    auto& plans = state_.realm_plans;
    if (plans.empty()) return;
    const uint16_t today = uint16_t(day());
    if (all || today >= kDaysPerYear - 1) {   // the year's end: exactly as decided
        for (const RealmPlan& pl : plans)
            for (int f = 0; f < kRealmFields; ++f) realm_set(state_.polities[pl.polity], f, pl.target[f]);
        plans.clear();
        state_.realm_shifts.clear();
        return;
    }
    bool month = false;
    for (uint16_t m : kMonthStart) month |= m == today;
    bool shock = false;
    for (const RealmShift& s : state_.realm_shifts) shock |= s.day == today;
    if (!month && !shock) return;
    int months = 0;
    for (uint16_t m : kMonthStart) months += m <= today;
    // Shocks so far and in all, per plan and figure.
    std::vector<int32_t> plan_of(state_.polities.size(), -1);
    for (size_t i = 0; i < plans.size(); ++i) plan_of[plans[i].polity] = int32_t(i);
    std::vector<float> done(plans.size() * kRealmFields, 0.0f), total(plans.size() * kRealmFields, 0.0f);
    for (const RealmShift& s : state_.realm_shifts) {
        const int32_t i = plan_of[s.polity];
        if (i < 0) continue;
        total[size_t(i) * kRealmFields + s.field] += s.amount;
        if (s.day <= today) done[size_t(i) * kRealmFields + s.field] += s.amount;
    }
    for (size_t i = 0; i < plans.size(); ++i) {
        const RealmPlan& pl = plans[i];
        Polity& po = state_.polities[pl.polity];
        for (int f = 0; f < kRealmFields; ++f) {
            if (f == RF_POP || f == RF_AREA || f == RF_CELLS) continue;   // these follow the borders
            const size_t k = i * kRealmFields + size_t(f);
            const float rest = pl.target[f] - pl.start[f] - total[k];   // income, upkeep, drift: by the month
            float v = pl.start[f] + done[k] + rest * float(months) / 12.0f;
            if (f == RF_LEVEL) v = pl.start[f] + done[k];   // a rise or fall comes on its day, not by degrees
            realm_set(po, f, v);
        }
    }
}

void Simulation::polity_year() {
    const int32_t yr = int32_t(year());
    const uint32_t n = world_.n;
    apply_border_changes(true);   // whatever is left of last year's
    apply_realm_changes(true);
    build_cell_people();          // who lives where (as the raids saw it, a day ago)
    if (state_.cell_owner.size() != n) {
        state_.cell_owner.assign(n, 0);
        state_.cell_control.assign(n, 0.0f);
    }
    const std::vector<uint32_t> old_owner = state_.cell_owner;
    const std::vector<float> old_control = state_.cell_control;
    const size_t np0 = state_.polities.size(), nf0 = state_.figures.size();
    std::vector<uint32_t> old_ruler(np0);
    for (size_t p = 0; p < np0; ++p) old_ruler[p] = state_.polities[p].ruler;
    std::vector<uint8_t> old_role(nf0);
    for (size_t f = 0; f < nf0; ++f) old_role[f] = state_.figures[f].role;
    std::vector<float> start(np0 * kRealmFields);
    for (size_t p = 0; p < np0; ++p)
        for (int f = 0; f < kRealmFields; ++f) start[p * kRealmFields + size_t(f)] = realm_get(state_.polities[p], f);
    recording_shifts_ = true;
    shift_np0_ = np0;
    shifts_scratch_.clear();
    polity_year_core();
    recording_shifts_ = false;
    // A new ruler takes up the reins on the day of their accession (the latest this year, if several),
    // so until then the realm's page still shows the old one, dead or deposed as the chronicle tells.
    for (uint32_t p = 0; p < np0; ++p) {
        Polity& po = state_.polities[p];
        if (po.ruler == old_ruler[p] || !po.ruler || (po.flags & PF_ENDED)) continue;
        uint16_t day = 0;
        for (size_t i = state_.events.size(); i-- > 0;) {
            const Event& e = state_.events[i];
            if (e.year != yr) break;
            if (e.type == EV_RULER && e.culture2 == p && e.cell + 1 == po.ruler) { day = e.day; break; }
        }
        RulerChange rc;
        rc.polity = p;
        rc.ruler = po.ruler;
        rc.day = day;
        rc.new_fig = po.ruler;
        rc.new_role = state_.figures[po.ruler - 1].role;
        if (po.ruler - 1 < nf0) state_.figures[po.ruler - 1].role = old_role[po.ruler - 1];
        if (old_ruler[p] && old_ruler[p] - 1 < nf0) {
            rc.old_fig = old_ruler[p];
            rc.old_role = state_.figures[old_ruler[p] - 1].role;
            state_.figures[old_ruler[p] - 1].role = old_role[old_ruler[p] - 1];
        }
        po.ruler = old_ruler[p];
        state_.ruler_changes.push_back(rc);
    }
    std::stable_sort(state_.ruler_changes.begin(), state_.ruler_changes.end(),
                     [](const RulerChange& a, const RulerChange& b) { return a.day < b.day; });
    // Hold back each change of hands until its day.
    for (uint32_t c = 0; c < n; ++c) {
        const uint32_t now = state_.cell_owner[c], was = old_owner[c];
        if (now == was) continue;
        uint16_t day = 0;
        uint32_t ev = 0;
        if (now && state_.polities[now - 1].founded == yr) ev = state_.polities[now - 1].cause;
        if (!ev && was && state_.polities[was - 1].ended == yr) ev = find_event(EV_POLITY_ENDS, was - 1);
        if (ev && state_.events[ev - 1].year == yr) day = state_.events[ev - 1].day;
        else day = uint16_t(1 + Rng(state_.seed, SYS_DATES, 0x100000000ull + c, uint64_t(yr - kStartYear)).below(kDaysPerYear - 1));
        state_.border_changes.push_back({c, now, state_.cell_control[c], day, ev ? uint8_t(1) : uint8_t(0)});
        state_.cell_owner[c] = was;
        state_.cell_control[c] = old_control[c];
    }
    // Land is gained outward: a cell cannot change hands before the cells that join it to its new realm, so
    // a realm is never in pieces partway through the year. (Cells passing on a founding or a fall keep the day
    // of that event and are where the new land starts from.)
    {
        auto& bc = state_.border_changes;
        std::vector<int32_t> idx(n, -1);
        for (size_t k = 0; k < bc.size(); ++k) idx[bc[k].cell] = int32_t(k);
        // (day << 32 | change), smallest first
        std::priority_queue<uint64_t, std::vector<uint64_t>, std::greater<uint64_t>> dq;
        std::vector<uint8_t> fixed(bc.size(), 0);
        for (size_t k = 0; k < bc.size(); ++k) {
            const BorderChange& b = bc[k];
            if (!b.owner) continue;
            bool joined = b.pad != 0;   // dated by an event: a starting point
            for (int j = 0; j < world_.neighbour_count(b.cell) && !joined; ++j) {
                const int32_t m = world_.nbrs[6 * b.cell + j];
                joined = m >= 0 && old_owner[m] == b.owner && (idx[m] < 0 || bc[size_t(idx[m])].owner == b.owner);
            }
            if (joined) dq.push(uint64_t(b.day) << 32 | k);
        }
        std::vector<uint16_t> at(bc.size(), 0);
        while (!dq.empty()) {
            const uint64_t top = dq.top();
            dq.pop();
            const size_t k = size_t(top & 0xffffffffu);
            const uint16_t d = uint16_t(top >> 32);
            if (fixed[k]) continue;
            fixed[k] = 1;
            bc[k].day = std::max(bc[k].day, d);
            for (int j = 0; j < world_.neighbour_count(bc[k].cell); ++j) {
                const int32_t m = world_.nbrs[6 * bc[k].cell + j];
                if (m < 0 || idx[m] < 0) continue;
                const size_t q2 = size_t(idx[m]);
                if (fixed[q2] || bc[q2].owner != bc[k].owner) continue;
                dq.push(uint64_t(std::max(bc[q2].day, bc[k].day)) << 32 | q2);
            }
        }
        for (BorderChange& b : bc) b.pad = 0;
    }
    std::stable_sort(state_.border_changes.begin(), state_.border_changes.end(),
                     [](const BorderChange& a, const BorderChange& b) { return a.day < b.day; });
    // The realms' figures: what was decided is where each ends the year; today they stand where they were,
    // with what they hold under the borders still in force.
    const size_t np1 = state_.polities.size();   // (realms founded this year hold their land from its day)
    std::vector<float> held(np1 * 3, 0.0f);
    for (uint32_t c = 0; c < n; ++c) {
        const uint32_t o = state_.cell_owner[c];
        if (!o) continue;
        held[size_t(o - 1) * 3] += cell_people_[c];
        held[size_t(o - 1) * 3 + 1] += world_.area[c] * state_.land[c];
        held[size_t(o - 1) * 3 + 2] += 1;
    }
    std::vector<uint8_t> border_touched(np1, 0);   // (a realm that swaps a cell for a like one still moves)
    for (const BorderChange& bc : state_.border_changes) {
        if (bc.owner) border_touched[bc.owner - 1] = 1;
        if (const uint32_t o = state_.cell_owner[bc.cell]) border_touched[o - 1] = 1;
    }
    for (uint32_t p = 0; p < np1; ++p) {
        Polity& po = state_.polities[p];
        if ((po.flags & PF_ENDED) && po.ended != yr) continue;
        RealmPlan pl;
        pl.polity = p;
        bool moves = false;
        for (int f = 0; f < kRealmFields; ++f) {
            pl.target[f] = realm_get(po, f);
            pl.start[f] = f == RF_POP ? held[size_t(p) * 3] : f == RF_AREA ? held[size_t(p) * 3 + 1]
                        : f == RF_CELLS ? held[size_t(p) * 3 + 2]
                        : p < np0 ? start[size_t(p) * kRealmFields + size_t(f)] : pl.target[f];
            moves |= pl.start[f] != pl.target[f];
        }
        if (!moves && !border_touched[p]) continue;
        for (int f = 0; f < kRealmFields; ++f) realm_set(po, f, pl.start[f]);
        state_.realm_plans.push_back(pl);
    }
    state_.realm_shifts = shifts_scratch_;
    std::stable_sort(state_.realm_shifts.begin(), state_.realm_shifts.end(),
                     [](const RealmShift& a, const RealmShift& b) { return a.day < b.day; });
    apply_border_changes(false);   // those due today
    apply_realm_changes(false);
}

void Simulation::apply_border_changes(bool all) {
    const uint16_t today = uint16_t(day());
    auto& r = state_.ruler_changes;
    size_t j = 0;
    for (; j < r.size() && (all || r[j].day <= today); ++j) {
        const RulerChange& rc = r[j];
        state_.polities[rc.polity].ruler = rc.ruler;
        if (rc.new_fig) state_.figures[rc.new_fig - 1].role = rc.new_role;
        if (rc.old_fig) state_.figures[rc.old_fig - 1].role = rc.old_role;
    }
    r.erase(r.begin(), r.begin() + std::ptrdiff_t(j));
    auto& v = state_.border_changes;
    if (v.empty()) return;
    size_t k = 0;
    const bool moved = k < v.size();
    if (!all && cell_people_.size() != world_.n) build_cell_people();   // (after loading in mid-year)
    for (; k < v.size() && (all || v[k].day <= today); ++k) {
        const uint32_t c = v[k].cell, was = state_.cell_owner[c], now = v[k].owner;
        if (!all && was != now && c < cell_people_.size()) {   // what each realm holds follows its borders
            const float people = cell_people_[c], area = world_.area[c] * state_.land[c];
            if (was) {
                Polity& a = state_.polities[was - 1];
                a.pop = std::max(0.0f, a.pop - people);
                a.area = std::max(0.0f, a.area - area);
                a.cells = a.cells ? a.cells - 1 : 0;
            }
            if (now) {
                Polity& b = state_.polities[now - 1];
                b.pop += people;
                b.area += area;
                b.cells += 1;
            }
        }
        state_.cell_owner[c] = now;
        state_.cell_control[c] = v[k].control;
    }
    (void)moved;
    v.erase(v.begin(), v.begin() + std::ptrdiff_t(k));
}

void Simulation::polity_year_core() {
    const int32_t yr = int32_t(year());
    if (state_.governors.size() < state_.settlements.size()) state_.governors.resize(state_.settlements.size(), 0);
    if (state_.circumscription.size() < state_.settlements.size()) state_.circumscription.resize(state_.settlements.size(), -1.0f);
    compute_polity_mods();   // what each realm's knowledge does for it this year
    territory_year();
    provinces_year(yr);   // provinces: their land, holders and tenure (provinces.cpp), before what they pay
    roads_year(yr);       // roads to the provinces, made and kept (below)
    feudal_year(yr);      // knights' fees, castles, private war, custom (feudal.cpp)
    serfdom_year(yr);     // peasants bound to the soil (serfdom.cpp)
    economy_year(yr);
    trade_year(yr);   // (stage 1: goods move, but nothing depends on them yet)
    epidemic_year(yr);   // diseases: born, raging, endemic; along the roads of trade (epidemics.cpp)
    figures_year(yr);
    // No throne stays with the dead: whatever killed a ruler, the succession follows.
    for (uint32_t p = 0; p < state_.polities.size(); ++p) {
        const Polity& po = state_.polities[p];
        if (!(po.flags & PF_ENDED) && po.ruler && state_.figures[po.ruler - 1].died != kAlive)
            succession(p, state_.figures[po.ruler - 1].death_event);
    }
    court_year(yr);
    faith_year(yr);       // faiths: conversion, missionaries, rulers who convert (faith.cpp)
    unrest_year(yr);   // breakaways and risings (which may turn into wars, fought below)
    slavery_year(yr);  // the enslaved: freedom, flight, debt bondage, revolts, laws (slavery.cpp)
    tribes_year(yr);   // the tribes of the confederations: who belongs, who holds, who leaves (tribes.cpp)
    confederation_year(yr);   // herding clans unite under a war leader
    wars_year(yr);     // who declares war on whom
    mercs_year(yr);    // who hires soldiers for it, and what the idle companies do (mercenaries.cpp)
    war_year(yr);      // and this year's months of every war (war.cpp)
    if ((yr - kStartYear) % 10 == 0) formation_year(yr);
}

// Control by travel cost from the capital (design doc: "Control: the core mechanic").
// The cost of going overland from a cell to its k-th neighbour: climbing and rough ground cost more, a pass is
// eased, a navigable river carries one cheaply and a large one is hard to cross, and a made road speeds the way
// (never more than a river does).
float Simulation::way_cost(uint32_t a, uint32_t b, int k) const {
    const World& w = world_;
    float cst = 1.0f + std::fabs(float(std::max<int16_t>(w.elev[a], 0) - std::max<int16_t>(w.elev[b], 0))) / 800.0f +
                float(w.rugg[b]) / 1500.0f;
    const uint8_t f = w.eflg[size_t(w.nedg[6 * a + k])];
    if (f & 4) cst = std::min(cst, 1.5f);   // a pass
    float speed = 1.0f;
    if (a < state_.cell_road.size() && b < state_.cell_road.size())
        speed = 1.0f - float(pol_.road_speed) * std::min(state_.cell_road[a], state_.cell_road[b]);
    if (f & 2) speed = std::min(speed, 0.35f);   // along a navigable river
    else if (f & 1) cst += 0.3f;                 // across a large one
    return cst * speed;
}

// The shores a coastal cell reaches by sea, nearest first: cell << 4 | the sea cells crossed (1 .. sea_lane_cells).
const std::vector<uint32_t>& Simulation::sea_lanes(uint32_t c) {
    if (lanes_found_.size() != world_.n) {   // (not yet set up: a loaded save, before territory_year has run)
        lanes_.assign(world_.n, {});
        lanes_found_.assign(world_.n, 0);
    }
    if (lanes_found_[c]) return lanes_[c];
    lanes_found_[c] = 1;
    const World& w = world_;
    auto sea_cell = [&](uint32_t m) { return state_.land[m] < 0.5f && state_.ice[m] < 0.5f; };
    auto land = [&](uint32_t m) { return state_.land[m] >= 0.5f && state_.ice[m] < 0.5f; };
    if (lanes_seen_.size() != w.n) { lanes_seen_.assign(w.n, 0); lanes_stamp_ = 0; }
    const uint32_t stamp = ++lanes_stamp_;
    lanes_seen_[c] = stamp;
    std::vector<uint32_t> front{c}, next;
    std::vector<uint32_t>& out = lanes_[c];
    const int most = std::min(pol_.sea_lane_cells, 15);
    for (int h = 0; h <= most && !front.empty(); ++h) {   // h: sea cells crossed to reach the front
        next.clear();
        for (const uint32_t x : front)
            for (int k = 0; k < w.neighbour_count(x); ++k) {
                const int32_t m = w.nbrs[6 * x + k];
                if (m < 0 || lanes_seen_[m] == stamp) continue;
                lanes_seen_[m] = stamp;
                if (sea_cell(uint32_t(m))) {
                    if (h < most) next.push_back(uint32_t(m));
                } else if (h >= 1 && land(uint32_t(m)))
                    out.push_back(uint32_t(m) << 4 | uint32_t(h));
            }
        front.swap(next);
    }
    return out;
}

// How many days' march each cell lies from its realm's capital: along the cheapest way through the realm's own land
// (the travel costs of way_cost, each a neighbour's distance on flat ground; roads and rivers speed it) and, for a realm
// that sails, over its sea lanes. A cell it cannot reach so counts its straight-line distance, half again over.
void Simulation::realm_days(const std::vector<uint32_t>& owner) {
    const World& w = world_;
    const uint32_t n = w.n;
    if (step_km_ <= 0) {
        double sum = 0;
        uint64_t cnt = 0;
        for (uint32_t c = 0; c < n; ++c)
            for (int k = 0; k < w.neighbour_count(c); ++k)
                if (const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)]; m >= 0) {
                    sum += km_between(c, uint32_t(m));
                    ++cnt;
                }
        step_km_ = cnt ? sum / double(cnt) : 100.0;
    }
    cell_days_.assign(n, -1.0f);
    days_owner_ = owner;
    auto land = [&](uint32_t c) { return state_.land[c] >= 0.5f && state_.ice[c] < 0.5f; };
    const float per = float(step_km_ / pol_.march_km);   // days for one unit of travel cost
    using Item = std::pair<float, uint32_t>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> q;
    std::vector<float> sea(state_.polities.size(), 0.0f);
    for (uint32_t p = 0; p < state_.polities.size(); ++p) {
        const Polity& po = state_.polities[p];
        if (po.flags & PF_ENDED) continue;
        sea[p] = polity_mod(p, TE_SEA);
        const uint32_t c = po.capital_cell;
        if (c < n && owner[c] == p + 1) {
            cell_days_[c] = 0;
            q.push({0.0f, c});
        }
    }
    std::vector<uint8_t> done(n, 0);
    while (!q.empty()) {
        const auto [dd, c] = q.top();
        q.pop();
        if (done[c]) continue;
        done[c] = 1;
        const uint32_t o = owner[c];
        bool coast = false;
        auto go = [&](uint32_t m, float nd) {
            if (done[m] || owner[m] != o) return;
            if (cell_days_[m] >= 0 && cell_days_[m] <= nd) return;
            cell_days_[m] = nd;
            q.push({nd, m});
        };
        for (int k = 0; k < w.neighbour_count(c); ++k) {
            const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
            if (m < 0) continue;
            if (!land(uint32_t(m))) { coast = coast || state_.ice[m] < 0.5f; continue; }
            go(uint32_t(m), dd + per * way_cost(c, uint32_t(m), k));
        }
        if (coast && o && sea[o - 1] >= float(pol_.sea_lane_skill)) {
            const float hop = float(pol_.sea_lane_hop) / sea[o - 1];
            for (const uint32_t e : sea_lanes(c))
                go(e >> 4, dd + per * (hop * float(e & 15u) + float(pol_.sea_lane_landing)));
        }
    }
}

float Simulation::capital_days(uint32_t cell, uint32_t p) const {
    const Polity& po = state_.polities[p];
    if (cell < cell_days_.size() && days_owner_[cell] == p + 1 && cell_days_[cell] >= 0) return cell_days_[cell];
    return float(1.5 * km_between(cell, po.capital_cell) / pol_.march_km);
}

// What carrying grain from each cell to its realm's capital costs, as a share of the grain's worth (PolityParams::
// haul_land): the cheapest way through the realm's own land, down or up its navigable rivers, and over its sea lanes if
// it sails. A cell it cannot reach so pays the land rate over its straight-line distance, half again over.
void Simulation::realm_haul(std::vector<float>& lost) {
    const World& w = world_;
    const uint32_t n = w.n;
    const std::vector<uint32_t>& owner = state_.cell_owner;
    if (step_km_ <= 0) realm_days(owner);   // (the mean distance between cells)
    lost.assign(n, -1.0f);
    auto land = [&](uint32_t c) { return state_.land[c] >= 0.5f && state_.ice[c] < 0.5f; };
    using Item = std::pair<float, uint32_t>;
    std::priority_queue<Item, std::vector<Item>, std::greater<Item>> q;
    std::vector<float> sea(state_.polities.size(), 0.0f);
    for (uint32_t p = 0; p < state_.polities.size(); ++p) {
        const Polity& po = state_.polities[p];
        if (po.flags & PF_ENDED) continue;
        sea[p] = polity_mod(p, TE_SEA);
        if (po.capital_cell < n && owner[po.capital_cell] == p + 1) {
            lost[po.capital_cell] = 0;
            q.push({0.0f, po.capital_cell});
        }
    }
    const float km = float(step_km_), L = float(pol_.haul_land);
    std::vector<uint8_t> done(n, 0);
    while (!q.empty()) {
        const auto [dd, c] = q.top();
        q.pop();
        if (done[c]) continue;
        done[c] = 1;
        if (dd >= 1.0f) continue;   // (nothing left of it to carry further)
        const uint32_t o = owner[c];
        bool coast = false;
        auto go = [&](uint32_t m, float nd) {
            if (done[m] || owner[m] != o || (lost[m] >= 0 && lost[m] <= nd)) return;
            lost[m] = nd;
            q.push({nd, m});
        };
        for (int k = 0; k < w.neighbour_count(c); ++k) {
            const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
            if (m < 0) continue;
            if (!land(uint32_t(m))) { coast = coast || state_.ice[m] < 0.5f; continue; }
            const uint8_t f = w.eflg[size_t(w.nedg[6 * c + k])];
            float rate = L;
            if (f & 2)   // (grain goes from m toward the capital at c: downriver if c lies lower)
                rate = L * float(w.elev[c] <= w.elev[uint32_t(m)] ? pol_.haul_down : pol_.haul_up);
            go(uint32_t(m), dd + rate * float(km_between(c, uint32_t(m))));
        }
        if (coast && o && sea[o - 1] >= float(pol_.sea_lane_skill))
            for (const uint32_t e : sea_lanes(c))
                go(e >> 4, dd + L * float(pol_.haul_sea) * km * float((e & 15u) + 1));
    }
    for (uint32_t c = 0; c < n; ++c)
        if (lost[c] < 0 && owner[c] && !(state_.polities[owner[c] - 1].flags & PF_ENDED))
            lost[c] = float(1.5 * L * km_between(c, state_.polities[owner[c] - 1].capital_cell));
    for (float& v : lost) v = std::clamp(v, 0.0f, 1.0f);
}

float Simulation::reach_share(uint32_t cell, uint32_t p) const {
    return float(1.0 / (1.0 + capital_days(cell, p) / pol_.campaign_days));
}

void Simulation::territory_year() {
    const World& w = world_;
    const uint32_t n = w.n;
    const std::vector<uint32_t> was = state_.cell_owner;   // (who held what until today, conquests included)
    realm_days(was);
    std::fill(state_.cell_owner.begin(), state_.cell_owner.end(), 0u);
    std::fill(state_.cell_control.begin(), state_.cell_control.end(), 0.0f);
    if (dist_.size() != n) dist_.assign(n, 1e30f);
    auto land = [&](uint32_t c) { return state_.land[c] >= 0.5f && state_.ice[c] < 0.5f; };
    auto cost = [&](uint32_t a, uint32_t b, int k) -> float { return way_cost(a, b, k); };
    // All realms grow at once, the strongest claim on a cell first, and only through land they have already
    // claimed: a realm's rule runs out from its capital across its own land, so it can never reach past a
    // neighbour to hold land behind it. Control falls off with the cost of the way, and is weaker over people of
    // another tongue. Every capital belongs to its own polity, whoever else's control reaches it.
    // A kingdom's or state's towns hold their own country too (the satraps, the commanderies, the garrisons): each
    // town it held until today rules the land around it as strongly as its holder can, an appointed governor in a
    // realm with the officials to run him most, a fief less, a town lately taken and not yet a province least, and
    // all of them less the farther they lie from the capital, and a kingdom's less than a state's. They rule less firmly than the heartland, so it is
    // they that break away (below). So what a realm conquers it keeps until it loses it. base: the strength at the
    // claim's source.
    struct Claim {
        float ctl, d, base;
        uint32_t cell, p;
    };
    auto later = [](const Claim& a, const Claim& b) {   // (a total order: the same on every computer)
        if (a.ctl != b.ctl) return a.ctl < b.ctl;
        if (a.d != b.d) return a.d > b.d;
        if (a.cell != b.cell) return a.cell > b.cell;
        if (a.p != b.p) return a.p > b.p;
        return a.base < b.base;
    };
    std::priority_queue<Claim, std::vector<Claim>, decltype(later)> q(later);
    const uint32_t np = uint32_t(state_.polities.size());
    std::vector<float> reach(np, 0), dmax(np, 0);
    std::vector<uint32_t> fam(np, 0);
    std::vector<uint8_t> nomads(np, 0);   // a confederation holds only the herders' land
    std::vector<float> sea(np, 0);        // seafaring: a realm that sails carries its rule over the sea (sea lanes)
    for (uint32_t p = 0; p < np; ++p) nomads[p] = (state_.polities[p].flags & (PF_NOMAD | PF_ENDED)) == PF_NOMAD;
    for (uint32_t p = 0; p < np; ++p) {
        const Polity& po = state_.polities[p];
        if (po.flags & PF_ENDED) continue;
        reach[p] = std::max(0.2f, po.reach);
        sea[p] = polity_mod(p, TE_SEA);
        dmax[p] = reach[p] * 1.9f;   // exp(-1.9) = 0.15, the edge of rule
        fam[p] = state_.cultures[po.culture].language < state_.languages.size()
                     ? state_.languages[state_.cultures[po.culture].language].family : 0;
        state_.cell_owner[po.capital_cell] = p + 1;
        state_.cell_control[po.capital_cell] = 1.0f;
        q.push({1.0f, 0.0f, 1.0f, po.capital_cell, p});
    }
    {
        std::vector<float> held(state_.settlements.size(), 0.0f);   // the strength of each town's own rule
        for (const Province& pr : state_.provinces) {
            if (!pr.polity || pr.town >= held.size()) continue;
            const float officials = std::min(1.0f, float(admin_capacity(pr.polity - 1)));
            const float tenure = pr.tenure == TEN_APPOINTED ? 1.0f : pr.tenure == TEN_SERVICE ? 0.85f : 0.7f;
            held[pr.town] = float(pol_.seat_rule + pol_.seat_rule_admin * officials) * tenure;
        }
        for (uint32_t s = 0; s < state_.settlements.size(); ++s) {
            const Settlement& st = state_.settlements[s];
            if (!st.alive || !was[st.cell]) continue;
            const uint32_t p = was[st.cell] - 1;
            const Polity& po = state_.polities[p];
            if ((po.flags & (PF_ENDED | PF_NOMAD)) || po.level < 2 || po.capital == s) continue;
            const float far = reach_share(st.cell, p);
            const float ctl = std::max(held[s], float(pol_.garrison_rule)) * far * float(po.level >= 3 ? 1.0 : pol_.kingdom_seat_rule);
            if (ctl >= kHeldControl) q.push({ctl, 0.0f, ctl, st.cell, p});
        }
    }
    std::vector<float> best(n, 0.0f);
    std::vector<uint8_t> done(n, 0);
    if (lanes_land_ != state_.land || lanes_ice_ != state_.ice) {   // (the coast has changed: find the lanes afresh)
        lanes_.assign(n, {});
        lanes_found_.assign(n, 0);
        lanes_land_ = state_.land;
        lanes_ice_ = state_.ice;
    }
    while (!q.empty()) {
        const Claim cl = q.top();
        q.pop();
        const uint32_t c = cl.cell, p = cl.p;
        if (done[c]) continue;
        if (state_.cell_owner[c] && state_.cell_owner[c] != p + 1) continue;   // (someone else's capital)
        done[c] = 1;
        state_.cell_owner[c] = p + 1;
        state_.cell_control[c] = std::max(state_.cell_control[c], cl.ctl);
        // A claim on m by way of a cost nd from the claim's source.
        auto claim = [&](uint32_t m, float nd) {
            if (nd > dmax[p]) return;
            float ctl = cl.base * dm::exp(-nd / reach[p]);
            if (cell_top_[m]) {
                const uint32_t cu = state_.groups.culture[cell_top_[m] - 1];
                if (cu != state_.polities[p].culture) {
                    const uint32_t l = state_.cultures[cu].language;
                    ctl *= l < state_.languages.size() && state_.languages[l].family == fam[p] ? 0.9f : 0.75f;
                }
            }
            if (ctl < kHeldControl || ctl <= best[m]) return;
            best[m] = ctl;
            q.push({ctl, nd, cl.base, m, p});
        };
        bool coast = false;
        for (int k = 0; k < w.neighbour_count(c); ++k) {
            const int32_t m = w.nbrs[6 * c + k];
            if (m < 0) continue;
            if (!land(uint32_t(m))) { coast = coast || state_.ice[m] < 0.5f; continue; }
            if (done[m]) continue;
            if (nomads[p] && (!cell_top_[m] || state_.groups.livelihood[cell_top_[m] - 1] != LV_HERDING)) continue;
            if (nomads[p]) {   // (and only its own tribes' grazing: a tribe on its own, or another's, is not its land)
                const uint32_t tr = state_.groups.tribe[cell_top_[m] - 1];
                if (tr && state_.tribes[tr - 1].polity != p + 1 && state_.orgs[state_.tribes[tr - 1].org].ended == kAlive) continue;
            }
            claim(uint32_t(m), cl.d + cost(c, uint32_t(m), k));
        }
        // Sea lanes: from a coast a realm that sails reaches over the sea to other shores (the sea itself is no one's),
        // the farther and more cheaply the better its ships; a shore it reaches is held as land reached overland is.
        if (coast && !nomads[p] && sea[p] >= float(pol_.sea_lane_skill)) {
            const float hop = float(pol_.sea_lane_hop) / sea[p];
            const int hops = std::min(pol_.sea_lane_cells, int((dmax[p] - cl.d - float(pol_.sea_lane_landing)) / hop));
            for (const uint32_t e : sea_lanes(c)) {
                const int h = int(e & 15u);
                if (h > hops) break;   // (in order of the sea crossed)
                const uint32_t m = e >> 4;
                if (!done[m]) claim(m, cl.d + hop * float(h) + float(pol_.sea_lane_landing));
            }
        }
    }
    // What each holds.
    for (Polity& po : state_.polities) {
        po.pop = 0;
        po.area = 0;
        po.cells = 0;
    }
    for (uint32_t c = 0; c < n; ++c) {
        const uint32_t o = state_.cell_owner[c];
        if (!o) continue;
        Polity& po = state_.polities[o - 1];
        po.pop += cell_people_[c];
        po.area += w.area[c] * state_.land[c];
        po.cells += 1;
    }
    for (Polity& po : state_.polities) po.peak_pop = std::max(po.peak_pop, po.pop);
    // Tradition of rule: grows where a polity holds the land firmly, fades slowly elsewhere.
    if (state_.rule_years.size() != n) state_.rule_years.assign(n, 0.0f);
    const float decay = float(pol_.tradition_decay);
    for (uint32_t c = 0; c < n; ++c) {
        const uint32_t o = state_.cell_owner[c];
        if (o && state_.cell_control[c] >= kCoreControl) state_.rule_years[c] += state_.polities[o - 1].level >= 2 ? 2.0f : 1.0f;
        else state_.rule_years[c] *= decay;
    }
}

void Simulation::economy_year(int32_t yr) {
    const World& w = world_;
    const PolityParams& P = pol_;
    const size_t np = state_.polities.size();
    std::vector<float> income(np, 0.0f), slaves(np, 0.0f), prov_rev(state_.provinces.size(), 0.0f);
    std::vector<float> cell_rev(state_.fees.empty() ? 0 : w.n, 0.0f);   // (what each fee's land pays: feudal.cpp)
    std::vector<float> church(np, 0.0f);   // what the temples' lands pay them (faith.cpp)
    std::unordered_map<uint64_t, std::pair<float, float>> faithful;   // polity << 32 | religion + 1: its followers' farmers, and all of them
    // What the faithful owe their priests, per farmer (a tithe) or per believer (offerings): by realm and faith.
    std::unordered_map<uint64_t, std::pair<float, float>> owe_priests;
    for (const uint32_t og_k : living_orgs())
        if (const Organization& og = state_.orgs[og_k]; og.kind == OK_PRIESTHOOD && og.ended == kAlive && og.polity && og.polity <= np &&
                                                         !(state_.polities[og.polity - 1].flags & PF_ENDED)) {
            const float relig = state_.culture_traits[size_t(state_.polities[og.polity - 1].culture) * kTraits + T_RELIGIOSITY];
            const bool levied = og.religion && og.religion <= state_.religions.size() &&
                                state_.religions[og.religion - 1].doctrine[DO_HIERARCHY] > 30 && og.status == OS_SANCTIONED;
            owe_priests[uint64_t(og.polity - 1) << 32 | og.religion] =
                levied ? std::pair{kTithe * 0.5f * (1.0f + relig), 0.0f} : std::pair{0.0f, float(P.alms) * 0.5f * (1.0f + relig)};
        }
    // Everything owed is food out of the harvests (population.cpp takes it at next year's threshing); what is counted in
    // is what the cell paid at the last.
    const bool have_paid = state_.cell_paid.size() == w.n;
    state_.cell_dues.assign(w.n, 0.0f);
    state_.cell_dues_bond.assign(w.n, 0.0f);
    std::vector<float> haul;
    realm_haul(haul);
    state_.cell_dole.assign(w.n, 0.0f);
    state_.cell_dole_room.assign(w.n, 0.0f);
    std::vector<double> grain_at(np, 0.0), grain_all(np, 0.0);   // the realm's dues, as they would arrive at the capital
    std::vector<double> food_in(np, 0.0);   // all it collects in food (dues, the enslaved's yield, the serfs' labour)
    for (uint32_t c = 0; c < w.n; ++c) {
        const uint32_t o = state_.cell_owner[c];
        if (!o || cell_tilled_[c] <= 0) continue;
        const float pf = have_paid ? state_.cell_paid[c] : 1.0f;
        const float ctl = state_.cell_control[c];
        const float tier = ctl >= kCoreControl ? 1.0f : ctl >= kProvinceControl ? 0.6f : 0.3f;
        const float bond = c < cell_bond_.size() ? std::min(cell_bond_[c], cell_tilled_[c]) : 0.0f, free = cell_tilled_[c] - bond;
        // (dues are food out of the harvests; the treasury counts them in soldier-years: PolityParams::soldier_pay)
        const float take = cell_tilled_[c] * float(P.income_rate) * tier, pay = float(P.soldier_pay);
        income[o - 1] += take * pf / pay;
        grain_all[o - 1] += take * pf;
        grain_at[o - 1] += take * pf * (1.0f - haul[c]);
        // The enslaved yield their masters far more than a free farmer pays in dues: the surplus of the estates and
        // workshops of the great families, which the realm shares in.
        const float sl = bond > 0 ? bond * kSlaveYield * tier : 0.0f;
        slaves[o - 1] += sl * pf / pay;
        // Serfs work their lord's demesne on top of their dues (serfdom.cpp): their land yields its holder more.
        const float sv = serf_share(c);
        const float sd = sv > 0 ? sv * free * kSerfYield * tier : 0.0f;
        income[o - 1] += sd * pf / pay;
        if (c < state_.cell_church.size() && state_.cell_church[c] > 0)
            church[o - 1] += state_.cell_church[c] * take * pf / pay;
        if (c < state_.cell_province.size() && state_.cell_province[c])   // (what each province pays: provinces.cpp)
            prov_rev[state_.cell_province[c] - 1] += (take + sl + sd) * pf / pay;
        if (!cell_rev.empty()) cell_rev[c] = (take + sl + sd) * pf / pay;
        food_in[o - 1] += (take + sl + sd) * pf;
        float priests = 0;
        if (cell_top_[c]) {   // (who the land's people pray with: their priests' tithes, below)
            const uint64_t key = uint64_t(o - 1) << 32 | (state_.groups.faith[cell_top_[c] - 1] + 1);
            auto& fr = faithful[key];
            const float people = c < cell_people_.size() ? cell_people_[c] : 0.0f;
            fr.first += free * pf;   // (their harvests: about a person-year of food a farmer)
            fr.second += people * pf;
            if (const auto it = owe_priests.find(key); it != owe_priests.end()) priests = it->second.first * free + it->second.second * people;
        }
        if (free > 0) state_.cell_dues[c] = (take * free / cell_tilled_[c] + sd + priests) / free;
        if (bond > 0) state_.cell_dues_bond[c] = (take * bond / cell_tilled_[c] + sl) / bond;
    }
    for (uint32_t p = 0; p < np; ++p) income[p] += slaves[p];
    // What the crown collects is eaten where it is spent: by its soldiers, officials, servants and the craftsmen and
    // labourers it pays, who live in its towns. It goes back to the realm's towns as food, by their people (a province's
    // dues mostly kept and spent in the province: no haul), and is room for those who come to live on it (population.cpp).
    {
        const auto& S = state_.settlements;
        std::vector<double> town_pop(np, 0.0);
        for (const Settlement& st : S)
            if (st.alive && st.cell < w.n && state_.cell_owner[st.cell]) town_pop[state_.cell_owner[st.cell] - 1] += st.pop;
        for (const Settlement& st : S) {
            if (!st.alive || st.cell >= w.n || !state_.cell_owner[st.cell]) continue;
            const uint32_t o = state_.cell_owner[st.cell] - 1;
            if (town_pop[o] <= 0 || food_in[o] <= 0) continue;
            const float f = float(food_in[o] * st.pop / town_pop[o]);
            state_.cell_dole[st.cell] += f;
            state_.cell_dole_room[st.cell] += f;
        }
    }
    // The temples' lands pay the priesthood of the realm's faith, not the crown.
    for (const uint32_t og_k : living_orgs())
        if (Organization& og = state_.orgs[og_k]; true)
        if (og.kind == OK_PRIESTHOOD && og.ended == kAlive && og.polity && og.polity <= np && church[og.polity - 1] > 0 &&
            og.polity - 1 < state_.polity_faith.size() && og.religion == state_.polity_faith[og.polity - 1]) {
            og.wealth += church[og.polity - 1];
            og.earned += church[og.polity - 1];
            income[og.polity - 1] -= church[og.polity - 1];
            church[og.polity - 1] = 0;
        }
    state_.slave_income.assign(np, 0.0f);
    for (uint32_t p = 0; p < np; ++p) state_.slave_income[p] = slaves[p] * state_.polities[p].tax * (1.0f + polity_mod(p, TE_INCOME));
    for (uint32_t p = 0; p < np; ++p) income[p] *= state_.polities[p].tax * (1.0f + polity_mod(p, TE_INCOME));   // harder taxes, more taken
    // Tithes: a faith with an ordered priesthood levies a tenth of its followers' harvests, paid on top of the crown's
    // dues and as fully as they are devout; a looser faith, or a priesthood out of favour, gets what is freely given.
    // (The farmer's harvest is about a person-year of food: the crown's take is a thirtieth of it.)
    for (const uint32_t og_k : living_orgs())
        if (Organization& og = state_.orgs[og_k]; og.kind == OK_PRIESTHOOD && og.ended == kAlive && og.polity && og.polity <= np) {
            const uint32_t p = og.polity - 1;
            if (state_.polities[p].flags & PF_ENDED) continue;
            const auto it = faithful.find(uint64_t(p) << 32 | og.religion);
            if (it == faithful.end()) continue;
            const float relig = state_.culture_traits[size_t(state_.polities[p].culture) * kTraits + T_RELIGIOSITY];
            const bool levied = og.religion && og.religion <= state_.religions.size() &&
                                state_.religions[og.religion - 1].doctrine[DO_HIERARCHY] > 30 && og.status == OS_SANCTIONED;
            const float given = levied ? kTithe * 0.5f * (1.0f + relig) * it->second.first
                                       : float(P.alms) * 0.5f * (1.0f + relig) * it->second.second;
            og.wealth += given;
            og.earned += given;
        }
    // The holders of provinces keep part of what their land pays, by their tenure; those who hold for service or by
    // birth raise men with it, who march for the king as far as their lords are loyal (provinces.cpp).
    // Knights keep half of what their fees pay, and raise men with it for their lord (feudal.cpp): it comes out of what the
    // fee's land pays its province (or the crown, in its domain). Lords at private war send the king no one.
    levies_.assign(np, 0.0f);
    court_pay_.assign(np, 0.0f);
    std::vector<float> to_knights(state_.provinces.size(), 0.0f);
    for (Province& pr : state_.provinces) pr.knights = 0;
    for (Fee& fe : state_.fees) {
        if (!fe.province) continue;
        Province& pr = state_.provinces[fe.province - 1];
        if (!pr.polity) {   // (its province broke away this year)
            fe.province = 0;
            continue;
        }
        const uint32_t p = pr.polity - 1;
        fe.men = kFeeShare * fe.share * cell_rev[fe.cell] * state_.polities[p].tax * (1.0f + polity_mod(p, TE_INCOME));
        pr.knights += fe.men;
        const uint32_t at = state_.cell_province[fe.cell];
        if (at) to_knights[at - 1] += fe.men;
        else income[p] -= fe.men;
    }
    for (uint32_t k = 0; k < state_.provinces.size(); ++k) {
        Province& pr = state_.provinces[k];
        if (!pr.polity) continue;
        const uint32_t p = pr.polity - 1;
        pr.revenue = prov_rev[k] * state_.polities[p].tax * (1.0f + polity_mod(p, TE_INCOME));
        pr.kept = std::max(0.0f, pr.revenue - to_knights[k]) * kKeptShare[pr.tenure];
        income[p] -= pr.kept + to_knights[k];
        pr.levy = (pr.tenure == TEN_APPOINTED ? 0.0f : 0.6f * pr.kept) + pr.knights;
        pr.purse = 0.95f * pr.purse + (pr.tenure == TEN_APPOINTED ? 0.1f : 0.4f) * pr.kept;
        if (!pr.war) levies_[p] += pr.levy * std::clamp((pr.loyalty - 0.2f) / 0.5f, 0.0f, 1.0f);
    }
    // The armed retainers of the realm's great houses and governors march with the king as far as they are loyal
    // (court.cpp: org_means). (A warrior band's men are the crown's own; temple guards, a sect's and a merchant house's
    // stay to guard their own; a company is hired, a tribe follows its confederation.)
    for (const uint32_t og_k : living_orgs())
        if (const Organization& og = state_.orgs[og_k]; og.ended == kAlive && og.polity && og.polity <= np && og.men > 0 &&
                                                         (og.kind == OK_NOBLE_HOUSE || og.kind == OK_HOUSEHOLD))
            levies_[og.polity - 1] += og.men * std::clamp((og.loyalty - 0.2f) / 0.5f, 0.0f, 1.0f);
    income_ = income;
    // Hunger in the land this year costs a ruler (unless they feed the hungry).
    std::vector<uint32_t> famine(np, 0);
    for (size_t k = state_.events.size(); k-- > 0;) {
        const Event& e = state_.events[k];
        if (e.year < yr - 1) break;   // (famines are logged on the last day of the year before)
        if (e.type == EV_FAMINE && e.cell < w.n && state_.cell_owner[e.cell] && e.amount >= 100) famine[state_.cell_owner[e.cell] - 1] = uint32_t(k) + 1;
    }
    // Tribute flows up.
    std::vector<float> tribute_in(np, 0.0f);
    for (uint32_t p = 0; p < np; ++p) {
        const Polity& po = state_.polities[p];
        if ((po.flags & PF_ENDED) || !po.overlord) continue;
        tribute_in[po.overlord - 1] += income[p] * float(P.tribute_share) * ((state_.polities[po.overlord - 1].flags & PF_NOMAD) ? 0.35f : 1.0f);
    }
    for (uint32_t p = 0; p < np; ++p) {
        Polity& po = state_.polities[p];
        if (po.flags & PF_ENDED) continue;
        const Figure* ruler = po.ruler ? &state_.figures[po.ruler - 1] : nullptr;
        const float* t = &state_.culture_traits[size_t(po.culture) * kTraits];
        float in = income[p] + tribute_in[p];
        if (po.overlord) in -= income[p] * float(P.tribute_share) * ((state_.polities[po.overlord - 1].flags & PF_NOMAD) ? 0.35f : 1.0f);
        if (po.flags & PF_NOMAD) {
            // Every herdsman is a warrior and feeds himself; the leader's store is plunder and tribute, and he
            // must keep handing it out to hold the clans.
            // A leader who hands out an empire's wealth draws warriors from far beyond his own clans (Barfield's
            // shadow empires): the richer his store against what the herds give, the larger his following.
            const float wealth = std::clamp(po.treasury / (income[p] + 50.0f), 0.0f, 3.0f);
            const float target = 0.1f * po.pop * (1.0f + 0.5f * std::max(0.0f, t[T_MARTIAL])) * (1.0f + 0.15f * wealth);
            po.army += 0.3f * (target - po.army);
            po.army = std::max(po.army, 0.0f);
            po.treasury = 0.75f * std::max(po.treasury, 0.0f) + 0.1f * income[p] + tribute_in[p];
        } else {
            const float target = income[p] * (0.35f + 0.25f * t[T_MARTIAL]) + tribute_in[p] * 0.3f + levies_[p];
            po.army += 0.15f * (target - po.army);
            po.army = std::max(po.army, 0.0f);
            court_pay_[p] = 0.1f * po.level * std::max(income[p], 0.0f);   // offices, stipends and gifts (shared out: org_means)
            po.treasury += in - std::max(0.0f, po.army - levies_[p]) - 0.1f * po.level * income[p];   // (the lords pay their own men)
            // Grain for the capital (PolityParams::annona_share): a state feeds its capital's people beyond what its
            // own fields give, as far as its treasury and the haul allow. The grain arrives at the share of its worth
            // the realm's dues keep on the way (the realm's own provinces by its roads, rivers and seas). What it could
            // afford to ship is room the city offers newcomers: cities grew by those who came to be fed.
            const uint32_t c0 = po.capital_cell;
            if (po.level >= 3 && c0 < w.n && po.treasury > 0 && grain_all[p] > 0 && c0 < state_.cell_crowd.size()) {
                const float arrive = float(grain_at[p] / grain_all[p]);
                const float people = cell_people_[c0], u = state_.cell_crowd[c0];
                const float fields = u > 0 ? people / u : people;   // (what its own land feeds)
                if (arrive > 0.01f) {   // (in food: the treasury's soldier-years times their pay)
                    const float pay = float(P.soldier_pay);
                    const float afford = std::min(float(P.annona_share) * std::max(income[p], 0.0f), po.treasury) * pay * arrive;
                    const float need = std::min(std::max(0.0f, 1.25f * people - fields - state_.cell_dole[c0]), afford);
                    state_.cell_dole_room[c0] += afford;
                    state_.cell_dole[c0] += need;
                    po.treasury -= need / arrive / pay;
                }
            }
        }
        po.treasury = std::min(po.treasury, 5.0f * std::max(income[p], 1.0f) + 2.0f * tribute_in[p]);
        Rng rng(state_.seed, SYS_POLITY, uint64_t(p) * 7 + 2, uint64_t(yr - kStartYear));
        if (po.treasury < -0.5f * std::max(income[p], 1.0f)) {   // fiscal collapse: unpaid warriors leave
            Event e;
            e.year = yr;
            e.type = EV_FISCAL_CRISIS;
            e.culture2 = p;
            // (as many paid men as it owes a year's pay to: a warrior costs a person-year of food)
            const float unpaid = std::min(std::max(0.0f, po.army - levies_[p]), -po.treasury);
            e.amount = unpaid;
            const uint32_t ev = log_event(e, legitimacy_causes(p));
            realm_shift(p, RF_ARMY, -unpaid, ev);
            realm_shift(p, RF_TREASURY, -std::min(po.treasury, 0.0f) - std::max(po.treasury, 0.0f), ev);
            po.army -= unpaid;
            po.treasury = 0;
            po.legitimacy -= 0.06f;
            add_legitimacy_cause(p, ev, 0.06f);
        }
        // Legitimacy drifts toward what the polity can sustain: hierarchy sticks where people cannot
        // leave; a young dynasty's cohesion fades over the generations (Ibn Khaldun's asabiyya);
        // prosperity, priests and a ruler's charm help. Shocks (famine, defeat, crises) knock it down.
        const uint32_t cap = po.capital;
        const float circ = cap < state_.circumscription.size() ? std::max(0.0f, state_.circumscription[cap]) : 0.3f;
        const float cohesion = po.house ? dm::exp(-float(yr - state_.orgs[po.house - 1].founded) / 180.0f) : 0.5f;
        float leg_target = 0.3f + 0.25f * circ + 0.15f * cohesion;
        if (po.level == 1) leg_target -= 0.4f * (1.0f - circ);   // in open land, followers drift off
        leg_target -= 0.3f * (po.tax - 1.0f);                       // heavy taxes are resented
        po.admin *= 1.0f - 0.004f / (1.0f + polity_mod(p, TE_ADMIN));   // reforms wear off (half in ~170 years; slower with records)
        if (ruler) leg_target += (float(ruler->talent[TL_CHARISMA]) / 255.0f - 0.15f) * 0.3f;
        if (po.treasury > 2.0f * income[p] && income[p] > 0) leg_target += 0.08f;
        else if (po.treasury < 0) leg_target -= 0.1f;
        // A court well supplied with luxuries (gold, lapis, amber...) displays its ruler's greatness; one starved of
        // them looks poor (trade.cpp measures it at the capital's market).
        if (p < state_.court_luxury.size()) leg_target += 0.06f * state_.court_luxury[p];
        if (po.flags & PF_NOMAD)   // the clans follow a leader who brings them plunder
            leg_target = 0.2f + 0.35f * std::clamp(po.treasury / (2.0f * income[p] + 50.0f), 0.0f, 1.0f) +
                         (ruler ? (float(ruler->talent[TL_CHARISMA]) / 255.0f - 0.15f) * 0.3f : 0.0f);
        // Priests of the ruler's own faith uphold him; those of another undermine him (faith.cpp). A ruler of a faith
        // few of his people share stands on little.
        const uint32_t pfaith = p < state_.polity_faith.size() ? state_.polity_faith[p] : 0;
        for (const uint32_t o_k : living_orgs())
            if (const Organization& o = state_.orgs[o_k]; true)
            if (o.polity == p + 1 && o.ended == kAlive && o.kind == OK_PRIESTHOOD)
                leg_target += (!pfaith || !o.religion || o.religion == pfaith) ? 0.15f * o.power * o.loyalty : -0.1f * o.power;
        if (p < state_.realm_faith_share.size() && pfaith) leg_target += 0.15f * (state_.realm_faith_share[p] - 0.6f);
        float dl = 0.05f * (leg_target - po.legitimacy) + 0.015f * float(rng.normal());
        if (famine[p]) {
            // Relief: a state (three tiers of rule and more) keeps granaries and feeds a starving district as a matter of
            // course, unless its ruler is callous (the ever-normal granaries of Han China from 54 BCE; Ptolemaic Egypt's
            // royal grain); a kingdom does so only under a compassionate ruler. It ships what the famine's dead lacked
            // (their deaths over PopulationParams::famine_deaths) into the district's food for the coming year, as far as
            // a year's grain budget goes (PolityParams::annona_share of income, as for the capital), paying the haul from
            // the capital as the annona does.
            const bool relieves = ruler && po.treasury > 0 &&
                                  (po.level >= 3 ? ruler->pers[P_COMPASSION] > -20 : ruler->pers[P_COMPASSION] > 20);
            float shipped = 0;
            if (relieves) {
                const float pay = float(P.soldier_pay);
                float budget = std::min(float(P.annona_share) * std::max(income[p], 0.0f), po.treasury);
                for (size_t k = state_.events.size(); k-- > 0 && budget > 0;) {
                    const Event& fe = state_.events[k];
                    if (fe.year < yr - 1) break;
                    if (fe.type != EV_FAMINE || fe.cell >= w.n || state_.cell_owner[fe.cell] != p + 1) continue;
                    const float arrive = std::max(0.05f, 1.0f - haul[fe.cell]);
                    const float need = fe.amount / float(pop_.famine_deaths);
                    const float cost = std::min(need / arrive / pay, budget);
                    if (cost <= 0) continue;
                    const float food = cost * pay * arrive;
                    budget -= cost;
                    po.treasury -= cost;
                    state_.cell_dole[fe.cell] += food;
                    shipped += food;
                    Event re;
                    re.year = yr;
                    re.type = EV_FAMINE_RELIEF;
                    re.culture = p;
                    re.culture2 = fe.culture;
                    re.cell = fe.cell;
                    re.amount = food;
                    re.amount2 = cost;
                    const uint32_t rev = log_event(re, {{uint32_t(k) + 1, 1.0f}});
                    realm_shift(p, RF_TREASURY, -cost, rev);
                }
            }
            if (shipped > 0) {
                dl += 0.01f;
            } else {
                dl -= 0.04f;
                add_legitimacy_cause(p, famine[p], 0.04f);
            }
        }
        po.legitimacy = std::clamp(po.legitimacy + dl, 0.0f, 1.0f);
        for (int k = 0; k < 3; ++k) po.leg_amt[k] *= 0.9f;
        // Rise and decline.
        const int age_years = yr - po.founded;
        const uint8_t old = po.level;
        const float tradition = state_.rule_years[po.capital_cell];
        if (po.level == 1 && po.pop >= kLevelPop[2] && age_years >= 25 && po.legitimacy >= 0.45f &&
            tradition >= pol_.kingdom_tradition && rng.uniform() < 0.05)
            po.level = 2;
        // (A kingdom whose scribes keep records rules through officials within some centuries, as Uruk and Egypt did
        // when writing came; one without writing takes far longer, as the Inca's quipu-keepers show it could.)
        else if (po.level == 2 && po.pop >= kLevelPop[3] && age_years >= 50 && po.legitimacy >= 0.55f &&
                 tradition >= (culture_literate(po.culture) ? pol_.state_tradition : pol_.state_tradition_unlettered) &&
                 (circ >= 0.45f || po.pop >= 150000) && rng.uniform() < 0.03)
            po.level = 3;
        else if (po.level > 1 && (po.pop < 0.35f * kLevelPop[po.level] || (po.legitimacy < 0.15f && rng.uniform() < 0.1)))
            po.level = uint8_t(po.level - 1);
        if (po.level != old) {
            Event e;
            e.year = yr;
            e.type = EV_POLITY_LEVEL;
            e.culture2 = p;
            e.amount = po.level;
            e.amount2 = old;
            std::vector<CauseLink> causes;
            if (po.level < old) causes = legitimacy_causes(p);
            realm_shift(p, RF_LEVEL, float(po.level) - float(old), log_event(e, causes));
            po.peak_level = std::max(po.peak_level, po.level);
            if (po.level > old && ruler && ruler->epithet == EP_NONE) state_.figures[po.ruler - 1].epithet = EP_BUILDER;
            // A kingdom keeps warriors and priests as bodies of their own.
            if (po.level >= 2) {
                bool band = false, priests = false;
                for (const uint32_t o_k : living_orgs())
                    if (const Organization& o = state_.orgs[o_k]; true)
                    if (o.polity == p + 1 && o.ended == kAlive) {
                        band |= o.kind == OK_WARRIOR_BAND;
                        priests |= o.kind == OK_PRIESTHOOD;
                    }
                const uint32_t lev = state_.events.empty() ? 0 : uint32_t(state_.events.size());
                if (!band) {
                    const uint32_t lead = new_figure(po.culture, p + 1, yr - 25 - int32_t(rng.below(15)), 0, 0, 0, 0);
                    state_.figures[lead].role = FR_WAR_LEADER;
                    new_org(OK_WARRIOR_BAND, p, lead, lev);
                }
                if (!priests && t[T_RELIGIOSITY] > -0.4f) {
                    const uint32_t lead = new_figure(po.culture, p + 1, yr - 30 - int32_t(rng.below(20)), 0, 0, 0, 0);
                    state_.figures[lead].role = FR_HIGH_PRIEST;
                    new_org(OK_PRIESTHOOD, p, lead, lev);
                }
            }
        }
        const float admin = po.ruler ? float(state_.figures[po.ruler - 1].talent[TL_ADMIN]) : 40.0f;
        po.reach = (po.level >= 3 ? float(pol_.state_reach) : kLevelReach[po.level]) * (0.7f + 0.6f * po.legitimacy) * (0.85f + admin / 300.0f) *
                   (1.0f + 0.4f * po.admin + 0.2f * polity_mod(p, TE_ADMIN)) * (1.0f + polity_mod(p, TE_REACH));
        if (po.flags & PF_NOMAD)   // the clans range widely over open grazing, and more of them follow a rich leader
            po.reach *= 3.0f * (1.0f + 0.1f * std::clamp(po.treasury / (income[p] + 50.0f), 0.0f, 3.0f));
        // Taxes weigh on the people (a little stress in the land it holds).
    }
}

void Simulation::figures_year(int32_t yr) {
    auto& F = state_.figures;
    {   // (drop the dead from the living)
        living_figures();
        size_t out = 0;
        for (const uint32_t k : living_)
            if (alive(F[k])) living_[out++] = k;
        living_.resize(out);
    }
    const std::vector<uint32_t> was_living = living_;   // (those born this year are not yet followed)
    for (const uint32_t f : was_living) {
        if (!alive(F[f])) continue;
        Rng rng(state_.seed, SYS_FIGURE, f, uint64_t(yr - kStartYear) + 1);
        const int a = age(F[f], yr);
        // Mortality: children die often, adults slowly more with age.
        const double q = a < 5 ? 0.06 : a < 15 ? 0.012 : 0.008 + 0.0002 * dm::exp(0.08 * a);
        if (rng.uniform() < q) {
            const bool ruler = F[f].role == FR_RULER;
            const uint32_t p1 = F[f].polity;
            figure_dies(f, 0, 0);
            if (ruler && p1 && !(state_.polities[p1 - 1].flags & PF_ENDED)) succession(p1 - 1, F[f].death_event);
            continue;
        }
        // Families: only the ruling kin are followed as figures.
        Figure& fg = F[f];
        const uint32_t p1 = fg.polity;
        if (!p1 || (state_.polities[p1 - 1].flags & PF_ENDED)) continue;
        const Polity& po = state_.polities[p1 - 1];
        // Only the ruler and the ruler's children found families (the design's "close kin").
        auto ruled = [&](uint32_t k) { return k && (F[k - 1].role == FR_RULER || F[k - 1].role == FR_FORMER_RULER); };
        auto blood = [&](const Figure& x) {
            return x.house && x.house == po.house && (x.role == FR_RULER || ruled(x.father) || ruled(x.mother));
        };
        // (and their wives and husbands, who married in from no house or another: the queen once was not "close", and
        // so bore no children; half of all kings had none, and half of all dynasties ended with a stranger chosen)
        const bool close = (fg.house && fg.house == po.house && (blood(fg) || (fg.spouse && F[fg.spouse - 1].role == FR_RULER))) ||
                           (fg.spouse && alive(F[fg.spouse - 1]) && blood(F[fg.spouse - 1]));
        if (!close) continue;
        // Marriage, and marriage again for the widowed: a king who had buried his queen took another (the dead spouse
        // once stayed on record, and a widowed king never remarried: half the rulers whose throne passed to a stranger
        // had had no child at all).
        if ((!fg.spouse || !alive(F[fg.spouse - 1])) && a >= 16 && a <= 45 && rng.uniform() < 0.3) {
            // A match with a neighbouring ruling family, when one has someone to offer.
            uint32_t match = 0;
            if (rng.uniform() < 0.4) {
                const uint32_t c = po.capital_cell;
                for (uint32_t q = 0; q < state_.polities.size() && !match; ++q) {
                    const Polity& o = state_.polities[q];
                    if (q == p1 - 1 || (o.flags & PF_ENDED)) continue;
                    const float dx = world_.pos[3 * c] - world_.pos[3 * o.capital_cell];
                    const float dy = world_.pos[3 * c + 1] - world_.pos[3 * o.capital_cell + 1];
                    const float dz = world_.pos[3 * c + 2] - world_.pos[3 * o.capital_cell + 2];
                    if (dx * dx + dy * dy + dz * dz > 0.1f * 0.1f) continue;   // within ~640 km
                    for (const uint32_t k : was_living) {
                        const Figure& m = F[k];
                        if (alive(m) && !m.spouse && m.house && m.house == o.house && m.sex != fg.sex && age(m, yr) >= 15 &&
                            age(m, yr) <= 35 && m.role != FR_RULER) {
                            match = k + 1;
                            break;
                        }
                    }
                }
            }
            uint32_t spouse;
            if (match) {
                spouse = match - 1;
            } else {
                // A king takes a young bride, whatever his age: brides of royal and noble houses married at about
                // twenty (Hollingsworth's British peerage: women's mean age at first marriage 20-22). A ruling queen's
                // husband is of about her age. (Once about his own age: a king crowned at 45 had a wife past bearing.)
                const int spouse_age = fg.sex == 0 ? 16 + int(rng.below(9)) : std::max(15, a - 5 + int(rng.below(8)));
                spouse = new_figure(fg.culture, p1, yr - spouse_age, uint8_t(1 - fg.sex), 0, 0, 0);
            }
            F[f].spouse = spouse + 1;
            F[spouse].spouse = f + 1;
            relate(f, spouse, 25.0f + 0.15f * F[f].pers[P_COMPASSION], 0);
            relate(spouse, f, 25.0f + 0.15f * F[spouse].pers[P_COMPASSION], 0);
            if (match) {
                Event e;
                e.year = yr;
                e.type = EV_MARRIAGE;
                e.cell = f;
                e.cell2 = spouse;
                e.culture = p1;
                e.culture2 = F[spouse].polity;
                log_event(e);
            }
            continue;
        }
        // Children (counted from the mother's side so each couple is asked once).
        if (fg.sex == 1 && fg.spouse && a >= 16 && a <= 42 && alive(F[fg.spouse - 1]) && rng.uniform() < 0.22) {
            const Figure& hu = F[fg.spouse - 1];
            const bool matrilineal = state_.culture_traits[size_t(fg.culture) * kTraits + T_DESCENT] < -0.3f;
            const uint32_t house = matrilineal ? fg.house : hu.house;
            const uint32_t culture = matrilineal ? fg.culture : hu.culture;
            new_figure(culture, matrilineal ? fg.polity : hu.polity, yr, rng.uniform() < 0.5 ? 0 : 1, fg.spouse, f + 1, house);
        }
    }
}

void Simulation::succession(uint32_t p, uint32_t cause) {
    // A confederation is its leader's: when he dies, each tribe decides whether to hold to his heir (tribes.cpp).
    // (New hordes may be raised: nothing is held by reference across this.)
    if ((state_.polities[p].flags & PF_NOMAD) && tribes_succession(p, cause)) return;
    {   // A client king is dead: a strong overlord may take the kingdom for himself rather than confirm his heir.
        const Polity& cp = state_.polities[p];
        if ((cp.flags & PF_CLIENT) && cp.overlord && !(state_.polities[cp.overlord - 1].flags & PF_ENDED)) {
            const uint32_t ov = cp.overlord - 1;
            const Polity& op = state_.polities[ov];
            Rng ar(state_.seed, SYS_PROVINCE, uint64_t(p) * 5 + 5, uint64_t(int32_t(year()) - kStartYear));
            // (An overlord without a state's governors mostly confirms the heir: PolityParams::client_kingdom.)
            const double chance = (0.1 + 0.4 * (1.0 - cp.legitimacy)) * (op.legitimacy > cp.legitimacy ? 1.0 : 0.3) *
                                  (op.ruler && state_.figures[op.ruler - 1].pers[P_AMBITION] > 30 ? 1.5 : 1.0) *
                                  (op.level < 3 ? 1.0 - pol_.client_kingdom : 1.0);
            if (ar.uniform() < chance) {
                Event e;
                e.year = int32_t(year());
                e.type = EV_CLIENT_ANNEXED;
                e.culture2 = ov;
                e.culture = p;
                e.amount = cp.pop;
                const uint32_t ev = log_event(e, {{cause, 1.0f}});
                std::vector<uint32_t> land;
                for (uint32_t c = 0; c < state_.cell_owner.size(); ++c)
                    if (state_.cell_owner[c] == p + 1) land.push_back(c);
                end_polity(p, ov + 1, {{ev, 1.0f}});
                annex_land(ov, land);
                return;
            }
        }
    }
    Polity& po = state_.polities[p];
    auto& F = state_.figures;
    const int32_t yr = int32_t(year());
    const uint32_t dead = po.ruler ? po.ruler - 1 : 0;
    Rng rng(state_.seed, SYS_POLITY, uint64_t(p) * 7 + 5, uint64_t(yr - kStartYear));
    const float* t = &state_.culture_traits[size_t(po.culture) * kTraits];
    const bool women_inherit = t[T_GENDER] > 0.2f;
    auto living = [&](const std::vector<uint32_t>& v, int min_age, int sex) {
        std::vector<uint32_t> out;
        for (uint32_t k : v)
            if (alive(F[k]) && age(F[k], yr) >= min_age && (sex < 0 || F[k].sex == sex) && F[k].role != FR_RULER)
                out.push_back(k);   // (not one who already rules elsewhere)
        return out;
    };
    auto score = [&](uint32_t k) {
        const Figure& f = F[k];
        return float(f.talent[TL_WAR] + f.talent[TL_CHARISMA] + f.talent[TL_ADMIN]) + 0.3f * f.pers[P_BOLDNESS] +
               float(std::min(age(f, yr), 40));
    };
    // The kin to choose from.
    std::vector<uint32_t> sons, daughters, brothers;
    if (po.ruler) {
        sons = living(children_of(dead), 0, 0);
        daughters = living(children_of(dead), 0, 1);
        if (F[dead].father) {
            for (uint32_t k : living(children_of(F[dead].father - 1), 16, 0))
                if (k != dead) brothers.push_back(k);
        }
    }
    // Further kin when the near ones fail: grandsons through sons, nephews through brothers.
    std::vector<uint32_t> further;
    if (po.ruler)
        for (uint32_t k : children_of(dead))
        for (uint32_t g : living(children_of(k), 0, 0)) further.push_back(g);
    for (uint32_t b : brothers)
        for (uint32_t g : living(children_of(b), 0, 0)) further.push_back(g);
    if (sons.empty() && brothers.empty() && !(women_inherit && !daughters.empty())) sons = further;
    std::vector<uint32_t> kin = sons;
    kin.insert(kin.end(), brothers.begin(), brothers.end());
    if (women_inherit) kin.insert(kin.end(), daughters.begin(), daughters.end());
    std::vector<uint32_t> adult_kin;
    for (uint32_t k : kin)
        if (age(F[k], yr) >= 16) adult_kin.push_back(k);
    uint32_t heir = UINT32_MAX;
    uint8_t how = 0;
    switch (po.law) {
        case SL_ELDEST_SON:
            if (!sons.empty()) heir = sons[0];
            else if (women_inherit && !daughters.empty()) heir = daughters[0];
            else if (!brothers.empty()) heir = brothers[0];
            break;
        case SL_BROTHERS:
            if (!brothers.empty()) heir = brothers[0];
            else if (!sons.empty()) heir = sons[0];
            break;
        case SL_ELECTED:
        case SL_TANISTRY:
        case SL_APPOINTED: {
            const std::vector<uint32_t>& pool = adult_kin.empty() ? kin : adult_kin;
            float best = -1e9f;
            for (uint32_t k : pool)
                if (score(k) > best) { best = score(k); heir = k; }
            how = po.law == SL_ELECTED ? 1 : 0;
            break;
        }
        default: break;
    }
    // A rival: the strongest other adult kinsman, or the war leader.
    uint32_t rival = UINT32_MAX;
    float rival_score = -1e9f;
    for (uint32_t k : adult_kin)
        if (k != heir && score(k) > rival_score) { rival_score = score(k); rival = k; }
    uint32_t band = 0;
    for (const uint32_t o : living_orgs()) {
        const Organization& og = state_.orgs[o];
        if (og.polity == p + 1 && og.ended == kAlive && og.kind == OK_WARRIOR_BAND && og.leader && alive(F[og.leader - 1]) &&
            F[og.leader - 1].role != FR_RULER) {
            band = o + 1;
            if (rival == UINT32_MAX || og.power > 0.4f) {
                rival = og.leader - 1;
                rival_score = score(rival) + 100.0f * og.power;
            }
        }
    }
    if (rival == heir) rival = UINT32_MAX;   // no one is their own rival
    double crisis = heir == UINT32_MAX ? 0.35 : 0.0;
    if (heir != UINT32_MAX) {
        static const double base[SL_COUNT] = {0.02, 0.04, 0.06, 0.25, 0.08};
        crisis = base[po.law] + 0.12 * (1.0 - po.legitimacy);
        // Brothers before sons: a grown son of the late ruler wants what his uncle got.
        if (po.law == SL_BROTHERS && heir != UINT32_MAX) {
            for (uint32_t k : sons)
                if (age(F[k], yr) >= 18 && k != heir && std::find(brothers.begin(), brothers.end(), heir) != brothers.end()) {
                    rival = k;
                    rival_score = score(k);
                    crisis += 0.25;
                    break;
                }
        }
        if (age(F[heir], yr) < 16) crisis += 0.2;
        if (rival != UINT32_MAX && rival_score > 1.3f * score(heir)) crisis += 0.06;
    }
    if (rival == UINT32_MAX) crisis = 0;
    if (heir == UINT32_MAX && rival == UINT32_MAX) {
        // No one at all: a governor or a stranger takes over, or the polity falls apart.
        if (po.level >= 2 || rng.uniform() < 0.7) {
            const uint32_t nf = new_figure(po.culture, p + 1, yr - 30 - int32_t(rng.below(15)), 0, 0, 0, 0);
            const uint32_t house = new_org(OK_ROYAL_HOUSE, p, nf, 0);
            po.house = house + 1;
            F[nf].house = house + 1;
            po.legitimacy = std::max(0.1f, po.legitimacy - 0.2f);
            set_ruler(p, nf, 1, cause);   // the elders choose someone new
        } else {
            end_polity(p, 0, {{cause, 1.0f}});
        }
        return;
    }
    if (rng.uniform() < crisis) {
        Event e;
        e.year = yr;
        e.type = EV_SUCCESSION_CRISIS;
        e.culture2 = p;
        e.cell = heir != UINT32_MAX ? heir : rival;
        e.cell2 = rival;
        const uint32_t ev = log_event(e, {{cause, 1.0f}});
        po.legitimacy = std::max(0.0f, po.legitimacy - 0.15f);
        add_legitimacy_cause(p, ev, 0.15f);
        // The court takes sides: each organization backs the claimant its leader likes better
        // (its own leader, if he is one; the lawful heir has the law on his side).
        index_members();
        float side_h = heir != UINT32_MAX ? 0.25f + score(heir) / 1500.0f : 0.0f;
        float side_r = 0.1f + rival_score / 1500.0f;
        std::vector<uint32_t> for_h, for_r;
        for (const uint32_t o : living_orgs()) {
            const Organization& og = state_.orgs[o];
            if (og.polity != p + 1 || og.ended != kAlive || og.kind == OK_ROYAL_HOUSE || !og.leader) continue;
            const uint32_t l = og.leader - 1;
            if (!alive(F[l])) continue;
            bool backs_rival;
            if (l == rival) backs_rival = true;
            else if (l == heir) backs_rival = false;
            else if (heir == UINT32_MAX) backs_rival = true;
            else backs_rival = opinion(l, rival) + 15.0f * float(rng.normal()) > opinion(l, heir) + 10.0f;
            const float wgt = og.power * (0.5f + og.cohesion);
            (backs_rival ? side_r : side_h) += wgt;
            (backs_rival ? for_r : for_h).push_back(o);
            if (og.power >= 0.12f && (backs_rival ? rival : heir) != UINT32_MAX) {
                Event b;
                b.year = yr;
                b.type = EV_BACKS_CLAIMANT;
                b.culture2 = o;
                b.culture = p;
                b.cell = backs_rival ? rival : heir;
                b.cause = ev;
                log_event(b);
            }
        }
        const bool rival_wins = heir == UINT32_MAX || rng.uniform() < side_r / std::max(side_r + side_h, 0.01f);
        const uint32_t winner = rival_wins ? rival : heir, loser = rival_wins ? heir : rival;
        const float won = rival_wins ? side_r : side_h, lost = rival_wins ? side_h : side_r;
        // The losers' backers remember it.
        for (uint32_t o : rival_wins ? for_h : for_r) {
            Organization& og = state_.orgs[o];
            og.loyalty = std::max(0.0f, og.loyalty - 0.3f);
            og.grievance = ev;
            if (og.leader && alive(F[og.leader - 1])) relate(og.leader - 1, winner, -40.0f, ev);
        }
        // The men on the losing side: its backers' retainers and fiefs' levies, and the troops its warrior bands command.
        float loser_men = 0, loser_in_army = 0;
        for (uint32_t o : rival_wins ? for_h : for_r) {
            const auto [all, in] = org_force(o);
            loser_men += all;
            loser_in_army += in;
        }
        // An even fight is a civil war: the loser raises his banner in a province town and marches on the capital.
        // (With no town to hold, it is fought out at court.) A weaker loser may simply carry off part of the land.
        const bool civil_war = po.level >= 2 && loser != UINT32_MAX && lost >= 0.35f * won;
        const uint32_t town = loser != UINT32_MAX ? province_town(p, UINT32_MAX) : 0;
        const bool rising = civil_war && town;
        uint32_t cw_ev = ev;
        if (civil_war) {
            Event c;
            c.year = yr;
            c.type = EV_CIVIL_WAR;
            c.culture2 = p;
            c.cell = winner;
            c.cell2 = loser;
            // (Fought out at court and in the streets, the beaten side's men against the rest of the host.)
            float fallen = 0;
            if (!rising) {
                const Clash fight = clash(loser_in_army, 1.0f, std::max(po.army - loser_in_army, 0.0f), 1.0f, rng);
                fallen = std::min(fight.dead_a + fight.dead_b, po.army);
            }
            c.amount = fallen;
            c.flags = rising ? 2 : 0;
            cw_ev = log_event(c, {{ev, 1.0f}});
            Polity& pw = state_.polities[p];
            if (!rising) {
                realm_shift(p, RF_ARMY, -fallen, cw_ev);
                pw.army -= fallen;
            }
            realm_shift(p, RF_ELITES, -0.3f * pw.elites, cw_ev);
            pw.elites *= 0.7f;
            pw.legitimacy = std::max(0.0f, pw.legitimacy - 0.1f);
            add_legitimacy_cause(p, cw_ev, 0.1f);
        }
        // The loser may die, rise in arms, or break away with part of the land.
        if (loser != UINT32_MAX) {
            if (rising || (!civil_war && po.level >= 2 && rng.uniform() < 0.15)) {
                const uint32_t best = town ? town - 1 : UINT32_MAX;
                if (best != UINT32_MAX) {
                    Event b;
                    b.year = yr;
                    b.type = EV_BREAKAWAY;
                    b.culture = p;
                    b.cell = loser;
                    b.cell2 = state_.settlements[best].cell;
                    b.culture2 = uint32_t(state_.polities.size());
                    const uint32_t bev = log_event(b, {{cw_ev, 1.0f}});
                    F[loser].role = FR_NONE;
                    F[loser].org = 0;
                    const uint32_t cu = po.culture;
                    const uint8_t lvl = uint8_t(std::max(1, po.level - 1));
                    // He takes the troops quartered in his town's province and his backers' men.
                    const uint32_t bk = province_at(p, best);
                    const float here = garrison(p, bk ? province_people(bk - 1) : state_.settlements[best].pop);
                    const uint32_t np = new_polity(cu, best, loser, p + 1, 2, {{bev, 1.0f}}, lvl);
                    carry_off(p, np, here + loser_men, here + loser_in_army, 0.0f, bev);
                    // The losing side's organizations follow their claimant.
                    for (uint32_t o : rival_wins ? for_h : for_r) {
                        Organization& og = state_.orgs[o];
                        if (og.kind == OK_NOBLE_HOUSE || og.kind == OK_WARRIOR_BAND) {
                            og.polity = np + 1;
                            og.loyalty = 0.7f;
                        }
                    }
                    if (rising) {
                        rebellion_war(p, np, true, bev, yr);   // the war for the throne
                    } else if (crown_fights(p, np, rng.uniform())) {
                        rebellion_war(p, np, false, bev, yr);
                    }
                }
            } else if (rng.uniform() < 0.4 && F[loser].role != FR_RULER && loser != winner) {
                F[loser].died = yr;   // killed in the struggle (not a ruler: not logged on its own)
                F[loser].died_day = state_.events[cw_ev - 1].day;
                if (F[loser].born == yr) F[loser].died_day = std::max(F[loser].died_day, F[loser].born_day);   // (a babe in arms)
            }
        }
        const bool outsider = F[winner].house != state_.polities[p].house;
        if (outsider) {
            const uint32_t house = new_org(OK_ROYAL_HOUSE, p, winner, ev);
            Polity& pp = state_.polities[p];
            pp.house = house + 1;
            F[winner].house = house + 1;
            if (band && state_.orgs[band - 1].leader == winner + 1) state_.orgs[band - 1].leader = 0;
        }
        set_ruler(p, winner, rival_wins ? 2 : 0, cw_ev);
        return;
    }
    if (heir == UINT32_MAX) {   // no heir by law: the rival takes it without a fight
        if (F[rival].house != state_.polities[p].house) {
            const uint32_t house = new_org(OK_ROYAL_HOUSE, p, rival, cause);
            state_.polities[p].house = house + 1;
            F[rival].house = house + 1;
            if (band && state_.orgs[band - 1].leader == rival + 1) state_.orgs[band - 1].leader = 0;
        }
        set_ruler(p, rival, 1, cause);
        return;
    }
    set_ruler(p, heir, how, cause);
}

void Simulation::wars_year(int32_t yr) {
    const World& w = world_;
    auto& F = state_.figures;
    // Neighbouring pairs, from the borders.
    std::vector<uint64_t> pairs;
    const size_t edges = w.edges.size() / 2;
    for (size_t e = 0; e < edges; ++e) {
        const uint32_t a = state_.cell_owner[size_t(w.edges[2 * e])], b = state_.cell_owner[size_t(w.edges[2 * e + 1])];
        if (!a || !b || a == b) continue;
        pairs.push_back(uint64_t(std::min(a, b)) << 32 | std::max(a, b));
    }
    std::sort(pairs.begin(), pairs.end());
    pairs.erase(std::unique(pairs.begin(), pairs.end()), pairs.end());
    std::vector<uint8_t> at_war(state_.polities.size(), 0);
    std::unordered_map<uint64_t, int32_t> peace_until;   // (pair) -> the year their last sworn peace ends
    for (uint32_t wi = 0; wi < state_.wars.size(); ++wi) {
        const War& wr = state_.wars[wi];
        if (wr.ended == kAlive) at_war[wr.side[0]] = at_war[wr.side[1]] = 1;
        else if ((wr.result == WR_FAILED || wr.result == WR_EXHAUSTED) && (wr.aim == WA_CONQUEST || wr.aim == WA_TRIBUTE) &&
                 wr.ended + pol_.truce_years + pol_.truce_more >= yr) {
            const uint64_t key = uint64_t(std::min(wr.side[0], wr.side[1]) + 1) << 32 | (std::max(wr.side[0], wr.side[1]) + 1);
            const int32_t until = wr.ended + truce_length(wi, wr.ended);
            if (const auto it = peace_until.find(key); it == peace_until.end()) peace_until.emplace(key, until);
            else it->second = std::max(it->second, until);   // (years before Christ are negative: no default of 0)
        }
    }
    // How short of slaves each realm is (slavery.cpp): the share it wants, against the share it holds.
    std::vector<float> hunger(state_.polities.size(), 0.0f);
    {
        std::vector<float> held(state_.polities.size(), 0.0f);
        for (uint32_t c = 0; c < w.n && c < cell_bond_.size(); ++c)
            if (state_.cell_owner[c] && cell_bond_[c] > 0) held[state_.cell_owner[c] - 1] += cell_bond_[c];
        for (uint32_t p = 0; p < state_.polities.size(); ++p) {
            const Polity& po = state_.polities[p];
            if ((po.flags & (PF_ENDED | PF_NOMAD)) || po.level < 2) continue;
            const float want = slave_appetite(p);
            if (want > 0) hunger[p] = std::clamp((want - held[p] / std::max(po.pop, 1.0f)) / want, 0.0f, 1.0f);
        }
    }
    // What each realm holds worth fighting for: ore (copper, tin, iron, gold, silver) and rich trade.
    std::vector<uint8_t> ore(state_.polities.size(), 0);
    for (size_t k = 0; k + 2 < w.rsrc.size(); k += 3) {
        const uint32_t c = w.rsrc[k], r = w.rsrc[k + 1];
        if (c < state_.cell_owner.size() && r <= 4 && state_.cell_owner[c]) ore[state_.cell_owner[c] - 1] |= uint8_t(1u << r);
    }
    for (uint64_t pr : pairs) {
        for (int dir = 0; dir < 2; ++dir) {
            const uint32_t a = (dir ? uint32_t(pr) : uint32_t(pr >> 32)) - 1, d = (dir ? uint32_t(pr >> 32) : uint32_t(pr)) - 1;
            Polity& A = state_.polities[a];
            Polity& D = state_.polities[d];
            if ((A.flags & PF_ENDED) || (D.flags & PF_ENDED) || !A.ruler) continue;
            if (D.overlord == a + 1 || A.overlord == d + 1) {
                // A tributary may stop paying when its overlord looks weak.
                if (A.overlord == d + 1) {
                    Rng rng(state_.seed, SYS_POLITY, uint64_t(a) * 7 + 6, uint64_t(yr - kStartYear));
                    if ((D.army < 1.1f * A.army || D.legitimacy < 0.25f) && rng.uniform() < 0.08) {
                        Event e;
                        e.year = yr;
                        e.type = EV_TRIBUTE_ENDS;
                        e.culture = a;
                        e.culture2 = d;
                        log_event(e, legitimacy_causes(d));
                        A.overlord = 0;
                        A.flags &= uint8_t(~PF_CLIENT);
                    }
                }
                continue;
            }
            const Figure& ra = F[A.ruler - 1];
            if ((A.flags & PF_NOMAD) && !(D.flags & PF_NOMAD)) {
                // A confederation and its settled neighbours (those who pay it tribute are left alone, above).
                Rng rr(state_.seed, SYS_NOMAD, (uint64_t(a) << 32 | d) * 3 + 1, uint64_t(yr - kStartYear));
                // A realm that stopped paying is punished.
                uint32_t spurned = 0;
                if (const uint32_t te = find_event(EV_TRIBUTE_ENDS, a); te && state_.events[te - 1].culture == d &&
                                                                        state_.events[te - 1].year >= yr - 5)
                    spurned = te;
                double p = pol_.raid_war_rate * std::clamp(1.0 + ra.pers[P_BOLDNESS] / 100.0 + ra.pers[P_GREED] / 200.0, 0.3, 2.5) *
                           std::clamp((A.army + 1.0) / (D.army + 1.0), 0.2, 3.0) * (spurned ? 3.0 : 1.0);
                if (rr.uniform() >= p || at_war[a] || at_war[d]) continue;
                std::vector<CauseLink> causes = legitimacy_causes(a);
                if (spurned) causes.push_back({spurned, 1.0f});
                // A horse people under an ambitious leader may come to conquer, not to plunder.
                // (They prey on the weak or the small; a strong, rich realm is a goose to be plucked, not killed.)
                if (polity_mod(a, TE_RAID) >= 0.3f && A.army >= 1.6f * D.army && (D.legitimacy < 0.4f || D.pop < 150000.0f) &&
                    rr.uniform() < 0.12 * std::clamp(1.0 + ra.pers[P_AMBITION] / 100.0 + ra.pers[P_BOLDNESS] / 200.0, 0.2, 2.5)) {
                    declare_war(a, d, false, causes, yr, WA_CONQUEST);
                    at_war[a] = at_war[d] = 1;
                    break;
                }
                // Most often, first a demand: pay, and be spared.
                if (!spurned && rr.uniform() < 0.6) {
                    const Figure* rd = D.ruler ? &F[D.ruler - 1] : nullptr;
                    // Paying is weighed against the raids: how often these raiders have ravaged the land lately, and
                    // whether they ride (horsemen cannot be caught, so even a strong realm may find gifts cheaper).
                    int ravaged = 0;
                    for (size_t k = state_.events.size(); k-- > 0;) {
                        const Event& x = state_.events[k];
                        if (x.year < yr - 10) break;
                        if (x.type == EV_PILLAGE && x.culture == a && x.culture2 == d) ++ravaged;
                    }
                    const double yield = std::clamp((A.army + 1.0) / (D.army + 1.0) - 0.5 - (rd ? rd->pers[P_BOLDNESS] / 200.0 : 0.0) +
                                                        (D.legitimacy < 0.3f ? 0.2 : 0.0) + 0.06 * std::min(ravaged, 4) +
                                                        (polity_mod(a, TE_RAID) >= 0.3f ? 0.08 : 0.0),
                                                    0.0, 0.9);
                    const bool pays = rr.uniform() < yield;
                    Event e;
                    e.year = yr;
                    e.type = EV_TRIBUTE_DEMAND;
                    e.culture = a;
                    e.culture2 = d;
                    e.flags = pays ? 1 : 0;
                    const uint32_t ev = log_event(e, causes);
                    if (pays) {
                        D.overlord = a + 1;
                        realm_shift(d, RF_LEGITIMACY, -std::min(0.05f, D.legitimacy), ev);
                        D.legitimacy = std::max(0.0f, D.legitimacy - 0.05f);
                        add_legitimacy_cause(d, ev, 0.05f);
                        break;
                    }
                    causes = {{ev, 1.0f}};   // refused: the raid follows
                }
                declare_war(a, d, false, causes, yr, WA_RAID);
                at_war[a] = at_war[d] = 1;
                break;
            }
            if (A.flags & PF_NOMAD) continue;   // (confederations fight one another in raids among the clans)
            // Wars for captives: a realm short of slaves raids its neighbours for them, those of another faith first,
            // and only those where its own faith forbids enslaving believers.
            if (hunger[a] > 0.4f && !(D.flags & PF_NOMAD) && !at_war[a] && !at_war[d]) {
                const uint32_t fa = a < state_.polity_faith.size() ? state_.polity_faith[a] : 0, fd = d < state_.polity_faith.size() ? state_.polity_faith[d] : 0;
                const bool other = fa != fd;
                if (other || slave_rule(a) >= 0) {
                    Rng rs(state_.seed, SYS_SLAVERY, (uint64_t(a) << 32 | d) ^ (1ull << 63), uint64_t(yr - kStartYear));
                    const double chance = 0.015 * hunger[a] * std::clamp(1.0 + ra.pers[P_GREED] / 100.0 + ra.pers[P_BOLDNESS] / 200.0, 0.3, 2.5) *
                                          std::clamp((A.army + 1.0) / (D.army + 1.0), 0.2, 3.0) * (other ? 1.5 : 1.0);
                    if (rs.uniform() < chance) {
                        Event e;
                        e.year = yr;
                        e.type = EV_CAPTIVE_RAID;
                        e.culture = a;
                        e.culture2 = d;
                        e.amount = hunger[a];
                        e.flags = other ? 1 : 0;
                        const uint32_t ev = log_event(e, legitimacy_causes(a));
                        declare_war(a, d, false, {{ev, 1.0f}}, yr, WA_RAID);
                        at_war[a] = at_war[d] = 1;
                        break;
                    }
                }
            }
            Rng rng(state_.seed, SYS_POLITY, (uint64_t(a) << 32 | d) * 3 + 1, uint64_t(yr - kStartYear));
            double p = pol_.war_rate;
            if (D.flags & PF_NOMAD) p *= 0.5;   // a punitive campaign into the grasslands
            p *= std::clamp(1.0 + ra.pers[P_BOLDNESS] / 100.0 + 0.5 * ra.pers[P_AMBITION] / 100.0, 0.2, 2.5);
            const double ratio = (A.army + 1.0) / (D.army + 1.0);
            p *= std::clamp(ratio * ratio, 0.1, 4.0);
            const Grudge* g = A.culture != D.culture ? grudge(A.culture, D.culture, false) : nullptr;
            if (g) p *= 1.0 + std::min(3.0f, g->value);
            if (A.legitimacy < 0.4f) p *= 1.5;   // a shaky ruler needs a victory
            // Marriage ties keep the peace; a claim through a mother invites war.
            const bool tied = ra.spouse && F[ra.spouse - 1].house && F[ra.spouse - 1].house == D.house;
            const bool claim = ra.mother && F[ra.mother - 1].house && F[ra.mother - 1].house == D.house;
            if (tied) p *= 0.3;
            if (claim) p *= 3.0;
            // Ore it lacks, and a neighbour grown rich on trade, tempt a ruler.
            if (ore[d] & ~ore[a]) p *= 1.5;
            if (d < state_.toll_income.size() && a < state_.toll_income.size())
                p *= 1.0 + 0.5 * std::clamp(double(state_.toll_income[d]) / (double(state_.toll_income[a]) + 100.0) - 1.0, 0.0, 1.0);
            // Holy war (faith.cpp): a faith that holds war for it holy makes its rulers readier to attack those of other
            // faiths, above all to take its holy city from unbelievers.
            const uint32_t fa = a < state_.polity_faith.size() ? state_.polity_faith[a] : 0, fdd = d < state_.polity_faith.size() ? state_.polity_faith[d] : 0;
            bool holy = false, for_city = false;
            if (fa && fdd && fa != fdd && (state_.religions[fa - 1].flags & RF_FOUNDED)) {
                const Religion& rf = state_.religions[fa - 1];
                for_city = rf.origin < state_.cell_owner.size() && state_.cell_owner[rf.origin] == d + 1;
                if (rf.doctrine[DO_HOLY_WAR] > 30 && (for_city || !kin_faiths(fa - 1, fdd - 1))) {   // (sister churches: only for the city)
                    holy = true;
                    p *= (1.0 + rf.doctrine[DO_HOLY_WAR] / 50.0) * (for_city ? 3.0 : 1.0);
                } else for_city = false;
            }
            // A sworn peace holds them back, more or less, as long as it runs.
            int32_t peace = 0;
            if (const auto it = peace_until.find(pr); it != peace_until.end() && it->second > yr) {
                peace = it->second;
                p *= (ra.pers[P_BOLDNESS] > 50 || ra.pers[P_AMBITION] > 50) ? pol_.truce_keep_bold : pol_.truce_keep;
            }
            if (rng.uniform() >= p) continue;
            if (at_war[a] || at_war[d]) continue;   // one war at a time
            // A king far outmatched may bow without a fight, as a client (the vassal kings of the Amarna letters).
            if (!holy && !claim && A.level >= 2 && D.level >= 1 && D.level <= A.level && !(A.flags & PF_NOMAD) && !(D.flags & PF_NOMAD) &&
                !D.overlord && D.ruler && ratio >= pol_.submit_ratio) {
                const Figure& rd = F[D.ruler - 1];
                const double chance = pol_.submit_chance * std::clamp(0.5 + (ratio - pol_.submit_ratio) / pol_.submit_ratio, 0.0, 1.0) *
                                      std::clamp(1.0 - rd.pers[P_BOLDNESS] / 150.0, 0.2, 1.5) / 1.5;
                if (rng.uniform() < chance) {
                    Event e;
                    e.year = yr;
                    e.type = EV_SUBMITS;
                    e.culture = d;
                    e.culture2 = a;
                    e.cell = D.ruler - 1;
                    log_event(e);
                    D.overlord = a + 1;
                    D.flags |= PF_CLIENT;
                    break;
                }
            }
            // War: declared now, fought month by month (war.cpp).
            std::vector<CauseLink> causes;
            if (holy) {
                Event e;
                e.year = yr;
                e.type = EV_HOLY_WAR;
                e.culture = a;
                e.culture2 = d;
                e.cell = fa - 1;
                e.flags = for_city ? 1 : 0;
                e.cell2 = state_.religions[fa - 1].origin;
                causes.push_back({log_event(e, state_.religions[fa - 1].cause ? std::vector<CauseLink>{{state_.religions[fa - 1].cause, 0.5f}}
                                                                                : std::vector<CauseLink>{}),
                                  1.0f});
            }
            if (g && g->feud) causes.push_back({g->feud, 0.5f});
            for (const CauseLink& c : legitimacy_causes(d)) causes.push_back({c.event, 0.5f * c.weight});
            if (A.legitimacy < 0.4f)
                for (const CauseLink& c : legitimacy_causes(a)) causes.push_back({c.event, 0.3f * c.weight});
            if (peace) {   // (an oath broken: the gods and the other kings remember)
                Event e;
                e.year = yr;
                e.type = EV_TRUCE_BROKEN;
                e.culture = a;
                e.culture2 = d;
                e.cell = A.ruler - 1;
                e.amount = float(peace - yr);
                const uint32_t bev = log_event(e);
                A.legitimacy = std::max(0.0f, A.legitimacy - float(pol_.truce_shame));
                add_legitimacy_cause(a, bev, float(pol_.truce_shame));
                causes.push_back({bev, 0.5f});
            }
            declare_war(a, d, claim, causes, yr);
            at_war[a] = at_war[d] = 1;
            break;   // one war per pair per year
        }
    }
}

void Simulation::unrest_year(int32_t yr) {
    auto& F = state_.figures;
    const Groups& G = state_.groups;
    // Each realm's land as the year's unrest begins. (Only realms born during it gain land meanwhile, and they are
    // left alone this year; each cell's holder is looked at again when it is used.)
    const uint32_t np0 = uint32_t(state_.polities.size());
    std::vector<std::vector<uint32_t>> land_of(np0);
    for (uint32_t c = 0; c < world_.n; ++c)
        if (const uint32_t o = state_.cell_owner[c]; o && o - 1 < np0) land_of[o - 1].push_back(c);
    // The people of each province, and of each realm's land outside its provinces (where the crown's troops are
    // quartered among them).
    std::vector<float> prov_people(state_.provinces.size(), 0.0f), core_people(np0, 0.0f);
    for (uint32_t c = 0; c < world_.n && c < cell_people_.size(); ++c) {
        const uint32_t o = state_.cell_owner[c];
        if (!o || o - 1 >= np0) continue;
        const uint32_t k = state_.cell_province[c];
        if (k && k - 1 < prov_people.size() && state_.provinces[k - 1].polity == o) prov_people[k - 1] += cell_people_[c];
        else core_people[o - 1] += cell_people_[c];
    }
    for (uint32_t p = 0; p < state_.polities.size(); ++p) {
        if ((state_.polities[p].flags & PF_ENDED) || state_.polities[p].founded == yr) continue;   // newborns hold nothing yet
        Rng rng(state_.seed, SYS_POLITY, uint64_t(p) * 7 + 3, uint64_t(yr - kStartYear));
        {
            Polity& po = state_.polities[p];
            // Collapse: no legitimacy left, no capital, or no people.
            if (po.legitimacy <= 0.06f || po.pop < 1500 || !state_.settlements[po.capital].alive) {
                if (!state_.settlements[po.capital].alive) {
                    // Move the capital to the biggest town it still holds.
                    uint32_t best = UINT32_MAX;
                    float bp = 0;
                    for (uint32_t s = 0; s < state_.settlements.size(); ++s) {
                        const Settlement& st = state_.settlements[s];
                        if (st.alive && state_.cell_owner[st.cell] == p + 1 && st.pop > bp) { bp = st.pop; best = s; }
                    }
                    if (best != UINT32_MAX && po.legitimacy > 0.06f && po.pop >= 1500) {
                        po.capital = best;
                        po.capital_cell = state_.settlements[best].cell;
                        continue;
                    }
                }
                end_polity(p, 0, legitimacy_causes(p));
                continue;
            }
        }
        // Murder at court: rivals strike at a ruler whose hold is weak.
        {
            Polity& po = state_.polities[p];
            if (po.ruler && alive(F[po.ruler - 1]) && rng.uniform() < 0.002 + 0.015 * (1.0 - po.legitimacy) * (1.0 - po.legitimacy)) {
                const uint32_t r = po.ruler - 1;
                figure_dies(r, 2, 0);
                const uint32_t ev = F[r].death_event;
                add_legitimacy_cause(p, ev, 0.05f);
                state_.polities[p].legitimacy = std::max(0.0f, state_.polities[p].legitimacy - 0.05f);
                succession(p, ev);
                if (state_.polities[p].flags & PF_ENDED) continue;
            }
        }
        // (Coups are now organization leaders' decisions: see court.cpp.)
        if (state_.polities[p].flags & PF_ENDED) continue;
        // The holders of provinces (provinces.cpp): an ambitious one builds a household of his own, a greedy one skims
        // the taxes; some break away. A man who holds by right of birth, or who is disloyal, does so most readily.
        const Polity& po = state_.polities[p];
        if (po.level >= 2 && !(po.flags & PF_NOMAD)) {
            for (uint32_t k = 0; k < state_.provinces.size(); ++k) {
                const Province& pr = state_.provinces[k];
                if (pr.polity != p + 1 || !pr.holder) continue;
                const uint32_t s = pr.town;
                const Settlement& st = state_.settlements[s];
                const uint32_t gf = pr.holder - 1;
                const Figure gov = F[gf];
                if (gov.died != kAlive) continue;
                if (!gov.org && gov.pers[P_AMBITION] > 60 && st.pop > 2500 && rng.uniform() < 0.01) {
                    if (org_members_.size() < state_.orgs.size()) index_members();
                    found_org(OK_HOUSEHOLD, p + 1, gov.culture, gf, s + 1, 0, {});
                }
                if (gov.org && gov.pers[P_GREED] > 40) {
                    // A greedy one skims what his province sends the crown (the greedier, the more).
                    const float take = std::min(float(pol_.skim) * float(gov.pers[P_GREED] - 40) / 60.0f * std::max(pr.revenue - pr.kept, 0.0f),
                                                std::max(state_.polities[p].treasury, 0.0f));
                    state_.polities[p].treasury -= take;
                    state_.orgs[gov.org - 1].wealth += take;
                    state_.orgs[gov.org - 1].earned += take;
                }
                const float ctl = state_.cell_control[st.cell];
                if (ctl >= kCoreControl) continue;   // (the heartland's towns do not break away)
                const Polity& pq = state_.polities[p];
                const Province& pk = state_.provinces[k];
                const float spite = pq.ruler ? std::max(0.0f, -opinion(gf, pq.ruler - 1)) / 50.0f : 0.0f;
                const double tenure = pk.tenure == TEN_HEREDITARY ? 1.5 : pk.tenure == TEN_SERVICE ? 1.0 : 0.6;
                const double chance = pol_.breakaway_rate * std::clamp(1.0 + gov.pers[P_AMBITION] / 100.0 - gov.pers[P_HONOUR] / 200.0, 0.1, 2.0) *
                                      (1.0 - pq.legitimacy) * (1.0 - pq.legitimacy) * (1.0 + 4.0 * (kCoreControl - ctl)) *
                                      std::clamp(st.pop / 2000.0, 0.3, 3.0) * (1.0 + 2.0 * gov.frustration) * (1.0 + spite) *
                                      (gov.org ? 1.5 : 1.0) * (1.0 - 0.5 * gov.fear) * tenure * (1.6 - pk.loyalty);
                if (rng.uniform() >= chance) continue;
                // He weighs the men who would follow him (the troops in his province, its levy, his family's retainers)
                // against the host the crown could send after him, and rises only with a fair chance of holding out.
                {
                    const float here = garrison(p, prov_people[k]);
                    float his = here + pk.levy, in_army = here + pk.levy * std::clamp((pk.loyalty - 0.2f) / 0.5f, 0.0f, 1.0f);
                    const uint32_t follow = pk.house ? pk.house : (gov.org && state_.orgs[gov.org - 1].kind == OK_HOUSEHOLD ? gov.org : 0);
                    if (follow && state_.orgs[follow - 1].ended == kAlive) {
                        his += state_.orgs[follow - 1].men;
                        in_army += state_.orgs[follow - 1].men * std::clamp((state_.orgs[follow - 1].loyalty - 0.2f) / 0.5f, 0.0f, 1.0f);
                    }
                    // (his chance in the field, as a battle is decided: numbers squared)
                    // (the crown's host, as far as it can march on him and back within a season)
                    const double crown = std::max((state_.polities[p].army - in_army) * reach_share(st.cell, p), 1.0f);
                    if (rng.uniform() >= double(his) * his / (double(his) * his + crown * crown)) continue;
                }
                if (province_breaks_away(k, 0, yr)) break;   // one a year
            }
        }
        // Revolts: hungry, hard-pressed people in the land it holds. (A confederation's clans just leave it.)
        if (!(state_.polities[p].flags & PF_NOMAD)) {
            Polity& pp = state_.polities[p];
            uint32_t worst = UINT32_MAX;
            float ws = 0.55f;
            for (const uint32_t c : land_of[p]) {   // (p < np0: newborns were passed over above)
                if (state_.cell_owner[c] != p + 1 || !cell_top_[c]) continue;
                const uint32_t g = cell_top_[c] - 1;
                const float s = G.stress[g] + (G.culture[g] != pp.culture ? 0.1f : 0.0f);
                if (s > ws) { ws = s; worst = c; }
            }
            if (worst != UINT32_MAX && rng.uniform() < 0.04 * (ws - 0.5) * 4.0 * (1.0 - pp.legitimacy)) {
                const uint32_t g = cell_top_[worst] - 1;
                // Its men of fighting age rise as hard as they are pressed, and the district around joins in as hard as
                // its own are.
                float rebels = kFightingMen * G.pop[g] * std::clamp(G.stress[g], 0.0f, 1.0f);
                for (int k = 0; k < world_.neighbour_count(worst); ++k) {
                    const int32_t m = world_.nbrs[6 * size_t(worst) + size_t(k)];
                    if (m >= 0 && state_.cell_owner[m] == p + 1 && size_t(m) < cell_people_.size() && cell_top_[m])
                        rebels += kFightingMen * cell_people_[m] * std::clamp(G.stress[cell_top_[m] - 1], 0.0f, 1.0f);
                }
                // Against them: the crown's troops quartered in the province (or, outside the provinces, about the
                // capital) and the province's levy as far as it is loyal, armed and drilled as the realm's are.
                const uint32_t pk = state_.cell_province[worst];
                const bool in_prov = pk && pk - 1 < prov_people.size() && state_.provinces[pk - 1].polity == p + 1;
                float local = garrison(p, in_prov ? prov_people[pk - 1] : core_people[p]);
                if (in_prov && !state_.provinces[pk - 1].war)
                    local += state_.provinces[pk - 1].levy * std::clamp((state_.provinces[pk - 1].loyalty - 0.2f) / 0.5f, 0.0f, 1.0f);
                local = std::min(local, pp.army);
                const Clash fight = clash(rebels, 1.0f, local, 1.0f + polity_mod(p, TE_WAR), rng);
                const bool win = fight.a_wins;
                // A big rising that beats the local troops takes a town and raises a host: a war, fought below.
                const uint32_t town = win && rebels >= 400.0f && pp.level >= 1 ? province_town(p, worst) : 0;
                Event e;
                e.year = yr;
                e.type = EV_REVOLT;
                e.culture2 = p;
                e.culture = G.culture[g];
                e.cell = worst;
                e.amount = fight.dead_a + fight.dead_b;
                e.flags = (win ? 1 : 0) | (town ? 2 : 0);
                std::vector<CauseLink> causes;
                for (int k = 0; k < 3; ++k)
                    if (G.stress_ev[size_t(g) * 3 + k]) causes.push_back({G.stress_ev[size_t(g) * 3 + k], G.stress_amt[size_t(g) * 3 + k]});
                const uint32_t ev = log_event(e, causes);
                state_.groups.pop[g] = std::max(1.0f, G.pop[g] - fight.dead_a);
                {   // (the troops' dead)
                    const float lost = std::min(fight.dead_b, pp.army);
                    realm_shift(p, RF_ARMY, -lost, ev);
                    pp.army -= lost;
                }
                if (town) {
                    // A leader of the people, a realm of rebels, and their host.
                    const uint32_t cu = G.culture[g];
                    const uint32_t lf = new_figure(cu, 0, yr - 22 - int32_t(rng.below(25)), 0, 0, 0, 0);
                    state_.figures[lf].pers[P_BOLDNESS] = int8_t(std::max<int>(state_.figures[lf].pers[P_BOLDNESS], 30));
                    pp.legitimacy = std::max(0.0f, pp.legitimacy - 0.1f);
                    add_legitimacy_cause(p, ev, 0.1f);
                    const uint32_t np = new_polity(cu, town - 1, lf, p + 1, 4, {{ev, 1.0f}}, 1);
                    state_.events[ev - 1].cell2 = np + 1;
                    Polity& rp = state_.polities[np];
                    rp.army = rebels - fight.dead_a;
                    // Strong enough, they march on the capital to overthrow the ruler; otherwise the ruler comes for them.
                    const bool throne = rebels >= 1.0f * state_.polities[p].army;
                    rebellion_war(p, np, throne, ev, yr);
                } else if (win) {
                    pp.legitimacy = std::max(0.0f, pp.legitimacy - 0.15f);
                    add_legitimacy_cause(p, ev, 0.15f);
                }
            }
        }
    }
}

void Simulation::formation_year(int32_t yr) {
    const World& w = world_;
    const PolityParams& P = pol_;
    const auto& S = state_.settlements;
    for (uint32_t s = 0; s < S.size(); ++s) {
        const Settlement& st = S[s];
        if (!st.alive || state_.cell_owner[st.cell]) continue;
        if ((yr - kStartYear) % 50 == 0 || state_.circumscription[s] < 0) state_.circumscription[s] = measure_circumscription(s);
        const float dens = cell_people_[st.cell] / w.area[st.cell];
        const float need = float(P.chiefdom_density);
        if (dens < need || st.pop < float(P.chiefdom_town) || !cell_top_[st.cell]) continue;
        const uint32_t g = cell_top_[st.cell] - 1;
        const uint32_t cu = state_.groups.culture[g];
        const float circ = state_.circumscription[s];
        const float* t = &state_.culture_traits[size_t(cu) * kTraits];
        const float raids = state_.raid_pressure[st.cell];
        double p = P.formation_rate * (0.1 + 2.0 * circ * circ) * std::clamp((dens - need) / (2.5 * need), 0.0, 1.5) *
                   (1.0 + std::min(2.0, raids / 4.0)) * std::clamp(1.0 + 0.5 * t[T_HIERARCHY], 0.3, 1.6);
        Rng rng(state_.seed, SYS_POLITY, uint64_t(s) * 31 + 2, uint64_t(yr - kStartYear));
        if (rng.uniform() >= p) continue;
        // The founder: an ambitious figure of the people there.
        const uint8_t sex = t[T_GENDER] > 0.4f && rng.uniform() < 0.25 ? 1 : 0;
        const uint32_t f = new_figure(cu, 0, yr - 25 - int32_t(rng.below(20)), sex, 0, 0, 0);
        Figure& fg = state_.figures[f];
        fg.pers[P_AMBITION] = int8_t(std::max<int>(fg.pers[P_AMBITION], 40));
        const bool war_leader = raids > 4.0f;
        std::vector<CauseLink> causes;
        if (war_leader) {
            for (const Grudge& gr : state_.grudges)
                if (gr.feud && (gr.a == cu || gr.b == cu)) causes.push_back({gr.feud, 0.6f});
            if (causes.size() > 3) causes.resize(3);
        }
        const uint32_t sf = find_event(EV_SETTLEMENT_FOUNDED, s);
        if (sf) causes.push_back({sf, 0.4f});
        if (state_.cultures[cu].first_farming) causes.push_back({state_.cultures[cu].first_farming, 0.2f});
        new_polity(cu, s, f, 0, war_leader ? 1 : 0, causes, 1);
    }
}

}  // namespace sim8

namespace sim8 {

// Herding clans on the edge of settled, farming lands unite under a war leader: a confederation, ruled from his
// camp, holding the herders' land and living by raiding its rich neighbours and taking tribute. Open grazing
// country, many herders, a martial people and riches nearby make it likelier; horses come later and make the
// raids far worse, but are not needed near a realm (the donkey-and-sheep raiders of the desert edges and highlands).
// Far from any realm, only horse peoples unite.
void Simulation::confederation_year(int32_t yr) {
    const World& w = world_;
    const Groups& G = state_.groups;
    const uint32_t n = w.n;
    auto herding = [&](uint32_t c) { return cell_top_[c] && G.livelihood[cell_top_[c] - 1] == LV_HERDING; };
    auto spread = [&](std::vector<uint8_t>& v, int rings) {
        for (int r = 0; r < rings; ++r) {
            std::vector<uint8_t> nv = v;
            for (uint32_t c = 0; c < n; ++c)
                if (v[c])
                    for (int k = 0; k < w.neighbour_count(c); ++k) {
                        const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
                        if (m >= 0) nv[size_t(m)] = std::max<uint8_t>(nv[size_t(m)], v[c]);
                    }
            v.swap(nv);
        }
    };
    // Riches near: a settled realm's land (2) or farmers (1), within two steps. Crowded: another confederation.
    std::vector<uint8_t> riches(n, 0), crowded(n, 0);
    bool any = false;
    for (uint32_t c = 0; c < n; ++c) {
        const uint32_t o = state_.cell_owner[c];
        if (o && (state_.polities[o - 1].flags & PF_NOMAD)) crowded[c] = 1;
        else if (o) riches[c] = 2;
        else if (cell_top_[c] && G.livelihood[cell_top_[c] - 1] == LV_FARMING && cell_people_[c] >= 500) riches[c] = 1;
        any |= herding(c);
    }
    if (!any) return;
    spread(riches, 2);
    spread(crowded, 3);
    // Confederations on the move: hunger, defeat or a restless leader send the clans off with their herds to new
    // grazing, often toward richer lands to raid.
    const size_t npol = state_.polities.size();
    for (uint32_t p = 0; p < npol; ++p) {
        if ((state_.polities[p].flags & (PF_NOMAD | PF_ENDED)) != PF_NOMAD || state_.polities[p].founded == yr) continue;
        const Polity& po = state_.polities[p];
        float hunger = 0, people = 0;
        for (uint32_t c = 0; c < n; ++c)
            if (state_.cell_owner[c] == p + 1 && cell_top_[c]) {
                const uint32_t g = cell_top_[c] - 1;
                hunger += G.stress[g] * G.pop[g];
                people += G.pop[g];
            }
        if (people < 500.0f) continue;
        hunger /= people;
        const Figure* lead = po.ruler ? &state_.figures[po.ruler - 1] : nullptr;
        const double pm = 0.02 * (1.0 + 4.0 * std::max(0.0, double(hunger) - 0.2)) * (po.legitimacy < 0.3f ? 2.0 : 1.0) *
                          std::clamp(1.0 + (lead ? lead->pers[P_BOLDNESS] : 0) / 100.0, 0.5, 2.0);
        Rng rng(state_.seed, SYS_NOMAD, uint64_t(p) * 7 + 3, uint64_t(yr - kStartYear));
        if (rng.uniform() >= pm) continue;
        // Where to: open grazing 4-12 steps off, empty of towns, near riches if possible. Empty of settled realms too,
        // unless the horde is far the stronger: then it rides onto a weak realm's open country, and takes it (the Huns on
        // the Gothic lands, whose people fled across the Danube in 376; the Avars in 568; the Magyars in 895). Far the
        // stronger: the realm's army two-thirds of the horde's or less (a guess). It still prefers empty grazing.
        auto weak = [&](uint32_t o1) {
            if (!o1 || o1 == p + 1) return false;
            const Polity& O = state_.polities[o1 - 1];
            return !(O.flags & (PF_NOMAD | PF_ENDED)) && O.army <= 0.67f * po.army;
        };
        const uint32_t from = po.capital_cell;
        std::vector<int8_t> steps(n, -1);
        std::vector<uint32_t> frontier{from}, next;
        steps[from] = 0;
        uint32_t dest = UINT32_MAX;
        double best = -1e30;
        std::vector<uint8_t> town(n, 0);
        for (const Settlement& st : state_.settlements)
            if (st.alive) town[st.cell] = 1;
        for (int s = 1; s <= 12 && !frontier.empty(); ++s) {
            next.clear();
            for (uint32_t c : frontier)
                for (int k = 0; k < w.neighbour_count(c); ++k) {
                    const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
                    if (m < 0 || steps[m] >= 0 || state_.land[m] < 0.5f || state_.ice[m] >= 0.5f) continue;
                    steps[m] = int8_t(s);
                    next.push_back(uint32_t(m));
                    if (s < 4 || town[m] || state_.precip[m] > 800.0f || state_.precip[m] < 120.0f || state_.temp[m] < -2.0f) continue;
                    const uint32_t o = state_.cell_owner[m];
                    const bool invade = o && o != p + 1;
                    if (invade && (!weak(o) || state_.polities[o - 1].capital_cell == uint32_t(m))) continue;
                    const double score = (riches[m] == 2 ? 1.5 : 0.0) - double(cell_people_[m]) / 5000.0 + rng.uniform() -
                                         (invade ? 0.5 : 0.0);
                    if (score > best) {
                        best = score;
                        dest = uint32_t(m);
                    }
                }
            frontier.swap(next);
        }
        if (dest == UINT32_MAX) continue;
        // The new range: the camp, and the open grazing around it (up to six cells within two steps, not another's
        // land, no towns).
        std::vector<uint32_t> range{dest};
        for (size_t i = 0; i < range.size() && range.size() < 7; ++i)
            for (int k = 0; k < w.neighbour_count(range[i]) && range.size() < 7; ++k) {
                const int32_t m = w.nbrs[6 * size_t(range[i]) + size_t(k)];
                if (m < 0 || steps[m] < 0 || state_.land[m] < 0.5f || state_.ice[m] >= 0.5f || town[m]) continue;
                if (state_.precip[m] > 800.0f || state_.precip[m] < 120.0f || state_.temp[m] < -2.0f) continue;
                {   const uint32_t o = state_.cell_owner[m];
                    if (o && o != p + 1 && (!weak(o) || state_.polities[o - 1].capital_cell == uint32_t(m))) continue; }
                if (std::find(range.begin(), range.end(), uint32_t(m)) != range.end()) continue;
                bool near = false;   // (within two steps of the camp)
                for (int j = 0; j < w.neighbour_count(dest) && !near; ++j) {
                    const int32_t d1 = w.nbrs[6 * size_t(dest) + size_t(j)];
                    if (d1 == m) near = true;
                    for (int q = 0; q < (d1 >= 0 ? w.neighbour_count(uint32_t(d1)) : 0) && !near; ++q)
                        near = w.nbrs[6 * size_t(d1) + size_t(q)] == m;
                }
                if (near) range.push_back(uint32_t(m));
            }
        // Strike camp. Each tribe decides whether to follow (design doc: "Tribes"): his own tribe does; the others
        // as they are loyal, kin to him and near his camp, and hungry. In flight (hunger or defeat) most follow; on a
        // move he chose, fewer (the Kalmyks of 1771 against the Oirats of 1630). Herders new to it, of no tribe yet,
        // follow the camp. A tribe goes with its slaves, whatever work they did before (they tend the herds on the
        // march), shared out over the new range; a tribe that stays is on its own.
        const bool flight = hunger > 0.3f || po.legitimacy < 0.3f;
        const uint32_t royal = royal_tribe(p);
        auto& T = state_.tribes;
        std::vector<uint8_t> follows(T.size(), 0);
        std::vector<uint32_t> stay;
        float left = 0;
        for (uint32_t t = 0; t < T.size(); ++t) {
            if (T[t].polity != p + 1 || state_.orgs[T[t].org].ended != kAlive) continue;
            if (t + 1 == royal) { follows[t] = 1; continue; }
            const bool kin = state_.orgs[T[t].org].culture == po.culture;
            const double km = km_between(T[t].home, from);
            const double pg = std::clamp((flight ? 0.85 : 0.5) * (kin ? 1.0 : 0.8) * (0.6 + 0.4 * T[t].loyalty) * std::exp(-km / 1500.0) +
                                             0.2 * hunger, 0.03, 0.98);
            if (rng.uniform() < pg) follows[t] = 1;
            else {
                stay.push_back(t);
                left += T[t].people;
            }
        }
        const float kGo = 0.95f;
        const size_t nr = range.size();
        Groups& GM = state_.groups;
        std::vector<uint32_t> herd;   // the herders who go, and their slaves (found once)
        float going = 0;
        for (size_t g = 0; g < GM.slots(); ++g) {
            if (GM.pop[g] <= 0 || state_.cell_owner[GM.cell[g]] != p + 1) continue;
            const uint32_t tr = GM.tribe[g];
            const bool goes = tr ? (tr - 1 < follows.size() && follows[tr - 1]) : true;
            if (!goes || (GM.livelihood[g] != LV_HERDING && !GM.bond[g])) continue;
            herd.push_back(uint32_t(g));
            going += GM.pop[g];
        }
        if (kGo * going < 200.0f) continue;
        float went = 0;
        uint32_t biggest = po.culture;
        for (uint32_t c = 0; c < n; ++c) {
            if (state_.cell_owner[c] != p + 1) continue;
            for (size_t i = 0; i < nr; ++i) {   // (each part of the range takes an equal share of the starting numbers)
                const float f = (kGo / float(nr)) / (1.0f - kGo * float(i) / float(nr));
                for (uint32_t g : herd) {
                    if (GM.pop[g] <= 0 || GM.cell[g] != c) continue;
                    const float go = GM.pop[g] * f;
                    if (go < 1.0f) continue;
                    GM.pop[g] -= go;
                    float dev[kTraits];
                    std::copy_n(&GM.dev[g * kTraits], kTraits, dev);
                    const uint32_t ng = new_group(range[i], GM.culture[g], go, LV_HERDING, GM.known[g], GM.language[g], dev, g);
                    GM.bond[ng] = GM.bond[g];
                    went += go;
                }
            }
        }
        for (uint32_t t : stay) {
            T[t].polity = 0;
            T[t].since = yr;
        }
        Polity& pm2 = state_.polities[p];
        if (pm2.capital < state_.settlements.size()) state_.settlements[pm2.capital].cell = dest;
        state_.cell_owner[from] = 0;
        pm2.capital_cell = dest;
        uint32_t taken_from = 0, taken = 0;
        for (uint32_t r : range) {
            const uint32_t o = state_.cell_owner[r];
            if (o && o != p + 1) {   // (a weak realm's open country: its farmers are terrorised, and many flee)
                taken_from = o;
                ++taken;
                if (r < state_.raid_pressure.size()) state_.raid_pressure[r] += 5.0f;
            }
            state_.cell_owner[r] = p + 1;
            state_.cell_control[r] = 1.0f;
        }
        Event e;
        e.year = yr;
        e.type = EV_HORDE_MOVES;
        e.culture = biggest;
        e.culture2 = p;
        e.cell = from;
        e.cell2 = dest;
        e.amount = went;
        e.amount2 = left;                                          // the people of the tribes that stay
        e.spare = uint16_t(std::min<size_t>(stay.size(), 65535));  // how many tribes stay
        e.flags = flight ? 1 : 0;                                  // 1: in flight (hunger or defeat)
        const uint32_t mv = log_event(e, legitimacy_causes(p));
        if (taken) {   // the realm's open country is the horde's now
            Event ce;
            ce.year = yr;
            ce.type = EV_CEDES;
            ce.culture = taken_from - 1;
            ce.culture2 = p;
            ce.cell = dest;
            ce.amount = float(taken);
            for (uint32_t r : range) ce.amount2 += world_.area[r];
            log_event(ce, {{mv, 1.0f}});
        }
        crowded[dest] = 1;
    }
    for (uint32_t c = 0; c < n; ++c) {
        if (crowded[c] || state_.cell_owner[c] || !herding(c)) continue;
        // Near a settled realm, herders unite to raid it. Far from any, only riders do: horses let the clans of a wide
        // steppe gather, move together and strike far off (Anthony 2007, the steppe after riding); and more rarely
        // (a quarter as often, a guess: the great unions gathered round the plunder and tribute of settled states,
        // Barfield 1989).
        if (riches[c] != 2 && !(horse_bit_ >= 0 && (G.known[cell_top_[c] - 1] >> horse_bit_ & 1))) continue;
        if (state_.precip[c] > 700.0f || state_.temp[c] < -2.0f) continue;   // open, dry grazing (not forest or tundra)
        float herders = cell_people_[c];
        for (int k = 0; k < w.neighbour_count(c); ++k) {
            const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
            if (m >= 0 && herding(uint32_t(m)) && !state_.cell_owner[m]) herders += cell_people_[m];
        }
        if (herders < 2000.0f) continue;
        const uint32_t g = cell_top_[c] - 1;
        const uint32_t cu = G.culture[g];
        const float* t = &state_.culture_traits[size_t(cu) * kTraits];
        const double p = pol_.confederation_rate * std::clamp(herders / 8000.0, 0.25, 2.0) *
                         std::clamp(1.0 + double(t[T_MARTIAL]), 0.3, 2.0) * (riches[c] == 2 ? 2.0 : 0.25) *
                         (1.0 + std::min(2.0, double(G.stress[g]) * 3.0)) * (1.0 + group_mod(g, TE_RAID));
        Rng rng(state_.seed, SYS_NOMAD, c, uint64_t(yr - kStartYear));
        if (rng.uniform() >= p) continue;
        // The leader: the chief of the tribe there, if it has one, or a war leader risen among the clans.
        uint32_t lf = UINT32_MAX;
        const uint32_t tr = G.tribe[g];
        if (tr && !state_.tribes[tr - 1].polity) {
            const Organization& tog = state_.orgs[state_.tribes[tr - 1].org];
            if (tog.ended == kAlive && tog.leader && state_.figures[tog.leader - 1].died == kAlive &&
                state_.figures[tog.leader - 1].role != FR_RULER)
                lf = tog.leader - 1;
        }
        if (lf == UINT32_MAX) lf = new_figure(cu, 0, yr - 25 - int32_t(rng.below(15)), 0, 0, 0, 0);
        Figure& lead = state_.figures[lf];
        lead.pers[P_BOLDNESS] = int8_t(std::max<int>(lead.pers[P_BOLDNESS], 40));
        lead.talent[TL_WAR] = uint8_t(std::max<int>(lead.talent[TL_WAR], 60));
        std::vector<CauseLink> causes;   // the raids that made his name
        for (size_t k = state_.events.size(), seen = 0; k-- > 0 && seen < 20000; ++seen) {
            const Event& e = state_.events[k];
            if (e.year < yr - 30) break;
            if (e.type == EV_RAID && e.culture == cu) {
                causes.push_back({uint32_t(k) + 1, 0.6f});
                if (causes.size() >= 2) break;
            }
        }
        const uint32_t np = found_confederation(c, lf, causes, 0, 5, herders);
        tribes_join_around(np, c, 2);   // the tribes on their own around his camp come in with him
        for (int k = 0; k < w.neighbour_count(c); ++k) {
            const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
            if (m >= 0) crowded[size_t(m)] = 1;
            if (m >= 0)
                for (int k2 = 0; k2 < w.neighbour_count(uint32_t(m)); ++k2) {
                    const int32_t m2 = w.nbrs[6 * size_t(m) + size_t(k2)];
                    if (m2 >= 0) crowded[size_t(m2)] = 1;
                }
        }
    }
}

// Roads (design doc: "Roads and sea lanes"). A kingdom or state with officials to spare and silver in its treasury
// works each year on the road from its capital to each province's seat, by the cheapest way through its own land:
// a state at full strength makes a road in about fifty years, a kingdom in a hundred. Without paved roads (the
// technology, known at the capital) a road is at best a graded track with posts; with them it can be a highway.
// Every road wears away unless worked on; a conquered land's roads serve its conqueror.
void Simulation::roads_year(int32_t yr) {
    (void)yr;
    const World& w = world_;
    const uint32_t n = w.n;
    if (state_.cell_road.size() != n) state_.cell_road.assign(n, 0.0f);
    const float keep = float(1.0 - pol_.road_decay);
    for (float& r : state_.cell_road) r *= keep;
    const TechTable& T = techs();
    const int paved_id = T.find("roads");
    const int paved_slot = paved_id >= 0 && T[size_t(paved_id)].holder == TH_COMMON ? T[size_t(paved_id)].slot : -1;
    std::vector<std::vector<uint32_t>> seats(state_.polities.size());
    for (const Province& pr : state_.provinces)
        if (pr.polity && pr.town < state_.settlements.size() && state_.settlements[pr.town].alive)
            seats[pr.polity - 1].push_back(state_.settlements[pr.town].cell);
    if (dist_.size() != n) dist_.assign(n, 1e30f);
    std::vector<int32_t> from(n, -1);
    std::vector<uint32_t> built(n, 0);   // (the realm + 1 that worked on it this year: each road once)
    using Item = std::pair<float, uint32_t>;
    for (uint32_t p = 0; p < state_.polities.size(); ++p) {
        const Polity& po = state_.polities[p];
        if ((po.flags & (PF_ENDED | PF_NOMAD)) || po.level < 2 || po.treasury <= 0 || seats[p].empty()) continue;
        const float work = float(pol_.road_build) * std::min(1.0f, admin_capacity(p)) * float(po.level >= 3 ? 1.0 : pol_.kingdom_roads);
        if (work <= 0) continue;
        float paved = 0;
        if (paved_slot >= 0 && po.capital_cell < cell_top_.size() && cell_top_[po.capital_cell]) {
            const size_t g = cell_top_[po.capital_cell] - 1;
            if (g * kMaxCommonTech + size_t(paved_slot) < state_.groups.tech.size())
                paved = float(state_.groups.tech[g * kMaxCommonTech + size_t(paved_slot)]) / 255.0f;
        }
        const float best = float(pol_.road_unpaved + (1.0 - pol_.road_unpaved) * paved);
        // The cheapest ways from the capital through the realm's own land.
        touched_.clear();
        std::priority_queue<Item, std::vector<Item>, std::greater<Item>> q;
        const uint32_t c0 = po.capital_cell;
        if (state_.cell_owner[c0] != p + 1) continue;
        dist_[c0] = 0;
        from[c0] = -1;
        touched_.push_back(c0);
        q.push({0.0f, c0});
        while (!q.empty()) {
            const auto [d, c] = q.top();
            q.pop();
            if (d > dist_[c]) continue;
            for (int k = 0; k < w.neighbour_count(c); ++k) {
                const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
                if (m < 0 || state_.cell_owner[m] != p + 1) continue;
                const float nd = d + way_cost(c, uint32_t(m), k);
                if (nd >= dist_[m]) continue;
                if (dist_[m] >= 1e29f) touched_.push_back(uint32_t(m));
                dist_[m] = nd;
                from[m] = int32_t(c);
                q.push({nd, uint32_t(m)});
            }
        }
        for (const uint32_t s : seats[p]) {
            if (dist_[s] >= 1e29f) continue;   // (an exclave: no road runs to it through the realm)
            for (int32_t c = int32_t(s); c >= 0 && built[c] != p + 1; c = from[c]) {
                built[c] = p + 1;
                float& r = state_.cell_road[c];
                if (r < best) r = std::min(best, r + work);
            }
        }
        for (const uint32_t c : touched_) dist_[c] = 1e30f;
    }
}

}  // namespace sim8
