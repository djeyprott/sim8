// Trade, stage 1 (design doc: "A light trade layer").
//
// Every living town is a market. Each year it gathers what its hinterland (the land nearer to it than to any other
// market, by the travel costs armies use) produces and wants: grain and livestock from its farmers and herders, salt,
// copper, tin and iron from deposits its people know how to work, luxuries (gold, silver, obsidian, lapis, jade, amber,
// turquoise), crafts made in the town, and bronze where copper and tin meet a town that can cast it. A good's price
// at a market rises with what is wanted there against what is held. Then, in a few passes, goods move along the links
// between neighbouring markets from cheaper to dearer, whenever the gap beats the cost of carrying them; so tin from a
// distant mine reaches a far city over years, through many hands. Stage 1: nothing else depends on it yet.
#include <algorithm>
#include <cmath>
#include <queue>

#include "core/dmath.h"
#include "core/rng.h"
#include "sim/simulation.h"
#include "sim/tech.h"

namespace sim8 {

namespace {
// Base prices (person-years of food per unit) and how heavy each is to carry.
constexpr float kBase[kGoods] = {1.0f, 1.5f, 2.0f, 4.0f, 8.0f, 4.0f, 20.0f, 3.0f, 10.0f};
constexpr float kWeight[kGoods] = {3.0f, 1.5f, 1.5f, 1.0f, 0.6f, 1.0f, 0.2f, 1.0f, 0.5f};
constexpr float kSpoil[kGoods] = {0.2f, 0.1f, 0.02f, 0.02f, 0.02f, 0.02f, 0.01f, 0.05f, 0.02f};
constexpr float kMaxDist = 15.0f;   // a market's hinterland reaches this far (travel cost)
constexpr float kSeaCost = 2.5f;    // a stretch of sea, hugging the coast
constexpr int kPasses = 3;
constexpr float kToll = 0.02f;        // a realm's dues on what leaves and on what enters its towns' markets
constexpr float kHouseCut = 0.05f;    // a merchant house's profit on what it carries on its own routes
constexpr float kHomeCut = 0.01f;     // ... and its commission on trade through its home market
constexpr int kMaxPosts = 6;
// World resource kinds (bake/curated.py): 0 copper 1 tin 2 iron 3 gold 4 silver 5 salt 6 obsidian 7 lapis 8 jade
// 9 amber 10 turquoise.
enum { DK_COPPER, DK_TIN, DK_IRON, DK_GOLD, DK_SILVER, DK_SALT, DK_OBSIDIAN, DK_LAPIS, DK_JADE, DK_AMBER, DK_TURQUOISE, DK_COUNT };
}  // namespace

const char* good_name(int g) {
    static const char* k[kGoods] = {"grain", "livestock", "salt", "copper", "tin", "iron", "luxuries", "crafts", "bronze"};
    return g >= 0 && g < kGoods ? k[g] : "?";
}

void Simulation::trade_year(int32_t yr) {
    (void)yr;
    const World& w = world_;
    const uint32_t n = w.n;
    const auto& S = state_.settlements;
    const size_t ns = S.size();
    if (state_.market_stock.size() < ns * kGoods) state_.market_stock.resize(ns * kGoods, 0.0f);
    for (size_t s = 0; s < ns; ++s)   // (a dead town's goods are gone)
        if (!S[s].alive) std::fill_n(&state_.market_stock[s * kGoods], kGoods, 0.0f);
    auto land = [&](uint32_t c) { return state_.land[c] >= 0.5f && state_.ice[c] < 0.5f; };
    auto cost = [&](uint32_t a, uint32_t b, int k) -> float {
        if (!land(b) || !land(a)) return kSeaCost;
        float cst = 1.0f + std::fabs(float(std::max<int16_t>(w.elev[a], 0) - std::max<int16_t>(w.elev[b], 0))) / 800.0f +
                    float(w.rugg[b]) / 1500.0f;
        const uint8_t f = w.eflg[size_t(w.nedg[6 * a + k])];
        if (f & 4) cst = std::min(cst, 1.5f);   // a pass
        if (f & 2) cst *= 0.35f;                // along a navigable river
        else if (f & 1) cst += 0.3f;            // across a large one
        return cst;
    };

    // Hinterlands: every cell goes to its nearest market (multi-source search from the towns).
    market_of_.assign(n, -1);
    market_dist_.assign(n, 1e30f);
    {
        using Item = std::pair<float, uint32_t>;
        std::priority_queue<Item, std::vector<Item>, std::greater<Item>> q;
        for (uint32_t s = 0; s < ns; ++s)
            if (S[s].alive && S[s].cell < n && market_of_[S[s].cell] < 0) {
                market_of_[S[s].cell] = int32_t(s);
                market_dist_[S[s].cell] = 0;
                q.push({0.0f, S[s].cell});
            }
        while (!q.empty()) {
            const auto [d, c] = q.top();
            q.pop();
            if (d > market_dist_[c]) continue;
            for (int k = 0; k < w.neighbour_count(c); ++k) {
                const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
                if (m < 0) continue;
                const float nd = d + cost(c, uint32_t(m), k);
                if (nd >= market_dist_[m] || nd > kMaxDist) continue;
                market_dist_[m] = nd;
                market_of_[m] = market_of_[c];
                q.push({nd, uint32_t(m)});
            }
        }
    }
    // Links: markets whose hinterlands touch, at the cheapest crossing.
    std::vector<TradeLink>& L = state_.trade_links;
    L.clear();
    {
        std::vector<std::pair<uint64_t, float>> pairs;
        for (uint32_t c = 0; c < n; ++c) {
            const int32_t a = market_of_[c];
            if (a < 0) continue;
            for (int k = 0; k < w.neighbour_count(c); ++k) {
                const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
                if (m < 0 || market_of_[m] < 0 || market_of_[m] == a) continue;
                const int32_t b = market_of_[m];
                if (a > b) continue;   // (each crossing once, from the lower id)
                pairs.push_back({uint64_t(uint32_t(a)) << 32 | uint32_t(b), market_dist_[c] + cost(c, uint32_t(m), k) + market_dist_[m]});
            }
        }
        std::sort(pairs.begin(), pairs.end(), [](const auto& x, const auto& y) { return x.first < y.first || (x.first == y.first && x.second < y.second); });
        for (size_t i = 0; i < pairs.size(); ++i) {
            if (i && pairs[i].first == pairs[i - 1].first) continue;   // the cheapest crossing of each pair
            TradeLink l;
            l.a = uint32_t(pairs[i].first >> 32);
            l.b = uint32_t(pairs[i].first);
            l.cost = pairs[i].second;
            L.push_back(l);
        }
    }

    // Merchant houses' own routes, home to each trading post: organized caravans and ships, at half the usual cost.
    {
        for (const TradePost& tp : state_.trade_posts) {
            const Organization& og = state_.orgs[tp.org];
            if (og.ended != kAlive || !og.hq || og.hq - 1 >= ns || tp.settlement >= ns) continue;
            const uint32_t a = og.hq - 1, b = tp.settlement;
            if (!S[a].alive || !S[b].alive || a == b) continue;
            const double km = km_between(S[a].cell, S[b].cell);
            TradeLink l;
            l.a = a;
            l.b = b;
            l.cost = float(0.0065 * km);
            l.house = tp.org + 1;
            L.push_back(l);
        }
    }

    // What each hinterland has: people, farmers, herders, hunger, deposits.
    std::vector<float> people(ns, 0), farmers(ns, 0), herders(ns, 0), hunger(ns, 0);
    std::vector<float> deposit(ns * DK_COUNT, 0.0f);
    const Groups& G = state_.groups;
    for (size_t g = 0; g < G.slots(); ++g) {
        if (G.pop[g] <= 0) continue;
        const int32_t m = market_of_[G.cell[g]];
        if (m < 0) continue;
        people[size_t(m)] += G.pop[g];
        if (G.livelihood[g] == LV_FARMING) farmers[size_t(m)] += G.pop[g];
        else if (G.livelihood[g] == LV_HERDING) herders[size_t(m)] += G.pop[g];
        hunger[size_t(m)] += G.pop[g] * G.stress[g];
    }
    for (size_t k = 0; k + 2 < w.rsrc.size(); k += 3) {
        const uint32_t c = w.rsrc[k], r = w.rsrc[k + 1], ab = w.rsrc[k + 2];
        if (c < n && r < DK_COUNT && market_of_[c] >= 0) deposit[size_t(market_of_[c]) * DK_COUNT + r] += float(ab);
    }
    // Sea salt, where the coast is hot and dry.
    for (uint32_t c = 0; c < n; ++c) {
        if (market_of_[c] < 0 || !land(c) || state_.temp[c] < 18.0f || state_.precip[c] > 600.0f) continue;
        bool coast = false;
        for (int k = 0; k < w.neighbour_count(c) && !coast; ++k) {
            const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
            coast = m >= 0 && !land(uint32_t(m));
        }
        if (coast) deposit[size_t(market_of_[c]) * DK_COUNT + DK_SALT] = std::min(3.0f, deposit[size_t(market_of_[c]) * DK_COUNT + DK_SALT] + 0.5f);
    }
    // What the town's people know.
    const TechTable& T = techs();
    auto slot = [&](const char* key) { const int i = T.find(key); return i >= 0 && T[size_t(i)].holder == TH_COMMON ? T[size_t(i)].slot : -1; };
    const int t_copper = slot("copper"), t_bronze = slot("bronze"), t_iron = slot("iron"), t_pottery = slot("pottery"), t_weaving = slot("weaving");
    auto knows = [&](size_t s, int sl) {
        const uint32_t cu = S[s].culture;
        return sl >= 0 && cu < state_.culture_tech.size() && (state_.culture_tech[cu] >> sl & 1ull);
    };

    // Production, use and prices.
    std::vector<float> want(ns * kGoods, 0.0f), price(ns * kGoods, 0.0f);
    float* stock = state_.market_stock.data();
    for (size_t s = 0; s < ns; ++s) {
        if (!S[s].alive) continue;
        float* st = &stock[s * kGoods];
        float* wa = &want[s * kGoods];
        const float P = people[s], F = farmers[s], H = herders[s];
        const float hu = P > 0 ? hunger[s] / P : 0.0f;
        const float* dep = &deposit[s * DK_COUNT];
        const float workers = std::min(1.0f, P / 3000.0f);   // (someone must live there to dig)
        const bool cu = knows(s, t_copper), br = knows(s, t_bronze), fe = knows(s, t_iron);
        const float* tr = &state_.culture_traits[size_t(S[s].culture) * kTraits];
        // Spoilage, then what comes in from the hinterland.
        for (int g = 0; g < kGoods; ++g) st[g] *= 1.0f - kSpoil[g];
        // (grain comes in from full granaries through the year: population.cpp)
        st[GD_LIVESTOCK] += 0.01f * H;
        st[GD_SALT] += 60.0f * dep[DK_SALT] * workers;
        if (cu) st[GD_COPPER] += 80.0f * dep[DK_COPPER] * workers;
        if (cu) st[GD_TIN] += 60.0f * dep[DK_TIN] * workers;   // (tin was exported in quantity: Cornwall, Afghanistan)
        if (fe) st[GD_IRON] += 40.0f * dep[DK_IRON] * workers;
        st[GD_LUXURY] += 5.0f * workers * (dep[DK_GOLD] + dep[DK_OBSIDIAN] + dep[DK_LAPIS] + dep[DK_JADE] + dep[DK_AMBER] +
                                           dep[DK_TURQUOISE] + (cu ? dep[DK_SILVER] : 0.0f));
        st[GD_CRAFTS] += 0.002f * S[s].pop * (1.0f + (knows(s, t_pottery) ? 0.5f : 0.0f) + (knows(s, t_weaving) ? 0.5f : 0.0f));
        // Bronze is cast where copper and tin meet a town that knows how (nine parts copper to one of tin).
        if (br) {
            const float cast = std::min({st[GD_COPPER] / 0.9f, st[GD_TIN] / 0.1f, 0.002f * S[s].pop});
            st[GD_COPPER] -= 0.9f * cast;
            st[GD_TIN] -= 0.1f * cast;
            st[GD_BRONZE] += cast;
        }
        // What the people want this year.
        const float smiths = br ? 0.002f * S[s].pop : 0.0f;
        wa[GD_GRAIN] = 0.04f * F * hu + 0.005f * S[s].pop;
        wa[GD_LIVESTOCK] = 0.004f * F;
        wa[GD_SALT] = 0.002f * P;
        wa[GD_COPPER] = cu ? 0.0005f * P + 0.9f * smiths : 0.0f;
        wa[GD_TIN] = br ? 0.1f * smiths : cu ? 0.0002f * P : 0.0f;   // (copper-workers try it in their alloys)
        wa[GD_IRON] = fe ? 0.001f * P : 0.0f;
        wa[GD_LUXURY] = 0.0001f * P * std::max(0.2f, 1.0f + tr[T_HIERARCHY]);
        wa[GD_CRAFTS] = 0.001f * P;
        wa[GD_BRONZE] = br ? 0.0008f * P : 0.0f;
    }
    // The court wants luxuries at the capital, as many as it has people of rank.
    for (const Polity& po : state_.polities)
        if (!(po.flags & PF_ENDED) && po.capital < ns && S[po.capital].alive) want[size_t(po.capital) * kGoods + GD_LUXURY] += 0.05f * po.elites;
    // A good's worth at a market: what its own people would pay (nothing where nobody wants it), or what a merchant
    // could get by carrying it on to where it is wanted, less the cost of the way: demand pulls goods from afar
    // through towns that have no use for them.
    std::vector<float> local(ns * kGoods, 0.0f);
    auto carry = [&](int g, float cost) { return kBase[g] * 0.02f * kWeight[g] * cost; };
    auto set_prices = [&]() {
        for (size_t s = 0; s < ns; ++s) {
            if (!S[s].alive) continue;
            for (int g = 0; g < kGoods; ++g) {
                const float wnt = want[s * kGoods + g], st = stock[s * kGoods + g];
                const float p = kBase[g] * 2.0f * wnt / (st + 0.5f * wnt + 0.01f);
                local[s * kGoods + g] = price[s * kGoods + g] = std::clamp(p, 0.05f * kBase[g], 20.0f * kBase[g]);
            }
        }
        for (int relax = 0; relax < 8; ++relax)
            for (const TradeLink& l : L)
                for (int g = 0; g < kGoods; ++g) {
                    const float c = carry(g, l.cost);
                    float& pa = price[size_t(l.a) * kGoods + g];
                    float& pb = price[size_t(l.b) * kGoods + g];
                    pa = std::max(pa, pb - c);
                    pb = std::max(pb, pa - c);
                }
    };
    // Who takes a cut: the realm holding each market, and the merchant house at home there.
    const size_t npol = state_.polities.size();
    std::vector<uint32_t> realm_of(ns, 0), house_at(ns, 0);
    for (size_t s = 0; s < ns; ++s)
        if (S[s].alive && S[s].cell < state_.cell_owner.size()) realm_of[s] = state_.cell_owner[S[s].cell];
    for (uint32_t o = 0; o < state_.orgs.size(); ++o) {
        const Organization& og = state_.orgs[o];
        if (og.kind == OK_MERCHANTS && og.ended == kAlive && og.hq && og.hq - 1 < ns) house_at[og.hq - 1] = o + 1;
    }
    std::vector<float> tolls(npol, 0.0f), profit(state_.orgs.size(), 0.0f);
    // War stops trade: none between realms at war, and none in or out of a besieged capital.
    std::vector<uint64_t> war_pairs;   // (min side, max side) << 32 | war index
    std::vector<uint8_t> blocked(ns, 0);
    for (uint32_t wi = 0; wi < state_.wars.size(); ++wi) {
        const War& wr = state_.wars[wi];
        if (wr.ended != kAlive) continue;
        const uint32_t lo = std::min(wr.side[0], wr.side[1]), hi = std::max(wr.side[0], wr.side[1]);
        war_pairs.push_back(uint64_t(lo) << 32 | hi);
        const Polity& D = state_.polities[wr.side[1]];
        if (wr.cell[0] == D.capital_cell && D.capital < ns) blocked[D.capital] = 1;
    }
    std::sort(war_pairs.begin(), war_pairs.end());
    auto war_between = [&](uint32_t r1, uint32_t r2) -> int32_t {   // (realms + 1) -> war index, -1 none
        if (!r1 || !r2 || r1 == r2) return -1;
        const uint64_t k = uint64_t(std::min(r1, r2) - 1) << 32 | (std::max(r1, r2) - 1);
        if (!std::binary_search(war_pairs.begin(), war_pairs.end(), k)) return -1;
        for (uint32_t wi = 0; wi < state_.wars.size(); ++wi) {
            const War& wr = state_.wars[wi];
            if (wr.ended == kAlive && uint64_t(std::min(wr.side[0], wr.side[1])) << 32 == (k & 0xFFFFFFFF00000000ull) &&
                std::max(wr.side[0], wr.side[1]) == uint32_t(k))
                return int32_t(wi);
        }
        return -1;
    };
    if (state_.market_through.size() < ns) state_.market_through.resize(ns, 0.0f);
    std::vector<float> cut(state_.wars.size(), 0.0f);
    std::vector<int32_t> link_war(L.size(), -1);
    for (size_t i = 0; i < L.size(); ++i) {
        link_war[i] = war_between(realm_of[L[i].a], realm_of[L[i].b]);
        if (link_war[i] >= 0)
            cut[size_t(link_war[i])] += std::min(state_.market_through[L[i].a], state_.market_through[L[i].b]);
    }
    // Goods move toward where they are worth more, a few steps a year.
    for (int pass = 0; pass < kPasses; ++pass) {
        set_prices();
        for (size_t li = 0; li < L.size(); ++li) {
            TradeLink& l = L[li];
            if (link_war[li] >= 0 || blocked[l.a] || blocked[l.b]) continue;   // (war)
            for (int dir = 0; dir < 2; ++dir) {
                const size_t from = dir ? l.b : l.a, to = dir ? l.a : l.b;
                for (int g = 0; g < kGoods; ++g) {
                    float& have = stock[from * kGoods + g];
                    if (have <= 0.01f) continue;
                    // (what it fetches here, against what it is worth there less the way)
                    const float pf = local[from * kGoods + g], pt = price[to * kGoods + g];
                    const float gap = pt - pf - carry(g, l.cost);
                    if (gap <= 0 || pt < price[from * kGoods + g] - 1e-4f) continue;   // only toward the better market
                    // (keep what the town itself needs)
                    const float spare = std::max(0.0f, have - want[from * kGoods + g]);
                    const float move = spare * 0.25f * std::min(1.0f, gap / pt);
                    if (move <= 0) continue;
                    have -= move;
                    stock[to * kGoods + g] += move;
                    const float value = move * kBase[g];
                    l.flow += value;
                    l.by_good[g] += value;
                    if (realm_of[from]) tolls[realm_of[from] - 1] += kToll * value;
                    if (realm_of[to]) tolls[realm_of[to] - 1] += kToll * value;
                    if (l.house) profit[l.house - 1] += kHouseCut * value;
                    if (house_at[from]) profit[house_at[from] - 1] += kHomeCut * value;
                    if (house_at[to]) profit[house_at[to] - 1] += kHomeCut * value;
                }
            }
        }
    }
    // Tolls go to the realms' treasuries; the houses keep their profits.
    if (state_.toll_income.size() < npol) state_.toll_income.resize(npol, 0.0f);
    for (size_t p = 0; p < npol; ++p) {
        state_.toll_income[p] = tolls[p];
        if (tolls[p] > 0 && !(state_.polities[p].flags & PF_ENDED)) state_.polities[p].treasury += tolls[p];
    }
    for (size_t o = 0; o < profit.size(); ++o) state_.orgs[o].wealth += profit[o];
    // How well each court is supplied with luxuries (what its capital's market holds against what it wants).
    if (state_.court_luxury.size() < npol) state_.court_luxury.resize(npol, 0.0f);
    for (size_t p = 0; p < npol; ++p) {
        const Polity& po = state_.polities[p];
        float met = 0;
        if (!(po.flags & PF_ENDED) && po.capital < ns && S[po.capital].alive) {
            const float wl = want[size_t(po.capital) * kGoods + GD_LUXURY];
            met = wl > 0 ? std::min(1.0f, stock[size_t(po.capital) * kGoods + GD_LUXURY] / wl) : 0.0f;
        }
        state_.court_luxury[p] = met;
    }
    // A war that cuts much trade is remembered (once a war).
    for (uint32_t wi = 0; wi < cut.size(); ++wi) {
        War& wr = state_.wars[wi];
        if (cut[wi] < 500.0f || (wr.flags & WF_TRADE_CUT)) continue;
        wr.flags |= WF_TRADE_CUT;
        Event e;
        e.year = yr;
        e.type = EV_TRADE_CUT;
        e.culture = wr.side[0];
        e.culture2 = wr.side[1];
        e.amount = cut[wi];
        log_event(e, {{wr.declared, 1.0f}});
    }
    // Trade through each market this year; goods reaching a region for the first time; its chief market.
    std::vector<float> through(ns, 0.0f);
    for (const TradeLink& l : L) {
        through[l.a] += l.flow;
        through[l.b] += l.flow;
    }
    {
        const int nreg = w.regions();
        if (state_.region_goods.size() < size_t(nreg)) state_.region_goods.resize(size_t(nreg), 0);
        if (state_.region_hub.size() < size_t(nreg)) state_.region_hub.resize(size_t(nreg), -1);
        static const int tracked[5] = {GD_COPPER, GD_TIN, GD_BRONZE, GD_IRON, GD_LUXURY};
        std::vector<int32_t> best(size_t(nreg), -1);
        for (uint32_t s = 0; s < ns; ++s) {
            if (!S[s].alive || S[s].cell >= n) continue;
            const int32_t r = w.rgid[S[s].cell];
            if (r < 0 || r >= nreg) continue;
            for (int k = 0; k < 5; ++k) {
                const uint8_t bit = uint8_t(1u << k);
                if ((state_.region_goods[size_t(r)] & bit) || stock[size_t(s) * kGoods + tracked[k]] < 0.5f) continue;
                state_.region_goods[size_t(r)] |= bit;
                if (yr <= kStartYear + 1) continue;
                Event e;
                e.year = yr;
                e.type = EV_GOOD_ARRIVES;
                e.culture = uint32_t(tracked[k]);
                e.cell = s;
                log_event(e);
            }
            if (best[size_t(r)] < 0 || through[s] > through[size_t(best[size_t(r)])]) best[size_t(r)] = int32_t(s);
        }
        for (int r = 0; r < nreg; ++r) {
            const int32_t b = best[size_t(r)], old = state_.region_hub[size_t(r)];
            if (b < 0 || b == old || through[size_t(b)] < 2000.0f) continue;
            const bool old_alive = old >= 0 && size_t(old) < ns && S[size_t(old)].alive;
            if (old_alive && through[size_t(b)] < 1.25f * through[size_t(old)]) continue;   // (it must clearly outdo the old)
            state_.region_hub[size_t(r)] = b;
            Event e;
            e.year = yr;
            e.type = EV_CHIEF_MARKET;
            e.cell = uint32_t(b);
            e.cell2 = old_alive ? uint32_t(old) + 1 : 0;
            e.amount = through[size_t(b)];
            log_event(e);
        }
    }
    for (size_t s = 0; s < ns; ++s) state_.market_through[s] = through[s];
    merchants_year(yr, realm_of);

    // What each cell's market has at hand this year (for what its people can know and do), and which market it is
    // (where the hungry turn for grain: population.cpp).
    state_.cell_market = market_of_;
    state_.cell_goods.assign(n, 0);
    for (uint32_t c = 0; c < n; ++c) {
        const int32_t m = market_of_[c];
        if (m < 0) continue;
        if (stock[size_t(m) * kGoods + GD_TIN] >= 0.2f) state_.cell_goods[c] |= CG_TIN;
    }
    // Then this year's needs are met from what is held (grain is left for the hungry to draw on through the year).
    for (size_t s = 0; s < ns; ++s) {
        if (!S[s].alive) continue;
        for (int g = 1; g < kGoods; ++g) {
            float& st = stock[s * kGoods + g];
            st = std::max(0.0f, st - std::min(st, want[s * kGoods + g]));
        }
    }
}

double Simulation::km_between(uint32_t c1, uint32_t c2) const {
    const World& w = world_;
    const double d2r = 3.14159265358979323846 / 180.0;
    const double la1 = w.lat[c1] * d2r, la2 = w.lat[c2] * d2r, dl = (w.lon[c2] - w.lon[c1]) * d2r;
    const double h = dm::sin((la2 - la1) / 2) * dm::sin((la2 - la1) / 2) + dm::cos(la1) * dm::cos(la2) * dm::sin(dl / 2) * dm::sin(dl / 2);
    return 2.0 * 6371.0 * dm::asin(std::min(1.0, std::sqrt(h)));
}

// Merchant houses: founded in busy markets among commercial peoples; they open trading posts in distant markets
// (their own routes, at half the cost), lose them when a town dies or the realms go to war, are ruined when their
// home town dies, and may have their wealth seized by a greedy, short-of-money ruler.
void Simulation::merchants_year(int32_t yr, const std::vector<uint32_t>& realm_of) {
    const auto& S = state_.settlements;
    const size_t ns = S.size();
    const std::vector<TradeLink>& L = state_.trade_links;
    auto& F = state_.figures;
    // Trade through each market this year, and its neighbours by road (not the houses' own routes).
    std::vector<float> through(ns, 0.0f);
    std::vector<std::vector<uint32_t>> adj(ns);
    for (const TradeLink& l : L) {
        through[l.a] += l.flow;
        through[l.b] += l.flow;
        if (!l.house) {
            adj[l.a].push_back(l.b);
            adj[l.b].push_back(l.a);
        }
    }
    // Realms at war with each other (their merchants' posts are seized).
    std::vector<uint64_t> enemies;
    for (const War& wr : state_.wars)
        if (wr.ended == kAlive) {
            enemies.push_back(uint64_t(std::min(wr.side[0], wr.side[1])) << 32 | std::max(wr.side[0], wr.side[1]));
        }
    std::sort(enemies.begin(), enemies.end());
    auto at_war = [&](uint32_t r1, uint32_t r2) {   // (realms + 1)
        if (!r1 || !r2 || r1 == r2) return false;
        const uint64_t k = uint64_t(std::min(r1, r2) - 1) << 32 | (std::max(r1, r2) - 1);
        return std::binary_search(enemies.begin(), enemies.end(), k);
    };
    std::vector<uint8_t> has_house(ns, 0);
    std::vector<int> posts(state_.orgs.size(), 0);
    for (const Organization& og : state_.orgs)
        if (og.kind == OK_MERCHANTS && og.ended == kAlive && og.hq && og.hq - 1 < ns) has_house[og.hq - 1] = 1;
    // Posts lost: the town died, or its realm is at war with the house's.
    {
        std::vector<TradePost> keep;
        for (const TradePost& tp : state_.trade_posts) {
            Organization& og = state_.orgs[tp.org];
            if (og.ended != kAlive) continue;
            const bool gone = tp.settlement >= ns || !S[tp.settlement].alive;
            const bool war = !gone && og.hq && og.hq - 1 < ns && at_war(realm_of[tp.settlement], realm_of[og.hq - 1]);
            if (gone || war) {
                Event e;
                e.year = yr;
                e.type = EV_TRADE_POST;
                e.culture2 = tp.org;
                e.cell = tp.settlement;
                e.cell2 = og.hq ? og.hq - 1 : 0;
                e.flags = gone ? 1 : 2;
                log_event(e);
                if (war) og.wealth *= 0.8f;   // the goods in the post are seized
                continue;
            }
            keep.push_back(tp);
            ++posts[tp.org];
        }
        state_.trade_posts.swap(keep);
    }
    if (org_members_.size() < state_.orgs.size()) index_members();
    for (uint32_t o = 0; o < state_.orgs.size(); ++o) {
        Organization& og = state_.orgs[o];
        if (og.kind != OK_MERCHANTS || og.ended != kAlive) continue;
        const uint32_t home = og.hq ? og.hq - 1 : UINT32_MAX;
        // Ruined when its home town dies.
        if (home >= ns || !S[home].alive) {
            dissolve_org(o, 0);
            continue;
        }
        og.polity = realm_of[home];   // it serves whoever holds its town
        og.members = 15.0f + 10.0f * float(posts[o]);
        Rng rng(state_.seed, SYS_TRADE, uint64_t(o) * 4 + 1, uint64_t(yr - kStartYear));
        // A greedy ruler short of money may seize its wealth.
        if (og.polity) {
            Polity& po = state_.polities[og.polity - 1];
            const float income = og.polity - 1 < income_.size() ? income_[og.polity - 1] : 0.0f;
            if (po.ruler && og.wealth > 200.0f && po.treasury < 0.5f * income && F[po.ruler - 1].pers[P_GREED] > 40 &&
                rng.uniform() < 0.05 + 0.002 * F[po.ruler - 1].pers[P_GREED]) {
                const float take = 0.5f * og.wealth;
                Event e;
                e.year = yr;
                e.type = EV_CONFISCATION;
                e.culture = og.polity - 1;
                e.culture2 = o;
                e.cell = po.ruler - 1;
                e.amount = take;
                const uint32_t ev = log_event(e);
                og.wealth -= take;
                po.treasury += take;
                og.loyalty = std::max(0.0f, og.loyalty - 0.4f);
                og.grievance = ev;
                if (og.leader && F[og.leader - 1].died == kAlive) relate(og.leader - 1, po.ruler - 1, -40.0f, ev);
            }
        }
        // A new post: in a busy market a few roads off, if the house can afford another.
        if (posts[o] < std::min(kMaxPosts, 1 + int(og.wealth / 300.0f)) && rng.uniform() < 0.15) {
            std::vector<int> depth(ns, -1);
            std::vector<uint32_t> frontier{home}, next;
            depth[home] = 0;
            uint32_t pick = UINT32_MAX;
            double best = -1;
            for (int d = 1; d <= 8 && !frontier.empty(); ++d) {
                next.clear();
                for (uint32_t s : frontier)
                    for (uint32_t m : adj[s]) {
                        if (depth[m] >= 0) continue;
                        depth[m] = d;
                        next.push_back(m);
                        if (d < 3 || at_war(realm_of[m], realm_of[home])) continue;
                        if (km_between(S[home].cell, S[m].cell) > 1500.0) continue;   // (Kanesh was 1,000 km from Ashur)
                        bool already = false;
                        for (const TradePost& tp : state_.trade_posts) already = already || (tp.org == o && tp.settlement == m);
                        if (already) continue;
                        const double score = double(through[m]) * (0.5 + rng.uniform());
                        if (score > best) {
                            best = score;
                            pick = m;
                        }
                    }
                frontier.swap(next);
            }
            if (pick != UINT32_MAX && best > 200.0) {
                state_.trade_posts.push_back({o, pick, yr});
                Event e;
                e.year = yr;
                e.type = EV_TRADE_POST;
                e.culture2 = o;
                e.cell = pick;
                e.cell2 = home;
                log_event(e);
            }
        }
    }
    // New houses: in busy markets among commercial peoples, where none is at home yet.
    for (uint32_t s = 0; s < ns; ++s) {
        if (!S[s].alive || has_house[s] || through[s] < 1500.0f || S[s].pop < 3000.0f) continue;
        if (!realm_of[s] || state_.polities[realm_of[s] - 1].level < 2) continue;   // (the age of palaces and kingdoms)
        const uint32_t cu = S[s].culture;
        const float tr = state_.culture_traits[size_t(cu) * kTraits + T_TRADE];
        if (tr < -0.3f) continue;
        Rng rng(state_.seed, SYS_TRADE, uint64_t(s) * 4 + 2, uint64_t(yr - kStartYear));
        if (rng.uniform() >= 0.003 * std::min(3.0, double(through[s]) / 3000.0) * (1.0 + double(tr))) continue;
        const uint32_t lf = new_figure(cu, realm_of[s], yr - 30 - int32_t(rng.below(15)), 0, 0, 0, 0);
        if (org_members_.size() < state_.orgs.size()) index_members();
        const uint32_t o = found_org(OK_MERCHANTS, realm_of[s], cu, lf, s + 1, 0, {});
        state_.orgs[o].wealth = 0.05f * through[s];
        has_house[s] = 1;
    }
}

}  // namespace sim8
