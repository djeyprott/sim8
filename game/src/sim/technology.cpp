// Technology (design doc: "Technology"): invention with need, spread by contact, practice and loss.
//
// Population groups carry common knowledge as a byte of proficiency per technology; organizations
// (priesthoods and scribal colleges) carry specialist knowledge, so when they go their learning
// goes with them while farmers keep farming. Proficiency grows with practice and fades without it,
// and a people too few or too cut off to keep a craft alive loses it (the Tasmania effect).
#include "core/dmath.h"
#include <algorithm>
#include <cmath>
#include <queue>

#include "core/rng.h"
#include "sim/simulation.h"

namespace sim8 {

namespace {
constexpr uint32_t kNone = UINT32_MAX;
constexpr int kT = kMaxCommonTech;
constexpr int kS = kMaxSpecialTech;
constexpr size_t kGroupChunk = 512;
constexpr uint8_t kHeld = 64;       // proficiency that counts as knowing it (prerequisites)
constexpr uint8_t kWell = 128;      // ... and as able to teach it (spread)
constexpr float kResourceReach[3] = {1200.0f, 2500.0f, 1500.0f};   // km: copper, tin (by trade), iron

float haversine_km(const World& w, uint32_t a, uint32_t b) {
    const double d2r = 3.14159265358979323846 / 180.0;
    const double la1 = w.lat[a] * d2r, la2 = w.lat[b] * d2r, dl = (w.lon[b] - w.lon[a]) * d2r;
    const double h = dm::sin((la2 - la1) / 2) * dm::sin((la2 - la1) / 2) + dm::cos(la1) * dm::cos(la2) * dm::sin(dl / 2) * dm::sin(dl / 2);
    return float(2.0 * 6371.0 * dm::asin(std::min(1.0, std::sqrt(h))));
}

// Prerequisites by mask: common slots held by the group, specialist slots held by the realm's keepers.
bool masks_met(const std::vector<std::pair<uint64_t, uint32_t>>& masks, uint64_t common, uint32_t special) {
    if (masks.empty()) return true;
    for (const auto& [cm, sm] : masks)
        if ((common & cm) == cm && (special & sm) == sm) return true;
    return false;
}
bool needs_met(const TechDef& d, uint64_t common, uint32_t special) { return masks_met(d.need_masks, common, special); }
// What one needs to take it up from others: the same as to invent it, unless it says otherwise ("takes").
bool takes_met(const TechDef& d, uint64_t common, uint32_t special) {
    return d.own_takes ? masks_met(d.take_masks, common, special) : masks_met(d.need_masks, common, special);
}
uint64_t held_mask(const uint8_t* t, int n) {
    uint64_t m = 0;
    for (int s = 0; s < n; ++s)
        if (t[s] >= kHeld) m |= 1ull << s;
    return m;
}
}  // namespace

// ------------------------------------------------------------------ setup

void Simulation::tech_init() {
    const World& w = world_;
    const TechTable& T = techs();
    for (size_t b = 0; b < species_.size(); ++b)
        if (species_[b].key == "horse") horse_bit_ = int(b);
    {   const int id = T.find("mounted_archery");
        if (id >= 0) horse_archery_slot_ = T[size_t(id)].slot; }
    { const int id = T.find("irrigation");
        if (id >= 0) irrigation_slot_ = T[size_t(id)].slot; }
    { const int id = T.find("heavy_plough");
        if (id >= 0) heavy_plough_slot_ = T[size_t(id)].slot; }
    { const int id = T.find("canals");
        if (id >= 0) canals_slot_ = T[size_t(id)].slot; }
    // Distance to the nearest deposit of each metal, over land and (at twice the cost) by sea.
    for (int r = 0; r < 3; ++r) {
        std::vector<float>& d = res_km_[r];
        d.assign(w.n, 1e30f);
        using Item = std::pair<float, uint32_t>;
        std::priority_queue<Item, std::vector<Item>, std::greater<Item>> q;
        for (size_t k = 0; k + 2 < w.rsrc.size(); k += 3)
            if (w.rsrc[k + 1] == uint32_t(r) && w.rsrc[k] < w.n) {
                d[w.rsrc[k]] = 0;
                q.push({0.0f, w.rsrc[k]});
            }
        const float limit = kResourceReach[r] * 1.5f;
        while (!q.empty()) {
            const auto [dc, c] = q.top();
            q.pop();
            if (dc > d[c]) continue;
            for (int k = 0; k < w.neighbour_count(c); ++k) {
                const int32_t m = w.nbrs[6 * c + k];
                if (m < 0) continue;
                const bool sea = w.land_fraction(uint32_t(m), 0.0f) < 0.3f;
                const float nd = dc + haversine_km(w, c, uint32_t(m)) * (sea ? 2.0f : 1.0f);
                if (nd >= d[m] || nd > limit) continue;
                d[m] = nd;
                q.push({nd, uint32_t(m)});
            }
        }
    }
    group_effects_.assign(TE_COUNT, {});
    special_effects_.assign(TE_COUNT, {});
    for (size_t i = 0; i < T.size(); ++i)
        for (const TechMod& m : T[i].effects) {
            if (T[i].holder == TH_COMMON) {
                TechMod x = m;
                x.what = uint8_t(T[i].slot);
                group_effects_[m.what].push_back(x);
            } else {
                special_effects_[m.what].push_back({T[i].slot, m});
            }
        }
    if (state_.tech_first.size() != T.size()) state_.tech_first.assign(T.size(), 0);
    tech_sizes();
    // A new game: everyone starts with what people knew in 10,000 BCE.
    if (state_.tick == 0) {
        uint64_t start = 0;
        for (int s = 0; s < T.common_count(); ++s)
            if (T[size_t(T.common(s))].start) start |= 1ull << s;
        for (uint64_t& m : state_.culture_tech) m |= start;
        Groups& G = state_.groups;
        for (size_t g = 0; g < G.slots(); ++g)
            if (G.pop[g] > 0)
                for (int s = 0; s < T.common_count(); ++s)
                    if (start >> s & 1) G.tech[g * kT + size_t(s)] = 255;
    }
}

void Simulation::tech_sizes() {
    const size_t nc = state_.cultures.size();
    const size_t old = state_.culture_tech.size();
    if (old < nc) {
        state_.culture_tech.resize(nc, 0);
        state_.culture_tech_ev.resize(nc * kT, 0);
        // A new people keeps what its parent knew, and how it came by it.
        for (size_t c = old; c < nc; ++c) {
            const uint32_t par = state_.cultures[c].parent;
            if (!par || par - 1 >= c) continue;
            state_.culture_tech[c] = state_.culture_tech[par - 1];
            std::copy_n(&state_.culture_tech_ev[size_t(par - 1) * kT], kT, &state_.culture_tech_ev[c * kT]);
        }
    }
    const size_t no = state_.orgs.size();
    if (state_.org_script.size() < no) {
        state_.org_tech.resize(no * kS, 0);
        state_.org_tech_ev.resize(no * kS, 0);
        state_.org_script.resize(no, 0);
    }
    if (state_.groups.tech.size() < state_.groups.slots() * kT) state_.groups.tech.resize(state_.groups.slots() * kT, 0);
}

// ------------------------------------------------------------------ conditions and modifiers

bool Simulation::geo_cond(uint32_t c, int cond) const {
    if (c < cell_geo_.size()) return cell_geo_[c] >> cond & 1;
    return geo_cond_slow(c, cond);
}

void Simulation::compute_cell_geo() {
    const uint32_t n = world_.n;
    if (cell_geo_static_.size() != n) {   // what never changes: rivers, rough ground, metals within reach
        cell_geo_static_.assign(n, 0);
        for (uint32_t c = 0; c < n; ++c)
            for (int k : {TCN_RIVER, TCN_RUGGED, TCN_COPPER, TCN_IRON})
                if (geo_cond_slow(c, k)) cell_geo_static_[c] |= 1u << k;
    }
    cell_geo_.resize(n);
    jobs_.parallel_for(n, 4096, [&](size_t b, size_t e, size_t) {
        for (size_t c = b; c < e; ++c) {
            uint32_t bits = cell_geo_static_[c];
            if (state_.land[c] >= 0.02f) {   // coasts move with the sea; dry and wooded land with the climate
                if (geo_cond_slow(uint32_t(c), TCN_COAST)) bits |= 1u << TCN_COAST;
                if (bits & (1u << TCN_COAST | 1u << TCN_RIVER)) bits |= 1u << TCN_WATERSIDE;
                if (state_.precip[c] < 450.0f) bits |= 1u << TCN_DRY;
                else if (state_.temp[c] > -3.0f) bits |= 1u << TCN_FOREST;
            }
            if (geo_cond_slow(uint32_t(c), TCN_TIN)) bits |= 1u << TCN_TIN;   // tin that reached the market
            cell_geo_[c] = bits;
        }
    });
}

bool Simulation::geo_cond_slow(uint32_t c, int cond) const {
    const World& w = world_;
    switch (cond) {
        case TCN_COAST: {
            if (state_.land[c] < 0.9f) return true;
            for (int k = 0; k < w.neighbour_count(c); ++k) {
                const int32_t m = w.nbrs[6 * c + k];
                if (m >= 0 && state_.land[m] < 0.5f && state_.ice[m] < 0.5f) return true;
            }
            return false;
        }
        case TCN_RIVER: {
            for (int k = 0; k < w.neighbour_count(c); ++k)
                if (w.eflg[size_t(w.nedg[6 * c + k])] & 3) return true;
            return w.upar[c] > 5e4f;
        }
        case TCN_WATERSIDE: return geo_cond_slow(c, TCN_COAST) || geo_cond_slow(c, TCN_RIVER);
        case TCN_DRY: return state_.precip[c] < 450.0f;
        case TCN_RUGGED: return w.rugg[c] > 450;
        case TCN_FOREST: return state_.precip[c] >= 450.0f && state_.temp[c] > -3.0f;
        case TCN_COPPER: return res_km_[0][c] <= kResourceReach[0];
        case TCN_TIN: return c < state_.cell_goods.size() && (state_.cell_goods[c] & CG_TIN);   // (trade.cpp)
        case TCN_IRON: return res_km_[2][c] <= kResourceReach[2];
        default: return false;
    }
}

uint32_t Simulation::group_conds(uint32_t g) const {
    const Groups& G = state_.groups;
    const uint32_t c = G.cell[g];
    const uint8_t lv = G.livelihood[g];
    uint32_t b = 0;
    auto set = [&](int k, bool v) { if (v) b |= 1u << k; };
    set(TCN_SETTLED, lv == LV_FARMING || lv == LV_AQUATIC);
    set(TCN_FARMING, lv == LV_FARMING);
    set(TCN_HERDING, lv == LV_HERDING);
    set(TCN_PRODUCERS, lv == LV_FARMING || lv == LV_HERDING);
    set(TCN_HERDS, (G.known[g] & species_.mask(ROLE_HERD)) != 0);
    set(TCN_HORSE, horse_bit_ >= 0 && (G.known[g] >> horse_bit_ & 1));
    b |= c < cell_geo_.size() ? cell_geo_[c] & ~(1u << TCN_WATERSIDE) : 0u;
    if (c >= cell_geo_.size())
        for (int k : {TCN_COAST, TCN_RIVER, TCN_DRY, TCN_RUGGED, TCN_FOREST, TCN_COPPER, TCN_TIN, TCN_IRON}) set(k, geo_cond_slow(c, k));
    set(TCN_WATERSIDE, (b & (1u << TCN_COAST | 1u << TCN_RIVER)) != 0 || lv == LV_AQUATIC);
    set(TCN_TOWN, c < cell_town_.size() && cell_town_[c]);
    set(TCN_DENSE, c < cell_pop_.size() && cell_pop_[c] >= 3000.0f);
    const uint32_t o = c < state_.cell_owner.size() ? state_.cell_owner[c] : 0;
    if (o && state_.cell_control[c] >= kProvinceControl) {
        const uint8_t lvl = state_.polities[o - 1].level;
        set(TCN_RULED, true);
        set(TCN_KINGDOM, lvl >= 2);
        set(TCN_STATE, lvl >= 3);
    }
    set(TCN_RAIDED, c < state_.raid_pressure.size() && state_.raid_pressure[c] > 0.3f);
    if (c < state_.climate_cause.size() && state_.climate_cause[c]) {
        const Event& e = state_.events[state_.climate_cause[c] - 1];
        set(TCN_DROUGHT, e.type == EV_DROUGHT);
    }
    return b;
}

float Simulation::group_mod(uint32_t g, int what) const {
    const Groups& G = state_.groups;
    if (size_t(g) * kT >= G.tech.size() || group_effects_.empty()) return 0.0f;
    const uint8_t* t = &G.tech[size_t(g) * kT];
    float s = 0;
    for (const TechMod& m : group_effects_[size_t(what)]) {
        const uint8_t p = t[m.what];
        if (!p) continue;
        if (m.where >= 0 && !geo_cond(G.cell[g], m.where)) continue;
        s += m.value * float(p) / 255.0f;
    }
    return s;
}

void Simulation::compute_polity_mods() {
    const size_t np = state_.polities.size();
    pol_mod_.assign(np * TE_COUNT, 0.0f);
    pol_know_.assign(np * kS, 0);
    tech_sizes();
    for (uint32_t o = 0; o < state_.orgs.size(); ++o) {
        const Organization& og = state_.orgs[o];
        if (og.ended != kAlive || !og.polity || (state_.polities[og.polity - 1].flags & PF_ENDED)) continue;
        for (int s = 0; s < kS; ++s)
            pol_know_[size_t(og.polity - 1) * kS + s] = std::max(pol_know_[size_t(og.polity - 1) * kS + s], state_.org_tech[size_t(o) * kS + s]);
    }
    for (uint32_t p = 0; p < np; ++p) {
        const Polity& po = state_.polities[p];
        if (po.flags & PF_ENDED) continue;
        float* m = &pol_mod_[size_t(p) * TE_COUNT];
        const uint32_t top = po.capital_cell < cell_top_.size() ? cell_top_[po.capital_cell] : 0;
        if (top && state_.groups.pop[top - 1] > 0)
            for (int k = 0; k < TE_COUNT; ++k) m[k] += group_mod(top - 1, k);
        for (int k = 0; k < TE_COUNT; ++k)
            for (const auto& [slot, mod] : special_effects_[size_t(k)]) {
                const uint8_t v = pol_know_[size_t(p) * kS + slot];
                if (!v) continue;
                if (mod.where >= 0 && !geo_cond(po.capital_cell, mod.where)) continue;
                m[k] += mod.value * float(v) / 255.0f;
            }
    }
}

bool Simulation::culture_literate(uint32_t cu) const { return cu < culture_lit_.size() && culture_lit_[cu]; }

uint32_t Simulation::new_inventor(uint32_t culture, uint32_t polity1, uint32_t org1, int32_t yr) {
    Rng rng(state_.seed, SYS_TECH, 0x1000000000ull + state_.figures.size(), uint64_t(yr - kStartYear));
    const uint8_t sex = state_.culture_traits[size_t(culture) * kTraits + T_GENDER] > 0.4f && rng.uniform() < 0.3 ? 1 : 0;
    const uint32_t f = new_figure(culture, polity1, yr - 25 - int32_t(rng.below(30)), sex, 0, 0, 0);
    Figure& fg = state_.figures[f];
    fg.role = FR_SCHOLAR;
    fg.talent[TL_LEARNING] = uint8_t(std::min(255.0, 120.0 + 60.0 * std::fabs(rng.normal())));
    fg.pers[P_DILIGENCE] = int8_t(std::max<int>(fg.pers[P_DILIGENCE], 20));
    if (org1) {
        fg.org = org1;
        fg.rank = 1;
        if (org1 - 1 < org_members_.size()) org_members_[org1 - 1].push_back(f);
    }
    return f;
}

// ------------------------------------------------------------------ the year

void Simulation::tech_year() {
    const World& w = world_;
    const TechTable& T = techs();
    const int32_t yr = int32_t(year());
    Groups& G = state_.groups;
    const uint32_t n = w.n;
    const size_t slots = G.slots();
    tech_sizes();
    if (state_.tech_first.size() != T.size()) state_.tech_first.assign(T.size(), 0);

    // Who can write this year (for naming inventors), and where the towns are.
    culture_lit_.assign(state_.cultures.size(), 0);
    if (T.writing >= 0) {
        const int ws = T[size_t(T.writing)].slot;
        for (uint32_t o = 0; o < state_.orgs.size(); ++o) {
            const Organization& og = state_.orgs[o];
            if (og.ended == kAlive && state_.org_tech[size_t(o) * kS + ws] >= kHeld && og.culture < culture_lit_.size())
                culture_lit_[og.culture] = 1;
        }
    }
    cell_town_.assign(n, 0);
    for (const Settlement& st : state_.settlements)
        if (st.alive && st.cell < n) cell_town_[st.cell] = 1;
    // The cell index from the population pass may be stale after merges; rebuild it.
    cell_head_.assign(n, kNone);
    group_next_.assign(slots, kNone);
    for (size_t i = slots; i-- > 0;) {
        if (G.pop[i] <= 0) continue;
        group_next_[i] = cell_head_[G.cell[i]];
        cell_head_[G.cell[i]] = uint32_t(i);
    }
    cell_pop_.assign(n, 0.0f);
    for (size_t i = 0; i < slots; ++i)
        if (G.pop[i] > 0) cell_pop_[G.cell[i]] += G.pop[i];
    // The web of people within two steps of each cell: what keeps a craft alive (an island's is small).
    std::vector<float> ring1(n, 0.0f), ring2(n, 0.0f);
    for (uint32_t c = 0; c < n; ++c)
        for (int k = 0; k < w.neighbour_count(c); ++k) {
            const int32_t m = w.nbrs[6 * c + k];
            if (m >= 0) ring1[c] += cell_pop_[m];
        }
    for (uint32_t c = 0; c < n; ++c)
        for (int k = 0; k < w.neighbour_count(c); ++k) {
            const int32_t m = w.nbrs[6 * c + k];
            if (m >= 0) ring2[c] += ring1[m];
        }
    // What is held well in each cell (who could teach it).
    cell_tmask_.assign(n, 0);
    const int nc = T.common_count();
    for (size_t i = 0; i < slots; ++i) {
        if (G.pop[i] <= 0) continue;
        const uint8_t* t = &G.tech[i * kT];
        uint64_t m = 0;
        for (int s = 0; s < nc; ++s)
            if (t[s] >= kWell) m |= 1ull << s;
        cell_tmask_[G.cell[i]] |= m;
    }

    struct Change { uint32_t group; uint8_t slot; uint8_t kind; uint32_t from; };   // kind 0 invented, 1 learned, 2+ lost (2 + reason)
    Intents<Change> changes;
    const size_t chunks = JobSystem::chunk_count(slots, kGroupChunk);
    changes.reset(chunks);
    jobs_.parallel_for(slots, kGroupChunk, [&](size_t b, size_t e, size_t ci) {
        for (size_t g = b; g < e; ++g) {
            const float p = G.pop[g];
            if (p <= 0) continue;
            const uint32_t c = G.cell[g];
            const uint32_t conds = group_conds(uint32_t(g));
            float near = 0;
            uint64_t nbr_mask = 0;
            for (int k = 0; k < w.neighbour_count(c); ++k) {
                const int32_t m = w.nbrs[6 * c + k];
                if (m < 0) continue;
                near += cell_pop_[m];
                nbr_mask |= cell_tmask_[m];
            }
            // Effective population: neighbours for working things out; and, for keeping a craft alive, also the
            // people two steps away (an island people is a small web).
            const float ep = p + 0.5f * (cell_pop_[c] - p) + 0.25f * near;
            const float keep = ep + 0.05f * ring2[c];
            const uint64_t here_mask = cell_tmask_[c];
            const uint32_t cu = G.culture[g];
            const float* tr = &state_.culture_traits[size_t(cu) * kTraits];
            const float* dv = &G.dev[g * kTraits];
            const float innov = dm::exp(0.8f * std::clamp(tr[T_INNOVATION] + dv[T_INNOVATION], -1.0f, 1.0f));
            const float open = 1.0f + 0.5f * std::clamp(tr[T_OPENNESS] + dv[T_OPENNESS], -1.0f, 1.0f);
            uint8_t* t = &G.tech[g * kT];
            Rng rng(state_.seed, SYS_TECH, g, uint64_t(yr - kStartYear));
            const uint64_t held = held_mask(t, nc);   // as the year began (what one learns this year counts next year)
            double odds[kT];
            uint8_t which[kT];
            int n_odds = 0;
            double total = 0;
            for (int s = 0; s < nc; ++s) {
                const TechDef& D = T[size_t(T.common(s))];
                const float need_pop = std::max(D.minpop, 1.0f);
                if (t[s]) {
                    // Practice keeps a craft alive; without it, or with too few hands, it fades.
                    if (t[s] == 255 && (D.when & ~conds) == 0 && keep >= need_pop && ep >= need_pop) continue;   // mastered and in use
                    uint8_t reason = 0;
                    float v = t[s];
                    if ((D.when & ~conds) == 0) v += (255.0f - v) * 0.08f * std::min(1.0f, ep / need_pop);
                    else { v -= 2.0f; reason = 2; }
                    if (keep < need_pop) {
                        const float short_by = 1.0f - keep / need_pop;
                        v -= 255.0f * 0.012f * short_by;
                        if (rng.uniform() < 0.004 * short_by) v *= 0.3f;
                        if (!reason) reason = 1;
                    }
                    if (v < 10.0f) {
                        t[s] = 0;
                        // Lost with no one nearby to learn it from again: the island case.
                        const uint32_t alone = ((here_mask | nbr_mask) >> s & 1) ? 0u : 1u;
                        changes.chunks[ci].push_back({uint32_t(g), uint8_t(s), uint8_t(2 + reason), alone});
                    } else {
                        t[s] = uint8_t(std::min(255.0f, v + 0.5f));
                    }
                    continue;
                }
                if ((D.when & ~conds) != 0) continue;
                const bool may_take = takes_met(D, held, 0), may_invent = needs_met(D, held, 0);
                if (!may_take && !may_invent) continue;
                // Learned from neighbours who know it well...
                float chance = 0;
                if (may_take && (here_mask >> s & 1)) chance = D.spread * open;
                else if (may_take && (nbr_mask >> s & 1)) chance = 0.5f * D.spread * open;
                if (chance > 0 && rng.uniform() < chance) {
                    t[s] = 50;
                    uint32_t from = c;
                    if (!(here_mask >> s & 1))
                        for (int k = 0; k < w.neighbour_count(c); ++k) {
                            const int32_t m = w.nbrs[6 * c + k];
                            if (m >= 0 && (cell_tmask_[m] >> s & 1)) { from = uint32_t(m); break; }
                        }
                    changes.chunks[ci].push_back({uint32_t(g), uint8_t(s), 1, from});
                    continue;
                }
                // ...or worked out here, when the need is pressing (all the chances are drawn at once, below).
                if (!may_invent || (D.invent & ~conds) != 0) continue;
                double pr = double(D.rate) * ep / 1000.0 * innov;
                for (const auto& [cond, f] : D.boosts)
                    if (conds >> cond & 1) pr *= f;
                if (pr > 0) {
                    odds[n_odds] = pr;
                    which[n_odds++] = uint8_t(s);
                    total += pr;
                }
            }
            if (total > 0) {
                double u = rng.uniform();
                if (u < total) {   // one invention at most a year; which one, by its share of the odds
                    for (int k = 0; k < n_odds; ++k) {
                        if (u < odds[k] || k + 1 == n_odds) {
                            t[which[k]] = 60;
                            changes.chunks[ci].push_back({uint32_t(g), which[k], 0, 0});
                            break;
                        }
                        u -= odds[k];
                    }
                }
            }
        }
    });

    // The year's firsts, as the chronicle tells them: once per people.
    struct Lost { uint32_t key; uint8_t reason; uint32_t group; };   // key = culture * kT + slot
    std::vector<Lost> lost;
    changes.apply([&](const Change& ch) {
        const uint32_t g = ch.group, s = ch.slot;
        const uint32_t cu = G.culture[g];
        const int id = T.common(int(s));
        const TechDef& D = T[size_t(id)];
        uint64_t& mask = state_.culture_tech[cu];
        uint32_t& cev = state_.culture_tech_ev[size_t(cu) * kT + s];
        if (ch.kind >= 2) {
            // Reason 1 (too few people) counts only where no neighbour could teach it back.
            const uint8_t reason = uint8_t(ch.kind - 2);
            lost.push_back({cu * uint32_t(kT) + s, reason == 1 && !ch.from ? uint8_t(3) : reason, g});
            return;
        }
        if (mask >> s & 1) return;   // this people already has it
        mask |= 1ull << s;
        if (ch.kind == 1) {
            // The source's own story is the cause.
            uint32_t src = 0;
            for (uint32_t i = cell_head_[ch.from]; i != kNone; i = group_next_[i])
                if (G.tech[size_t(i) * kT + s] >= kWell && G.culture[i] != cu) {
                    src = state_.culture_tech_ev[size_t(G.culture[i]) * kT + s];
                    break;
                }
            cev = src;
            if (!D.major || state_.cultures[cu].pop < 3000.0f) return;
            Event e;
            e.year = yr;
            e.type = EV_TECH_ADOPTED;
            e.culture = cu;
            e.culture2 = uint32_t(id);
            e.cell = G.cell[g];
            e.cause = src;
            cev = log_event(e);
            return;
        }
        // An invention. Need is its cause when need drove it.
        std::vector<CauseLink> causes;
        const uint32_t conds = group_conds(g);
        for (const auto& [cond, f] : D.boosts) {
            if (!(conds >> cond & 1)) continue;
            if (cond == TCN_DROUGHT && state_.climate_cause[G.cell[g]]) causes.push_back({state_.climate_cause[G.cell[g]], 1.0f});
            if (cond == TCN_RAIDED) {
                const uint32_t r = find_event(EV_RAID, cu);
                if (r) causes.push_back({r, 1.0f});
            }
        }
        Event e;
        e.year = yr;
        e.type = EV_INVENTION;
        e.culture = cu;
        e.culture2 = uint32_t(id);
        e.cell = G.cell[g];
        if (!state_.tech_first[size_t(id)]) e.flags |= 1;
        if (culture_literate(cu)) {
            const uint32_t o = state_.cell_owner[G.cell[g]];
            e.cell2 = new_inventor(cu, o, 0, yr) + 1;
        }
        cev = log_event(e, causes);
        if (!state_.tech_first[size_t(id)]) state_.tech_first[size_t(id)] = cev;
    });

    // Land masses this year (labelled only in years that need them): islands are those under 1.5M km2.
    bool any_alone = false;
    for (const Lost& l : lost) any_alone |= l.reason == 1;
    if (any_alone) {
        mass_.assign(n, -1);
        mass_area_.clear();
        std::vector<uint32_t> stack;
        for (uint32_t c0 = 0; c0 < n; ++c0) {
            if (mass_[c0] >= 0 || state_.land[c0] < 0.5f) continue;
            const int32_t id = int32_t(mass_area_.size());
            mass_area_.push_back(0.0f);
            stack.assign(1, c0);
            mass_[c0] = id;
            while (!stack.empty()) {
                const uint32_t c = stack.back();
                stack.pop_back();
                mass_area_[size_t(id)] += w.area[c];
                for (int k = 0; k < w.neighbour_count(c); ++k) {
                    const int32_t m = w.nbrs[6 * c + k];
                    if (m >= 0 && mass_[m] < 0 && state_.land[m] >= 0.5f) { mass_[m] = id; stack.push_back(uint32_t(m)); }
                }
            }
        }
    }
    auto island = [&](uint32_t c) { return mass_[c] >= 0 && mass_area_[size_t(mass_[c])] < 1.5e6f; };
    // A people loses a craft when the last of its groups does; and the chronicle notes it wherever a craft dies
    // out on an island for want of hands, with no one near to teach it again, even if kin elsewhere keep it.
    if (!lost.empty()) {
        std::sort(lost.begin(), lost.end(), [](const Lost& a, const Lost& b) {
            return a.key < b.key || (a.key == b.key && (a.reason < b.reason || (a.reason == b.reason && a.group < b.group)));
        });
        std::vector<uint64_t> present(state_.cultures.size(), 0);
        for (size_t i = 0; i < slots; ++i) {
            if (G.pop[i] <= 0) continue;
            const uint8_t* t = &G.tech[i * kT];
            uint64_t m = 0;
            for (int s = 0; s < nc; ++s)
                if (t[s]) m |= 1ull << s;
            present[G.culture[i]] |= m;
        }
        auto log_loss = [&](uint32_t cu, uint32_t s, uint32_t cell, uint16_t flags) {
            Event e;
            e.year = yr;
            e.type = EV_TECH_LOST;
            e.culture = cu;
            e.culture2 = uint32_t(T.common(int(s)));
            e.cell = cell;
            e.flags = flags;
            e.cause = state_.culture_tech_ev[size_t(cu) * kT + s];   // what it is losing (the story of how it came)
            log_event(e);
        };
        for (size_t k = 0; k < lost.size(); ++k) {
            if (k > 0 && lost[k].key == lost[k - 1].key) continue;   // the first (strongest reason) speaks for the people
            const uint32_t cu = lost[k].key / uint32_t(kT), s = lost[k].key % uint32_t(kT);
            const Culture& C = state_.cultures[cu];
            const bool gone = !(present[cu] >> s & 1) && (state_.culture_tech[cu] >> s & 1);
            const bool alive = !(C.flags & CF_ENDED) && C.pop >= 50.0f;
            const uint32_t g = lost[k].group;
            if (lost[k].reason == 1 && alive && G.pop[g] >= 200.0f && island(G.cell[g])) log_loss(cu, s, G.cell[g], 1);
            else if (gone && alive && lost[k].reason == 2 && T[size_t(T.common(int(s)))].major && C.pop >= 3000.0f) log_loss(cu, s, G.cell[g], 2);
            if (gone) {
                state_.culture_tech[cu] &= ~(1ull << s);
                state_.culture_tech_ev[size_t(cu) * kT + s] = 0;
            }
        }
    }
    special_tech_year(yr);
}

// ------------------------------------------------------------------ specialist knowledge

uint32_t Simulation::tech_carrier(uint32_t p, uint8_t holder, uint32_t cause) {
    const uint8_t kind = holder == TH_PRIESTS ? uint8_t(OK_PRIESTHOOD) : uint8_t(OK_SCRIBES);
    uint32_t best = kNone;
    for (const uint32_t o : living_orgs()) {
        const Organization& og = state_.orgs[o];
        if (og.ended == kAlive && og.polity == p + 1 && og.kind == kind && (best == kNone || og.power > state_.orgs[best].power)) best = o;
    }
    if (best != kNone) return best;
    const Polity& po = state_.polities[p];
    const int32_t yr = int32_t(year());
    if (po.level < 2) return kNone;   // a chief's household keeps no learned body
    if (kind == OK_PRIESTHOOD) {
        Rng rng(state_.seed, SYS_TECH, 0x2000000000ull + p, uint64_t(yr - kStartYear));
        const uint32_t lead = new_figure(po.culture, p + 1, yr - 30 - int32_t(rng.below(20)), 0, 0, 0, 0);
        state_.figures[lead].role = FR_HIGH_PRIEST;
        const uint32_t o = new_org(OK_PRIESTHOOD, p, lead, cause);
        if (o >= org_members_.size()) org_members_.resize(o + 1);
        state_.figures[lead].org = o + 1;
        state_.figures[lead].rank = 3;
        org_members_[o].push_back(lead);
        tech_sizes();
        return o;
    }
    const uint32_t lead = new_inventor(po.culture, p + 1, 0, yr);
    std::vector<CauseLink> causes;
    if (cause) causes.push_back({cause, 1.0f});
    if (org_members_.size() < state_.orgs.size()) org_members_.resize(state_.orgs.size());
    const uint32_t o = found_org(OK_SCRIBES, p + 1, po.culture, lead, po.capital + 1, 0, causes);
    Organization& og = state_.orgs[o];
    og.rule = OR_APPOINTED;
    og.status = OS_SANCTIONED;
    og.members = 30;
    og.power = 0.1f;
    og.loyalty = 0.75f;
    og.agenda[AG_INFLUENCE] = 40;
    og.agenda[AG_WEALTH] = 20;
    state_.figures[lead].rank = 3;
    tech_sizes();
    return o;
}

void Simulation::merge_org_knowledge(uint32_t from, uint32_t into) {
    tech_sizes();
    for (int s = 0; s < kS; ++s) {
        uint8_t& a = state_.org_tech[size_t(into) * kS + s];
        const uint8_t b = state_.org_tech[size_t(from) * kS + s];
        if (b > a) {
            a = b;
            state_.org_tech_ev[size_t(into) * kS + s] = state_.org_tech_ev[size_t(from) * kS + s];
        }
    }
    if (!state_.org_script[into]) state_.org_script[into] = state_.org_script[from];
}

void Simulation::org_knowledge_lost(uint32_t o, uint32_t cause, int only) {
    tech_sizes();
    const TechTable& T = techs();
    const Organization& og = state_.orgs[o];
    for (int s = 0; s < T.special_count(); ++s) {
        if (only >= 0 && s != only) continue;
        uint8_t& v = state_.org_tech[size_t(o) * kS + s];
        if (!v) continue;
        v = 0;
        // Does anyone else keep it: in the same realm, or (for free keepers) among the same people?
        const bool realm = og.polity && !(state_.polities[og.polity - 1].flags & PF_ENDED);
        bool kept = false;
        for (uint32_t x = 0; x < state_.orgs.size() && !kept; ++x) {
            const Organization& ox = state_.orgs[x];
            if (x == o || ox.ended != kAlive || state_.org_tech[size_t(x) * kS + s] < kHeld) continue;
            kept = realm ? ox.polity == og.polity : ox.culture == og.culture;
        }
        if (kept) continue;
        Event e;
        e.year = int32_t(year());
        e.type = EV_TECH_LOST;
        e.culture = og.culture;
        e.culture2 = uint32_t(T.special(s));
        e.cell = og.hq && og.hq - 1 < state_.settlements.size() ? state_.settlements[og.hq - 1].cell : 0;
        e.amount2 = realm ? float(og.polity) : 0.0f;
        e.flags = 4;
        std::vector<CauseLink> causes;
        if (cause) causes.push_back({cause, 1.0f});
        else if (og.polity) {
            const uint32_t fell = find_event(EV_POLITY_ENDS, og.polity - 1);
            if (fell) causes.push_back({fell, 1.0f});
        }
        if (state_.org_tech_ev[size_t(o) * kS + s]) causes.push_back({state_.org_tech_ev[size_t(o) * kS + s], 0.3f});
        log_event(e, causes);
    }
}

void Simulation::special_tech_year(int32_t yr) {
    const TechTable& T = techs();
    const int ns = T.special_count();
    if (!ns) return;
    tech_sizes();
    // Keepers practise while they serve a realm, and forget when cast adrift.
    for (uint32_t o = 0; o < state_.orgs.size(); ++o) {
        const Organization& og = state_.orgs[o];
        if (og.ended != kAlive) continue;
        const bool served = og.polity && !(state_.polities[og.polity - 1].flags & PF_ENDED);
        for (int s = 0; s < ns; ++s) {
            uint8_t& v = state_.org_tech[size_t(o) * kS + s];
            if (!v) continue;
            if (served) v = uint8_t(std::min(255.0f, v + (255.0f - v) * 0.05f + 0.5f));
            else if (v <= 8) org_knowledge_lost(o, 0, s);
            else v = uint8_t(v - 8);
        }
    }
    compute_polity_mods();   // this year's knowledge per realm
    // Realms in contact: shared borders, and tribute either way.
    const World& w = world_;
    const size_t np = state_.polities.size();
    std::vector<std::vector<uint32_t>> contact(np);
    for (uint32_t c = 0; c < w.n; ++c) {
        const uint32_t a = state_.cell_owner[c];
        if (!a) continue;
        for (int k = 0; k < w.neighbour_count(c); ++k) {
            const int32_t m = w.nbrs[6 * c + k];
            if (m < 0) continue;
            const uint32_t b = state_.cell_owner[m];
            if (b && b != a) contact[a - 1].push_back(b - 1);
        }
    }
    for (uint32_t p = 0; p < np; ++p) {
        const Polity& po = state_.polities[p];
        if ((po.flags & PF_ENDED) || !po.overlord) continue;
        contact[p].push_back(po.overlord - 1);
        contact[po.overlord - 1].push_back(p);
    }
    for (auto& v : contact) {
        std::sort(v.begin(), v.end());
        v.erase(std::unique(v.begin(), v.end()), v.end());
    }
    const std::vector<uint8_t> know = pol_know_;   // as the year began
    // Word travels further than teachers: realms within reach of trade hear that something exists.
    std::vector<std::vector<uint32_t>> heard(static_cast<size_t>(ns), std::vector<uint32_t>());
    for (uint32_t q = 0; q < np; ++q) {
        if (state_.polities[q].flags & PF_ENDED) continue;
        for (int s = 0; s < ns; ++s)
            if (know[size_t(q) * kS + s] >= kWell && T[size_t(T.special(s))].stimulus) heard[size_t(s)].push_back(state_.polities[q].capital_cell);
    }
    for (uint32_t p = 0; p < np; ++p) {
        const Polity& po = state_.polities[p];
        if (po.flags & PF_ENDED) continue;
        const uint32_t top = po.capital_cell < cell_top_.size() ? cell_top_[po.capital_cell] : 0;
        if (!top || state_.groups.pop[top - 1] <= 0) continue;
        const uint32_t g = top - 1;
        const uint8_t* common = &state_.groups.tech[size_t(g) * kT];
        uint32_t conds = group_conds(g);
        conds |= 1u << TCN_RULED;
        if (po.level >= 2) conds |= 1u << TCN_KINGDOM;
        if (po.level >= 3) conds |= 1u << TCN_STATE;
        const float* tr = &state_.culture_traits[size_t(po.culture) * kTraits];
        const float innov = dm::exp(0.8f * tr[T_INNOVATION]);
        const float open = 1.0f + 0.5f * tr[T_OPENNESS];
        const uint64_t held_common = held_mask(common, T.common_count());
        uint32_t held_special = 0;
        for (int s = 0; s < ns; ++s)
            if (know[size_t(p) * kS + s] >= kHeld) held_special |= 1u << s;
        Rng rng(state_.seed, SYS_TECH, 0x3000000000ull + p, uint64_t(yr - kStartYear));
        for (int s = 0; s < ns; ++s) {
            if (know[size_t(p) * kS + s]) continue;
            const int id = T.special(s);
            const TechDef& D = T[size_t(id)];
            if ((D.when & ~conds) != 0 || !needs_met(D, held_common, held_special)) continue;
            // Who nearby knows it well?
            uint32_t teacher = kNone;
            for (uint32_t q : contact[p])
                if (know[size_t(q) * kS + s] >= kWell && (teacher == kNone || know[size_t(q) * kS + s] > know[size_t(teacher) * kS + s])) teacher = q;
            bool learned = false, invented = false, stimulus = false;
            if (teacher != kNone && rng.uniform() < D.spread * open) learned = true;
            else if ((D.invent & ~conds) == 0) {
                double pr = double(D.rate) * std::max(po.pop, 0.0f) / 1000.0 * innov;
                for (const auto& [cond, f] : D.boosts)
                    if (conds >> cond & 1) pr *= f;
                if (D.stimulus) {
                    bool word = teacher != kNone;
                    for (uint32_t cc : heard[size_t(s)]) {
                        if (word) break;
                        word = haversine_km(world_, po.capital_cell, cc) < 2000.0f;
                    }
                    if (word) { pr *= 10.0; stimulus = true; }
                }
                if (rng.uniform() < pr) invented = true;
            }
            if (!learned && !invented) continue;
            if (po.level < 2 && tech_carrier(p, D.holder, 0) == kNone) continue;   // no one to keep it
            // The source's carrier (for causes and scripts).
            uint32_t src_org = kNone;
            if (learned)
                for (const uint32_t o : living_orgs())
                    if (state_.orgs[o].ended == kAlive && state_.orgs[o].polity == teacher + 1 &&
                        state_.org_tech[size_t(o) * kS + s] >= kWell) { src_org = o; break; }
            Event e;
            e.year = yr;
            e.type = learned ? EV_TECH_ADOPTED : EV_INVENTION;
            e.culture = po.culture;
            e.culture2 = uint32_t(id);
            e.cell = po.capital_cell;
            e.amount2 = float(p + 1);
            std::vector<CauseLink> causes;
            if (learned && src_org != kNone && state_.org_tech_ev[size_t(src_org) * kS + s])
                causes.push_back({state_.org_tech_ev[size_t(src_org) * kS + s], 1.0f});
            if (stimulus) {
                e.flags |= 2;
                // What they heard of: the teacher's knowledge, or else the first invention of it anywhere.
                bool found = false;
                for (uint32_t o = 0; o < state_.orgs.size() && teacher != kNone; ++o)
                    if (state_.orgs[o].ended == kAlive && state_.orgs[o].polity == teacher + 1 && state_.org_tech_ev[size_t(o) * kS + s]) {
                        causes.push_back({state_.org_tech_ev[size_t(o) * kS + s], 1.0f});
                        found = true;
                        break;
                    }
                if (!found && state_.tech_first[size_t(id)]) causes.push_back({state_.tech_first[size_t(id)], 0.5f});
            }
            if (invented && !state_.tech_first[size_t(id)]) e.flags |= 1;
            // The keepers: named inventors once the people can write (writing itself comes unsigned).
            uint32_t carrier = kNone;
            if (invented && culture_literate(po.culture) && id != T.writing) {
                carrier = tech_carrier(p, D.holder, 0);
                e.cell2 = new_inventor(po.culture, p + 1, carrier != kNone ? carrier + 1 : 0, yr) + 1;
            }
            // Writing: a script of its own, or one adapted from the teacher's.
            uint32_t script = 0;
            if (id == T.writing) {
                Script sc;
                sc.culture = po.culture;
                sc.polity = p + 1;
                sc.founded = yr;
                sc.stimulus = stimulus ? 1 : 0;
                if (learned && src_org != kNone && state_.org_script[src_org]) {
                    const uint32_t par = state_.org_script[src_org];
                    if (state_.scripts[par - 1].culture == po.culture) script = par;   // the same people's script
                    else {
                        sc.parent = par;
                        sc.kind = state_.scripts[par - 1].kind;
                        const double r = rng.uniform();
                        if (sc.kind < SK_ALPHABET && r < (sc.kind == SK_WORD_SIGNS ? 0.25 : 0.12)) sc.kind = uint8_t(sc.kind + 1);
                    }
                } else if (stimulus && rng.uniform() < 0.4) {
                    sc.kind = SK_SYLLABARY;
                }
                if (!script) {
                    state_.scripts.push_back(sc);
                    script = uint32_t(state_.scripts.size());
                }
                e.amount = float(script);
            }
            // Minor learning passes between realms without a chronicle line; its story stays the teacher's.
            const bool quiet = learned && !D.major;
            const uint32_t ev = quiet ? (causes.empty() ? 0 : causes[0].event) : log_event(e, causes);
            if (script && state_.scripts[script - 1].founded == yr && state_.scripts[script - 1].polity == p + 1 && !state_.scripts[script - 1].event)
                state_.scripts[script - 1].event = ev;
            if (invented && !state_.tech_first[size_t(id)]) state_.tech_first[size_t(id)] = ev;
            if (carrier == kNone) carrier = tech_carrier(p, D.holder, ev);
            if (carrier == kNone) continue;
            state_.org_tech[size_t(carrier) * kS + s] = learned ? 60 : 80;
            state_.org_tech_ev[size_t(carrier) * kS + s] = ev;
            if (script) state_.org_script[carrier] = script;
            // Priests learn their letters from the scribes.
            if (id == T.writing)
                for (const uint32_t o : living_orgs())
                    if (state_.orgs[o].ended == kAlive && state_.orgs[o].polity == p + 1 && state_.orgs[o].kind == OK_PRIESTHOOD) {
                        state_.org_tech[size_t(o) * kS + s] = std::max<uint8_t>(state_.org_tech[size_t(o) * kS + s], 40);
                        if (!state_.org_tech_ev[size_t(o) * kS + s]) state_.org_tech_ev[size_t(o) * kS + s] = ev;
                        if (!state_.org_script[o]) state_.org_script[o] = script;
                    }
        }
    }
}

}  // namespace sim8
