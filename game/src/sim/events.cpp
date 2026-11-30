#include "sim/events.h"

#include <cmath>
#include <cstdio>

#include "world/world.h"

namespace sim8 {

const char* event_type_name(uint16_t type) {
    switch (type) {
        case EV_DROUGHT: return "Megadrought";
        case EV_WET_ERA: return "Wet era";
        case EV_VOLCANIC_WINTER: return "Volcanic winter";
        case EV_FAMINE: return "Famine";
        case EV_MIGRATION: return "Migration";
        case EV_ISLAND_SETTLED: return "New land settled";
        case EV_CLIMATE_SHIFT: return "Climate shift";
        case EV_SEA_LEVEL: return "Sea level";
        default: return "Event";
    }
}

namespace {
std::string where(const World& w, uint32_t c) {
    if (c >= w.n) return "?";
    char b[48];
    float la = w.lat[c], lo = w.lon[c];
    std::snprintf(b, sizeof b, "%.0f%c %.0f%c", std::fabs(la), la >= 0 ? 'N' : 'S', std::fabs(lo), lo >= 0 ? 'E' : 'W');
    return b;
}
}  // namespace

std::string describe_event(const Event& e, const World& w) {
    char b[256];
    switch (e.type) {
        case EV_DROUGHT:
        case EV_WET_ERA:
            std::snprintf(b, sizeof b, "%s around %s: rainfall %+.0f%% across %.0f km, for about %u years",
                          event_type_name(e.type), where(w, e.cell).c_str(), (std::exp(e.amount) - 1) * 100,
                          2 * e.amount2, e.culture);
            break;
        case EV_VOLCANIC_WINTER:
            std::snprintf(b, sizeof b, "Eruption at %s: the next summers are %.1f C colder", where(w, e.cell).c_str(),
                          e.amount);
            break;
        case EV_FAMINE:
            std::snprintf(b, sizeof b, "Famine at %s: %.0f of culture %u died (%.0f%%)", where(w, e.cell).c_str(),
                          e.amount, e.culture, e.amount2 * 100);
            break;
        case EV_MIGRATION:
            std::snprintf(b, sizeof b, "%.0f people of culture %u left %s for %s and became culture %u", e.amount,
                          e.culture, where(w, e.cell).c_str(), where(w, e.cell2).c_str(), e.culture2);
            break;
        case EV_ISLAND_SETTLED:
            std::snprintf(b, sizeof b, "First people reach the land at %s (culture %u, %.0f people)",
                          where(w, e.cell).c_str(), e.culture, e.amount);
            break;
        case EV_CLIMATE_SHIFT:
            std::snprintf(b, sizeof b, "Abrupt %s: the world turns %s for about %u years",
                          e.amount < 0 ? "cooling" : "warming", e.amount < -0.3f ? "much colder" : e.amount < 0 ? "colder"
                          : e.amount > 0.3f ? "much warmer" : "warmer", e.culture);
            break;
        case EV_SEA_LEVEL:
            std::snprintf(b, sizeof b, e.amount2 > 0 ? "Sea level rises past %.0f m as the ice sheets melt"
                                                     : "Sea level falls past %.0f m as the ice sheets grow",
                          e.amount);
            break;
        default: std::snprintf(b, sizeof b, "Event %u", e.type);
    }
    return b;
}

}  // namespace sim8
