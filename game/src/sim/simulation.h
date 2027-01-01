#pragma once
// The simulation: state, systems and the monthly tick.
//
// Rules every system follows (see "Performance budget" in the design doc):
//  - randomness only from Rng(seed, system id, entity, tick or year)
//  - parallel work only through JobSystem::parallel_for with a fixed chunk size,
//    writing per-element results or per-chunk Intents applied serially in order
//  - so the same seed gives the same history on any number of threads.
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "core/hash.h"
#include "core/jobs.h"
#include "core/rng.h"
#include "core/scheduler.h"
#include "sim/climate.h"
#include "sim/events.h"
#include "sim/farming.h"
#include "sim/language.h"
#include "sim/polity.h"
#include "sim/tech.h"
#include "world/world.h"

namespace sim8 {

constexpr int64_t kStartYear = -9999;   // 10,000 BCE
constexpr uint32_t kSaveVersion = 36;
// Slavery (design doc: "Slavery"; slavery.cpp).
constexpr float kSlaveDeaths = 0.004f;      // extra deaths a year among the enslaved (hard labour)
// What an enslaved worker yields his masters beyond a free farmer's dues, and what a serf's labour on the demesne yields
// his lord: person-years of food a year in the core (both guesses, set when the crown took 0.03 of a harvest: twice and
// 0.6 times that; they stay where they were when the crown's rate rose to Rome's, being surplus wrung out on top).
constexpr float kSlaveYield = 0.06f;
constexpr float kSerfYield = 0.018f;
constexpr float kManumission = 0.003f;      // share of the enslaved freed each year by custom (more where masters are kind)
constexpr float kConquestSlaves = 0.04f;    // share of a conquered realm's people its conqueror carries off (3x at its capital)
constexpr uint8_t kBondCaptive = 1;         // Groups::bond: slaves by capture, purchase or birth
constexpr uint8_t kBondDebt = 2;            // ...sold (or born) into slavery for debt: a king's edict can free them
constexpr float kDebtBondage = 0.01f;       // share of a hungry farming group (no stores left) that sells itself into bondage
constexpr float kDebtCreep = 0.0008f;       // ...and each year of farmers crowded on their land in a kingdom or state, in debt
                                            // to temples, lords and lenders (at full crowding)

struct ClimateParams {
    // How strongly the global climate is pulled toward Earth's real path after 10,000 BCE:
    // 1 = Earth-like (same broad course, different timing), 0 = free (it may warm, stall,
    // or slide back into an ice age). Also widens the regional noise as it drops.
    double earth_likeness = 0.5;
    double glacial_response_years = 60;     // how fast the glacial dial follows its target
    double monsoon_response_years = 200;
    double random_glacial_memory = 2500, random_glacial_mean = 0.0, random_glacial_sigma = 0.15;   // departure from Earth's path
    double random_monsoon_memory = 1500, random_monsoon_mean = 0.4, random_monsoon_sigma = 0.45;
    double shift_rate = 1.0 / 2500;         // abrupt shifts (Younger-Dryas-like) per year, Earth-like end
    double ice_melt_years = 2500;           // ice sheets melt fast...
    double ice_growth_years = 5000;         // ...and grow slowly
    // Slow regional drift (design doc: "Variance design"): an AR(1) anomaly per
    // region with a ~150-year memory, clamped to +-2 C and +-20% rainfall.
    double memory_years = 150.0;
    double temp_sigma = 0.6;      // C, long-run standard deviation
    double precip_sigma = 0.08;   // in log space (~8%)
    double temp_limit = 2.0;
    double precip_limit = 0.20;
    // Year-to-year weather, per region.
    double weather_temp_sigma = 0.35;
    double weather_precip_sigma = 0.10;
    // Megadroughts and wet eras: chance per year that one starts somewhere.
    double drought_rate = 0.12;
    // Volcanic winters: chance per year of a climate-relevant eruption.
    double volcano_rate = 0.03;
    // Linked oscillations: pairs of distant regions with opposite rainfall anomalies.
    int oscillator_pairs = 16;
    double oscillator_memory_years = 6.0;
    double oscillator_sigma = 0.10;
    // Hard caps on the sum of all layers.
    double total_temp_limit = 3.0;
    double total_precip_limit = 0.45;
    double strength = 1.0;        // 0 = "Earth as it was": the real sequence replayed, no noise of any kind
};

// Raids, polities and figures (design doc: "Polities", "Figures", "Conflict").
struct PolityParams {
    double raid_rate = 0.0015;        // per neighbouring pair of peoples per year, before modifiers
    double feud_threshold = 8.0;      // grudge at which a feud begins (it ends below a quarter of this)
    double grudge_decay = 0.9;        // per year
    double formation_rate = 0.006;    // per settlement per decade, at full conditions
    double chiefdom_density = 0.6;    // people per km2 around a settlement before a chiefdom can form there
    double chiefdom_town = 900;       // ...and people in the settlement itself
    // What the crown takes: person-years of food per farmer or herder a year, in its core (provinces 0.6 of it, land
    // held loosely 0.3). Rome's provincial tribute was nominally a seventh to a fifth of farm output (Scheidel, "State
    // revenue and expenditure in the Han and Roman empires", 2012), the core's rate here; over a whole realm that comes to
    // about what Rome took: some 1-1.3 billion sesterces a year from 70 million people, 14-19 a head, against a bare
    // subsistence of about 165 a head (Hopkins), 9-11% of a person's living. Han land and poll taxes together took about
    // 10% of a farming household's yield (Lewis, in Alfani, Bolla and Scheidel). (The Han land tax alone was a thirtieth.)
    double income_rate = 0.15;
    // The treasury counts in soldier-years: what keeps one soldier a year, in person-years of food. A legionary was paid
    // 900 sesterces a year (Augustus to Domitian), 5.45 times that subsistence; auxiliaries most likely 5/6 of it, and they
    // were three-fifths of the regular forces: on average 0.4 + 0.6 x 5/6 = 0.9 of a legionary's pay, 4.9 person-years.
    double soldier_pay = 4.9;
    // What a war costs a year, in years of the realm's income, with its whole field army out (85% of its army), on top of
    // the standing army's pay; less in proportion with fewer men. Athens in 431 BCE had about 1,000 talents of income;
    // its fleet at sea cost some 1,600 talents a year (a talent a trireme a month, 200 ships for eight months) and its
    // land army some 420 (Kagan, The Archidamian War; Thuc. 2.13), and its 6,000-talent reserve fell below 1,000 by
    // 428. One city's first year at full stretch: a realm that fights nearer home or with fewer men pays less.
    double war_cost = 2.0;
    double captains_cut = 0.05;       // what a warrior band's officers draw on top of their men's pay, per man
    double retinue_share = 0.5;       // of a house's income, what it spends on armed retainers
    double temple_guard = 0.01;       // ...a priesthood's on temple guards
    double sect_guard = 0.05;
    double caravan_guard = 0.02;      // ...a merchant house's on its caravans' guards
    double alms = 0.02;               // what a believer freely gives a sect, or priests who levy no tithe, a year (as devout)
    double skim = 0.2;                // the most a greedy governor's household skims of what his province sends the crown
    double tribute_share = 0.3;       // of a tributary's income
    // Per neighbouring pair per year, before modifiers (a war is a campaign). Checked against China's Spring and
    // Autumn period (770-476 BCE), a system of many rival states: some 540 interstate wars (Tanner) among about 55
    // states on average (148 named, 128 of them absorbed by the four largest by the end) is about 0.067 wars a state a
    // year, in either role, and a median life near 100 years. The model's kingdoms fight 0.069 wars of conquest or
    // tribute a year and last a median of about 77 years (seed 7 to 1 CE, Jan 2027). Hsu's larger count (1,211 wars)
    // would double the historical rate.
    double war_rate = 0.01;
    int truce_years = 10;            // a war that ends with neither side beaten swears a peace of this many years...
    int truce_more = 20;             // ...and up to this many more
    double truce_keep = 0.15;        // the chance of war between them while it holds, against the usual
    double truce_keep_bold = 0.5;    // ...under a bold or ambitious ruler
    double truce_shame = 0.05;       // what breaking it costs the oath-breaker in standing
    double submit_ratio = 3.0;       // a king may bow without a fight to a neighbour with this many times his warriors
    double submit_chance = 0.4;      // ...at most this likely (less for a bold king, more the more outmatched)
    double client_base = 0.3;        // a conqueror keeps the beaten king as a client (before distance, foreignness, ambition)
    // ...at least this likely for a conqueror without the tiers of a state to govern what it takes: kings ruled beaten
    // kings as vassals (the Hittites' treaties, the Amarna letters' Levant, early Assyria); provinces under governors
    // came with states (Assyria's from Tiglath-Pileser III, 745 BCE). A guess. With client_base alone, kingdoms lasted
    // a median of 20 years (55 of 200,000 people or more), nearly all ended by one lost war.
    double client_kingdom = 0.8;
    double breakaway_rate = 0.004;    // per governor per year, before modifiers
    double swallow_ratio = 2.0;       // a war of conquest that takes the capital swallows a realm this many times smaller
    double state_reach = 1.3;         // how far a state's rule carries from its capital (a kingdom's 0.8, a chiefdom's 0.45)
    double coup_rate = 0.02;          // per organization per year, before modifiers
    double kingdom_tradition = 250;   // years of rule at the capital before a kingdom can form
    double state_tradition = 1000;    // ... and a state, where its scribes write (kingdoms add two a year, chiefdoms one)
    double state_tradition_unlettered = 2000;   // ... and a state without writing
    double seat_rule = 0.35;          // how strongly a province's seat rules the land around it (polity.cpp: territory)
    double seat_rule_admin = 0.2;     // ...and more, up to this, as the realm's officials can run its governors
    double garrison_rule = 0.3;       // a town held but not yet a province
    // ...all of it halved this many days' march from the capital (along the realm's own ways: territory_year): an army
    // can march out, put a rising down and be home again within one campaigning season, about April to October
    // (campaigning() in war.cpp: some 210 days, half of it each way). Beyond that the crown cannot answer in a year.
    double campaign_days = 105;
    double march_km = 22;             // a day's march of a whole army with its baggage (Engels 1978: 20-24 km)
    // Grain for the capital (economy_year): a state buys and ships grain to its capital's people, enough for them to eat
    // and to grow as farmers do on a good harvest (1.25 of their need), and pays for it from the treasury, at what the
    // grain cost where it was raised plus the haul. The haul costs, as shares of the grain's worth per km: by land 0.0037
    // (Duncan-Jones, The Economy of the Roman Empire, p. 368: carting wheat 100 Roman miles cost 55% of its value); by
    // river and sea in proportion to Diocletian's Price Edict (Scheidel 2013, ORBIS: per kg of wheat and km 0.035
    // denarii by wagon, 0.0034 downriver, 0.0068 upriver, 0.00067 by sea).
    double haul_land = 0.0037;
    double haul_down = 0.0034 / 0.035;   // ...downriver, as a share of the land rate
    double haul_up = 0.0068 / 0.035;
    double haul_sea = 0.00067 / 0.035;
    double annona_share = 0.25;       // at most this share of the crown's income (a guess)
    double road_build = 0.02;         // a year's work on the road from capital to a province seat, at full strength (polity.cpp: roads)
    double road_decay = 0.003;        // what an unkept road loses a year (a half-life of about 230 years)
    double road_unpaved = 0.5;        // the best road without paved roads (beaten and graded tracks, posts)
    double road_speed = 0.6;          // how much of the cost of the way a full road takes off
    double kingdom_roads = 0.5;       // a kingdom builds roads this much as fast as a state
    double sea_lane_skill = 0.9;      // the seafaring a realm needs to carry its rule over the sea (sailing gives 1)
    double sea_lane_hop = 0.5;        // the cost of a sea cell at seafaring 1 (land costs 1 or more)
    double sea_lane_landing = 1.0;    // ... and of putting in at the far shore
    int sea_lane_cells = 12;          // the most sea cells a lane crosses
    double kingdom_seat_rule = 0.6;   // ...and a kingdom's towns (without a state's officials) this much as strongly
    double axial_pop = 400000;        // people a literate state needs before a prophet can found a new faith there
    double axial_tradition = 3500;    // ...and tradition of rule at its capital (about 1,750 years as a kingdom or state)
    int axial_level = 3;              // ...and its level (a state)
    bool axial_literate = true;       // ...and writing
    double tradition_decay = 0.9995;  // per year where no one rules firmly (half-life ~1,400 years)
    double confederation_rate = 0.0006;   // per herders' frontier cell per year, at full conditions
    double raid_war_rate = 0.25;          // a confederation's raid on a settled neighbour, per year, before modifiers
};

struct PopulationParams {
    // Forager densities in people per km^2 of ice-free land (design doc: "Livelihoods").
    double terrestrial_density = 0.05;   // at very high plant productivity
    double coastal_density = 0.15;       // added on fully coastal cells
    double river_density = 0.10;         // added along the largest rivers
    double harvest_sigma = 0.15;         // year-to-year luck of each group's harvest (log)
    double max_growth = 0.012;           // per year, when food is plentiful
    double famine_deaths = 0.35;         // deaths per person-year of food missing
    double store_years = 0.10;           // foragers keep about a month of food
    double mobility = 0.04;              // share of a group that can drift per year
    double sea_hop_cost = 30.0;           // crossing one sea cell (coastal foragers only)
    double migration_stress = 0.35;       // stress above which folk migrations can happen
    double migration_chance = 0.06;      // per year at maximum stress
    double folk_culture_min = 300;       // migrants needed to found a new people (fewer, or among kin: same people)
    double start_fill = 0.6;             // share of capacity filled at 10,000 BCE
    // Farming and herding (design doc: "Livelihoods", "Domestication and the spread of farming")
    double farm_max_growth = 0.010;      // settled farmers have children closer together, but disease holds them back
    // Fields improve with generations of work (Boserup's intensification): cleared of stumps and stones, manured,
    // fallow shortened, ditched and canalled. New fields yield a fraction of what long-worked land does; farmers
    // pressing on their land improve it slowly, faster where a kingdom or state musters labour for canals and
    // dykes; abandoned fields go back to bush over centuries.
    double field_start = 0.22;           // yield of new fields, relative to long-worked land
    double field_full = 1.6;             // ...and of the best-worked land
    // Per year, at full pressure (times field_seed + level). Pressure drives it (Boserup 1965, 1981: forest fallow
    // below about 4 people per km^2, bush fallow above, short fallow where dense), a market to sell to helps
    // (Binswanger and Ruthenberg's opportunity), and rulers do not: there is no evidence they sped peasants' fallow up.
    // 1.5e-3 takes new clearings to long-worked yield in about 2,500 years of full pressure: farming reached Britain
    // about 4000 BCE, and its permanent field systems (Dartmoor's reaves, the "Celtic fields") about 1700-1500 BCE.
    // (It was 7.5e-4 times 2 under a chief, 4 under a kingdom and 8 under a state, unsourced: 310 years under a state,
    // so that states, once they arose, filled the lands they ruled three to four times over.)
    double field_rate = 1.5e-3;
    double field_seed = 0.03;            // how readily improvement starts on new fields
    double field_decay = 0.003;          // per year, of land no one farms
    // Clearing (design doc: "Clearing"): how much of a cell's farmable land is cleared and tilled. The first farmers
    // tilled the best patches by their villages (the Rhineland's Bandkeramik, the 51st century BCE: about 0.6 people per
    // km^2, on the loess), and cleared outward for millennia (Iron Age 1.8, Roman 14.4 over the region, 57 on settled
    // land, with nearly 90% of suitable land in use: Zimmermann, Hilpert and Wendt 2009). Rain-fed harvests scale with
    // the cleared share against clear_start (so early farming is as before; cleared land feeds 1/clear_start as much).
    double clear_start = 0.15;
    double clear_rate = 1.2e-4;          // per year at full pressure, of what is left, with stone axes in woodland:
                                         // about half cleared in 4,400 years (the Rhineland from the LBK to the Iron Age)
    double clear_open = 4.0;             // as much faster where there are no trees to fell (calibrated, a guess)
    double clear_iron = 4.0;             // as much faster with iron axes (calibrated, a guess)
    double clear_decay = 0.002;          // per year, the woods taking back land no one farms (toward clear_start)
    // How far beyond the best-worked land iron lets farmers go (axes for the woods and heavy soils, ploughshares,
    // spades for drains and terraces, manuring and rotation), at full skill: fields to 1 + this. By how often the land
    // is cropped (Boserup's R, 100 x years cropped / years in the cycle): new clearings are forest fallow (R 5-10), the
    // best of the bronze age short fallow (crop two years, rest two, R 50: 0.22 to 1.6 is the same step, 7 times), and
    // iron's best annual cropping with rotation (R 100, the Han's and Rome's best land): twice 1.6, 3.2, field level
    // 2.16. (It was 2.0, unsourced, 2.7 times the bronze-age best: a run with iron by 1000 BCE held two to three times
    // the people of one without.) Two crops a year come only to paddies (FarmParams::paddy_extra).
    double field_iron = 1.16;
    double herd_max_growth = 0.008;
    double farm_store_years = 0.5;       // granaries
    double herd_store_years = 0.25;      // herds are food on the hoof
    double farm_mobility = 0.15;         // relative to foragers
    double herd_mobility = 1.5;
    double learn_chance = 0.01;          // per year, picking up a crop or animal from a group in the same cell
    double farmer_learn_factor = 0.3;   // ... for people who already farm or herd
    double neighbour_learn_chance = 0.001;   // per year, from anyone in the cell or next door who has it
    double forget_chance = 0.02;         // per year, losing the crops and animals that cannot be raised where one lives
    double absorb_rate = 0.05;           // per year, foragers marrying into the farmers who outnumber them
    double domestication_pace = 0.4;     // multiplies every species' progress (calibration)
    double adapt_degrees = 10;           // a newly tamed species suits this far in latitude from its home...
    double adapt_years_per_degree = 250; // ...and is bred a degree further every so many years
    double settled_density = 0.10;       // wild food per km^2 at which foragers can stay put (for domestication)
    double settlement_size = 1000;       // a village this big becomes a named settlement
    double settlement_primacy = 0.5;
    double culture_split_distance = 0.9; // trait distance at which part of a culture becomes its own
    double culture_split_reach_km = 450; // how far a people can spread from its centre before its far edge drifts apart
    double culture_split_reach_rate = 0.15;   // per 5 years, per reach beyond that
    double dialect_level_chance = 0.03;  // per 5 years: a group outnumbered among its own people takes up their tongue     // how much the largest village stands out (raised by later phases)
    // Per 5 years: a free group in a kingdom or state takes up its rulers' tongue (language shift under rule), times
    // min(1, the rulers' speakers in the realm / this tongue's speakers in the realm): a thin conquering elite imposes
    // little (Normans in England, Manchus in China), a ruling people as numerous as its subjects imposes it fully. 0.02
    // is about 0.4% a year, half of a people in some 170 years: a guess against Gaul (conquered 50 BCE, Gaulish gone by
    // about the 6th century CE) and Egypt (conquered 641, mostly Arabic-speaking 400-650 years later), Sumerian under
    // Akkad's successors (dead as a spoken tongue some five centuries on).
    double ruler_tongue_chance = 0.02;
    double settlement_lost = 400;        // and is abandoned below this
};

struct Drought {            // a megadrought or wet era in progress
    uint32_t cell = 0;
    float radius_km = 0, severity = 0;   // severity in log rainfall; negative = dry
    int32_t start = 0, length = 0;
    uint32_t event = 0;                  // index + 1 in the event log
};
struct Eruption {           // a volcanic winter in progress
    uint32_t cell = 0;
    float cooling = 0;                   // C in the first year
    int32_t year = 0;
    uint32_t event = 0;
};
struct Oscillator {
    int32_t region_a = 0, region_b = 0;
    float value = 0;
    uint32_t pad = 0;
};

struct BorderChange {       // 16 bytes: a cell changing hands on its day (saved raw)
    uint32_t cell = 0, owner = 0;
    float control = 0;
    uint16_t day = 0, pad = 0;
};
static_assert(sizeof(BorderChange) == 16, "BorderChange must stay 16 bytes with no padding");

// A realm's figures are decided on 1 January but shown as the year goes: a shock (a defeat, a coup, a famine, a
// monument) on its event's day, the rest (income and upkeep, slow drift) on the first of each month, and the
// population and land as its borders move. By 31 December each realm stands exactly where it was decided.
enum RealmField : int { RF_TREASURY, RF_ARMY, RF_LEGITIMACY, RF_ELITES, RF_ADMIN, RF_TAX, RF_REACH, RF_LEVEL, RF_POP,
                        RF_AREA, RF_CELLS, kRealmFields };
struct RealmPlan {          // 92 bytes: a realm's figures at the start of the year and where they end it (saved raw)
    uint32_t polity = 0;
    float start[kRealmFields] = {}, target[kRealmFields] = {};
};
static_assert(sizeof(RealmPlan) == 92, "RealmPlan must stay 92 bytes with no padding");
struct RealmShift {         // 12 bytes: a dated shock to one figure (saved raw)
    uint32_t polity = 0;
    float amount = 0;
    uint16_t day = 0;
    uint8_t field = 0, pad = 0;
};
static_assert(sizeof(RealmShift) == 12, "RealmShift must stay 12 bytes with no padding");

// Phase 9: a war between two polities, fought month by month while it lasts (design doc: Conflict). Each side has
// one army in the field (the attacker's marches on the defender's capital; the defender's holds it or comes out to
// fight). On 1 January the war system plays out the coming year's months; their battles, sieges and peace are dated
// and shown on their days, like everything else the yearly systems decide.
// WA_THRONE: rebels (side 0) march on their own realm's capital to take the throne;
// WA_SUBDUE: a realm (side 0) marches to bring rebels or a breakaway (side 1) back under its rule.
// WA_RAID: a confederation's riders (or warriors) plunder a settled realm's land and go home.
enum WarAim : uint8_t { WA_CONQUEST, WA_TRIBUTE, WA_THRONE, WA_SUBDUE, WA_RAID };
enum WarResult : uint8_t { WR_ONGOING, WR_FAILED, WR_TRIBUTE, WR_CONQUERED, WR_EXHAUSTED, WR_GONE,
                           WR_CRUSHED,       // a rising put down: the rebels' land goes back
                           WR_USURPED,       // the rebels' leader takes the throne
                           WR_INDEPENDENT,   // the rebels keep their land as a realm of their own
                           WR_RAIDED,        // raiders go home with their plunder
                           WR_CLIENT };      // the conquered king keeps his throne as the conqueror's client
struct War {                // 76 bytes (saved raw); side 0 attacks, side 1 defends
    uint32_t side[2] = {};          // polities
    uint32_t commander[2] = {};     // figures + 1
    uint32_t cell[2] = {};          // where each army stands
    float men[2] = {}, morale[2] = {1, 1}, exhaustion[2] = {};
    uint32_t declared = 0;          // event + 1
    int32_t began = 0, ended = kAlive;   // years
    float score = 0;                // -1..1: + the attacker is winning
    float dead = 0;
    uint16_t months = 0, battles = 0;
    uint8_t aim = WA_CONQUEST, result = WR_ONGOING, siege = 0;   // siege: months at the capital's walls
    uint8_t flags = 0;              // WF_*
};
enum WarFlag : uint8_t { WF_CAPITAL_TAKEN = 1, WF_TRADE_CUT = 2 };
// A mercenary company (mercenaries.cpp): its organization carries its name, captain and chest (wealth); this, its men
// and its contract. Saved raw.
struct Company {            // 40 bytes
    uint32_t org = 0;               // organization
    uint32_t employer = 0;          // polity + 1 paying it now (0: free, looking for work)
    uint32_t war = 0;               // war + 1 it fights in
    uint32_t cell = 0;              // where it stands
    uint32_t contract = 0;          // event + 1: its present hire
    float men = 0;
    float share = 0;                // its part of its side's men in the field (so it shares their losses)
    float pay = 0;                  // a year, as agreed
    uint8_t side = 0, unpaid = 0;   // which side it fights on; months without pay
    uint16_t idle = 0;              // years without work
    float muster = 0;               // the strength it was raised at: between hires it recruits back up to it, as its chest allows
};
static_assert(sizeof(Company) == 40, "Company must stay 40 bytes with no padding");
// A tribe (tribes.cpp): kin of herders under a chief, inside a confederation or on their own. Its organization
// carries its name and its line of chiefs; this, where it belongs and how it stands. Saved raw.
struct Tribe {              // 24 bytes
    uint32_t org = 0;               // organization
    uint32_t polity = 0;            // confederation + 1 it follows (0: on its own)
    uint32_t home = 0;              // the cell where most of its people are
    float loyalty = 0.5f;           // to its confederation's leader (0-1)
    float people = 0;               // last counted, with its slaves
    int32_t since = 0;              // year it joined or left its present confederation
};
static_assert(sizeof(Tribe) == 24, "Tribe must stay 24 bytes with no padding");
// A province (provinces.cpp): a town of a kingdom or state other than its capital, and the land nearest it; held by a
// governor the crown appoints, a man granted it for his service, or a family by right of birth. Saved raw.
enum Tenure : uint8_t { TEN_APPOINTED = 0, TEN_SERVICE = 1, TEN_HEREDITARY = 2 };
struct Province {           // 64 bytes
    uint32_t polity = 0;            // realm + 1 (0: no longer a province)
    uint32_t town = 0;              // settlement: its seat
    uint32_t holder = 0;            // figure + 1
    uint32_t house = 0;             // organization + 1: the family that holds it by right of birth
    int32_t founded = 0;            // year it became a province
    int32_t since = 0;              // year its holder's line has held it since
    float revenue = 0;              // last year: what its land paid
    float kept = 0;                 // of which its holder kept
    float levy = 0;                 // men its holder raises for the king (counted as far as he is loyal)
    float loyalty = 0.6f;           // its holder's, to the crown
    uint32_t cells = 0;             // land it covers
    uint8_t tenure = TEN_APPOINTED;
    uint8_t heirs = 0;              // how many times in a row it has passed from father to son
    uint16_t pad = 0;
    // Stage 3 (feudal.cpp): the holder's own purse, the knights his fees raise, and his private war.
    float purse = 0;                // what he has laid by (castles and private wars are paid from it)
    float knights = 0;              // men raised by the knights' fees in his province
    uint32_t war = 0;               // private war + 1 he is fighting (0 none)
    uint16_t fees = 0;              // knights' fees in his province
    uint16_t pad2 = 0;
};
static_assert(sizeof(Province) == 64, "Province must stay 64 bytes with no padding");
// A knight's fee (feudal.cpp): a share of a cell's land (a tenth) granted by a province's holder to a knight, who keeps
// half of what it pays and raises men with it for his lord. A fee taken in a private war serves its new lord while its
// land stays in the old one's province.
struct Fee {                // 24 bytes, saved raw
    uint32_t cell = 0;
    uint32_t province = 0;          // province + 1 the knight serves (0: the fee is gone)
    uint32_t lord = 0;              // the house (organization + 1) of the lord who granted it, 0 a man of no house
    int32_t since = 0;
    float share = 0;                // of its cell's land
    float men = 0;                  // knights and their followers it raised last year
};
static_assert(sizeof(Fee) == 24, "Fee must stay 24 bytes with no padding");
constexpr float kFeeSize = 0.1f, kMaxEnfeoffed = 0.6f;   // a fee's share of a cell; at most this much of a cell in fees
// A private war (feudal.cpp): two holders of neighbouring provinces of one realm fight it out among themselves.
struct PrivateWar {         // 48 bytes, saved raw
    uint32_t polity = 0;            // realm + 1
    uint32_t prov[2] = {};          // provinces + 1: who began it, who was attacked
    uint32_t holder[2] = {};        // figures + 1 who began it
    int32_t started = 0, ended = 0; // ended: kAlive while it goes on
    float dead = 0;                 // killed in it, fighting and in the ravaging
    float score = 0;                // battles won by the first side less those won by the second
    uint32_t cause = 0;             // event + 1 of its beginning
    uint32_t battles = 0;
    uint8_t result = 0;             // PWR_
    uint8_t fell = 0;               // bit 1: the first side's holder fell, 2: the second's
    uint16_t pad = 0;
};
static_assert(sizeof(PrivateWar) == 48, "PrivateWar must stay 48 bytes with no padding");
// A disease (epidemics.cpp): born of dense farming peoples' animals, or of the rodents of the dry lands (a plague).
struct Disease {            // 48 bytes, saved raw
    uint32_t origin = 0;            // cell where it was born (a plague's homeland, where it breaks out again)
    int32_t emerged = 0, last_seen = 0;
    float lethality = 0;            // share of the sick who die, among a people who have never met it
    float spread = 0;               // how readily it passes to the next cell
    float ccs = 0;                  // people (a cell and its neighbours) it needs to stay endemic
    float waning = 0;               // share of immunity lost each year (new generations)
    float dead = 0;                 // all it has killed
    uint32_t cause = 0;             // event + 1 of its birth
    uint32_t wave = 0;              // outbreak + 1 raging now (0 none)
    uint32_t host = 0;              // the animal it came from (species bit + 1; 0 none)
    uint8_t slot = 0;               // its bit in the cell masks
    uint8_t plague = 0;             // 1 carried by fleas and rats along trade; never endemic among people
    uint8_t name = 0;               // disease_names.h
    uint8_t gone = 0;               // 1: died out (its slot is free)
};
static_assert(sizeof(Disease) == 48, "Disease must stay 48 bytes with no padding");
struct Outbreak {           // 32 bytes, saved raw: a wave of a disease, from when it kills many to when it dies down
    uint32_t disease = 0;
    int32_t started = 0, ended = 0;
    float dead = 0;
    uint32_t origin = 0;            // cell where it killed most in its first year
    uint32_t cause = 0;             // event + 1 of its beginning
    uint32_t years = 0;
    uint32_t pad = 0;
};
static_assert(sizeof(Outbreak) == 32, "Outbreak must stay 32 bytes with no padding");
constexpr int32_t kNoSickness = INT32_MIN;
enum PrivateWarResult : uint8_t { PWR_TRUCE = 0, PWR_CROWN_PEACE = 1, PWR_FEES_TAKEN = 2, PWR_PROVINCE_TAKEN = 3, PWR_OVERTAKEN = 4 };
constexpr float kFeeShare = 0.5f;   // what a knight keeps of his fee's revenue (and raises men with)
constexpr float kKeptShare[3] = {0.15f, 0.45f, 0.6f};   // what a holder keeps of his province's revenue, by tenure
constexpr float kTithe = 0.1f;             // a tithe: a tenth of the harvest (Israelite, Neo-Babylonian esru, medieval Christian)
constexpr float kClericKeep = 5.0f;        // person-years of food a cleric costs his church: a tenth of the harvest kept the
                                           // clergy at about 1.5-2% of medieval England's people
constexpr float kFightingMen = 0.2f;       // men of fighting age (15-40) in a people
constexpr float kMercRecruit = 0.15f;      // what a new man costs a company: his bounty and his kit (a quarter-year's pay)
constexpr float kMercPay = 0.6f;            // a year's pay for one man (a levy costs a realm about 0.25-0.5 a year in the field)
// Trade (trade.cpp): every town is a market; goods move between neighbouring markets toward higher prices.
enum Good : int { GD_GRAIN, GD_LIVESTOCK, GD_SALT, GD_COPPER, GD_TIN, GD_IRON, GD_LUXURY, GD_CRAFTS, GD_BRONZE, kGoods };
enum CellGoods : uint8_t { CG_TIN = 1 };   // what a cell's market has at hand (for what its people can do)
struct TradePost {          // a merchant house's post in a distant market (12 bytes, saved raw)
    uint32_t org = 0, settlement = 0;
    int32_t founded = 0;
};
const char* good_name(int g);
struct TradeLink {          // between two neighbouring markets (rebuilt; not saved)
    uint32_t a = 0, b = 0;          // settlements
    float cost = 0;                 // travel cost of the way
    float flow = 0;                 // value carried this year (both ways)
    float by_good[kGoods] = {};     // ... of each good
    uint32_t house = 0;             // organization + 1: a merchant house's own route (home to a trading post)
};
// Where an army stood in a month of this year (for the map): one per side per month of each war.
enum ArmyDoing : uint8_t { AD_MARCHING, AD_CAMP, AD_SIEGE, AD_GARRISON, AD_FIELD, AD_DISBANDED, AD_PILLAGE };
struct ArmyStep {           // 16 bytes (saved raw)
    uint32_t war = 0, cell = 0;
    float men = 0;
    uint16_t day = 0;
    uint8_t side = 0, doing = AD_MARCHING;
};
static_assert(sizeof(ArmyStep) == 16, "ArmyStep must stay 16 bytes with no padding");
static_assert(sizeof(War) == 76, "War must stay 76 bytes with no padding");

struct RulerChange {        // 20 bytes: a new ruler taking up the reins on their day (saved raw)
    uint32_t polity = 0, ruler = 0;          // ruler = figure + 1
    uint32_t new_fig = 0, old_fig = 0;       // figure + 1 whose roles change that day (0 = none)
    uint8_t new_role = 0, old_role = 0;
    uint16_t day = 0;
};
static_assert(sizeof(RulerChange) == 20, "RulerChange must stay 20 bytes with no padding");

struct Culture {            // 48 bytes, no padding (saved and hashed raw)
    uint32_t parent = 0;    // id + 1, 0 = one of the starting cultures
    uint32_t origin_cell = 0;
    int32_t founded = 0;    // year
    uint32_t cause = 0;     // event index + 1
    uint32_t flags = 0;     // CF_* below
    uint32_t language = 0;  // primary language
    uint32_t religion = 0;  // folk religion
    uint16_t name_a = 0, name_b = 0;   // what its name means (concepts; name_b = C_COUNT for none)
    float pop = 0, peak = 0;
    uint32_t absorbed_by = 0;          // index + 1 of the culture that last took in its people
    uint32_t first_farming = 0;        // event + 1: its first farmers (or herders)
};
enum CultureFlags : uint32_t { CF_FARMED = 1, CF_HERDED = 2, CF_ENDED = 4 };

// Culture trait axes (design doc: "Culture"), each from -1 to +1.
enum Trait : int {
    T_KINSHIP, T_DESCENT, T_HIERARCHY, T_MARTIAL, T_MOBILITY, T_OPENNESS, T_RELIGIOSITY, T_GENDER, T_ORDER, T_TRADE,
    T_INNOVATION, kTraits
};
const char* trait_name(int t, bool high);   // "clan and lineage" / "nuclear family"

enum ReligionKind : uint16_t { RK_SPIRITS, RK_SEA, RK_RIVER, RK_EARTH, RK_SKY, RK_SUN, RK_COUNT };
// Doctrines (faith.cpp), each from -100 to +100: what a faith teaches. A folk religion's follow its culture; a
// founded faith's are drawn from its prophet, his people and what they had suffered.
enum Doctrine : int {
    DO_UNIVERSAL,   // + for all peoples; - for one people only
    DO_ONE_GOD,     // + one god; - many gods
    DO_MISSION,     // + seeks converts
    DO_HIERARCHY,   // + an ordered priesthood; - congregations without priests
    DO_HOLY_WAR,    // + war for the faith is holy; - it preaches peace
    DO_ASCETIC,     // + monks, hermits and fasting
    DO_SLAVERY,     // + its believers may enslave one another; - none of them may be a slave
    DO_TRADE,       // + blesses trade and lending; - condemns them
    DO_SALVATION,   // + salvation, judgement and the end of days
    kDoctrines
};
const char* doctrine_name(int d, bool high);   // "for all peoples" / "for one people"
// RF_HERESY: a prophet's breakaway from a founded faith (parent); RF_REFORM: one against a rich priesthood;
// RF_SCHISM: a realm's church breaking with the rest of its faith (faith.cpp, stage 3).
enum ReligionFlags : uint8_t { RF_FOUNDED = 1, RF_ENDED = 2, RF_HERESY = 4, RF_REFORM = 8, RF_SCHISM = 16 };
enum FaithPolicy : uint8_t { FP_TOLERATE = 0, FP_TAX = 1, FP_PERSECUTE = 2 };   // a realm toward those of other faiths
const char* faith_policy_name(uint8_t p);                                         // "tolerated"
struct Religion {          // a folk religion that follows its culture, or a faith a prophet founded (64 bytes)
    uint32_t parent = 0;   // index + 1
    uint32_t culture = 0;  // folk: its people; founded: the prophet's people
    int32_t founded = 0;
    uint16_t kind = 0, god_a = 0;   // the chief god: kind decides its domain; god_a its epithet concept
    uint32_t founder = 0;           // figure + 1 (founded faiths)
    uint32_t origin = 0;            // cell where it began
    uint32_t cause = 0;             // event + 1 of its founding
    float followers = 0, peak = 0;  // at the last count (every five years); most ever
    int32_t ended = 0;              // year its last follower turned away (RF_ENDED)
    uint32_t cultures = 0;          // peoples with followers (counted once a decade)
    uint16_t name_a = 0, name_b = 0;   // founded: what its name means (concepts)
    uint8_t flags = 0;              // RF_
    int8_t doctrine[11] = {};       // kDoctrines used
    uint32_t pad = 0;
};
static_assert(sizeof(Religion) == 64, "Religion must stay 64 bytes with no padding");
const char* religion_kind_name(uint16_t kind);   // "the sky father"

// A town's name passing into another language: its people came to speak `language`, and took the name over into it as
// it was said in `year` (from then on it changes with their speech). Lugdunum, Lyon.
struct NameLayer {           // 16 bytes, no padding
    uint32_t settlement = 0;
    int32_t year = 0;
    uint32_t language = 0;
    uint32_t pad = 0;
};

struct Settlement {         // a village or town past ~1,000 people (36 bytes, no padding)
    uint32_t cell = 0, culture = 0;
    int32_t founded = 0;
    float pop = 0, peak = 0;
    uint32_t alive = 1;
    uint16_t name_a = 0, name_b = 0;   // what its name means
    uint32_t name_language = 0;        // the language it was named in
    int32_t name_year = 0;
};

enum Livelihood : uint8_t { LV_FORAGING = 0, LV_AQUATIC = 1, LV_FARMING = 2, LV_HERDING = 3, LV_COUNT = 4 };
const char* livelihood_name(uint8_t lv);

// Population groups, in parallel arrays. A free slot has pop < 0.
struct Groups {
    std::vector<uint32_t> cell, culture;
    std::vector<float> pop, stores, stress;
    std::vector<uint8_t> livelihood;
    std::vector<int8_t> staple;          // best crop (farmers) or animal (herders) this year, -1 none
    std::vector<uint64_t> known;         // domesticated species this group knows (SPCM bits)
    std::vector<uint32_t> language;      // the language it speaks (usually its culture's)
    std::vector<float> dev;              // kTraits per group: how far it has drifted from its culture
    std::vector<uint32_t> last_famine;   // event index + 1
    // Attributed stress (design doc: "attributed accumulators"): the top 3 events behind each group's
    // stress and how much each contributed; they decay with the stress itself.
    std::vector<uint32_t> stress_ev;     // 3 per group, event index + 1
    std::vector<float> stress_amt;       // 3 per group
    // Common knowledge (Phase 8): kMaxCommonTech bytes of proficiency per group (0 = unknown, 255 = mastered).
    std::vector<uint8_t> tech;
    std::vector<uint8_t> bond;           // enslaved (kBondCaptive or kBondDebt): held by the free people of its cell (design doc: "Slavery")
    std::vector<uint32_t> tribe;         // tribe + 1 its herders belong to (tribes.cpp), 0 = none
    std::vector<uint32_t> faith;         // the religion it follows (faith.cpp)
    std::vector<uint32_t> free;          // free slots, used last-in first-out
    size_t slots() const { return pop.size(); }
};

// The statistics tier: a world row every 10 years (88 bytes, no padding).
struct StatRow {
    int32_t year = 0;
    float pop = 0;
    float continent[6] = {};
    float livelihood[4] = {};
    float cultures = 0, languages = 0, settlements = 0;
    float sea_level = 0, glacial = 0, monsoon = 0;
    float polities = 0, states = 0;          // alive; states = three tiers of rule
    float ruled_pop = 0, ruled_area = 0;     // people and km^2 held by polities
};
// Per-entity history every 100 years (16 bytes): culture people, settlement size, language speakers.
struct EntityStat {
    uint32_t type = 0, id = 0;   // EntityType from chronicle.h
    int32_t year = 0;
    float value = 0;
};

struct SimState {
    int64_t tick = 0;             // days since the last day of kStartYear (365-day years)
    uint64_t seed = 0;

