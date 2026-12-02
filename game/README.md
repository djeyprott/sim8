# sim8 game (C++)

Phases 0 to 8 of the build plan: the engine skeleton, the world-file loader, the random climate,
forager population and migration, farming, herding and settlements, cultures and languages, the chronicle, raids and polities, courts and organizations, technology, and the app.

| Path | What it is |
|---|---|
| `src/core/rng.h` | Counter-based random streams keyed by (seed, system, entity, tick) |
| `src/core/jobs.*` | Fixed-chunk `parallel_for` and per-chunk `Intents` (two-phase updates) |
| `src/core/scheduler.h` | Systems on their own periods in daily ticks (365-day years), with timings |
| `src/core/ids.h` | Generational entity ids |
| `src/core/hash.h`, `binio.h` | State hashing, CRC32, the sectioned save format |
| `src/world/world.*` | Loads `.s8w`: checksums, all sections, land fraction, sea level, ice and climate interpolation |
| `src/sim/simulation.*` | State, the daily clock (each year settled on 31 December, every event dated), saves, and the climate system (baked snapshots + drift, weather, megadroughts, volcanic winters, linked oscillations) |
| `src/sim/population.cpp` | Forager groups: capacity, growth, famine, drift, folk migrations, daughter cultures, the start of 10,000 BCE |
| `src/sim/farming.*` | Species roles, crop and herd envelopes, farm and herd capacity |
| `src/sim/climate.*` | The global climate: palette of real states, Earth's path, ice equilibrium |
| `src/sim/culture.cpp` | Culture traits, drift, splits, assimilation; language splits and switching; folk religion |
| `src/sim/language.*` | Sound systems, the sound-change catalogue, words through a language's lineage |
| `src/sim/names.*` | Names with meanings for cultures, languages, families, settlements and gods |
| `src/sim/events.*` | Event records and their descriptions |
| `src/sim/polity.h`, `polity.cpp` | Polities, figures, organizations: formation, control, economy, succession, wars, breakaways |
| `data/technologies.txt` | The technology table (compiled into the game at build time) |
| `src/sim/tech.h`, `tech.cpp` | Reads the technology table; scripts |
| `src/sim/technology.cpp` | Invention, spread, practice and loss of knowledge; priests' and scribes' learning; what knowledge does |
| `src/sim/court.cpp` | Relationships, ambition and fear, organizations' leaders and officers, elites and offices, rulers' and organizations' decisions, prophets |
| `src/sim/conflict.cpp` | Raids, grudges and feuds between peoples |
| `src/sim/chronicle.*` | Participants, causes, the consequences and entity → events indices |
| `src/sim/stats.*` | Totals by continent for reports |
| `src/app/*` | `sim8`: GLFW + OpenGL + Dear ImGui docking app with map modes, inspector, time controls, profiler, and the Chronicle (legends browser, `chronicle_view.*`) |
| `src/tools/headless.cpp` | `sim8_headless`: runs without a window, prints population reports, timings and the state hash |
| `src/tools/batch.cpp` | `sim8_batch`: many seeds side by side, checked against the calibration targets |
| `tests/test_main.cpp` | `sim8_tests`: RNG, jobs, ids, loader, determinism across thread counts, save/load round trip |

## Build

    cmake -S game -B build                        # add -DSIM8_BUILD_APP=OFF for core + tests only
    cmake --build build --config Release
    build/sim8_tests world_f77.s8w                # (build/Release/... with Visual Studio)
    build/sim8_headless --world world_f77.s8w --years 1000 --report 250
    build/sim8_batch --world world_f77.s8w --seeds 16 --years 6000 --csv batch.csv

The app fetches GLFW 3.4 and Dear ImGui (docking branch) from GitHub at configure time.
On Windows, GitHub Actions builds everything and publishes `sim8-windows.zip` to the
[`game-latest` release](https://github.com/djeyprott/sim8/releases/tag/game-latest).

## Determinism rules

- Randomness only from `Rng(seed, system id, entity, tick or year)`; never a shared generator.
- Parallel work only through `parallel_for` with a fixed chunk size, writing per-element
  results or per-chunk `Intents` applied serially in chunk order.
- Floating-point contraction is off (`-ffp-contract=off`, `/fp:precise`).

Same binary + same seed = same history on any thread count (tested on 1, 3 and 8 threads).
Different compilers or platforms may differ in the last bits of `exp`/`log`, so saves and
hashes are only guaranteed to match within one build.
