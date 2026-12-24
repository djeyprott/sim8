#pragma once
// Names for everything the simulation numbers: cultures, languages, language
// families, settlements and gods, each with what it means. Works on the
// simulation's data or on a snapshot's copies of it.
#include <cstdint>
#include <string>
#include <vector>

#include "sim/events.h"
#include "sim/language.h"
#include "sim/polity.h"
#include "sim/simulation.h"

namespace sim8 {

class NameBook {
public:
    NameBook(const World& world, uint64_t seed, const std::vector<Culture>& cultures,
             const std::vector<Language>& languages, const std::vector<SoundChange>& changes,
             const std::vector<Settlement>& settlements, const std::vector<Religion>& religions);
    explicit NameBook(const Simulation& sim);
    // The chronicle, so a polity's title can be given as it was in a year (chiefdom, kingdom...).
    void set_events(const std::vector<Event>* events) { events_ = events; }
    // Polities, figures and organizations (Phase 6); without them their names read "?".
    void set_powers(const std::vector<Polity>* polities, const std::vector<Figure>* figures,
                    const std::vector<Organization>* orgs) {
        polities_ = polities;
        figures_ = figures;
        orgs_ = orgs;
    }

    std::string culture(uint32_t c, int32_t year = INT32_MAX) const;   // "Akhtu" (as said in that year)
    std::string culture_meaning(uint32_t c) const;   // "red people"
    std::string language(uint32_t l, int32_t year = INT32_MAX) const;   // named after the people it was born with
    std::string family(uint32_t l) const;            // "Nifanic"
    // A settlement's name as spoken by the given language, if that language descends from the one it
    // was named in; otherwise as its namers say it.
    std::string settlement(uint32_t s, uint32_t speaker = 0xFFFFFFFFu, int32_t year = INT32_MAX) const;
    std::string settlement_meaning(uint32_t s) const;
    // A people's name as another people says it (their own name, taken into the speaker's tongue): what the
    // neighbours call them. The speaker is a language.
    std::string culture_as(uint32_t c, uint32_t speaker, int32_t year = INT32_MAX) const;
    // Towns whose names passed into another language (the simulation's record of them).
    void set_name_layers(const std::vector<NameLayer>* layers) { layers_ = layers; }
    std::string god(uint32_t religion, int32_t year = INT32_MAX) const;   // "Ombraf"
    std::string god_meaning(uint32_t religion) const;   // "sky father"
    // A religion's name: a founded faith's own ("Akhtuvan", "holy dawn"), a folk religion's after its god.
    std::string faith(uint32_t religion, int32_t year = INT32_MAX) const;   // "the Akhtuvan faith" / "the worship of Ombraf"
    std::string faith_meaning(uint32_t religion) const;                     // "holy dawn" (founded faiths)
    std::string creed(uint32_t religion, int most = 3) const;              // its strongest doctrines: "one god, holy war"
    std::string lineage(uint32_t religion) const;                           // "a heresy of the Pipu faith" / "" for a new faith
    bool descends(uint32_t language, uint32_t ancestor) const;
    std::string polity(uint32_t p, int32_t year = INT32_MAX) const;        // "the kingdom of Tikhshon"
    std::string polity_short(uint32_t p, int32_t year = INT32_MAX) const;  // "Tikhshon"
    std::string polity_title(uint32_t p, int32_t year = INT32_MAX) const;  // "kingdom"
    int polity_level(uint32_t p, int32_t year = INT32_MAX) const;         // tiers of rule then
    std::string figure(uint32_t f, int32_t year = INT32_MAX) const;        // "Ulfar II the Conqueror"
    std::string figure_meaning(uint32_t f) const;                          // "wolf spear"
    std::string figure_full(uint32_t f) const;   // with their people's naming custom: "Ulfar, son of Bram"
    void set_traits(const std::vector<float>* traits) { traits_ = traits; }
    std::string organization(uint32_t o, int32_t year = INT32_MAX) const;  // "the house of Ulfar"
    const Lexicon& lexicon() const { return lex_; }

private:
    void god_concepts(uint32_t r, uint16_t& a, uint16_t& b) const;
    // A town's name in sounds, as its own people said it in `year`, and the language that was.
    std::string town_sounds(uint32_t s, int32_t year, uint32_t& language, size_t limit) const;
    const std::vector<NameLayer>* layers_ = nullptr;
    const World& world_;
    const std::vector<Culture>& cultures_;
    const std::vector<Language>& languages_;
    const std::vector<Settlement>& settlements_;
    const std::vector<Religion>& religions_;
    const std::vector<Polity>* polities_ = nullptr;
    const std::vector<Figure>* figures_ = nullptr;
    const std::vector<Organization>* orgs_ = nullptr;
    const std::vector<Event>* events_ = nullptr;
    const std::vector<float>* traits_ = nullptr;
    mutable std::vector<std::vector<std::pair<int32_t, int8_t>>> levels_;   // per polity: (year, new level), from the chronicle
    mutable size_t levels_for_ = 0;
    Lexicon lex_;
};

}  // namespace sim8