    // climate (per region drift, per cell current values)
    std::vector<float> drift_temp, drift_precip;      // per region
    std::vector<float> temp, precip;                  // per cell, current year (all layers)
    std::vector<float> land, ice;                     // per cell, current year
    std::vector<uint32_t> climate_cause;              // per cell: event + 1 of the worst active anomaly
    float sea_level = 0;
    GlobalClimate global;
    std::vector<float> hist_glacial, hist_monsoon, hist_sea;   // one value per simulated year
    std::vector<Drought> droughts;
    std::vector<Eruption> eruptions;
    std::vector<Oscillator> oscillators;

    // population
    Groups groups;
    std::vector<Culture> cultures;
    std::vector<float> capacity;                      // per cell, people, this year
    std::vector<uint8_t> settled_landmass;            // per cell: 1 once people have lived on its landmass
    std::vector<float> dom_progress;                  // per culture x 64 species: progress toward domestication
    uint64_t world_domesticated = 0;                  // species domesticated anywhere so far
    std::vector<Settlement> settlements;
    std::vector<NameLayer> name_layers;               // in the order taken up
    std::vector<uint32_t> town_tongue;                // per settlement: the language most of its people speak + 1
    std::vector<int32_t> town_tongue_since;           // ...since when
    std::vector<float> culture_traits;                // kTraits per culture: its average
    std::vector<Language> languages;
    std::vector<SoundChange> sound_changes;
    std::vector<Religion> religions;

