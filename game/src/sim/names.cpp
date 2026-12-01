#include "sim/names.h"

#include <cctype>

namespace sim8 {

NameBook::NameBook(const World& world, uint64_t seed, const std::vector<Culture>& cultures,
                   const std::vector<Language>& languages, const std::vector<SoundChange>& changes,
                   const std::vector<Settlement>& settlements, const std::vector<Religion>& religions)
    : world_(world), cultures_(cultures), languages_(languages), settlements_(settlements), religions_(religions),
      lex_(seed, &languages, &changes) {}

NameBook::NameBook(const Simulation& sim)
    : NameBook(sim.world(), sim.state().seed, sim.state().cultures, sim.state().languages, sim.state().sound_changes,
               sim.state().settlements, sim.state().religions) {}

std::string NameBook::culture(uint32_t c, int32_t year) const {
    if (c >= cultures_.size()) return "?";
    const Culture& cu = cultures_[c];
    return lex_.name(cu.language, cu.name_a, cu.name_b, year);
}

std::string NameBook::culture_meaning(uint32_t c) const {
    if (c >= cultures_.size()) return "?";
    return lex_.meaning(cultures_[c].name_a, cultures_[c].name_b);
}

std::string NameBook::language(uint32_t l, int32_t year) const {
    if (l >= languages_.size()) return "?";
    const Language& lg = languages_[l];
    if (lg.parent == 0) return "Proto-" + family(l);
    if (lg.culture >= cultures_.size()) return "?";
    const Culture& cu = cultures_[lg.culture];
    return lex_.name(l, cu.name_a, cu.name_b, year);
}

std::string NameBook::family(uint32_t l) const {
    if (l >= languages_.size()) return "?";
    const uint32_t f = languages_[l].family;
    std::string s = spell(lex_.word(f, C_PEOPLE));
    if (!s.empty()) s[0] = char(std::toupper(static_cast<unsigned char>(s[0])));
    const char last = s.empty() ? 'a' : s.back();
    return s + (last == 'a' || last == 'e' || last == 'i' || last == 'o' || last == 'u' ? "nic" : "ic");
}

bool NameBook::descends(uint32_t l, uint32_t ancestor) const {
    for (uint32_t k = l; k < languages_.size();) {
        if (k == ancestor) return true;
        if (languages_[k].parent == 0) return false;
        k = languages_[k].parent - 1;
    }
    return false;
}

std::string NameBook::settlement(uint32_t s, uint32_t speaker, int32_t year) const {
    if (s >= settlements_.size()) return "?";
    const Settlement& st = settlements_[s];
    const uint32_t l = speaker < languages_.size() && descends(speaker, st.name_language) ? speaker : st.name_language;
    return lex_.name(l, st.name_a, st.name_b, year);
}

std::string NameBook::settlement_meaning(uint32_t s) const {
    if (s >= settlements_.size()) return "?";
    return lex_.meaning(settlements_[s].name_a, settlements_[s].name_b);
}

void NameBook::god_concepts(uint32_t r, uint16_t& a, uint16_t& b) const {
    const Religion& rl = religions_[r];
    a = rl.god_a;
    switch (rl.kind) {
        case RK_SPIRITS: b = C_SPIRIT; break;
        case RK_RIVER:
        case RK_EARTH: b = C_MOTHER; break;
        default: b = C_FATHER; break;
    }
}

std::string NameBook::god(uint32_t r, int32_t year) const {
    if (r >= religions_.size()) return "?";
    uint16_t a, b;
    god_concepts(r, a, b);
    const uint32_t c = religions_[r].culture;
    const uint32_t l = c < cultures_.size() ? cultures_[c].language : 0;
    return lex_.name(l, a, b, year);
}

std::string NameBook::god_meaning(uint32_t r) const {
    if (r >= religions_.size()) return "?";
    uint16_t a, b;
    god_concepts(r, a, b);
    return lex_.meaning(a, b);
}

}  // namespace sim8
