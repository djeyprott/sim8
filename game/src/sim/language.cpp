#include "sim/language.h"

#include <algorithm>
#include <cctype>

#include "core/rng.h"

#include <cstring>

namespace sim8 {

namespace {
const char* kGloss[C_COUNT] = {
    "water", "river", "sea", "lake", "hill", "mountain", "stone", "forest", "tree", "oak", "field", "meadow",
    "spring", "ford", "bay", "valley", "marsh", "island", "sand", "cave", "snow", "ice", "plain", "shore",
    "sun", "moon", "star", "sky", "earth", "fire", "wind", "rain", "thunder", "dawn",
    "red", "white", "black", "green", "yellow", "grey", "blue",
    "horse", "ox", "deer", "wolf", "bear", "eagle", "fish", "goat", "sheep", "boar", "snake", "crane", "seal",
    "lion", "elk",
    "great", "little", "old", "new", "high", "deep", "long", "bright", "dark", "holy", "good", "strong", "far",
    "cold", "warm", "wide", "swift",
    "people", "man", "woman", "mother", "father", "child", "elder", "kin", "home", "hearth", "town", "place",
    "house", "gate", "wall",
    "god", "spirit", "ancestor", "bread", "milk", "grain", "salt", "bone", "seed",
    "spear", "shield", "chief", "priest", "blood", "son", "daughter", "hand", "heart", "war", "peace",
};

bool is_vowel(char c) { return c == 'a' || c == 'e' || c == 'i' || c == 'o' || c == 'u'; }
bool is_front(char c) { return c == 'i' || c == 'e'; }

const char* kRuleNames[] = {
    "p > f",
    "k > ch before i and e",
    "p t k > b d g between vowels",
    "b d g > v th gh between vowels",
    "final vowels lost",
    "final consonants lost",
    "a > o",
    "o > u",
    "e > i",
    "u > o",
    "s > h at the start of words",
    "h lost",
    "consonant clusters simplified",
    "consonant clusters broken by e",
    "k > kh",
    "g > j before i and e",
    "w > v",
    "r > l",
    "l > r",
    "final m > n",
    "n > m before p and b",
    "t > s before i",
    "final b d g > p t k",
    "final i > e",
    "s > sh before i",
    "th > t",
    "sh > s",
    "z > r",
    "v > w",
    "h- before a first vowel",
};
constexpr int kRules = int(sizeof(kRuleNames) / sizeof(kRuleNames[0]));

std::string map_char(const std::string& w, char from, char to) {
    std::string r = w;
    for (char& c : r)
        if (c == from) c = to;
    return r;
}
}  // namespace

const char* concept_gloss(uint16_t c) { return c < C_COUNT ? kGloss[c] : "?"; }
int sound_change_count() { return kRules; }
const char* sound_change_name(uint16_t r) { return r < kRules ? kRuleNames[r] : "?"; }

std::string apply_sound_change(uint16_t rule, const std::string& w) {
    const size_t n = w.size();
    std::string r;
    r.reserve(n + 2);
    auto vowel_at = [&](size_t i) { return i < n && is_vowel(w[i]); };
    switch (rule) {
        case 0: return map_char(w, 'p', 'f');
        case 1:
            for (size_t i = 0; i < n; ++i) r += (w[i] == 'k' && i + 1 < n && is_front(w[i + 1])) ? 'C' : w[i];
            return r;
        case 2:
        case 3:
            for (size_t i = 0; i < n; ++i) {
                char c = w[i];
                if (i > 0 && vowel_at(i - 1) && vowel_at(i + 1)) {
                    if (rule == 2) c = c == 'p' ? 'b' : c == 't' ? 'd' : c == 'k' ? 'g' : c;
                    else c = c == 'b' ? 'v' : c == 'd' ? 'T' : c == 'g' ? 'G' : c;
                }
                r += c;
            }
            return r;
        case 4: {
            int vowels = 0;
            for (char c : w) vowels += is_vowel(c);
            if (n >= 3 && vowels >= 2 && is_vowel(w[n - 1])) return w.substr(0, n - 1);
            return w;
        }
        case 5:
            if (n >= 3 && !is_vowel(w[n - 1])) return w.substr(0, n - 1);
            return w;
        case 6: return map_char(w, 'a', 'o');
        case 7: return map_char(w, 'o', 'u');
        case 8: return map_char(w, 'e', 'i');
        case 9: return map_char(w, 'u', 'o');
        case 10:
            if (n > 1 && w[0] == 's') return "h" + w.substr(1);
            return w;
        case 11: {
            for (char c : w)
                if (c != 'h') r += c;
            return r.size() >= 2 ? r : w;
        }
        case 12:
            for (size_t i = 0; i < n; ++i) {
                if (i + 1 < n && !is_vowel(w[i]) && !is_vowel(w[i + 1])) continue;   // keep the second of a pair
                r += w[i];
            }
            return r.size() >= 2 ? r : w;
        case 13:
            for (size_t i = 0; i < n; ++i) {
                r += w[i];
                if (i + 1 < n && !is_vowel(w[i]) && !is_vowel(w[i + 1])) r += 'e';
            }
            return r;
        case 14: return map_char(w, 'k', 'X');
        case 15:
            for (size_t i = 0; i < n; ++i) r += (w[i] == 'g' && i + 1 < n && is_front(w[i + 1])) ? 'j' : w[i];
            return r;
        case 16: return map_char(w, 'w', 'v');
        case 17: return map_char(w, 'r', 'l');
        case 18: return map_char(w, 'l', 'r');
        case 19:
            if (n > 1 && w[n - 1] == 'm') return w.substr(0, n - 1) + "n";
            return w;
        case 20:
            for (size_t i = 0; i < n; ++i) r += (w[i] == 'n' && i + 1 < n && (w[i + 1] == 'p' || w[i + 1] == 'b')) ? 'm' : w[i];
            return r;
        case 21:
            for (size_t i = 0; i < n; ++i) r += (w[i] == 't' && i + 1 < n && w[i + 1] == 'i') ? 's' : w[i];
            return r;
        case 22:
            if (n > 1) {
                char c = w[n - 1];
                c = c == 'b' ? 'p' : c == 'd' ? 't' : c == 'g' ? 'k' : c;
                return w.substr(0, n - 1) + c;
            }
            return w;
        case 23:
            if (n > 1 && w[n - 1] == 'i') return w.substr(0, n - 1) + "e";
            return w;
        case 24:
            for (size_t i = 0; i < n; ++i) r += (w[i] == 's' && i + 1 < n && w[i + 1] == 'i') ? 'S' : w[i];
            return r;
        case 25: return map_char(w, 'T', 't');
        case 26: return map_char(w, 'S', 's');
        case 27: return map_char(w, 'z', 'r');
        case 28: return map_char(w, 'v', 'w');
        case 29:
            if (n > 1 && is_vowel(w[0])) return "h" + w;
            return w;
        default: return w;
    }
}

std::string spell(const std::string& p) {
    std::string s;
    for (char c : p) {
        switch (c) {
            case 'S': s += "sh"; break;
            case 'C': s += "ch"; break;
            case 'T': s += "th"; break;
            case 'X': s += "kh"; break;
            case 'G': s += "gh"; break;
            case 'N': s += "ng"; break;
            case 'j': s += "y"; break;
            default: s += c;
        }
    }
    return s;
}

Lexicon::Lexicon(uint64_t seed, const std::vector<Language>* langs, const std::vector<SoundChange>* changes)
    : seed_(seed), langs_(langs), changes_(changes) {
    by_language_.resize(langs_ ? langs_->size() : 0);
    if (changes_)
        for (size_t i = 0; i < changes_->size(); ++i) {
            const uint32_t l = (*changes_)[i].language;
            if (l < by_language_.size()) by_language_[l].push_back(uint32_t(i));
        }
}

uint32_t Lexicon::family(uint32_t language) const {
    return langs_ && language < langs_->size() ? (*langs_)[language].family : language;
}

std::string Lexicon::proto_root(uint32_t fam, uint16_t idea) const {
    // The proto-language's sound system, seeded by its family.
    Rng sys(seed_, SYS_LANGUAGE, fam, 0);
    static const char kCons[] = "ptkbdgmnslrhwjfvzSCTXN";
    std::string cons = "ptkms";
    if (sys.uniform() < 0.85) cons += 'n';
    for (const char* c = kCons + 6; *c; ++c)
        if (sys.uniform() < 0.45) cons += *c;
    std::string vow = "aiu";
    if (sys.uniform() < 0.8) vow += 'e';
    if (sys.uniform() < 0.8) vow += 'o';
    const double p_coda = 0.15 + 0.5 * sys.uniform();      // closed syllables
    const double p_onset2 = 0.25 * sys.uniform();           // two-consonant onsets
    const double p_bare = 0.15 * sys.uniform();             // vowel-initial syllables
    const double p_long = 0.2 + 0.4 * sys.uniform();        // three-syllable roots

    Rng rng(seed_, SYS_LANGUAGE, uint64_t(fam) * 4096 + idea, 1);
    int syllables = 1 + (rng.uniform() < 0.6 ? 1 : 0);   // two statements: the order of + operands is not fixed
    syllables += rng.uniform() < p_long * 0.3 ? 1 : 0;
    std::string codas;
    for (char c : cons)
        if (std::string("mnslrtkN").find(c) != std::string::npos) codas += c;
    std::string w;
    for (int s = 0; s < syllables; ++s) {
        if (!(s == 0 && rng.uniform() < p_bare)) {
            const char c = cons[rng.below(uint32_t(cons.size()))];
            w += c;
            // two-consonant onsets: a stop or f followed by r or l (tr-, kl-, fr-)
            if (std::string("ptkbdgf").find(c) != std::string::npos && rng.uniform() < p_onset2) {
                const char liquid = rng.uniform() < 0.5 ? 'r' : 'l';
                if (cons.find(liquid) != std::string::npos) w += liquid;
            }
        }
        w += vow[rng.below(uint32_t(vow.size()))];
        if (!codas.empty() && rng.uniform() < p_coda * (s + 1 == syllables ? 1.0 : 0.5))
            w += codas[rng.below(uint32_t(codas.size()))];
        if (s + 1 == syllables && w.size() < 3) ++syllables;   // no one-sound roots
    }
    return w;
}

std::vector<uint16_t> Lexicon::rules(uint32_t language, int32_t year) const {
    // The line from the proto-language down to this language; each ancestor contributes the
    // changes it picked up before its daughter split off.
    std::vector<uint32_t> line;
    for (uint32_t l = language; langs_ && l < langs_->size();) {
        line.push_back(l);
        const uint32_t p = (*langs_)[l].parent;
        if (p == 0) break;
        l = p - 1;
    }
    std::vector<uint16_t> out;
    for (size_t k = line.size(); k-- > 0;) {
        const uint32_t l = line[k];
        const int32_t until = k == 0 ? year : (*langs_)[line[k - 1]].founded;
        if (l < by_language_.size())
            for (uint32_t i : by_language_[l]) {
                const SoundChange& sc = (*changes_)[i];
                if (sc.year < until) out.push_back(sc.rule);
            }
    }
    return out;
}

std::string Lexicon::word(uint32_t language, uint16_t idea, int32_t year) const {
    std::string w = proto_root(family(language), idea);
    for (uint16_t r : rules(language, year)) w = apply_sound_change(r, w);
    return w;
}

std::string Lexicon::name(uint32_t language, uint16_t a, uint16_t b, int32_t year) const {
    return spell_name(name_sounds(language, a, b, year));
}

std::string spell_name(const std::string& sounds) {
    std::string s = spell(sounds);
    if (!s.empty()) s[0] = char(std::toupper(static_cast<unsigned char>(s[0])));
    return s;
}

std::vector<uint16_t> Lexicon::rules_between(uint32_t language, int32_t from, int32_t to) const {
    const std::vector<uint16_t> all = rules(language, to), before = rules(language, from);
    // (the changes before `from` lead the list: the same line of ancestors, cut earlier)
    size_t k = 0;
    while (k < before.size() && k < all.size() && before[k] == all[k]) ++k;
    return std::vector<uint16_t>(all.begin() + std::ptrdiff_t(k), all.end());
}

const Phonology& Lexicon::phonology(uint32_t language, int32_t year) const {
    const uint64_t key = uint64_t(language) << 32 | uint32_t(rules(language, year).size());
    for (const auto& [k, ph] : phon_cache_)
        if (k == key) return ph;
    // Its words for the first hundred ideas show what it says.
    Phonology ph;
    int vowels[128] = {};
    for (uint16_t idea = 0; idea < std::min<uint16_t>(100, C_COUNT); ++idea) {
        const std::string w = word(language, idea, year);
        for (size_t i = 0; i < w.size(); ++i) {
            const char c = w[i];
            if (ph.sounds.find(c) == std::string::npos) ph.sounds += c;
            if (is_vowel(c)) ++vowels[size_t(uint8_t(c)) & 127];
            else if (i + 1 < w.size() && !is_vowel(w[i + 1])) ph.clusters = true;
            else if (i + 1 == w.size()) ph.codas = true;
        }
    }
    int best = 0;
    for (char v : std::string("aeiou"))
        if (vowels[size_t(v)] > best) { best = vowels[size_t(v)]; ph.vowel = v; }
    phon_cache_.push_back({key, ph});
    if (phon_cache_.size() > 4096) phon_cache_.erase(phon_cache_.begin(), phon_cache_.begin() + 2048);
    for (const auto& [k, p] : phon_cache_)
        if (k == key) return p;
    return phon_cache_.back().second;
}

namespace {
// Where and how a consonant is made, for finding a language's nearest sound to one it lacks.
struct Feat { int place, manner, voiced; };   // place: 0 lips, 1 teeth, 2 palate, 3 velum, 4 throat;
                                              // manner: 0 stop, 1 nasal, 2 fricative, 3 affricate, 4 approximant
bool feat_of(char c, Feat& f) {
    switch (c) {
        case 'p': f = {0, 0, 0}; return true; case 'b': f = {0, 0, 1}; return true; case 'm': f = {0, 1, 1}; return true;
        case 'f': f = {0, 2, 0}; return true; case 'v': f = {0, 2, 1}; return true; case 'w': f = {0, 4, 1}; return true;
        case 't': f = {1, 0, 0}; return true; case 'd': f = {1, 0, 1}; return true; case 'n': f = {1, 1, 1}; return true;
        case 's': f = {1, 2, 0}; return true; case 'z': f = {1, 2, 1}; return true; case 'T': f = {1, 2, 0}; return true;
        case 'l': f = {1, 4, 1}; return true; case 'r': f = {1, 4, 1}; return true;
        case 'S': f = {2, 2, 0}; return true; case 'C': f = {2, 3, 0}; return true; case 'j': f = {2, 4, 1}; return true;
        case 'k': f = {3, 0, 0}; return true; case 'g': f = {3, 0, 1}; return true; case 'N': f = {3, 1, 1}; return true;
        case 'X': f = {3, 2, 0}; return true; case 'G': f = {3, 2, 1}; return true;
        case 'h': f = {4, 2, 0}; return true;
        default: return false;
    }
}
int vowel_dist(char a, char b) {
    static const char* order = "ieaou";   // front to back, high to low and round
    const char* pa = std::strchr(order, a);
    const char* pb = std::strchr(order, b);
    if (!pa || !pb) return 9;
    return std::abs(int(pa - order) - int(pb - order));
}
char nearest(char c, const std::string& sounds) {
    if (sounds.find(c) != std::string::npos) return c;
    char best = 0;
    int bd = 1 << 20;
    if (is_vowel(c)) {
        for (char s : sounds)
            if (is_vowel(s) && vowel_dist(c, s) < bd) { bd = vowel_dist(c, s); best = s; }
        return best ? best : c;
    }
    Feat f;
    if (!feat_of(c, f)) return c;
    for (char s : sounds) {
        Feat g;
        if (is_vowel(s) || !feat_of(s, g)) continue;
        const int d = 3 * std::abs(f.place - g.place) + 2 * (f.manner != g.manner) + (f.voiced != g.voiced);
        if (d < bd) { bd = d; best = s; }
    }
    return best ? best : c;
}
}  // namespace

std::string borrow(const std::string& sounds, const Phonology& into) {
    std::string w;
    for (char c : sounds) w += nearest(c, into.sounds);
    std::string r;
    for (size_t i = 0; i < w.size(); ++i) {
        r += w[i];
        if (!into.clusters && !is_vowel(w[i]) && i + 1 < w.size() && !is_vowel(w[i + 1])) r += into.vowel;
    }
    if (!into.codas && !r.empty() && !is_vowel(r.back())) r += into.vowel;
    return r;
}

std::string Lexicon::name_sounds(uint32_t language, uint16_t a, uint16_t b, int32_t year) const {
    std::string w1 = word(language, a, year);
    std::string w = w1;
    if (b < C_COUNT) {
        std::string w2 = word(language, b, year);
        if (w1.size() + w2.size() > 8) w1 = w1.substr(0, std::max<size_t>(2, 8 - std::min<size_t>(w2.size(), 5)));
        if (w2.size() > 5) w2 = w2.substr(0, 5);
        w = w1 + w2;
    } else if (w1.size() < 4) {
        w = w1 + word(language, C_PEOPLE, year).substr(0, 2);   // a short name takes a people-suffix
    }
    return w;
}

std::string Lexicon::meaning(uint16_t a, uint16_t b) const {
    std::string m = concept_gloss(a);
    if (b < C_COUNT) m += std::string(" ") + concept_gloss(b);
    return m;
}

}  // namespace sim8
