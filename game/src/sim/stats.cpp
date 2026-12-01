#include "sim/stats.h"

namespace sim8 {

const char* continent_name(int c) {
    static const char* names[] = {"Africa", "Europe", "Asia", "Sahul", "N America", "S America"};
    return c >= 0 && c < CT_COUNT ? names[c] : "?";
}

int continent_of(float lat, float lon) {
    if (lon < -30) return lat >= 9 ? CT_N_AMERICA : CT_S_AMERICA;
    if ((lon >= 128 && lat <= -1) || (lon >= 112 && lat <= -11)) return CT_SAHUL;
    if (lat < 37 && lon < 52 && !(lon >= 34 && lat >= 12)) return CT_AFRICA;
    if (lat >= 36 && lon < 40 && !(lon > 26 && lat < 42)) return CT_EUROPE;
    return CT_ASIA;
}

PopStats population_stats(const Simulation& sim) {
    PopStats s;
    const World& w = sim.world();
    const Groups& g = sim.state().groups;
    std::vector<uint8_t> alive(sim.state().cultures.size(), 0);
    for (size_t i = 0; i < g.slots(); ++i) {
        float p = g.pop[i];
        if (p <= 0) continue;
        uint32_t c = g.cell[i];
        s.world += p;
        const int ct = continent_of(w.lat[c], w.lon[c]);
        s.by_continent[ct] += p;
        if (g.livelihood[i] == LV_FARMING || g.livelihood[i] == LV_HERDING) s.farmers_by_continent[ct] += p;
        ++s.groups;
        if (g.livelihood[i] < 4) s.by_livelihood[g.livelihood[i]] += p;
        if (g.culture[i] < alive.size()) alive[g.culture[i]] = 1;
    }
    for (uint8_t a : alive) s.cultures_alive += a;
    s.cultures_total = alive.size();
    for (const Settlement& st : sim.state().settlements) s.settlements_alive += st.alive;
    for (uint64_t m = sim.state().world_domesticated; m; m &= m - 1) ++s.domesticated;
    for (const Event& e : sim.state().events)
        if (e.type < EV_TYPE_COUNT) ++s.events_by_type[e.type];
    return s;
}

}  // namespace sim8