    std::vector<Event> events;
    std::vector<CauseLink> cause_pool;                // further causes of events (see Event::more)
    std::vector<uint32_t> dom_events;                 // indices of domestication events
    std::vector<StatRow> stats;
    std::vector<EntityStat> entity_stats;

    // raids, polities, figures, organizations (Phase 6)
    std::vector<Grudge> grudges;                      // sorted by (a, b)
    std::vector<float> raid_pressure;                 // per cell: recent raids suffered (decays)
    std::vector<Polity> polities;
    std::vector<Figure> figures;
    std::vector<Organization> orgs;
    std::vector<uint32_t> cell_owner;                 // per cell: polity + 1 (0 = no one)
    std::vector<float> cell_control;                  // per cell: how firmly its owner holds it
    std::vector<uint32_t> governors;                  // per settlement: figure + 1
    std::vector<float> circumscription;               // per settlement: how hemmed-in (0..1), -1 = not measured
    std::vector<float> rule_years;                    // per cell: tradition of rule (years held firmly, fading slowly)
    std::vector<Relation> relations;                  // what figures think of each other, sorted by (from, to)
    std::vector<War> wars;                            // every war fought (ongoing ones have ended == kAlive)
    std::vector<ArmyStep> army_steps;                 // this year's armies, month by month (for the map)
    std::vector<float> market_stock;                  // per settlement x kGoods: goods held at its market
    std::vector<TradeLink> trade_links;               // the market network and this year's flows (rebuilt)
    std::vector<int32_t> cell_market;                 // per cell: its market (settlement), -1 none (as of 1 January)
    std::vector<uint8_t> cell_goods;                  // per cell: CG_* goods at hand in its market (as of 1 January)
    std::vector<TradePost> trade_posts;               // merchant houses' posts abroad
    std::vector<float> court_luxury;                  // per polity: how fully its court's want of luxuries was met (0..1)
    std::vector<float> toll_income;                   // per polity: what it took in tolls last year
    // Slavery (slavery.cpp): per polity, whether its law allows it, and what its masters' slaves yield.
    std::vector<uint8_t> slave_law;                   // SLAW_ (0 lawful, 1 abolished)
    std::vector<float> cell_serf;                     // per cell: share of its free farmers bound to the soil (serfdom.cpp)
    std::vector<Disease> diseases;                    // epidemics.cpp
    std::vector<Outbreak> outbreaks;
    std::vector<uint32_t> disease_slot;               // 64: the disease + 1 using each bit of the cell masks
    std::vector<uint64_t> cell_exposed, cell_endemic, cell_infected;   // per cell: masks of diseases (epidemics.cpp)
    std::vector<uint64_t> cell_met;                   // per cell: diseases its people have ever met (no longer virgin soil)
    std::vector<int32_t> cell_sick_year;              // per cell: last year a disease raged there
    std::vector<uint32_t> polity_faith;               // per polity: the faith of its rulers + 1 (faith.cpp)
    std::vector<uint64_t> faith_reached;              // founded faith << 32 | culture, sorted: peoples it has reached
    std::vector<float> realm_faith_share;             // per polity: share of its people of its rulers' faith (faith.cpp)
    std::vector<uint8_t> faith_policy;                // per polity: FP_ toward those of other faiths
    std::vector<float> cell_church;                   // per cell: share of its land held by the temples
    std::vector<float> cell_fields;                   // per cell: how far its fields are improved (0 new .. 1 long worked)
    std::vector<float> cell_cleared;                  // per cell: share of its farmable land cleared and tilled
    std::vector<float> cell_salt;                     // per cell: salinity of its irrigated floodplain, dS/m (FarmParams::salt_in)
    std::vector<float> cell_dole;                     // per cell: grain shipped in for its people this year, person-years (annona)
    std::vector<float> cell_dole_room;                // ...and as much as the crown could afford to ship: room for newcomers
    std::vector<float> cell_road;                     // per cell: how good a made road runs through it (0 none .. 1 paved highway)
    std::vector<float> cell_crowd;                    // per cell: share of its farmland in use, as of the last year (debt: slavery.cpp)
    std::vector<uint32_t> cell_church_faith;          // per cell: whose temples (religion + 1)
    std::vector<float> cell_dues;                     // per cell: food owed this year per free farmer or herder (crown, lord, tithe)
    std::vector<float> cell_dues_bond;                // ...and per enslaved worker, to the masters
    std::vector<float> cell_paid;                     // per cell: share of what it owed that was paid at the last harvest
    std::vector<uint8_t> serf_law;                    // per polity: bit 1 serfdom abolished; bit 2 the chronicle has noted it widespread
    std::vector<float> slave_income;                  // per polity: income from enslaved labour last year
    std::vector<Company> companies;                   // mercenary companies, living and dead (mercenaries.cpp)
    std::vector<Tribe> tribes;                        // tribes, living and dead (tribes.cpp)
    std::vector<Province> provinces;                  // provinces, living and dead (provinces.cpp)
    std::vector<uint32_t> cell_province;              // per cell: province + 1 (0: a capital's domain, or no realm's)
    std::vector<Fee> fees;                            // knights' fees, living and dead (feudal.cpp)
    std::vector<PrivateWar> private_wars;             // private wars between holders (feudal.cpp)
    std::vector<uint8_t> cell_castle;                 // per cell: 0 none, 1 a timber castle, 2 a stone keep
    std::vector<float> feudal_custom;                 // per polity: how far custom makes grants pass father to son (0..1)
    std::vector<float> market_through;                // per settlement: trade through its market last year (value)
    std::vector<uint8_t> region_goods;                // per region: goods that have reached it (bit per tracked good)
    std::vector<int32_t> region_hub;                  // per region: its chief market (settlement), -1 none
    std::vector<BorderChange> border_changes;         // cells changing hands later this year, by day
    std::vector<RulerChange> ruler_changes;           // rulers taking up the reins later this year, by day
    std::vector<RealmPlan> realm_plans;               // realms' figures moving through this year
    std::vector<RealmShift> realm_shifts;             // ...and their dated shocks, by day

