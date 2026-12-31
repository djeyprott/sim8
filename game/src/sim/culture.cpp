// Culture, language and religion (design doc: "Culture, language and religion").
//
// Every 5 years: group traits drift (chance, way of life, neighbours of the same
// culture pulling together, contact with other cultures), minorities assimilate
// and switch languages, languages pick up sound changes. Every 25 years:
// culture averages are re-centred, cultures whose far parts have drifted apart
// split (and their languages and religions with them), and dead languages and
// cultures are written into the chronicle.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_map>

#include "core/rng.h"
#include "sim/simulation.h"

namespace sim8 {

namespace {
constexpr uint32_t kNone = 0xFFFFFFFFu;
constexpr size_t kGroupChunk = 1024;
constexpr float kNoTarget = 99.0f;

// What each way of life pulls a culture towards (kNoTarget = no pull on that axis).
void livelihood_target(uint8_t lv, float* t) {
    for (int i = 0; i < kTraits; ++i) t[i] = kNoTarget;
    switch (lv) {
        case LV_FORAGING: t[T_HIERARCHY] = -0.5f; t[T_MOBILITY] = 0.4f; break;
        case LV_AQUATIC: t[T_HIERARCHY] = -0.2f; t[T_OPENNESS] = 0.2f; t[T_TRADE] = 0.3f; t[T_MOBILITY] = -0.1f; break;
        case LV_FARMING:
            t[T_MOBILITY] = -0.6f; t[T_HIERARCHY] = 0.2f; t[T_KINSHIP] = 0.2f; t[T_RELIGIOSITY] = 0.2f;
            t[T_GENDER] = 0.2f;
            break;
        case LV_HERDING:
            t[T_MARTIAL] = 0.5f; t[T_MOBILITY] = 0.6f; t[T_DESCENT] = -0.4f; t[T_HIERARCHY] = 0.2f; t[T_KINSHIP] = 0.4f;
            break;
        default: break;
    }
}

float dist2(const float* a, const float* b) {
    float s = 0;
    for (int i = 0; i < kTraits; ++i) s += (a[i] - b[i]) * (a[i] - b[i]);
    return s;
}
float norm2(const float* a) {
    float s = 0;
    for (int i = 0; i < kTraits; ++i) s += a[i] * a[i];
    return s;
}
}  // namespace

const char* trait_name(int t, bool high) {
    static const char* lo[kTraits] = {"nuclear family", "patrilineal", "egalitarian", "peaceful", "rooted",
                                      "wary of outsiders", "worldly", "flexible roles", "honour and shame",
                                      "self-sufficient", "traditional"};
    static const char* hi[kTraits] = {"clan and lineage", "matrilineal", "hierarchical", "warlike", "mobile",
                                      "welcoming", "devout", "strict roles", "law and contract", "commercial",
                                      "innovative"};
    return t >= 0 && t < kTraits ? (high ? hi[t] : lo[t]) : "?";
}

const char* religion_kind_name(uint16_t k) {
    static const char* n[RK_COUNT] = {"the animal spirits", "the sea father", "the river mother", "the earth mother",
                                      "the sky father", "the sun father"};
    return k < RK_COUNT ? n[k] : "?";
}

// ---------------------------------------------------------------- creation

uint32_t Simulation::new_language(uint32_t parent, uint32_t culture, int rules) {
    Language l;
    const uint32_t id = uint32_t(state_.languages.size());
    l.parent = parent;
    l.family = parent ? state_.languages[parent - 1].family : id;
    l.culture = culture;
    l.founded = int32_t(year());
    state_.languages.push_back(l);
    if (rules > 0) {
        const std::vector<uint16_t> have = lexicon().rules(id);
        Rng rng(state_.seed, SYS_LANGUAGE, id, uint64_t(year()) + 99);
        for (int k = 0; k < rules; ++k) {
            uint16_t r = uint16_t(rng.below(uint32_t(sound_change_count())));
            for (int tries = 0; tries < 6 && std::find(have.begin(), have.end(), r) != have.end(); ++tries)
                r = uint16_t(rng.below(uint32_t(sound_change_count())));
            state_.sound_changes.push_back({id, int32_t(year()), r, 0});
        }
    }
    return id;
}

uint32_t Simulation::new_religion(uint32_t parent, uint32_t culture, uint8_t lv, uint32_t cell) {
    const World& w = world_;
    Religion r;
    r.parent = parent;
    r.culture = culture;
    r.founded = int32_t(year());
    switch (lv) {
        case LV_AQUATIC: r.kind = w.upar[cell] >= 1e4f ? RK_RIVER : RK_SEA; break;
        case LV_FARMING: r.kind = state_.temp[cell] > 20 && state_.precip[cell] < 700 ? RK_SUN : RK_EARTH; break;
        case LV_HERDING: r.kind = RK_SKY; break;
        default: r.kind = RK_SPIRITS; break;
    }
    static const uint16_t animals[] = {C_DEER, C_BEAR, C_WOLF, C_EAGLE, C_ELK, C_SNAKE, C_CRANE, C_LION, C_BOAR};
    static const uint16_t domain[RK_COUNT] = {C_SPIRIT, C_SEA, C_RIVER, C_EARTH, C_SKY, C_SUN};
    Rng rng(state_.seed, SYS_RELIGION, state_.religions.size(), 0);
    r.god_a = r.kind == RK_SPIRITS ? animals[rng.below(9)] : domain[r.kind];
    if (culture < state_.cultures.size() && size_t(culture + 1) * kTraits <= state_.culture_traits.size()) folk_doctrines(r, culture);
    state_.religions.push_back(r);
    return uint32_t(state_.religions.size() - 1);
}

void Simulation::name_culture(uint32_t id, uint32_t cell, uint8_t lv) {
    const World& w = world_;
    Rng rng(state_.seed, SYS_CULTURE, id, 7);
    std::vector<uint16_t> pick;
    if (lv == LV_AQUATIC) pick = {C_SEA, C_RIVER, C_FISH, C_SEAL, C_SHORE, C_BAY, C_CRANE};
    else if (lv == LV_HERDING) pick = {C_HORSE, C_OX, C_EAGLE, C_WOLF, C_SKY, C_WIND, C_PLAIN};
    else if (lv == LV_FARMING) pick = {C_GRAIN, C_FIELD, C_EARTH, C_SEED, C_OX, C_HEARTH, C_BREAD};
    else if (w.rugg[cell] > 500) pick = {C_MOUNTAIN, C_STONE, C_EAGLE, C_HIGH, C_CAVE};
    else if (state_.temp[cell] < 0) pick = {C_SNOW, C_ICE, C_ELK, C_BEAR, C_WOLF, C_COLD};
    else if (state_.precip[cell] > 1000) pick = {C_FOREST, C_TREE, C_OAK, C_DEER, C_BOAR, C_GREEN};
    else if (state_.precip[cell] < 250) pick = {C_SAND, C_SUN, C_SNAKE, C_LION, C_YELLOW};
    else pick = {C_DEER, C_HILL, C_VALLEY, C_SPRING, C_CRANE, C_WIND};
    static const uint16_t general[] = {C_RED, C_WHITE, C_BLACK, C_GREY, C_BLUE, C_DAWN, C_STAR, C_MOON, C_SUN,
                                       C_FIRE, C_BRIGHT, C_STRONG, C_SWIFT, C_OLD, C_FAR, C_THUNDER};
    // A people takes a name no living people of its language family has (so a branch is not called just
    // what its parent is); after a few tries it settles for what it drew.
    const uint32_t fam = state_.cultures[id].language < state_.languages.size()
                             ? state_.languages[state_.cultures[id].language].family : 0xFFFFFFFFu;
    std::vector<uint32_t> taken;
    for (size_t k = 0; k < state_.cultures.size(); ++k) {
        const Culture& o = state_.cultures[k];
        if (k == id || (o.flags & CF_ENDED) || o.language >= state_.languages.size()) continue;
        if (state_.languages[o.language].family == fam) taken.push_back(uint32_t(o.name_a) << 16 | o.name_b);
    }
    std::sort(taken.begin(), taken.end());
    Culture& cu = state_.cultures[id];
    for (int attempt = 0; attempt < 16; ++attempt) {
        cu.name_a = rng.uniform() < 0.6 ? pick[rng.below(uint32_t(pick.size()))] : general[rng.below(16)];
        const double u = rng.uniform();
        if (u < 0.35) cu.name_b = C_PEOPLE;
        else if (u < 0.5) cu.name_b = C_KIN;
        else if (u < 0.7) {   // two words: "red deer", "swift river"
            cu.name_b = rng.uniform() < 0.5 ? pick[rng.below(uint32_t(pick.size()))] : general[rng.below(16)];
            if (cu.name_b == cu.name_a) cu.name_b = C_PEOPLE;
        } else {
            cu.name_b = C_COUNT;
        }
        if (!std::binary_search(taken.begin(), taken.end(), uint32_t(cu.name_a) << 16 | cu.name_b)) break;
    }
}

void Simulation::name_settlement(Settlement& st) {
    const World& w = world_;
    const uint32_t c = st.cell;
    Rng rng(state_.seed, SYS_CULTURE, uint64_t(c) * 131 + uint64_t(st.founded), 11);
    bool coast = state_.land[c] < 0.95f;
    for (int i = 0; i < w.neighbour_count(c) && !coast; ++i) {
        int32_t m = w.nbrs[6 * c + i];
        coast = m >= 0 && state_.land[m] < 0.5f;
    }
    std::vector<uint16_t> feature;
    if (w.upar[c] >= 1e5f && rng.uniform() < 0.4) feature = {C_FORD, C_RIVER};
    else if (coast) feature = {C_BAY, C_SHORE, C_ISLAND};
    else if (w.rugg[c] > 400) feature = {C_HILL, C_MOUNTAIN, C_STONE, C_VALLEY};
    else feature = {C_FIELD, C_MEADOW, C_PLACE, C_TOWN, C_HOUSE, C_SPRING, C_HEARTH, C_WALL, C_GATE};
    static const uint16_t mod[] = {C_RED, C_WHITE, C_BLACK, C_GREEN, C_GREY, C_OLD, C_NEW, C_BIG, C_HIGH,
                                   C_HOLY, C_GOOD, C_OAK, C_DEER, C_HORSE, C_OX, C_EAGLE, C_CRANE, C_SUN, C_MOON,
                                   C_STONE, C_SALT, C_GRAIN, C_LONG, C_DEEP, C_BRIGHT, C_WIDE};
    st.name_a = mod[rng.below(uint32_t(sizeof mod / sizeof mod[0]))];
    st.name_b = feature[rng.below(uint32_t(feature.size()))];
    st.name_language = st.culture < state_.cultures.size() ? state_.cultures[st.culture].language : 0;
    st.name_year = int32_t(year());
}

uint32_t Simulation::new_culture(uint32_t parent, uint32_t cell, uint32_t cause, const float* traits, uint8_t lv) {
    const uint32_t id = uint32_t(state_.cultures.size());
    Culture cu;
    cu.parent = parent;
    cu.origin_cell = cell;
    cu.founded = int32_t(year());
    cu.cause = cause;
    if (parent) cu.flags = state_.cultures[parent - 1].flags & (CF_FARMED | CF_HERDED);
    state_.cultures.push_back(cu);
    if (traits) state_.culture_traits.insert(state_.culture_traits.end(), traits, traits + kTraits);
    else state_.culture_traits.resize(state_.culture_traits.size() + kTraits, 0.0f);
    state_.dom_progress.resize(state_.cultures.size() * 64, 0.0f);
    if (parent)
        std::copy_n(state_.dom_progress.begin() + ptrdiff_t(parent - 1) * 64, 64,
                    state_.dom_progress.begin() + ptrdiff_t(id) * 64);
    if (parent) {
        const Culture& p = state_.cultures[parent - 1];
        const uint32_t lang = new_language(p.language + 1, id, 1);
        const uint32_t rel = new_religion(p.religion + 1, id, lv, cell);
        state_.cultures[id].language = lang;
        state_.cultures[id].religion = rel;
    }
    name_culture(id, cell, lv);
    return id;
}

void Simulation::culture_init() {
    const size_t n_cult = state_.cultures.size();
    state_.culture_traits.assign(n_cult * kTraits, 0.0f);
    // One proto-language per family area (drawn for each game): the language families of 10,000 BCE.
    std::vector<int32_t> proto_of_macro;
    for (size_t k = 0; k < n_cult; ++k) {
        Culture& cu = state_.cultures[k];
        const uint32_t cell = cu.origin_cell;
        const int32_t macro = k < start_family_.size() ? int32_t(start_family_[k]) : 0;
        if (size_t(macro) >= proto_of_macro.size()) proto_of_macro.resize(size_t(macro) + 1, -1);
        if (proto_of_macro[size_t(macro)] < 0) proto_of_macro[size_t(macro)] = int32_t(new_language(0, uint32_t(k), 0));
        Rng rng(state_.seed, SYS_CULTURE, k, 1);
        cu.language = new_language(uint32_t(proto_of_macro[size_t(macro)]) + 1, uint32_t(k), 1 + int(rng.below(3)));
        const uint8_t lv = cell_aquatic_.empty() ? uint8_t(LV_FORAGING) : cell_aquatic_[cell];
        cu.religion = new_religion(0, uint32_t(k), lv, cell);
        float* t = &state_.culture_traits[k * kTraits];
        for (int i = 0; i < kTraits; ++i) t[i] = float(std::clamp(0.35 * rng.normal(), -1.0, 1.0));
        t[T_HIERARCHY] = std::clamp(t[T_HIERARCHY] - 0.3f, -1.0f, 1.0f);   // foragers: mostly egalitarian
        t[T_MOBILITY] = std::clamp(t[T_MOBILITY] + 0.3f, -1.0f, 1.0f);
        name_culture(uint32_t(k), cell, lv);
    }
    Groups& G = state_.groups;
    G.language.assign(G.slots(), 0);
    G.dev.assign(G.slots() * kTraits, 0.0f);
    G.stress_ev.assign(G.slots() * 3, 0);
    G.stress_amt.assign(G.slots() * 3, 0.0f);
    G.faith.assign(G.slots(), 0);
    for (size_t g = 0; g < G.slots(); ++g)
        if (G.pop[g] > 0) {
            G.language[g] = state_.cultures[G.culture[g]].language;
            G.faith[g] = state_.cultures[G.culture[g]].religion;
        }
    for (size_t k = 0; k < n_cult; ++k) folk_doctrines(state_.religions[state_.cultures[k].religion], uint32_t(k));
}

// ---------------------------------------------------------------- every 5 years

bool Simulation::language_descends(uint32_t l, uint32_t ancestor) const {
    for (int guard = 0; guard < 256 && l < state_.languages.size(); ++guard) {
        if (l == ancestor) return true;
        const uint32_t p = state_.languages[l].parent;
        if (!p) return false;
        l = p - 1;
    }
    return false;
}

// A town keeps the name its founders gave it as long as its people speak their tongue or one descended from it. When
// most of its people have spoken another for a generation (25 years), the name passes into that tongue, said as its
// speakers say foreign words (the chronicle's names follow: names.cpp).
void Simulation::town_tongues(int32_t yr) {
    constexpr int32_t kGeneration = 25;
    const size_t ns = state_.settlements.size();
    state_.town_tongue.resize(ns, 0);
    state_.town_tongue_since.resize(ns, yr);
    std::vector<uint32_t> named(ns);   // the language each town's name is in now
    for (size_t s = 0; s < ns; ++s) named[s] = state_.settlements[s].name_language;
    for (const NameLayer& nl : state_.name_layers)
        if (nl.settlement < ns) named[nl.settlement] = nl.language;
    for (uint32_t s = 0; s < ns; ++s) {
        const Settlement& st = state_.settlements[s];
        if (!st.alive || st.cell >= cell_top_.size() || !cell_top_[st.cell]) continue;
        const uint32_t tongue = state_.groups.language[cell_top_[st.cell] - 1];
        if (state_.town_tongue[s] != tongue + 1) {
            state_.town_tongue[s] = tongue + 1;
            state_.town_tongue_since[s] = yr;
            continue;
        }
        if (yr - state_.town_tongue_since[s] < kGeneration || language_descends(tongue, named[s])) continue;
        // (recorded beside the chronicle, not in it: what a town is called changes nothing that happens)
        state_.name_layers.push_back({s, yr, tongue, 0});
        named[s] = tongue;
    }
}

void Simulation::culture_step() {
    const World& w = world_;
    const int64_t yr = year();
    Groups& G = state_.groups;
    const size_t slots = G.slots();
    const uint32_t n = w.n;
    auto& traits = state_.culture_traits;

    // Who lives where, and how many people each culture and language has.
    std::vector<uint32_t> head(n, kNone), next(slots, kNone);
    for (size_t i = slots; i-- > 0;) {
        if (G.pop[i] <= 0) continue;
        next[i] = head[G.cell[i]];
        head[G.cell[i]] = uint32_t(i);
    }
    for (Culture& cu : state_.cultures) cu.pop = 0;
    for (Language& l : state_.languages) l.speakers = 0;
    for (size_t g = 0; g < slots; ++g) {
        if (G.pop[g] <= 0) continue;
        state_.cultures[G.culture[g]].pop += G.pop[g];
        state_.languages[G.language[g]].speakers += G.pop[g];
    }
    for (Culture& cu : state_.cultures) cu.peak = std::max(cu.peak, cu.pop);
    for (Language& l : state_.languages)
        if (l.peak >= 0) l.peak = std::max(l.peak, l.speakers);

    // --- Drift: chance, way of life, neighbours of the same culture, contact with others.
    const std::vector<float> dev0 = G.dev;
    jobs_.parallel_for(slots, kGroupChunk, [&](size_t b, size_t e, size_t) {
        float target[kTraits], local[kTraits], other[kTraits];
        for (size_t g = b; g < e; ++g) {
            if (G.pop[g] <= 0) continue;
            const uint32_t c = G.cell[g], cu = G.culture[g];
            const float* base = &traits[size_t(cu) * kTraits];
            float* d = &G.dev[g * kTraits];
            const float* d0 = &dev0[g * kTraits];
            std::fill(local, local + kTraits, 0.0f);
            std::fill(other, other + kTraits, 0.0f);
            float wl = 0, wo = 0;
            auto visit = [&](uint32_t cell, bool same_cell) {
                for (uint32_t i = head[cell]; i != kNone; i = next[i]) {
                    if (i == g) continue;
                    const float p = G.pop[i];
                    if (G.culture[i] == cu) {
                        for (int k = 0; k < kTraits; ++k) local[k] += p * dev0[size_t(i) * kTraits + k];
                        wl += p;
                    } else if (same_cell) {
                        const float* bt = &traits[size_t(G.culture[i]) * kTraits];
                        for (int k = 0; k < kTraits; ++k) other[k] += p * (bt[k] + dev0[size_t(i) * kTraits + k]);
                        wo += p;
                    }
                }
            };
            visit(c, true);
            for (int k = 0; k < w.neighbour_count(c); ++k) {
                const int32_t m = w.nbrs[6 * c + k];
                if (m >= 0) visit(uint32_t(m), false);
            }
            livelihood_target(G.livelihood[g], target);
            Rng rng(state_.seed, SYS_CULTURE, g, uint64_t(yr));
            for (int k = 0; k < kTraits; ++k) {
                float x = d0[k] + 0.035f * float(rng.normal());
                if (wl > 0) x += 0.10f * (local[k] / wl - x);                   // neighbours of the same culture
                const float t = base[k] + x;
                if (target[k] != kNoTarget) x += 0.02f * (target[k] - t);         // way of life
                if (wo > 0) x += 0.01f * (other[k] / wo - t);                     // contact with other cultures
                d[k] = std::clamp(base[k] + x, -1.0f, 1.0f) - base[k];
            }
        }
    });

    // --- Assimilation: small minorities take up the culture that dominates their cell.
    std::vector<uint32_t> cs;
    std::vector<float> cp;
    for (uint32_t c = 0; c < n; ++c) {
        if (head[c] == kNone) continue;
        cs.clear();
        cp.clear();
        float total = 0;
        for (uint32_t i = head[c]; i != kNone; i = next[i]) {
            if (G.bond[i]) continue;   // (the enslaved take up their masters' ways by a road of their own: slavery.cpp)
            total += G.pop[i];
            auto it = std::find(cs.begin(), cs.end(), G.culture[i]);
            if (it == cs.end()) { cs.push_back(G.culture[i]); cp.push_back(G.pop[i]); }
            else cp[size_t(it - cs.begin())] += G.pop[i];
        }
        if (cs.size() < 2) continue;
        const size_t top = size_t(std::max_element(cp.begin(), cp.end()) - cp.begin());
        if (cp[top] < 0.5f * total) continue;
        const uint32_t dom = cs[top];
        for (uint32_t i = head[c]; i != kNone; i = next[i]) {
            const uint32_t old = G.culture[i];
            if (old == dom || G.bond[i]) continue;
            const size_t k = size_t(std::find(cs.begin(), cs.end(), old) - cs.begin());
            if (cp[k] >= 0.2f * total) continue;
            Rng rng(state_.seed, SYS_CULTURE, i, uint64_t(yr) * 3 + 1);
            const float wary = std::max(0.0f, -(traits[size_t(old) * kTraits + T_OPENNESS] + G.dev[size_t(i) * kTraits + T_OPENNESS]));
            // A few hundred people among many blend in within a few generations; a large minority holds out.
            const double small = std::max(0.0, 1.0 - double(cp[k]) / 1000.0);
            if (rng.uniform() >= (0.02 + 0.25 * small) * (1.0 - 0.5 * wary)) continue;
            for (int t = 0; t < kTraits; ++t) {
                const float mine = traits[size_t(old) * kTraits + t] + G.dev[size_t(i) * kTraits + t];
                G.dev[size_t(i) * kTraits + t] = 0.5f * (mine - traits[size_t(dom) * kTraits + t]);
            }
            G.culture[i] = dom;
            folk_follows(i, old);
            state_.cultures[old].absorbed_by = dom + 1;
        }
    }

    // --- Language switching: small minorities take up the language most people around them speak.
    for (uint32_t c = 0; c < n; ++c) {
        if (head[c] == kNone) continue;
        cs.clear();
        cp.clear();
        float total = 0;
        for (uint32_t i = head[c]; i != kNone; i = next[i]) {
            if (G.bond[i]) continue;
            total += G.pop[i];
            auto it = std::find(cs.begin(), cs.end(), G.language[i]);
            if (it == cs.end()) { cs.push_back(G.language[i]); cp.push_back(G.pop[i]); }
            else cp[size_t(it - cs.begin())] += G.pop[i];
        }
        if (cs.size() < 2) continue;
        const size_t top = size_t(std::max_element(cp.begin(), cp.end()) - cp.begin());
        if (cp[top] < 0.6f * total) continue;
        for (uint32_t i = head[c]; i != kNone; i = next[i]) {
            if (G.language[i] == cs[top] || G.bond[i]) continue;
            const size_t k = size_t(std::find(cs.begin(), cs.end(), G.language[i]) - cs.begin());
            if (cp[k] >= 0.25f * total) continue;
            Rng rng(state_.seed, SYS_LANGUAGE, i, uint64_t(yr) * 3 + 2);
            if (rng.uniform() < 0.012) G.language[i] = cs[top];
        }
    }

    // --- Language shift under rule: the ruled take up their rulers' tongue (PopulationParams::ruler_tongue_chance),
    // the faster the more its speakers in the realm outnumber their own.
    std::vector<uint32_t> ruler_tongue(state_.polities.size(), kNone);
    {
        std::unordered_map<uint64_t, float> realm_speakers;   // (polity, language) -> free speakers in the realm
        for (size_t g = 0; g < slots; ++g) {
            if (G.pop[g] <= 0 || G.bond[g]) continue;
            const uint32_t o = state_.cell_owner[G.cell[g]];
            if (o) realm_speakers[(uint64_t(o - 1) << 32) | G.language[g]] += G.pop[g];
        }
        for (uint32_t p = 0; p < state_.polities.size(); ++p) {
            const Polity& P = state_.polities[p];
            if ((P.flags & PF_ENDED) || P.level < 2) continue;
            ruler_tongue[p] = state_.cultures[P.culture].language;
        }
        auto speakers = [&](uint32_t p, uint32_t l) {
            const auto it = realm_speakers.find((uint64_t(p) << 32) | l);
            return it == realm_speakers.end() ? 0.0f : it->second;
        };
        for (size_t g = 0; g < slots; ++g) {
            if (G.pop[g] <= 0 || G.bond[g]) continue;
            const uint32_t o = state_.cell_owner[G.cell[g]];
            if (!o || ruler_tongue[o - 1] == kNone || ruler_tongue[o - 1] == G.language[g]) continue;
            const float theirs = speakers(o - 1, ruler_tongue[o - 1]), mine = speakers(o - 1, G.language[g]);
            if (theirs <= 0) continue;
            Rng rng(state_.seed, SYS_LANGUAGE, g, uint64_t(yr) * 7 + 5);
            if (rng.uniform() < pop_.ruler_tongue_chance * std::min(1.0f, theirs / std::max(mine, 1.0f)))
                G.language[g] = ruler_tongue[o - 1];
        }
    }

    // --- Dialect levelling: a group whose tongue is a minority among its own people around it (its cell and the
    // cells next door) takes up theirs. A people's frontier advanced by many small founder groups, each with its
    // own tongue, would otherwise keep their streaks forever.
    {
        std::vector<uint32_t> ls;
        std::vector<float> lp;
        std::vector<std::pair<uint32_t, uint32_t>> switches;
        for (size_t g = 0; g < slots; ++g) {
            if (G.pop[g] <= 0) continue;
            const uint32_t c = G.cell[g], cu = G.culture[g];
            ls.clear();
            lp.clear();
            float total = 0;
            auto visit = [&](uint32_t cell) {
                for (uint32_t i = head[cell]; i != kNone; i = next[i]) {
                    if (G.culture[i] != cu) continue;
                    total += G.pop[i];
                    auto it = std::find(ls.begin(), ls.end(), G.language[i]);
                    if (it == ls.end()) { ls.push_back(G.language[i]); lp.push_back(G.pop[i]); }
                    else lp[size_t(it - ls.begin())] += G.pop[i];
                }
            };
            visit(c);
            for (int k = 0; k < w.neighbour_count(c); ++k) {
                const int32_t m = w.nbrs[6 * c + k];
                if (m >= 0) visit(uint32_t(m));
            }
            if (ls.size() < 2) continue;
            const size_t top = size_t(std::max_element(lp.begin(), lp.end()) - lp.begin());
            if (ls[top] == G.language[g]) continue;
            // (one who took up the rulers' tongue keeps it: their own people around them follow, not the reverse)
            {   const uint32_t o = state_.cell_owner[c];
                if (o && ruler_tongue[o - 1] == G.language[g]) continue; }
            const float mine = lp[size_t(std::find(ls.begin(), ls.end(), G.language[g]) - ls.begin())];
            if (mine >= 0.5f * total) continue;
            Rng rng(state_.seed, SYS_LANGUAGE, g, uint64_t(yr) * 5 + 3);
            if (rng.uniform() < pop_.dialect_level_chance * (1.0 - mine / total)) switches.push_back({uint32_t(g), ls[top]});
        }
        for (const auto& [g, l] : switches) G.language[g] = l;   // (all at once: the order of groups does not matter)
    }

    // --- Sound changes: each living language picks up a new one every few centuries.
    for (size_t l = 0; l < state_.languages.size(); ++l) {
        if (state_.languages[l].speakers <= 0) continue;
        Rng rng(state_.seed, SYS_LANGUAGE, l, uint64_t(yr) * 3 + 3);
        if (rng.uniform() < 5.0 / 350.0)
            state_.sound_changes.push_back({uint32_t(l), int32_t(yr), uint16_t(rng.below(uint32_t(sound_change_count()))), 0});
    }

    if ((yr - kStartYear) % 25 != 0) return;   // the 25-year checks (steps fall every 5 years from the start)

    // --- Every 25 years: re-centre each culture on its people.
    {
        const size_t nc = state_.cultures.size();
        std::vector<double> sum(nc * kTraits, 0.0), wsum(nc, 0.0);
        for (size_t g = 0; g < slots; ++g) {
            if (G.pop[g] <= 0) continue;
            const size_t cu = G.culture[g];
            for (int k = 0; k < kTraits; ++k) sum[cu * kTraits + k] += double(G.pop[g]) * G.dev[g * kTraits + k];
            wsum[cu] += G.pop[g];
        }
        for (size_t cu = 0; cu < nc; ++cu)
            if (wsum[cu] > 0)
                for (int k = 0; k < kTraits; ++k) traits[cu * kTraits + k] += float(sum[cu * kTraits + k] / wsum[cu]);
        for (size_t g = 0; g < slots; ++g) {
            if (G.pop[g] <= 0) continue;
            const size_t cu = G.culture[g];
            if (wsum[cu] > 0)
                for (int k = 0; k < kTraits; ++k) G.dev[g * kTraits + k] -= float(sum[cu * kTraits + k] / wsum[cu]);
        }
    }

    // --- Splits: where part of a culture has drifted far from the rest, it becomes a culture of its own.
    {
        const size_t nc = state_.cultures.size();
        std::vector<uint32_t> far(nc, kNone);   // the group furthest from its culture's average
        std::vector<float> far_d(nc, 0.0f);
        for (size_t g = 0; g < slots; ++g) {
            if (G.pop[g] <= 0) continue;
            const float d = norm2(&G.dev[g * kTraits]);
            if (d > far_d[G.culture[g]]) { far_d[G.culture[g]] = d; far[G.culture[g]] = uint32_t(g); }
        }
        const float thr2 = float(pop_.culture_split_distance * pop_.culture_split_distance);
        // ...and where a people has spread far from its centre, its far edge drifts apart in speech and ways:
        // the group furthest from where its people mostly live (in km, along the earth).
        std::vector<double> cx(nc * 3, 0.0);
        for (size_t g = 0; g < slots; ++g) {
            if (G.pop[g] <= 0) continue;
            const float* p = &w.pos[size_t(G.cell[g]) * 3];
            for (int k = 0; k < 3; ++k) cx[size_t(G.culture[g]) * 3 + k] += double(G.pop[g]) * p[k];
        }
        for (size_t cu = 0; cu < nc; ++cu) {
            const double len = std::sqrt(cx[cu * 3] * cx[cu * 3] + cx[cu * 3 + 1] * cx[cu * 3 + 1] + cx[cu * 3 + 2] * cx[cu * 3 + 2]);
            for (int k = 0; k < 3; ++k) cx[cu * 3 + k] = len > 0 ? cx[cu * 3 + k] / len : 0.0;
        }
        auto dotc = [&](uint32_t cell, size_t cu) {
            const float* p = &w.pos[size_t(cell) * 3];
            return double(p[0]) * cx[cu * 3] + double(p[1]) * cx[cu * 3 + 1] + double(p[2]) * cx[cu * 3 + 2];
        };
        std::vector<uint32_t> edge(nc, kNone);
        std::vector<double> edge_dot(nc, 2.0);
        for (size_t g = 0; g < slots; ++g) {
            if (G.pop[g] <= 0) continue;
            const size_t cu = G.culture[g];
            const double d = dotc(G.cell[g], cu);
            if (d < edge_dot[cu]) { edge_dot[cu] = d; edge[cu] = uint32_t(g); }
        }
        const double reach = pop_.culture_split_reach_km / 6371.0;   // (radians)
        std::vector<uint8_t> mark(slots, 0);
        for (size_t cu = 0; cu < nc; ++cu) {
            if (state_.cultures[cu].pop < 1000) continue;
            bool by_place = false;
            if (far[cu] == kNone || far_d[cu] < thr2) {
                if (edge[cu] == kNone) continue;
                const double r = dm::acos(std::clamp(edge_dot[cu], -1.0, 1.0)) / reach;
                if (r <= 1.0) continue;
                Rng rng(state_.seed, SYS_CULTURE, cu, uint64_t(yr) * 7 + 5);
                if (rng.uniform() >= std::min(0.3, pop_.culture_split_reach_rate * (r - 1.0))) continue;
                by_place = true;
            }
            const uint32_t seed = by_place ? edge[cu] : far[cu];
            const float* ds = &G.dev[size_t(seed) * kTraits];
            const float* ps = &w.pos[size_t(G.cell[seed]) * 3];
            // The connected part of the culture that is closer to the far group than to the average.
            std::vector<uint32_t> members{seed};
            mark[seed] = 1;
            float mpop = G.pop[seed];
            if (by_place)   // the whole far side of the people: every group nearer that edge than the centre
                for (size_t i = 0; i < slots; ++i) {
                    if (i == seed || G.pop[i] <= 0 || G.culture[i] != cu) continue;
                    const float* pi = &w.pos[size_t(G.cell[i]) * 3];
                    const double to_seed = double(pi[0]) * ps[0] + double(pi[1]) * ps[1] + double(pi[2]) * ps[2];
                    if (to_seed <= dotc(G.cell[i], cu)) continue;
                    mark[i] = 1;
                    members.push_back(uint32_t(i));
                    mpop += G.pop[i];
                }
            for (size_t q = 0; q < members.size() && !by_place; ++q) {
                const uint32_t c = G.cell[members[q]];
                for (int k = -1; k < w.neighbour_count(c); ++k) {
                    const int32_t m = k < 0 ? int32_t(c) : w.nbrs[6 * c + k];
                    if (m < 0) continue;
                    for (uint32_t i = head[uint32_t(m)]; i != kNone; i = next[i]) {
                        if (mark[i] || G.culture[i] != cu || G.pop[i] <= 0) continue;
                        if (by_place) {   // nearer the far edge than the centre
                            const float* pi = &w.pos[size_t(G.cell[i]) * 3];
                            const double to_seed = double(pi[0]) * ps[0] + double(pi[1]) * ps[1] + double(pi[2]) * ps[2];
                            if (to_seed <= dotc(G.cell[i], cu)) continue;
                        } else {
                            const float* di = &G.dev[size_t(i) * kTraits];
                            if (dist2(di, ds) >= norm2(di)) continue;
                        }
                        mark[i] = 1;
                        members.push_back(i);
                        mpop += G.pop[i];
                    }
                }
            }
            for (uint32_t i : members) mark[i] = 0;
            const float rest = state_.cultures[cu].pop - mpop;
            if (mpop < 300 || rest < 300) continue;
            // The new culture: the members' average traits, a daughter language and religion.
            float mean[kTraits] = {};
            for (uint32_t i : members)
                for (int k = 0; k < kTraits; ++k) mean[k] += G.pop[i] * G.dev[size_t(i) * kTraits + k] / mpop;
            float t[kTraits];
            for (int k = 0; k < kTraits; ++k) t[k] = std::clamp(traits[cu * kTraits + k] + mean[k], -1.0f, 1.0f);
            const uint32_t old_lang = state_.cultures[cu].language;
            Event e;
            e.year = int32_t(yr);
            e.type = EV_CULTURE_SPLIT;
            e.cell = G.cell[seed];
            e.culture = uint32_t(cu);
            e.culture2 = uint32_t(state_.cultures.size());
            e.amount = mpop;
            const uint32_t ev = log_event(e);
            const uint32_t nid = new_culture(uint32_t(cu) + 1, G.cell[seed], ev, t, G.livelihood[seed]);
            const uint32_t nlang = state_.cultures[nid].language;
            for (uint32_t i : members) {
                G.culture[i] = nid;
                folk_follows(i, uint32_t(cu));
                for (int k = 0; k < kTraits; ++k) G.dev[size_t(i) * kTraits + k] -= mean[k];
                if (G.language[i] == old_lang) G.language[i] = nlang;
            }
            state_.cultures[nid].pop = mpop;
            state_.cultures[nid].peak = mpop;
            state_.cultures[cu].pop = rest;
        }
    }

    // --- Each culture speaks the language most of its people speak, once it has clearly won: 60% of the people, the
    // old tongue under 25% (the margins a group needs to take up its neighbours' tongue, above). At a bare majority the
    // name flickered as groups grew, moved and died: a quarter of switches went straight back, 361 within a century,
    // and one people switched 22 times by 1 CE.
    {
        const size_t nc = state_.cultures.size();
        std::vector<uint32_t> best(nc, kNone);
        std::vector<float> best_pop(nc, 0.0f), cur_pop(nc, 0.0f);
        std::vector<std::pair<uint64_t, float>> pairs;   // (culture << 32 | language, people)
        for (size_t g = 0; g < slots; ++g)
            if (G.pop[g] > 0) pairs.push_back({(uint64_t(G.culture[g]) << 32) | G.language[g], G.pop[g]});
        // stable: groups of one people and tongue add up in group order, the same with every standard library
        std::stable_sort(pairs.begin(), pairs.end(), [](auto& a, auto& b) { return a.first < b.first; });
        for (size_t i = 0; i < pairs.size();) {
            size_t j = i;
            float s = 0;
            while (j < pairs.size() && pairs[j].first == pairs[i].first) s += pairs[j++].second;
            const uint32_t cu = uint32_t(pairs[i].first >> 32), lang = uint32_t(pairs[i].first & 0xFFFFFFFFu);
            if (s > best_pop[cu]) { best_pop[cu] = s; best[cu] = lang; }
            if (lang == state_.cultures[cu].language) cur_pop[cu] = s;
            i = j;
        }
        for (size_t cu = 0; cu < nc; ++cu) {
            Culture& c = state_.cultures[cu];
            if (best[cu] == kNone || best[cu] == c.language || best_pop[cu] < 0.6f * c.pop || cur_pop[cu] >= 0.25f * c.pop) continue;
            Event e;
            e.year = int32_t(yr);
            e.type = EV_LANGUAGE_SWITCH;
            e.cell = c.origin_cell;
            e.culture = uint32_t(cu);
            e.culture2 = best[cu];
            e.cell2 = c.language;
            log_event(e);
            c.language = best[cu];
        }
    }

    // --- Folk religion follows a culture's way of life (foragers' spirits give way to an earth mother...).
    {
        const size_t nc = state_.cultures.size();
        std::vector<float> lvp(nc * LV_COUNT, 0.0f);
        std::vector<uint32_t> where(nc, kNone);
        for (size_t g = 0; g < slots; ++g) {
            if (G.pop[g] <= 0) continue;
            lvp[size_t(G.culture[g]) * LV_COUNT + G.livelihood[g]] += G.pop[g];
            where[G.culture[g]] = G.cell[g];
        }
        for (size_t cu = 0; cu < nc; ++cu) {
            if (where[cu] == kNone) continue;
            const float* p = &lvp[cu * LV_COUNT];
            const uint8_t lv = uint8_t(std::max_element(p, p + LV_COUNT) - p);
            const uint16_t kind = state_.religions[state_.cultures[cu].religion].kind;
            const bool fits = (lv == LV_FARMING && (kind == RK_EARTH || kind == RK_SUN)) ||
                              (lv == LV_HERDING && kind == RK_SKY) ||
                              ((lv == LV_FORAGING || lv == LV_AQUATIC) && kind != RK_EARTH && kind != RK_SUN && kind != RK_SKY);
            if (!fits) state_.cultures[cu].religion = new_religion(state_.cultures[cu].religion + 1, uint32_t(cu), lv, where[cu]);
        }
    }

    // --- Cultures and languages that are gone.
    for (size_t cu = 0; cu < state_.cultures.size(); ++cu) {
        Culture& c = state_.cultures[cu];
        if (c.pop > 0 || (c.flags & CF_ENDED) || c.peak < 2000) continue;
        c.flags |= CF_ENDED;
        Event e;
        e.year = int32_t(yr);
        e.type = EV_CULTURE_ENDS;
        e.cell = c.origin_cell;
        e.culture = uint32_t(cu);
        e.culture2 = c.absorbed_by;
        e.amount = c.peak;
        log_event(e);
    }
    for (size_t l = 0; l < state_.languages.size(); ++l) {
        Language& lg = state_.languages[l];
        if (lg.parent == 0 || lg.speakers > 0 || lg.peak < 2000) continue;   // proto-languages are never spoken
        Event e;
        e.year = int32_t(yr);
        e.type = EV_LANGUAGE_DIED;
        e.culture = lg.culture;
        e.culture2 = uint32_t(l);
        e.amount = lg.peak;
        lg.peak = -lg.peak;   // reported once
        log_event(e);
    }
    town_tongues(int32_t(yr));   // (towns whose people changed their speech)
}

}  // namespace sim8
