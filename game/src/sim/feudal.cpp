// Feudalism, stage 3 (design doc: "Knights' fees, castles and private war").
//
// Below the provinces (provinces.cpp) the land goes further down:
//   - knights' fees: a lord who holds a province for service or by birth, short of men and of silver to pay them, grants
//     shares of his land (a tenth of a cell each, up to three-fifths of it) to knights. A knight keeps half of what his
//     fee pays and raises men with it; the lord and the crown lose that revenue, and the knights follow their lord, not
//     the king (the vassal of my vassal is not my vassal). Fees pass to the knight's heirs: they lapse back to the lord
//     only now and then, and rarely where custom holds grants hereditary;
//   - castles: lords raise them at their seats, and knights on their fees, when there is danger: private war, the
//     realm at war, raiders, a weak crown. Timber first; a stone keep where masons work. A castle shelters its cell's
//     people from raiders, stiffens a lord against his neighbours and his king, and makes a revoked or disloyal lord
//     likelier to rise. A strong king pulls down the castles of his lords (the adulterine castles of Stephen's reign
//     razed by Henry II);
//   - private war: under a weak crown, neighbouring lords fight each other. They ravage each other's land, fight battles,
//     and a winner takes fees, or the whole province if the loser fell and his seat had no castle. Lords at private war
//     send the king no men. A strong king imposes his peace;
//   - custom: where many grants have passed from father to son, custom makes it law (the Capitulary of Quierzy, 877):
//     grants harden at the first inheritance, new grants may be hereditary at once, revocation grows rare. A strong
//     crown can take the custom back, slowly.
#include <algorithm>
#include <cmath>

#include "core/rng.h"
#include "sim/simulation.h"
#include "sim/tech.h"