    // technology (Phase 8)
    std::vector<uint64_t> culture_tech;               // per culture: common techs its people hold
    std::vector<uint32_t> culture_tech_ev;            // per culture x kMaxCommonTech: event + 1 of how it got each
    std::vector<uint8_t> org_tech;                    // per organization x kMaxSpecialTech: specialist proficiency
    std::vector<uint32_t> org_tech_ev;                // per organization x kMaxSpecialTech: event + 1
    std::vector<uint32_t> org_script;                 // per organization: script + 1 its scribes write
    std::vector<Script> scripts;
    std::vector<uint32_t> tech_first;                 // per tech: event + 1 of its first invention anywhere
};

class Simulation {
public:
    Simulation(const World& world, uint64_t seed, int threads, ClimateParams climate = {},
               PopulationParams population = {});

    void step();                              // one day
    void run_days(int64_t days);
    void run_years(int years) { run_days(int64_t(years) * kDaysPerYear); }
    int64_t tick() const { return state_.tick; }
    // The game begins on the last day of kStartYear. The yearly systems run every 365th day, which is the
    // 31st of December of the year they settle, so everything dated in a year happens by then.
    int64_t year() const { return kStartYear + (state_.tick + kDaysPerYear - 1) / kDaysPerYear; }
    int day() const { return int((state_.tick + kDaysPerYear - 1) % kDaysPerYear); }   // 0..364

