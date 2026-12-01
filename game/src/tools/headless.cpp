// sim8_headless: run the simulation without a window.
//
//   sim8_headless --world world_f77.s8w [--years 100] [--threads N] [--seed S]
//                 [--save out.sav] [--load in.sav] [--climate-strength 1.0]
//
// Prints timings per system and the final state hash (same seed => same hash,
// on any thread count).
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>

#include "sim/simulation.h"
#include "sim/names.h"
#include "sim/stats.h"

using namespace sim8;

int main(int argc, char** argv) {
    std::string world_path, save_path, load_path;
    int years = 100;
    int report = 0;
    int threads = int(std::thread::hardware_concurrency());
    uint64_t seed = 1;
    ClimateParams climate;
    for (int i = 1; i < argc; ++i) {
        auto arg = [&](const char* name) { return std::strcmp(argv[i], name) == 0 && i + 1 < argc; };
        if (arg("--world")) world_path = argv[++i];
        else if (arg("--years")) years = std::atoi(argv[++i]);
        else if (arg("--threads")) threads = std::atoi(argv[++i]);
        else if (arg("--seed")) seed = std::strtoull(argv[++i], nullptr, 10);
        else if (arg("--save")) save_path = argv[++i];
        else if (arg("--load")) load_path = argv[++i];
        else if (arg("--climate-strength")) climate.strength = std::atof(argv[++i]);
        else if (arg("--report")) report = std::atoi(argv[++i]);
        else if (arg("--earth-like")) climate.earth_likeness = std::atof(argv[++i]);
        else {
            std::fprintf(stderr, "usage: sim8_headless --world FILE [--years N] [--threads N] [--seed S] "
                                 "[--save FILE] [--load FILE] [--climate-strength X] [--earth-like 0..1] [--report YEARS]\n");
            return 2;
        }
    }
    if (world_path.empty()) {
        std::fprintf(stderr, "--world is required\n");
        return 2;
    }
    if (threads < 1) threads = 1;
    try {
        auto t0 = std::chrono::steady_clock::now();
        World world = World::load(world_path);
        double load_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
        std::printf("world: %u cells, %d regions, %zu climate snapshots (loaded in %.0f ms)\n", world.n,
                    world.regions(), world.cyrs.size(), load_ms);
        Simulation sim(world, seed, threads, climate);
        if (!load_path.empty()) {
            sim.load(load_path);
            std::printf("loaded %s at %s\n", load_path.c_str(), format_year(sim.year()).c_str());
        }
        const size_t events_before = sim.state().events.size();
        auto t1 = std::chrono::steady_clock::now();
        auto print_stats = [&] {
            PopStats p = population_stats(sim);
            const GlobalClimate& g = sim.state().global;
            std::printf("%-10s glacial %.2f monsoon %+.2f sea %+6.1f m  pop %6.2f M  [", format_year(sim.year()).c_str(),
                        g.glacial, g.monsoon, g.sea_level, p.world / 1e6);
            for (int c = 0; c < CT_COUNT; ++c) std::printf(" %s %.2f", continent_name(c), p.by_continent[c] / 1e6);
            {
                size_t langs = 0;
                std::vector<uint8_t> fam(sim.state().languages.size(), 0);
                for (const Language& l : sim.state().languages)
                    if (l.speakers > 0) { ++langs; fam[l.family] = 1; }
                size_t fams = 0;
                for (uint8_t f : fam) fams += f;
                std::printf(" ]  languages %zu families %zu  splits %zu", langs, fams, p.events_by_type[EV_CULTURE_SPLIT]);
            }
            std::printf("  Europe farming %2.0f%%", 100 * p.farmers_by_continent[CT_EUROPE] / std::max(1.0, p.by_continent[CT_EUROPE]));
            std::printf("  farm %.2f herd %.2f fish %.2f M  domesticated %d  settlements %zu  cultures %zu  "
                        "migrations %zu\n", p.by_livelihood[LV_FARMING] / 1e6, p.by_livelihood[LV_HERDING] / 1e6,
                        p.by_livelihood[LV_AQUATIC] / 1e6, p.domesticated, p.settlements_alive, p.cultures_alive,
                        p.events_by_type[EV_MIGRATION]);
            {
                int alive = 0, lv[4] = {}, biggest = -1;
                float ruled = 0, best = 0;
                const auto& P = sim.state().polities;
                for (size_t k = 0; k < P.size(); ++k) {
                    if (P[k].flags & PF_ENDED) continue;
                    ++alive;
                    ++lv[P[k].level & 3];
                    ruled += P[k].pop;
                    if (P[k].pop > best) { best = P[k].pop; biggest = int(k); }
                }
                std::printf("           polities %d (chiefdoms %d, kingdoms %d, states %d) ever %zu  ruled %.2f M  feuds %zu raids %zu",
                            alive, lv[1], lv[2], lv[3], P.size(), ruled / 1e6, p.events_by_type[EV_FEUD_BEGINS], p.events_by_type[EV_RAID]);
                if (biggest >= 0) {
                    const Polity& b = P[size_t(biggest)];
                    NameBook nb(sim);
                    std::printf("  largest: %s (%.0fk people, %u cells, at %.0f,%.0f)", nb.polity(uint32_t(biggest)).c_str(),
                                b.pop / 1e3, b.cells, world.lat[b.capital_cell], world.lon[b.capital_cell]);
                }
                std::printf("\n");
            }
            std::fflush(stdout);
        };
        if (report > 0) {
            print_stats();
            for (int done = 0; done < years; done += report) {
                sim.run_years(std::min(report, years - done));
                print_stats();
            }
        } else {
            sim.run_years(years);
        }
        double run_s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t1).count();
        std::printf("ran %d years on %d threads in %.2f s (%.1f ms per year); now %s, sea level %+.1f m\n", years,
                    threads, run_s, years ? 1000.0 * run_s / years : 0.0, format_year(sim.year()).c_str(),
                    sim.state().sea_level);
        {   // the chronicle's growth over this run, by kind
            const auto& ev = sim.state().events;
            size_t by[EV_TYPE_COUNT] = {};
            for (size_t i = events_before; i < ev.size(); ++i)
                if (ev[i].type < EV_TYPE_COUNT) ++by[ev[i].type];
            std::printf("events this run: %zu (%.0f per century; log now %zu, cause pool %zu)\n", ev.size() - events_before,
                        years ? 100.0 * double(ev.size() - events_before) / years : 0.0, ev.size(),
                        sim.state().cause_pool.size());
            for (int t = 1; t < EV_TYPE_COUNT; ++t)
                if (by[t]) std::printf("  %-22s %zu\n", event_type_name(uint16_t(t)), by[t]);
        }
        for (auto& s : sim.scheduler().systems())
            std::printf("  %-12s runs %6llu  avg %7.3f ms  total %8.1f ms\n", s.name.c_str(),
                        (unsigned long long)s.runs, s.runs ? s.total_ms / s.runs : 0.0, s.total_ms);
        if (std::getenv("SIM8_EVENTS")) {
            int want = std::atoi(std::getenv("SIM8_EVENTS"));
            NameBook names(sim);
            for (const Event& e : sim.state().events)
                if (e.type == want || want < 0)
                    std::printf("  %s  %s\n", format_year(e.year).c_str(), describe_event(e, world, &names).c_str());
        }
        if (!save_path.empty()) {
            sim.save(save_path);
            std::printf("saved %s\n", save_path.c_str());
        }
        std::printf("hash %016llx\n", (unsigned long long)sim.hash());
    } catch (const std::exception& e) {
        std::fprintf(stderr, "error: %s\n", e.what());
        return 1;
    }
    return 0;
}
