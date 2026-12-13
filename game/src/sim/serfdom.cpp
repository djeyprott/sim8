// Serfdom, feudalism stage 4 (design doc: "Serfdom").
//
// Serfdom is a share of each cell's free farmers bound to the soil and to their lord's demesne. It is not decreed: it
// spreads where its causes meet, and recedes where they fail.
//   - Lordship: land held for service or by birth, and above all land granted to knights, has lords on the spot who
//     can bind their peasants. The crown's own domain and land under its governors far less.
//   - Danger: private war, raiders, a weak crown, a castle to shelter behind. Free men commend themselves to a lord
//     for protection, and their children are born his (the commendation of the Carolingian centuries).
//   - Scarce hands: where land is plentiful and people few, lords bind the peasants they have rather than lose them to
//     the open land (Domar's thesis; the second serfdom east of the Elbe and in Russia). Where people crowd the land,
//     free labour is cheap and binding it is not worth the trouble.
//   - Custom: where lords' grants pass to their sons, their hold on their peasants does too.
// Against it: towns (town air makes free, after a year and a day), markets (dues are commuted into money rents),
// and a law of the realm that forbids it.
//
// Bound peasants owe their lords labour on the demesne on top of their dues: their land yields its province more.
// They cannot leave of their own will: a cell's farmers drift and migrate away only as far as they are free. The
// burden weighs on them, and under hunger, war and ravaging they rise (the Jacquerie, the English rising of 1381):
// crushed, or winning charters that free a district. In hard times some flee, to a town or beyond the border.
// Where slaves are held on lords' land, their masters settle them on plots as serfs (the servi casati). A strong ruler,
// moved by compassion or by want of free taxpayers and soldiers, can abolish serfdom in his realm against the lords
// (Russia, 1861); a later one may let it return.
#include <algorithm>
#include <cmath>

#include "core/rng.h"
#include "sim/simulation.h"