    uint64_t hash() const;
    void save(const std::string& path) const;
    void load(const std::string& path);

    const World& world() const { return world_; }
    const SimState& state() const { return state_; }
    const Scheduler& scheduler() const { return scheduler_; }
    JobSystem& jobs() { return jobs_; }

    double total_population() const;
    // This year's climate in a cell before regional noise (the palette at the global dials,
    // or the real snapshots in a replay).
    World::Climate baseline_climate(uint32_t cell) const;
    const ClimateParams& climate_params() const { return climate_; }
    const ClimatePalette& palette() const { return palette_; }
    const SpeciesTable& species() const { return species_; }
    const FarmParams& farm_params() const { return farm_; }
    const PolityParams& polity_params() const { return pol_; }
    void set_polity_params(const PolityParams& p) { pol_ = p; }   // (tests and experiments; before running)
    // Children of a figure (by either parent), oldest first.
    std::vector<uint32_t> children_of(uint32_t f) const;
    // What one figure thinks of another (-100..100; 0 when they have no feelings either way).
    float opinion(uint32_t from, uint32_t to) const;
    size_t live_groups() const;

    Lexicon lexicon() const { return Lexicon(state_.seed, &state_.languages, &state_.sound_changes); }

    // Per-cell totals (for maps and statistics).
    void cell_totals(std::vector<float>& pop, std::vector<uint32_t>& top_culture) const;