namespace sim8 {

namespace {
constexpr uint32_t kNone = 0xFFFFFFFFu;
}  // namespace

// Castles and private war need lords who hold by right of birth, where custom has made that the law of the land.
constexpr float kCastleCustom = 0.3f;        // a lord's castle at his seat, and private war
constexpr float kKnightCastleCustom = 0.5f;  // knights' castles on their fees

void Simulation::end_private_war(uint32_t wi, uint8_t result, int32_t yr, float cells) {
    PrivateWar& pw = state_.private_wars[wi];
    pw.ended = yr;
    pw.result = result;
    for (int s = 0; s < 2; ++s)
        if (pw.prov[s] && state_.provinces[pw.prov[s] - 1].war == wi + 1) state_.provinces[pw.prov[s] - 1].war = 0;
    if (result == PWR_OVERTAKEN) return;   // (a province gone, a realm fallen: the war is swallowed by greater things)
    const bool second = (result == PWR_FEES_TAKEN || result == PWR_PROVINCE_TAKEN) && pw.score < 0;
    Event e;
    e.year = yr;
    e.type = EV_PRIVATE_WAR_ENDS;
    e.culture2 = pw.polity - 1;
    e.culture = wi;
    e.cell = pw.holder[0] - 1;
    e.cell2 = pw.holder[1] - 1;
    e.amount = pw.dead;
    e.amount2 = float(yr - pw.started);
    e.flags = uint16_t(result | (second ? 8 : 0) | (pw.fell << 4));
    e.spare = uint16_t(std::min(cells, 65535.0f));
    log_event(e, {{pw.cause, 1.0f}});
}

void Simulation::feudal_year(int32_t yr) {
    const World& w = world_;
    const uint32_t n = w.n;
    auto& PR = state_.provinces;
    auto& FE = state_.fees;
    auto& S = state_.settlements;
    auto& F = state_.figures;
    auto& PW = state_.private_wars;
    const size_t np = state_.polities.size();
    if (state_.cell_castle.size() < n) state_.cell_castle.resize(n, 0);
    // A new realm takes up its parent's custom, somewhat loosened.
    for (size_t p = state_.feudal_custom.size(); p < np; ++p) {
        const uint32_t par = state_.polities[p].parent;
        state_.feudal_custom.push_back(par && par - 1 < p ? 0.8f * state_.feudal_custom[par - 1] : 0.0f);
    }
    auto eligible = [&](uint32_t p1) {
        if (!p1) return false;
        const Polity& po = state_.polities[p1 - 1];
        return !(po.flags & (PF_ENDED | PF_NOMAD)) && po.level >= 2;
    };

    // Fees: those whose land or lord's province is gone end; some lapse back to their lord.
    cell_fees_.assign(n, 0.0f);
    for (uint32_t f = 0; f < FE.size(); ++f) {
        Fee& fe = FE[f];
        if (!fe.province) continue;
        const Province& pr = PR[fe.province - 1];
        if (!pr.polity || state_.cell_owner[fe.cell] != pr.polity || cell_fees_[fe.cell] + fe.share > kMaxEnfeoffed + 1e-4f) {
            fe.province = 0;
            continue;
        }
        Rng rng(state_.seed, SYS_FEUDAL, uint64_t(f) * 8 + 3, uint64_t(yr - kStartYear));
        if (rng.uniform() < 0.015 * (1.0 - custom(pr.polity - 1))) {   // the knight's line fails: it escheats to his lord
            fe.province = 0;
            continue;
        }
        cell_fees_[fe.cell] += fe.share;
    }
    for (Province& pr : PR) pr.fees = 0;
    for (const Fee& fe : FE)
        if (fe.province) PR[fe.province - 1].fees = uint16_t(std::min<uint32_t>(65535, PR[fe.province - 1].fees + 1u));
    // Each province's cells, in one list (as they stand now).
    std::vector<uint32_t> pstart(PR.size() + 1, 0), pcell;
    for (uint32_t c = 0; c < n; ++c)
        if (state_.cell_province[c]) ++pstart[state_.cell_province[c]];
    for (size_t k = 0; k < PR.size(); ++k) pstart[k + 1] += pstart[k];
    pcell.resize(pstart[PR.size()]);
    {
        std::vector<uint32_t> fill(pstart.begin(), pstart.end() - 1);
        for (uint32_t c = 0; c < n; ++c)
            if (state_.cell_province[c]) pcell[fill[state_.cell_province[c] - 1]++] = c;
    }

    // The realm: at war, raided lately; how many provinces and how they are held (for custom).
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
    std::vector<float> nprov(np, 0.0f), held(np, 0.0f);
    for (const Province& pr : PR)
        if (pr.polity) {
            nprov[pr.polity - 1] += 1;
            held[pr.polity - 1] += pr.tenure == TEN_HEREDITARY ? 1.0f : pr.tenure == TEN_SERVICE ? 0.25f : 0.0f;
        }

    // Custom: where grants have mostly passed to sons, it becomes the law of the land; a strong crown wears it back down.
    for (uint32_t p = 0; p < np; ++p) {
        if (!eligible(p + 1) || nprov[p] < 2) continue;
        const Polity& po = state_.polities[p];
        float& c = state_.feudal_custom[p];
        const float before = c, share = held[p] / nprov[p];
        const bool strong = po.legitimacy > 0.7f && admin_capacity(p) >= 0.6f && po.treasury > 0;
        if (share > c) c += 0.01f * (share - c);
        else c -= (strong ? 0.03f : 0.005f) * (c - share);   // (custom is slow to fade, unless a strong king wears it down)
        const int flag = before < 0.5f && c >= 0.5f ? 0 : before >= 0.35f && c < 0.35f ? 1 : -1;
        if (flag < 0) continue;
        Event e;
        e.year = yr;
        e.type = EV_FEUDAL_CUSTOM;
        e.culture2 = p;
        e.cell = po.ruler ? po.ruler - 1 : 0;
        e.flags = uint8_t(flag);
        log_event(e, flag == 0 ? legitimacy_causes(p) : std::vector<CauseLink>{});
    }

    // Where masons work (a stone keep needs them).
    std::vector<uint8_t> masons(n, 0);
    {
        const TechTable& T = techs();
        const int mi = T.find("masonry");
        if (mi >= 0 && T[size_t(mi)].holder == TH_COMMON) {
            const int slot = T[size_t(mi)].slot;
            const Groups& G = state_.groups;
            for (size_t g = 0; g < G.slots(); ++g)
                if (G.pop[g] > 0 && G.tech[g * kMaxCommonTech + size_t(slot)] >= 128) masons[G.cell[g]] = 1;
        }
    }

    // Danger to a holder: private war, the realm at war, raiders, a weak crown.
    auto threat = [&](const Province& pr) {
        const uint32_t p = pr.polity - 1;
        const Polity& po = state_.polities[p];
        return (pr.war ? 1.0f : 0.0f) + (at_war[p] ? 0.5f : 0.0f) + (raided[p] ? 0.5f : 0.0f) + (po.legitimacy < 0.4f ? 0.3f : 0.0f);
    };

    // Lords grant fees to knights; build castles; and a strong crown pulls castles down.
    std::vector<uint32_t> enfeoffed(np, 0);
    for (uint32_t k = 0; k < PR.size(); ++k) {
        if (!PR[k].polity || !PR[k].holder || F[PR[k].holder - 1].died != kAlive) continue;
        const uint32_t p = PR[k].polity - 1;
        if (!eligible(p + 1)) continue;
        Rng rng(state_.seed, SYS_FEUDAL, uint64_t(k) * 8 + 0, uint64_t(yr - kStartYear));
        const Polity& po = state_.polities[p];
        const float cu = custom(p), th = threat(PR[k]);
        if (PR[k].tenure != TEN_APPOINTED) {
            const double need = (0.05 + 0.15 * at_war[p] + 0.3 * (PR[k].war ? 1 : 0) + 0.1 * raided[p]) * (0.5 + cu) *
                                (PR[k].tenure == TEN_HEREDITARY ? 1.0 : 0.5);
            if (rng.uniform() < need) {
                // The best land not yet granted.
                uint32_t best = kNone;
                float bt = 0;
                for (uint32_t i = pstart[k]; i < pstart[k + 1]; ++i) {
                    const uint32_t c = pcell[i];
                    if (cell_fees_[c] + kFeeSize > kMaxEnfeoffed + 1e-4f) continue;
                    const float t = (c < cell_tilled_.size() ? cell_tilled_[c] : 0.0f) * (kMaxEnfeoffed - cell_fees_[c]);
                    if (t > bt) { bt = t; best = c; }
                }
                if (best != kNone) {
                    Fee fe;
                    fe.cell = best;
                    fe.province = k + 1;
                    fe.lord = PR[k].house;
                    fe.since = yr;
                    fe.share = kFeeSize;
                    FE.push_back(fe);
                    cell_fees_[best] += kFeeSize;
                    ++PR[k].fees;
                    ++enfeoffed[p];
                }
            }
        }
        // A castle at his seat, when danger comes and he can pay for it (a stone keep where there are masons).
        Province& pr = PR[k];
        const uint32_t sc = S[pr.town].cell;
        const uint8_t lv = state_.cell_castle[sc];
        // (Only a lord whose house holds by right of birth, in a realm where that is the custom, fortifies a seat of
        // his own; a royal servant holds the king's citadel, not a castle.)
        if (pr.tenure == TEN_HEREDITARY && cu >= kCastleCustom && th > 0 && lv < (masons[sc] ? 2 : 1)) {
            const float cost = (lv == 0 ? 1.0f : 2.5f) * std::max(pr.revenue, 10.0f);
            if (pr.purse >= cost && rng.uniform() < 0.12 * th) {
                pr.purse -= cost;
                state_.cell_castle[sc] = uint8_t(lv + 1);
                Event e;
                e.year = yr;
                e.type = EV_CASTLE_BUILT;
                e.culture2 = p;
                e.cell = pr.holder - 1;
                e.cell2 = pr.town;
                e.amount = float(lv + 1);
                e.culture = pr.house;
                log_event(e, pr.war ? std::vector<CauseLink>{{PW[pr.war - 1].cause, 1.0f}} : std::vector<CauseLink>{});
            }
        }
        // A strong king razes the castles his lords raised (and a lord may rise rather than see it done).
        if (state_.cell_castle[sc] && pr.tenure != TEN_APPOINTED && po.ruler && po.legitimacy > 0.65f && admin_capacity(p) >= 0.5f &&
            po.treasury > 0 && km_between(sc, po.capital_cell) < 800.0 && rng.uniform() < 0.02 * (1.0 - cu)) {
            const uint8_t level = state_.cell_castle[sc];
            const bool rises = pr.tenure == TEN_HEREDITARY && pr.loyalty < 0.4f && rng.uniform() < 0.15 + 0.1 * level;
            Event e;
            e.year = yr;
            e.type = EV_CASTLE_RAZED;
            e.culture2 = p;
            e.cell = po.ruler - 1;
            e.cell2 = pr.town;
            e.flags = rises ? 1 : 0;
            const uint32_t ev = log_event(e);
            if (rises && province_breaks_away(k, ev, yr)) continue;
            state_.cell_castle[sc] = 0;
            Figure& hf = F[PR[k].holder - 1];
            hf.frustration = std::min(1.0f, hf.frustration + 0.3f);
            hf.frustration_ev = ev;
        }
    }
    // Knights raise castles on their fees, in danger.
    for (uint32_t f = 0; f < FE.size(); ++f) {
        const Fee& fe = FE[f];
        if (!fe.province || state_.cell_castle[fe.cell] >= (masons[fe.cell] ? 2 : 1)) continue;
        const Province& pr = PR[fe.province - 1];
        if (!pr.polity || pr.polity > np) continue;   // (its province broke away this year)
        const float th = threat(pr);
        if (th <= 0) continue;
        Rng rng(state_.seed, SYS_FEUDAL, uint64_t(f) * 8 + 6, uint64_t(yr - kStartYear));
        if (custom(pr.polity - 1) < kKnightCastleCustom) continue;   // (knights fortify only where fiefs are their own)
        if (rng.uniform() < 0.01 * th * (0.5 + custom(pr.polity - 1))) ++state_.cell_castle[fe.cell];
    }
    // Castles in no one's land fall into ruin.
    for (uint32_t c = 0; c < n; ++c) {
        if (!state_.cell_castle[c] || state_.cell_owner[c]) continue;
        if (Rng(state_.seed, SYS_FEUDAL, uint64_t(c) * 8 + 7, uint64_t(yr - kStartYear)).uniform() < 0.01) --state_.cell_castle[c];
    }
    for (uint32_t p = 0; p < np; ++p) {
        if (enfeoffed[p] < 3) continue;
        Event e;
        e.year = yr;
        e.type = EV_KNIGHTS_ENFEOFFED;
        e.culture2 = p;
        e.amount = float(enfeoffed[p]);
        log_event(e);
    }

    // Private wars going on: ravaging, battles, and their ends.
    struct Ravage { uint32_t war; int side; uint32_t cell; };
    std::vector<Ravage> ravage;
    for (uint32_t wi = 0; wi < PW.size(); ++wi) {
        PrivateWar& pw = PW[wi];
        if (pw.ended != kAlive) continue;
        const uint32_t p = pw.polity - 1;
        bool ok = eligible(pw.polity);
        for (int s = 0; s < 2 && ok; ++s) {
            const Province& pr = PR[pw.prov[s] - 1];
            ok = pr.polity == pw.polity && pr.holder && pr.tenure != TEN_APPOINTED;
        }
        if (!ok) {
            end_private_war(wi, PWR_OVERTAKEN, yr, 0);
            continue;
        }
        Rng rng(state_.seed, SYS_FEUDAL, uint64_t(wi) * 8 + 4, uint64_t(yr - kStartYear));
        Province* side[2] = {&PR[pw.prov[0] - 1], &PR[pw.prov[1] - 1]};
        // Each lord ravages the other's land (the one who began it, more).
        for (int s = 0; s < 2; ++s) {
            const uint32_t enemy = pw.prov[1 - s];
            const int raids = s == 0 ? 2 : 1;
            std::vector<uint32_t> land;
            for (uint32_t i = pstart[enemy - 1]; i < pstart[enemy]; ++i)
                if (state_.cell_province[pcell[i]] == enemy) land.push_back(pcell[i]);
            for (int r = 0; r < raids && !land.empty(); ++r) ravage.push_back({wi, s, land[rng.below(uint32_t(land.size()))]});
        }
        float str[2];
        for (int s = 0; s < 2; ++s) str[s] = side[s]->levy + 30.0f;
        str[1] *= 1.0f + 0.5f * float(state_.cell_castle[S[side[1]->town].cell]);   // (a castle at the seat)
        str[0] *= 1.0f + 0.25f * float(state_.cell_castle[S[side[0]->town].cell]);
        if (rng.uniform() < 0.4) {   // a battle
            const int win = rng.uniform() < double(str[0] / (str[0] + str[1])) ? 0 : 1;
            pw.score += win == 0 ? 1.0f : -1.0f;
            ++pw.battles;
            pw.dead += 0.1f * std::min(str[0], str[1]);
            for (int s = 0; s < 2; ++s) {
                const uint32_t h = side[s]->holder - 1;
                if (F[h].died == kAlive && rng.uniform() < (s == win ? 0.03 : 0.12)) {
                    figure_dies(h, 1, pw.cause);
                    pw.fell |= uint8_t(1 << s);
                }
            }
        }
        for (int s = 0; s < 2; ++s) side[s]->purse -= 0.15f * str[s];
        const Polity& po = state_.polities[p];
        state_.polities[p].legitimacy = std::max(0.0f, po.legitimacy - 0.002f);
        add_legitimacy_cause(p, pw.cause, 0.002f);
        // The king imposes his peace; one side wins; or they wear themselves out.
        const Polity& pq = state_.polities[p];
        const int years = yr - pw.started;
        if (pq.ruler && pq.legitimacy > 0.6f &&
            rng.uniform() < 0.3 * (F[pq.ruler - 1].pers[P_DILIGENCE] > 30 ? 1.5 : 1.0)) {
            end_private_war(wi, PWR_CROWN_PEACE, yr, 0);
            continue;
        }
        if (std::fabs(pw.score) >= 3.0f && (std::fabs(pw.score) >= 4.0f || rng.uniform() < 0.5)) {
            const int win = pw.score > 0 ? 0 : 1, lose = 1 - win;
            Province& L = *side[lose];
            const Province& Wn = *side[win];
            const uint32_t lk = pw.prov[lose] - 1, wk = pw.prov[win] - 1;
            const uint8_t keep = state_.cell_castle[S[L.town].cell];
            const bool broken = ((pw.fell >> lose & 1) && keep < 2) || (std::fabs(pw.score) >= 4.0f && keep == 0);
            if (broken && pq.legitimacy < 0.55f && F[Wn.holder - 1].died == kAlive) {
                // He takes the whole province, and puts a son of his house in it.
                const Figure& wf = F[Wn.holder - 1];
                const int32_t born = std::min(yr - 16, wf.born + 20 + int32_t(rng.below(15)));
                const uint32_t h = new_figure(wf.culture, pw.polity, born, 0, Wn.holder, 0, wf.house);
                F[h].role = FR_GOVERNOR;
                if (L.holder && F[L.holder - 1].died == kAlive) {
                    Figure& old = F[L.holder - 1];
                    old.role = FR_NONE;
                    old.frustration = 1.0f;
                    old.frustration_ev = pw.cause;
                }
                L.holder = h + 1;
                L.house = Wn.house;
                L.since = yr;
                L.purse = 0;
                L.heirs = Wn.heirs;
                state_.governors[L.town] = L.holder;
                for (Fee& fe : FE)
                    if (fe.province == lk + 1) fe.lord = Wn.house;
                end_private_war(wi, PWR_PROVINCE_TAKEN, yr, float(L.cells));
                continue;
            }
            // He takes fees: the loser's knights swear to him, or he seizes land of the loser's and gives it to his own.
            float taken = 0;
            for (uint32_t f = 0; f < FE.size() && taken < 3; ++f) {
                Fee& fe = FE[f];
                if (fe.province != lk + 1 || state_.cell_castle[fe.cell] >= 2) continue;   // (a stone keep holds out)
                fe.province = wk + 1;
                fe.lord = Wn.house;
                taken += 1;
            }
            for (uint32_t i = pstart[lk]; i < pstart[lk + 1] && taken < 2; ++i) {
                const uint32_t c = pcell[i];
                while (taken < 2 && cell_fees_[c] + kFeeSize <= kMaxEnfeoffed + 1e-4f) {
                    Fee fe;
                    fe.cell = c;
                    fe.province = wk + 1;
                    fe.lord = Wn.house;
                    fe.since = yr;
                    fe.share = kFeeSize;
                    FE.push_back(fe);
                    cell_fees_[c] += kFeeSize;
                    taken += 1;
                }
            }
            end_private_war(wi, PWR_FEES_TAKEN, yr, taken);
            continue;
        }
        if (years >= 15 || (years >= 2 && (rng.uniform() < 0.2 || (side[0]->purse < 0 && side[1]->purse < 0)))) {
            end_private_war(wi, PWR_TRUCE, yr, 0);
            continue;
        }
    }
    if (!ravage.empty()) {
        Groups& G = state_.groups;
        std::vector<uint32_t> at(n, kNone);
        for (size_t r = 0; r < ravage.size(); ++r)
            if (at[ravage[r].cell] == kNone) at[ravage[r].cell] = uint32_t(r);
        std::vector<float> dead(ravage.size(), 0.0f), taken(ravage.size(), 0.0f);
        for (size_t g = 0; g < G.slots(); ++g) {
            if (G.pop[g] <= 0 || at[G.cell[g]] == kNone || G.bond[g]) continue;
            const uint32_t r = at[G.cell[g]];
            const float shelter = state_.cell_castle[G.cell[g]] ? 0.5f : 1.0f;
            const float d = 0.01f * shelter * G.pop[g], t = 0.3f * shelter * G.stores[g];
            G.pop[g] = std::max(1.0f, G.pop[g] - d);
            G.stores[g] -= t;
            dead[r] += d;
            taken[r] += t;
        }
        for (size_t r = 0; r < ravage.size(); ++r) {
            PrivateWar& pw = PW[ravage[r].war];
            pw.dead += dead[r];
            PR[pw.prov[ravage[r].side] - 1].purse += 0.2f * taken[r];   // (most of the plunder is eaten or spoiled)
        }
    }

    // New private wars: neighbouring lords under a weak crown.
    std::vector<uint64_t> pairs;
    for (uint32_t c = 0; c < n; ++c) {
        const uint32_t a = state_.cell_province[c];
        if (!a) continue;
        for (int j = 0; j < w.neighbour_count(c); ++j) {
            const int32_t m = w.nbrs[6 * size_t(c) + size_t(j)];
            if (m < 0) continue;
            const uint32_t b = state_.cell_province[m];
            if (b && b > a && state_.cell_owner[m] == state_.cell_owner[c]) pairs.push_back(uint64_t(a - 1) << 32 | (b - 1));
        }
    }
    std::sort(pairs.begin(), pairs.end());
    pairs.erase(std::unique(pairs.begin(), pairs.end()), pairs.end());
    for (uint64_t pr2 : pairs) {
        const uint32_t ka = uint32_t(pr2 >> 32), kb = uint32_t(pr2 & 0xFFFFFFFFu);
        const Province& A = PR[ka];
        const Province& B = PR[kb];
        // (Private war is between lords who hold by right of birth, in a realm where that is the custom: Zhou China's
        // lords, Europe's barons; a king's appointed or rewarded servants do not fight each other.)
        if (A.polity != B.polity || !eligible(A.polity) || A.war || B.war || A.tenure != TEN_HEREDITARY || B.tenure != TEN_HEREDITARY ||
            custom(A.polity - 1) < kCastleCustom)
            continue;
        if (!A.holder || !B.holder || F[A.holder - 1].died != kAlive || F[B.holder - 1].died != kAlive) continue;
        const uint32_t p = A.polity - 1;
        const Polity& po = state_.polities[p];
        const float weak = std::clamp((0.7f - po.legitimacy) / 0.4f, 0.0f, 1.25f);
        if (weak <= 0) continue;
        const Figure& fa = F[A.holder - 1];
        const Figure& fb = F[B.holder - 1];
        // The bolder, more ambitious lord is the one who starts it.
        const int sa = fa.pers[P_AMBITION] + fa.pers[P_BOLDNESS], sb = fb.pers[P_AMBITION] + fb.pers[P_BOLDNESS];
        const int first = sa >= sb ? 0 : 1;
        const uint32_t att = first == 0 ? ka : kb, def = first == 0 ? kb : ka;
        const Figure& fx = F[PR[att].holder - 1];
        const float op = opinion(PR[att].holder - 1, PR[def].holder - 1);
        const double pers = std::clamp(1.0 + (fx.pers[P_AMBITION] + fx.pers[P_BOLDNESS]) / 200.0, 0.3, 2.0);
        const double spite = op < 0 ? 1.0 + std::min(2.0, -op / 50.0) : 1.0;
        const double chance = 0.012 * weak * pers * spite * (0.5 + custom(p));
        Rng rng(state_.seed, SYS_FEUDAL, (uint64_t(ka) * 1000003ull + kb) * 8 + 5, uint64_t(yr - kStartYear));
        if (rng.uniform() >= chance) continue;
        PrivateWar pw;
        pw.polity = p + 1;
        pw.prov[0] = att + 1;
        pw.prov[1] = def + 1;
        pw.holder[0] = PR[att].holder;
        pw.holder[1] = PR[def].holder;
        pw.started = yr;
        pw.ended = kAlive;
        Event e;
        e.year = yr;
        e.type = EV_PRIVATE_WAR;
        e.culture2 = p;
        e.cell = PR[att].holder - 1;
        e.cell2 = PR[def].holder - 1;
        e.culture = uint32_t(PW.size());
        e.amount = float(PR[att].town);
        e.amount2 = float(PR[def].town);
        std::vector<CauseLink> causes = legitimacy_causes(p);
        if (fx.frustration_ev) causes.push_back({fx.frustration_ev, fx.frustration});
        pw.cause = log_event(e, causes);
        PW.push_back(pw);
        PR[att].war = PR[def].war = uint32_t(PW.size());
    }
}

}  // namespace sim8