namespace sim8 {

namespace {
constexpr uint32_t kNone = 0xFFFFFFFFu;
constexpr float kTownAir = 5000.0f;   // people in a settlement that make it a town whose air makes free
}  // namespace

void Simulation::serfdom_year(int32_t yr) {
    const World& w = world_;
    const uint32_t n = w.n;
    auto& PR = state_.provinces;
    auto& F = state_.figures;
    Groups& G = state_.groups;
    const size_t np = state_.polities.size();
    if (state_.cell_serf.size() < n) state_.cell_serf.resize(n, 0.0f);
    if (state_.serf_law.size() < np) state_.serf_law.resize(np, SLAW_LAWFUL);
    auto& S = state_.cell_serf;
    if (cell_people_.size() != n) build_cell_people();   // (it was built for the raids this morning; after a load, again)
    auto free_farmers = [&](uint32_t c) { return std::max(0.0f, cell_tilled_[c] - cell_bond_[c]); };

    std::vector<uint8_t> at_war(np, 0), raided(np, 0);
    for (const War& wr : state_.wars)
        if (wr.ended == kAlive) {
            if (wr.side[0] < np) at_war[wr.side[0]] = 1;
            if (wr.side[1] < np) at_war[wr.side[1]] = 1;
        }
    for (size_t k = state_.events.size(); k-- > 0;) {
        const Event& e = state_.events[k];
        if (e.year < yr - 2) break;
        if (e.type == EV_PILLAGE && e.culture2 < np) raided[e.culture2] = 1;
        if (e.type == EV_MERC_RAVAGES && e.culture < np) raided[e.culture] = 1;
    }
    // Towns, and the share of each cell's land in knights' fees.
    std::vector<uint8_t> town(n, 0);
    for (const Settlement& st : state_.settlements)
        if (st.alive && st.pop >= kTownAir) town[st.cell] = 1;
    std::vector<float> fees(n, 0.0f);
    for (const Fee& fe : state_.fees)
        if (fe.province) fees[fe.cell] += fe.share;
    auto eligible = [&](uint32_t o) {
        if (!o) return false;
        const Polity& po = state_.polities[o - 1];
        return !(po.flags & (PF_ENDED | PF_NOMAD)) && po.level >= 2;
    };

    // Per realm, before and after: serfs and free farmers (for the chronicle, and the laws below).
    std::vector<float> serfs_before(np, 0.0f), farmers(np, 0.0f);
    for (uint32_t c = 0; c < n; ++c) {
        const uint32_t o = state_.cell_owner[c];
        if (!o || o > np) continue;
        serfs_before[o - 1] += S[c] * free_farmers(c);
        farmers[o - 1] += free_farmers(c);
    }

    // Each cell drifts toward what lordship, danger, scarce hands and custom make of it.
    for (uint32_t c = 0; c < n; ++c) {
        const uint32_t o = state_.cell_owner[c];
        float target = 0.0f;
        if (eligible(o) && cell_tilled_[c] > 0 && o <= np && !(state_.serf_law[o - 1] & 1)) {
            const uint32_t p = o - 1;
            const Polity& po = state_.polities[p];
            const uint32_t pk = state_.cell_province[c];
            const Province* pr = pk ? &PR[pk - 1] : nullptr;
            float lord = pr ? (pr->tenure == TEN_HEREDITARY ? 1.0f : pr->tenure == TEN_SERVICE ? 0.7f : 0.2f) : 0.15f;
            lord = std::min(1.0f, lord + fees[c]);
            const bool castle = state_.cell_castle.size() > c &&
                                (state_.cell_castle[c] || (pr && state_.cell_castle[state_.settlements[pr->town].cell]));
            const float danger = std::min(1.0f, (pr && pr->war ? 0.4f : 0.0f) + (raided[p] ? 0.3f : 0.0f) + (at_war[p] ? 0.15f : 0.0f) +
                                                    (po.legitimacy < 0.4f ? 0.3f : 0.0f) + (castle ? 0.2f : 0.0f));
            const float fill = c < state_.capacity.size() && state_.capacity[c] > 0 ? cell_people_[c] / state_.capacity[c] : 1.0f;
            const float scarce = std::clamp((0.9f - fill) / 0.5f, 0.0f, 1.0f);
            target = lord * (0.35f + 0.4f * danger + 0.5f * scarce) * (0.7f + 0.6f * custom(p));
            // After a great dying, hands are scarce: where there are towns and markets to run to, the survivors bargain
            // their way out of their bonds; where there are none, the lords bind them the harder (the Black Death in the
            // west of Europe, and the second serfdom in its east).
            if (c < state_.cell_sick_year.size() && state_.cell_sick_year[c] != kNoSickness && yr - state_.cell_sick_year[c] <= 30) {
                bool outlet = town[c] || (c < state_.cell_market.size() && state_.cell_market[c] >= 0);
                for (int k = 0; k < w.neighbour_count(c) && !outlet; ++k) {
                    const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
                    outlet = m >= 0 && town[m];
                }
                target *= outlet ? 0.5f : 1.25f;
            }
            if (town[c]) target *= 0.3f;                                                      // (town air makes free)
            if (c < state_.cell_market.size() && state_.cell_market[c] >= 0) target *= 0.85f;   // (dues paid in money)
            target = std::min(target, 0.9f);
        }
        float& s = S[c];
        if (o && o <= np && (state_.serf_law[o - 1] & 1)) s = std::max(0.0f, s - 0.2f);
        else if (target > s) s += 0.05f * (target - s);
        else s += 0.02f * (target - s);   // (bonds once made are slow to loosen)
        if (s < 0.002f) s = 0.0f;
    }

    // Slaves on lords' land are settled on plots as serfs; in hard times some serfs flee.
    std::vector<float> settled(np, 0.0f), fled(np, 0.0f), fled_most(np, 0.0f);
    std::vector<uint32_t> fled_from(np, 0), fled_to(np, 0);
    auto refuge = [&](uint32_t c, uint32_t o) -> uint32_t {   // a town nearby, or free land beyond the border
        uint32_t best = kNone;
        for (int k = 0; k < w.neighbour_count(c); ++k) {
            const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
            if (m < 0 || state_.land[m] < 0.5f || state_.ice[m] >= 0.5f) continue;
            if (town[m] && S[m] < 0.1f) return uint32_t(m);
            if (state_.cell_owner[m] != o && best == kNone) best = uint32_t(m);
        }
        return best;
    };
    const size_t slots = G.slots();
    std::vector<uint8_t> fled_cell(n, 0);
    for (size_t g = 0; g < slots; ++g) {
        if (G.pop[g] <= 0) continue;
        const uint32_t c = G.cell[g];
        const uint32_t o = state_.cell_owner[c];
        if (!o || o > np || S[c] <= 0) continue;
        Rng rng(state_.seed, SYS_SERFDOM, g, uint64_t(yr - kStartYear));
        if (G.bond[g]) {
            if (S[c] >= 0.4f && G.livelihood[g] == LV_FARMING && rng.uniform() < 0.025 * S[c]) {
                const float ff = free_farmers(c), sv = G.pop[g];
                G.bond[g] = 0;
                S[c] = std::min(0.95f, (S[c] * ff + sv) / std::max(ff + sv, 1.0f));
                settled[o - 1] += sv;
            }
            continue;
        }
        if (G.livelihood[g] != LV_FARMING || fled_cell[c] || G.pop[g] < 50.0f) continue;
        const Polity& po = state_.polities[o - 1];
        const bool plagued = c < state_.cell_sick_year.size() && state_.cell_sick_year[c] != kNoSickness && yr - state_.cell_sick_year[c] <= 10;
        const double chance = 0.02 * S[c] * (at_war[o - 1] ? 2.0 : 1.0) * (1.5 - po.legitimacy) * (0.5 + G.stress[g]) * (plagued ? 2.0 : 1.0);
        if (rng.uniform() >= chance) continue;
        const uint32_t to = refuge(c, o);
        if (to == kNone) continue;
        fled_cell[c] = 1;
        const float go = 0.05f * S[c] * G.pop[g];
        if (go < 1.0f) continue;
        float dev[kTraits];
        std::copy_n(&G.dev[g * kTraits], kTraits, dev);
        G.pop[g] -= go;
        new_group(to, G.culture[g], go, G.livelihood[g], G.known[g], G.language[g], dev, uint32_t(g));
        fled[o - 1] += go;
        if (go > fled_most[o - 1]) {
            fled_most[o - 1] = go;
            fled_from[o - 1] = c;
            fled_to[o - 1] = to;
        }
    }

    // Per realm after: the chronicle notes when most of a realm's peasants are bound, or freed again.
    std::vector<float> serfs(np, 0.0f);
    for (uint32_t c = 0; c < n; ++c) {
        const uint32_t o = state_.cell_owner[c];
        if (!o || o > np) continue;
        serfs[o - 1] += S[c] * free_farmers(c);
    }
    for (uint32_t p = 0; p < np; ++p) {
        if (!eligible(p + 1) || farmers[p] < 1000.0f) continue;
        const float before = serfs_before[p] / farmers[p], now = serfs[p] / std::max(farmers[p], 1.0f);
        const Polity& po = state_.polities[p];
        if (settled[p] >= 300.0f) {
            Event e;
            e.year = yr;
            e.type = EV_SLAVES_SETTLED;
            e.culture2 = p;
            e.amount = settled[p];
            log_event(e);
        }
        if (fled[p] >= 300.0f) {
            Event e;
            e.year = yr;
            e.type = EV_SERFS_FLEE;
            e.culture2 = p;
            e.cell = fled_from[p];
            e.cell2 = fled_to[p];
            e.amount = fled[p];
            log_event(e);
        }
        // (noted once a realm's serfs pass 30%, and again only when they fall under 10%)
        const bool noted = state_.serf_law[p] & 2;
        const int flag = !noted && before < 0.3f && now >= 0.3f ? 0 : noted && now < 0.1f ? 1 : -1;
        if (flag < 0) continue;
        state_.serf_law[p] = uint8_t(flag == 0 ? state_.serf_law[p] | 2 : state_.serf_law[p] & ~2);
        Event e;
        e.year = yr;
        e.type = EV_SERFDOM;
        e.culture2 = p;
        e.cell = po.ruler ? po.ruler - 1 : 0;
        e.amount = serfs[p];
        e.amount2 = now;
        e.flags = uint8_t(flag);
        log_event(e, flag == 0 ? legitimacy_causes(p) : std::vector<CauseLink>{});
    }

    // Risings: each realm's worst district, where most are bound and hardest pressed.
    std::vector<float> gstress(n, 0.0f), gpop(n, 0.0f);
    std::vector<uint32_t> lead(n, kNone);
    for (size_t g = 0; g < G.slots(); ++g) {
        if (G.pop[g] <= 0 || G.bond[g] || G.livelihood[g] != LV_FARMING) continue;
        const uint32_t c = G.cell[g];
        if (S[c] <= 0) continue;
        gstress[c] += G.stress[g] * G.pop[g];
        gpop[c] += G.pop[g];
        if (lead[c] == kNone || G.pop[g] > G.pop[lead[c]]) lead[c] = uint32_t(g);
    }
    std::vector<float> worst(np, 0.0f);
    std::vector<uint32_t> worst_cell(np, kNone);
    for (uint32_t c = 0; c < n; ++c) {
        const uint32_t o = state_.cell_owner[c];
        if (!o || o > np || gpop[c] <= 0) continue;
        const float d = S[c] * gpop[c] * (0.3f + gstress[c] / gpop[c]);
        if (d > worst[o - 1]) {
            worst[o - 1] = d;
            worst_cell[o - 1] = c;
        }
    }
    for (uint32_t p = 0; p < np; ++p) {
        if (worst_cell[p] == kNone || !eligible(p + 1)) continue;
        const uint32_t c = worst_cell[p];
        std::vector<uint32_t> district{c};
        for (int k = 0; k < w.neighbour_count(c); ++k) {
            const int32_t m = w.nbrs[6 * size_t(c) + size_t(k)];
            if (m >= 0 && state_.cell_owner[m] == p + 1 && S[m] > 0) district.push_back(uint32_t(m));
        }
        float bound = 0, st = 0, pp = 0;
        for (uint32_t d : district) {
            bound += S[d] * gpop[d];
            st += gstress[d];
            pp += gpop[d];
        }
        st /= std::max(pp, 1.0f);
        Polity& po = state_.polities[p];
        Rng rng(state_.seed, SYS_SERFDOM, uint64_t(p) * 4 + 1 + (uint64_t(1) << 40), uint64_t(yr - kStartYear));
        const double chance = 0.01 * std::clamp(bound / 20000.0, 0.0, 2.0) * (0.3 + 2.0 * st) * (1.2 - po.legitimacy) * (at_war[p] ? 1.5 : 1.0);
        if (rng.uniform() >= chance) continue;
        const uint32_t pk = state_.cell_province[c];
        const float rebels = 0.2f * bound;
        const float local = po.army * state_.cell_control[c] + (pk ? PR[pk - 1].levy : 0.0f);
        const bool win = rng.uniform() < rebels / std::max(rebels + 3.0f * local, 1.0f);   // (scythes and flails against knights)
        Event e;
        e.year = yr;
        e.type = EV_PEASANT_REVOLT;
        e.culture2 = p;
        e.cell = c;
        e.amount2 = rebels;
        e.flags = win ? 1 : 0;
        e.amount = (win ? 0.08f : 0.2f) * rebels * float(0.6 + 0.8 * rng.uniform());
        uint32_t lord = 0;
        if (win && pk && PR[pk - 1].holder && F[PR[pk - 1].holder - 1].died == kAlive && rng.uniform() < 0.3) lord = PR[pk - 1].holder;
        e.cell2 = lord;
        std::vector<CauseLink> causes;
        if (lead[c] != kNone)
            for (int k = 0; k < 3; ++k)
                if (G.stress_ev[size_t(lead[c]) * 3 + k]) causes.push_back({G.stress_ev[size_t(lead[c]) * 3 + k], G.stress_amt[size_t(lead[c]) * 3 + k]});
        if (pk && PR[pk - 1].war) causes.push_back({state_.private_wars[PR[pk - 1].war - 1].cause, 0.5f});
        const uint32_t ev = log_event(e, causes);
        if (lord) figure_dies(lord - 1, 1, ev);
        // The dead come out of the district's peasants; a won rising wins charters that loosen their bonds.
        const float dead_share = std::min(0.5f, e.amount / std::max(pp, 1.0f));
        for (size_t g = 0; g < G.slots(); ++g) {
            if (G.pop[g] <= 0 || G.bond[g] || G.livelihood[g] != LV_FARMING ||
                std::find(district.begin(), district.end(), G.cell[g]) == district.end())
                continue;
            G.pop[g] = std::max(1.0f, G.pop[g] * (1.0f - dead_share));
            add_stress_cause(uint32_t(g), ev, 0.3f);
        }
        if (win) {
            for (uint32_t d : district) S[d] *= 0.4f;
            po.legitimacy = std::max(0.0f, po.legitimacy - 0.05f);
            add_legitimacy_cause(p, ev, 0.05f);
        }
    }

    // Laws. A strong ruler, compassionate, or wanting free taxpayers and soldiers, may free the serfs of his realm
    // against the lords; a greedy one, where lords' custom is strong, may let them bind their peasants again.
    for (uint32_t p = 0; p < np; ++p) {
        Polity& po = state_.polities[p];
        if (!eligible(p + 1) || !po.ruler || F[po.ruler - 1].died != kAlive || po.founded == yr || farmers[p] < 1000.0f) continue;
        const Figure& r = F[po.ruler - 1];
        Rng rng(state_.seed, SYS_SERFDOM, uint64_t(p) * 4 + 2 + (uint64_t(1) << 40), uint64_t(yr - kStartYear));
        const float share = serfs[p] / farmers[p];
        if (!(state_.serf_law[p] & 1)) {
            if (share < 0.1f || po.legitimacy < 0.55f) continue;
            const bool kind = r.pers[P_COMPASSION] > 30 && r.pers[P_PIETY] > 0;
            const bool reformer = r.pers[P_AMBITION] > 40 && admin_capacity(p) >= 0.6f;
            if (!kind && !reformer) continue;
            const double chance = 0.003 * (kind && reformer ? 2.0 : 1.0) * (1.0 - custom(p));
            if (rng.uniform() >= chance) continue;
            state_.serf_law[p] |= 1;
            Event e;
            e.year = yr;
            e.type = EV_SERFS_FREED;
            e.culture2 = p;
            e.cell = po.ruler - 1;
            e.amount = serfs[p];
            const uint32_t ev = log_event(e);
            const float cost = std::min(0.15f, 0.3f * share);
            po.legitimacy = std::max(0.0f, po.legitimacy - cost);
            add_legitimacy_cause(p, ev, cost);
            for (Province& pr : PR)   // (the lords lose their peasants' labour, and do not forgive it)
                if (pr.polity == p + 1 && pr.tenure != TEN_APPOINTED) pr.loyalty = std::max(0.0f, pr.loyalty - 0.2f);
        } else if (r.pers[P_GREED] > 40 && custom(p) > 0.4f && rng.uniform() < 0.01) {
            state_.serf_law[p] &= uint8_t(~1);
            Event e;
            e.year = yr;
            e.type = EV_SERFS_FREED;
            e.culture2 = p;
            e.cell = po.ruler - 1;
            e.flags = 1;
            log_event(e);
        }
    }
}

}  // namespace sim8
