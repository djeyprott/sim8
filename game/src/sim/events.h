#pragma once
// The event log: the first, minimal piece of the chronicle (Phase 2 grows it).
//
// Every event can name a cause, another event's index + 1 (0 = none), so a
// famine points at the drought that caused it, and a migration at the famine.
#include <cstdint>
#include <string>
#include <vector>

namespace sim8 {

struct World;
class NameBook;

enum EventType : uint16_t {
    EV_DROUGHT = 1,        // megadrought begins: cell = centre, amount = severity (log rainfall), amount2 = radius km, culture = years
    EV_WET_ERA = 2,        // wet era begins: same fields
    EV_VOLCANIC_WINTER = 3,// eruption: cell = volcano, amount = cooling in C
    EV_FAMINE = 4,         // cell, culture, amount = deaths, amount2 = share of the group that died
    EV_MIGRATION = 5,      // folk migration: cell = from, cell2 = to, culture = parent, culture2 = new culture, amount = people
    EV_ISLAND_SETTLED = 6, // first people on a landmass that started empty: cell, culture, amount = people
    EV_CLIMATE_SHIFT = 7,  // abrupt global shift: amount = change of the glacial dial (- = colder), culture = years
    EV_SEA_LEVEL = 8,      // sea level passes a 10 m step: amount = new level, amount2 = +1 rising / -1 falling
    EV_DOMESTICATION = 9,  // cell, culture, culture2 = species bit, flags 1 = the first anywhere
    EV_FARMING_BEGINS = 10,// a culture's first farmers: cell, culture, culture2 = crop bit
    EV_HERDING_BEGINS = 11,// a culture's first herders: cell, culture, culture2 = animal bit
    EV_SETTLEMENT_FOUNDED = 12,   // cell, culture, culture2 = settlement id, amount = people
    EV_SETTLEMENT_ABANDONED = 13, // cell, culture, culture2 = settlement id, amount = peak people
    EV_CULTURE_SPLIT = 14,    // cell, culture = parent, culture2 = the new culture
    EV_CULTURE_ENDS = 15,     // culture, culture2 = absorbed into (+1, 0 = unknown), amount = peak people
    EV_LANGUAGE_SWITCH = 16,  // culture, culture2 = the language it adopts, cell2 = the one it gives up
    EV_LANGUAGE_DIED = 17,    // culture2 = the language, amount = peak speakers
    // Phase 6. Figures are named in cell / cell2 where noted (figure ids, not cells).
    EV_RAID = 18,             // culture = raiders, culture2 = victims (cultures), cell, amount = dead, amount2 = stores taken, flags 1 = massacre
    EV_FEUD_BEGINS = 19,      // culture, culture2 (cultures), cell = where
    EV_FEUD_ENDS = 20,        // culture, culture2 (cultures), amount = years it ran, flags 1 = made peace
    EV_POLITY_FOUNDED = 21,   // culture = ruling culture, culture2 = polity, cell = capital cell, cell2 = founder (figure),
                              // flags: 0 a chief gathers followers, 1 a war leader against raiders, 2 broke away, 3 rose from a fallen one
    EV_POLITY_LEVEL = 22,     // culture2 = polity, amount = new level, amount2 = old level
    EV_RULER = 23,            // culture2 = polity, cell = new ruler, cell2 = previous ruler + 1, amount = age,
                              // flags: 0 heir by law, 1 chosen by the elders, 2 won a succession fight, 3 seized power, 4 founder
    EV_RULER_DIED = 24,       // culture2 = polity, cell = ruler, amount = age, amount2 = years reigned,
                              // flags: 0 old age or illness, 1 in battle, 2 killed by rivals, 3 killed by rebels
    EV_SUCCESSION_CRISIS = 25,// culture2 = polity, cell = heir, cell2 = rival claimant
    EV_WAR = 26,              // culture = attacker, culture2 = defender (polities), cell = where, amount = dead,
                              // flags: 0 the attack failed, 1 the defender pays tribute, 2 the defender is conquered
    EV_TRIBUTE_ENDS = 27,     // culture = the tributary, culture2 = its overlord (polities)
    EV_BREAKAWAY = 28,        // culture = old polity, culture2 = new polity, cell = leader (figure), cell2 = its capital cell
    EV_REVOLT = 29,           // culture2 = polity, culture = rebel culture, cell = where, amount = dead, flags 1 = succeeded,
                              // 2 = raised a host (cell2 = their realm + 1: a war follows)
    EV_COUP = 30,             // culture2 = polity, culture = organization, cell = new ruler, cell2 = old ruler
    EV_POLITY_ENDS = 31,      // culture2 = polity, culture = conqueror + 1 (0 = none), flags: 0 fell apart, 1 conquered
    EV_MARRIAGE = 32,         // cell, cell2 = the two figures, culture, culture2 = their polities + 1
    EV_ORG_FOUNDED = 33,      // culture2 = organization, culture = polity, cell = founder (figure)
    EV_FISCAL_CRISIS = 34,    // culture2 = polity, amount = warriors who deserted
    // Phase 7: the court. Actions only: each names who did it.
    EV_MONUMENT = 35,         // cell = ruler, culture2 = polity, cell2 = settlement, amount = cost
    EV_REFORM = 36,           // cell = ruler, culture2 = polity
    EV_TAXES = 37,            // cell = ruler, culture2 = polity, flags 1 = lowered
    EV_EXECUTION = 38,        // cell = ruler, cell2 = the executed, culture2 = polity
    EV_DISMISSAL = 39,        // cell = ruler, cell2 = the dismissed, culture2 = polity, culture = organization + 1 (0 = governor)
    EV_LEADER = 40,           // culture2 = organization, cell = new leader, cell2 = previous + 1, flags = OrgRule used
    EV_SCHISM = 41,           // culture = old organization, culture2 = the splinter, cell = its leader
    EV_BANNED = 42,           // culture2 = organization, culture = polity, cell = ruler, flags 1 = went underground
    EV_TRANSFORMED = 43,      // culture2 = organization, amount = new kind, amount2 = old kind
    EV_ORG_DISSOLVED = 44,    // culture2 = organization
    EV_BACKS_CLAIMANT = 45,   // culture2 = organization, cell = claimant, culture = polity
    EV_PROPHET = 46,          // cell = the prophet, culture = their people, cell2 = where
    EV_CIVIL_WAR = 47,        // culture2 = polity, cell = claimant who won, cell2 = who lost, amount = dead, flags 1 = the land split,
                              // 2 = the loser rises in arms (a war for the throne follows)
    EV_SERVES_CONQUEROR = 48, // culture2 = organization, culture = the conquering polity, cell = its leader
    // Phase 8: technology. culture2 = the tech; amount2 = polity + 1 for specialist knowledge (0 = a people's).
    EV_INVENTION = 49,        // culture = the people, cell = where, cell2 = inventor figure + 1 (0 = unnamed),
                              // amount = script + 1 (writing), flags 1 = the first anywhere, 2 = after hearing of it elsewhere
    EV_TECH_ADOPTED = 50,     // culture = the people, cell = where, amount = script + 1 (writing)
    EV_TECH_LOST = 51,        // culture = the people, cell = where, flags 1 = too few people to keep it,
                              // 2 = it can no longer be practised there, 4 = its keepers are gone
    // Phase 9: war. Wars are fought month by month; culture = attacker, culture2 = defender (polities).
    EV_WAR_DECLARED = 52,     // cell = the attacker's commander (figure), flags = aim: 0 conquest, 1 tribute, 2 throne (rebels), 3 subdue rebels,
                              // 4 a raid, 5 a horse people comes to conquer (aim: conquest)
    EV_BATTLE = 53,           // cell = where, cell2 = winning commander + 1, amount = attacker's dead, amount2 = defender's,
                              // flags: 1 the attacker won, 2 a rout, 4 a commander fell, 8 the defender came out to meet them
    EV_SIEGE = 54,            // cell = the besieged capital's cell, cell2 = besieging commander + 1, amount = people
                              // killed or carried off, amount2 = months, flags: 1 taken, 2 stormed, (flags >> 2) & 3 = the
                              // sack: 0 plundered, 1 massacred, 2 enslaved, 3 spared.
                              // Battles and sieges: spare = the town (settlement + 1) they are named after, 0 for none
    EV_PEACE = 55,            // amount = dead in the whole war, amount2 = months it lasted,
                              // flags: 0 the attack failed, 1 the defender pays tribute, 2 conquered, 3 both exhausted
                              // risings (culture = rebels, culture2 = realm): 4 crushed, 5 the throne taken
                              // (cell = the rebels' leader), 6 the rebels win their freedom; 7 raiders go home with plunder
    EV_PILLAGE = 56,          // raiders ravage a district: culture = raiders (polity), culture2 = victims (polity), cell,
                              // amount = killed, amount2 = carried off as slaves, spare = nearest town + 1
    EV_TRIBUTE_DEMAND = 57,   // culture = a confederation (polity), culture2 = the realm asked, flags 1 = it pays
    EV_REFUGEES = 58,         // people flee war: culture = their people, culture2 = the realm they fled in (polity, or
                              // UINT32_MAX), cell = from, cell2 = to, amount = people
    EV_PESTILENCE = 59,       // sickness in a besieged town: culture2 = its realm, culture = the besiegers (polities), cell,
                              // amount = dead this month, amount2 = months of siege
    EV_HORDE_MOVES = 60,      // a confederation strikes camp and moves: culture2 = it (polity), culture = its people,
                              // cell = old camp, cell2 = new camp, amount = people who went with it
    EV_TRADE_POST = 61,       // a merchant house opens (flags 0) or loses (flags 1: the town died, 2: war) a trading post:
                              // culture2 = the house (organization), cell = the post (settlement), cell2 = its home (settlement)
    EV_CONFISCATION = 62,     // a ruler seizes a merchant house's wealth: culture = the realm (polity), culture2 = the house,
                              // cell = the ruler (figure), amount = what was taken
    EV_TRADE_CUT = 63,        // a war cuts the trade between two realms: culture, culture2 = the sides (polities),
                              // amount = the trade it stops (value a year, from the year before)
    EV_GOOD_ARRIVES = 64,     // a good reaches a region for the first time: culture = the good (Good), cell = the market
                              // (settlement) where it is first held
    EV_GRAIN_RELIEF = 65,     // grain bought at a market feeds the hungry in a bad year: cell = the market (settlement),
                              // amount = person-years of food
    EV_CHIEF_MARKET = 66,     // a town becomes its region's chief market: cell = it (settlement), cell2 = the old one + 1,
                              // amount = trade through it (value a year)
    EV_DEBT_BONDAGE = 67,     // famine-struck farmers sell themselves into slavery: culture2 = the realm (polity), cell = where
                              // most did, amount = people
    EV_SLAVE_REVOLT = 68,     // the enslaved rise: culture2 = the realm (polity), culture = the rebels' people, cell = where,
                              // amount = dead, amount2 = rebels; flags 0 crushed, 1 they break out (cell2 = where they flee
                              // + 1), 2 they take a town and found a realm (cell2 = it + 1, polity)
    EV_SLAVES_FLEE = 69,      // the enslaved slip away to free land this year: culture2 = the realm (polity), cell = from
                              // (where most fled), cell2 = to, amount = people
    EV_ABOLITION = 70,        // a ruler abolishes slavery: culture2 = the realm (polity), cell = the ruler (figure),
                              // amount = people freed
    EV_SLAVERY_RESTORED = 71, // a ruler makes slavery lawful again: culture2 = the realm (polity), cell = the ruler (figure)
    EV_MERC_HIRED = 72,       // a realm hires a mercenary company: culture2 = the company (organization), culture = the realm
                              // (polity), cell2 = its enemy + 1 (polity), amount = men, amount2 = pay a year
    EV_MERC_TURNS = 73,       // an unpaid company turns on its paymaster: culture2 = the company (organization), culture =
                              // the realm (polity), cell = where, amount = men; flags 0 deserts and plunders (amount2 =
                              // plunder), 1 goes over to the enemy (cell2 = it + 1, polity), 2 seizes a town and rules
                              // (cell2 = the new realm + 1, polity)
    EV_MERC_RAVAGES = 74,     // an idle, unpaid company lives off the land: culture2 = the company (organization),
                              // culture = whose land (polity), cell = where, amount = dead, amount2 = taken
    EV_TRIBE_LEAVES = 75,     // a tribe breaks away from its confederation: culture2 = the confederation (polity), culture = the
                              // tribe (organization), cell = its home, amount = people
    EV_TRIBE_JOINS = 76,      // a tribe on its own joins a confederation: culture2 = it (polity), culture = the tribe
                              // (organization), cell = its home, amount = people
    EV_HORDE_SPLITS = 77,     // at a leader's death, tribes will not follow his heir: culture2 = the confederation (polity),
                              // amount = people who leave, amount2 = tribes; flags 1 = the confederation falls apart
    EV_FIEF_HEREDITARY = 78,  // a province granted for service passes to the holder's son a second time: now his house holds
                              // it by right of birth: culture2 = the realm (polity), cell = the new holder (figure), cell2 =
                              // its seat (settlement), culture = the house (organization)
    EV_LANDS_GRANTED = 79,    // short of silver at war, a ruler pays warriors with provinces: culture2 = the realm (polity), cell
                              // = the ruler (figure), amount = provinces granted
    EV_FIEF_REVOKED = 80,     // a strong ruler takes a province back from its holder: culture2 = the realm (polity), cell = the
                              // ruler (figure), cell2 = its seat (settlement), cell... flags 1 = the holder rises against it
    EV_CLIENT_ANNEXED = 81,   // an overlord takes a client kingdom at a weak succession: culture2 = the overlord (polity),
                              // culture = the client (polity), amount = people
    EV_CASTLE_BUILT = 82,     // a holder raises a castle at his seat: culture2 = the realm (polity), cell = the builder (figure),
                              // cell2 = the seat (settlement), amount = 1 timber, 2 stone, culture = his house + 1
    EV_CASTLE_RAZED = 83,     // a strong ruler pulls down a holder's castle: culture2 = the realm (polity), cell = the ruler (figure),
                              // cell2 = the seat (settlement), flags 1 = the holder rises rather than allow it
    EV_PRIVATE_WAR = 84,      // two holders of one realm go to war with each other: culture2 = the realm (polity), cell = who began
                              // it, cell2 = who was attacked (figures), culture = the private war, amount = seat of the first,
                              // amount2 = seat of the second (settlements)
    EV_PRIVATE_WAR_ENDS = 85, // culture2 = the realm, culture = the private war, cell, cell2 = the lords of the first and second
                              // side (figures), amount = dead, amount2 = years, flags & 7 = PrivateWarResult, 8 = the second side
                              // won, 16 / 32 = the first / second side's lord fell in it; spare = cells taken
    EV_FEUDAL_CUSTOM = 86,    // flags 0: by custom, grants now pass from father to son in a realm; 1: its crown takes the custom
                              // back. culture2 = the realm (polity), cell = the ruler (figure)
    EV_KNIGHTS_ENFEOFFED = 87,// the lords of a realm parcel out their land to knights this year: culture2 = the realm, amount = fees
    EV_SERFDOM = 88,          // flags 0: most of a realm's farmers are now bound to the soil (40%); 1: few still are (under 15%).
                              // culture2 = the realm (polity), cell = its ruler (figure), amount = serfs, amount2 = their share
    EV_PEASANT_REVOLT = 89,   // serfs rise: culture2 = the realm, cell = where (cell), amount = dead, amount2 = rebels, flags 1 =
                              // they win charters that loosen their bonds, cell2 = their lord + 1 if they killed him (figure)
    EV_SERFS_FREED = 90,      // flags 0: a ruler frees the serfs of his realm; 1: a ruler lets the lords bind them again.
                              // culture2 = the realm (polity), cell = the ruler (figure), amount = serfs freed
    EV_SERFS_FLEE = 91,       // serfs run from their lords to a town or beyond the border: culture2 = the realm, cell = from,
                              // cell2 = to (cells), amount = people
    EV_SLAVES_SETTLED = 92,   // lords settle their slaves on plots as serfs: culture2 = the realm, amount = people
    EV_DISEASE_EMERGES = 93,  // a new disease: culture = the disease, cell = where, culture2 = the realm (polity; 0xFFFFFFFF none),
                              // flags 1 = a plague, spare = its name (disease_names.h), amount = how deadly
    EV_EPIDEMIC = 94,         // a wave of a disease begins: culture = the disease, cell = where it killed most, culture2 = that
                              // cell's realm (or 0xFFFFFFFF), spare = its name, flags 1 = a plague
    EV_EPIDEMIC_ENDS = 95,    // the wave dies down: culture = the disease, amount = its dead, amount2 = years, spare, flags
    EV_PLAGUE_TOLL = 96,       // a realm loses a good share of its people to it this year: culture2 = the realm, culture = the
                              // disease, amount = dead, amount2 = their share, spare, flags
    EV_FAITH_FOUNDED = 97,    // a prophet founds a faith: culture = the faith (religion), cell = the prophet (figure), cell2 =
                              // where (cell), culture2 = the realm (polity), amount = followers at first
    EV_RULER_CONVERTS = 98,   // a ruler takes up a faith: culture2 = the realm, cell = the ruler (figure), culture = the faith,
                              // amount = its share of the realm's people then, cell2 = the faith he left
    EV_FAITH_SPREADS = 99,    // a founded faith wins its first thousand among a people: culture = the faith, culture2 = the people
                              // (culture), cell = where (cell)
    EV_FAITH_DIES = 100,      // its last followers turn away: culture = the faith, amount = most it ever had
    EV_SLAVE_TRADE = 101,     // a realm buys slaves along the roads of trade this year: culture2 = the buyer (polity), culture =
                              // the realm most came from (0xFFFFFFFF: lands of no realm), amount = bought, amount2 = died on the way
    EV_CAPTIVE_RAID = 102,    // a realm raids a neighbour for slaves: culture = the raider, culture2 = the raided (polities),
                              // amount = how short of slaves it is (0..1), flags 1 = they are of another faith
    EV_ABOLITIONISTS = 103,   // flags 0: an abolition society forms (culture2 = the realm, cell = its founder (figure), culture =
                              // the faith behind it (religion; 0xFFFFFFFF none), amount = slaves held); flags 1: the masters have it
                              // banned (cell = the ruler)
    EV_FAITH_POLICY = 104,    // a ruler changes how his realm treats those of other faiths: culture2 = the realm, cell = the
                              // ruler (figure), flags = FaithPolicy, amount = their share of his people, culture = his faith
    EV_PERSECUTION = 105,     // flags 0: a massacre of those of another faith; 1: they are driven out. culture2 = the realm, cell =
                              // where (cell), culture = their faith (religion), amount = dead or driven out, cell2 = to (cell, flags 1)
    EV_HOLY_WAR = 106,        // a ruler makes war for his faith: culture = the attacker, culture2 = the attacked (polities), cell =
                              // his faith (religion), flags 1 = to take its holy city, cell2 = the holy city (cell)
    EV_CHURCH_LANDS = 107,    // flags 0: the temples come to hold a fifth of a realm's land; 1: a ruler seizes their lands.
                              // culture2 = the realm, cell = the ruler (figure), culture = the faith, amount = share, amount2 = seized
    EV_FAITH_SCHISM = 108,          // a realm's church breaks with the rest of its faith: culture = the new church (religion), cell =
                              // the faith it left (religion), culture2 = the realm (polity), amount = followers who go with it
    EV_DEBT_REMISSION = 109,  // a ruler cancels debts and frees his own people sold into slavery for them (Babylonian
                              // andurārum and mīšarum edicts, the Hebrew jubilee): culture2 = the realm (polity), cell = the ruler
                              // (figure), amount = freed
    EV_TRUCE_BROKEN = 110,    // a ruler breaks a sworn peace and marches: culture = the oath-breaker (polity), culture2 = the
                              // other, cell = its ruler (figure), amount = years the peace still had to run
    EV_SUBMITS = 111,         // a king bows to a far stronger neighbour without a fight, as its client: culture = the client
                              // (polity), culture2 = the overlord, cell = the client's ruler (figure)
    EV_CEDES = 112,           // a beaten king gives up provinces to the victor at the peace (Carthage's Sicily and Spain,
                              // the Seleucids' Asia Minor at Apamea): culture = the realm that cedes (polity), culture2 = the
                              // victor, cell = the nearest seat (cell), amount = provinces, amount2 = their land (km2)
    EV_FAMINE_RELIEF = 113,   // the crown ships grain to a starving district: culture = the realm (polity), culture2 = the
                              // hungry people (culture), cell = the district (cell), amount = grain that arrives
                              // (person-years), amount2 = what it cost the treasury (soldier-years)
    EV_TYPE_COUNT = 114,
};

// 40 bytes, no padding (hashed and saved as raw bytes).
struct Event {
    int32_t year = 0;
    uint16_t type = 0;
    uint16_t flags = 0;
    uint32_t cell = 0, cell2 = 0;
    uint32_t culture = 0, culture2 = 0;
    float amount = 0, amount2 = 0;
    uint32_t cause = 0;     // index + 1 of the main cause, 0 = none
    uint32_t more = 0;      // further causes: (offset << 4) | count in the cause pool (count <= 15)
    uint16_t day = 0;       // day of the year (0..364)
    uint16_t spare = 0;
};

// A weighted link to a causing event (index + 1), kept in the simulation's cause pool.
struct CauseLink {
    uint32_t event = 0;
    float weight = 0;
};
static_assert(sizeof(Event) == 44, "Event must stay 44 bytes with no padding");

const char* event_type_name(uint16_t type);
// One line of plain description; with a NameBook, cultures, languages and settlements are named.
std::string describe_event(const Event& e, const World& world, const NameBook* names = nullptr);
// Name of a domesticated species (what it becomes), from the world's species list.
const char* species_name(const World& world, uint32_t bit);

}  // namespace sim8
