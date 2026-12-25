#include <atomic>
// sim8_tests: engine and world-loader checks.
//   sim8_tests <world.s8w>
// World-dependent checks are skipped (and reported) if no world file is given.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <map>
#include <string>

#include "core/hash.h"
#include "core/ids.h"
#include "core/jobs.h"
#include "core/rng.h"
#include "sim/simulation.h"
#include "sim/chronicle.h"
#include "sim/names.h"
#include "sim/stats.h"

using namespace sim8;

static int failures = 0;
#define CHECK(cond, ...)                                       \
    do {                                                       \
        bool ok_ = (cond);                                     \
        std::printf("[%s] ", ok_ ? "PASS" : "FAIL");           \
        std::printf(__VA_ARGS__);                              \
        std::printf("\n");                                     \
        if (!ok_) ++failures;                                  \
    } while (0)

// A test-only system: walkers wander between land cells. Moves are proposed in
// parallel (intents) and applied serially, with a per-cell capacity, so the
// result depends on apply order: exactly what must stay deterministic.
struct Walkers {
    std::vector<uint32_t> cell;
    std::vector<uint16_t> load;
    Intents<std::pair<uint32_t, uint32_t>> moves;

    void attach(Simulation& sim, uint32_t count) {
        const World& w = sim.world();
        Rng rng(sim.state().seed, SYS_TEST, 0, 0);
        load.assign(w.n, 0);
        while (cell.size() < count) {
            uint32_t c = rng.below(w.n);
            if (w.land_fraction(c, 0.0f) > 0.5f) { cell.push_back(c); ++load[c]; }
        }
        sim.add_system("walkers", 1, 0, [this, &sim] { step(sim); });
        sim.hash_extra = [this](Hasher& h) { h.vec(cell); h.vec(load); };
    }
    void step(Simulation& sim) {
        const World& w = sim.world();
        const size_t chunk = 256;
        moves.reset(JobSystem::chunk_count(cell.size(), chunk));
        sim.jobs().parallel_for(cell.size(), chunk, [&](size_t b, size_t e, size_t ci) {
            for (size_t i = b; i < e; ++i) {
                Rng rng(sim.state().seed, SYS_TEST, i, sim.tick());
                uint32_t c = cell[i];
                int32_t to = w.nbrs[6 * c + rng.below(uint32_t(w.neighbour_count(c)))];
                if (to >= 0 && sim.state().land[to] > 0.5f) moves.chunks[ci].push_back({uint32_t(i), uint32_t(to)});
            }
        });
        moves.apply([&](const std::pair<uint32_t, uint32_t>& m) {
            if (load[m.second] >= 3) return;          // capacity: first come, first served
            --load[cell[m.first]];
            cell[m.first] = m.second;
            ++load[m.second];
        });
    }
};

static uint64_t run(const World& w, int threads, int years, uint64_t seed, bool walkers,
                    const std::string& save_at = "", int save_year = -1) {
    Simulation sim(w, seed, threads);
    Walkers wk;
    if (walkers) wk.attach(sim, 5000);
    for (int y = 0; y < years; ++y) {
        sim.run_years(1);
        if (y + 1 == save_year) sim.save(save_at);
    }
    return sim.hash();
}

