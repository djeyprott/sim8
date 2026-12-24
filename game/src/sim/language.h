#pragma once
// Languages: sounds, words for concepts, regular sound changes, and names with meanings
// (design doc: "Language").
//
// Nothing here stores vocabularies. A language is its lineage: a proto-language
// (with a seeded sound system that coins a root for every concept) and the sound
// changes each language in the line picked up, with the year they arrived. A word
// is the proto root run through every rule along the line, in order. So daughter
// languages are systematically related, and every name changes when its language does.
#include <cstdint>
#include <string>
#include <vector>

namespace sim8 {

struct Language {          // 24 bytes, no padding
    uint32_t parent = 0;   // index + 1, 0 = a proto-language
    uint32_t family = 0;   // index of the proto-language at the root of the line
    uint32_t culture = 0;  // the culture it was born with (names it: "the language of the X")
    int32_t founded = 0;
    float speakers = 0, peak = 0;
};

struct SoundChange {       // 12 bytes, no padding
    uint32_t language = 0;
    int32_t year = 0;
    uint16_t rule = 0;
    uint16_t pad = 0;
};

enum Concept : uint16_t {
    // landscape
    C_WATER, C_RIVER, C_SEA, C_LAKE, C_HILL, C_MOUNTAIN, C_STONE, C_FOREST, C_TREE, C_OAK, C_FIELD, C_MEADOW,
    C_SPRING, C_FORD, C_BAY, C_VALLEY, C_MARSH, C_ISLAND, C_SAND, C_CAVE, C_SNOW, C_ICE, C_PLAIN, C_SHORE,
    // sky
    C_SUN, C_MOON, C_STAR, C_SKY, C_EARTH, C_FIRE, C_WIND, C_RAIN, C_THUNDER, C_DAWN,
    // colours
    C_RED, C_WHITE, C_BLACK, C_GREEN, C_YELLOW, C_GREY, C_BLUE,
    // animals
    C_HORSE, C_OX, C_DEER, C_WOLF, C_BEAR, C_EAGLE, C_FISH, C_GOAT, C_SHEEP, C_BOAR, C_SNAKE, C_CRANE, C_SEAL,
    C_LION, C_ELK,
    // qualities
    C_BIG, C_SMALL, C_OLD, C_NEW, C_HIGH, C_DEEP, C_LONG, C_BRIGHT, C_DARK, C_HOLY, C_GOOD, C_STRONG, C_FAR,
    C_COLD, C_WARM, C_WIDE, C_SWIFT,
    // people and places
    C_PEOPLE, C_MAN, C_WOMAN, C_MOTHER, C_FATHER, C_CHILD, C_ELDER, C_KIN, C_HOME, C_HEARTH, C_TOWN, C_PLACE,
    C_HOUSE, C_GATE, C_WALL,
    // the divine and the made
    C_GOD, C_SPIRIT, C_ANCESTOR, C_BREAD, C_MILK, C_GRAIN, C_SALT, C_BONE, C_SEED,
    // power and kin (Phase 6)
    C_SPEAR, C_SHIELD, C_CHIEF, C_PRIEST, C_BLOOD, C_SON, C_DAUGHTER, C_HAND, C_HEART, C_WAR, C_PEACE,
    C_COUNT
};
const char* concept_gloss(uint16_t c);   // English meaning ("red", "ford")

// The rule catalogue (regular sound changes).
int sound_change_count();
const char* sound_change_name(uint16_t rule);   // "p > f", "final vowels lost"

// Read-only view of the language data (the simulation's, or a snapshot's) that can spell words.
// What sounds a language has and how it puts them together, as found in its own words (for borrowing names).
struct Phonology {
    std::string sounds;         // the phonemes its words use
    bool clusters = false;      // two consonants together
    bool codas = false;         // a word may end in a consonant
    char vowel = 'a';           // its commonest vowel (the one it slips between consonants it cannot say together)
};

class Lexicon {
public:
    Lexicon(uint64_t seed, const std::vector<Language>* langs, const std::vector<SoundChange>* changes);
    // The word for a concept (idea) in a language as spoken in `year` (sound changes after it are ignored).
    std::string word(uint32_t language, uint16_t idea, int32_t year = INT32_MAX) const;
    // A compound name ("Akhtuvan") of up to two concepts, capitalised.
    std::string name(uint32_t language, uint16_t a, uint16_t b, int32_t year = INT32_MAX) const;
    std::string meaning(uint16_t a, uint16_t b) const;   // "red ford"
    // The same before spelling: one char per sound (see spell()).
    std::string name_sounds(uint32_t language, uint16_t a, uint16_t b, int32_t year = INT32_MAX) const;
    // Sound changes the language took up from `from` (inclusive) to `to` (exclusive), in order.
    std::vector<uint16_t> rules_between(uint32_t language, int32_t from, int32_t to) const;
    const Phonology& phonology(uint32_t language, int32_t year) const;   // (cached)
    std::vector<uint16_t> rules(uint32_t language, int32_t year = INT32_MAX) const;   // in the order applied
    uint32_t family(uint32_t language) const;

private:
    std::string proto_root(uint32_t family, uint16_t idea) const;
    uint64_t seed_;
    const std::vector<Language>* langs_;
    const std::vector<SoundChange>* changes_;
    std::vector<std::vector<uint32_t>> by_language_;   // indices into changes_, per language
    mutable std::vector<std::pair<uint64_t, Phonology>> phon_cache_;   // (language << 32 | rules applied, its phonology)
};

// A foreign word as a language takes it in: each sound it lacks becomes its nearest own sound, and consonants it
// cannot say together, or at a word's end, get its commonest vowel slipped in (Latin Londinium, Arabic Iflatun).
std::string borrow(const std::string& sounds, const Phonology& into);
// Spelled and capitalised, as names are written.
std::string spell_name(const std::string& sounds);

// Phoneme strings use one char per sound; this spells them in Latin letters (S = sh, C = ch...).
std::string spell(const std::string& phonemes);
// Apply one rule from the catalogue to a phoneme string (exposed for tests).
std::string apply_sound_change(uint16_t rule, const std::string& word);

}  // namespace sim8
