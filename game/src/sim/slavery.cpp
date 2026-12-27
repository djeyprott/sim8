// Slavery (design doc: "Slavery").
//
// The enslaved are population groups of their own, held by the free people of their cell. They keep their culture,
// language and knowledge until, over the generations, they take up their masters' ways. They come from war (a sacked
// town carried off, the people of a district driven home by raiders), from debt (farmers who sell themselves when
// famine leaves them nothing), and from birth (their children are born enslaved). They work their masters' fields and
// workshops: their labour yields the realm far more than a free farmer's dues. They die young and raise fewer
// children, so a slave-holding society must keep taking more. Some are freed by their masters each year; some slip
// away to free land beyond the border; where many are held together they rise, and are crushed, or break out, or
// now and then take a town and found a realm of their own. A ruler moved by compassion and faith can abolish
// slavery in his realm; a later one can bring it back.
//
// Stage 2 (design doc: "Slavery, stage 2"):
//   - Faith: a faith that holds no believer may be a slave (DO_SLAVERY < 0, faith.cpp) spares its own: captives of
//     the victor's faith are ransomed home, the hungry of the realm's faith may not sell themselves, and slaves who
//     take up their masters' faith are freed the sooner. So slaves come from other faiths.
//   - The slave trade: where slaves are more than masters want (the captives of raiders, of nomads, of lands with no
//     realm), they are sold along the roads of trade, market to market, toward rich realms that want more than they
//     have; a tenth die on the way. Buyers pay, sellers' realms are paid.
//   - Wars for captives (polity.cpp): a realm that wants more slaves than it has sends its warriors raiding its
//     neighbours for them, those of another faith first, and only those where its faith forbids enslaving believers.
//   - Abolition: where many free people hold a faith that no one may be a slave of a believer and all peoples are one,
//     and there are slaves among them, an abolition society may form. It grows, may be banned by the masters, and
//     presses the ruler: he abolishes slavery the sooner, the stronger it is.
#include <algorithm>
#include <cmath>

#include "core/dmath.h"
#include "core/rng.h"
#include "sim/simulation.h"

