#pragma once
// Phase 6 data (design doc: "Polities", "Figures", "Organizations", "Conflict"):
// raids and feuds between peoples, polities with control by distance, the first
// named figures (rulers, heirs, kin, governors, leaders) and the first organizations.
// Every struct here is saved and hashed as raw bytes, so each keeps a fixed size
// with no padding.
#include <cstdint>

namespace sim8 {

constexpr int32_t kAlive = INT32_MAX;   // Figure::died / Organization::ended while still going

// --- raids and feuds

// Bad blood between two peoples (a < b), from raids either way. A feud runs while it is high.
struct Grudge {              // 16 bytes
    uint32_t a = 0, b = 0;   // cultures
    float value = 0;
    uint32_t feud = 0;       // event + 1 of the feud's beginning while one runs
};

// --- polities

enum SuccessionLaw : uint8_t { SL_ELDEST_SON, SL_BROTHERS, SL_ELECTED, SL_TANISTRY, SL_APPOINTED, SL_COUNT };
const char* succession_law_name(uint8_t law);   // "the eldest son inherits"

// PF_NOMAD: a confederation of herding clans under a war leader; its capital is the leader's camp, it holds
// herders' land only, and it lives by raiding and tribute.
enum PolityFlags : uint8_t { PF_ENDED = 1, PF_NOMAD = 2, PF_CLIENT = 4 };   // (client: a kingdom kept by its conqueror)
enum SlaveLaw : uint8_t { SLAW_LAWFUL = 0, SLAW_ABOLISHED = 1 };

struct Polity {                 // 116 bytes
    uint32_t parent = 0;        // polity + 1 it broke away from or rose out of
    uint32_t culture = 0;       // the ruling people
    uint32_t capital = 0;       // settlement
    uint32_t capital_cell = 0;
    int32_t founded = 0, ended = 0;
    uint32_t cause = 0;         // event + 1 of its founding
    uint32_t ruler = 0;         // figure + 1
    uint32_t overlord = 0;      // polity + 1 it pays tribute to
    uint32_t house = 0;         // organization + 1: the ruling house
    uint32_t name_settlement = 0;   // named after this settlement (in the ruling people's language)
    float legitimacy = 0.5f;    // 0..1
    float treasury = 0;         // stored surplus (person-years of food)
    float army = 0;             // warriors it can field
    float reach = 1;            // how far its control carries (travel cost)
    float pop = 0, peak_pop = 0;
    float area = 0;             // km^2 held
    // What has cost it legitimacy (attributed accumulator: events + 1 and amounts).
    uint32_t leg_ev[3] = {};
    float leg_amt[3] = {};
    uint32_t cells = 0;
    uint8_t level = 1;          // 1 chiefdom, 2 kingdom (two tiers of rule), 3 state (three or more)
    uint8_t law = SL_ELDEST_SON;
    uint8_t flags = 0;
    uint8_t peak_level = 1;
    // Phase 7: the court.
    float elites = 0;           // people of rank who expect an office or an estate
    float admin = 0;            // administrative reforms: stretches its reach (0..1)
    float tax = 1;              // how hard it taxes (1 = customary)
};
static_assert(sizeof(Polity) == 116, "Polity must stay 116 bytes with no padding");

// How firmly a polity holds a cell (design doc: "Control: the core mechanic").
constexpr float kCoreControl = 0.55f, kProvinceControl = 0.30f, kHeldControl = 0.15f;

// --- figures

enum FigureRole : uint8_t { FR_NONE, FR_RULER, FR_GOVERNOR, FR_WAR_LEADER, FR_HIGH_PRIEST, FR_FORMER_RULER, FR_SCHOLAR };
enum Personality : int { P_AMBITION, P_PIETY, P_BOLDNESS, P_GREED, P_HONOUR, P_COMPASSION, P_CUNNING, P_DILIGENCE, kPersonality };
enum Talent : int { TL_ADMIN, TL_WAR, TL_CHARISMA, TL_LEARNING, kTalents };
enum Epithet : uint8_t {
    EP_NONE, EP_GREAT, EP_CONQUEROR, EP_BUILDER, EP_CRUEL, EP_UNREADY, EP_PIOUS, EP_OLD, EP_USURPER, EP_YOUNG,
    EP_BRIEF, EP_FAIR, EP_COUNT
};
const char* epithet_name(uint8_t e);          // "the Conqueror"
const char* personality_name(int p, bool high);   // "ambitious" / "content"
const char* talent_name(int t);

struct Figure {                 // 88 bytes
    uint32_t father = 0, mother = 0, spouse = 0;   // figures + 1
    uint32_t culture = 0;
    uint32_t polity = 0;        // polity + 1 they belong to
    uint32_t house = 0;         // organization + 1: their family
    int32_t born = 0, died = kAlive;
    uint32_t death_event = 0;   // event + 1 (rulers' deaths are logged)
    uint16_t name_a = 0, name_b = 0;   // what the name means (concepts; name_b = C_COUNT for none)
    uint8_t sex = 0;            // 0 man, 1 woman
    uint8_t role = FR_NONE;
    uint8_t regnal = 0;         // "II" when a later ruler of the polity shares the name
    uint8_t epithet = EP_NONE;
    int8_t pers[kPersonality] = {};   // -100..100
    uint8_t talent[kTalents] = {};    // 0..255, long-tailed: most near 40, a rare few past 200
    uint16_t victories = 0, defeats = 0;
    uint16_t born_day = 0, died_day = 0;   // days of the year (0..364)
    // Phase 7: offices and motivations (attributed: the event behind each, + 1).
    uint32_t org = 0;           // organization + 1 they serve in (besides their family's house)
    float frustration = 0;      // thwarted ambition: passed over, dismissed (0..1)
    float fear = 0;             // of the ruler's wrath (0..1)
    uint32_t frustration_ev = 0, fear_ev = 0;
    uint8_t rank = 0;           // in their organization: 0 member, 1 officer, 2 deputy, 3 leader
    uint8_t exceptional = 0;    // EX_ kind, when talent met opportunity
    uint8_t executions = 0;     // rivals they put to death (for "the Cruel")
    uint8_t monuments = 0;      // monuments they raised (for "the Builder")
};
static_assert(sizeof(Figure) == 88, "Figure must stay 88 bytes with no padding");

enum Exceptional : uint8_t { EX_NONE, EX_PROPHET, EX_CONQUEROR, EX_BUILDER, EX_REFORMER, EX_COUNT };
const char* exceptional_name(uint8_t e);   // "prophet"

// What one figure thinks of another (design doc: relationships are state, not history).
struct Relation {               // 16 bytes
    uint32_t from = 0, to = 0;  // figures
    float opinion = 0;          // -100..100
    uint32_t cause = 0;         // event + 1 that most shaped it
};
constexpr int kMaxRelations = 16;   // per figure

// --- organizations

enum OrgKind : uint8_t {
    OK_ROYAL_HOUSE, OK_WARRIOR_BAND, OK_PRIESTHOOD,   // Phase 6
    OK_NOBLE_HOUSE, OK_SECT, OK_HOUSEHOLD, OK_REBELS,  // Phase 7
    OK_SCRIBES,                                        // Phase 8: keepers of writing and learning
    OK_MERCHANTS,                                      // trade: a merchant house, with trading posts abroad
    OK_MERCENARIES,                                    // a mercenary company: soldiers for hire (mercenaries.cpp)
    OK_TRIBE,                                          // a tribe of herders under its chief (tribes.cpp)
    OK_ABOLITIONISTS,                                  // a society to end slavery (slavery.cpp)
    OK_COUNT
};
const char* org_kind_name(uint8_t kind);   // "ruling house"

enum OrgStatus : uint8_t { OS_SANCTIONED, OS_TOLERATED, OS_BANNED, OS_UNDERGROUND };
const char* org_status_name(uint8_t s);
enum OrgRule : uint8_t { OR_HEREDITARY, OR_ELECTED, OR_APPOINTED };   // how leaders are chosen
const char* org_rule_name(uint8_t r);
enum Agenda : int { AG_WEALTH, AG_INFLUENCE, AG_PIETY, AG_INDEPENDENCE, kAgenda };

struct Organization {           // 88 bytes
    uint32_t polity = 0;        // polity + 1 it serves (0 = none now)
    uint32_t culture = 0;
    uint32_t leader = 0;        // figure + 1
    uint32_t founder = 0;       // figure + 1
    uint32_t parent = 0;        // organization + 1 it split from (lineage)
    uint32_t hq = 0;            // settlement + 1
    uint32_t religion = 0;      // religion + 1 (religious kinds)
    int32_t founded = 0, ended = kAlive;
    float power = 0;            // 0..1: its weight in the polity
    float loyalty = 0.6f;       // 0..1: to the ruler
    float wealth = 0;           // person-years of food
    float members = 0;          // statistical membership
    float cohesion = 0.8f;      // internal unity; low means schism
    uint32_t grievance = 0;     // event + 1 behind its disloyalty
    int8_t agenda[kAgenda] = {};    // -100..100: what it wants
    uint16_t name_a = 0, name_b = 0;
    uint8_t kind = 0, flags = 0;
    uint8_t status = OS_SANCTIONED, rule = OR_HEREDITARY;
    uint16_t dynasties = 1;     // ruling houses it has served
    uint16_t pad = 0;
    // Its armed men and what pays for them (court.cpp: org_means): every one of them is fed by someone. Retainers are
    // paid from its income; a warrior band commands the crown's own paid men; a company or a tribe is its fighters.
    // (A house's provinces raise their own levies besides: Province::levy.)
    float men = 0;
    float income = 0;           // last year's, person-years of food
    float earned = 0;           // paid in so far this year (trade, temple lands, contracts), counted at year's end
};
static_assert(sizeof(Organization) == 88, "Organization must stay 88 bytes with no padding");

}  // namespace sim8
