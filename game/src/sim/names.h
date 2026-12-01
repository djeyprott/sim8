#pragma once
// Names for everything the simulation numbers: cultures, languages, language
// families, settlements and gods, each with what it means. Works on the
// simulation's data or on a snapshot's copies of it.
#include <cstdint>
#include <string>
#include <vector>

#include "sim/language.h"
#include "sim/simulation.h"

namespace sim8 {

class NameBook {
public:
    NameBook(const World& world, uint64_t seed, const std::vector<Culture>& cultures,
             const std::vector<Language>& languages, const std::vector<SoundChange>& changes,
             const std::vector<Settlement>& settlements, const std::vector<Religion>& religions);
    explicit NameBook(const Simulation& sim);

    std::string culture(uint32_t c, int32_t year = INT32_MAX) const;   // "Akhtu" (as said in that year)
    std::string culture_meaning(uint32_t c) const;   // "red people"
    std::string language(uint32_t l, int32_t year = INT32_MAX) const;   // named after the people it was born with
    std::string family(uint32_t l) const;            // "Nifanic"
    // A settlement's name as spoken by the given language, if that language descends from the one it
    // was named in; otherwise as its namers say it.
    std::string settlement(uint32_t s, uint32_t speaker = 0xFFFFFFFFu, int32_t year = INT32_MAX) const;
    std::string settlement_meaning(uint32_t s) const;
    std::string god(uint32_t religion, int32_t year = INT32_MAX) const;   // "Ombraf"
    std::string god_meaning(uint32_t religion) const;   // "sky father"
    bool descends(uint32_t language, uint32_t ancestor) const;
    const Lexicon& lexicon() const { return lex_; }

private:
    void god_concepts(uint32_t r, uint16_t& a, uint16_t& b) const;
    const World& world_;
    const std::vector<Culture>& cultures_;
    const std::vector<Language>& languages_;
    const std::vector<Settlement>& settlements_;
    const std::vector<Religion>& religions_;
    Lexicon lex_;
};

}  // namespace sim8