namespace sim8 {

namespace {
constexpr uint32_t kNone = 0xFFFFFFFFu;
}  // namespace

// The masters of a cell are its largest free group: the enslaved work their fields and herds and learn their crops.
uint32_t Simulation::enslave(uint32_t cell, uint32_t from, float people, uint32_t cause, uint8_t kind) {
    Groups& G = state_.groups;
    if (people < 1.0f || from >= G.slots() || cell >= world_.n || G.pop[from] < 0) return kNone;
    const uint32_t host = cell < cell_top_.size() && cell_top_[cell] && G.pop[cell_top_[cell] - 1] > 0 ? cell_top_[cell] - 1 : kNone;
    const uint8_t lv = host != kNone ? G.livelihood[host] : G.livelihood[from];
    const uint64_t known = host != kNone ? G.known[host] : G.known[from];
    const uint32_t culture = G.culture[from], language = G.language[from];
    float dev[kTraits];
    std::copy_n(&G.dev[size_t(from) * kTraits], kTraits, dev);
    const uint32_t ng = new_group(cell, culture, people, lv, known, language, dev, from);
    G.bond[ng] = kind;
    G.tribe[ng] = host != kNone ? G.tribe[host] : 0;   // (they belong with their masters' tribe, if any)
    G.stress[ng] = 0.5f;   // they arrive in chains, with nothing
    if (cause) add_stress_cause(ng, cause, 0.5f);
    return ng;
}

// What a realm's faith says of enslaving its own believers (+100 may, -100 none may); folk faiths permit it.
int Simulation::slave_rule(uint32_t p) const {
    if (p >= state_.polity_faith.size() || !state_.polity_faith[p]) return 60;
    return state_.religions[state_.polity_faith[p] - 1].doctrine[DO_SLAVERY];
}

// Captives are shared out among the estates of the victor's heartland: the capital and the land around it that it
// holds firmly, each taking no more than a fifth of its free people (the rest, at the capital).
void Simulation::enslave_in(uint32_t p, uint32_t from, float people, uint32_t cause) {
    const World& w = world_;
    if (p >= state_.polities.size() || people < 1.0f) return;
    // A faith that holds no believer may be a slave spares its own: they are ransomed home.
    Groups& G = state_.groups;
    const int rule = slave_rule(p);
    if (rule < 0 && from < G.slots() && G.pop[from] > 0 && state_.polity_faith[p] && G.faith[from] == state_.polity_faith[p] - 1) {
        const float spared = people * float(-rule) / 100.0f;
        G.pop[from] += spared;
        people -= spared;
        if (people < 1.0f) return;
    }
    const uint32_t cap = state_.polities[p].capital_cell;
    std::vector<uint32_t> cells{cap};
    for (size_t i = 0; i < cells.size() && cells.size() < 13; ++i)
        for (int k = 0; k < w.neighbour_count(cells[i]) && cells.size() < 13; ++k) {
            const int32_t m = w.nbrs[6 * size_t(cells[i]) + size_t(k)];
            if (m < 0 || state_.cell_owner[m] != p + 1 || state_.cell_control[m] < kProvinceControl ||
                std::find(cells.begin(), cells.end(), uint32_t(m)) != cells.end())
                continue;
            cells.push_back(uint32_t(m));
        }
    float room = 0;
    std::vector<float> fr(cells.size(), 0.0f);
    for (size_t i = 0; i < cells.size(); ++i) {
        const uint32_t c = cells[i];
        fr[i] = c < cell_people_.size() ? std::max(0.0f, cell_people_[c] - cell_bond_[c]) : 0.0f;
        room += 0.2f * fr[i];
    }
    const float scale = room > 0 ? std::min(1.0f, people / room) : 0.0f;
    float left = people;
    for (size_t i = 1; i < cells.size(); ++i) {   // (the capital takes what is left over)
        const float n = 0.2f * fr[i] * scale;
        if (n < 20.0f) continue;
        enslave(cells[i], from, n, cause);
        left -= n;
    }
    enslave(cap, from, left, cause);
}

// How many slaves a realm's masters want, as a share of its free people: more where rank matters and the ruler is
// greedy. Realms that forbid slavery want none; herders' confederations keep few and sell the rest.
float Simulation::slave_appetite(uint32_t p) const {
    if (p >= state_.polities.size()) return 0.02f;
    const Polity& po = state_.polities[p];
    if ((po.flags & PF_ENDED) || !slavery_lawful(p)) return 0.0f;
    if (po.flags & PF_NOMAD) return 0.02f;
    const float hier = state_.culture_traits[size_t(po.culture) * kTraits + T_HIERARCHY];
    const bool greedy = po.ruler && state_.figures[po.ruler - 1].pers[P_GREED] > 30;
    return 0.04f + 0.1f * std::max(0.0f, hier) + (greedy ? 0.04f : 0.0f);
}

// The slave trade: market to market along the roads of trade, from where there are more slaves than masters want
// to rich realms that want more than they have. A tenth die on the way.
void Simulation::slave_trade_year(int32_t yr) {
    const World& w = world_;
    Groups& G = state_.groups;
    const size_t np = state_.polities.size();
    auto& P = state_.polities;
    const float price = 3.0f * float(pol_.income_rate / pol_.soldier_pay) * kSlaveYield;   // (three years of a slave's labour)
    std::vector<float> appetite(np + 1, 0.02f);   // [0]: no realm's land
    for (uint32_t p = 0; p < np; ++p) appetite[p + 1] = slave_appetite(p);
    auto owner = [&](uint32_t c) { return c < state_.cell_owner.size() ? state_.cell_owner[c] : 0u; };
    auto sells = [&](uint32_t c) { const uint32_t o = owner(c); return !o || slavery_lawful(o - 1); };
    auto buys = [&](uint32_t c) {
        const uint32_t o = owner(c);
        return o && slavery_lawful(o - 1) && !(P[o - 1].flags & (PF_NOMAD | PF_ENDED)) && P[o - 1].level >= 2 && P[o - 1].treasury > 0;
    };
    std::vector<float> supply(w.n, -1.0f);   // (computed when first needed)
    auto supply_of = [&](uint32_t c) {
        if (supply[c] < 0) supply[c] = sells(c) ? std::max(0.0f, cell_bond_[c] - appetite[owner(c)] * std::max(0.0f, cell_people_[c] - cell_bond_[c])) : 0.0f;
        return supply[c];
    };
    std::vector<std::pair<uint32_t, uint32_t>> links;
    for (const TradeLink& l : state_.trade_links) {
        if (l.a >= state_.settlements.size() || l.b >= state_.settlements.size()) continue;
        const uint32_t a = state_.settlements[l.a].cell, b = state_.settlements[l.b].cell;
        if (a == b) continue;
        links.push_back({a, b});
        links.push_back({b, a});
    }
    std::sort(links.begin(), links.end());
    links.erase(std::unique(links.begin(), links.end()), links.end());
    std::vector<float> bought(np, 0.0f), died(np, 0.0f), from_most(np, 0.0f);
    std::vector<uint32_t> from_realm(np, kNone);
    std::vector<float> demand_left(w.n, -1.0f);
    std::vector<uint32_t> top_bond(w.n, kNone);   // each cell's largest group of slaves
    for (size_t g = 0; g < G.slots(); ++g)
        if (G.pop[g] > 0 && G.bond[g] && (top_bond[G.cell[g]] == kNone || G.pop[g] > G.pop[top_bond[G.cell[g]]])) top_bond[G.cell[g]] = uint32_t(g);
    for (const auto& [a, b] : links) {
        if (!buys(b) || supply_of(a) < 50.0f) continue;
        const uint32_t ob = owner(b) - 1;
        if (demand_left[b] < 0) demand_left[b] = std::max(0.0f, appetite[ob + 1] * std::max(0.0f, cell_people_[b] - cell_bond_[b]) - cell_bond_[b]);
        float m = std::min({0.15f * supply[a], 0.15f * demand_left[b], 2000.0f});
        if (m < 20.0f || P[ob].treasury < m * price) continue;
        // From the largest group of slaves there (not of the buyer's faith, where it forbids enslaving believers).
        const int rule = slave_rule(ob);
        const uint32_t bf = state_.polity_faith.size() > ob && state_.polity_faith[ob] ? state_.polity_faith[ob] - 1 : kNone;
        const uint32_t src = top_bond[a];
        if (src == kNone || (rule < 0 && G.faith[src] == bf)) continue;
        m = std::min(m, 0.5f * G.pop[src]);
        if (m < 20.0f) continue;
        G.pop[src] -= m;
        enslave(b, src, 0.9f * m, 0);
        supply[a] -= m;
        demand_left[b] -= 0.9f * m;
        P[ob].treasury -= m * price;
        const uint32_t oa = owner(a);
        if (oa) P[oa - 1].treasury += 0.8f * m * price;
        bought[ob] += 0.9f * m;
        died[ob] += 0.1f * m;
        if (m > from_most[ob]) { from_most[ob] = m; from_realm[ob] = oa ? oa - 1 : kNone; }
    }
    for (uint32_t p = 0; p < np; ++p) {
        if (bought[p] < 300.0f) continue;
        Event e;
        e.year = yr;
        e.type = EV_SLAVE_TRADE;
        e.culture2 = p;
        e.culture = from_realm[p];
        e.amount = bought[p];
        e.amount2 = died[p];
        log_event(e);
    }
}

void Simulation::slavery_year(int32_t yr) {
    const World& w = world_;
    const size_t np = state_.polities.size();
    if (state_.slave_law.size() < np) state_.slave_law.resize(np, SLAW_LAWFUL);
    Groups& G = state_.groups;
    const size_t slots = G.slots();
    auto& F = state_.figures;

    // Realms at war (their slaves see their chance) and the free people of each cell.
    std::vector<uint8_t> at_war(np, 0);
    for (const War& wr : state_.wars)
        if (wr.ended == kAlive) {
            if (wr.side[0] < np) at_war[wr.side[0]] = 1;
            if (wr.side[1] < np) at_war[wr.side[1]] = 1;
        }
    auto free_people = [&](uint32_t c) { return std::max(0.0f, cell_people_[c] - cell_bond_[c]); };
    auto free_land = [&](uint32_t c, uint32_t owner1) -> uint32_t {   // a neighbouring cell beyond the master's reach
        uint32_t best = kNone;
        for (int k = 0; k < w.neighbour_count(c); ++k) {
            const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
            if (m < 0 || state_.land[m] < 0.5f || state_.ice[m] >= 0.5f || state_.cell_owner[m] == owner1) continue;
            if (best == kNone || (!state_.cell_owner[m] && state_.cell_owner[best])) best = uint32_t(m);   // (the wilds first)
        }
        return best;
    };

    slave_trade_year(yr);

    // Per realm: debtors this year, and runaways.
    std::vector<float> debt(np, 0.0f), debt_famine(np, 0.0f), debt_most(np, 0.0f), fled(np, 0.0f), fled_most(np, 0.0f);
    std::vector<uint32_t> debt_cell(np, 0), debt_cause(np, 0), fled_from(np, 0), fled_to(np, 0);

    for (size_t g = 0; g < slots; ++g) {
        if (G.pop[g] <= 0) continue;
        const uint32_t c = G.cell[g];
        const uint32_t o = state_.cell_owner[c];
        if (G.bond[g]) {
            // No masters left (they fled or died), or a law that forbids it: the enslaved go free.
            if ((o && !slavery_lawful(o - 1)) || free_people(c) < 0.25f * cell_bond_[c]) {
                G.bond[g] = 0;
                continue;
            }
            Rng rng(state_.seed, SYS_SLAVERY, g, uint64_t(yr - kStartYear));
            const uint32_t master = cell_top_[c] ? cell_top_[c] - 1 : kNone;
            // Freed by their masters, now and then a household at a time (more often where rank matters less).
            const float hier = master != kNone ? std::clamp(state_.culture_traits[size_t(G.culture[master]) * kTraits + T_HIERARCHY], -1.0f, 1.0f) : 0.0f;
            // Slaves who have taken up a faith that holds no believer may be a slave are freed the sooner.
            const int rule = o ? slave_rule(o - 1) : 60;
            const bool believers = o && rule < 0 && state_.polity_faith[o - 1] && G.faith[g] == state_.polity_faith[o - 1] - 1;
            if (rng.uniform() < 10.0 * kManumission * (1.0 - 0.5 * hier) * (believers ? 1.0 - 3.0 * rule / 100.0 : 1.0) && G.pop[g] >= 20.0f) {
                const float freed = 0.1f * G.pop[g];
                float dev[kTraits];
                std::copy_n(&G.dev[g * kTraits], kTraits, dev);
                G.pop[g] -= freed;
                new_group(c, G.culture[g], freed, G.livelihood[g], G.known[g], G.language[g], dev, uint32_t(g));
            }
            // Over the generations, they take up their masters' ways and speech (but not their freedom).
            if (master != kNone && G.culture[master] != G.culture[g] && rng.uniform() < 0.03) {
                const float* tr = state_.culture_traits.data();
                for (int t = 0; t < kTraits; ++t) {
                    const float mine = tr[size_t(G.culture[g]) * kTraits + t] + G.dev[g * kTraits + t];
                    G.dev[g * kTraits + t] = 0.5f * (mine - tr[size_t(G.culture[master]) * kTraits + t]);
                }
                state_.cultures[G.culture[g]].absorbed_by = G.culture[master] + 1;
                const uint32_t was = G.culture[g];
                G.culture[g] = G.culture[master];
                folk_follows(uint32_t(g), was);
            }
            if (master != kNone && G.language[master] != G.language[g] && rng.uniform() < 0.03) G.language[g] = G.language[master];
            // Flight: at the edge of the realm, some slip away to free land (more when the realm is at war or weak).
            if (o) {
                const Polity& po = state_.polities[o - 1];
                const double chance = 0.03 * (at_war[o - 1] ? 2.0 : 1.0) * (1.5 - po.legitimacy);
                if (G.pop[g] >= 20.0f && rng.uniform() < chance) {
                    const uint32_t to = free_land(c, o);
                    if (to != kNone) {
                        const float go = 0.1f * G.pop[g];
                        float dev[kTraits];
                        std::copy_n(&G.dev[g * kTraits], kTraits, dev);
                        G.pop[g] -= go;
                        new_group(to, G.culture[g], go, G.livelihood[g], G.known[g], G.language[g], dev, uint32_t(g));
                        fled[o - 1] += go;
                        if (go > fled_most[o - 1]) {
                            fled_most[o - 1] = go;
                            fled_from[o - 1] = c;
                            fled_to[o - 1] = to;
                        }
                    }
                }
            }
            continue;
        }
        // Debt: farming families that hunger has left with nothing sell themselves to richer ones; and, in kingdoms
        // and states, where farmers crowd their land, the poorest fall behind on what they owe temples, lords and
        // lenders, year after year, and are sold for it (the commonest road into slavery in Mesopotamia and the Levant).
        const bool starving = G.stress[g] > 0.5f && G.stores[g] <= 0.02f * G.pop[g];
        const float crowd = c < state_.cell_crowd.size() ? std::clamp((state_.cell_crowd[c] - 0.8f) / 0.2f, 0.0f, 1.0f) : 0.0f;
        const bool creditors = o && state_.polities[o - 1].level >= 2 && crowd > 0;
        if (o && slavery_lawful(o - 1) && !nomad(o - 1) && G.livelihood[g] == LV_FARMING && (starving || creditors) && G.pop[g] >= 50.0f) {
            const float sold = (starving ? kDebtBondage : kDebtCreep * crowd) * G.pop[g];
            const uint32_t why = G.last_famine[g] && state_.events[G.last_famine[g] - 1].year >= yr - 5 ? G.last_famine[g]
                                                                                                            : state_.climate_cause[c];
            if (slave_rule(o - 1) < 0 && state_.polity_faith[o - 1] && G.faith[g] == state_.polity_faith[o - 1] - 1) continue;   // (not among believers)
            if (serf_share(c) >= 0.3f) {   // where lords hold the land, the hungry commend themselves to them as serfs instead
                const float ff = std::max(1.0f, cell_tilled_[c] - cell_bond_[c]);
                state_.cell_serf[c] = std::min(0.95f, state_.cell_serf[c] + sold / ff);
                continue;
            }
            G.pop[g] -= sold;
            enslave(c, uint32_t(g), sold, why, kBondDebt);
            debt[o - 1] += sold;
            if (starving) debt_famine[o - 1] += sold;
            if (sold > debt_most[o - 1]) {
                debt_most[o - 1] = sold;
                debt_cell[o - 1] = c;
                debt_cause[o - 1] = why;
            }
        }
    }
    for (uint32_t p = 0; p < np; ++p) {
        // (Famine's sales, when they come, at once; debt's slow toll, when it mounts up.)
        // (The slow toll is told once a generation, as about 25 years of this year's.)
        const bool famine_sales = debt_famine[p] >= 300.0f;
        if (famine_sales || (yr % 25 == 0 && 25.0f * debt[p] >= 300.0f)) {
            Event e;
            e.year = yr;
            e.type = EV_DEBT_BONDAGE;
            e.culture2 = p;
            e.cell = debt_cell[p];
            e.amount = famine_sales ? debt[p] : 25.0f * debt[p];
            e.flags = famine_sales ? 0 : 1;
            log_event(e, e.flags ? std::vector<CauseLink>{} : std::vector<CauseLink>{{debt_cause[p], 1.0f}});
        }
        if (fled[p] >= 300.0f) {
            Event e;
            e.year = yr;
            e.type = EV_SLAVES_FLEE;
            e.culture2 = p;
            e.cell = fled_from[p];
            e.cell2 = fled_to[p];
            e.amount = fled[p];
            log_event(e);
        }
    }

    // Revolts: where many are held together. Each realm's worst district: a cell and its neighbours in the realm.
    build_cell_people();
    std::vector<float> worst(np, 0.0f);
    std::vector<uint32_t> worst_cell(np, kNone);
    for (uint32_t c = 0; c < w.n; ++c) {
        const uint32_t o = state_.cell_owner[c];
        if (!o || cell_bond_[c] < 100.0f) continue;
        float d = cell_bond_[c];
        for (int k = 0; k < w.neighbour_count(c); ++k) {
            const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
            if (m >= 0 && state_.cell_owner[m] == o) d += cell_bond_[m];
        }
        if (d > worst[o - 1]) {
            worst[o - 1] = d;
            worst_cell[o - 1] = c;
        }
    }
    // The enslaved by cell (the groups only lose their chains or shrink below, so it holds; each is looked at again).
    std::vector<std::pair<uint32_t, uint32_t>> bonded;   // (cell, group)
    for (size_t g = 0; g < slots && g < G.slots(); ++g)
        if (G.pop[g] > 0 && G.bond[g]) bonded.push_back({G.cell[g], uint32_t(g)});
    std::sort(bonded.begin(), bonded.end());
    auto enslaved_in = [&](const std::vector<uint32_t>& district) {   // in group order, as a scan of all would find them
        std::vector<uint32_t> out;
        for (const uint32_t d : district) {
            for (auto it = std::lower_bound(bonded.begin(), bonded.end(), std::make_pair(d, 0u)); it != bonded.end() && it->first == d; ++it)
                if (G.pop[it->second] > 0 && G.bond[it->second]) out.push_back(it->second);
        }
        std::sort(out.begin(), out.end());
        return out;
    };
    for (uint32_t p = 0; p < np; ++p) {
        if (worst_cell[p] == kNone || (state_.polities[p].flags & PF_ENDED)) continue;
        const uint32_t c = worst_cell[p];
        std::vector<uint32_t> district{c};
        for (int k = 0; k < w.neighbour_count(c); ++k) {
            const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
            if (m >= 0 && state_.cell_owner[m] == p + 1) district.push_back(uint32_t(m));
        }
        float people = 0;
        for (uint32_t d : district) people += cell_people_[d];
        const float held = worst[p], share = held / std::max(people, 1.0f);
        // The hardest-pressed of them, the cause of their grievance.
        uint32_t lead = kNone;
        const std::vector<uint32_t> chained = enslaved_in(district);
        for (const uint32_t g : chained)
            if (lead == kNone || G.pop[g] > G.pop[lead]) lead = g;
        if (lead == kNone) continue;
        Polity& po = state_.polities[p];
        Rng rng(state_.seed, SYS_SLAVERY, uint64_t(p) * 3 + 1, uint64_t(yr - kStartYear));
        const double chance = 0.008 * std::clamp(held / 5000.0, 0.0, 2.0) * (0.5 + 2.0 * share) * (0.6 + G.stress[lead]) *
                              (1.2 - po.legitimacy) * (at_war[p] ? 1.5 : 1.0);
        if (rng.uniform() >= chance) continue;
        const float rebels = 0.25f * held;
        const float local = po.army * state_.cell_control[c];
        const bool win = rng.uniform() < rebels / std::max(rebels + 5.0f * local, 1.0f);   // (the slaves are unarmed)
        const uint32_t town = win && rebels >= 2500.0f && rng.uniform() < 0.5 ? province_town(p, c) : 0;
        uint32_t to = kNone;
        if (win && !town)
            for (uint32_t d : district)
                if ((to = free_land(d, p + 1)) != kNone) break;
        const uint8_t outcome = town ? 2 : (win && to != kNone) ? 1 : 0;
        Event e;
        e.year = yr;
        e.type = EV_SLAVE_REVOLT;
        e.culture2 = p;
        e.culture = G.culture[lead];
        e.cell = c;
        e.amount2 = rebels;
        e.flags = outcome;
        e.amount = outcome == 0 ? 0.3f * rebels * float(0.6 + 0.8 * rng.uniform())   // killed fighting, and put to death after
                                : 0.1f * rebels * float(0.6 + 0.8 * rng.uniform());
        std::vector<CauseLink> causes;
        for (int k = 0; k < 3; ++k)
            if (G.stress_ev[size_t(lead) * 3 + k]) causes.push_back({G.stress_ev[size_t(lead) * 3 + k], G.stress_amt[size_t(lead) * 3 + k]});
        if (outcome == 2) e.cell2 = uint32_t(np) + 1;   // the realm they found (made below)
        if (outcome == 1) e.cell2 = to + 1;
        const uint32_t ev = log_event(e, causes);
        // The dead come out of the district's enslaved; the survivors are freed (2), or flee (1), or stay in chains (0).
        const float dead_share = std::min(0.9f, e.amount / held);
        const float flee_share = outcome == 1 ? std::min(0.9f, (rebels - e.amount) / held) : 0.0f;
        for (const uint32_t g : chained) {
            if (G.pop[g] <= 0 || !G.bond[g]) continue;
            G.pop[g] = std::max(1.0f, G.pop[g] * (1.0f - dead_share));
            add_stress_cause(uint32_t(g), ev, 0.3f);
            if (outcome == 2) G.bond[g] = 0;
            if (outcome == 1) {
                const float go = G.pop[g] * flee_share;
                if (go >= 1.0f) {
                    float dev[kTraits];
                    std::copy_n(&G.dev[g * kTraits], kTraits, dev);
                    G.pop[g] -= go;
                    new_group(to, G.culture[g], go, G.livelihood[g], G.known[g], G.language[g], dev, uint32_t(g));
                }
            }
        }
        if (outcome) {
            po.legitimacy = std::max(0.0f, po.legitimacy - 0.08f);
            add_legitimacy_cause(p, ev, 0.08f);
        }
        if (outcome == 2) {
            // A leader of the freed, their realm (which will hold no slaves), and their host.
            const uint32_t cu = state_.events[ev - 1].culture;
            const uint32_t lf = new_figure(cu, 0, yr - 22 - int32_t(rng.below(20)), 0, 0, 0, 0);
            F[lf].pers[P_BOLDNESS] = int8_t(std::max<int>(F[lf].pers[P_BOLDNESS], 40));
            const uint32_t nr = new_polity(cu, town - 1, lf, p + 1, 4, {{ev, 1.0f}}, 1);
            state_.events[ev - 1].cell2 = nr + 1;
            if (state_.slave_law.size() <= nr) state_.slave_law.resize(nr + 1, SLAW_LAWFUL);
            state_.slave_law[nr] = SLAW_ABOLISHED;
            state_.polities[nr].army = rebels - e.amount;
            rebellion_war(p, nr, false, ev, yr);
        }
    }

    // Laws. A compassionate, devout ruler of a realm where rank matters little may abolish slavery; it costs him the
    // goodwill of the masters, more the more they hold. A greedy, hard one may bring it back.
    const size_t np2 = state_.polities.size();
    if (state_.slave_law.size() < np2) state_.slave_law.resize(np2, SLAW_LAWFUL);
    std::vector<float> held_by(np2, 0.0f);
    for (uint32_t c = 0; c < w.n; ++c)
        if (state_.cell_owner[c] && cell_bond_[c] > 0) held_by[state_.cell_owner[c] - 1] += cell_bond_[c];
    // Conscience: the free people of each realm whose faith holds that no believer may be a slave and all peoples are
    // one; and each realm's abolition society, if it has one.
    std::vector<float> conscience(np2, 0.0f), free_pop(np2, 0.0f);
    std::vector<uint32_t> conscience_faith(np2, kNone);
    {
        std::vector<std::pair<uint64_t, float>> v;   // (realm << 32 | faith, free people) of the faiths of conscience
        for (size_t g = 0; g < G.slots(); ++g) {
            if (G.pop[g] <= 0 || G.bond[g]) continue;
            const uint32_t o = state_.cell_owner[G.cell[g]];
            if (!o || o > np2) continue;
            free_pop[o - 1] += G.pop[g];
            const Religion& r = state_.religions[G.faith[g]];   // (the more firmly it holds it, the more they count)
            if (r.doctrine[DO_SLAVERY] < 0 && r.doctrine[DO_UNIVERSAL] >= -20)
                v.push_back({uint64_t(o - 1) << 32 | G.faith[g], G.pop[g] * std::min(1.0f, -float(r.doctrine[DO_SLAVERY]) / 50.0f)});
        }
        std::sort(v.begin(), v.end());
        std::vector<float> best(np2, 0.0f);
        for (size_t i = 0; i < v.size();) {
            size_t j = i;
            float s = 0;
            while (j < v.size() && v[j].first == v[i].first) s += v[j++].second;
            const uint32_t p = uint32_t(v[i].first >> 32);
            conscience[p] += s;
            if (s > best[p]) { best[p] = s; conscience_faith[p] = uint32_t(v[i].first & 0xFFFFFFFFu); }
            i = j;
        }
        for (uint32_t p = 0; p < np2; ++p) conscience[p] /= std::max(free_pop[p], 1.0f);
    }
    std::vector<uint32_t> society(np2, kNone);
    for (uint32_t o = 0; o < state_.orgs.size(); ++o) {
        const Organization& og = state_.orgs[o];
        if (og.kind == OK_ABOLITIONISTS && og.ended == kAlive && og.polity && og.polity <= np2) society[og.polity - 1] = o;
    }
    // Those held in each realm for debt.
    std::vector<float> own_bond(np2, 0.0f);
    for (size_t g = 0; g < G.slots(); ++g) {
        if (G.pop[g] <= 0 || G.bond[g] != kBondDebt) continue;
        const uint32_t o = state_.cell_owner[G.cell[g]];
        if (o && o <= np2) own_bond[o - 1] += G.pop[g];
    }
    for (uint32_t p = 0; p < np2; ++p) {
        Polity& po = state_.polities[p];
        if ((po.flags & (PF_ENDED | PF_NOMAD)) || !po.ruler || F[po.ruler - 1].died != kAlive || po.founded == yr) continue;
        const Figure& r = F[po.ruler - 1];
        // Debts cancelled: now and then (often at the start of a reign) a king cancels his people's debts and frees
        // those of them sold for debt, to win their hearts and keep the farmers who fill his armies and pay his taxes
        // (the Babylonian andurārum and mīšarum, the Hebrew jubilee). Foreign captives stay in chains.
        if (state_.slave_law[p] == SLAW_LAWFUL && po.level >= 2 && own_bond[p] >= 200.0f &&
            Rng(state_.seed, SYS_SLAVERY, uint64_t(p) * 3 + 2 + (1ull << 40), uint64_t(yr - kStartYear)).uniform() <
                0.008 * (1.0 + std::max(0, int(r.pers[P_COMPASSION])) / 100.0) * (po.legitimacy < 0.5f ? 1.5 : 1.0)) {
            Event e;
            e.year = yr;
            e.type = EV_DEBT_REMISSION;
            e.culture2 = p;
            e.cell = po.ruler - 1;
            e.amount = own_bond[p];
            // (Not all: some debts were exempt, and creditors hid their bondsmen or bought them back.)
            float freed = 0;
            for (size_t g = 0; g < G.slots(); ++g)
                if (G.pop[g] > 0 && G.bond[g] == kBondDebt && state_.cell_owner[G.cell[g]] == p + 1 &&
                    Rng(state_.seed, SYS_SLAVERY, uint64_t(g) * 4 + 3 + (1ull << 41), uint64_t(yr - kStartYear)).uniform() < 0.6) {
                    G.bond[g] = 0;
                    freed += G.pop[g];
                }
            if (freed >= 1.0f) {
                e.amount = freed;
                const uint32_t ev = log_event(e);
                po.legitimacy = std::min(1.0f, po.legitimacy + 0.05f);
                add_legitimacy_cause(p, ev, 0.05f);
            }
        }
        Rng rng(state_.seed, SYS_SLAVERY, uint64_t(p) * 3 + 2, uint64_t(yr - kStartYear));
        const float hier = state_.culture_traits[size_t(po.culture) * kTraits + T_HIERARCHY];
        const float share = held_by[p] / std::max(po.pop, 1.0f);
        const int rule = slave_rule(p);
        // An abolition society forms where conscience meets slavery; it grows with its faith, and the masters may
        // have it banned.
        if (state_.slave_law[p] == SLAW_LAWFUL && po.level >= 2 && society[p] == kNone && share >= 0.01f && conscience[p] > 0.05f &&
            rng.uniform() < 0.003 * conscience[p] * (admin_capacity(p) >= 0.5f ? 2.0 : 1.0)) {
            const int32_t born = yr - 30 - int32_t(rng.below(15));
            const uint32_t f = new_figure(po.culture, p + 1, born, rng.uniform() < 0.3 ? 1 : 0, 0, 0, 0);
            state_.figures[f].pers[P_COMPASSION] = int8_t(std::max<int>(state_.figures[f].pers[P_COMPASSION], 70));
            Event e;
            e.year = yr;
            e.type = EV_ABOLITIONISTS;
            e.culture2 = p;
            e.cell = f;
            e.culture = conscience_faith[p];
            e.amount = held_by[p];
            const uint32_t ev = log_event(e, conscience_faith[p] != kNone && state_.religions[conscience_faith[p]].cause
                                                 ? std::vector<CauseLink>{{state_.religions[conscience_faith[p]].cause, 0.5f}}
                                                 : std::vector<CauseLink>{});
            const uint32_t hq = po.capital < state_.settlements.size() ? po.capital + 1 : 0;
            society[p] = found_org(OK_ABOLITIONISTS, p + 1, po.culture, f, hq, 0, {{ev, 1.0f}});
            state_.orgs[society[p]].religion = conscience_faith[p] != kNone ? conscience_faith[p] + 1 : 0;
            state_.orgs[society[p]].grievance = ev;
        }
        float push = 0;   // the society's weight on the ruler
        if (society[p] != kNone) {
            Organization& og = state_.orgs[society[p]];
            const float grow = 0.03f * conscience[p] - 0.02f * std::min(1.0f, 4.0f * share) * (og.status == OS_BANNED ? 2.0f : 1.0f);
            og.power = std::clamp(og.power + grow, 0.0f, 1.0f);
            og.members = og.power * conscience[p] * free_pop[p] * 0.01f;
            if (og.status != OS_BANNED && r.pers[P_GREED] > 30 && share > 0.05f && rng.uniform() < 0.02 * (r.pers[P_GREED] - 30) / 70.0) {
                og.status = OS_BANNED;   // (the masters have the ruler's ear)
                og.power *= 0.5f;
                Event e;
                e.year = yr;
                e.type = EV_ABOLITIONISTS;
                e.culture2 = p;
                e.cell = po.ruler - 1;
                e.flags = 1;
                log_event(e, {{og.grievance, 1.0f}});
            } else if (og.status == OS_BANNED && r.pers[P_GREED] <= 0 && rng.uniform() < 0.05) {
                og.status = OS_TOLERATED;
            }
            if (state_.slave_law[p] != SLAW_LAWFUL) {   // (its work is done)
                og.ended = yr;
                society[p] = kNone;
            } else push = og.power;
        }
        if (state_.slave_law[p] == SLAW_LAWFUL) {
            // The ruler: compassionate and devout where rank matters little, or of a faith that holds no believer may
            // be a slave; pressed by a society.
            const double faith_push = 1.0 + 2.0 * std::max(0, -rule) / 100.0;
            // (Outright abolition needs a founded faith's conscience: before the Axial Age, rulers cancelled debts but
            // never questioned slavery itself.)
            const bool founded = state_.polity_faith[p] && (state_.religions[state_.polity_faith[p] - 1].flags & RF_FOUNDED);
            const bool kind = founded && r.pers[P_COMPASSION] > 40 && r.pers[P_PIETY] > 20 && (hier < 0.2f || rule < -50);
            double chance = kind ? 0.0015 * (r.pers[P_COMPASSION] - 40) / 60.0 * faith_push : 0.0;
            chance += 0.004 * push * (1.0 + std::max(0, int(r.pers[P_COMPASSION])) / 100.0) * faith_push;
            chance *= std::max(0.0, 1.0 - 4.0 * share) + 0.3 * push;
            if (po.level < 2 || rng.uniform() >= chance) continue;
            state_.slave_law[p] = SLAW_ABOLISHED;
            Event e;
            e.year = yr;
            e.type = EV_ABOLITION;
            e.culture2 = p;
            e.cell = po.ruler - 1;
            e.amount = held_by[p];
            e.flags = push > 0 ? 1 : 0;   // (pressed by an abolition society)
            const uint32_t ev = log_event(e, society[p] != kNone ? std::vector<CauseLink>{{state_.orgs[society[p]].grievance, 1.0f}}
                                                                 : std::vector<CauseLink>{});
            if (society[p] != kNone) state_.orgs[society[p]].ended = yr;
            const float cost = std::min(0.15f, 0.5f * share);
            po.legitimacy = std::max(0.0f, po.legitimacy - cost);
            add_legitimacy_cause(p, ev, cost);
            for (size_t g = 0; g < G.slots(); ++g)
                if (G.pop[g] > 0 && G.bond[g] && state_.cell_owner[G.cell[g]] == p + 1) G.bond[g] = 0;
        } else if (r.pers[P_GREED] > 40 && r.pers[P_COMPASSION] < 0 && rng.uniform() < 0.01) {
            state_.slave_law[p] = SLAW_LAWFUL;
            Event e;
            e.year = yr;
            e.type = EV_SLAVERY_RESTORED;
            e.culture2 = p;
            e.cell = po.ruler - 1;
            log_event(e);
        }
    }
}

}  // namespace sim8
