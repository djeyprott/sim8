#pragma once
// Technologies (design doc: "Technology"): the table read from data/technologies.txt, compiled
// into the game. Population groups carry common knowledge, organizations specialist knowledge.
#include <cstdint>
#include <string>
#include <vector>

namespace sim8 {

enum TechHolder : uint8_t { TH_COMMON, TH_PRIESTS, TH_SCRIBES };

enum TechCond : uint8_t {
    TCN_SETTLED, TCN_FARMING, TCN_HERDING, TCN_HERDS, TCN_HORSE, TCN_COAST, TCN_RIVER, TCN_WATERSIDE, TCN_DRY,
    TCN_RUGGED, TCN_FOREST, TCN_TOWN, TCN_DENSE, TCN_COPPER, TCN_TIN, TCN_IRON, TCN_RULED, TCN_KINGDOM, TCN_STATE,
    TCN_PRODUCERS, TCN_RAIDED, TCN_DROUGHT, TCN_COUNT
};
const char* tech_cond_name(int c);

enum TechEffect : uint8_t {
    TE_FARM, TE_HERD, TE_STORES, TE_RAID, TE_DEFENCE, TE_WAR, TE_SEA, TE_REACH, TE_ADMIN, TE_INCOME, TE_COUNT
};
const char* tech_effect_name(int e);   // "farm yields"

struct TechMod {
    uint8_t what = 0;
    int8_t where = -1;   // a condition the effect applies under (-1 = everywhere)
    float value = 0;
};

struct TechDef {
    std::string key, name, category;
    uint8_t holder = TH_COMMON;
    int slot = 0;        // index among common techs (group storage) or specialist techs (organization storage)
    std::vector<std::vector<int>> needs;   // OR of ANDs, tech ids
    // The same as masks, one pair per OR branch: common slots and specialist slots that must all be known.
    std::vector<std::pair<uint64_t, uint32_t>> need_masks;
    std::vector<std::vector<int>> takes;   // prerequisites to take it up from others, if not the same ("takes")
    std::vector<std::pair<uint64_t, uint32_t>> take_masks;
    bool own_takes = false;
    uint32_t when = 0;   // TechCond bits that must all hold to work it at all (invent, take up, practise)
    uint32_t invent = 0; // further bits needed only to work it out in the first place
    std::vector<std::pair<uint8_t, float>> boosts;
    std::vector<TechMod> effects;
    float rate = 0, spread = 0.05f, minpop = 0;
    bool start = false, major = false, stimulus = false;
};

constexpr int kMaxCommonTech = 64;   // group storage: one byte of proficiency each
constexpr int kMaxSpecialTech = 16;  // organization storage

class TechTable {
public:
    TechTable();                       // parses the compiled-in data (throws on a bad file)
    explicit TechTable(const std::string& text);
    size_t size() const { return defs_.size(); }
    const TechDef& operator[](size_t i) const { return defs_[i]; }
    int find(const std::string& key) const;   // -1 if none
    int common_count() const { return int(common_.size()); }
    int special_count() const { return int(special_.size()); }
    int common(int slot) const { return common_[size_t(slot)]; }    // tech id
    int special(int slot) const { return special_[size_t(slot)]; }
    // Handy ids (-1 if the data lacks them).
    int writing = -1, copper = -1, bronze = -1, iron = -1;

private:
    void parse(const std::string& text);
    std::vector<TechDef> defs_;
    std::vector<int> common_, special_;
};

const TechTable& techs();   // the game's table

// Scripts: each independent or stimulus invention of writing makes one; adoption adapts it.
enum ScriptKind : uint8_t { SK_WORD_SIGNS, SK_SYLLABARY, SK_ALPHABET, SK_COUNT };
const char* script_kind_name(uint8_t k);   // "word-signs"

struct Script {                 // 24 bytes, saved raw
    uint32_t parent = 0;        // script + 1 it was adapted from (0 = invented)
    uint32_t culture = 0;       // the people who made it
    uint32_t polity = 0;        // polity + 1 where it was made
    int32_t founded = 0;
    uint32_t event = 0;         // event + 1 of its invention or adoption
    uint8_t kind = SK_WORD_SIGNS;
    uint8_t stimulus = 0;       // invented after hearing of writing elsewhere
    uint16_t pad = 0;
};
static_assert(sizeof(Script) == 24, "Script must stay 24 bytes with no padding");

}  // namespace sim8