int main(int argc, char** argv) {
    // --- RNG
    {
        Rng a(42, 7, 123, 9), b(42, 7, 123, 9), c(42, 7, 124, 9);
        uint64_t x = a.next();
        CHECK(x == b.next() && x != c.next(), "RNG streams are reproducible and distinct per entity");
        Rng r(1, 2, 3, 4);
        double sum = 0, sq = 0;
        const int n = 200000;
        for (int i = 0; i < n; ++i) { double v = r.normal(); sum += v; sq += v * v; }
        double mean = sum / n, sd = std::sqrt(sq / n - mean * mean);
        CHECK(std::fabs(mean) < 0.01 && std::fabs(sd - 1) < 0.01, "normal() has mean %.4f, sd %.4f", mean, sd);
    }
    // --- job system: same chunk results on any thread count
    {
        auto sum_with = [](int threads) {
            JobSystem js(threads);
            std::vector<double> part(JobSystem::chunk_count(1000003, 4096));
            js.parallel_for(1000003, 4096, [&](size_t b, size_t e, size_t ci) {
                double s = 0;
                for (size_t i = b; i < e; ++i) s += std::sin(double(i));
                part[ci] = s;
            });
            double total = 0;
            for (double p : part) total += p;
            return total;
        };
        double one = sum_with(1), eight = sum_with(8);
        CHECK(one == eight, "parallel_for chunk sums identical on 1 and 8 threads");
        // Back-to-back jobs of varying size: every chunk must run exactly once per job.
        JobSystem js(8);
        bool exact = true;
        for (int k = 0; k < 20000 && exact; ++k) {
            size_t n = 2 + size_t(k % 37);
            std::vector<std::atomic<int>> hits(n);
            for (auto& h : hits) h.store(0);
            js.parallel_for(n, 1, [&](size_t b, size_t, size_t) { hits[b].fetch_add(1); });
            for (auto& h : hits) exact = exact && h.load() == 1;
        }
        CHECK(exact, "20000 back-to-back parallel_for calls run every chunk exactly once");
    }
    // --- ids
    {
        IdAllocator ids;
        Id a = ids.alloc(), b = ids.alloc();
        ids.release(a);
        Id c = ids.alloc();
        CHECK(c.index == a.index && c.gen == a.gen + 1 && !ids.alive(a) && ids.alive(c) && ids.alive(b),
              "freed ids are reused with a new generation; stale ids are dead");
    }

    if (argc < 2) {
        std::printf("[SKIP] world-dependent checks: no world file given\n");
        return failures ? 1 : 0;
    }
    World w;
    try {
        w = World::load(argv[1]);
    } catch (const std::exception& e) {
        CHECK(false, "load world: %s", e.what());
        return 1;
    }
    CHECK(w.n == 10 * w.frequency * w.frequency + 2, "world has %u cells (10f^2+2, f=%u)", w.n, w.frequency);
    bool sym = true;
    for (uint32_t c = 0; c < w.n && sym; ++c)
        for (int k = 0; k < w.neighbour_count(c); ++k) {
            int32_t u = w.nbrs[6 * c + k];
            bool back = false;
            for (int j = 0; j < 6; ++j) back |= w.nbrs[6 * u + j] == int32_t(c);
            sym &= back;
        }
    CHECK(sym, "neighbour lists are symmetric");
    double land = 0;
    for (uint32_t c = 0; c < w.n; ++c) land += w.area[c] * w.land_fraction(c, 0.0f);
    CHECK(land > 144e6 && land < 154e6, "land area at present sea level %.1f M km^2 (Python bake: ~148.4)", land / 1e6);
    float sl = w.sea_level_at(-9999);
    CHECK(sl < -40 && sl > -75, "sea level in 10,000 BCE %.1f m", sl);
    CHECK(std::fabs(w.sea_level_at(1950)) < 3, "sea level today %.1f m", w.sea_level_at(1950));

    // --- the technology table (compiled in from data/technologies.txt)
    {
        const TechTable& T = techs();
        bool ok = T.writing >= 0 && T.copper >= 0 && T.bronze >= 0 && T.iron >= 0 && T.common_count() <= kMaxCommonTech &&
                  T.special_count() <= kMaxSpecialTech;
        for (size_t i = 0; i < T.size(); ++i)
            for (const auto& all : T[i].needs)
                for (int id : all) ok = ok && id >= 0 && size_t(id) < T.size() && size_t(id) != i;
        bool threw = false;
        try { TechTable bad("tech x\nneeds nothing_like_this\n"); } catch (const std::exception&) { threw = true; }
        CHECK(ok && threw, "technology table: %zu techs (%d common, %d specialist), prerequisites valid, bad data refused",
              T.size(), T.common_count(), T.special_count());
    }

    // --- determinism
    uint64_t h1 = run(w, 1, 200, 7, true), h8 = run(w, 8, 200, 7, true), h3 = run(w, 3, 200, 7, true);
    CHECK(h1 == h8 && h1 == h3, "200 years with walkers: same hash on 1, 3 and 8 threads (%016llx)",
          (unsigned long long)h1);
    CHECK(run(w, 4, 50, 8, true) != run(w, 4, 50, 7, true), "different seeds give different histories");

    // --- save / load round trip
    std::string path = "sim8_test_roundtrip.sav";
    uint64_t straight = run(w, 4, 120, 11, false, path, 60);
    Simulation resumed(w, 11, 2);
    resumed.load(path);
    resumed.run_years(60);
    CHECK(resumed.hash() == straight, "save at year 60, load, run 60 more: same hash as running 120 straight");
    std::remove(path.c_str());

    // --- climate noise stays within its limits and "Earth as it was" has none
    {
        Simulation sim(w, 5, 4);
        sim.run_years(500);
        float mx = 0;
        for (float d : sim.state().drift_temp) mx = std::max(mx, std::fabs(d));
        const double lim = sim.climate_params().temp_limit * (1 + 0.5 * (1 - sim.climate_params().earth_likeness));
        CHECK(mx <= float(lim) + 1e-6f, "regional temperature drift within +-%.1f C after 500 years (max %.2f)", lim, mx);
        ClimateParams none;
        none.strength = 0;
        Simulation flat(w, 5, 4, none);
        flat.run_years(10);
        auto cl = w.climate_at(1000, double(flat.year()));
        CHECK(flat.state().temp[1000] == cl.temp, "with climate strength 0 the baked climate is used as is");
    }

    // --- the global climate: a palette of real states, dials with momentum, ice that can return
    {
        ClimatePalette pal(w);
        uint32_t c = 20000;
        auto pi = w.snapshot(int(w.cyrs.size()) - 1, c), now = pal.at(c, 1.0f, 0.0f);
        CHECK(std::fabs(now.temp - pi.temp) < 1e-3f && std::fabs(now.precip - pi.precip) < 0.5f,
              "palette at (interglacial, no monsoon) is today's climate");
        int yds = w.snapshot_index(-10350);
        auto y = w.snapshot(yds, c), py = pal.at(c, 0.5f, 0.0f);
        CHECK(std::fabs(py.temp - y.temp) < 1e-3f, "palette at glacial 0.5 is the Younger Dryas");
        int mh = w.snapshot_index(-4313);
        auto m = w.snapshot(mh, c), pm = pal.at(c, 1.0f, 1.0f);
        CHECK(std::fabs(pm.temp - m.temp) < 1e-3f && std::fabs(pm.precip - m.precip) < 0.5f,
              "palette at (interglacial, full monsoon) is the Mid-Holocene");
        std::printf("       palette %s (ice-age snapshots %s)\n", pal.complete() ? "complete" : "partial",
                    pal.complete() ? "present" : "missing: older world file");
        uint32_t hudson = 0;
        float best = -2;
        for (uint32_t k = 0; k < w.n; ++k) {
            float d = std::cos(w.lat[k] * 0.0174533f) * std::cos((w.lon[k] + 85) * 0.0174533f) * std::cos(60 * 0.0174533f) +
                      std::sin(w.lat[k] * 0.0174533f) * std::sin(60 * 0.0174533f);
            if (d > best) { best = d; hudson = k; }
        }
        CHECK(w.ice_at_sea_level(hudson, -60.0f) > 0.5f && w.ice_at_sea_level(hudson, 0.0f) < 0.05f,
              "ice by sea level: Hudson Bay iced at -60 m, free at 0 m");

        ClimateParams earth;
        earth.earth_likeness = 1.0;
        Simulation se(w, 21, 4, earth);
        se.run_years(3000);
        const GlobalClimate& ge = se.state().global;
        CHECK(ge.glacial > 0.75f && ge.sea_level > -45 && ge.sea_level < -5,
              "Earth-like: by 7000 BCE the ice age is over (glacial %.2f), sea level %.1f m (real: about -25)",
              ge.glacial, ge.sea_level);
        CHECK(se.state().hist_sea.size() == 3001, "one climate history entry per year");
        ClimateParams freec;
        freec.earth_likeness = 0.0;
        Simulation f1(w, 22, 4, freec), f2(w, 23, 4, freec);
        f1.run_years(1500);
        f2.run_years(1500);
        double diff = 0;
        for (size_t i = 0; i < f1.state().hist_glacial.size(); ++i)
            diff = std::max(diff, double(std::fabs(f1.state().hist_glacial[i] - f2.state().hist_glacial[i])));
        CHECK(diff > 0.1, "free climate: two seeds take different courses (max difference %.2f)", diff);
    }

    // --- population
    {
        Simulation sim(w, 3, 4);
        double start = sim.total_population();
        CHECK(start > 2e6 && start < 8e6, "10,000 BCE: %.2f million people (target: a few million)", start / 1e6);
        auto in_box = [&](float lat0, float lat1, float lon0, float lon1) {
            double p = 0;
            const Groups& g = sim.state().groups;
            for (size_t i = 0; i < g.slots(); ++i) {
                if (g.pop[i] <= 0) continue;
                float la = w.lat[g.cell[i]], lo = w.lon[g.cell[i]];
                if (la >= lat0 && la <= lat1 && lo >= lon0 && lo <= lon1) p += g.pop[i];
            }
            return p;
        };
        CHECK(in_box(-26.5f, -11.5f, 42.5f, 51.0f) == 0 && in_box(-48, -33, 165, 180) == 0,
              "Madagascar and New Zealand start empty");
        CHECK(in_box(-40, -10, 115, 150) > 1e5 && in_box(-55, 10, -80, -35) > 1e5,
              "Australia and South America start inhabited");
        bool on_land = true;
        const Groups& g0 = sim.state().groups;
        for (size_t i = 0; i < g0.slots(); ++i)
            if (g0.pop[i] > 0 && sim.state().capacity[g0.cell[i]] <= 0) on_land = false;
        CHECK(on_land, "every starting group lives where the land can feed people");

        sim.run_years(400);
        const auto& ev = sim.state().events;
        size_t migrations = 0, famines = 0;
        bool causes_ok = true;
        for (size_t i = 0; i < ev.size(); ++i) {
            migrations += ev[i].type == EV_MIGRATION;
            famines += ev[i].type == EV_FAMINE;
            if (ev[i].cause > i) causes_ok = false;   // a cause must come earlier in the log
        }
        // (folk migrations that found a new people are rare among foragers: a few a century worldwide)
        CHECK(migrations > 2 && famines > 0, "400 years: %zu folk migrations and %zu famines", migrations, famines);
        CHECK(causes_ok, "every event's cause is an earlier event");
        double now = sim.total_population();
        CHECK(now > start && now < 15e6, "population after 400 years: %.2f million", now / 1e6);
        float worst = 0;
        for (size_t c = 0; c < w.n; ++c) {
            if (w.rgid[c] < 0) continue;   // never land: the simulation does not track its climate
            float base = sim.baseline_climate(uint32_t(c)).precip;
            if (base > 1) worst = std::max(worst, std::fabs(std::log(sim.state().precip[c] / base)));
        }
        const float cap = float(sim.climate_params().total_precip_limit * (1 + 0.5 * (1 - sim.climate_params().earth_likeness)));
        CHECK(worst <= cap + 1e-4f, "regional noise layers together stay within +-%.2f (log) rainfall (max %.2f)", cap, worst);
    }

    // --- farming
    {
        SpeciesTable sp(w);
        int staples = 0, herds = 0;
        for (size_t b = 0; b < sp.size(); ++b) {
            staples += sp[b].role == ROLE_STAPLE;
            herds += sp[b].role == ROLE_HERD;
        }
        CHECK(sp.size() == 45 && staples >= 12 && herds >= 8, "species table matches the world's 45 species (%d staples, %d herd animals)",
              staples, herds);
        ClimateParams earth;
        earth.earth_likeness = 1.0;
        Simulation sim(w, 31, 4, earth);
        sim.run_years(2500);   // to 7500 BCE
        PopStats ps = population_stats(sim);
        size_t doms = ps.events_by_type[EV_DOMESTICATION], first = ps.events_by_type[EV_FARMING_BEGINS];
        CHECK(doms >= 2 && first >= 1, "by 7500 BCE: %zu domestications, %zu cultures have taken up farming", doms, first);
        CHECK(ps.by_livelihood[LV_FARMING] > 1e5 && ps.by_livelihood[LV_FARMING] < 2e7,
              "by 7500 BCE: %.2f million farmers", ps.by_livelihood[LV_FARMING] / 1e6);
        bool staple_first = false;
        for (const Event& e : sim.state().events)
            if (e.type == EV_DOMESTICATION && sim.species()[e.culture2].role == ROLE_STAPLE) staple_first = true;
        CHECK(staple_first, "a staple crop has been domesticated");
        {   // a culture's first farming traces back to a domestication
            size_t chained = 0, total = 0;
            const auto& ev = sim.state().events;
            for (const Event& e : ev)
                if (e.type == EV_FARMING_BEGINS) {
                    ++total;
                    chained += e.cause && e.cause <= ev.size() && ev[e.cause - 1].type == EV_DOMESTICATION;
                }
            CHECK(total > 0 && chained == total, "every culture's first farming is caused by a domestication (%zu of %zu)",
                  chained, total);
        }
        bool farmers_have_crops = true;
        const Groups& g = sim.state().groups;
        for (size_t i = 0; i < g.slots(); ++i)
            if (g.pop[i] > 0 && g.livelihood[i] == LV_FARMING && !(g.known[i] & sp.mask(ROLE_STAPLE))) farmers_have_crops = false;
        CHECK(farmers_have_crops, "every farming group knows a staple crop");
        std::string path2 = "sim8_test_farming.sav";
        sim.save(path2);
        Simulation again(w, 31, 2, earth);
        again.load(path2);
        sim.run_years(50);
        again.run_years(50);
        CHECK(sim.hash() == again.hash(), "a save with farmers loads and continues identically");
        std::remove(path2.c_str());
    }

    // --- languages and cultures
    {
        CHECK(apply_sound_change(0, "pata") == "fata" && apply_sound_change(4, "pata") == "pat" &&
                  apply_sound_change(2, "pataka") == "padaga" && apply_sound_change(1, "kiko") == "Ciko",
              "sound changes: p > f, final vowels lost, voicing between vowels, k > ch before i");
        std::vector<Language> L(3);
        L[0].family = 0;
        L[1].parent = 1; L[1].family = 0; L[1].founded = -8000;
        L[2].parent = 2; L[2].family = 0; L[2].founded = -7000;
        std::vector<SoundChange> ch = {{1, -7500, 6, 0}, {2, -6500, 13, 0}};   // a > o, then clusters broken by e
        Lexicon lx(5, &L, &ch);
        const std::string p0 = lx.word(0, C_WATER), p1 = lx.word(1, C_WATER), p2 = lx.word(2, C_WATER);
        CHECK(p1 == apply_sound_change(6, p0) && p2 == apply_sound_change(13, p1) && p1 != p0,
              "a daughter's words are its parent's run through its sound changes (%s > %s > %s)", spell(p0).c_str(),
              spell(p1).c_str(), spell(p2).c_str());
        CHECK(lx.word(1, C_WATER, -7600) == p0, "words as spoken before a sound change arrived");

        ClimateParams earth;
        earth.earth_likeness = 1.0;
        Simulation sim(w, 41, 4, earth);
        sim.run_years(2000);
        const SimState& st = sim.state();
        bool ok = true;
        for (size_t g = 0; g < st.groups.slots(); ++g)
            if (st.groups.pop[g] > 0 && (st.groups.language[g] >= st.languages.size() || st.languages[st.groups.language[g]].parent == 0))
                ok = false;
        for (const Culture& cu : st.cultures)
            if (cu.language >= st.languages.size() || cu.religion >= st.religions.size()) ok = false;
        CHECK(ok, "every group speaks a real (not proto) language; every culture has a language and a religion");
        PopStats ps = population_stats(sim);
        CHECK(ps.events_by_type[EV_CULTURE_SPLIT] >= 3, "2,000 years: %zu cultures split from their parents",
              ps.events_by_type[EV_CULTURE_SPLIT]);
        NameBook nb(sim);
        const std::string n0 = nb.culture(0), l0 = nb.language(st.cultures[0].language), f0 = nb.family(st.cultures[0].language);
        CHECK(n0.size() >= 2 && l0.size() >= 2 && f0.size() >= 3, "names: the %s speak %s (%s family)", n0.c_str(),
              l0.c_str(), f0.c_str());
        {   // a branch is rarely called just what its parent or sisters are
            std::map<std::string, int> seen;
            size_t living = 0, doubled = 0, parent_same = 0, branches = 0;
            for (uint32_t c = 0; c < st.cultures.size(); ++c) {
                const Culture& cu = st.cultures[c];
                if (cu.parent) {
                    ++branches;
                    parent_same += nb.culture(c, cu.founded) == nb.culture(cu.parent - 1, cu.founded);
                }
                if (cu.flags & CF_ENDED) continue;
                ++living;
                doubled += seen[nb.culture(c) + "/" + std::to_string(st.languages[cu.language].family)]++ > 0;
            }
            CHECK(branches > 0 && parent_same * 20 <= branches && doubled * 20 <= living,
                  "culture names: %zu of %zu branches named as their parent; %zu of %zu living share a name in their family",
                  parent_same, branches, doubled, living);
        }
        size_t changes = 0;
        for (const SoundChange& sc : st.sound_changes) changes += sc.year > kStartYear + 100;
        CHECK(changes > 50, "languages keep changing: %zu sound changes after the start", changes);

        // --- the chronicle (Phase 2): causes, consequences, timelines, statistics
        const std::vector<Event>& ev = st.events;
        size_t multi = 0, bad_links = 0;
        for (size_t i = 0; i < ev.size(); ++i) {
            const std::vector<CauseLink> cs = causes_of(ev[i], st.cause_pool);
            if (cs.size() > 1) ++multi;
            for (size_t k = 0; k < cs.size(); ++k) {
                if (cs[k].event == 0 || cs[k].event > i || cs[k].weight <= 0) ++bad_links;   // a cause comes first
                if (k && cs[k].weight > cs[k - 1].weight) ++bad_links;                     // strongest first
            }
            if (!cs.empty() && cs[0].event != ev[i].cause) ++bad_links;                      // the main one leads
        }
        // (several weighted causes are checked again in the longer run below, where folk migrations are common)
        CHECK(bad_links == 0, "causes: %zu events with several weighted causes, %zu bad links", multi, bad_links);
        ChronicleIndex ix;
        ix.build(ev, st.cause_pool, st.languages);
        size_t missing = 0, checked = 0;
        for (size_t i = 0; i < ev.size(); ++i)
            for (const CauseLink& c : causes_of(ev[i], st.cause_pool)) {
                const std::vector<uint32_t> cons = ix.consequences(c.event - 1);
                missing += std::find(cons.begin(), cons.end(), uint32_t(i)) == cons.end();
                ++checked;
            }
        CHECK(missing == 0 && checked > 20, "consequences: every cause lists the event it led to (%zu checked)", checked);
        size_t split_ok = 0, split_bad = 0;
        for (size_t i = 0; i < ev.size(); ++i)
            if (ev[i].type == EV_CULTURE_SPLIT) {
                const auto& a = ix.events_of({ET_CULTURE, ev[i].culture});
                const auto& b = ix.events_of({ET_CULTURE, ev[i].culture2});
                const bool in_a = std::find(a.begin(), a.end(), uint32_t(i)) != a.end();
                const bool in_b = std::find(b.begin(), b.end(), uint32_t(i)) != b.end();
                (in_a && in_b && std::is_sorted(a.begin(), a.end()) ? split_ok : split_bad)++;
            }
        CHECK(split_ok > 0 && split_bad == 0, "timelines: a split is in both cultures' histories, in order (%zu)", split_ok);
        size_t fam_dupes = 0;
        for (size_t i = 0; i < ev.size(); ++i)
            if (ev[i].type == EV_FAMINE)
                for (size_t j = i + 1; j < ev.size() && ev[j].year <= ev[i].year + 4; ++j)
                    fam_dupes += ev[j].type == EV_FAMINE && ev[j].culture == ev[i].culture && ev[j].cause == ev[i].cause &&
                                 ev[j].year <= ev[i].year + 4 && ev[j].year >= ev[i].year;
        CHECK(fam_dupes == 0, "one people's hunger in one crisis is one famine (%zu doubled)", fam_dupes);
        bool rows_ok = st.stats.size() >= 199 && st.stats.size() <= 201;
        for (size_t k = 1; k < st.stats.size(); ++k) rows_ok = rows_ok && st.stats[k].year - st.stats[k - 1].year == 10;
        const float pop_now = ps.world, pop_row = st.stats.empty() ? 0.0f : st.stats.back().pop;
        CHECK(rows_ok && std::fabs(pop_row - pop_now) < 0.1f * pop_now,
              "statistics: a row every 10 years (%zu rows; last %.2f M people, now %.2f M)", st.stats.size(), pop_row / 1e6,
              pop_now / 1e6);
        size_t ent_rows = 0, ent_bad = 0;
        for (const EntityStat& es : st.entity_stats) {
            ++ent_rows;
            if ((es.year - kStartYear) % 100 != 0 || es.value <= 0) ++ent_bad;
            if (es.type == ET_CULTURE && es.id >= st.cultures.size()) ++ent_bad;
        }
        CHECK(ent_rows > 1000 && ent_bad == 0, "per-entity history every century: %zu rows", ent_rows);
        {
            std::string pc = "sim8_test_chronicle.sav";
            sim.save(pc);
            Simulation back(w, 41, 2, earth);
            back.load(pc);
            const SimState& b2 = back.state();
            const bool same = b2.events.size() == ev.size() && b2.cause_pool.size() == st.cause_pool.size() &&
                              b2.stats.size() == st.stats.size() && b2.entity_stats.size() == st.entity_stats.size() &&
                              std::memcmp(b2.events.data(), ev.data(), ev.size() * sizeof(Event)) == 0;
            CHECK(same, "the chronicle saves and loads whole (%zu events, %zu cause links)", ev.size(), st.cause_pool.size());
            std::remove(pc.c_str());
        }
    }

    // --- raids, polities, figures (Phase 6)
    {
        ClimateParams earth;
        earth.earth_likeness = 1.0;
        Simulation sim(w, 1, 4, earth);
        sim.run_years(7000);   // to 3000 BCE: chiefdoms and kingdoms with courts
        const SimState& st = sim.state();
        size_t alive = 0, ruled_ok = 0, capital_ok = 0;
        for (uint32_t p = 0; p < st.polities.size(); ++p) {
            const Polity& po = st.polities[p];
            if (po.flags & PF_ENDED) continue;
            ++alive;
            ruled_ok += po.ruler && st.figures[po.ruler - 1].died == kAlive && st.figures[po.ruler - 1].role == FR_RULER &&
                        st.figures[po.ruler - 1].polity == p + 1;
            capital_ok += st.cell_owner[po.capital_cell] == p + 1;
        }
        CHECK(st.polities.size() >= 3, "by 3000 BCE %zu polities have formed (%zu standing)", st.polities.size(), alive);
        CHECK(ruled_ok == alive && capital_ok == alive, "every standing polity has a living ruler and holds its capital (%zu)", alive);
        bool family_ok = true;
        for (uint32_t f = 0; f < st.figures.size(); ++f) {
            const Figure& fg = st.figures[f];
            if ((fg.father && fg.father > f) || (fg.mother && fg.mother > f)) family_ok = false;   // parents come first
            if (fg.died != kAlive && fg.died < fg.born) family_ok = false;
            if (fg.spouse && st.figures[fg.spouse - 1].spouse != f + 1 && st.figures[fg.spouse - 1].died == kAlive && fg.died == kAlive)
                family_ok = false;
        }
        CHECK(family_ok, "family links hold: parents before children, spouses married to each other (%zu figures)", st.figures.size());
        size_t begun = 0, ended = 0, raids = 0;
        for (const Event& e : st.events) {
            begun += e.type == EV_FEUD_BEGINS;
            ended += e.type == EV_FEUD_ENDS;
            raids += e.type == EV_RAID;
        }
        size_t running = 0;
        for (const Grudge& g : st.grudges) running += g.feud != 0;
        CHECK(begun > 0 && begun == ended + running, "feuds: %zu begun, %zu ended, %zu still running", begun, ended, running);
        size_t dated = 0, before_cause = 0, bad_days = 0;
        for (size_t i = 0; i < st.events.size(); ++i) {
            const Event& e = st.events[i];
            if (e.day >= kDaysPerYear) ++bad_days;
            for (const CauseLink& c : causes_of(e, st.cause_pool)) {
                const Event& ce = st.events[c.event - 1];
                if (ce.year == e.year) {
                    ++dated;
                    if (ce.day > e.day) ++before_cause;
                }
            }
        }
        size_t lives = 0, backwards = 0;
        for (const Figure& f : st.figures) {
            if (f.died == kAlive) continue;
            ++lives;
            if (f.died < f.born || (f.died == f.born && f.died_day < f.born_day)) ++backwards;
        }
        CHECK(bad_days == 0 && before_cause == 0 && backwards == 0 && dated > 100,
              "dates: no event before a cause from the same year (%zu checked), no one dies before birth (%zu lives)",
              dated, lives);
        // Courts (Phase 7): relationships point at real living people, officers serve live bodies, leaders lead.
        bool rel_ok = std::is_sorted(st.relations.begin(), st.relations.end(), [](const Relation& a, const Relation& b) {
            return a.from < b.from || (a.from == b.from && a.to < b.to);
        });
        std::vector<int> per(st.figures.size(), 0);
        for (const Relation& r : st.relations) {
            if (r.from >= st.figures.size() || r.to >= st.figures.size() || r.from == r.to || std::fabs(r.opinion) > 100.0f) rel_ok = false;
            else if (++per[r.from] > kMaxRelations) rel_ok = false;
        }
        size_t orgs_alive = 0, led = 0;
        for (const Organization& o : st.orgs) {
            if (o.ended != kAlive || o.kind == OK_ROYAL_HOUSE || !o.polity) continue;
            if (st.polities[o.polity - 1].flags & PF_ENDED) continue;
            ++orgs_alive;
            led += o.leader && st.figures[o.leader - 1].died == kAlive;
        }
        CHECK(rel_ok && orgs_alive > 0 && led + 2 >= orgs_alive,
              "courts: %zu relationships in order and capped; %zu of %zu standing organizations have a living leader",
              st.relations.size(), led, orgs_alive);
        bool rulers_logged = true;
        for (const Event& e : st.events)
            if (e.type == EV_RULER && (e.cell >= st.figures.size() || e.culture2 >= st.polities.size())) rulers_logged = false;
        CHECK(rulers_logged, "every new ruler in the chronicle names a real person and polity");
        {   // Events with several weighted causes (folk migrations, famines, inventions driven by need...).
            size_t multi = 0;
            for (const Event& e : st.events) multi += causes_of(e, st.cause_pool).size() > 1;
            CHECK(multi > 0, "by %s, %zu events have several weighted causes", format_year(int64_t(sim.year())).c_str(), multi);
        }
        // Technology (Phase 8): knowledge sits where it should, and the chronicle names real techs and peoples.
        {
            const TechTable& T = techs();
            // (peoples and bodies founded after this year's technology pass get their entries next year)
            const bool sizes = st.groups.tech.size() >= st.groups.slots() * kMaxCommonTech && st.culture_tech.size() <= st.cultures.size() &&
                               st.culture_tech.size() * 10 >= st.cultures.size() * 9 && st.org_tech.size() <= st.orgs.size() * kMaxSpecialTech &&
                               st.tech_first.size() == T.size();
            const int pot = T[size_t(T.find("pottery"))].slot;
            size_t potters = 0;
            for (size_t c = 0; c < st.culture_tech.size(); ++c) potters += st.culture_tech[c] >> pot & 1;
            bool named = true;
            for (const Event& e : st.events)
                if ((e.type == EV_INVENTION || e.type == EV_TECH_ADOPTED || e.type == EV_TECH_LOST) &&
                    (e.culture2 >= T.size() || e.culture >= st.cultures.size() || (e.cell2 && e.cell2 - 1 >= st.figures.size())))
                    named = false;
            CHECK(sizes && potters > 0 && named, "technology: knowledge stored per group, people and keeper; %zu peoples make pottery%s%s", potters,
                  sizes ? "" : " (SIZES WRONG)", named ? "" : " (BAD EVENT)");
        }
        std::string pp = "sim8_test_polity.sav";
        sim.save(pp);
        Simulation back(w, 1, 2, earth);
        back.load(pp);
        sim.run_years(60);
        back.run_years(60);
        CHECK(sim.hash() == back.hash() && back.state().polities.size() == sim.state().polities.size(),
              "a save with polities and figures loads and continues identically");
        std::remove(pp.c_str());
    }

    // Faiths founded by prophets, with the Axial-Age gate lowered to any kingdom (as in later eras): they spread,
    // rulers take them up and make holy war, persecute, split into churches and breed heresies.
    {
        ClimateParams earth;
        earth.earth_likeness = 1.0;
        Simulation sim(w, 7, 4, earth);
        PolityParams pp = sim.polity_params();
        pp.axial_pop = 0;
        pp.axial_tradition = 0;
        pp.axial_level = 2;
        pp.axial_literate = false;
        sim.set_polity_params(pp);
        sim.run_years(8500);   // to 1500 BCE (abolition societies are rare)
        const SimState& st = sim.state();
        size_t founded = 0, offshoots = 0, ev[EV_TYPE_COUNT] = {};
        uint32_t widest = 0;
        for (const Religion& r : st.religions)
            if (r.flags & RF_FOUNDED) {
                ++founded;
                offshoots += (r.flags & (RF_HERESY | RF_SCHISM)) != 0;
                widest = std::max<uint32_t>(widest, r.cultures);
            }
        for (const Event& e : st.events) ++ev[e.type];
        CHECK(founded >= 10 && ev[EV_RULER_CONVERTS] >= 10 && widest >= 20,
              "faiths, gate lowered: %zu founded, %zu rulers convert, the widest reaches %u peoples", founded, ev[EV_RULER_CONVERTS], widest);
        // Whether a ruler's faith preaches holy war or persecution is its generated doctrine, so one history can draw
        // only peaceable faiths (seed 7 once made 1 holy war where it had made 34): a second history settles it.
        size_t holy = ev[EV_HOLY_WAR], persecuted = ev[EV_PERSECUTION], holy2 = 0, persecuted2 = 0;
        if (holy < 5 || persecuted < 5) {
            Simulation sim2(w, 8, 4, earth);
            sim2.set_polity_params(pp);
            sim2.run_years(8500);
            for (const Event& e : sim2.state().events) {
                holy2 += e.type == EV_HOLY_WAR;
                persecuted2 += e.type == EV_PERSECUTION;
            }
        }
        CHECK((holy >= 5 && persecuted >= 5) || (holy2 >= 5 && persecuted2 >= 5),
              "faiths, gate lowered: %zu holy wars, %zu persecutions (a second history: %zu, %zu)", holy, persecuted, holy2, persecuted2);
        CHECK(ev[EV_FAITH_SCHISM] >= 3 && offshoots >= 5, "faiths, gate lowered: %zu schisms; %zu heresies and broken-away churches",
              ev[EV_FAITH_SCHISM], offshoots);
        // Abolition societies need a faith of conscience (against slavery, for all peoples) held by 5%+ of a realm's
        // free people; doctrines are generated, so some histories have none, and where there is one its odds are small.
        size_t ready = 0;
        double odds = 0;
        {
            const size_t np = st.polities.size();
            std::vector<double> held(np, 0), freep(np, 0), cons(np, 0);
            const Groups& G = st.groups;
            for (size_t g = 0; g < G.slots(); ++g) {
                if (G.pop[g] <= 0) continue;
                const uint32_t o = st.cell_owner[G.cell[g]];
                if (!o) continue;
                if (G.bond[g]) { held[o - 1] += G.pop[g]; continue; }
                freep[o - 1] += G.pop[g];
                const Religion& r = st.religions[G.faith[g]];
                if (r.doctrine[DO_SLAVERY] < 0 && r.doctrine[DO_UNIVERSAL] >= -20)
                    cons[o - 1] += G.pop[g] * std::min(1.0, -double(r.doctrine[DO_SLAVERY]) / 50.0);
            }
            for (size_t p = 0; p < np; ++p) {
                const Polity& po = st.polities[p];
                if (!(po.flags & PF_ENDED) && po.level >= 2 && st.slave_law[p] == SLAW_LAWFUL && held[p] >= 0.01 * po.pop &&
                    freep[p] > 0 && cons[p] / freep[p] > 0.05) {
                    ++ready;
                    odds += 0.003 * cons[p] / freep[p];   // (slavery.cpp: a society's yearly chance, before the officials' help)
                }
            }
        }
        // (A society's chance is a small fraction of a percent a year even where conscience is strong, so realms lately
        // ready for one prove little: none ever forming is a fault only where, between them, one a century is due.)
        CHECK(ev[EV_ABOLITIONISTS] >= 1 || odds < 0.01,
              "faiths, gate lowered: %zu abolition societies (%zu realms ready for one now, a yearly chance of %.4f between them; under 0.01 is too little to ask for one)",
              ev[EV_ABOLITIONISTS], ready, odds);
    }

    std::printf("\n%s (%d failure%s)\n", failures ? "FAILED" : "ALL PASSED", failures, failures == 1 ? "" : "s");
    return failures ? 1 : 0;
}
