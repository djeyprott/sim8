# sim8 game (C++)

Phase 0 of the build plan: the engine skeleton, the world-file loader, the first
runtime system and a windowed shell.

| Path | What it is |
|---|---|
| `src/core/rng.h` | Counter-based random streams keyed by (seed, system, entity, tick) |
| `src/core/jobs.*` | Fixed-chunk `parallel_for` and per-chunk `Intents` (two-phase updates) |
| `src/core/scheduler.h` | Systems on their own periods in monthly ticks, with timings |
| `src/core/ids.h` | Generational entity ids |
| `src/core/hash.h`, `binio.h` | State hashing, CRC32, the sectioned save format |
| `src/world/world.*` | Loads `.s8w`: checksums, all sections, land fraction, sea level, ice and climate interpolation |
| `src/sim/simulation.*` | State, monthly tick, saves, and the climate system (baked snapshots + seeded regional drift) |
| `src/app/*` | `sim8`: GLFW + OpenGL + Dear ImGui docking app with map modes, inspector, time controls, profiler |
| `src/tools/headless.cpp` | `sim8_headless`: runs without a window, prints timings and the state hash |
| `tests/test_main.cpp` | `sim8_tests`: RNG, jobs, ids, loader, determinism across thread counts, save/load round trip |

## Build

    cmake -S game -B build                        # add -DSIM8_BUILD_APP=OFF for core + tests only
    cmake --build build --config Release
    build/sim8_tests world_f77.s8w                # (build/Release/... with Visual Studio)
    build/sim8_headless --world world_f77.s8w --years 1000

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
