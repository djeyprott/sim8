#include <cstdlib>
#include "sim/names.h"

#include <algorithm>
#include <cctype>

namespace sim8 {

NameBook::NameBook(const World& world, uint64_t seed, const std::vector<Culture>& cultures,
                   const std::vector<Language>& languages, const std::vector<SoundChange>& changes,
                   const std::vector<Settlement>& settlements, const std::vector<Religion>& religions)
    : world_(world), cultures_(cultures), languages_(languages), settlements_(settlements), religions_(religions),
      lex_(seed, &languages, &changes) {}

NameBook::NameBook(const Simulation& sim)
    : NameBook(sim.world(), sim.state().seed, sim.state().cultures, sim.state().languages, sim.state().sound_changes,
               sim.state().settlements, sim.state().religions) {
    set_powers(&sim.state().polities, &sim.state().figures, &sim.state().orgs);
    set_events(&sim.state().events);
    set_traits(&sim.state().culture_traits);
    set_name_layers(&sim.state().name_layers);
}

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

std::string NameBook::town_sounds(uint32_t s, int32_t year, uint32_t& language, size_t limit) const {
    const Settlement& st = settlements_[s];
    // The last time its name passed into another tongue, by then (among the first `limit` such changes).
    const NameLayer* last = nullptr;
    size_t at = 0;
    if (layers_)
        for (size_t k = 0; k < std::min(limit, layers_->size()); ++k) {
            const NameLayer& nl = (*layers_)[k];
            if (nl.settlement == s && nl.year <= year) { last = &nl; at = k; }
        }
    if (!last) {
        language = st.name_language;
        return lex_.name_sounds(st.name_language, st.name_a, st.name_b, year);
    }
    // As the people before them said it then, taken into their tongue, and changed with it since.
    uint32_t before = 0;
    std::string w = town_sounds(s, last->year, before, at);
    language = last->language;
    w = borrow(w, lex_.phonology(language, last->year));
    for (uint16_t r : lex_.rules_between(language, last->year, year)) w = apply_sound_change(r, w);
    return w;
}

std::string NameBook::settlement(uint32_t s, uint32_t speaker, int32_t year) const {
    if (s >= settlements_.size()) return "?";
    uint32_t own = 0;
    const std::string w = town_sounds(s, year, own, SIZE_MAX);
    // Its own people's name for it; a speaker of their tongue or one descended from it says it as they do, with his
    // own tongue's later changes; a stranger says it as his tongue takes in foreign words.
    if (speaker >= languages_.size() || speaker == own) return spell_name(w);
    if (descends(speaker, own)) {
        const NameLayer* last = nullptr;
        if (layers_)
            for (const NameLayer& nl : *layers_)
                if (nl.settlement == s && nl.year <= year) last = &nl;
        if (!last) return lex_.name(speaker, settlements_[s].name_a, settlements_[s].name_b, year);
        return spell_name(w);   // (a borrowed name in the parent tongue: close enough)
    }
    return spell_name(borrow(w, lex_.phonology(speaker, year)));
}

std::string NameBook::culture_as(uint32_t c, uint32_t speaker, int32_t year) const {
    if (c >= cultures_.size()) return "?";
    const Culture& cu = cultures_[c];
    if (speaker >= languages_.size() || descends(speaker, cu.language) || descends(cu.language, speaker)) return culture(c, year);
    return spell_name(borrow(lex_.name_sounds(cu.language, cu.name_a, cu.name_b, year), lex_.phonology(speaker, year)));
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

std::string NameBook::faith(uint32_t r, int32_t year) const {
    if (r >= religions_.size()) return "?";
    const Religion& rl = religions_[r];
    if (!(rl.flags & RF_FOUNDED)) return "the worship of " + god(r, year);
    const uint32_t l = rl.culture < cultures_.size() ? cultures_[rl.culture].language : 0;
    return "the " + lex_.name(l, rl.name_a, rl.name_b, year) + " faith";
}

std::string NameBook::faith_meaning(uint32_t r) const {
    if (r >= religions_.size() || !(religions_[r].flags & RF_FOUNDED)) return "";
    return lex_.meaning(religions_[r].name_a, religions_[r].name_b);
}

std::string NameBook::lineage(uint32_t r) const {
    if (r >= religions_.size()) return "";
    const Religion& rl = religions_[r];
    if (!rl.parent || !(rl.flags & (RF_HERESY | RF_SCHISM))) return "";
    const std::string from = faith(rl.parent - 1);
    if (rl.flags & RF_SCHISM) return "a church broken away from " + from;
    if (rl.flags & RF_REFORM) return "a reform of " + from;
    return "a heresy of " + from;
}

std::string NameBook::creed(uint32_t r, int most) const {
    if (r >= religions_.size()) return "?";
    const Religion& rl = religions_[r];
    int idx[kDoctrines];
    for (int d = 0; d < kDoctrines; ++d) idx[d] = d;
    std::stable_sort(idx, idx + kDoctrines, [&](int x, int y) { return std::abs(rl.doctrine[x]) > std::abs(rl.doctrine[y]); });
    std::string out;
    for (int k = 0; k < most && k < kDoctrines; ++k) {
        if (std::abs(rl.doctrine[idx[k]]) < 20) break;
        out += (out.empty() ? "" : ", ") + std::string(doctrine_name(idx[k], rl.doctrine[idx[k]] > 0));
    }
    return out.empty() ? "no strong teachings" : out;
}

std::string NameBook::god_meaning(uint32_t r) const {
    if (r >= religions_.size()) return "?";
    uint16_t a, b;
    god_concepts(r, a, b);
    return lex_.meaning(a, b);
}

namespace {
const char* kRoman[] = {"", "", " II", " III", " IV", " V", " VI", " VII", " VIII", " IX", " X", " XI", " XII"};
}

std::string NameBook::polity_short(uint32_t p, int32_t year) const {
    if (!polities_ || p >= polities_->size()) return "?";
    const Polity& po = (*polities_)[p];
    const uint32_t speaker = po.culture < cultures_.size() ? cultures_[po.culture].language : 0xFFFFFFFFu;
    return settlement(po.name_settlement, speaker, year);
}

int NameBook::polity_level(uint32_t p, int32_t year) const {
    if (!polities_ || p >= polities_->size()) return 1;
    const Polity& po = (*polities_)[p];
    if (year == INT32_MAX || !events_) return po.level;
    if (levels_for_ != events_->size() || levels_.size() != polities_->size()) {
        levels_.assign(polities_->size(), {});
        for (const Event& e : *events_)
            if (e.type == EV_POLITY_LEVEL && e.culture2 < levels_.size()) {
                auto& v = levels_[e.culture2];
                if (v.empty()) v.push_back({INT32_MIN, int8_t(e.amount2)});   // the level it began with
                v.push_back({e.year, int8_t(e.amount)});
            }
        levels_for_ = events_->size();
    }
    const auto& v = levels_[p];
    if (v.empty()) return po.level;
    int lv = v[0].second;
    for (const auto& [y, l] : v)
        if (y <= year) lv = l;
    return lv;
}

std::string NameBook::polity_title(uint32_t p, int32_t year) const {
    if (!polities_ || p >= polities_->size()) return "polity";
    const Polity& po = (*polities_)[p];
    const int lv = polity_level(p, year);
    if (po.flags & PF_NOMAD) return "confederation";
    if (lv >= 3 && po.cells >= 40 && year == INT32_MAX) return "empire";
    if (lv >= 2) return "kingdom";
    return "chiefdom";
}

std::string NameBook::polity(uint32_t p, int32_t year) const {
    if (!polities_ || p >= polities_->size()) return "?";
    const std::string t = polity_title(p, year);
    if (t == "empire" || t == "confederation") return "the " + polity_short(p, year) + " " + t;
    return "the " + t + " of " + polity_short(p, year);
}

std::string NameBook::figure(uint32_t f, int32_t year) const {
    if (!figures_ || f >= figures_->size()) return "?";
    const Figure& fg = (*figures_)[f];
    const uint32_t l = fg.culture < cultures_.size() ? cultures_[fg.culture].language : 0;
    std::string s = lex_.name(l, fg.name_a, fg.name_b, std::min(year, fg.born + 20));
    if (fg.regnal < 13) s += kRoman[fg.regnal];
    if (fg.epithet != EP_NONE && (year == INT32_MAX || (fg.died != kAlive && year >= fg.died))) s += std::string(" ") + epithet_name(fg.epithet);
    return s;
}

std::string NameBook::figure_meaning(uint32_t f) const {
    if (!figures_ || f >= figures_->size()) return "?";
    return lex_.meaning((*figures_)[f].name_a, (*figures_)[f].name_b);
}

std::string NameBook::organization(uint32_t o, int32_t year) const {
    if (!orgs_ || o >= orgs_->size()) return "?";
    const Organization& og = (*orgs_)[o];
    const uint32_t l = og.culture < cultures_.size() ? cultures_[og.culture].language : 0;
    const std::string n = lex_.name(l, og.name_a, og.name_b, year);
    switch (og.kind) {
        case OK_ROYAL_HOUSE:
        case OK_NOBLE_HOUSE: return "the house of " + n;
        case OK_WARRIOR_BAND: return "the " + n + " warband";
        case OK_PRIESTHOOD: return "the " + n + " priesthood";
        case OK_SCRIBES:
            if (og.hq && og.hq <= settlements_.size()) return "the scribes of " + settlement(og.hq - 1, og.culture, year);
            return "the scribes";
        case OK_SECT: {
            // Named for its founder, as the founder was called: the name does not drift with the language.
            int32_t when = std::min(year, og.founded);
            if (figures_ && og.founder && og.founder <= figures_->size()) when = std::min(year, (*figures_)[og.founder - 1].born + 20);
            return "the followers of " + lex_.name(l, og.name_a, C_COUNT, when);
        }
        case OK_HOUSEHOLD: return "the household of " + n;
        case OK_REBELS: return "the " + n + " rebels";
        case OK_MERCHANTS: return "the merchant house of " + n;
        case OK_MERCENARIES: return "the free company of " + n;
        case OK_TRIBE: return "the tribe of " + n;
        case OK_ABOLITIONISTS: return "the society of " + n + " against slavery";
        default: return n;
    }
}

std::string NameBook::figure_full(uint32_t f) const {
    // Naming customs: a father's (or mother's) name where descent counts; a house name where kin does.
    if (!figures_ || f >= figures_->size()) return "?";
    const Figure& fg = (*figures_)[f];
    std::string s = figure(f);
    const float* t = traits_ && size_t(fg.culture + 1) * kTraits <= traits_->size() ? &(*traits_)[size_t(fg.culture) * kTraits] : nullptr;
    const bool matri = t && t[T_DESCENT] < -0.3f;
    const uint32_t parent = matri ? fg.mother : fg.father;
    if (parent && (!t || t[T_KINSHIP] < 0.4f)) s += std::string(fg.sex ? ", daughter of " : ", son of ") + figure(parent - 1);
    else if (fg.house && orgs_ && fg.house - 1 < orgs_->size()) s += ", of " + organization(fg.house - 1);
    return s;
}

}  // namespace sim8