    // Extra systems (tests, later phases). hash_extra lets them join the state hash.
    void add_system(const std::string& name, int period, int phase, std::function<void()> fn) {
        scheduler_.add(name, period, phase, std::move(fn));
    }
    std::function<void(Hasher&)> hash_extra;

private:
    void climate_init();
    void climate_year();
    void rivers_year();   // each cell's runoff from this year's climate, summed down the rivers (river_q_)
    void global_climate_year();
    void population_init();
    void population_year();
    void compute_capacity();
    float cell_capacity(uint32_t c, bool* aquatic) const;
    uint32_t log_event(const Event& e);       // returns index + 1
    // With causes: the strongest becomes the main cause, up to 15 more go in the cause pool.
    uint32_t log_event(Event e, std::vector<CauseLink> causes);
    void stats_step();                         // every 10 years
    void add_stress_cause(uint32_t g, uint32_t event, float amount);
    uint32_t new_group(uint32_t cell, uint32_t culture, float pop, uint8_t livelihood, uint64_t known,
                       uint32_t language, const float* dev = nullptr, uint32_t from = UINT32_MAX);
    // Culture, language and religion (culture.cpp)
    void culture_init();
    void culture_step();                                   // every 5 years
    uint32_t new_culture(uint32_t parent, uint32_t cell, uint32_t cause, const float* traits, uint8_t livelihood);
    uint32_t new_language(uint32_t parent, uint32_t culture, int rules);
    uint32_t new_religion(uint32_t parent, uint32_t culture, uint8_t livelihood, uint32_t cell);
    void name_culture(uint32_t culture, uint32_t cell, uint8_t livelihood);
    void name_settlement(Settlement& st);
    void domestication_year(const std::vector<float>& best);
    void settlements_year(const std::vector<float>& settled, const std::vector<uint32_t>& top_culture);
    void arrive(uint32_t group, uint32_t cell, uint32_t event);   // landmass bookkeeping for a new group
    // Raids and feuds (conflict.cpp), every year
    void raids_year();
    Grudge* grudge(uint32_t a, uint32_t b, bool create);
    // Polities, figures, organizations (polity.cpp), every year
    void polity_init();
    void polity_year();
    void polity_year_core();
    void apply_border_changes(bool all);   // all = whatever is left; else those due today
    void apply_realm_changes(bool all);    // realms' figures as of today (all = the year's end)
    void realm_shift(uint32_t p, int field, float amount, uint32_t event);   // note a dated shock (during polity_year)
    void war_year(int32_t yr);             // declare wars and fight this year's months (war.cpp)
    void trade_year(int32_t yr);           // markets, production and the flow of goods (trade.cpp)
    void merchants_year(int32_t yr, const std::vector<uint32_t>& realm_of);   // merchant houses (trade.cpp)
    double km_between(uint32_t c1, uint32_t c2) const;   // great-circle distance between two cells (trade.cpp)
    std::vector<int32_t> market_of_;       // per cell: the market (settlement) whose hinterland it is, -1 none
    std::vector<float> market_dist_;
    uint64_t market_sig_ = 0;
    uint32_t war_commander(uint32_t p) const;
    uint32_t nearest_town(uint32_t c) const;
    bool campaigning(uint32_t c, int month) const;
    void declare_war(uint32_t a, uint32_t d, bool claim, std::vector<CauseLink> causes, int32_t yr, uint8_t aim = 255,
                     int day = -1);
    void rebellion_war(uint32_t crown, uint32_t rebels, bool for_throne, uint32_t cause, int32_t yr);
    void raid_month(uint32_t w, int month, int32_t yr);
    // War's knock-on effects (war.cpp): people flee a cell; captives or a conquered city teach their masters.
    float flee(uint32_t cell, float share, uint32_t enemy, uint32_t cause, int32_t yr);
    float move_people(uint32_t from, uint32_t to, float share, int lv_only);   // (lv_only < 0: everyone)
    void teach(uint32_t learner_group, uint32_t teacher_group, float strength);
    // Slavery (slavery.cpp): captives and debtors become enslaved groups; their lives, freedom, flight and revolts.
    // (cause: the event that enslaved them, remembered as their grievance)
    uint32_t enslave(uint32_t cell, uint32_t from_group, float people, uint32_t cause = 0,
                     uint8_t kind = kBondCaptive);   // the new group, or kNone
    void enslave_in(uint32_t polity, uint32_t from_group, float people, uint32_t cause);   // over the realm's heartland
    bool slavery_lawful(uint32_t p) const { return p >= state_.slave_law.size() || state_.slave_law[p] == 0; }
    int slave_rule(uint32_t p) const;              // what a realm's faith says of enslaving believers (slavery.cpp)
    float slave_appetite(uint32_t p) const;        // slaves its masters want, as a share of its free people
    void slave_trade_year(int32_t yr);
    void slavery_year(int32_t yr);
    // Mercenary companies (mercenaries.cpp): formed, hired, paid, fighting, betraying, idle.
    void mercs_year(int32_t yr);                          // hiring and the idle (polity phase, before the year's fighting)
    void merc_month(uint32_t war, int month, int32_t yr); // pay, losses and betrayal, each month of a war
    void merc_sync(uint32_t war);                         // each company's men from its side's (after losses)
    void merc_reshare(uint32_t war);                      // shares from men (after its side's numbers change)
    float merc_men(uint32_t war, int side) const;         // hired men on a side
    void merc_release(uint32_t war, uint8_t result);      // the war is over: the companies go
    void fill_officers(uint32_t o);        // court.cpp
    float willing_men(uint32_t g) const;
    void town_tongues(int32_t yr);                         // culture.cpp: towns whose people change their speech
    bool language_descends(uint32_t l, uint32_t ancestor) const;   // mercenaries.cpp: its young men who would sign on with a company
    uint32_t found_company(uint32_t culture, uint32_t captain, float men, float chest, uint32_t cell, std::vector<CauseLink> causes);
    // Tribes (tribes.cpp): the kin a confederation is made of, their chiefs and loyalty; who follows a migration,
    // who holds to a new leader.
    void tribes_year(int32_t yr);                          // count, assign, loyalty, defection, joining
    uint32_t found_tribe(uint32_t culture, uint32_t cell, uint32_t polity1, uint32_t chief);   // chief: figure, or kNone
    void end_tribe(uint32_t t);
    uint32_t royal_tribe(uint32_t p) const;               // the tribe of the leader's camp (+1), or 0
    bool tribes_succession(uint32_t p, uint32_t cause);   // true if the confederation falls apart
    uint32_t found_confederation(uint32_t cell, uint32_t leader, std::vector<CauseLink> causes, uint32_t parent1, uint8_t route,
                                 float herders);
    void tribes_join_around(uint32_t p, uint32_t cell, int steps);   // tribes on their own nearby join a new confederation
    bool quiet_orgs_ = false;                             // found and dissolve organizations without a chronicle line
    // Provinces (provinces.cpp): holdings within kingdoms and states, their holders and terms of tenure.
    void provinces_year(int32_t yr);                       // found, end, assign land, succession, tenure, loyalty
    void end_province(uint32_t k);
    float admin_capacity(uint32_t p) const;                // whether a realm can run appointed governors
    uint32_t province_heir(uint32_t k, int32_t yr);        // a son for its holder (figure), in his house
    void make_hereditary(uint32_t k, uint32_t cause);
    bool province_breaks_away(uint32_t k, uint32_t cause, int32_t yr);   // its holder makes himself a king
    std::vector<float> levies_;                            // per polity: men raised by loyal holders last year
    std::vector<float> court_pay_;                         // per polity: what the crown paid its court this year (economy_year)
    // Stage 3 (feudal.cpp): knights' fees, castles, private war, and the custom that makes fiefs hereditary.
    void feudal_year(int32_t yr);
    void serfdom_year(int32_t yr);                         // serfdom.cpp
    void epidemic_year(int32_t yr);                        // epidemics.cpp
    void faith_year(int32_t yr);                           // faith.cpp
    uint32_t found_faith(uint32_t prophet, uint32_t cell, uint32_t cause, float suffering_famine, float suffering_war,
                         float suffering_plague, uint32_t heresy_of = UINT32_MAX, float corruption = 0.0f);
    float temple_share(uint32_t p) const;           // share of a realm's land the temples hold
    uint32_t faith_root(uint32_t f) const;          // the faith a line of heresies and broken-away churches began from
    bool kin_faiths(uint32_t a, uint32_t b) const { return a != b && faith_root(a) == faith_root(b); }
    void folk_follows(uint32_t g, uint32_t old_culture);   // a group that changes people changes its folk gods with them
    void folk_doctrines(Religion& r, uint32_t culture);
    float serf_share(uint32_t c) const { return c < state_.cell_serf.size() ? state_.cell_serf[c] : 0.0f; }
    float custom(uint32_t p) const { return p < state_.feudal_custom.size() ? state_.feudal_custom[p] : 0.0f; }
    void end_private_war(uint32_t w, uint8_t result, int32_t yr, float cells);
    std::vector<float> cell_fees_;                         // per cell: share of its land in fees (rebuilt by feudal_year)
    std::vector<float> cell_bond_;         // per cell: enslaved people (build_cell_people)
    void confederation_year(int32_t yr);   // herding clans unite under a war leader (polity.cpp)
    bool nomad(uint32_t p) const { return state_.polities[p].flags & PF_NOMAD; }
    uint32_t province_town(uint32_t p, uint32_t near_cell) const;   // settlement + 1, or 0
    struct Clash { bool a_wins = false; float dead_a = 0, dead_b = 0; };
    static void battle_toll(Rng& rng, float ratio, bool assault, float& lose, float& win, bool& rout);   // war.cpp
    static Clash clash(float men_a, float qual_a, float men_b, float qual_b, Rng& rng);
    float standing_troops(uint32_t p) const;               // provinces.cpp: the crown's own paid men
    float province_people(uint32_t k) const;
    float garrison(uint32_t p, float people) const;        // ...quartered among so many of its people
    uint32_t province_at(uint32_t p, uint32_t town) const;
    std::pair<float, float> org_force(uint32_t o) const;   // its men with its fiefs' levies: (all, in the realm's host)
    void carry_off(uint32_t p, uint32_t np, float men, float in_army, float chest, uint32_t ev);
    struct CourtCount { uint32_t bands = 0, nobles = 0; float scribes = 0; };
    void org_means(uint32_t o, const CourtCount& k, int32_t yr);   // court.cpp: an organization's income and armed men
    void cede_provinces(uint32_t d, uint32_t a, uint32_t war_ev, int32_t yr, uint32_t front);   // war.cpp: the beaten give up the provinces nearest the victor
    bool crown_fights(uint32_t crown, uint32_t rebels, double roll) const;   // march to win back a breakaway?
    void annex_land(uint32_t a, const std::vector<uint32_t>& land);
    void war_month(uint32_t w, int month, int32_t yr);
    bool war_battle(uint32_t w, int month, int32_t yr, bool assault);
    int truce_length(uint32_t wi, int32_t ended) const;   // the years of the peace sworn at a war's end (war.cpp)
    void war_ends(uint32_t w, uint8_t result, int32_t yr, uint32_t last_event);
    int forced_day_ = -1;                  // >= 0: log events on this day (a war's month)
    void army_step(uint32_t w, uint8_t side, uint8_t doing);
    std::vector<float> war_dist_;
    bool recording_shifts_ = false;
    size_t shift_np0_ = 0;
    std::vector<RealmShift> shifts_scratch_;
    void build_cell_people();
    void territory_year();
    void roads_year(int32_t yr);                           // states make and keep roads to their provinces
    void realm_days(const std::vector<uint32_t>& owner);   // days' march from each cell to its realm's capital
    float capital_days(uint32_t cell, uint32_t p) const;      // ...for a cell of realm p (straight-line if unreached)
    float reach_share(uint32_t cell, uint32_t p) const;       // 1 / (1 + days / campaign_days): how far the crown's arm carries
    void realm_haul(std::vector<float>& lost);           // share of grain's worth lost carrying it to its realm's capital
    float way_cost(uint32_t a, uint32_t b, int k) const;   // the cost of going overland from a to its k-th neighbour b
    void economy_year(int32_t yr);
    void figures_year(int32_t yr);
    void wars_year(int32_t yr);
    void unrest_year(int32_t yr);
    void formation_year(int32_t yr);
    float measure_circumscription(uint32_t settlement);
    uint32_t new_figure(uint32_t culture, uint32_t polity1, int32_t born, uint8_t sex, uint32_t father1, uint32_t mother1,
                        uint32_t house1);
    uint32_t new_polity(uint32_t culture, uint32_t settlement, uint32_t ruler, uint32_t parent1, uint8_t route,
                        std::vector<CauseLink> causes, uint8_t level);
    uint32_t new_org(uint8_t kind, uint32_t polity, uint32_t leader, uint32_t cause);
    void give_family(uint32_t figure);
    // Courts (court.cpp), every year
    void court_year(int32_t yr);
    void orgs_year(int32_t yr);
    void elites_year(uint32_t p, int32_t yr);
    void ruler_decides(uint32_t p, int32_t yr);
    void court_feelings(uint32_t p);
    void org_decides(uint32_t o, int32_t yr);
    void prophets_year(int32_t yr);
    void relate(uint32_t from, uint32_t to, float delta, uint32_t cause);
    void frustrate(uint32_t f, float amount, uint32_t cause);
    void frighten(uint32_t f, float amount, uint32_t cause);
    void index_members();
    uint32_t add_officer(uint32_t org, uint8_t rank);
    void org_succession(uint32_t org, uint32_t cause);
    uint32_t found_org(uint8_t kind, uint32_t polity1, uint32_t culture, uint32_t leader, uint32_t hq1, uint32_t parent1,
                       std::vector<CauseLink> causes);
    void dynasty_changed(uint32_t p);
    bool merge_priesthood(uint32_t o, uint32_t polity1, uint32_t cause);
    void dissolve_org(uint32_t org, uint32_t cause);
    void set_ruler(uint32_t p, uint32_t f, uint8_t how, uint32_t cause);
    void figure_dies(uint32_t f, uint8_t how, uint32_t cause);
    void succession(uint32_t p, uint32_t cause);
    void end_polity(uint32_t p, uint32_t conqueror1, std::vector<CauseLink> causes);
    void add_legitimacy_cause(uint32_t p, uint32_t event, float amount);
    std::vector<CauseLink> legitimacy_causes(uint32_t p) const;
    uint32_t find_event(uint16_t type, uint32_t culture2) const;   // the latest such event + 1 (0 = none)
    // Technology (technology.cpp)
    void tech_init();                          // derived tables; start knowledge for new games
    void tech_year();                          // invention, spread, practice and loss, every year
    void special_tech_year(int32_t yr);
    void compute_polity_mods();                // what each polity's knowledge does for it this year
    void tech_sizes();                         // keeps the per-culture and per-organization arrays in step
    uint32_t group_conds(uint32_t g) const;    // TechCond bits that hold for a group where it lives
    bool geo_cond(uint32_t c, int cond) const;
    bool geo_cond_slow(uint32_t c, int cond) const;
    void compute_cell_geo();
    float group_mod(uint32_t g, int what) const;
    uint32_t tech_carrier(uint32_t p, uint8_t holder, uint32_t cause);   // the polity's priests or scribes (made if missing)
    void org_knowledge_lost(uint32_t org, uint32_t cause, int only = -1);
    void merge_org_knowledge(uint32_t from, uint32_t into);
    uint32_t new_inventor(uint32_t culture, uint32_t polity1, uint32_t org1, int32_t yr);
    bool culture_literate(uint32_t culture) const;
    void mark_landmass(uint32_t cell);

