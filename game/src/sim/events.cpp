#include "sim/events.h"

#include <cctype>
#include <cmath>
#include <cstdio>

#include "sim/names.h"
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
        case EV_DOMESTICATION: return "Domestication";
        case EV_FARMING_BEGINS: return "First farmers";
        case EV_HERDING_BEGINS: return "First herders";
        case EV_SETTLEMENT_FOUNDED: return "Settlement founded";
        case EV_SETTLEMENT_ABANDONED: return "Settlement abandoned";
        case EV_CULTURE_SPLIT: return "New culture";
        case EV_CULTURE_ENDS: return "Culture ends";
        case EV_LANGUAGE_SWITCH: return "Language switch";
        case EV_LANGUAGE_DIED: return "Language dies";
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

const char* species_name(const World& w, uint32_t bit) {
    if (bit < w.species_names.size() && !w.species_names[bit].empty()) return w.species_names[bit].c_str();
    if (bit < w.species_keys.size()) return w.species_keys[bit].c_str();
    return "?";
}

std::string describe_event(const Event& e, const World& w, const NameBook* nb) {
    char b[320];
    // "the Akhtu" with names, "culture 12" without.
    const int32_t when = e.year;   // names as they were said then
    auto cul = [&](uint32_t c) { return nb ? "the " + nb->culture(c, when) : "culture " + std::to_string(c); };
    auto Cul = [&](uint32_t c) {
        std::string s = cul(c);
        if (!s.empty()) s[0] = char(std::toupper(static_cast<unsigned char>(s[0])));
        return s;
    };
    auto lang = [&](uint32_t l) { return nb ? nb->language(l, when) : "language " + std::to_string(l); };
    auto town = [&](uint32_t s) { return nb ? nb->settlement(s, 0xFFFFFFFFu, when) + " (\"" + nb->settlement_meaning(s) + "\")"
                                            : "settlement " + std::to_string(s); };
    const std::string at = where(w, e.cell);
    switch (e.type) {
        case EV_DROUGHT:
        case EV_WET_ERA:
            std::snprintf(b, sizeof b, "%s around %s: rainfall %+.0f%% across %.0f km, for about %u years",
                          event_type_name(e.type), at.c_str(), (std::exp(e.amount) - 1) * 100, 2 * e.amount2, e.culture);
            break;
        case EV_VOLCANIC_WINTER:
            std::snprintf(b, sizeof b, "Eruption at %s: the next summers are %.1f C colder", at.c_str(), e.amount);
            break;
        case EV_FAMINE:
            std::snprintf(b, sizeof b, "Famine around %s: %.0f of %s died (up to %.0f%% of a band)", at.c_str(), e.amount, cul(e.culture).c_str(),
                          e.amount2 * 100);
            break;
        case EV_MIGRATION:
            std::snprintf(b, sizeof b, "%.0f people of %s left %s for %s and became %s", e.amount, cul(e.culture).c_str(),
                          at.c_str(), where(w, e.cell2).c_str(), cul(e.culture2).c_str());
            break;
        case EV_ISLAND_SETTLED:
            std::snprintf(b, sizeof b, "First people reach the land at %s (%s, %.0f people)", at.c_str(),
                          cul(e.culture).c_str(), e.amount);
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
        case EV_DOMESTICATION:
            std::snprintf(b, sizeof b, "%s domesticate %s at %s%s", Cul(e.culture).c_str(), species_name(w, e.culture2),
                          at.c_str(), e.flags & 1 ? " (the first anywhere)" : "");
            break;
        case EV_FARMING_BEGINS:
            std::snprintf(b, sizeof b, "%s take up farming (%s) at %s", Cul(e.culture).c_str(), species_name(w, e.culture2),
                          at.c_str());
            break;
        case EV_HERDING_BEGINS:
            std::snprintf(b, sizeof b, "%s take up herding (%s) at %s", Cul(e.culture).c_str(), species_name(w, e.culture2),
                          at.c_str());
            break;
        case EV_SETTLEMENT_FOUNDED:
            std::snprintf(b, sizeof b, "%s of %s grows past %.0f people at %s", town(e.culture2).c_str(),
                          cul(e.culture).c_str(), e.amount, at.c_str());
            break;
        case EV_SETTLEMENT_ABANDONED:
            std::snprintf(b, sizeof b, "%s at %s is abandoned (it once had %.0f people)", town(e.culture2).c_str(),
                          at.c_str(), e.amount);
            break;
        case EV_CULTURE_SPLIT:
            std::snprintf(b, sizeof b, "%.0f people of %s around %s grow apart and become %s%s", e.amount,
                          cul(e.culture).c_str(), at.c_str(), cul(e.culture2).c_str(),
                          nb ? (" (\"" + nb->culture_meaning(e.culture2) + "\")").c_str() : "");
            break;
        case EV_CULTURE_ENDS:
            if (e.culture2)
                std::snprintf(b, sizeof b, "%s are no more: the last of them have become %s (at their height %.0f people)",
                              Cul(e.culture).c_str(), cul(e.culture2 - 1).c_str(), e.amount);
            else
                std::snprintf(b, sizeof b, "%s are no more (at their height %.0f people)", Cul(e.culture).c_str(), e.amount);
            break;
        case EV_LANGUAGE_SWITCH:
            std::snprintf(b, sizeof b, "%s now speak %s instead of %s", Cul(e.culture).c_str(), lang(e.culture2).c_str(),
                          lang(e.cell2).c_str());
            break;
        case EV_LANGUAGE_DIED:
            std::snprintf(b, sizeof b, "The %s language dies out (once spoken by %.0f people)", lang(e.culture2).c_str(),
                          e.amount);
            break;
        default: std::snprintf(b, sizeof b, "Event %u", e.type);
    }
    return b;
}

}  // namespace sim8
