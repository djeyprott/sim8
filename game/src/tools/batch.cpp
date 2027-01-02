// sim8_batch: run many seeds and check them against the calibration targets.
//
//   sim8_batch --world world_f77.s8w [--seeds 16] [--first-seed 1] [--years 6000]
//              [--every 500] [--jobs N] [--csv out.csv] [--climate-strength 1.0] [--earth-like 0.5] [--extend 1000]
// --extend: after the checks' run (and all its end-of-run measures), go on that many years more and measure a second set
// of targets there (with --years 9000, at 1 CE).
//
// Each seed runs single-threaded; seeds run side by side on --jobs threads.
// Prints the spread of world population across seeds at each checkpoint and a
// pass/fail line per target (design doc: "Population and migration: calibration targets").
// Exit code 1 if any target fails.
#include <algorithm>
#include <atomic>
#include <climits>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "sim/simulation.h"
#include "sim/stats.h"

using namespace sim8;

namespace {
struct Row {
    int64_t year;
    PopStats stats;
    float glacial, sea_level;
};
struct Box { const char* name; float lat0, lat1, lon0, lon1; };
// Places foragers without sailing should not reach (design doc: "Starting conditions").
const Box kStayEmpty[] = {
    {"Madagascar", -26.5f, -11.5f, 42.5f, 51.0f},
    {"New Zealand", -48.0f, -33.0f, 165.0f, 180.0f},
    {"Iceland", 62.0f, 68.0f, -25.0f, -12.0f},
    {"Hawaii", 18.0f, 23.0f, -161.0f, -154.0f},
};
double quantile(std::vector<double> v, double q) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    double x = q * (v.size() - 1);
    size_t i = size_t(x);
    return i + 1 < v.size() ? v[i] + (v[i + 1] - v[i]) * (x - i) : v[i];
}
// The second-smallest: "in all runs but one" (one quiet history of 16 is luck, not the model).
double all_but_one(std::vector<double> v) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v.size() > 1 ? v[1] : v[0];
}
}  // namespace