    const World& world_;
    JobSystem jobs_;
    Scheduler scheduler_;
    ClimateParams climate_;
    ClimatePalette palette_;
    PopulationParams pop_;
    PolityParams pol_;
    SpeciesTable species_;
    // Where and when each species was domesticated (from the chronicle), for the latitudes it is bred for.
    std::vector<std::pair<float, int32_t>> dom_origins_[64];
    size_t dom_scanned_ = 0;
    void update_adaptation(int64_t yr);
    uint64_t usable_near(uint32_t c, uint64_t known) const;   // crops and herds that can be raised here or next door
    FarmParams farm_;
    SimState state_;

    // derived once from the world (not saved)
    std::vector<uint32_t> volcano_cells_;
    std::vector<uint32_t> landish_cells_;     // cells that are land at some sea level
    std::vector<uint8_t> coast_sea_nbrs_;     // scratch per year
    // Sea lanes (territory): per coastal cell, the shores within reach by sea, as cell << 4 | sea cells crossed; found
    // when first needed and kept while the coastline (land and ice) stays as it was.
    std::vector<std::vector<uint32_t>> lanes_;
    std::vector<uint8_t> lanes_found_;
    std::vector<float> lanes_land_, lanes_ice_;
    std::vector<uint32_t> lanes_seen_;            // (search scratch, by stamp)
    uint32_t lanes_stamp_ = 0;
    const std::vector<uint32_t>& sea_lanes(uint32_t c);
    std::vector<uint32_t> cell_head_, group_next_;   // per-year cell -> groups index
    std::vector<float> cell_pop_;                    // per-year people per cell (start of year)
    std::vector<float> river_q_;                     // per cell: m^3/s leaving it this year (derived, not saved)
    std::vector<uint8_t> cell_aquatic_;              // per-year: coasts and rivers feed more than land
    std::vector<float> farm_cap_, herd_cap_, share_;  // per group, this year
    std::vector<uint64_t> known_next_;                // per group, this year's learning
    std::vector<uint8_t> lv_next_;                    // per group, this year's way of life (committed after pass 1)
    std::vector<int8_t> staple_next_;
    std::vector<float> pop_start_;                    // per group, people at the start of pass 2
    std::vector<float> cell_u_, cell_v_, cell_pfor_, cell_pfarm_, cell_firon_;   // per cell: farmland and pasture in use, people
    std::vector<float> cell_price_;   // per cell: farmers whose staple is wet rice (paddies)
    // Phase 6 scratch, rebuilt every year by raids_year before polity_year uses it
    std::vector<uint32_t> cell_top_;      // per cell: the largest group (+1), 0 = empty
    std::vector<float> cell_people_, cell_tilled_;   // per cell: people; farmers and herders
    std::vector<float> dist_;             // territory search
    std::vector<float> cell_days_;        // days' march from the realm's capital (realm_days; this year's land)
    std::vector<uint32_t> days_owner_;   // ...whose capital
    double step_km_ = 0;                  // the mean distance between neighbouring cells
    std::vector<uint32_t> touched_;
    std::vector<float> income_;           // per polity: this year's take (rebuilt by economy_year)
    std::vector<std::vector<uint32_t>> org_members_;   // per organization: its living members (rebuilt when needed)
    // Figure indexes, rebuilt from the figures when first needed (after a load) and kept up as figures are born and
    // rule. They only spare scans of the whole list of everyone who ever lived; they never change what is found.
    std::vector<uint32_t> living_;                  // every figure who may be alive, in order (the dead are dropped yearly)
    std::vector<std::vector<uint32_t>> kids_;       // per figure: its children, in order
    std::vector<uint32_t> rulers_;                  // every figure who has ruled (or bears a regnal number)
    std::unordered_map<uint64_t, uint32_t> last_event_;   // (type << 32 | culture2) -> the latest such event + 1
    bool events_built_ = false;
    void note_event(uint32_t index) {
        if (events_built_) last_event_[uint64_t(state_.events[index].type) << 32 | state_.events[index].culture2] = index + 1;
    }
    std::vector<uint32_t> living_orgs_;             // every organization that may not have ended, in order (pruned yearly)
    bool living_built_ = false, kids_built_ = false, rulers_built_ = false, orgs_built_ = false;
    const std::vector<uint32_t>& living_orgs() const;   // (a cache of the organizations, not state)
    const std::vector<uint32_t>& living_figures();
    void reset_figure_indexes() {
        living_built_ = kids_built_ = rulers_built_ = orgs_built_ = events_built_ = false;
        last_event_.clear();
        living_.clear(); kids_.clear(); rulers_.clear(); living_orgs_.clear();
    }
public:
    // Per polity x TE_COUNT: the modifiers its knowledge gives it this year (rebuilt by compute_polity_mods).
    float polity_mod(uint32_t p, int what) const {
        return size_t(p) * TE_COUNT + what < pol_mod_.size() ? pol_mod_[size_t(p) * TE_COUNT + what] : 0.0f;
    }
    // Per polity x kMaxSpecialTech: the best its keepers know (rebuilt with the modifiers).
    uint8_t polity_knows(uint32_t p, int slot) const {
        return size_t(p) * kMaxSpecialTech + slot < pol_know_.size() ? pol_know_[size_t(p) * kMaxSpecialTech + slot] : 0;
    }
    float resource_km(int r, uint32_t c) const { return res_km_[size_t(r)][c]; }
private:
    std::vector<float> pol_mod_;
    std::vector<uint8_t> pol_know_;
    std::vector<float> res_km_[3];                    // per cell: km to the nearest copper, tin, iron deposit
    std::vector<uint8_t> cell_town_;                  // per cell this year: a settlement stands there
    std::vector<uint32_t> cell_geo_;                  // per cell this year: TechCond bits of the land itself
    std::vector<uint32_t> cell_geo_static_;           // ... the parts that never change
    std::vector<uint64_t> cell_tmask_;                // per cell this year: techs held well by someone there
    std::vector<std::vector<TechMod>> group_effects_; // per TechEffect: (slot in .what, value, where)
    std::vector<std::vector<std::pair<int, TechMod>>> special_effects_;
    std::vector<uint8_t> culture_lit_;                // per culture this year: some polity of theirs can write
    std::vector<int32_t> mass_;                       // per cell: land mass id this year (-1 = sea)
    std::vector<float> mass_area_;                    // per land mass: km2
    int horse_bit_ = -1;
    int horse_archery_slot_ = -1;   // group tech slot of mounted archery (technology.cpp)
    int irrigation_slot_ = -1;      // ...and of irrigation
    int heavy_plough_slot_ = -1;    // ...and of the heavy plough
    std::vector<uint32_t> start_family_;              // per starting culture: its language family area (set-up only)
};

}  // namespace sim8
