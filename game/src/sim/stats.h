#pragma once
// Summary statistics for reports, the batch runner and the app.
#include <cstdint>
#include <string>
#include <vector>

#include "sim/simulation.h"

namespace sim8 {

enum Continent { CT_AFRICA, CT_EUROPE, CT_ASIA, CT_SAHUL, CT_N_AMERICA, CT_S_AMERICA, CT_COUNT };
const char* continent_name(int c);
int continent_of(float lat, float lon);   // rough boxes, for reports only

struct PopStats {
    double world = 0;
    double by_continent[CT_COUNT] = {};
    size_t groups = 0;
    size_t cultures_alive = 0;
    size_t cultures_total = 0;
    size_t events_by_type[EV_TYPE_COUNT] = {};
    double by_livelihood[4] = {};
    double farmers_by_continent[CT_COUNT] = {};
    size_t settlements_alive = 0;
    int domesticated = 0;
};
PopStats population_stats(const Simulation& sim);

}  // namespace sim8
