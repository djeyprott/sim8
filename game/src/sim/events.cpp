#include "core/dmath.h"
#include "sim/disease_names.h"
#include "sim/events.h"
#include "sim/tech.h"

#include <algorithm>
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
        case EV_TOWN_NAME: return "A town's name passes into another tongue";
        case EV_RAID: return "Raid";
        case EV_FEUD_BEGINS: return "Feud begins";
        case EV_FEUD_ENDS: return "Feud ends";
        case EV_POLITY_FOUNDED: return "Polity founded";
        case EV_POLITY_LEVEL: return "Rise or decline";
        case EV_RULER: return "New ruler";
        case EV_RULER_DIED: return "Ruler dies";
        case EV_SUCCESSION_CRISIS: return "Succession crisis";
        case EV_WAR: return "War";
        case EV_WAR_DECLARED: return "War declared";
        case EV_BATTLE: return "Battle";
        case EV_SIEGE: return "Siege";
        case EV_PEACE: return "Peace";
        case EV_TRUCE_BROKEN: return "Peace broken";
        case EV_SUBMITS: return "Submission";
        case EV_CEDES: return "Provinces ceded";
        case EV_PILLAGE: return "Pillage";
        case EV_TRIBUTE_DEMAND: return "Tribute demanded";
        case EV_REFUGEES: return "Refugees";
        case EV_HORDE_MOVES: return "Horde moves";
        case EV_TRADE_POST: return "Trading post";
        case EV_CONFISCATION: return "Confiscation";
        case EV_TRADE_CUT: return "Trade cut by war";
        case EV_GOOD_ARRIVES: return "New goods arrive";
        case EV_GRAIN_RELIEF: return "Grain relief";
        case EV_CHIEF_MARKET: return "Chief market";
        case EV_DEBT_BONDAGE: return "Debt bondage";
        case EV_DEBT_REMISSION: return "Debts cancelled";
        case EV_SLAVE_REVOLT: return "Slave revolt";
        case EV_SLAVES_FLEE: return "Slaves flee";
        case EV_ABOLITION: return "Abolition";
        case EV_FAITH_POLICY: return "Faith policy";
        case EV_FAITH_SCHISM: return "Church schism";
        case EV_PERSECUTION: return "Persecution";
        case EV_HOLY_WAR: return "Holy war";
        case EV_CHURCH_LANDS: return "Temple lands";
        case EV_SLAVE_TRADE: return "Slave trade";
        case EV_CAPTIVE_RAID: return "Raid for slaves";
        case EV_ABOLITIONISTS: return "Abolitionists";
        case EV_SLAVERY_RESTORED: return "Slavery restored";
        case EV_MERC_HIRED: return "Mercenaries hired";
        case EV_MERC_TURNS: return "Mercenaries turn";
        case EV_MERC_RAVAGES: return "Free company ravages";
        case EV_TRIBE_LEAVES: return "Tribe breaks away";
        case EV_TRIBE_JOINS: return "Tribe joins";
        case EV_HORDE_SPLITS: return "Horde splits";
        case EV_FIEF_HEREDITARY: return "Fief made hereditary";
        case EV_LANDS_GRANTED: return "Lands granted";
        case EV_FIEF_REVOKED: return "Fief revoked";
        case EV_CLIENT_ANNEXED: return "Client annexed";
        case EV_CASTLE_BUILT: return "Castle built";
        case EV_CASTLE_RAZED: return "Castle razed";
        case EV_PRIVATE_WAR: return "Private war";
        case EV_PRIVATE_WAR_ENDS: return "Private war ends";
        case EV_FEUDAL_CUSTOM: return "Feudal custom";
        case EV_KNIGHTS_ENFEOFFED: return "Knights enfeoffed";
        case EV_SERFDOM: return "Serfdom";
        case EV_PEASANT_REVOLT: return "Peasant revolt";
        case EV_SERFS_FREED: return "Serfs freed";
        case EV_SERFS_FLEE: return "Serfs flee";
        case EV_SLAVES_SETTLED: return "Slaves settled as serfs";
        case EV_DISEASE_EMERGES: return "New disease";
        case EV_EPIDEMIC: return "Epidemic";
        case EV_EPIDEMIC_ENDS: return "Epidemic ends";
        case EV_PLAGUE_TOLL: return "Plague toll";
        case EV_PESTILENCE: return "Pestilence";
        case EV_TRIBUTE_ENDS: return "Tribute ends";
        case EV_BREAKAWAY: return "Breakaway";
        case EV_REVOLT: return "Revolt";
        case EV_COUP: return "Coup";
        case EV_POLITY_ENDS: return "Polity ends";
        case EV_MARRIAGE: return "Royal marriage";
        case EV_ORG_FOUNDED: return "Organization founded";
        case EV_FISCAL_CRISIS: return "Fiscal crisis";
        case EV_MONUMENT: return "Monument";
        case EV_REFORM: return "Reform";
        case EV_TAXES: return "Taxes";
        case EV_EXECUTION: return "Execution";
        case EV_DISMISSAL: return "Dismissal";
        case EV_LEADER: return "New leader";
        case EV_SCHISM: return "Schism";
        case EV_BANNED: return "Banned";
        case EV_TRANSFORMED: return "Transformed";
        case EV_ORG_DISSOLVED: return "Dissolved";
        case EV_BACKS_CLAIMANT: return "Takes sides";
        case EV_PROPHET: return "Prophet";
        case EV_FAITH_FOUNDED: return "Faith founded";
        case EV_RULER_CONVERTS: return "Ruler converts";
        case EV_FAITH_SPREADS: return "Faith spreads";
        case EV_FAITH_DIES: return "Faith dies out";
        case EV_CIVIL_WAR: return "Civil war";
        case EV_SERVES_CONQUEROR: return "New master";
        case EV_INVENTION: return "Invention";
        case EV_TECH_ADOPTED: return "Taken up";
        case EV_TECH_LOST: return "Knowledge lost";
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
    char b[400];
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
    auto pol = [&](uint32_t p) { return nb ? nb->polity(p, when) : "polity " + std::to_string(p); };
    auto Pol = [&](uint32_t p) {
        std::string s = pol(p);
        if (!s.empty()) s[0] = char(std::toupper(static_cast<unsigned char>(s[0])));
        return s;
    };
    auto fig = [&](uint32_t f) { return nb ? nb->figure(f, when) : "figure " + std::to_string(f); };
    auto org = [&](uint32_t o) { return nb ? nb->organization(o, when) : "organization " + std::to_string(o); };
    const std::string at = where(w, e.cell);
    switch (e.type) {
        case EV_RAID:
            if (e.flags & 1)
                std::snprintf(b, sizeof b, "%s fall on %s at %s and kill %.0f, sparing almost no one", Cul(e.culture).c_str(),
                              cul(e.culture2).c_str(), at.c_str(), e.amount);
            else
                std::snprintf(b, sizeof b, "%s raid %s at %s: %.0f killed, stores carried off", Cul(e.culture).c_str(),
                              cul(e.culture2).c_str(), at.c_str(), e.amount);
            break;
        case EV_FEUD_BEGINS:
            std::snprintf(b, sizeof b, "Blood feud between %s and %s, raid answering raid around %s", cul(e.culture).c_str(),
                          cul(e.culture2).c_str(), at.c_str());
            break;
        case EV_FEUD_ENDS:
            std::snprintf(b, sizeof b, "The feud between %s and %s %s after %.0f years", cul(e.culture).c_str(),
                          cul(e.culture2).c_str(), e.flags & 1 ? "is settled" : "dies away", e.amount);
            break;
        case EV_POLITY_FOUNDED: {
            static const char* how[] = {"gathers followers and rules from", "unites the villages against raiders at",
                                        "breaks away and rules from", "rises from the ruins and rules from",
                                        "leads the rising and rules from", "unites the clans and rules from a camp at",
                                        "leads the exiles of a fallen realm and rules from",
                                        "turns on his paymasters, seizes the town and rules from",
                                        "leads the tribes that would not follow the new khan, and rules from"};
            std::snprintf(b, sizeof b, "%s %s %s: %s begins", fig(e.cell2).c_str(), how[std::min<int>(e.flags, 8)],
                          where(w, e.cell).c_str(), pol(e.culture2).c_str());
            break;
        }
        case EV_POLITY_LEVEL: {
            static const char* lv[] = {"", "a chiefdom", "a kingdom", "a state with ranks of officials"};
            const int nl = std::clamp(int(e.amount), 1, 3);
            std::snprintf(b, sizeof b, "%s %s %s", Pol(e.culture2).c_str(), e.amount > e.amount2 ? "grows into" : "falls back to",
                          lv[nl]);
            break;
        }
        case EV_RULER: {
            static const char* how[] = {"inherits", "is chosen by the elders to rule", "wins the fight for", "seizes",
                                        "founds"};
            std::snprintf(b, sizeof b, "%s %s %s, aged %.0f", fig(e.cell).c_str(), how[std::min<int>(e.flags, 4)],
                          pol(e.culture2).c_str(), e.amount);
            break;
        }
        case EV_RULER_DIED: {
            static const char* how[] = {"dies", "falls in battle", "is killed by rivals", "is killed by rebels", "dies of the pestilence"};
            std::snprintf(b, sizeof b, "%s of %s %s, aged %.0f, after %.0f years", fig(e.cell).c_str(), pol(e.culture2).c_str(),
                          how[std::min<int>(e.flags, 4)], e.amount, e.amount2);
            break;
        }
        case EV_SUCCESSION_CRISIS:
            std::snprintf(b, sizeof b, "Succession crisis in %s: %s against %s", pol(e.culture2).c_str(), fig(e.cell).c_str(),
                          fig(e.cell2).c_str());
            break;
        case EV_WAR: {
            static const char* how[] = {"is beaten back", "forces it to pay tribute", "conquers it"};
            std::snprintf(b, sizeof b, "%s attacks %s and %s (%.0f dead)", Pol(e.culture).c_str(), pol(e.culture2).c_str(),
                          how[std::min<int>(e.flags, 2)], e.amount);
            break;
        }
        case EV_TRIBUTE_ENDS:
            std::snprintf(b, sizeof b, "%s stops paying tribute to %s", Pol(e.culture).c_str(), pol(e.culture2).c_str());
            break;
        case EV_WAR_DECLARED:
            if (e.flags == 2)
                std::snprintf(b, sizeof b, "%s marches on %s, to overthrow its ruler", Pol(e.culture).c_str(), pol(e.culture2).c_str());
            else if (e.flags == 5)
                std::snprintf(b, sizeof b, "The horsemen of %s ride against %s, to conquer it", pol(e.culture).c_str(), pol(e.culture2).c_str());
            else if (e.flags == 4)
                std::snprintf(b, sizeof b, "The warriors of %s ride out to plunder the land of %s", pol(e.culture).c_str(), pol(e.culture2).c_str());
            else if (e.flags == 3)
                std::snprintf(b, sizeof b, "%s marches on %s, to bring it back under its rule", Pol(e.culture).c_str(),
                              pol(e.culture2).c_str());
            else
                std::snprintf(b, sizeof b, "%s goes to war against %s, to %s", Pol(e.culture).c_str(), pol(e.culture2).c_str(),
                              e.flags == 0 ? "conquer it" : "make it pay tribute");
            break;
        case EV_BATTLE: {
            const bool aw = e.flags & 1;
            const std::string winner = aw ? Pol(e.culture) : Pol(e.culture2), loser = aw ? pol(e.culture2) : pol(e.culture);
            const std::string name = e.spare && nb ? "The battle of " + nb->settlement(e.spare - 1, 0xFFFFFFFFu, when) : "A battle " + at;
            const std::string led = e.cell2 ? ", led by " + fig(e.cell2 - 1) + "," : "";
            char slaves[64] = "";
            if (e.flags >> 4) std::snprintf(slaves, sizeof slaves, "; about %d of the beaten are led away as slaves", int(e.flags >> 4) * 100);
            std::snprintf(b, sizeof b, "%s: %s%s %s %s (the victors lose %.0f, the beaten %.0f)%s%s", name.c_str(), winner.c_str(),
                          led.c_str(), e.flags & 2 ? "routs" : "defeats", loser.c_str(), aw ? e.amount : e.amount2,
                          aw ? e.amount2 : e.amount, e.flags & 4 ? "; a commander falls" : "", slaves);
            break;
        }
        case EV_SIEGE: {
            static const char* sack[] = {"plunders it", "massacres %.0f of its people", "carries %.0f of its people off as slaves",
                                         "spares it"};
            const std::string city = e.spare && nb ? nb->settlement(e.spare - 1, 0xFFFFFFFFu, when) : "the capital " + at;
            char what[96];
            std::snprintf(what, sizeof what, sack[(e.flags >> 2) & 3], e.amount);
            if (e.flags & 1)
                std::snprintf(b, sizeof b, "%s %s %s, capital of %s, after %.0f months and %s", Pol(e.culture).c_str(),
                              e.flags & 2 ? "storms" : "starves out", city.c_str(), pol(e.culture2).c_str(), e.amount2, what);
            else
                std::snprintf(b, sizeof b, "%s's assault on %s, capital of %s, fails after %.0f months of siege", Pol(e.culture).c_str(),
                              city.c_str(), pol(e.culture2).c_str(), e.amount2);
            break;
        }
        case EV_PEACE: {
            static const char* how[] = {"%s's war on %s ends in failure", "%s makes %s pay tribute", "%s conquers %s",
                                        "%s and %s make peace, both worn out", "The rising of %s against %s is crushed", "",
                                        "%s wins its freedom from %s", "The raiders of %s ride home from %s with their plunder",
                                        "%s conquers %s, but leaves its king his throne as a client, to pay tribute and send men to its wars"};
            char head[240];
            if (e.flags == 5)
                std::snprintf(head, sizeof head, "%s of %s takes the throne of %s", fig(e.cell).c_str(), pol(e.culture).c_str(),
                              pol(e.culture2).c_str());
            else
                std::snprintf(head, sizeof head, how[std::min<int>(e.flags, 8)], e.flags == 4 || e.flags == 7 ? pol(e.culture).c_str() : Pol(e.culture).c_str(),
                              pol(e.culture2).c_str());
            if (e.flags == 2 && e.spare)
                std::snprintf(b, sizeof b, "%s and carries about %d of its people off as slaves (%.0f dead in %.0f months)", head,
                              int(e.spare) * 100, e.amount, e.amount2);
            else if ((e.flags == 0 || e.flags == 3) && e.spare)
                std::snprintf(b, sizeof b, "%s (%.0f dead in %.0f months); they swear a peace for %d years", head, e.amount, e.amount2,
                              int(e.spare));
            else
                std::snprintf(b, sizeof b, "%s (%.0f dead in %.0f months)", head, e.amount, e.amount2);
            break;
        }
        case EV_TRUCE_BROKEN:
            std::snprintf(b, sizeof b, "%s of %s breaks the sworn peace with %s, %.0f years before its end", fig(e.cell).c_str(),
                          pol(e.culture).c_str(), pol(e.culture2).c_str(), e.amount);
            break;
        case EV_SUBMITS:
            std::snprintf(b, sizeof b, "%s of %s bows to %s without a fight: a client king, to pay tribute and send men to its wars",
                          fig(e.cell).c_str(), pol(e.culture).c_str(), pol(e.culture2).c_str());
            break;
        case EV_CEDES:
            std::snprintf(b, sizeof b, "%s gives up %.0f province%s (%.0f km2) to %s at the peace, nearest %s", pol(e.culture).c_str(),
                          e.amount, e.amount == 1 ? "" : "s", e.amount2, pol(e.culture2).c_str(), at.c_str());
            break;
        case EV_REFUGEES:
            std::snprintf(b, sizeof b, "%.0f of %s flee the fighting at %s for %s", e.amount, cul(e.culture).c_str(), at.c_str(),
                          where(w, e.cell2).c_str());
            break;
        case EV_HORDE_MOVES:
            if (e.spare)
                std::snprintf(b, sizeof b, "%s %s and moves with %.0f of its people from %s to %s; %d of its tribes (%.0f people) will not "
                              "follow and stay behind", Pol(e.culture2).c_str(), e.flags & 1 ? "flees its grazing" : "strikes camp",
                              e.amount, at.c_str(), where(w, e.cell2).c_str(), int(e.spare), e.amount2);
            else
                std::snprintf(b, sizeof b, "%s %s and moves with %.0f of its people from %s to %s", Pol(e.culture2).c_str(),
                              e.flags & 1 ? "flees its grazing" : "strikes camp", e.amount, at.c_str(), where(w, e.cell2).c_str());
            break;
        case EV_PESTILENCE: {
            const std::string town = e.spare && nb ? nb->settlement(e.spare - 1, 0xFFFFFFFFu, when) : "the capital " + at;
            std::snprintf(b, sizeof b, "Sickness spreads in %s, capital of %s, besieged by %s for %.0f months: %.0f die", town.c_str(),
                          pol(e.culture2).c_str(), pol(e.culture).c_str(), e.amount2, e.amount);
            break;
        }
        case EV_TRIBUTE_DEMAND:
            std::snprintf(b, sizeof b, "%s demands tribute of %s, which %s", Pol(e.culture).c_str(), pol(e.culture2).c_str(),
                          e.flags & 1 ? "pays to be spared" : "refuses");
            break;
        case EV_PILLAGE: {
            const std::string near = e.spare && nb ? "around " + nb->settlement(e.spare - 1, 0xFFFFFFFFu, when) : "near " + at;
            if (e.amount2 >= 1)
                std::snprintf(b, sizeof b, "The warriors of %s ravage the land of %s %s, kill %.0f and carry %.0f off as slaves",
                              pol(e.culture).c_str(), pol(e.culture2).c_str(), near.c_str(), e.amount, e.amount2);
            else
                std::snprintf(b, sizeof b, "The warriors of %s ravage the land of %s %s and kill %.0f", pol(e.culture).c_str(),
                              pol(e.culture2).c_str(), near.c_str(), e.amount);
            break;
        }
        case EV_BREAKAWAY:
            std::snprintf(b, sizeof b, "%s breaks away from %s under %s", Pol(e.culture2).c_str(), pol(e.culture).c_str(),
                          fig(e.cell).c_str());
            break;
        case EV_REVOLT:
            if (e.flags & 2)
                std::snprintf(b, sizeof b, "%s rise against %s around %s, beat the troops sent against them and proclaim %s (%.0f dead)",
                              Cul(e.culture).c_str(), pol(e.culture2).c_str(), at.c_str(),
                              e.cell2 ? pol(e.cell2 - 1).c_str() : "a realm of their own", e.amount);
            else
                std::snprintf(b, sizeof b, "%s rise against %s around %s and are %s (%.0f dead)", Cul(e.culture).c_str(),
                              pol(e.culture2).c_str(), at.c_str(), e.flags & 1 ? "victorious" : "crushed", e.amount);
            break;
        case EV_COUP:
            if (e.flags & 1)
                std::snprintf(b, sizeof b, "%s of %s plots against %s and is found out", fig(e.cell).c_str(), org(e.culture).c_str(),
                              fig(e.cell2).c_str());
            else
                std::snprintf(b, sizeof b, "%s of %s overthrows %s and takes %s", fig(e.cell).c_str(), org(e.culture).c_str(),
                              fig(e.cell2).c_str(), pol(e.culture2).c_str());
            break;
        case EV_POLITY_ENDS:
            if (e.culture)
                std::snprintf(b, sizeof b, "%s is swallowed by %s", Pol(e.culture2).c_str(), pol(e.culture - 1).c_str());
            else
                std::snprintf(b, sizeof b, "%s falls apart", Pol(e.culture2).c_str());
            break;
        case EV_MARRIAGE:
            std::snprintf(b, sizeof b, "%s marries %s, binding %s to %s", fig(e.cell).c_str(), fig(e.cell2).c_str(),
                          e.culture ? pol(e.culture - 1).c_str() : "?", e.culture2 ? pol(e.culture2 - 1).c_str() : "?");
            break;
        case EV_ORG_FOUNDED: {
            const std::string seat = e.cell2 && nb ? " at " + nb->settlement(e.cell2 - 1) : "";
            if (e.flags & 1)
                std::snprintf(b, sizeof b, "%s founds %s%s", fig(e.cell).c_str(), org(e.culture2).c_str(), seat.c_str());
            else
                std::snprintf(b, sizeof b, "%s founds %s in %s%s", fig(e.cell).c_str(), org(e.culture2).c_str(), pol(e.culture).c_str(),
                              seat.c_str());
            break;
        }
        case EV_TRADE_POST: {
            const std::string post = nb ? nb->settlement(e.cell) : "a distant town";
            static const char* why[] = {"opens a trading post at %s", "loses its post at %s: the town is no more",
                                        "loses its post at %s, seized in war"};
            char what[160];
            std::snprintf(what, sizeof what, why[std::min<int>(e.flags, 2)], post.c_str());
            std::string who = org(e.culture2);
            if (!who.empty()) who[0] = char(std::toupper(static_cast<unsigned char>(who[0])));
            std::snprintf(b, sizeof b, "%s %s", who.c_str(), what);
            break;
        }
        case EV_TRADE_CUT:
            std::snprintf(b, sizeof b, "War between %s and %s cuts the trade between them (worth %.0f a year)", pol(e.culture).c_str(),
                          pol(e.culture2).c_str(), e.amount);
            break;
        case EV_GOOD_ARRIVES: {
            std::string g = good_name(int(e.culture));
            if (!g.empty()) g[0] = char(std::toupper(static_cast<unsigned char>(g[0])));
            const std::string town = nb ? nb->settlement(e.cell) : "a market";
            std::snprintf(b, sizeof b, "%s reach%s these lands for the first time, at the market of %s", g.c_str(),
                          e.culture == GD_LUXURY ? "" : "es", town.c_str());
            break;
        }
        case EV_GRAIN_RELIEF: {
            const std::string town = nb ? nb->settlement(e.cell) : "a market";
            std::snprintf(b, sizeof b, "Grain bought at the market of %s feeds the hungry in a bad year (%.0f people's food for a year)",
                          town.c_str(), e.amount);
            break;
        }
        case EV_CHIEF_MARKET: {
            const std::string town = nb ? nb->settlement(e.cell) : "a town";
            const std::string old = e.cell2 && nb ? ", outdoing " + nb->settlement(e.cell2 - 1) : "";
            std::snprintf(b, sizeof b, "%s becomes the chief market of its lands%s (trade worth %.0f a year)", town.c_str(), old.c_str(),
                          e.amount);
            break;
        }
        case EV_DEBT_BONDAGE:
            if (e.flags & 1)
                std::snprintf(b, sizeof b, "Over a generation, some %.0f farmers of %s, too many on too little land, sell themselves "
                              "and their children into slavery for debts they cannot pay, most around %s", e.amount, pol(e.culture2).c_str(), at.c_str());
            else
                std::snprintf(b, sizeof b, "Famine drives %.0f farmers of %s to sell themselves and their children into slavery to pay "
                              "their debts, most around %s", e.amount, pol(e.culture2).c_str(), at.c_str());
            break;
        case EV_DEBT_REMISSION:
            std::snprintf(b, sizeof b, "%s cancels the debts of the people of %s and frees %.0f of them sold into slavery for debt",
                          fig(e.cell).c_str(), pol(e.culture2).c_str(), e.amount);
            break;
        case EV_SLAVE_REVOLT: {
            char head[240];
            std::snprintf(head, sizeof head, "%.0f slaves of %s, most of them %s, rise around %s", e.amount2, pol(e.culture2).c_str(),
                          cul(e.culture).c_str(), at.c_str());
            if (e.flags == 2)
                std::snprintf(b, sizeof b, "%s: they beat the troops sent against them, take a town and proclaim %s, a realm of the freed "
                              "(%.0f dead)", head, e.cell2 ? pol(e.cell2 - 1).c_str() : "a realm of their own", e.amount);
            else if (e.flags == 1)
                std::snprintf(b, sizeof b, "%s: they break out and flee to free land at %s (%.0f dead)", head,
                              e.cell2 ? where(w, e.cell2 - 1).c_str() : "the frontier", e.amount);
            else
                std::snprintf(b, sizeof b, "%s: the rising is crushed, and %.0f are killed or put to death", head, e.amount);
            break;
        }
        case EV_SLAVES_FLEE:
            std::snprintf(b, sizeof b, "%.0f slaves of %s run away to free land beyond its borders this year, most of them from around %s",
                          e.amount, pol(e.culture2).c_str(), at.c_str());
            break;
        case EV_FAITH_SCHISM:
            std::snprintf(b, sizeof b, "The church of %s breaks with %s and becomes %s (\"%s\"), its own, teaching %s; %.0f go with it",
                          e.flags & 1 ? ("the " + (nb ? nb->culture(e.culture2) : std::string("people"))).c_str() : pol(e.culture2).c_str(), nb ? nb->faith(e.cell).c_str() : "its faith", nb ? nb->faith(e.culture).c_str() : "a church",
                          nb ? nb->faith_meaning(e.culture).c_str() : "", nb ? nb->creed(e.culture).c_str() : "", e.amount);
            break;
        case EV_FAITH_POLICY: {
            static const char* how[] = {"tolerates", "taxes", "persecutes"};
            std::snprintf(b, sizeof b, "%s, of %s, %s those of other faiths in %s (%.0f%% of his people)", fig(e.cell).c_str(),
                          nb ? nb->faith(e.culture).c_str() : "his faith", how[std::min<int>(e.flags, 2)], pol(e.culture2).c_str(), 100.0f * e.amount);
            break;
        }
        case EV_PERSECUTION:
            if (e.flags & 1)
                std::snprintf(b, sizeof b, "%s drives out %.0f followers of %s", pol(e.culture2).c_str(), e.amount, nb ? nb->faith(e.culture).c_str() : "another faith");
            else
                std::snprintf(b, sizeof b, "In %s, %.0f followers of %s are massacred", pol(e.culture2).c_str(), e.amount, nb ? nb->faith(e.culture).c_str() : "another faith");
            break;
        case EV_HOLY_WAR:
            std::snprintf(b, sizeof b, "%s makes holy war for %s on %s%s", pol(e.culture).c_str(), nb ? nb->faith(e.cell).c_str() : "its faith",
                          pol(e.culture2).c_str(), e.flags & 1 ? ", to take its holy city from the unbelievers" : ", unbelievers");
            break;
        case EV_CHURCH_LANDS:
            if (e.flags & 1)
                std::snprintf(b, sizeof b, "%s seizes the lands of the temples of %s in %s (%.0f%% of its land), and their wealth", fig(e.cell).c_str(),
                              nb ? nb->faith(e.culture).c_str() : "his faith", pol(e.culture2).c_str(), 100.0f * e.amount);
            else
                std::snprintf(b, sizeof b, "The temples of %s now hold %.0f%% of the land of %s, given by the pious and never given back",
                              nb ? nb->faith(e.culture).c_str() : "its faith", 100.0f * e.amount, pol(e.culture2).c_str());
            break;
        case EV_SLAVE_TRADE:
            std::snprintf(b, sizeof b, "%s buys %.0f slaves along the roads of trade, most from %s; %.0f die on the way", pol(e.culture2).c_str(),
                          e.amount, e.culture != 0xFFFFFFFFu ? pol(e.culture).c_str() : "lands of no realm", e.amount2);
            break;
        case EV_CAPTIVE_RAID:
            std::snprintf(b, sizeof b, "%s, short of slaves, sends its warriors into %s to take captives%s", pol(e.culture).c_str(),
                          pol(e.culture2).c_str(), e.flags & 1 ? ", unbelievers all" : "");
            break;
        case EV_ABOLITIONISTS:
            if (e.flags & 1)
                std::snprintf(b, sizeof b, "The slave-owners of %s have %s ban the society against slavery", pol(e.culture2).c_str(), fig(e.cell).c_str());
            else
                std::snprintf(b, sizeof b, "%s founds a society against slavery in %s, where %.0f are held%s%s", fig(e.cell).c_str(), pol(e.culture2).c_str(),
                              e.amount, nb && e.culture != 0xFFFFFFFFu ? ", in the name of " : "",
                              nb && e.culture != 0xFFFFFFFFu ? nb->faith(e.culture).c_str() : "");
            break;
        case EV_ABOLITION:
            if (e.amount >= 1)
                std::snprintf(b, sizeof b, "%s abolishes slavery in %s and frees %.0f slaves%s", fig(e.cell).c_str(), pol(e.culture2).c_str(),
                              e.amount, e.flags & 1 ? ", yielding to the society against slavery" : "");
            else
                std::snprintf(b, sizeof b, "%s abolishes slavery in %s", fig(e.cell).c_str(), pol(e.culture2).c_str());
            break;
        case EV_MERC_HIRED: {
            std::string who = org(e.culture2);
            std::snprintf(b, sizeof b, "%s hires %s, %.0f men, for its war on %s, at %.0f a year", Pol(e.culture).c_str(), who.c_str(),
                          e.amount, e.cell2 ? pol(e.cell2 - 1).c_str() : "its enemies", e.amount2);
            break;
        }
        case EV_MERC_TURNS: {
            std::string who = org(e.culture2);
            if (!who.empty()) who[0] = char(std::toupper(static_cast<unsigned char>(who[0])));
            if (e.flags == 1)
                std::snprintf(b, sizeof b, "%s, unpaid by %s for months, goes over to %s with its %.0f men", who.c_str(),
                              pol(e.culture).c_str(), e.cell2 ? pol(e.cell2 - 1).c_str() : "the enemy", e.amount);
            else if (e.flags == 2)
                std::snprintf(b, sizeof b, "%s, unpaid by %s for months, turns on it near %s with its %.0f men and seizes a town%s%s",
                              who.c_str(), pol(e.culture).c_str(), at.c_str(), e.amount, e.cell2 ? ": " : "",
                              e.cell2 ? (pol(e.cell2 - 1) + " begins").c_str() : "");
            else
                std::snprintf(b, sizeof b, "%s, unpaid by %s for months, deserts near %s with its %.0f men and takes %.0f in plunder "
                              "from its lands as it goes", who.c_str(), pol(e.culture).c_str(), at.c_str(), e.amount, e.amount2);
            break;
        }
        case EV_MERC_RAVAGES: {
            std::string who = org(e.culture2);
            if (!who.empty()) who[0] = char(std::toupper(static_cast<unsigned char>(who[0])));
            std::snprintf(b, sizeof b, "%s, without work or pay, lives off the land around %s in %s: %.0f die, %.0f of food is taken",
                          who.c_str(), at.c_str(), pol(e.culture).c_str(), e.amount, e.amount2);
            break;
        }
        case EV_TRIBE_LEAVES: {
            std::string who = org(e.culture);
            if (!who.empty()) who[0] = char(std::toupper(static_cast<unsigned char>(who[0])));
            std::snprintf(b, sizeof b, "%s, %.0f strong, breaks away from %s and goes its own way from its grazing around %s", who.c_str(),
                          e.amount, pol(e.culture2).c_str(), at.c_str());
            break;
        }
        case EV_TRIBE_JOINS: {
            std::string who = org(e.culture);
            if (!who.empty()) who[0] = char(std::toupper(static_cast<unsigned char>(who[0])));
            std::snprintf(b, sizeof b, "%s, %.0f strong, joins %s from its grazing around %s", who.c_str(), e.amount, pol(e.culture2).c_str(),
                          at.c_str());
            break;
        }
        case EV_HORDE_SPLITS:
            if (e.flags & 1)
                std::snprintf(b, sizeof b, "%s falls apart at its leader's death: %d tribes (%.0f people) will not follow his heir, and too few "
                              "are left to hold it together", Pol(e.culture2).c_str(), int(e.amount2), e.amount);
            else
                std::snprintf(b, sizeof b, "At its leader's death, %d tribes of %s (%.0f people) will not follow his heir and go their own way",
                              int(e.amount2), pol(e.culture2).c_str(), e.amount);
            break;
        case EV_FIEF_HEREDITARY: {
            const std::string seat = nb ? nb->settlement(e.cell2) : "his father's province";
            std::snprintf(b, sizeof b, "%s inherits %s from his father, the second of his line to do so: %s now holds it by right of birth in %s",
                          fig(e.cell).c_str(), seat.c_str(), org(e.culture).c_str(), pol(e.culture2).c_str());
            break;
        }
        case EV_LANDS_GRANTED:
            std::snprintf(b, sizeof b, "Short of silver for the war, %s grants %d of the provinces of %s to warriors for their service",
                          fig(e.cell).c_str(), int(e.amount), pol(e.culture2).c_str());
            break;
        case EV_FIEF_REVOKED: {
            const std::string seat = nb ? nb->settlement(e.cell2) : "a province";
            std::snprintf(b, sizeof b, "%s takes %s back from the family that held it, and sends a governor of his own%s", fig(e.cell).c_str(),
                          seat.c_str(), e.flags & 1 ? ": they will not give it up, and rise" : "");
            break;
        }
        case EV_CLIENT_ANNEXED:
            std::snprintf(b, sizeof b, "Its client king dead, %s takes %s for itself (%.0f people)", pol(e.culture2).c_str(), pol(e.culture).c_str(),
                          e.amount);
            break;
        case EV_CASTLE_BUILT: {
            const std::string seat = nb ? nb->settlement(e.cell2) : "his seat";
            std::snprintf(b, sizeof b, "%s%s%s raises %s at %s, in %s", fig(e.cell).c_str(), e.culture ? " of " : "",
                          e.culture ? org(e.culture - 1).c_str() : "", e.amount >= 2 ? "a keep of stone" : "a castle of earth and timber",
                          seat.c_str(), pol(e.culture2).c_str());
            break;
        }
        case EV_CASTLE_RAZED: {
            const std::string seat = nb ? nb->settlement(e.cell2) : "a lord's seat";
            std::snprintf(b, sizeof b, "%s orders the castle at %s pulled down%s", fig(e.cell).c_str(), seat.c_str(),
                          e.flags & 1 ? ": its lord shuts the gates and rises against him" : ", and it is done");
            break;
        }
        case EV_PRIVATE_WAR: {
            const std::string a = nb ? nb->settlement(uint32_t(e.amount)) : "his seat", d = nb ? nb->settlement(uint32_t(e.amount2)) : "his";
            std::snprintf(b, sizeof b, "%s, lord of %s, makes war on his neighbour %s, lord of %s, and the king of %s cannot stop it",
                          fig(e.cell).c_str(), a.c_str(), fig(e.cell2).c_str(), d.c_str(), pol(e.culture2).c_str());
            break;
        }
        case EV_PRIVATE_WAR_ENDS: {
            const int res = e.flags & 7;
            const bool second = e.flags & 8;
            const std::string w = fig(second ? e.cell2 : e.cell), l = fig(second ? e.cell : e.cell2);
            const std::string fell = (e.flags & 48) == 48 ? "; both lords fell in it"
                                     : (e.flags & 16) ? "; " + fig(e.cell) + " fell in it"
                                     : (e.flags & 32) ? "; " + fig(e.cell2) + " fell in it" : "";
            char tail[160];
            std::snprintf(tail, sizeof tail, " after %d years and %.0f dead%s", int(e.amount2), e.amount, fell.c_str());
            if (res == 1)
                std::snprintf(b, sizeof b, "The king of %s imposes his peace on %s and %s%s", pol(e.culture2).c_str(), fig(e.cell).c_str(),
                              fig(e.cell2).c_str(), tail);
            else if (res == 3)
                std::snprintf(b, sizeof b, "%s wins his private war with %s and takes all his land, %d holdings, for a son of his house%s", w.c_str(),
                              l.c_str(), int(e.spare), tail);
            else if (res == 2)
                std::snprintf(b, sizeof b, "%s wins his private war with %s and takes %d of his knights' fees%s", w.c_str(), l.c_str(), int(e.spare),
                              tail);
            else
                std::snprintf(b, sizeof b, "%s and %s, worn out, make a truce in %s%s", fig(e.cell).c_str(), fig(e.cell2).c_str(),
                              pol(e.culture2).c_str(), tail);
            break;
        }
        case EV_FEUDAL_CUSTOM:
            if (e.flags & 1)
                std::snprintf(b, sizeof b, "%s takes back what custom had given his lords: in %s, grants again pass to sons only at the king's "
                              "pleasure", fig(e.cell).c_str(), pol(e.culture2).c_str());
            else
                std::snprintf(b, sizeof b, "In %s, custom now holds that a lord's land passes to his son, and %s cannot gainsay it",
                              pol(e.culture2).c_str(), fig(e.cell).c_str());
            break;
        case EV_KNIGHTS_ENFEOFFED:
            std::snprintf(b, sizeof b, "The lords of %s grant %d holdings of their land to knights, for their service in arms",
                          pol(e.culture2).c_str(), int(e.amount));
            break;
        case EV_SERFDOM:
            if (e.flags & 1)
                std::snprintf(b, sizeof b, "In %s, few peasants are still bound to their lords' land: %.0f%% of its farmers (%.0f people)",
                              pol(e.culture2).c_str(), 100.0f * e.amount2, e.amount);
            else
                std::snprintf(b, sizeof b, "In %s, the peasants are bound to the soil: %.0f%% of its farmers (%.0f people) belong to their lords' "
                              "land, owe them labour, and may not leave", pol(e.culture2).c_str(), 100.0f * e.amount2, e.amount);
            break;
        case EV_PEASANT_REVOLT:
            if (e.flags & 1)
                std::snprintf(b, sizeof b, "%.0f serfs of %s rise against their lords%s and win charters of freedom for their villages (%.0f dead)",
                              e.amount2, pol(e.culture2).c_str(), e.cell2 ? (", kill " + fig(e.cell2 - 1) + ",").c_str() : "", e.amount);
            else
                std::snprintf(b, sizeof b, "%.0f serfs of %s rise against their lords and are cut down by their knights (%.0f dead)", e.amount2,
                              pol(e.culture2).c_str(), e.amount);
            break;
        case EV_SERFS_FREED:
            if (e.flags & 1)
                std::snprintf(b, sizeof b, "%s lets the lords of %s bind their peasants to the land again", fig(e.cell).c_str(), pol(e.culture2).c_str());
            else
                std::snprintf(b, sizeof b, "%s frees the serfs of %s, %.0f people, against the will of its lords", fig(e.cell).c_str(),
                              pol(e.culture2).c_str(), e.amount);
            break;
        case EV_SERFS_FLEE:
            std::snprintf(b, sizeof b, "%.0f serfs run from their lords in %s, to a town or beyond the border", e.amount, pol(e.culture2).c_str());
            break;
        case EV_SLAVES_SETTLED:
            std::snprintf(b, sizeof b, "The lords of %s settle %.0f of their slaves on plots of their own, as serfs", pol(e.culture2).c_str(), e.amount);
            break;
        case EV_DISEASE_EMERGES: {
            const std::string nm = disease_name(e.spare), where = e.culture2 != 0xFFFFFFFFu ? " in " + pol(e.culture2) : "";
            if (e.flags & 1)
                std::snprintf(b, sizeof b, "Out of the rats of the dry lands%s comes a new sickness, %s, carried by their fleas along the roads of "
                              "trade (it kills %.0f%% of those it strikes)", where.c_str(), nm.c_str(), 100.0f * e.amount);
            else
                std::snprintf(b, sizeof b, "Among the crowded farmers%s, a sickness passes from their beasts to them: %s (it kills %.0f%% of those "
                              "it strikes who have never had it)", where.c_str(), nm.c_str(), 100.0f * e.amount);
            break;
        }
        case EV_EPIDEMIC: {
            const std::string nm = disease_name(e.spare), where = e.culture2 != 0xFFFFFFFFu ? pol(e.culture2) : "lands of no realm";
            std::snprintf(b, sizeof b, "%s breaks out, worst in %s, among people who have no defence against it", nm.c_str(), where.c_str());
            if (b[0] == 't') b[0] = 'T';
            break;
        }
        case EV_EPIDEMIC_ENDS: {
            const std::string nm = disease_name(e.spare);
            std::snprintf(b, sizeof b, "%s dies down after %d years, having killed %.0f people", nm.c_str(), int(e.amount2), e.amount);
            if (b[0] == 't') b[0] = 'T';
            break;
        }
        case EV_PLAGUE_TOLL:
            std::snprintf(b, sizeof b, "%s kills %.0f people in %s this year, %.0f%% of its people", disease_name(e.spare).c_str(), e.amount,
                          pol(e.culture2).c_str(), 100.0f * e.amount2);
            if (b[0] == 't') b[0] = 'T';
            break;
        case EV_SLAVERY_RESTORED:
            std::snprintf(b, sizeof b, "%s makes slavery lawful again in %s", fig(e.cell).c_str(), pol(e.culture2).c_str());
            break;
        case EV_CONFISCATION:
            std::snprintf(b, sizeof b, "%s of %s seizes %.0f of the wealth of %s", fig(e.cell).c_str(), pol(e.culture).c_str(), e.amount,
                          org(e.culture2).c_str());
            break;
        case EV_FISCAL_CRISIS:
            std::snprintf(b, sizeof b, "%s cannot pay its warriors: %.0f desert", Pol(e.culture2).c_str(), e.amount);
            break;
        case EV_MONUMENT: {
            const std::string town = nb ? nb->settlement(e.cell2) : "the capital";
            std::snprintf(b, sizeof b, "%s raises a great monument at %s", fig(e.cell).c_str(), town.c_str());
            break;
        }
        case EV_REFORM:
            std::snprintf(b, sizeof b, "%s reorders the officials of %s", fig(e.cell).c_str(), pol(e.culture2).c_str());
            break;
        case EV_TAXES:
            std::snprintf(b, sizeof b, "%s %s the taxes of %s", fig(e.cell).c_str(), e.flags & 1 ? "lowers" : "raises",
                          pol(e.culture2).c_str());
            break;
        case EV_EXECUTION:
            std::snprintf(b, sizeof b, "%s has %s put to death", fig(e.cell).c_str(), fig(e.cell2).c_str());
            break;
        case EV_DISMISSAL:
            std::snprintf(b, sizeof b, "%s strips %s of command%s%s", fig(e.cell).c_str(), fig(e.cell2).c_str(),
                          e.culture ? " of " : "", e.culture ? org(e.culture - 1).c_str() : "");
            break;
        case EV_LEADER: {
            static const char* how[] = {"inherits the leadership of", "is chosen to lead", "is appointed to lead"};
            std::snprintf(b, sizeof b, "%s %s %s", fig(e.cell).c_str(), how[std::min<int>(e.flags, 2)], org(e.culture2).c_str());
            break;
        }
        case EV_SCHISM:
            std::snprintf(b, sizeof b, "%s splits from %s: %s", fig(e.cell).c_str(), org(e.culture).c_str(), org(e.culture2).c_str());
            break;
        case EV_BANNED:
            std::snprintf(b, sizeof b, "%s bans %s%s", fig(e.cell).c_str(), org(e.culture2).c_str(),
                          e.flags & 1 ? ", which goes underground" : "");
            break;
        case EV_TRANSFORMED: {
            static const char* kinds[] = {"the ruling house", "a warband", "the established priesthood", "a noble house",
                                          "a sect", "a household", "a rebel band"};
            std::string o = org(e.culture2);
            if (!o.empty()) o[0] = char(std::toupper(static_cast<unsigned char>(o[0])));
            std::snprintf(b, sizeof b, "%s becomes %s", o.c_str(), kinds[std::clamp(int(e.amount), 0, 6)]);
            break;
        }
        case EV_ORG_DISSOLVED: {
            std::string o = org(e.culture2);
            if (!o.empty()) o[0] = char(std::toupper(static_cast<unsigned char>(o[0])));
            std::snprintf(b, sizeof b, "%s is no more", o.c_str());
            break;
        }
        case EV_BACKS_CLAIMANT: {
            std::string o = org(e.culture2);
            if (!o.empty()) o[0] = char(std::toupper(static_cast<unsigned char>(o[0])));
            std::snprintf(b, sizeof b, "%s backs %s for the throne of %s", o.c_str(), fig(e.cell).c_str(), pol(e.culture).c_str());
            break;
        }
        case EV_FAITH_FOUNDED:
            if (nb) {
                const std::string lin = nb->lineage(e.culture);
                std::snprintf(b, sizeof b, "%s founds %s (\"%s\")%s%s, teaching %s; %.0f follow him", fig(e.cell).c_str(), nb->faith(e.culture).c_str(),
                              nb->faith_meaning(e.culture).c_str(), lin.empty() ? "" : ", ", lin.c_str(), nb->creed(e.culture).c_str(), e.amount);
            }
            else std::snprintf(b, sizeof b, "%s founds a faith", fig(e.cell).c_str());
            break;
        case EV_RULER_CONVERTS:
            std::snprintf(b, sizeof b, "%s of %s takes up %s, which %.0f%% of his people follow", fig(e.cell).c_str(), pol(e.culture2).c_str(),
                          nb ? nb->faith(e.culture).c_str() : "a new faith", 100.0f * e.amount);
            break;
        case EV_FAITH_SPREADS:
            std::snprintf(b, sizeof b, "%s wins its first thousand among %s", nb ? nb->faith(e.culture).c_str() : "a faith", cul(e.culture2).c_str());
            if (b[0] == 't') b[0] = 'T';
            break;
        case EV_FAITH_DIES:
            std::snprintf(b, sizeof b, "The last followers of %s turn away (it once had %.0f)", nb ? nb->faith(e.culture).c_str() : "a faith", e.amount);
            break;
        case EV_PROPHET:
            std::snprintf(b, sizeof b, "%s begins to preach to %s at %s", fig(e.cell).c_str(), cul(e.culture).c_str(),
                          where(w, e.cell2).c_str());
            break;
        case EV_CIVIL_WAR:
            if (e.flags & 2)
                std::snprintf(b, sizeof b, "Civil war in %s: %s takes the throne, and %s raises an army against him",
                              pol(e.culture2).c_str(), fig(e.cell).c_str(), fig(e.cell2).c_str());
            else
                std::snprintf(b, sizeof b, "Civil war in %s: %s defeats %s (%.0f dead)%s", pol(e.culture2).c_str(), fig(e.cell).c_str(),
                              fig(e.cell2).c_str(), e.amount, e.flags & 1 ? ", and the land is split" : "");
            break;
        case EV_INVENTION:
        case EV_TECH_ADOPTED:
        case EV_TECH_LOST: {
            const TechTable& T = techs();
            const std::string what = e.culture2 < T.size() ? T[e.culture2].name : "?";
            // Specialist knowledge belongs to a realm's keepers; common knowledge to a people.
            std::string who = e.amount2 > 0 ? Pol(uint32_t(e.amount2) - 1) : Cul(e.culture);
            const bool one = e.amount2 > 0;   // a realm takes a singular verb, a people a plural one
            if (e.type == EV_INVENTION && e.cell2) who = fig(e.cell2 - 1) + " of " + (e.amount2 > 0 ? pol(uint32_t(e.amount2) - 1) : cul(e.culture));
            const bool single = one || (e.type == EV_INVENTION && e.cell2);
            if (e.type == EV_INVENTION) {
                std::string extra;
                if (e.amount > 0) extra = std::string(": a script of ") + (e.flags & 2 ? "its own, after word of writing elsewhere" : "its own");
                else if (e.flags & 2) extra = ", after word of it from abroad";
                if (e.flags & 1) extra += " (the first anywhere)";
                std::snprintf(b, sizeof b, "%s %s %s%s", who.c_str(), single ? "invents" : "invent", what.c_str(), extra.c_str());
            } else if (e.type == EV_TECH_ADOPTED) {
                std::snprintf(b, sizeof b, "%s %s %s", who.c_str(), single ? "takes up" : "take up", what.c_str());
            } else {
                const char* why = e.flags & 4 ? ": its keepers are gone" : e.flags & 1 ? ": too few people to keep it alive"
                                                                                      : ": it can no longer be practised there";
                std::snprintf(b, sizeof b, "%s %s %s%s", who.c_str(), single ? "loses" : "lose", what.c_str(), why);
            }
            break;
        }
        case EV_SERVES_CONQUEROR: {
            std::string o = org(e.culture2);
            if (!o.empty()) o[0] = char(std::toupper(static_cast<unsigned char>(o[0])));
            std::snprintf(b, sizeof b, "%s now serves %s", o.c_str(), pol(e.culture).c_str());
            break;
        }
        case EV_DROUGHT:
        case EV_WET_ERA:
            std::snprintf(b, sizeof b, "%s around %s: rainfall %+.0f%% across %.0f km, for about %u years",
                          event_type_name(e.type), at.c_str(), (dm::exp(e.amount) - 1) * 100, 2 * e.amount2, e.culture);
            break;
        case EV_VOLCANIC_WINTER:
            std::snprintf(b, sizeof b, "Eruption at %s: the next summers are %.1f C colder", at.c_str(), e.amount);
            break;
        case EV_FAMINE:
            std::snprintf(b, sizeof b, "Famine around %s: %.0f of %s died (up to %.0f%% of a band)", at.c_str(), e.amount, cul(e.culture).c_str(),
                          e.amount2 * 100);
            break;
        case EV_MIGRATION:
            if (e.culture2 == e.culture)
                std::snprintf(b, sizeof b, "%.0f people of %s leave %s for %s", e.amount, cul(e.culture).c_str(), at.c_str(),
                              where(w, e.cell2).c_str());
            else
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
        case EV_TOWN_NAME:
            if (nb) {
                const std::string was = nb->settlement(e.culture2, 0xFFFFFFFFu, when - 1), now = nb->settlement(e.culture2, 0xFFFFFFFFu, when);
                if (was == now)
                    std::snprintf(b, sizeof b, "The people of %s now speak %s, and the name fits their tongue as it is", was.c_str(),
                                  lang(e.culture).c_str());
                else
                    std::snprintf(b, sizeof b, "The people of %s now speak %s, and call it %s", was.c_str(), lang(e.culture).c_str(), now.c_str());
            }
            else
                std::snprintf(b, sizeof b, "Settlement %u's name passes into language %u", e.culture2, e.culture);
            break;
        default: std::snprintf(b, sizeof b, "Event %u", e.type);
    }
    return b;
}

}  // namespace sim8
