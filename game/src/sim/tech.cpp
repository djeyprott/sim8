#include "sim/tech.h"

#include <cstdlib>
#include <sstream>
#include <stdexcept>

namespace sim8 {

namespace {
const unsigned char kTechData[] = {
#include "tech_data.inc"
    0};

const char* kCondNames[TCN_COUNT] = {"settled", "farming", "herding", "herds", "horse", "coast", "river",
                                     "waterside", "dry", "rugged", "forest", "town", "dense", "copper", "tin",
                                     "iron", "ruled", "kingdom", "state", "producers", "raided", "drought"};
const char* kEffectKeys[TE_COUNT] = {"farm", "herd", "stores", "raid", "defence", "war", "sea", "reach", "admin", "income"};
const char* kEffectNames[TE_COUNT] = {"farm yields", "herd yields", "food stores", "raiding",  "defence",
                                      "war",         "sea crossings", "reach",   "administration", "income"};

int cond_index(const std::string& s) {
    for (int i = 0; i < TCN_COUNT; ++i)
        if (s == kCondNames[i]) return i;
    return -1;
}
}  // namespace

const char* tech_cond_name(int c) { return c >= 0 && c < TCN_COUNT ? kCondNames[c] : "?"; }
const char* tech_effect_name(int e) { return e >= 0 && e < TE_COUNT ? kEffectNames[e] : "?"; }
const char* script_kind_name(uint8_t k) {
    switch (k) {
        case SK_WORD_SIGNS: return "word-signs";
        case SK_SYLLABARY: return "a syllabary";
        case SK_ALPHABET: return "an alphabet";
        default: return "?";
    }
}

TechTable::TechTable() : TechTable(std::string(reinterpret_cast<const char*>(kTechData))) {}
TechTable::TechTable(const std::string& text) { parse(text); }

int TechTable::find(const std::string& key) const {
    for (size_t i = 0; i < defs_.size(); ++i)
        if (defs_[i].key == key) return int(i);
    return -1;
}

void TechTable::parse(const std::string& text) {
    struct Pending { size_t tech; std::string needs; int line; bool takes = false; };
    std::vector<Pending> pending;
    std::istringstream in(text);
    std::string line;
    int ln = 0;
    auto fail = [&](const std::string& why) {
        throw std::runtime_error("technologies.txt line " + std::to_string(ln) + ": " + why);
    };
    while (std::getline(in, line)) {
        ++ln;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.resize(hash);
        std::istringstream ls(line);
        std::string key;
        if (!(ls >> key)) continue;
        std::string rest;
        std::getline(ls, rest);
        const size_t b = rest.find_first_not_of(" \t");
        rest = b == std::string::npos ? std::string() : rest.substr(b);
        if (key == "tech") {
            if (rest.empty()) fail("tech needs an id");
            TechDef d;
            d.key = rest;
            d.name = rest;
            defs_.push_back(d);
            continue;
        }
        if (defs_.empty()) fail("field before any tech");
        TechDef& d = defs_.back();
        std::istringstream rs(rest);
        if (key == "name") d.name = rest;
        else if (key == "category") d.category = rest;
        else if (key == "held") {
            if (rest == "common") d.holder = TH_COMMON;
            else if (rest == "priests") d.holder = TH_PRIESTS;
            else if (rest == "scribes") d.holder = TH_SCRIBES;
            else fail("unknown holder " + rest);
        } else if (key == "needs") pending.push_back({defs_.size() - 1, rest, ln});
        else if (key == "takes") {
            pending.push_back({defs_.size() - 1, rest, ln, true});
            d.own_takes = true;
        }
        else if (key == "when" || key == "invent") {
            std::string c;
            while (rs >> c) {
                const int i = cond_index(c);
                if (i < 0 || i >= TCN_RAIDED) fail("unknown condition " + c);
                (key == "when" ? d.when : d.invent) |= 1u << i;
            }
        } else if (key == "boost") {
            std::string c;
            float f = 1;
            if (!(rs >> c >> f)) fail("boost needs a condition and a factor");
            const int i = cond_index(c);
            if (i < 0) fail("unknown condition " + c);
            d.boosts.push_back({uint8_t(i), f});
        } else if (key == "effect") {
            std::string what, where;
            float v = 0;
            if (!(rs >> what >> v)) fail("effect needs a kind and a value");
            TechMod m;
            m.value = v;
            int k = -1;
            for (int i = 0; i < TE_COUNT; ++i)
                if (what == kEffectKeys[i]) k = i;
            if (k < 0) fail("unknown effect " + what);
            m.what = uint8_t(k);
            if (rs >> where) {
                const int i = cond_index(where);
                if (i < 0) fail("unknown condition " + where);
                m.where = int8_t(i);
            }
            d.effects.push_back(m);
        } else if (key == "rate") d.rate = std::strtof(rest.c_str(), nullptr);
        else if (key == "spread") d.spread = std::strtof(rest.c_str(), nullptr);
        else if (key == "minpop") d.minpop = std::strtof(rest.c_str(), nullptr);
        else if (key == "start") d.start = true;
        else if (key == "major") d.major = true;
        else if (key == "stimulus") d.stimulus = true;
        else fail("unknown field " + key);
    }
    for (const Pending& p : pending) {
        ln = p.line;
        std::istringstream ns(p.needs);
        std::vector<int> group;
        std::string w;
        auto flush = [&] {
            if (!group.empty()) (p.takes ? defs_[p.tech].takes : defs_[p.tech].needs).push_back(group);
            group.clear();
        };
        while (ns >> w) {
            if (w == "|") { flush(); continue; }
            const int t = find(w);
            if (t < 0) fail("unknown prerequisite " + w);
            group.push_back(t);
        }
        flush();
    }
    for (size_t i = 0; i < defs_.size(); ++i) {
        TechDef& d = defs_[i];
        if (d.holder == TH_COMMON) {
            d.slot = int(common_.size());
            common_.push_back(int(i));
        } else {
            d.slot = int(special_.size());
            special_.push_back(int(i));
        }
    }
    for (TechDef& d : defs_) {
        auto masks = [&](const std::vector<std::vector<int>>& alts, std::vector<std::pair<uint64_t, uint32_t>>& out) {
            for (const auto& all : alts) {
                uint64_t cm = 0;
                uint32_t sm = 0;
                for (int id : all) {
                    if (defs_[size_t(id)].holder == TH_COMMON) cm |= 1ull << defs_[size_t(id)].slot;
                    else sm |= 1u << defs_[size_t(id)].slot;
                }
                out.push_back({cm, sm});
            }
        };
        masks(d.needs, d.need_masks);
        masks(d.takes, d.take_masks);
    }
    if (common_.size() > size_t(kMaxCommonTech)) throw std::runtime_error("technologies.txt: too many common techs");
    if (special_.size() > size_t(kMaxSpecialTech)) throw std::runtime_error("technologies.txt: too many specialist techs");
    writing = find("writing");
    copper = find("copper");
    bronze = find("bronze");
    iron = find("iron");
}

const TechTable& techs() {
    static const TechTable table;
    return table;
}

}  // namespace sim8
