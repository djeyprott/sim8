#include "sim/chronicle.h"

#include <algorithm>

namespace sim8 {

const char* entity_type_name(uint8_t t) {
    switch (t) {
        case ET_CULTURE: return "culture";
        case ET_LANGUAGE: return "language";
        case ET_SETTLEMENT: return "settlement";
        case ET_RELIGION: return "religion";
        case ET_TECH: return "technology";
        case ET_FAMILY: return "language family";
        case ET_SPECIES: return "species";
        case ET_POLITY: return "polity";
        case ET_FIGURE: return "person";
        case ET_ORG: return "organization";
        default: return "?";
    }
}

int participants(const Event& e, Participant* out, int max) {
    int n = 0;
    auto add = [&](uint8_t type, uint32_t id, const char* role) {
        if (n < max) out[n++] = {{type, id}, role};
    };
    switch (e.type) {
        case EV_FAMINE: add(ET_CULTURE, e.culture, "the hungry"); break;
        case EV_MIGRATION:
            add(ET_CULTURE, e.culture, "left");
            if (e.culture2 != e.culture) add(ET_CULTURE, e.culture2, "new people");
            break;
        case EV_ISLAND_SETTLED: add(ET_CULTURE, e.culture, "settlers"); break;
        case EV_DOMESTICATION:
            add(ET_CULTURE, e.culture, "domesticators");
            add(ET_SPECIES, e.culture2, "species");
            break;
        case EV_FARMING_BEGINS:
        case EV_HERDING_BEGINS:
            add(ET_CULTURE, e.culture, "people");
            add(ET_SPECIES, e.culture2, e.type == EV_FARMING_BEGINS ? "crop" : "herd");
            break;
        case EV_SETTLEMENT_FOUNDED:
        case EV_SETTLEMENT_ABANDONED:
            add(ET_SETTLEMENT, e.culture2, "settlement");
            add(ET_CULTURE, e.culture, "people");
            break;
        case EV_CULTURE_SPLIT:
            add(ET_CULTURE, e.culture, "parent");
            add(ET_CULTURE, e.culture2, "new culture");
            break;
        case EV_CULTURE_ENDS:
            add(ET_CULTURE, e.culture, "ended");
            if (e.culture2) add(ET_CULTURE, e.culture2 - 1, "absorbed them");
            break;
        case EV_LANGUAGE_SWITCH:
            add(ET_CULTURE, e.culture, "people");
            add(ET_LANGUAGE, e.culture2, "adopted");
            add(ET_LANGUAGE, e.cell2, "given up");
            break;
        case EV_LANGUAGE_DIED:
            add(ET_LANGUAGE, e.culture2, "language");
            add(ET_CULTURE, e.culture, "first speakers");
            break;
        case EV_RAID:
            add(ET_CULTURE, e.culture, "raiders");
            add(ET_CULTURE, e.culture2, "raided");
            break;
        case EV_FEUD_BEGINS:
        case EV_FEUD_ENDS:
            add(ET_CULTURE, e.culture, "one side");
            add(ET_CULTURE, e.culture2, "the other");
            break;
        case EV_POLITY_FOUNDED:
            add(ET_POLITY, e.culture2, "polity");
            add(ET_FIGURE, e.cell2, "founder");
            add(ET_CULTURE, e.culture, "people");
            break;
        case EV_POLITY_LEVEL:
        case EV_FISCAL_CRISIS:
            add(ET_POLITY, e.culture2, "polity");
            break;
        case EV_RULER:
            add(ET_FIGURE, e.cell, "new ruler");
            add(ET_POLITY, e.culture2, "polity");
            if (e.cell2) add(ET_FIGURE, e.cell2 - 1, "before");
            break;
        case EV_RULER_DIED:
            add(ET_FIGURE, e.cell, "ruler");
            add(ET_POLITY, e.culture2, "polity");
            break;
        case EV_SUCCESSION_CRISIS:
            add(ET_POLITY, e.culture2, "polity");
            add(ET_FIGURE, e.cell, "heir");
            if (e.cell2 != e.cell) add(ET_FIGURE, e.cell2, "rival");
            break;
        case EV_WAR:
        case EV_WAR_DECLARED:
        case EV_PEACE:
            add(ET_POLITY, e.culture, "attacker");
            add(ET_POLITY, e.culture2, "defender");
            if (e.type == EV_WAR_DECLARED) add(ET_FIGURE, e.cell, "commander");
            if (e.type == EV_PEACE && e.flags == 5) add(ET_FIGURE, e.cell, "new ruler");
            break;
        case EV_REFUGEES:
            add(ET_CULTURE, e.culture, "refugees");
            if (e.culture2 != UINT32_MAX) add(ET_POLITY, e.culture2, "realm");
            break;
        case EV_TRADE_POST:
            add(ET_ORG, e.culture2, "merchant house");
            add(ET_SETTLEMENT, e.cell, "post");
            add(ET_SETTLEMENT, e.cell2, "home");
            break;
        case EV_TRADE_CUT:
            add(ET_POLITY, e.culture, "attacker");
            add(ET_POLITY, e.culture2, "defender");
            break;
        case EV_GOOD_ARRIVES:
        case EV_GRAIN_RELIEF:
            add(ET_SETTLEMENT, e.cell, "market");
            break;
        case EV_CHIEF_MARKET:
            add(ET_SETTLEMENT, e.cell, "market");
            if (e.cell2) add(ET_SETTLEMENT, e.cell2 - 1, "outdone");
            break;
        case EV_DEBT_BONDAGE:
        case EV_SLAVES_FLEE:
        case EV_DEBT_REMISSION:
            add(ET_POLITY, e.culture2, "realm");
            break;
        case EV_SLAVE_REVOLT:
            add(ET_POLITY, e.culture2, "realm");
            add(ET_CULTURE, e.culture, "rebels");
            if (e.flags == 2 && e.cell2) add(ET_POLITY, e.cell2 - 1, "realm of the freed");
            break;
        case EV_MERC_HIRED:
            add(ET_ORG, e.culture2, "company");
            add(ET_POLITY, e.culture, "paymaster");
            if (e.cell2) add(ET_POLITY, e.cell2 - 1, "enemy");
            break;
        case EV_MERC_TURNS:
            add(ET_ORG, e.culture2, "company");
            add(ET_POLITY, e.culture, "paymaster");
            if (e.cell2) add(ET_POLITY, e.cell2 - 1, e.flags == 1 ? "new paymaster" : "its realm");
            break;
        case EV_TRIBE_LEAVES:
        case EV_TRIBE_JOINS:
            add(ET_ORG, e.culture, "tribe");
            add(ET_POLITY, e.culture2, "confederation");
            break;
        case EV_HORDE_SPLITS:
            add(ET_POLITY, e.culture2, "confederation");
            break;
        case EV_FIEF_HEREDITARY:
            add(ET_POLITY, e.culture2, "realm");
            add(ET_FIGURE, e.cell, "holder");
            add(ET_ORG, e.culture, "house");
            break;
        case EV_LANDS_GRANTED:
        case EV_FIEF_REVOKED:
            add(ET_POLITY, e.culture2, "realm");
            add(ET_FIGURE, e.cell, "ruler");
            break;
        case EV_CLIENT_ANNEXED:
            add(ET_POLITY, e.culture2, "overlord");
            add(ET_POLITY, e.culture, "client");
            break;
        case EV_CASTLE_BUILT:
            add(ET_POLITY, e.culture2, "realm");
            add(ET_FIGURE, e.cell, "builder");
            if (e.culture) add(ET_ORG, e.culture - 1, "house");
            break;
        case EV_CASTLE_RAZED:
        case EV_FEUDAL_CUSTOM:
            add(ET_POLITY, e.culture2, "realm");
            add(ET_FIGURE, e.cell, "ruler");
            break;
        case EV_PRIVATE_WAR:
        case EV_PRIVATE_WAR_ENDS:
            add(ET_POLITY, e.culture2, "realm");
            add(ET_FIGURE, e.cell, "lord");
            add(ET_FIGURE, e.cell2, "lord");
            break;
        case EV_KNIGHTS_ENFEOFFED:
        case EV_SERFS_FLEE:
        case EV_SLAVES_SETTLED:
            add(ET_POLITY, e.culture2, "realm");
            break;
        case EV_SERFDOM:
        case EV_SERFS_FREED:
            add(ET_POLITY, e.culture2, "realm");
            add(ET_FIGURE, e.cell, "ruler");
            break;
        case EV_DISEASE_EMERGES:
        case EV_EPIDEMIC:
            if (e.culture2 != 0xFFFFFFFFu) add(ET_POLITY, e.culture2, "realm");
            break;
        case EV_PLAGUE_TOLL:
            add(ET_POLITY, e.culture2, "realm");
            break;
        case EV_PEASANT_REVOLT:
            add(ET_POLITY, e.culture2, "realm");
            if (e.cell2) add(ET_FIGURE, e.cell2 - 1, "lord killed");
            break;
        case EV_MERC_RAVAGES:
            add(ET_ORG, e.culture2, "company");
            add(ET_POLITY, e.culture, "land");
            break;
        case EV_ABOLITION:
        case EV_SLAVERY_RESTORED:
            add(ET_POLITY, e.culture2, "realm");
            add(ET_FIGURE, e.cell, "ruler");
            break;
        case EV_CONFISCATION:
            add(ET_POLITY, e.culture, "realm");
            add(ET_ORG, e.culture2, "merchant house");
            add(ET_FIGURE, e.cell, "ruler");
            break;
        case EV_HORDE_MOVES:
            add(ET_POLITY, e.culture2, "confederation");
            add(ET_CULTURE, e.culture, "people");
            break;
        case EV_PESTILENCE:
            add(ET_POLITY, e.culture2, "besieged");
            add(ET_POLITY, e.culture, "besiegers");
            break;
        case EV_TRIBUTE_DEMAND:
            add(ET_POLITY, e.culture, "demands");
            add(ET_POLITY, e.culture2, "asked");
            break;
        case EV_PILLAGE:
            add(ET_POLITY, e.culture, "raiders");
            add(ET_POLITY, e.culture2, "victims");
            break;
        case EV_BATTLE:
        case EV_SIEGE:
            add(ET_POLITY, e.culture, "attacker");
            add(ET_POLITY, e.culture2, "defender");
            if (e.cell2) add(ET_FIGURE, e.cell2 - 1, e.type == EV_SIEGE ? "besieger" : "victor");
            break;
        case EV_TRIBUTE_ENDS:
            add(ET_POLITY, e.culture, "tributary");
            add(ET_POLITY, e.culture2, "overlord");
            break;
        case EV_FAMINE_RELIEF:
            add(ET_POLITY, e.culture, "relief from");
            add(ET_CULTURE, e.culture2, "the hungry");
            break;
        case EV_CEDES:
            add(ET_POLITY, e.culture, "ceded by");
            add(ET_POLITY, e.culture2, "ceded to");
            break;
        case EV_SUBMITS:
            add(ET_POLITY, e.culture, "client");
            add(ET_POLITY, e.culture2, "overlord");
            add(ET_FIGURE, e.cell, "king");
            break;
        case EV_TRUCE_BROKEN:
            add(ET_POLITY, e.culture, "oath-breaker");
            add(ET_POLITY, e.culture2, "realm");
            add(ET_FIGURE, e.cell, "ruler");
            break;
        case EV_BREAKAWAY:
            add(ET_POLITY, e.culture2, "new polity");
            add(ET_POLITY, e.culture, "broke from");
            add(ET_FIGURE, e.cell, "leader");
            break;
        case EV_REVOLT:
            add(ET_POLITY, e.culture2, "polity");
            add(ET_CULTURE, e.culture, "rebels");
            if (e.cell2) add(ET_POLITY, e.cell2 - 1, "rebel realm");
            break;
        case EV_COUP:
            add(ET_POLITY, e.culture2, "polity");
            add(ET_FIGURE, e.cell, "took power");
            add(ET_FIGURE, e.cell2, e.flags & 1 ? "target" : "overthrown");
            add(ET_ORG, e.culture, "organization");
            break;
        case EV_POLITY_ENDS:
            add(ET_POLITY, e.culture2, "polity");
            if (e.culture) add(ET_POLITY, e.culture - 1, "conqueror");
            break;
        case EV_MARRIAGE:
            add(ET_FIGURE, e.cell, "bride or groom");
            add(ET_FIGURE, e.cell2, "bride or groom");
            if (e.culture) add(ET_POLITY, e.culture - 1, "polity");
            if (e.culture2) add(ET_POLITY, e.culture2 - 1, "polity");
            break;
        case EV_ORG_FOUNDED:
            add(ET_ORG, e.culture2, "organization");
            add(ET_FIGURE, e.cell, "founder");
            add(ET_POLITY, e.culture, "polity");
            break;
        case EV_MONUMENT:
            add(ET_FIGURE, e.cell, "builder");
            add(ET_POLITY, e.culture2, "polity");
            add(ET_SETTLEMENT, e.cell2, "where");
            break;
        case EV_REFORM:
        case EV_TAXES:
            add(ET_FIGURE, e.cell, "ruler");
            add(ET_POLITY, e.culture2, "polity");
            break;
        case EV_EXECUTION:
            add(ET_FIGURE, e.cell, "ruler");
            add(ET_FIGURE, e.cell2, "executed");
            add(ET_POLITY, e.culture2, "polity");
            break;
        case EV_DISMISSAL:
            add(ET_FIGURE, e.cell, "ruler");
            add(ET_FIGURE, e.cell2, "dismissed");
            if (e.culture) add(ET_ORG, e.culture - 1, "organization");
            add(ET_POLITY, e.culture2, "polity");
            break;
        case EV_LEADER:
            add(ET_FIGURE, e.cell, "new leader");
            add(ET_ORG, e.culture2, "organization");
            if (e.cell2) add(ET_FIGURE, e.cell2 - 1, "before");
            break;
        case EV_SCHISM:
            add(ET_ORG, e.culture2, "splinter");
            add(ET_ORG, e.culture, "split from");
            add(ET_FIGURE, e.cell, "leader");
            break;
        case EV_BANNED:
            add(ET_ORG, e.culture2, "banned");
            add(ET_FIGURE, e.cell, "ruler");
            add(ET_POLITY, e.culture, "polity");
            break;
        case EV_TRANSFORMED:
        case EV_ORG_DISSOLVED:
            add(ET_ORG, e.culture2, "organization");
            break;
        case EV_BACKS_CLAIMANT:
            add(ET_ORG, e.culture2, "organization");
            add(ET_FIGURE, e.cell, "claimant");
            add(ET_POLITY, e.culture, "polity");
            break;
        case EV_FAITH_FOUNDED:
            add(ET_RELIGION, e.culture, "faith");
            add(ET_FIGURE, e.cell, "prophet");
            add(ET_POLITY, e.culture2, "realm");
            break;
        case EV_RULER_CONVERTS:
            add(ET_POLITY, e.culture2, "realm");
            add(ET_FIGURE, e.cell, "ruler");
            add(ET_RELIGION, e.culture, "faith");
            break;
        case EV_FAITH_SPREADS:
            add(ET_RELIGION, e.culture, "faith");
            add(ET_CULTURE, e.culture2, "people");
            break;
        case EV_FAITH_SCHISM:
            add(e.flags & 1 ? ET_CULTURE : ET_POLITY, e.culture2, e.flags & 1 ? "people" : "realm");
            add(ET_RELIGION, e.culture, "new church");
            add(ET_RELIGION, e.cell, "old faith");
            break;
        case EV_FAITH_POLICY:
            add(ET_POLITY, e.culture2, "realm");
            add(ET_FIGURE, e.cell, "ruler");
            add(ET_RELIGION, e.culture, "faith");
            break;
        case EV_PERSECUTION:
            add(ET_POLITY, e.culture2, "realm");
            add(ET_RELIGION, e.culture, "victims' faith");
            break;
        case EV_HOLY_WAR:
            add(ET_POLITY, e.culture, "attacker");
            add(ET_POLITY, e.culture2, "attacked");
            add(ET_RELIGION, e.cell, "faith");
            break;
        case EV_CHURCH_LANDS:
            add(ET_POLITY, e.culture2, "realm");
            add(ET_FIGURE, e.cell, "ruler");
            add(ET_RELIGION, e.culture, "faith");
            break;
        case EV_SLAVE_TRADE:
            add(ET_POLITY, e.culture2, "buyer");
            if (e.culture != 0xFFFFFFFFu) add(ET_POLITY, e.culture, "seller");
            break;
        case EV_CAPTIVE_RAID:
            add(ET_POLITY, e.culture, "raider");
            add(ET_POLITY, e.culture2, "raided");
            break;
        case EV_ABOLITIONISTS:
            add(ET_POLITY, e.culture2, "realm");
            add(ET_FIGURE, e.cell, e.flags & 1 ? "ruler" : "founder");
            if (!(e.flags & 1) && e.culture != 0xFFFFFFFFu) add(ET_RELIGION, e.culture, "faith");
            break;
        case EV_FAITH_DIES:
            add(ET_RELIGION, e.culture, "faith");
            break;
        case EV_PROPHET:
            add(ET_FIGURE, e.cell, "prophet");
            add(ET_CULTURE, e.culture, "people");
            break;
        case EV_CIVIL_WAR:
            add(ET_POLITY, e.culture2, "polity");
            add(ET_FIGURE, e.cell, "victor");
            add(ET_FIGURE, e.cell2, "defeated");
            break;
        case EV_SERVES_CONQUEROR:
            add(ET_ORG, e.culture2, "organization");
            add(ET_POLITY, e.culture, "new master");
            if (e.cell) add(ET_FIGURE, e.cell, "leader");
            break;
        case EV_INVENTION:
        case EV_TECH_ADOPTED:
        case EV_TECH_LOST:
            add(ET_TECH, e.culture2, "technology");
            add(ET_CULTURE, e.culture, "people");
            if (e.amount2 > 0) add(ET_POLITY, uint32_t(e.amount2) - 1, "realm");
            if (e.type == EV_INVENTION && e.cell2) add(ET_FIGURE, e.cell2 - 1, "inventor");
            break;
        default: break;
    }
    return n;
}

std::vector<CauseLink> causes_of(const Event& e, const std::vector<CauseLink>& pool) {
    std::vector<CauseLink> out;
    const uint32_t off = e.more >> 4, cnt = e.more & 15u;
    if (cnt) {   // several causes: all in the pool, strongest first, with their weights
        for (uint32_t k = 0; k < cnt && off + k < pool.size(); ++k) out.push_back(pool[off + k]);
    } else if (e.cause) {
        out.push_back({e.cause, 1.0f});
    }
    return out;
}

void ChronicleIndex::build(const std::vector<Event>& events, const std::vector<CauseLink>& pool,
                           const std::vector<Language>& languages) {
    const size_t n = events.size();
    built_for_ = n;
    cons_start_.assign(n + 1, 0);
    for (size_t i = 0; i < n; ++i)
        for (const CauseLink& c : causes_of(events[i], pool))
            if (c.event && c.event <= n) ++cons_start_[c.event];   // counts at [cause index + 1]
    for (size_t i = 0; i < n; ++i) cons_start_[i + 1] += cons_start_[i];
    cons_.assign(cons_start_[n], 0);
    std::vector<uint32_t> fill(cons_start_.begin(), cons_start_.end() - 1);
    for (size_t i = 0; i < n; ++i)
        for (const CauseLink& c : causes_of(events[i], pool))
            if (c.event && c.event <= n) cons_[fill[c.event - 1]++] = uint32_t(i);
    for (auto& v : by_type_) v.clear();
    Participant ps[4];
    for (size_t i = 0; i < n; ++i) {
        const int k = participants(events[i], ps, 4);
        for (int j = 0; j < k; ++j) {
            auto& v = by_type_[ps[j].who.type];
            if (v.size() <= ps[j].who.id) v.resize(size_t(ps[j].who.id) + 1);
            v[ps[j].who.id].push_back(uint32_t(i));
            if (ps[j].who.type == ET_LANGUAGE && ps[j].who.id < languages.size()) {
                auto& f = by_type_[ET_FAMILY];
                const uint32_t fam = languages[ps[j].who.id].family;
                if (f.size() <= fam) f.resize(size_t(fam) + 1);
                f[fam].push_back(uint32_t(i));
            }
        }
    }
}

std::vector<uint32_t> ChronicleIndex::consequences(uint32_t i) const {
    if (i + 1 >= cons_start_.size()) return {};
    return std::vector<uint32_t>(cons_.begin() + cons_start_[i], cons_.begin() + cons_start_[i + 1]);
}

const std::vector<uint32_t>& ChronicleIndex::events_of(EntityRef e) const {
    if (e.type >= ET_COUNT) return empty_;
    const auto& v = by_type_[e.type];
    return e.id < v.size() ? v[e.id] : empty_;
}

}  // namespace sim8