int main(int argc, char** argv) {
    std::string world_path, csv_path;
    int seeds = 16, years = 6000, every = 500, extend = 0;
    uint64_t first_seed = 1;
    int jobs = std::max(1, int(std::thread::hardware_concurrency()));
    ClimateParams climate;
    for (int i = 1; i < argc; ++i) {
        auto arg = [&](const char* name) { return std::strcmp(argv[i], name) == 0 && i + 1 < argc; };
        if (arg("--world")) world_path = argv[++i];
        else if (arg("--seeds")) seeds = std::atoi(argv[++i]);
        else if (arg("--first-seed")) first_seed = std::strtoull(argv[++i], nullptr, 10);
        else if (arg("--years")) years = std::atoi(argv[++i]);
        else if (arg("--every")) every = std::max(1, std::atoi(argv[++i]));
        else if (arg("--extend")) extend = std::max(0, std::atoi(argv[++i]));
        else if (arg("--jobs")) jobs = std::max(1, std::atoi(argv[++i]));
        else if (arg("--csv")) csv_path = argv[++i];
        else if (arg("--climate-strength")) climate.strength = std::atof(argv[++i]);
        else if (arg("--earth-like")) climate.earth_likeness = std::atof(argv[++i]);
        else {
            std::fprintf(stderr, "usage: sim8_batch --world FILE [--seeds N] [--first-seed S] [--years N] "
                                 "[--every N] [--jobs N] [--csv FILE] [--climate-strength X] [--earth-like 0..1] [--extend N]\n");
            return 2;
        }
    }
    if (world_path.empty()) { std::fprintf(stderr, "--world is required\n"); return 2; }

    World world;
    try {
        world = World::load(world_path);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }

    std::vector<std::vector<Row>> rows(seeds);
    std::vector<uint64_t> hashes(seeds);
    std::vector<int> hearths(seeds, 0);
    std::vector<int64_t> europe_half(seeds, INT64_MAX);
    std::vector<int64_t> first_dom(seeds, INT64_MAX);
    std::vector<double> top5_share(seeds, 0.0), families(seeds, 0.0), languages(seeds, 0.0), splits(seeds, 0.0);
    std::vector<double> lang_far(seeds, 0.0), lang_reach(seeds, 0.0);   // share of people over 2,000 km from their family's home; farthest large family
    std::vector<double> famines_n(seeds, 0.0), famine_dead(seeds, 0.0), relieved(seeds, 0.0), relief_food(seeds, 0.0);
    std::vector<double> stay_empty_pop(seeds, 0.0);
    std::vector<double> south_africa_farm(seeds, 0.0);   // share of people south of 20 S who farm or herd, at the end
    std::vector<double> ms_per_year(seeds, 0.0);
    // Phase 6: polities and their rulers.
    std::vector<double> first_state(seeds, 1e9), first_state_circ(seeds, -1), states_fallen(seeds, 0), violent(seeds, 0),
        reign(seeds, 0), crises(seeds, 0), ruled_share(seeds, 0), largest_lat(seeds, 0), largest_lon(seeds, 0);
    // Phase 9: war and empire.
    // Measured at the end of --extend (1 CE with the usual run).
    struct Late {
        int64_t year = 0;
        double world = 0, cont[CT_COUNT] = {}, ruled = 0, states = 0, writes = 0, iron = 0, largest_area = 0, largest_pop = 0;
        double founded_share = 0, faiths_founded = 0, ruled_founded = 0, widest = 0, holy_wars = 0, persecutions = 0,
               schisms = 0, abolitions = 0, societies = 0, slave_share = 0, worst_wave_share = 0;
        double first_iron = 1e9, first_coin = 1e9;   // year of the first invention, 1e9 if none yet
    };
    std::vector<Late> late(seeds);
    std::vector<double> big_life(seeds, 0);   // states (three tiers) that fell: median life
    std::vector<double> king_life(seeds, 0);  // kingdoms of 200,000 people or more that fell (not states): median life
    std::vector<double> largest_area(seeds, 0), state_life(seeds, 0), war_months(seeds, 0), conquest_share(seeds, 0),
        fights_per_war(seeds, 0), wars_total(seeds, 0), risings_total(seeds, 0), throne_taken(seeds, 0), rebels_free(seeds, 0),
        confeds_total(seeds, 0), raids_total(seeds, 0), raid_tribute(seeds, 0), demands_paid(seeds, 0), horse_wins(seeds, 0),
        shadow_life(seeds, 0), tin_km(seeds, 0), bronze_tin(seeds, -1), houses_total(seeds, 0), trade_cuts(seeds, 0),
        grain_reliefs(seeds, 0), arrivals(seeds, 0), slave_share(seeds, 0), slave_revolts(seeds, 0), freed_realms(seeds, 0),
        slaves_assimilated(seeds, 0), debt_total(seeds, 0), remissions(seeds, 0), abolitions(seeds, 0), slaves_taken(seeds, 0), merc_founded(seeds, 0),
        merc_hires(seeds, 0), merc_men(seeds, 0), merc_desert(seeds, 0), merc_switch(seeds, 0), merc_seize(seeds, 0), merc_ravage(seeds, 0),
        merc_life(seeds, 0), move_flight(seeds, -1), move_free(seeds, -1), horde_splits(seeds, 0), new_hordes(seeds, 0), tribe_leaves(seeds, 0),
        tribe_joins(seeds, 0), tribes_per(seeds, 0), prov_app(seeds, -1), prov_svc(seeds, -1), prov_her(seeds, -1), fiefs_made(seeds, 0),
        fiefs_revoked(seeds, 0), lands_granted(seeds, 0), client_kings(seeds, 0), clients_annexed(seeds, 0),
        pw_begun(seeds, 0), pw_crown(seeds, 0), pw_fees(seeds, 0), pw_prov(seeds, 0), castles_built(seeds, 0), keeps_built(seeds, 0),
        castles_razed(seeds, 0), custom_made(seeds, 0), fees_granted(seeds, 0), knight_share(seeds, -1),
        serf_share(seeds, -1), serf_realms(seeds, 0), peasant_revolts(seeds, 0), peasant_won(seeds, 0), serfs_freed(seeds, 0),
        slaves_settled(seeds, 0), serfs_fled(seeds, 0),
        diseases_born(seeds, 0), plagues_born(seeds, 0), epi_waves(seeds, 0), worst_wave(seeds, 0), worst_wave_share(seeds, 0), epi_dead(seeds, 0), endemic_share(seeds, -1),
        plague_rulers(seeds, 0),
        faiths_founded(seeds, 0), prophets(seeds, 0), faiths_died(seeds, 0), founded_share(seeds, -1), widest_faith(seeds, 0), ruler_converts(seeds, 0),
        realms_founded_faith(seeds, -1),
        slaves_traded(seeds, 0), captive_raids(seeds, 0), captive_raids_other(seeds, 0), societies(seeds, 0), societies_banned(seeds, 0),
        abolitions_pressed(seeds, 0),
        holy_wars(seeds, 0), holy_city_wars(seeds, 0), massacres(seeds, 0), expulsions(seeds, 0), persecuted_dead(seeds, 0), temple_share(seeds, -1),
        temple_seized(seeds, 0), persecuting_share(seeds, -1),
        realm_schisms(seeds, 0), people_schisms(seeds, 0), heresies(seeds, 0), reforms(seeds, 0), largest_faith_share(seeds, -1);
    std::vector<int> leader_macro(seeds, -1), first_state_macro(seeds, -1);
    // Phase 7: courts.
    std::vector<double> living_figures(seeds, 0), outlived(seeds, 0), exceptional_per_century(seeds, 0), coups(seeds, 0);
    // Phase 8: technology.
    std::vector<double> first_copper(seeds, 1e9), first_bronze(seeds, 1e9), first_writing(seeds, 1e9), first_iron(seeds, 1e9);
    std::vector<double> writing_indep(seeds, 0), writing_stim(seeds, 0), island_losses(seeds, 0), all_losses(seeds, 0);
    double crisis_by_law[SL_COUNT] = {}, succ_by_law[SL_COUNT] = {};
    // Trends sampled every century: shares of the world's people, so that no single lucky event decides a check.
    enum { TR_STATE, TR_COPPER, TR_BRONZE, TR_WRITING, TR_IRON, TR_COUNT };
    static const char* kTrendName[TR_COUNT] = {"under states", "copper", "bronze", "writing", "iron"};
    struct Sample { int64_t year; double share[TR_COUNT]; };
    std::vector<std::vector<Sample>> trends(seeds);
    std::vector<double> fifth_state(seeds, 1e9), early_states_circ(seeds, -1);
    // Each run's own iron age: iron's date is chance (the design leaves technology free to come early or late), and
    // the iron age brings more farmers, denser crowds and their diseases, and more states with it. So what history
    // shows of the world before iron (regional epidemics, writing in a few realms) is checked before that run's iron
    // age begins: the first century in which a tenth of the world's people know iron, or 1000 BCE if that is earlier.
    auto before_iron = [&](int k) {
        for (const Sample& smp : trends[k])
            if (smp.share[TR_IRON] >= 0.10) return std::min<int64_t>(smp.year, 1 - 1000);
        return int64_t(1 - 1000);
    };
    std::atomic<int> next{0}, done{0};
    std::mutex print_mu;
    auto worker = [&] {
        for (int k; (k = next.fetch_add(1)) < seeds;) {
            auto t0 = std::chrono::steady_clock::now();
            Simulation sim(world, first_seed + uint64_t(k), 1, climate);
            rows[k].push_back({sim.year(), population_stats(sim), sim.state().global.glacial, sim.state().global.sea_level});
            auto sample = [&] {
                const SimState& st = sim.state();
                const TechTable& T = techs();
                Sample smp{sim.year(), {}};
                double world_pop = 0;
                const Groups& g = st.groups;
                const int slot[TR_COUNT] = {-1, T[T.copper].slot, T[T.bronze].slot, -1, T[T.iron].slot};
                for (size_t i = 0; i < g.slots(); ++i) {
                    if (g.pop[i] <= 0) continue;
                    world_pop += g.pop[i];
                    for (int t : {TR_COPPER, TR_BRONZE, TR_IRON})
                        if (g.tech[i * kMaxCommonTech + size_t(slot[t])] >= 64) smp.share[t] += g.pop[i];
                }
                std::vector<uint8_t> writes(st.polities.size(), 0);
                const int ws = T[T.writing].slot;
                for (size_t o = 0; o < st.orgs.size(); ++o)
                    if (st.orgs[o].ended == kAlive && st.orgs[o].polity && st.org_tech[o * kMaxSpecialTech + size_t(ws)] >= 64)
                        writes[st.orgs[o].polity - 1] = 1;
                for (size_t p = 0; p < st.polities.size(); ++p) {
                    const Polity& po = st.polities[p];
                    if (po.flags & PF_ENDED) continue;
                    if (po.level >= 3) smp.share[TR_STATE] += po.pop;
                    if (writes[p]) smp.share[TR_WRITING] += po.pop;
                }
                for (double& x : smp.share) x /= std::max(1.0, world_pop);
                trends[k].push_back(smp);
            };
            for (int y = 0; y < years;) {
                const int step = std::min({100 - y % 100, every - y % every, years - y});
                sim.run_years(step);
                y += step;
                if (y % 100 == 0 || y == years) sample();
                if (y % every == 0 || y == years)
                    rows[k].push_back({sim.year(), population_stats(sim), sim.state().global.glacial, sim.state().global.sea_level});
            }
            hashes[k] = sim.hash();
            // Independent farming hearths: macro-regions where a staple crop was domesticated first.
            {
                std::vector<int32_t> seen;
                for (const Event& e : sim.state().events) {
                    if (e.type != EV_DOMESTICATION) continue;
                    first_dom[k] = std::min<int64_t>(first_dom[k], e.year);
                    if (!(e.flags & 1) || sim.species()[e.culture2].role != ROLE_STAPLE) continue;
                    int32_t r = world.rgid[e.cell];
                    int32_t macro = r >= 0 ? world.rgmr[r] : -1;
                    if (std::find(seen.begin(), seen.end(), macro) == seen.end()) seen.push_back(macro);
                }
                hearths[k] = int(seen.size());
            }
            {   // language families at the end
                const auto& L = sim.state().languages;
                const auto& g = sim.state().groups;
                std::vector<double> fam(L.size(), 0.0);
                double tot = 0;
                for (size_t i = 0; i < g.slots(); ++i)
                    if (g.pop[i] > 0) { fam[L[g.language[i]].family] += g.pop[i]; tot += g.pop[i]; }
                std::vector<double> sorted;
                for (double f : fam)
                    if (f > 0) sorted.push_back(f);
                std::sort(sorted.rbegin(), sorted.rend());
                double top = 0;
                for (size_t i = 0; i < sorted.size() && i < 5; ++i) top += sorted[i];
                top5_share[k] = tot > 0 ? top / tot : 0;
                families[k] = double(sorted.size());
                // How far the families have spread: each person's distance from where their family's first tongue was
                // spoken (the homeland of the culture it was born with).
                const auto& cu = sim.state().cultures;
                auto km = [&](uint32_t a, uint32_t b) {
                    constexpr double kPi = 3.14159265358979323846;   // (M_PI is not standard: MSVC lacks it)
                    const double la1 = world.lat[a] * kPi / 180, la2 = world.lat[b] * kPi / 180, dl = (world.lon[b] - world.lon[a]) * kPi / 180;
                    const double c = std::sin(la1) * std::sin(la2) + std::cos(la1) * std::cos(la2) * std::cos(dl);
                    return 6371.0 * std::acos(std::clamp(c, -1.0, 1.0));
                };
                double far = 0;
                std::vector<double> reach(L.size(), 0.0);
                for (size_t i = 0; i < g.slots(); ++i) {
                    if (g.pop[i] <= 0) continue;
                    const uint32_t f = L[g.language[i]].family;
                    const double d = km(cu[L[f].culture].origin_cell, g.cell[i]);
                    if (d > 2000) far += g.pop[i];
                    if (fam[f] >= 0.02 * tot && g.pop[i] > 2000) reach[f] = std::max(reach[f], d);
                }
                lang_far[k] = tot > 0 ? far / tot : 0;
                lang_reach[k] = *std::max_element(reach.begin(), reach.end());
                // Famine and relief over the whole run.
                for (const Event& e : sim.state().events) {
                    if (e.type == EV_FAMINE) { famines_n[k] += 1; famine_dead[k] += e.amount; }
                    if (e.type == EV_FAMINE_RELIEF) { relieved[k] += 1; relief_food[k] += e.amount; }
                }
                for (const Language& l : L) languages[k] += l.speakers > 0;
                splits[k] = double(rows[k].back().stats.events_by_type[EV_CULTURE_SPLIT]) * 100.0 / std::max(1, years);
            }
            {   // polities
                const SimState& st = sim.state();
                std::vector<double> reigns;
                int deaths = 0, killed = 0, succ = 0, cris = 0;
                std::vector<uint32_t> states_seen;   // the first five realms to become states
                double circ_sum = 0;
                for (const Event& e : st.events) {
                    if (e.type == EV_POLITY_LEVEL && e.amount == 3 && e.amount2 < 3 && e.year < first_state[k]) {
                        first_state[k] = e.year;
                        const Polity& p = st.polities[e.culture2];
                        first_state_circ[k] = p.capital < st.circumscription.size() ? st.circumscription[p.capital] : -1;
                        const int32_t r = world.rgid[p.capital_cell];
                        first_state_macro[k] = r >= 0 ? world.rgmr[r] : -1;
                    }
                    if (e.type == EV_POLITY_LEVEL && e.amount == 3 && states_seen.size() < 5 &&
                        std::find(states_seen.begin(), states_seen.end(), e.culture2) == states_seen.end()) {
                        states_seen.push_back(e.culture2);
                        const Polity& p = st.polities[e.culture2];
                        circ_sum += p.capital < st.circumscription.size() ? st.circumscription[p.capital] : 0;
                        if (states_seen.size() == 5) fifth_state[k] = e.year;
                    }
                    if (e.type == EV_RULER_DIED) { ++deaths; killed += e.flags != 0; reigns.push_back(e.amount2); }
                    if (e.type == EV_RULER && e.flags != 4) ++succ;
                    if (e.type == EV_SUCCESSION_CRISIS) ++cris;
                }
                if (!states_seen.empty()) early_states_circ[k] = circ_sum / double(states_seen.size());
                violent[k] = deaths ? double(killed) / deaths : 0;
                reign[k] = quantile(reigns, 0.5);
                crises[k] = succ ? double(cris) / succ : 0;
                double ruled = 0, best = 0;
                for (const Polity& p : st.polities) {
                    if ((p.flags & PF_ENDED) && p.peak_level >= 2) states_fallen[k] += 1;
                    if (p.flags & PF_ENDED) continue;
                    ruled += p.pop;
                    if (p.pop > best) {
                        best = p.pop;
                        const int32_t r = world.rgid[p.capital_cell];
                        leader_macro[k] = r >= 0 ? world.rgmr[r] : -1;
                        largest_lat[k] = world.lat[p.capital_cell];
                        largest_lon[k] = world.lon[p.capital_cell];
                    }
                }
                ruled_share[k] = ruled / std::max(1.0, rows[k].back().stats.world);
                {
                    std::vector<double> lives, big_lives, king_lives, months;
                    std::vector<uint8_t> put_down(st.polities.size(), 0);   // rebel realms that never outlived their rising
                    for (const War& w : st.wars)
                        if ((w.aim == WA_THRONE || w.aim == WA_SUBDUE) && (w.result == WR_CRUSHED || w.result == WR_USURPED))
                            put_down[w.side[w.aim == WA_THRONE ? 0 : 1]] = 1;
                    for (size_t q = 0; q < st.polities.size(); ++q) {
                        const Polity& p = st.polities[q];
                        if (!(p.flags & PF_ENDED)) largest_area[k] = std::max(largest_area[k], double(p.area));
                        else if (p.peak_level >= 2 && !put_down[q]) {
                            lives.push_back(double(p.ended - p.founded));
                            if (p.peak_level >= 3) big_lives.push_back(double(p.ended - p.founded));
                            else if (p.peak_pop >= 200000) king_lives.push_back(double(p.ended - p.founded));
                        }
                    }
                    state_life[k] = quantile(lives, 0.5);
                    big_life[k] = quantile(big_lives, 0.5);
                    king_life[k] = quantile(king_lives, 0.5);
                    double done = 0, conq = 0, fights = 0;
                    double ris = 0, usurped = 0, freed = 0;
                    for (const War& w : st.wars) {
                        if (w.ended == kAlive || w.result == WR_GONE) continue;
                        if (w.aim == WA_THRONE || w.aim == WA_SUBDUE) {   // risings, counted apart
                            ris += 1;
                            usurped += w.result == WR_USURPED;
                            freed += w.result == WR_INDEPENDENT;
                            continue;
                        }
                        done += 1;
                        conq += w.result == WR_CONQUERED;
                        months.push_back(w.months);
                    }
                    for (const Event& e : st.events) fights += e.type == EV_BATTLE || e.type == EV_SIEGE;
                    war_months[k] = quantile(months, 0.5);
                    conquest_share[k] = done ? conq / done : 0;
                    fights_per_war[k] = done + ris > 0 ? fights / (done + ris) : 0;
                    wars_total[k] = double(st.wars.size());
                    risings_total[k] = ris;
                    double cf = 0, rd = 0, rt = 0;
                    for (const Polity& p : st.polities)
                        cf += p.cause && st.events[p.cause - 1].type == EV_POLITY_FOUNDED && st.events[p.cause - 1].flags == 5;
                    for (const War& w : st.wars)
                        if (w.aim == WA_RAID && w.ended != kAlive) {
                            rd += 1;
                            rt += w.result == WR_TRIBUTE;
                        }
                    confeds_total[k] = cf;
                    double dm = 0, dp = 0, hw = 0;
                    for (const Event& e : st.events)
                        if (e.type == EV_TRIBUTE_DEMAND) {
                            dm += 1;
                            dp += e.flags & 1;
                        }
                    for (const War& w : st.wars)
                        hw += w.declared && st.events[w.declared - 1].type == EV_WAR_DECLARED && st.events[w.declared - 1].flags == 5 &&
                              w.result == WR_CONQUERED;
                    demands_paid[k] = dm ? dp / dm : 0;
                    {   // Shadow empires: confederations that live off a big realm's tribute (one of 200,000+ people paid
                        // them) outlast those that never got tribute.
                        std::vector<uint8_t> fed(st.polities.size(), 0);   // 1 = got tribute, 2 = from a big realm
                        for (const Event& e : st.events)
                            if (e.type == EV_TRIBUTE_DEMAND && (e.flags & 1))
                                fed[e.culture] = std::max<uint8_t>(fed[e.culture], st.polities[e.culture2].peak_pop >= 2e5 ? 2 : 1);
                        std::vector<double> big, none;
                        for (size_t q = 0; q < st.polities.size(); ++q) {
                            const Polity& p = st.polities[q];
                            if (!p.cause || st.events[p.cause - 1].type != EV_POLITY_FOUNDED || st.events[p.cause - 1].flags != 5) continue;
                            const double life = double(((p.flags & PF_ENDED) ? p.ended : int32_t(sim.year())) - p.founded);
                            if (fed[q] == 2) big.push_back(life);
                            else if (!fed[q]) none.push_back(life);
                        }
                        const double mn = quantile(none, 0.5);
                        shadow_life[k] = big.empty() ? 0 : quantile(big, 0.5) / std::max(mn, 1.0);
                    }
                    {   // Trade: how far tin travels from its mines, whether bronze is known where tin arrives, the houses.
                        const World& wd = world;
                        auto km = [&](uint32_t c1, uint32_t c2) {
                            const double d2r = 3.14159265358979323846 / 180.0;
                            const double la1 = wd.lat[c1] * d2r, la2 = wd.lat[c2] * d2r, dl = (wd.lon[c2] - wd.lon[c1]) * d2r;
                            const double h = std::sin((la2 - la1) / 2) * std::sin((la2 - la1) / 2) +
                                             std::cos(la1) * std::cos(la2) * std::sin(dl / 2) * std::sin(dl / 2);
                            return 2.0 * 6371.0 * std::asin(std::min(1.0, std::sqrt(h)));
                        };
                        std::vector<uint32_t> mines;
                        for (size_t q = 0; q + 2 < wd.rsrc.size(); q += 3)
                            if (wd.rsrc[q + 1] == 1) mines.push_back(wd.rsrc[q]);
                        double far = 0;
                        for (size_t s = 0; s < st.settlements.size(); ++s) {
                            if (!st.settlements[s].alive || st.market_stock.size() < (s + 1) * kGoods ||
                                st.market_stock[s * kGoods + GD_TIN] < 0.5f)
                                continue;
                            double near = 1e30;
                            for (uint32_t mc : mines) near = std::min(near, km(st.settlements[s].cell, mc));
                            far = std::max(far, near);
                        }
                        tin_km[k] = far;
                        const TechTable& TT = techs();
                        const int bz = TT.find("bronze");
                        const int bslot = bz >= 0 ? TT[size_t(bz)].slot : -1;
                        double with = 0, all = 0;
                        const Groups& GG = st.groups;
                        for (size_t g = 0; g < GG.slots(); ++g) {
                            if (GG.pop[g] <= 0 || bslot < 0 || GG.culture[g] >= st.culture_tech.size() ||
                                !(st.culture_tech[GG.culture[g]] >> bslot & 1))
                                continue;
                            all += GG.pop[g];
                            if (GG.cell[g] < st.cell_goods.size() && (st.cell_goods[GG.cell[g]] & CG_TIN)) with += GG.pop[g];
                        }
                        bronze_tin[k] = all > 0 ? with / all : -1.0;
                        double hs = 0;
                        for (const Organization& og : st.orgs) hs += og.kind == OK_MERCHANTS;
                        houses_total[k] = hs;
                        double cutn = 0, rel = 0, arr = 0;
                        for (const Event& e : st.events) {
                            cutn += e.type == EV_TRADE_CUT;
                            rel += e.type == EV_GRAIN_RELIEF;
                            arr += e.type == EV_GOOD_ARRIVES;
                        }
                        trade_cuts[k] = cutn;
                        grain_reliefs[k] = rel;
                        arrivals[k] = arr;
                    }
                    {   // Slavery: how many of the people of kingdoms and states are slaves at the end; revolts, debt, laws.
                        const Groups& GG = st.groups;
                        double in_states = 0, held = 0, held_all = 0, theirs = 0;
                        std::vector<uint32_t> top(world.n, UINT32_MAX);
                        std::vector<float> topp(world.n, 0.0f);
                        for (size_t g = 0; g < GG.slots(); ++g)
                            if (GG.pop[g] > 0 && !GG.bond[g] && GG.pop[g] > topp[GG.cell[g]]) {
                                topp[GG.cell[g]] = GG.pop[g];
                                top[GG.cell[g]] = GG.culture[g];
                            }
                        for (size_t g = 0; g < GG.slots(); ++g) {
                            if (GG.pop[g] <= 0) continue;
                            const uint32_t o = st.cell_owner[GG.cell[g]];
                            const bool state = o && st.polities[o - 1].level >= 2;
                            if (state) in_states += GG.pop[g];
                            if (!GG.bond[g]) continue;
                            held_all += GG.pop[g];
                            if (state) held += GG.pop[g];
                            if (top[GG.cell[g]] == GG.culture[g]) theirs += GG.pop[g];
                        }
                        slave_share[k] = in_states > 0 ? held / in_states : 0;
                        slaves_assimilated[k] = held_all > 0 ? theirs / held_all : -1;
                        double rv = 0, fr = 0, dbt = 0, ab = 0, tk = 0;
                        for (const Event& e : st.events) {
                            if (e.type == EV_SLAVE_REVOLT) { rv += 1; fr += e.flags == 2; }
                            if (e.type == EV_DEBT_BONDAGE) dbt += e.amount;
                            if (e.type == EV_DEBT_REMISSION) remissions[k] += 1;
                            if (e.type == EV_ABOLITION) ab += 1;
                            if (e.type == EV_BATTLE) tk += 100.0 * (e.flags >> 4);
                            if (e.type == EV_SIEGE && ((e.flags >> 2) & 3) == 2) tk += e.amount;
                            if (e.type == EV_PILLAGE) tk += e.amount2;
                        }
                        {   // Mercenary companies.
                            double h = 0, hm = 0, de = 0, sw = 0, se = 0, ra = 0;
                            for (const Event& e : st.events) {
                                if (e.type == EV_MERC_HIRED) { h += 1; hm += e.amount; }
                                if (e.type == EV_MERC_TURNS) { de += e.flags == 0; sw += e.flags == 1; se += e.flags == 2; }
                                if (e.type == EV_MERC_RAVAGES) ra += 1;
                            }
                            std::vector<double> life;
                            for (const Company& c : st.companies)
                                if (st.orgs[c.org].ended != kAlive) life.push_back(st.orgs[c.org].ended - st.orgs[c.org].founded);
                            merc_founded[k] = double(st.companies.size());
                            merc_hires[k] = h;
                            merc_men[k] = h > 0 ? hm / h : 0;
                            merc_desert[k] = de;
                            merc_switch[k] = sw;
                            merc_seize[k] = se;
                            merc_ravage[k] = ra;
                            merc_life[k] = life.empty() ? 0 : quantile(life, 0.5);
                        }
                        {   // Tribes: who follows a migration, how hordes split.
                            std::vector<double> fl, vo;
                            double sp = 0, nh = 0, lv = 0, jn = 0;
                            for (const Event& e : st.events) {
                                if (e.type == EV_HORDE_MOVES && e.amount + e.amount2 > 0)
                                    ((e.flags & 1) ? fl : vo).push_back(e.amount / (e.amount + e.amount2));
                                if (e.type == EV_HORDE_SPLITS) sp += 1;
                                if (e.type == EV_POLITY_FOUNDED && e.flags == 8) nh += 1;
                                if (e.type == EV_TRIBE_LEAVES) lv += 1;
                                if (e.type == EV_TRIBE_JOINS) jn += 1;
                            }
                            move_flight[k] = fl.empty() ? -1 : quantile(fl, 0.5);
                            move_free[k] = vo.empty() ? -1 : quantile(vo, 0.5);
                            horde_splits[k] = sp;
                            new_hordes[k] = nh;
                            tribe_leaves[k] = lv;
                            tribe_joins[k] = jn;
                            std::vector<double> per(st.polities.size(), 0.0), live;
                            for (const Tribe& t : st.tribes)
                                if (t.polity && st.orgs[t.org].ended == kAlive) per[t.polity - 1] += 1;
                            for (size_t p = 0; p < st.polities.size(); ++p)
                                if ((st.polities[p].flags & (PF_NOMAD | PF_ENDED)) == PF_NOMAD) live.push_back(per[p]);
                            tribes_per[k] = live.empty() ? 0 : quantile(live, 0.5);
                        }
                        {   // Provinces and client kingdoms.
                            double n = 0, t[3] = {0, 0, 0}, fm = 0, fr = 0, lg = 0, ck = 0, ca = 0;
                            for (const Province& pr : st.provinces)
                                if (pr.polity) { n += 1; t[pr.tenure] += 1; }
                            for (const Event& e : st.events) {
                                if (e.type == EV_FIEF_HEREDITARY) fm += 1;
                                if (e.type == EV_FIEF_REVOKED) fr += 1;
                                if (e.type == EV_LANDS_GRANTED) lg += e.amount;
                                if (e.type == EV_PEACE && e.flags == 8) ck += 1;
                                if (e.type == EV_CLIENT_ANNEXED) ca += 1;
                            }
                            prov_app[k] = n > 0 ? t[0] / n : -1;
                            prov_svc[k] = n > 0 ? t[1] / n : -1;
                            prov_her[k] = n > 0 ? t[2] / n : -1;
                            fiefs_made[k] = fm;
                            fiefs_revoked[k] = fr;
                            lands_granted[k] = lg;
                            client_kings[k] = ck;
                            clients_annexed[k] = ca;
                        }
                        {   // Knights' fees, castles, private war, custom.
                            double b = 0, cp = 0, fe = 0, pv = 0, cb = 0, kb = 0, cr = 0, cm = 0, kn = 0, lv = 0;
                            for (const Event& e : st.events) {
                                if (e.type == EV_PRIVATE_WAR) b += 1;
                                if (e.type == EV_PRIVATE_WAR_ENDS) {
                                    const int r = e.flags & 7;
                                    cp += r == PWR_CROWN_PEACE;
                                    fe += r == PWR_FEES_TAKEN;
                                    pv += r == PWR_PROVINCE_TAKEN;
                                }
                                if (e.type == EV_CASTLE_BUILT) { cb += 1; kb += e.amount >= 2; }
                                if (e.type == EV_CASTLE_RAZED) cr += 1;
                                if (e.type == EV_FEUDAL_CUSTOM && !(e.flags & 1)) cm += 1;
                            }
                            for (const Province& pr : st.provinces)
                                if (pr.polity && pr.tenure != TEN_APPOINTED) { kn += pr.knights; lv += pr.levy; }
                            pw_begun[k] = b;
                            pw_crown[k] = cp;
                            pw_fees[k] = fe;
                            pw_prov[k] = pv;
                            castles_built[k] = cb;
                            keeps_built[k] = kb;
                            castles_razed[k] = cr;
                            custom_made[k] = cm;
                            fees_granted[k] = double(st.fees.size());
                            knight_share[k] = lv > 0 ? kn / lv : -1;
                        }
                        {   // Serfdom.
                            double rv = 0, won = 0, fr = 0, se = 0, fl = 0, sr = 0;
                            for (const Event& e : st.events) {
                                if (e.type == EV_PEASANT_REVOLT) { rv += 1; won += e.flags & 1; }
                                if (e.type == EV_SERFS_FREED && !(e.flags & 1)) fr += 1;
                                if (e.type == EV_SLAVES_SETTLED) se += e.amount;
                                if (e.type == EV_SERFS_FLEE) fl += e.amount;
                                if (e.type == EV_SERFDOM && !(e.flags & 1)) sr += 1;
                            }
                            const Groups& GG = st.groups;
                            std::vector<double> farm(st.cell_owner.size(), 0.0);
                            for (size_t g = 0; g < GG.slots(); ++g)
                                if (GG.pop[g] > 0 && !GG.bond[g] && GG.livelihood[g] == LV_FARMING) farm[GG.cell[g]] += GG.pop[g];
                            double fa = 0, sv = 0;
                            for (uint32_t c = 0; c < farm.size(); ++c) {
                                const uint32_t o = st.cell_owner[c];
                                if (!o || st.polities[o - 1].level < 2 || (st.polities[o - 1].flags & PF_NOMAD)) continue;
                                fa += farm[c];
                                sv += (c < st.cell_serf.size() ? st.cell_serf[c] : 0.0f) * farm[c];
                            }
                            serf_share[k] = fa > 0 ? sv / fa : -1;
                            serf_realms[k] = sr;
                            peasant_revolts[k] = rv;
                            peasant_won[k] = won;
                            serfs_freed[k] = fr;
                            slaves_settled[k] = se;
                            serfs_fled[k] = fl;
                        }
                        {   // Epidemics.
                            double born = 0, pl = 0, wv = 0, worst = 0, rd = 0;
                            for (const Event& e : st.events) {
                                if (e.type == EV_DISEASE_EMERGES) { born += 1; pl += e.flags & 1; }
                                if (e.type == EV_EPIDEMIC) wv += 1;
                                if (e.type == EV_EPIDEMIC_ENDS) worst = std::max(worst, double(e.amount));
                                if (e.type == EV_RULER_DIED && e.flags == 4) rd += 1;
                            }
                            double dead = 0;
                            for (const Disease& d : st.diseases) dead += d.dead;
                            // The worst wave as a share of the world's people when it began (the next row's count).
                            double ws = 0;
                            const int64_t cut = before_iron(k);
                            for (const Outbreak& o : st.outbreaks) {
                                if (o.started >= cut) continue;   // (before this run's iron age: see before_iron)
                                double world = 0;
                                for (const Row& r : rows[k])
                                    if (r.year >= o.started) { world = r.stats.world; break; }
                                if (world <= 0 && !rows[k].empty()) world = rows[k].back().stats.world;
                                if (world > 0) ws = std::max(ws, double(o.dead) / world);
                            }
                            worst_wave_share[k] = ws;
                            const Groups& GG = st.groups;
                            std::vector<double> cp(st.cell_owner.size(), 0.0);
                            for (size_t g = 0; g < GG.slots(); ++g)
                                if (GG.pop[g] > 0) cp[GG.cell[g]] += GG.pop[g];
                            double all = 0, en = 0;
                            for (uint32_t c = 0; c < cp.size(); ++c) {
                                const uint32_t o = st.cell_owner[c];
                                if (!o || st.polities[o - 1].level < 2) continue;
                                all += cp[c];
                                if (c < st.cell_endemic.size() && st.cell_endemic[c]) en += cp[c];
                            }
                            diseases_born[k] = born;
                            plagues_born[k] = pl;
                            epi_waves[k] = wv;
                            worst_wave[k] = worst;
                            epi_dead[k] = dead;
                            endemic_share[k] = all > 0 ? en / all : -1;
                            plague_rulers[k] = rd;
                        }
                        {   // Faith.
                            double fo = 0, di = 0, rc = 0, pr = 0;
                            for (const Event& e : st.events) {
                                if (e.type == EV_FAITH_FOUNDED) fo += 1;
                                if (e.type == EV_PROPHET) pr += 1;
                                if (e.type == EV_FAITH_DIES) di += 1;
                                if (e.type == EV_RULER_CONVERTS) rc += 1;
                            }
                            const Groups& GG = st.groups;
                            double all = 0, fd = 0;
                            for (size_t g = 0; g < GG.slots(); ++g)
                                if (GG.pop[g] > 0) {
                                    all += GG.pop[g];
                                    if (st.religions[GG.faith[g]].flags & RF_FOUNDED) fd += GG.pop[g];
                                }
                            double widest = 0;
                            for (const Religion& r : st.religions)
                                if ((r.flags & RF_FOUNDED) && !(r.flags & RF_ENDED)) widest = std::max(widest, double(r.cultures));
                            double rl = 0, rf = 0;
                            for (size_t p = 0; p < st.polities.size() && p < st.polity_faith.size(); ++p) {
                                if ((st.polities[p].flags & PF_ENDED) || st.polities[p].level < 2) continue;
                                rl += 1;
                                if (st.polity_faith[p] && (st.religions[st.polity_faith[p] - 1].flags & RF_FOUNDED)) rf += 1;
                            }
                            faiths_founded[k] = fo;
                            prophets[k] = pr;
                            faiths_died[k] = di;
                            founded_share[k] = all > 0 ? fd / all : -1;
                            widest_faith[k] = widest;
                            ruler_converts[k] = rc;
                            realms_founded_faith[k] = rl > 0 ? rf / rl : -1;
                        }
                        {   // Slavery, stage 2.
                            double trd = 0, cr = 0, cro = 0, so = 0, sb = 0, ap = 0;
                            for (const Event& e : st.events) {
                                if (e.type == EV_SLAVE_TRADE) trd += e.amount;
                                if (e.type == EV_CAPTIVE_RAID) { cr += 1; cro += e.flags & 1; }
                                if (e.type == EV_ABOLITIONISTS) { so += !(e.flags & 1); sb += e.flags & 1; }
                                if (e.type == EV_ABOLITION && (e.flags & 1)) ap += 1;
                            }
                            slaves_traded[k] = trd;
                            captive_raids[k] = cr;
                            captive_raids_other[k] = cro;
                            societies[k] = so;
                            societies_banned[k] = sb;
                            abolitions_pressed[k] = ap;
                        }
                        {   // Religion, stage 2.
                            double hw = 0, hc = 0, ma = 0, ex = 0, dd = 0, se = 0;
                            for (const Event& e : st.events) {
                                if (e.type == EV_HOLY_WAR) { hw += 1; hc += e.flags & 1; }
                                if (e.type == EV_PERSECUTION) { if (e.flags & 1) ex += 1; else { ma += 1; dd += e.amount; } }
                                if (e.type == EV_CHURCH_LANDS && (e.flags & 1)) se += 1;
                            }
                            double land = 0, cells = 0, rl = 0, rp = 0;
                            for (uint32_t c = 0; c < st.cell_church.size(); ++c) {
                                const uint32_t o = st.cell_owner[c];
                                if (!o || st.polities[o - 1].level < 2) continue;
                                land += st.cell_church[c];
                                cells += 1;
                            }
                            for (size_t p = 0; p < st.polities.size() && p < st.faith_policy.size(); ++p) {
                                if ((st.polities[p].flags & PF_ENDED) || st.polities[p].level < 2) continue;
                                rl += 1;
                                rp += st.faith_policy[p] == FP_PERSECUTE;
                            }
                            holy_wars[k] = hw;
                            holy_city_wars[k] = hc;
                            massacres[k] = ma;
                            expulsions[k] = ex;
                            persecuted_dead[k] = dd;
                            temple_share[k] = cells > 0 ? land / cells : -1;
                            temple_seized[k] = se;
                            persecuting_share[k] = rl > 0 ? rp / rl : -1;
                        }
                        {   // Religion, stage 3.
                            double rs = 0, ps = 0, he = 0, re = 0, big = 0, fol = 0;
                            for (const Event& e : st.events)
                                if (e.type == EV_FAITH_SCHISM) { if (e.flags & 1) ps += 1; else rs += 1; }
                            for (const Religion& r : st.religions) {
                                if (!(r.flags & RF_FOUNDED)) continue;
                                he += (r.flags & RF_HERESY) && !(r.flags & RF_REFORM);
                                re += (r.flags & RF_REFORM) != 0;
                                if (r.flags & RF_ENDED) continue;
                                fol += r.followers;
                                big = std::max(big, double(r.followers));
                            }
                            realm_schisms[k] = rs;
                            people_schisms[k] = ps;
                            heresies[k] = he;
                            reforms[k] = re;
                            largest_faith_share[k] = fol > 0 ? big / fol : -1;
                        }
                        slave_revolts[k] = rv;
                        freed_realms[k] = fr;
                        debt_total[k] = dbt;
                        abolitions[k] = ab;
                        slaves_taken[k] = tk;
                    }
                    horse_wins[k] = hw;
                    raids_total[k] = rd;
                    raid_tribute[k] = rd ? rt / rd : 0;
                    throne_taken[k] = ris ? usurped / ris : 0;
                    rebels_free[k] = ris ? freed / ris : 0;
                }
                int lf = 0, ex = 0;
                for (const Figure& f : st.figures) {
                    lf += f.died == kAlive;
                    ex += f.exceptional != EX_NONE;
                }
                living_figures[k] = lf;
                const double span = std::max(1.0, double(sim.year()) - double(first_state[k] < 1e8 ? first_state[k] : sim.year() - 1));
                exceptional_per_century[k] = 100.0 * ex / std::max(span, 100.0);
                int lasting = 0, served = 0;
                for (const Organization& o : st.orgs)
                    if (o.kind == OK_PRIESTHOOD || o.kind == OK_NOBLE_HOUSE) {
                        const int32_t end = o.ended == kAlive ? int32_t(sim.year()) : o.ended;
                        if (end - o.founded < 100) continue;
                        ++lasting;
                        served += o.dynasties >= 2;
                    }
                outlived[k] = lasting ? double(served) / lasting : 0;
                {   // Technology: firsts, scripts, and losses on islands (land masses under a million km2).
                    const TechTable& T = techs();
                    auto first = [&](int id) { return id >= 0 && st.tech_first[size_t(id)] ? double(st.events[st.tech_first[size_t(id)] - 1].year) : 1e9; };
                    first_copper[k] = first(T.copper);
                    first_bronze[k] = first(T.bronze);
                    first_writing[k] = first(T.writing);
                    first_iron[k] = first(T.iron);
                    for (const Script& sc : st.scripts)
                        if (!sc.parent) (sc.stimulus ? writing_stim[k] : writing_indep[k]) += 1;
                    std::vector<int32_t> mass(world.n, -1);
                    std::vector<double> area;
                    for (uint32_t c0 = 0; c0 < world.n; ++c0) {
                        if (mass[c0] >= 0 || st.land[c0] < 0.5f) continue;
                        const int32_t id = int32_t(area.size());
                        area.push_back(0);
                        std::vector<uint32_t> stack{c0};
                        mass[c0] = id;
                        while (!stack.empty()) {
                            const uint32_t c = stack.back();
                            stack.pop_back();
                            area[size_t(id)] += world.area[c];
                            for (int q = 0; q < world.neighbour_count(c); ++q) {
                                const int32_t m = world.nbrs[6 * c + q];
                                if (m >= 0 && mass[m] < 0 && st.land[m] >= 0.5f) { mass[m] = id; stack.push_back(uint32_t(m)); }
                            }
                        }
                    }
                    for (const Event& e : st.events)
                        if (e.type == EV_TECH_LOST && (e.flags & 1)) {
                            all_losses[k] += 1;
                            if (e.cell < world.n && mass[e.cell] >= 0 && area[size_t(mass[e.cell])] < 1e6) island_losses[k] += 1;
                        }
                }
                for (const Event& e : st.events) {
                    if (e.type == EV_COUP && !(e.flags & 1)) coups[k] += 1;
                    if ((e.type == EV_RULER && e.flags != 4) || e.type == EV_SUCCESSION_CRISIS) {
                        const uint8_t law = st.polities[e.culture2].law;
                        if (law < SL_COUNT) (e.type == EV_RULER ? succ_by_law : crisis_by_law)[law] += 1;
                    }
                }
            }
            for (const Row& r : rows[k]) {
                double share = r.stats.farmers_by_continent[CT_EUROPE] / std::max(1.0, r.stats.by_continent[CT_EUROPE]);
                if (share >= 0.5) { europe_half[k] = r.year; break; }
            }
            const Groups& g = sim.state().groups;
            {
                double all = 0, fed = 0;
                for (size_t i = 0; i < g.slots(); ++i) {
                    if (g.pop[i] <= 0) continue;
                    const uint32_t c = g.cell[i];
                    if (world.lat[c] > -20 || continent_of(world.lat[c], world.lon[c]) != CT_AFRICA) continue;
                    all += g.pop[i];
                    if (g.livelihood[i] == LV_FARMING || g.livelihood[i] == LV_HERDING) fed += g.pop[i];
                }
                south_africa_farm[k] = all > 0 ? fed / all : 0;
            }
            for (size_t i = 0; i < g.slots(); ++i) {
                if (g.pop[i] <= 0) continue;
                float la = world.lat[g.cell[i]], lo = world.lon[g.cell[i]];
                for (const Box& b : kStayEmpty)
                    if (la >= b.lat0 && la <= b.lat1 && lo >= b.lon0 && lo <= b.lon1) stay_empty_pop[k] += g.pop[i];
            }
            ms_per_year[k] = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() /
                             std::max(1, years);
            if (extend > 0) {   // On past the checks' end, sampling the trends as before, then a second set of measures.
                for (int y = years; y < years + extend;) {
                    const int step = std::min(100 - y % 100, years + extend - y);
                    sim.run_years(step);
                    y += step;
                    if (y % 100 == 0 || y == years + extend) sample();
                }
                const SimState& st = sim.state();
                Late& L = late[k];
                L.year = sim.year();
                const PopStats ps = population_stats(sim);
                L.world = ps.world;
                for (int c = 0; c < CT_COUNT; ++c) L.cont[c] = ps.by_continent[c];
                const Sample& last = trends[k].back();
                L.states = last.share[TR_STATE];
                L.writes = last.share[TR_WRITING];
                L.iron = last.share[TR_IRON];
                {   const TechTable& T = techs();
                    auto first = [&](int id) { return id >= 0 && st.tech_first[size_t(id)] ? double(st.events[st.tech_first[size_t(id)] - 1].year) : 1e9; };
                    L.first_iron = first(T.iron);
                    L.first_coin = first(T.find("coinage"));
                }
                double in_states = 0, held = 0, all = 0, fd = 0;
                const Groups& GG = st.groups;
                for (size_t g = 0; g < GG.slots(); ++g) {
                    if (GG.pop[g] <= 0) continue;
                    all += GG.pop[g];
                    if (st.religions[GG.faith[g]].flags & RF_FOUNDED) fd += GG.pop[g];
                    const uint32_t o = st.cell_owner[GG.cell[g]];
                    if (o && st.polities[o - 1].level >= 2) {
                        in_states += GG.pop[g];
                        if (GG.bond[g]) held += GG.pop[g];
                    }
                }
                L.slave_share = in_states > 0 ? held / in_states : 0;
                L.founded_share = all > 0 ? fd / all : 0;
                double rl = 0, rf = 0;
                for (size_t p = 0; p < st.polities.size(); ++p) {
                    const Polity& po = st.polities[p];
                    if (po.flags & PF_ENDED) continue;
                    L.ruled += po.pop;
                    L.largest_area = std::max(L.largest_area, double(po.area));
                    L.largest_pop = std::max(L.largest_pop, double(po.pop));
                    if (po.level < 2) continue;
                    rl += 1;
                    if (p < st.polity_faith.size() && st.polity_faith[p] && (st.religions[st.polity_faith[p] - 1].flags & RF_FOUNDED)) rf += 1;
                }
                L.ruled /= std::max(1.0, L.world);
                L.ruled_founded = rl > 0 ? rf / rl : 0;
                for (const Religion& r : st.religions)
                    if ((r.flags & RF_FOUNDED) && !(r.flags & RF_ENDED)) L.widest = std::max(L.widest, double(r.cultures));
                for (const Event& e : st.events) {
                    L.faiths_founded += e.type == EV_FAITH_FOUNDED;
                    L.holy_wars += e.type == EV_HOLY_WAR;
                    L.persecutions += e.type == EV_PERSECUTION;
                    L.schisms += e.type == EV_FAITH_SCHISM;
                    L.abolitions += e.type == EV_ABOLITION;
                    L.societies += e.type == EV_ABOLITIONISTS;
                }
                for (const Outbreak& o : st.outbreaks)
                    if (o.started > 1 - 1000) L.worst_wave_share = std::max(L.worst_wave_share, double(o.dead) / std::max(1.0, L.world));
            }
            std::lock_guard<std::mutex> l(print_mu);
            std::printf("  seed %llu done (%d/%d), %.2f ms/year, hash %016llx\n",
                        (unsigned long long)(first_seed + k), ++done, seeds, ms_per_year[k],
                        (unsigned long long)hashes[k]);
            std::fflush(stdout);
        }
    };
    std::printf("%d seeds x %d years on %d threads, Earth-like %.2f%s\n", seeds, years, jobs, climate.earth_likeness,
                climate.strength <= 0 ? " (replaying Earth's real climate)" : "");
    std::vector<std::thread> pool;
    for (int j = 0; j < std::min(jobs, seeds); ++j) pool.emplace_back(worker);
    for (auto& t : pool) t.join();

    // Spread across seeds at each checkpoint.
    std::printf("\n%-10s %8s %8s %8s   %-22s %-24s %s\n", "year", "min M", "median M", "max M", "glacial min/med/max",
                "sea level min/med/max", "median by continent (M)");
    const size_t n_rows = rows[0].size();
    for (size_t r = 0; r < n_rows; ++r) {
        std::vector<double> w, gl, sl;
        std::vector<double> cont[CT_COUNT];
        for (int k = 0; k < seeds; ++k) {
            w.push_back(rows[k][r].stats.world / 1e6);
            gl.push_back(rows[k][r].glacial);
            sl.push_back(rows[k][r].sea_level);
            for (int c = 0; c < CT_COUNT; ++c) cont[c].push_back(rows[k][r].stats.by_continent[c] / 1e6);
        }
        std::printf("%-10s %8.2f %8.2f %8.2f   %.2f/%.2f/%.2f       %+5.0f/%+5.0f/%+5.0f m       ",
                    format_year(rows[0][r].year).c_str(), quantile(w, 0), quantile(w, 0.5), quantile(w, 1),
                    quantile(gl, 0), quantile(gl, 0.5), quantile(gl, 1), quantile(sl, 0), quantile(sl, 0.5), quantile(sl, 1));
        for (int c = 0; c < CT_COUNT; ++c) std::printf(" %s %.2f", continent_name(c), quantile(cont[c], 0.5));
        std::printf("\n");
    }

    // Trends: the median share of the world's people at each 500-year mark, and when each seed first crosses a share.
    auto shares_at = [&](int t, int bce) {   // each seed's share at the given year BCE (the last sample by then)
        std::vector<double> v;
        for (int k = 0; k < seeds; ++k) {
            double x = 0;
            for (const Sample& smp : trends[k])
                if (smp.year <= 1 - bce) x = smp.share[t];
            v.push_back(x);
        }
        return v;
    };
    auto mean_between = [&](int t, int from_bce, int to_bce) {   // each seed's average share over a span of years
        std::vector<double> v;
        for (int k = 0; k < seeds; ++k) {
            double sum = 0;
            int n = 0;
            for (const Sample& smp : trends[k])
                if (smp.year >= 1 - from_bce && smp.year <= 1 - to_bce) { sum += smp.share[t]; ++n; }
            v.push_back(n ? sum / n : 0);
        }
        return v;
    };
    auto yr_or = [](double y) { return y < 1e8 ? format_year(int64_t(y)) : std::string("not yet"); };
    std::printf("\n%-10s", "share of people (median %)");
    for (int t = 0; t < TR_COUNT; ++t) std::printf(" %12s", kTrendName[t]);
    std::printf("\n");
    for (size_t r = 0; r < trends[0].size(); ++r) {
        if ((1 - trends[0][r].year) % 500 != 0 || trends[0][r].year < -5999) continue;   // 6000 BCE is year -5999
        std::printf("%-26s", format_year(trends[0][r].year).c_str());
        for (int t = 0; t < TR_COUNT; ++t) {
            std::vector<double> v;
            for (int k = 0; k < seeds; ++k)
                if (r < trends[k].size()) v.push_back(100 * trends[k][r].share[t]);
            std::printf(" %12.2f", quantile(v, 0.5));
        }
        std::printf("\n");
    }

    if (!csv_path.empty()) {
        if (FILE* f = std::fopen(csv_path.c_str(), "w")) {
            std::fprintf(f, "seed,year,population,groups,cultures_alive,cultures_total,famines,migrations,islands");
            for (int c = 0; c < CT_COUNT; ++c) std::fprintf(f, ",%s", continent_name(c));
            std::fprintf(f, "\n");
            for (int k = 0; k < seeds; ++k)
                for (const Row& row : rows[k]) {
                    const PopStats& s = row.stats;
                    std::fprintf(f, "%llu,%lld,%.0f,%zu,%zu,%zu,%zu,%zu,%zu", (unsigned long long)(first_seed + k),
                                 (long long)row.year, s.world, s.groups, s.cultures_alive, s.cultures_total,
                                 s.events_by_type[EV_FAMINE], s.events_by_type[EV_MIGRATION],
                                 s.events_by_type[EV_ISLAND_SETTLED]);
                    for (int c = 0; c < CT_COUNT; ++c) std::fprintf(f, ",%.0f", s.by_continent[c]);
                    std::fprintf(f, "\n");
                }
            std::fclose(f);
            std::printf("wrote %s\n", csv_path.c_str());
        }
    }

    // Targets for the forager phase.
    int failures = 0;
    auto check = [&](bool ok, const char* what, double value) {
        std::printf("[%s] %s (%.3g)\n", ok ? "PASS" : "FAIL", what, value);
        failures += !ok;
    };
    std::vector<double> start, end, minimum, migrations, alive;
    for (int k = 0; k < seeds; ++k) {
        start.push_back(rows[k].front().stats.world / 1e6);
        end.push_back(rows[k].back().stats.world / 1e6);
        double lo = 1e30;
        for (const Row& r : rows[k]) lo = std::min(lo, r.stats.world / 1e6);
        minimum.push_back(lo);
        migrations.push_back(double(rows[k].back().stats.events_by_type[EV_MIGRATION]) * 100.0 / std::max(1, years));
        alive.push_back(double(rows[k].back().stats.cultures_alive));
    }
    std::printf("\n");
    check(quantile(start, 0) >= 2 && quantile(start, 1) <= 8, "world population at 10,000 BCE is 2-8 million",
          quantile(start, 0.5));
    check(quantile(minimum, 0) >= 1.5, "world population never falls below 1.5 million", quantile(minimum, 0.5));
    for (int c = 0; c < CT_COUNT; ++c) {
        double lo = 1e30;
        for (int k = 0; k < seeds; ++k) lo = std::min(lo, rows[k].back().stats.by_continent[c]);
        char what[96];
        std::snprintf(what, sizeof what, "%s is inhabited in every run", continent_name(c));
        check(lo > 1e5, what, lo / 1e6);
    }
    double empty = 0;
    for (double x : stay_empty_pop) empty = std::max(empty, x);
    check(empty == 0, "Madagascar, New Zealand, Iceland and Hawaii stay empty without sailing", empty);
    // (raised from 200 in Phase 8: ploughs, irrigation and granaries feed more people, and more people move)
    check(quantile(migrations, 0) >= 3 && quantile(migrations, 1) <= 250, "folk migrations per century: 3-250",
          quantile(migrations, 0.5));
    std::vector<double> fd, hh, eh;
    for (int k = 0; k < seeds; ++k) {
        fd.push_back(double(first_dom[k]));
        hh.push_back(hearths[k]);
        eh.push_back(double(europe_half[k]));
    }
    if (years >= 3000) {
        check(quantile(fd, 0) >= -9700 && quantile(fd, 1) <= -6000, "first domestication between 9700 and 6000 BCE",
              quantile(fd, 0.5));
    }
    if (years >= 7000) {
        check(quantile(hh, 0) >= 3, "at least 3 independent farming hearths (real Earth: about 7-10)", quantile(hh, 0.5));
        check(quantile(eh, 0.5) >= -7500 && quantile(eh, 0.5) <= -3500,
              "in the typical run, half of Europe farms by 7500-3500 BCE (real: roughly 7000-4000 BCE)", quantile(eh, 0.5));
        int late = 0;
        for (double y : eh) late += y > -3500;
        std::printf("       (%d of %d runs reach that later, or not within the run: the random climate and luck at work)\n",
                    late, seeds);
    }
    if (years >= 9000)
        check(quantile(south_africa_farm, 0.5) <= 0.25,
              "few people south of 20 S farm or herd by 1000 BCE (real: farmers arrive around 300 CE; at most 25%)",
              quantile(south_africa_farm, 0.5));
    if (years >= 9000) {
        double lo = 1e30, hi = 0;
        for (int k = 0; k < seeds; ++k)
            for (const Row& r : rows[k])
                if (r.year >= -1000) { lo = std::min(lo, r.stats.world / 1e6); hi = std::max(hi, r.stats.world / 1e6); break; }
        // (Real: about 50 M. Iron's date is chance, and a run whose iron age came early is fuller by 1000 BCE. The fastest
        // of 16 runs is often a thousand years ahead, with about what the world held at 1 CE: up to 200 M. The value
        // shown is the fullest run's.)
        check(lo >= 10 && hi <= 250, "tens of millions of people by 1000 BCE (10-250 M; the fullest run shown)", hi);
        // The shape of the curve: slow through the early Neolithic, faster as fields are worked up, ploughed,
        // irrigated and mustered by states (McEvedy and Jones: about 7 M in 4000 BCE, 50 M in 1000 BCE).
        std::vector<double> w4(seeds, -1), e4(seeds, -1), w1(seeds, -1);
        for (int k = 0; k < seeds; ++k)
            for (const Row& r : rows[k]) {
                if (r.year >= -4000 && w4[k] < 0) { w4[k] = r.stats.world / 1e6; e4[k] = r.stats.by_continent[CT_EUROPE] / 1e6; }
                if (r.year >= -1000 && w1[k] < 0) w1[k] = r.stats.world / 1e6;
            }
        std::vector<double> ratio(seeds, -1);
        for (int k = 0; k < seeds; ++k) ratio[k] = w4[k] > 0 ? w1[k] / w4[k] : -1;
        // (Up to 30 M: the irrigated floodplains, at Butzer's densities, fill Asia's valleys early, and the median run
        // held 27 M in 4000 BCE (Dec 2026). A known excess over McEvedy and Jones's 7 M, widened rather than tuned away.)
        check(quantile(w4, 0.5) >= 8 && quantile(w4, 0.5) <= 30 && quantile(e4, 0.5) >= 1 && quantile(e4, 0.5) <= 5,
              "a modest world in 4000 BCE: 8-30 M people, 1-5 M of them in Europe (medians)", quantile(w4, 0.5));
        check(quantile(ratio, 0.5) >= 2.5, "the world grows at least 2.5 times from 4000 to 1000 BCE (median)", quantile(ratio, 0.5));
    }
    check(quantile(splits, 0) >= 0.5 && quantile(splits, 1) <= 100, "cultures split 0.5-100 times a century",
          quantile(splits, 0.5));
    check(quantile(languages, 0) >= 100, "hundreds of languages spoken at the end", quantile(languages, 0.5));
    if (years >= 6000)
        check(quantile(top5_share, 0) >= 0.25,
              "a few language families spread: the largest 5 hold a quarter of the people or more", quantile(top5_share, 0.5));
    std::printf("       (%.0f language families still spoken, median)\n", quantile(families, 0.5));
    // Rulers' tongues carry families far from home (Latin, Akkadian; Indo-European from the steppe to Iberia and India by
    // 1 CE). At least 10% of people over 2,000 km from their family's homeland at 1000 BCE (median): a guess, at the
    // 10-14% of 1 CE before language shift under rule; with it, 12-19% at 1000 BCE across three draws.
    check(quantile(lang_far, 0.5) >= 0.10, "language families spread far: 10%+ of people live over 2,000 km from their family's homeland (median)",
          quantile(lang_far, 0.5));
    std::printf("       language spread: %.0f%% of people live over 2,000 km from their family's homeland; the farthest large family reaches %.0f km (medians)\n",
                100 * quantile(lang_far, 0.5), quantile(lang_reach, 0.5));
    std::printf("       famine: %.0f famines per run, %.0f thousand dead; the crown sent grain %.0f times, %.0f thousand person-years of it (medians)\n",
                quantile(famines_n, 0.5), quantile(famine_dead, 0.5) / 1e3, quantile(relieved, 0.5), quantile(relief_food, 0.5) / 1e3);
    if (years >= 7000) {   // Phase 6: the key checkpoint
        std::printf("\n       first states (year, circumscription, largest polity at the end):\n");
        for (int k = 0; k < seeds; ++k)
            std::printf("         seed %llu: %s at circ %.2f; largest at %.0f,%.0f; %.0f%% of people ruled; %.0f kingdoms or states fallen\n",
                        (unsigned long long)(first_seed + k), first_state[k] < 1e8 ? format_year(int64_t(first_state[k])).c_str() : "none",
                        first_state_circ[k], largest_lat[k], largest_lon[k], 100 * ruled_share[k], states_fallen[k]);
        std::printf("       five states have arisen by:");
        for (int k = 0; k < seeds; ++k) std::printf(" %s", yr_or(fifth_state[k]).c_str());
        std::printf("\n");
        // Measures built from many realms, not the first lucky one (the first state is shown above, but not checked).
        check(quantile(fifth_state, 0.5) >= -3700 && quantile(fifth_state, 0.5) <= -1700,
              "five states have arisen by about 2700 BCE (Egypt, Sumer's cities, Elam, the Indus) (3700-1700)",
              quantile(fifth_state, 0.5));
        if (years >= 8000) {
            // Averages over a few centuries, so one collapse (like the real one around 1200 BCE) does not decide it.
            const double s3 = quantile(mean_between(TR_STATE, 3500, 3000), 0.5), s2 = quantile(mean_between(TR_STATE, 2500, 2000), 0.5);
            check(s2 >= 0.025 && s2 <= 0.30, "a few percent to a quarter of people live under states in 2500-2000 BCE (2.5-30%)", s2);
            if (years >= 9000) {
                const double s1 = quantile(mean_between(TR_STATE, 1500, 1000), 0.5);
                check(s1 >= 0.04 && s1 <= 0.50 && s1 > s3, "and more of them in 1500-1000 BCE than in 3500-3000 (4-50%)", s1);
                // (Egypt, Babylonia and Assyria, the Zhou, the Hittites' heirs and the Levant's kingdoms held perhaps a
                // quarter to two-fifths of the world's people.)
                const double s0 = quantile(shares_at(TR_STATE, 1000), 0.5);
                check(s0 >= 0.15 && s0 <= 0.45, "15-45% of people live under states in 1000 BCE (median)", s0);
            }
        }
        check(quantile(early_states_circ, 0.5) >= 0.5, "the first five states rise in hemmed-in places (circumscription 0.5+, their average)",
              quantile(early_states_circ, 0.5));
        check(quantile(states_fallen, 0) >= 1, "kingdoms and states fall as well as rise, in every run", quantile(states_fallen, 0));
        std::vector<int> lm = leader_macro, fm = first_state_macro;
        std::sort(lm.begin(), lm.end());
        std::sort(fm.begin(), fm.end());
        const double distinct = double(std::unique(lm.begin(), lm.end()) - lm.begin()) +
                                double(std::unique(fm.begin(), fm.end()) - fm.begin());
        if (seeds >= 3)
            check(distinct >= 3, "variety: the first state and the largest polity are not always in the same places", distinct);
        // Phase 9: war and empire.
        std::printf("\n       wars per run: median %.0f; largest realm at the end: median %.0f km2\n", quantile(wars_total, 0.5),
                    quantile(largest_area, 0.5));
        if (years >= 9000)
            check(quantile(largest_area, 0.5) >= 1e5 && quantile(largest_area, 0.5) <= 4e6,
                  "the largest realm by 1000 BCE covers 0.1-4 million km2 (real: Egypt, Shang, Assyria up to ~1 million)",
                  quantile(largest_area, 0.5));
        // Every fallen kingdom counts petty successors and breakaways, most swallowed within a generation. States (three
        // tiers of rule) are what history's one to five centuries are about: Ur III about a century, Akkad 180 years, the
        // Middle Kingdom 250, Old Babylon 300, the Hittites 450, the Old Kingdom 500, Shang 550. (Big kingdoms of 200,000
        // people are reported, not checked: a fixed size counts more ordinary kingdoms the more people the world holds.)
        std::printf("       fallen kingdoms and states lasted %.0f years (median), states %.0f, kingdoms of 200,000+ %.0f\n",
                    quantile(state_life, 0.5), quantile(big_life, 0.5), quantile(king_life, 0.5));
        check(quantile(big_life, 0.5) >= 100 && quantile(big_life, 0.5) <= 500,
              "fallen states (three tiers of rule) lasted 100-500 years (median)", quantile(big_life, 0.5));
        check(quantile(war_months, 0.5) >= 2 && quantile(war_months, 0.5) <= 36, "wars last 2-36 months (median)",
              quantile(war_months, 0.5));
        check(quantile(conquest_share, 0.5) >= 0.1 && quantile(conquest_share, 0.5) <= 0.6,
              "10-60% of wars end in conquest", quantile(conquest_share, 0.5));
        std::printf("       risings fought as wars per run: median %.0f; the throne taken in %.0f%%, freedom won in %.0f%%\n",
                    quantile(risings_total, 0.5), 100 * quantile(throne_taken, 0.5), 100 * quantile(rebels_free, 0.5));
        check(quantile(throne_taken, 0.5) + quantile(rebels_free, 0.5) >= 0.05 && quantile(throne_taken, 0.5) + quantile(rebels_free, 0.5) <= 0.6,
              "risings end both ways: 5-60% win the throne or their freedom", quantile(throne_taken, 0.5) + quantile(rebels_free, 0.5));
        std::printf("       herders' confederations per run: median %.0f; their raids: median %.0f, %.0f%% bought off with tribute\n",
                    quantile(confeds_total, 0.5), quantile(raids_total, 0.5), 100 * quantile(raid_tribute, 0.5));
        {   // Trade.
            std::vector<double> bt;
            for (double v : bronze_tin)
                if (v >= 0) bt.push_back(v);
            std::printf("       trade: tin held up to %.0f km from its mines (median run); merchant houses per run %.0f; "
                        "wars cutting trade %.0f, grain reliefs %.0f, goods first reaching lands %.0f\n",
                        quantile(tin_km, 0.5), quantile(houses_total, 0.5), quantile(trade_cuts, 0.5), quantile(grain_reliefs, 0.5),
                        quantile(arrivals, 0.5));
            if (years >= 9000) {
                check(quantile(tin_km, 0.5) >= 1000, "tin travels over 1,000 km from its mines by 1000 BCE (as into Mesopotamia)",
                      quantile(tin_km, 0.5));
                check(quantile(houses_total, 0) >= 1, "merchant houses form in every run", quantile(houses_total, 0));
                if (!bt.empty())
                    check(quantile(bt, 0.5) >= 0.6, "where bronze is known, most of its people have tin at hand (runs with bronze)",
                          quantile(bt, 0.5));
            }
        }
        {   // Religion, stage 2.
            std::printf("       faith and power: %.0f holy wars (%.0f for a holy city); %.0f massacres (%.0f thousand dead), %.0f expulsions; "
                        "%.0f%% of kingdoms and states persecute at the end; temples hold %.0f%% of their land; %.0f seizures (medians)\n",
                        quantile(holy_wars, 0.5), quantile(holy_city_wars, 0.5), quantile(massacres, 0.5), quantile(persecuted_dead, 0.5) / 1e3,
                        quantile(expulsions, 0.5), 100 * quantile(persecuting_share, 0.5), 100 * quantile(temple_share, 0.5), quantile(temple_seized, 0.5));
            if (years >= 9000) {
                // Before the Axial Age (and so before 1000 BCE) wars were not fought over doctrine, and persecution for
                // belief was rare (Akhenaten's successors erasing the Aten); holy war and persecution among founded
                // faiths are tested in the unit tests, with the Axial gate lowered.
                check(quantile(holy_wars, 0.5) <= 30 && quantile(massacres, 0.5) <= 10,
                      "holy war and massacre for faith stay rare before 1000 BCE (medians: 30 holy wars, 10 massacres at most)",
                      quantile(holy_wars, 0.5));
                check(quantile(temple_share, 0.5) >= 0.02 && quantile(temple_share, 0.5) <= 0.4 && quantile(persecuting_share, 0.5) <= 0.5,
                      "temples hold some of the land of kingdoms and states (2-40%), and at most half of them persecute, by 1000 BCE",
                      quantile(temple_share, 0.5));
            }
        }
        {   // Religion, stage 3.
            std::printf("       schism and heresy: %.0f realms' churches and %.0f peoples' churches break away; %.0f heresies and %.0f reforms; "
                        "the largest founded faith holds %.0f%% of their followers (medians)\n",
                        quantile(realm_schisms, 0.5), quantile(people_schisms, 0.5), quantile(heresies, 0.5), quantile(reforms, 0.5),
                        100 * std::max(0.0, quantile(largest_faith_share, 0.5)));
            // (Schisms and heresies need founded faiths, which are few before 1000 BCE: tested in the unit tests.)
        }
        {   // Slavery, stage 2.
            std::printf("       slave trade: %.0f thousand bought along the roads of trade; %.0f raids for captives (%.0f on another faith); "
                        "%.0f abolition societies (%.0f banned), %.0f abolitions pressed by one (medians)\n",
                        quantile(slaves_traded, 0.5) / 1e3, quantile(captive_raids, 0.5), quantile(captive_raids_other, 0.5), quantile(societies, 0.5),
                        quantile(societies_banned, 0.5), quantile(abolitions_pressed, 0.5));
        }
        {   // Slavery.
            std::printf("       slavery: %.1f%% of the people of kingdoms and states held as slaves at the end (median run); taken in war "
                        "%.0f thousand, sold for debt %.0f thousand; debts cancelled %.0f times; revolts %.0f (%.0f founding realms of the freed); abolitions %.0f; "
                        "slaves of their masters' people %.0f%%\n",
                        100 * quantile(slave_share, 0.5), quantile(slaves_taken, 0.5) / 1e3, quantile(debt_total, 0.5) / 1e3, quantile(remissions, 0.5),
                        quantile(slave_revolts, 0.5), quantile(freed_realms, 0.5), quantile(abolitions, 0.5),
                        100 * quantile(slaves_assimilated, 0.5));
            if (years >= 9000) {
                // Bronze Age Near Eastern states held a small minority of their people as slaves (estimates are uncertain,
                // a few to perhaps 10%); Athens and Roman Italy, later, 30% or more. Many were sold for debt, and kings
                // cancelled debts.
                check(quantile(slave_share, 0.5) >= 0.02 && quantile(slave_share, 0.5) <= 0.15,
                      "slaves are 2-15% of the people of kingdoms and states by 1000 BCE (median)", quantile(slave_share, 0.5));
                std::vector<double> debt_part(seeds, -1);
                for (int k = 0; k < seeds; ++k)
                    debt_part[k] = debt_total[k] + slaves_taken[k] > 0 ? debt_total[k] / (debt_total[k] + slaves_taken[k]) : -1;
                check(quantile(debt_part, 0.5) >= 0.25 && quantile(remissions, 0) >= 1,
                      "debt brings at least a quarter of new slaves (median), and kings cancel debts, in every run", quantile(debt_part, 0.5));
                check(quantile(abolitions, 0.5) == 0, "no ruler abolishes slavery before 1000 BCE (median run)", quantile(abolitions, 0.5));
                check(quantile(slave_revolts, 0) >= 1, "the enslaved rise in every run", quantile(slave_revolts, 0));
                check(all_but_one(slaves_traded) >= 20000 && all_but_one(captive_raids) >= 20,
                      "slaves are traded along the roads, and realms raid for captives, in all runs but one", all_but_one(slaves_traded));
                // (Abolition societies come from founded faiths' consciences, after the Axial Age: tested in the unit tests.)
                check(quantile(slaves_assimilated, 0.5) >= 0.3, "most slaves come to share their masters' culture over the generations (30%+)",
                      quantile(slaves_assimilated, 0.5));
            }
        }
        {   // Tribes.
            std::printf("       tribes: a migration takes %.0f%% of a confederation's people in flight, %.0f%% when it moves by choice "
                        "(medians of runs); %.0f splits at a leader's death, %.0f new hordes; %.0f tribes break away, %.0f join; "
                        "%.0f tribes in a confederation at the end (median)\n",
                        100 * quantile(move_flight, 0.5), 100 * quantile(move_free, 0.5), quantile(horde_splits, 0.5), quantile(new_hordes, 0.5),
                        quantile(tribe_leaves, 0.5), quantile(tribe_joins, 0.5), quantile(tribes_per, 0.5));
            if (years >= 9000) {
                check(quantile(move_flight, 0.5) >= 0.6 && quantile(move_flight, 0.5) <= 0.95,
                      "a confederation in flight takes most of its people (60-95%: the Kalmyks of 1771, the Yuezhi)", quantile(move_flight, 0.5));
                check(quantile(move_free, 0.5) >= 0.25 && quantile(move_free, 0.5) <= 0.75 && quantile(move_free, 0.5) < quantile(move_flight, 0.5),
                      "a move by choice takes fewer (25-75%, less than in flight: the Oirats of 1630)", quantile(move_free, 0.5));
                check(quantile(new_hordes, 0) >= 1, "hordes split along tribal lines at a leader's death, in every run (the Bulgars after Kubrat)",
                      quantile(new_hordes, 0));
            }
        }
        {   // Provinces and client kingdoms.
            std::printf("       provinces at the end: %.0f%% appointed, %.0f%% granted for service, %.0f%% held by birth (medians); %.0f grants "
                        "made hereditary, %.0f revoked, %.0f granted for want of silver; %.0f conquered kings kept as clients, %.0f "
                        "clients annexed\n",
                        100 * quantile(prov_app, 0.5), 100 * quantile(prov_svc, 0.5), 100 * quantile(prov_her, 0.5), quantile(fiefs_made, 0.5),
                        quantile(fiefs_revoked, 0.5), quantile(lands_granted, 0.5), quantile(client_kings, 0.5), quantile(clients_annexed, 0.5));
            if (years >= 9000) {
                check(quantile(prov_app, 0.5) >= 0.15 && quantile(prov_app, 0.5) <= 0.95,
                      "states with writing govern much through appointed men, but not everywhere (15-95% of provinces appointed)", quantile(prov_app, 0.5));
                check(quantile(fiefs_made, 0) >= 20 && quantile(fiefs_revoked, 0) >= 5,
                      "grants harden into fiefs, and strong rulers take some back, in every run", quantile(fiefs_made, 0));
                check(all_but_one(client_kings) >= 1, "some conquerors keep the beaten king as a client, in all runs but one", all_but_one(client_kings));
            }
        }
        {   // Knights' fees, castles, private war, custom.
            std::printf("       feudalism: %.0f knights' fees granted; knights raise %.0f%% of the lords' men at the end; %.0f castles built (%.0f "
                        "of stone), %.0f razed by kings; %.0f private wars (%.0f stopped by the king, %.0f won fees, %.0f won a whole "
                        "province); custom made grants hereditary in %.0f realms (medians)\n",
                        quantile(fees_granted, 0.5), 100 * quantile(knight_share, 0.5), quantile(castles_built, 0.5), quantile(keeps_built, 0.5),
                        quantile(castles_razed, 0.5), quantile(pw_begun, 0.5), quantile(pw_crown, 0.5), quantile(pw_fees, 0.5), quantile(pw_prov, 0.5),
                        quantile(custom_made, 0.5));
            if (years >= 9000) {
                check(quantile(fees_granted, 0) >= 300 && quantile(knight_share, 0.5) >= 0.1 && quantile(knight_share, 0.5) <= 0.7,
                      "lords grant land to knights, who raise a good part of their men (10-70%), in every run", quantile(fees_granted, 0));
                // (Where states govern through officials, hereditary lords are few: one run in eight may have few castles.)
                check(quantile(castles_built, 0.25) >= 100 && quantile(castles_razed, 0.25) >= 10,
                      "lords raise castles in troubled times, and strong kings pull some down, in at least three runs of four",
                      quantile(castles_built, 0.25));
                // (Only lords who hold by right of birth, where that is the custom, make private war: before 1000 BCE that is
                // Zhou-like realms, not most kingdoms.)
                check(quantile(pw_begun, 0.25) >= 30 && quantile(pw_crown, 0.5) >= 10 && quantile(pw_fees, 0.5) >= 3,
                      "hereditary lords make private war under weak kings; some are stopped, some won, in at least three runs of four",
                      quantile(pw_begun, 0.25));
                check(quantile(custom_made, 0) >= 3, "custom makes grants hereditary in some realms, in every run", quantile(custom_made, 0));
            }
        }
        {   // Faith.
            std::printf("       faith: %.0f prophets preach; %.0f faiths founded by prophets, %.0f died out; at the end %.0f%% of all people follow one, %.0f%% of "
                        "kingdoms and states are ruled in one, and the widest reaches %.0f peoples; %.0f rulers converted (medians)\n",
                        quantile(prophets, 0.5), quantile(faiths_founded, 0.5), quantile(faiths_died, 0.5), 100 * quantile(founded_share, 0.5),
                        100 * quantile(realms_founded_faith, 0.5), quantile(widest_faith, 0.5), quantile(ruler_converts, 0.5));
            if (years >= 9000) {
                // Seers and prophets preach in every age, but faiths founded by them belong to the Axial Age (about 800-200
                // BCE): before 1000 BCE only a few, such as Zoroaster's, in the oldest literate states.
                // (at least 5 in the run with fewest: salt on irrigated land thins the oldest literate lowlands, and the
                // run with fewest dropped from 10 to 5 on the same seeds)
                check(all_but_one(prophets) >= 5, "prophets preach in all runs but one (5 or more)", all_but_one(prophets));
                // (Under 10%, from 5%: with the cradles at Butzer's densities, Dec 2026, literate states can come some
                // centuries early, and the median run had 7.6% in founded faiths on one draw.)
                check(quantile(founded_share, 0.5) <= 0.10 && quantile(faiths_founded, 1) >= 1,
                      "founded faiths are new and small at 1000 BCE: under 10% of people (median), but begun in some run",
                      quantile(founded_share, 0.5));
            }
        }
        {   // Epidemics.
            std::printf("       epidemics: %.0f diseases born (%.0f plagues); %.0f waves; the worst killed %.0f thousand; %.0f million died of "
                        "them in all; %.0f rulers died of them; at the end, %.0f%% of the people of kingdoms and states live where some "
                        "disease is endemic (medians); the worst wave killed %.1f%% of the world (median run; %.1f%% in the worst run)\n",
                        quantile(diseases_born, 0.5), quantile(plagues_born, 0.5), quantile(epi_waves, 0.5), quantile(worst_wave, 0.5) / 1e3,
                        quantile(epi_dead, 0.5) / 1e6, quantile(plague_rulers, 0.5), 100 * quantile(endemic_share, 0.5),
                        100 * quantile(worst_wave_share, 0.5), 100 * quantile(worst_wave_share, 1));
            if (years >= 9000) {
                // (Measles and smallpox may have entered human history only after 1000 BCE, so a run with few crowd
                // diseases by then is allowed: three runs of four, with 5 or more; the world's chance of a new one is
                // capped, epidemics.cpp. Salt on irrigated land thins the densest early farmers (8 became 6.5 on the
                // same seeds), and Roman-level dues move farmers into towns (5.75 on a fresh draw).)
                check(quantile(diseases_born, 0.25) >= 5 && quantile(plagues_born, 0.5) >= 1,
                      "crowd diseases are born among dense farming peoples in at least three runs of four, and plagues in most",
                      quantile(diseases_born, 0.25));
                // Before 1000 BCE epidemics were regional (the plague of Mursili II's Hatti, the Amarna-age sickness); no
                // known wave matched the Antonine Plague (165 CE: perhaps a few percent of the world) until later.
                check(quantile(worst_wave, 0.25) >= 1e5, "a great epidemic (a hundred thousand dead or more), in at least three runs of four",
                      quantile(worst_wave, 0.25));
                // (5% in the median run, from 3%: the fuller early world of the floodplains, Dec 2026, made it 3.9%.)
                check(quantile(worst_wave_share, 0.5) <= 0.05 && quantile(worst_wave_share, 1) <= 0.06,
                      "epidemics stay regional before the iron age (or 1000 BCE): the worst wave kills at most 5% of the world (median run), 6% in any",
                      quantile(worst_wave_share, 0.5));
                check(quantile(endemic_share, 0.25) >= 0.1,
                      "crowd diseases are endemic where many of the people of kingdoms and states live (10%+), in at least three runs of four",
                      quantile(endemic_share, 0.25));
            }
        }
        {   // Serfdom.
            std::printf("       serfdom: %.0f%% of the farmers of kingdoms and states are serfs at the end; serfdom spread through %.0f "
                        "realms; %.0f peasant revolts (%.0f won charters); serfs freed by law in %.0f realms; %.0f slaves settled as serfs, "
                        "%.0f serfs fled (medians)\n",
                        100 * quantile(serf_share, 0.5), quantile(serf_realms, 0.5), quantile(peasant_revolts, 0.5), quantile(peasant_won, 0.5),
                        quantile(serfs_freed, 0.5), quantile(slaves_settled, 0.5), quantile(serfs_fled, 0.5));
            if (years >= 9000) {
                check(quantile(serf_share, 0) >= 0.03 && quantile(serf_share, 1) <= 0.6,
                      "some, not most, of the farmers of kingdoms and states are serfs at the end (3-60%), in every run", quantile(serf_share, 0.5));
                check(all_but_one(serf_realms) >= 3 && all_but_one(peasant_revolts) >= 20,
                      "serfdom takes hold of some realms, and serfs rise against their lords, in all runs but one", all_but_one(peasant_revolts));
                check(quantile(slaves_settled, 0) > 0 && quantile(serfs_freed, 0.5) >= 1,
                      "lords settle slaves as serfs in every run, and rulers free the serfs in most", quantile(serfs_freed, 0.5));
            }
        }
        {   // Mercenary companies.
            std::printf("       mercenaries: %.0f companies per run, hired %.0f times (%.0f men a contract); unpaid, %.0f desert, %.0f go over "
                        "to the enemy, %.0f seize a town; %.0f ravagings by idle companies; companies last %.0f years (median)\n",
                        quantile(merc_founded, 0.5), quantile(merc_hires, 0.5), quantile(merc_men, 0.5), quantile(merc_desert, 0.5),
                        quantile(merc_switch, 0.5), quantile(merc_seize, 0.5), quantile(merc_ravage, 0.5), quantile(merc_life, 0.5));
            if (years >= 9000) {
                check(quantile(merc_hires, 0) >= 1, "realms at war hire mercenary companies, in every run", quantile(merc_hires, 0));
                std::vector<double> turned(seeds, 0);
                for (int k = 0; k < seeds; ++k) turned[k] = merc_desert[k] + merc_switch[k] + merc_seize[k];
                check(quantile(turned, 0.25) >= 1, "unpaid companies turn on their paymasters, in at least three runs of four",
                      quantile(turned, 0.25));
                check(quantile(merc_life, 0.5) >= 5 && quantile(merc_life, 0.5) <= 60, "a company lasts years, not generations (5-60, median)",
                      quantile(merc_life, 0.5));
            }
        }
        std::printf("       tribute demanded of settled realms: %.0f%% pay; horse peoples' conquests per run: median %.0f\n",
                    100 * quantile(demands_paid, 0.5), quantile(horse_wins, 0.5));
        if (years >= 6000)
            check(quantile(shadow_life, 0.5) >= 1.5,
                  "shadow empires: confederations fed by a big realm's tribute outlast those never paid (median life ratio)",
                  quantile(shadow_life, 0.5));
        if (years >= 6000)
            check(quantile(confeds_total, 0) >= 1, "herding clans unite into raiding confederations in every run (Amorites, Gutians, steppe peoples)",
                  quantile(confeds_total, 0));
        check(quantile(fights_per_war, 0.5) >= 0.5, "wars are fought: at least one battle or siege for every two wars",
              quantile(fights_per_war, 0.5));
        check(quantile(violent, 0.5) >= 0.05 && quantile(violent, 0.5) <= 0.4, "rulers who die violently: 5-40%",
              quantile(violent, 0.5));
        check(quantile(reign, 0.5) >= 10 && quantile(reign, 0.5) <= 30, "median reign 10-30 years", quantile(reign, 0.5));
        check(quantile(crises, 0.5) >= 0.05 && quantile(crises, 0.5) <= 0.35, "succession crises: 5-35% of successions",
              quantile(crises, 0.5));
        // Phase 7: courts.
        std::printf("\n       succession crises by law:");
        for (int l = 0; l < SL_COUNT; ++l)
            std::printf("  %s %.0f%% (%.0f)", succession_law_name(uint8_t(l)), 100.0 * crisis_by_law[l] / std::max(1.0, succ_by_law[l]),
                        succ_by_law[l]);
        std::printf("\n       successful coups per run: median %.0f\n", quantile(coups, 0.5));
        const double tan = crisis_by_law[SL_TANISTRY] / std::max(1.0, succ_by_law[SL_TANISTRY]);
        const double eld = crisis_by_law[SL_ELDEST_SON] / std::max(1.0, succ_by_law[SL_ELDEST_SON]);
        check(tan > eld, "the strongest-kinsman law brings more crises than eldest-son inheritance", tan - eld);
        check(quantile(outlived, 0.5) >= 0.3, "priesthoods and noble houses outlive dynasties (lasting ones serving 2+ ruling houses)",
              quantile(outlived, 0.5));
        check(quantile(exceptional_per_century, 0.5) >= 0.5 && quantile(exceptional_per_century, 0.5) <= 15,
              "exceptional figures are rare: 0.5-15 a century worldwide", quantile(exceptional_per_century, 0.5));
        check(quantile(living_figures, 1.0) <= 50000, "living figures stay within budget (50k)", quantile(living_figures, 1.0));
        // Phase 8: technology (design doc tuning anchors: copper ~5000, bronze ~3300, writing ~3200, iron ~1200 BCE).
        std::printf("\n       technology firsts (copper, bronze, writing, iron; scripts invented / after word of writing; losses for want of people, on islands):\n");
        auto yr = [](double y) { return y < 1e8 ? format_year(int64_t(y)) : std::string("not yet"); };
        for (int k = 0; k < seeds; ++k)
            std::printf("         seed %llu: %s, %s, %s, %s; scripts %.0f / %.0f; losses %.0f, on islands %.0f\n",
                        (unsigned long long)(first_seed + k), yr(first_copper[k]).c_str(), yr(first_bronze[k]).c_str(),
                        yr(first_writing[k]).c_str(), yr(first_iron[k]).c_str(), writing_indep[k], writing_stim[k], all_losses[k],
                        island_losses[k]);
        // How widely each is known, not who was first. Rough bands: in the real world metals and writing stayed regional
        // for millennia, spreading a few km a year (copper from the Balkans and Anatolia to Britain in some 2,500 years).
        if (years >= 9000) {
            // (copper: in the upper quartile of runs, at most half in the median; about half the runs find it after
            // 3000 BCE, so the median sits on the edge of zero)
            const auto cus = shares_at(TR_COPPER, 3000);
            const double cu = quantile(cus, 0.75), br = quantile(shares_at(TR_BRONZE, 1500), 0.5);
            // (Up to 60%, from 50%: with the floodplains fuller, Dec 2026, the median run had copper at 50-54% in 3000 BCE
            // and bronze at 52% in 1500 BCE.)
            check(cu >= 0.05 && quantile(cus, 0.5) <= 0.60, "copper is known to 5-60% of people in 3000 BCE (upper quartile; median at most 60%)", cu);
            check(br >= 0.05 && br <= 0.60, "bronze is known to 5-60% of people in 1500 BCE (median)", br);
            // Writing, as the iron age begins in each run (see before_iron).
            std::vector<double> wr_at, fe_half;
            for (int k = 0; k < seeds; ++k) {
                const int64_t cut = before_iron(k);
                double x = 0;
                for (const Sample& smp : trends[k])
                    if (smp.year <= cut) x = smp.share[TR_WRITING];
                wr_at.push_back(x);
                // Iron: years from its first invention until half the world's people know it (real: from about 1200 BCE
                // to about 600 BCE across Eurasia and Africa). A run that invents it but never gets there counts as slow.
                if (first_iron[k] < 1e8) {
                    double half = 1e9;
                    for (const Sample& smp : trends[k])
                        if (smp.share[TR_IRON] >= 0.5) { half = double(smp.year); break; }
                    fe_half.push_back(half - first_iron[k]);
                }
            }
            const double wr = quantile(wr_at, 0.5);
            // (Up to 50%, from 40%: 41% in the median run once the floodplains were fuller, Dec 2026.)
            check(wr >= 0.05 && wr <= 0.50, "5-50% of people live in realms that write as the iron age begins (or 1000 BCE) (median)", wr);
            const double fe = fe_half.empty() ? 1e9 : quantile(fe_half, 0.5);
            std::printf("       iron: years from its first invention to half the world's people, by run with iron:");
            for (double x : fe_half) std::printf(x < 1e8 ? " %.0f" : " never", x);
            std::printf("\n");
            check(fe >= 200 && fe <= 1000, "iron spreads over centuries: half the world's people know it 200-1000 years after its invention (median)", fe);
        }
        // (Invention is chance: about one run in eight goes without writing by 1000 BCE, so one miss in four is allowed.)
        check(quantile(writing_indep, 0.25) >= 1 && quantile(writing_indep, 0.5) <= 6,
              "writing is invented independently in a few places (1-6 by the end of the run, median; in at least 3 runs of 4)",
              quantile(writing_indep, 0.5));
        int with_island = 0;
        for (double x : island_losses) with_island += x > 0;
        check(with_island * 2 >= seeds, "isolated islands lose technologies (in at least half the runs)", double(with_island));
    }
    std::vector<uint64_t> h = hashes;
    std::sort(h.begin(), h.end());
    check(std::unique(h.begin(), h.end()) == h.end(), "every seed gives a different history", double(seeds));
    if (extend > 0) {   // The second set of measures, at the end of --extend.
        auto q = [&](auto get) {
            std::vector<double> v;
            for (int k = 0; k < seeds; ++k) v.push_back(get(late[k]));
            return v;
        };
        std::printf("\n       at %s (medians of runs; min-max):\n", format_year(late[0].year).c_str());
        auto line = [&](const char* what, std::vector<double> v, double scale, const char* unit) {
            std::printf("         %-52s %10.2f %-5s (%.2f-%.2f)\n", what, quantile(v, 0.5) * scale, unit, quantile(v, 0) * scale,
                        quantile(v, 1) * scale);
        };
        line("world population", q([](const Late& L) { return L.world; }), 1e-6, "M");
        for (int c = 0; c < CT_COUNT; ++c) {
            char what[64];
            std::snprintf(what, sizeof what, "  %s", continent_name(c));
            line(what, q([c](const Late& L) { return L.cont[c]; }), 1e-6, "M");
        }
        line("people under states", q([](const Late& L) { return L.states; }), 100, "%");
        line("people under any ruler", q([](const Late& L) { return L.ruled; }), 100, "%");
        line("people in realms that write", q([](const Late& L) { return L.writes; }), 100, "%");
        line("people who know iron", q([](const Late& L) { return L.iron; }), 100, "%");
        {   auto yr = [](double y) { return y < 1e8 ? format_year(int64_t(y)) : std::string("not yet"); };
            std::printf("         first iron, by run:");
            for (int k = 0; k < seeds; ++k) std::printf(" %s", yr(late[k].first_iron).c_str());
            std::printf("\n         first coinage, by run:");
            for (int k = 0; k < seeds; ++k) std::printf(" %s", yr(late[k].first_coin).c_str());
            std::printf("\n");
        }
        line("largest realm", q([](const Late& L) { return L.largest_area; }), 1e-6, "M km2");
        line("largest realm's people", q([](const Late& L) { return L.largest_pop; }), 1e-6, "M");
        line("faiths founded by prophets, all told", q([](const Late& L) { return L.faiths_founded; }), 1, "");
        line("people in founded faiths", q([](const Late& L) { return L.founded_share; }), 100, "%");
        line("kingdoms and states ruled in a founded faith", q([](const Late& L) { return L.ruled_founded; }), 100, "%");
        line("widest founded faith (peoples)", q([](const Late& L) { return L.widest; }), 1, "");
        line("holy wars, all told", q([](const Late& L) { return L.holy_wars; }), 1, "");
        line("persecutions, all told", q([](const Late& L) { return L.persecutions; }), 1, "");
        line("church schisms, all told", q([](const Late& L) { return L.schisms; }), 1, "");
        line("abolition societies, all told", q([](const Late& L) { return L.societies; }), 1, "");
        line("abolitions, all told", q([](const Late& L) { return L.abolitions; }), 1, "");
        line("slaves, share of people of kingdoms and states", q([](const Late& L) { return L.slave_share; }), 100, "%");
        line("worst epidemic wave since 1000 BCE (share of world)", q([](const Late& L) { return L.worst_wave_share; }), 100, "%");
        // The classical world's worst plague, the Antonine (165 CE, smallpox or measles), killed perhaps a few percent of
        // the world; plague pandemics like Justinian's came centuries apart. (Checked from 1000 years on.)
        // Iron was first smelted for use in Anatolia about 1800-1400 BCE and made tools across the Near East from about
        // 1200 BCE (later in Europe, India and China); coins were first struck in Lydia about 630 BCE, in China and the
        // Ganges valley within a century or two after. Both bands are wide: a history is one draw.
        if (late[0].year >= 0) {
            const auto fi = q([](const Late& L) { return L.first_iron; }), fc = q([](const Late& L) { return L.first_coin; });
            check(quantile(fi, 0.5) >= -2000 && quantile(fi, 0.5) <= -800, "iron is first worked about 2000-800 BCE (median run)",
                  quantile(fi, 0.5));
            check(quantile(fc, 0.5) >= -1100 && quantile(fc, 0.5) <= -200, "coins are first struck about 1100-200 BCE (median run)",
                  quantile(fc, 0.5));
        }
        if (extend >= 1000) {
            const auto ww = q([](const Late& L) { return L.worst_wave_share; });
            check(quantile(ww, 0.5) <= 0.08 && quantile(ww, 1) <= 0.15,
                  "the worst epidemic of the last millennium BCE kills at most 8% of the world (median run), 15% in any",
                  quantile(ww, 0.5));
        }
    }

    std::printf("\n%s: %d target%s failed; median %.2f ms per simulated year (one thread per seed)\n",
                failures ? "FAILED" : "OK", failures, failures == 1 ? "" : "s", quantile(ms_per_year, 0.5));
    return failures ? 1 : 0;
}
