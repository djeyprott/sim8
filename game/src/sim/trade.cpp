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
        wa[GD_LUXURY] = 0.0003f * P * std::max(0.2f, 1.0f + tr[T_HIERARCHY]);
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
    // Goods move toward where they are worth more, a few steps a year.
    for (int pass = 0; pass < kPasses; ++pass) {
        set_prices();
        for (TradeLink& l : L) {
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
                }
            }
        }
    }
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

}  // namespace sim8
