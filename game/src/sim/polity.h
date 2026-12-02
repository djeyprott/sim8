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

enum PolityFlags : uint8_t { PF_ENDED = 1 };

struct Polity {                 // 104 bytes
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
};
static_assert(sizeof(Polity) == 104, "Polity must stay 104 bytes with no padding");

// How firmly a polity holds a cell (design doc: "Control: the core mechanic").
constexpr float kCoreControl = 0.55f, kProvinceControl = 0.30f, kHeldControl = 0.15f;

// --- figures

enum FigureRole : uint8_t { FR_NONE, FR_RULER, FR_GOVERNOR, FR_WAR_LEADER, FR_HIGH_PRIEST, FR_FORMER_RULER };
enum Personality : int { P_AMBITION, P_PIETY, P_BOLDNESS, P_GREED, P_HONOUR, P_COMPASSION, P_CUNNING, P_DILIGENCE, kPersonality };
enum Talent : int { TL_ADMIN, TL_WAR, TL_CHARISMA, TL_LEARNING, kTalents };
enum Epithet : uint8_t {
    EP_NONE, EP_GREAT, EP_CONQUEROR, EP_BUILDER, EP_CRUEL, EP_UNREADY, EP_PIOUS, EP_OLD, EP_USURPER, EP_YOUNG,
    EP_BRIEF, EP_FAIR, EP_COUNT
};
const char* epithet_name(uint8_t e);          // "the Conqueror"
const char* personality_name(int p, bool high);   // "ambitious" / "content"
const char* talent_name(int t);

struct Figure {                 // 64 bytes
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
};
static_assert(sizeof(Figure) == 64, "Figure must stay 64 bytes with no padding");

// --- organizations

enum OrgKind : uint8_t { OK_ROYAL_HOUSE, OK_WARRIOR_BAND, OK_PRIESTHOOD, OK_COUNT };
const char* org_kind_name(uint8_t kind);   // "ruling house"

struct Organization {           // 40 bytes
    uint32_t polity = 0;        // polity + 1 it serves (0 = none now)
    uint32_t culture = 0;
    uint32_t leader = 0;        // figure + 1
    uint32_t founder = 0;       // figure + 1
    int32_t founded = 0, ended = kAlive;
    float power = 0;            // 0..1: its weight in the polity
    float loyalty = 0.6f;       // 0..1: to the ruler
    uint16_t name_a = 0, name_b = 0;
    uint8_t kind = 0, flags = 0;
    uint8_t pad[2] = {};
};
static_assert(sizeof(Organization) == 40, "Organization must stay 40 bytes with no padding");

}  // namespace sim8
