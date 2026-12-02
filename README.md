# sim8: human history simulator

An observer game that simulates human history from 10,000 BCE to about 1800 CE.
**Earth is the board and humanity is the dice:** real geography, climate and wild
resources; procedural peoples, languages, religions, states and historical figures.

- **Design:** [docs/design.md](docs/design.md): every system, decision and the build plan.
- **Baking tools:** [bake/](bake/): Python tools that turn real-world data into the
  game's binary world file (`.s8w`).
- **Game:** [game/](game/): C++ with Dear ImGui. Phases 0 to 8 are done: engine, map viewer,
  random climate, foragers, farming, cultures and languages, the chronicle, raids, rulers and the first states,
  courts and organizations, and technology. Windows builds are in the
  [`game-latest` release](https://github.com/djeyprott/sim8/releases/tag/game-latest).

## Baking a world

**Easiest (Windows):** download `sim8-bake.exe` from the
[latest release](https://github.com/djeyprott/sim8/releases/tag/latest) and run it. It downloads the
source data, bakes `sim8_world/world_f77.s8w`, runs all checks and writes previews. The release also has
a ready-baked world and the source data. It is rebuilt automatically on every change to `bake/`.

**From source:** Python 3.10+. `python bake/sim8_bake.py` does everything in one go; the steps
individually:

    cd bake
    pip install -r requirements.txt
    python fetch_data.py            # ETOPO 2022 at 4 arc-min (~58 MB); --fallback for a 2.7 MB 10 arc-min grid
    python make_grid.py --frequency 77 --land-raster data/etopo2022_4arcmin.nc --out grid_f77.s8w --preview grid_f77.png
    python bake_elevation.py grid_f77.s8w data/etopo2022_4arcmin.nc world_f77.s8w
    python bake_rivers.py world_f77.s8w data/etopo2022_4arcmin.nc world_f77.s8w --burn data/ne_10m_rivers_lake_centerlines.geojson
    python bake_climate.py world_f77.s8w data world_f77.s8w
    python bake_ice.py bake world_f77.s8w data/ice6g_c_derived.npz world_f77.s8w
    python bake_features.py world_f77.s8w data/PB2002_steps.json world_f77.s8w --orogens data/PB2002_orogens.json
    python bake_regions.py world_f77.s8w world_f77.s8w
    python test_grid.py world_f77.s8w
    python test_elevation.py world_f77.s8w
    python test_rivers.py world_f77.s8w
    python test_climate.py world_f77.s8w
    python test_ice.py world_f77.s8w
    python test_features.py world_f77.s8w
    python test_regions.py world_f77.s8w
    python preview_world.py world_f77.s8w world_f77_elevation.png
    python preview_rivers.py world_f77.s8w world_f77_rivers.png
    python preview_climate.py world_f77.s8w world_f77_climate.png
    python preview_ice.py world_f77.s8w world_f77_ice.png
    python preview_features.py world_f77.s8w world_f77_features.png
    python preview_regions.py world_f77.s8w world_f77_regions.png

| Script | What it does |
|---|---|
| `worldfile.py` | Reader/writer for the `.s8w` world file format (v1.0) |
| `make_grid.py` | Geodesic hex grid (10f²+2 cells) with the 12 pentagons placed in deep ocean |
| `bake_elevation.py` | Per-cell elevation quantiles, mean and ruggedness; `land_fraction()` at any sea level |
| `bake_rivers.py` | Drainage from elevation (stream burning, depression filling, 21 inland sinks): downstream cell, catchment, stream order |
| `bake_climate.py` | Five climate snapshots (Younger Dryas to present) from PaleoClim/CHELSA; runoff and discharge model |
| `bake_ice.py` | Ice sheets and sea level every 500 years from ICE-6G_C (sea level calibrated on coastlines) |
| `bake_features.py`, `curated.py` | Soils (derived from climate and terrain), fault/volcano/river-shift/inland flags, 109 resource deposits, 45 wild ancestors of domesticates |
| `bake_regions.py` | Edge flags (rivers, navigable rivers, 17 passes, 18 straits) and 836 regions / 103 macro-regions grown along watersheds |
| `test_*.py` (7 files) | Checks, including 22 major rivers' catchment areas and discharge |
| `preview_*.py` (6 files) | Previews |
| `sim8_bake.py` | One command for the whole pipeline (this is what the exe runs) |
| `fetch_data.py` | Downloads ETOPO 2022 (4 arc-min), Natural Earth river lines, PB2002 plate boundaries, PaleoClim climate and ICE-6G_C ice sheets into `bake/data/` |

Output is deterministic for a given frequency, seed, rotation count and raster.

![Elevation and glacial coastline](docs/images/world_f77_elevation.png)

![River network](docs/images/world_f77_rivers.png)

![Climate](docs/images/world_f77_climate.png)

![Ice sheets and sea level](docs/images/world_f77_ice.png)

![Soils, species, hazards and deposits](docs/images/world_f77_features.png)

![Regions, navigable rivers, passes and straits](docs/images/world_f77_regions.png)

## Status

- Grid at ~100 km cells: 59,292 cells, areas within ~14%, all 12 pentagons in deep ocean, fully ocean even at glacial sea level.
- Elevation from ETOPO 2022 at 4 arc-minutes (~180 samples per cell): land area 148.4 M km² today,
  +21.4 M km² at the glacial low stand (−120 m).
- Rivers: 20 of 22 major basins within 0.65–1.5× of published catchment areas (Amazon 0.98, Congo 1.02,
  Nile 1.19, Mississippi 0.91, Danube 0.98); glacial-era rivers such as the Channel River appear on their own.
- Climate: 5 snapshots (Younger Dryas, Early/Mid/Late Holocene, present). Younger Dryas land 3.3 °C colder
  than today; global runoff 40,300 km³/yr (observed ~40,000); 20 of 22 major rivers' discharge within 2× of
  observed (Nile too high: no evaporation losses yet).
- Ice and sea level every 500 years from ICE-6G_C: sea level −55 m at the game's start, today's level by
  about 5500 BCE; the Laurentide and Scandinavian ice sheets retreat on schedule; Doggerland drowns.
- Soils, fault zones, volcanoes, river-shift plains, inland depressions, 109 resource deposits and 45 wild
  ancestors of domesticated plants and animals (wheat in the Fertile Crescent, teosinte in the Balsas valley…).
- Edge flags (rivers, navigable rivers, passes, straits) and 836 regions in 103 macro-regions.
  **Every planned world-file section is now baked.**
- Game Phase 0: deterministic engine core (same hash on 1, 3 and 8 threads), world loader, saves,
  regional climate drift, and the windowed app. 1,000 simulated years of climate take ~1 s.
- Game Phase 3: forager population (4.4 M people in 10,000 BCE, ~6.5 M by 4000 BCE), drift and folk
  migrations, daughter cultures, empty remote islands, megadroughts, volcanic winters and linked
  oscillations, an event log with causes, and `sim8_batch` checking many seeds against the targets.

  ![Population in 9500 BCE](docs/images/app_phase3_population.png)

- Random climate: the climate no longer replays Earth's history. Two global dials (ice age to warm,
  monsoon strength) wander with momentum and abrupt flips, using the real periods from the Last
  Glacial Maximum to today as a palette; ice sheets regrow in cold eras and sea level follows. A
  setting at game start chooses how Earth-like it is (0 = free, 1 = Earth's broad course).

  ![A free-climate game in 4850 BCE: ice has regrown over Alaska and western Canada, sea level -75 m](docs/images/app_climate_ice_returns.png)

- Game Phase 4: farming. Cultures domesticate the wild species around them (real placement), farming
  spreads by farmers moving and neighbours learning, herders take the dry grasslands, and villages
  grow into settlements. In a typical run there are 8-9 independent farming hearths, farming reaches
  half of Europe around 4000 BCE, and the world holds 30-40 million people by 1000 BCE.

  ![Ways of life in 4183 BCE (Earth-like setting): farmers in yellow, herders orange, foragers brown, fishers blue; dots are settlements](docs/images/app_phase4_ways_of_life.png)

- Game Phase 5: culture, language and folk religion. Cultures drift and split into family trees;
  languages descend from 71 proto-languages through regular sound changes, so sisters stay related;
  cultures, languages, settlements and gods have names with meanings ("Sufekhido", "holy field").

  ![Language families in 3490 BCE; the inspector shows a culture's ways, language, words and god](docs/images/app_phase5_language_families.png)

- Game Phase 2: the chronicle. Events keep all their causes with weights (a migration can be "two eruptions
  and a famine"), consequences and timelines are indexed, and statistics are kept every decade and per entity
  every century. The Chronicle window is a legends browser: searchable lists, pages for cultures, settlements,
  languages, families and religions, event pages with causes, consequences and a "Why?" tree, all linked.

  ![The Chronicle: a settlement's founding, traced back through its people's first farming to the first rice](docs/images/app_phase2_chronicle.png)

- Game Phase 6: raids and feuds between peoples; chiefdoms, kingdoms and states that form where farmers are
  hemmed in, hold land by distance from the capital, take tribute, rise, break apart and fall; rulers with
  families, succession laws, crises, coups and epithets; ruling houses, warbands and priesthoods. The first
  state comes around 3850 BCE in the typical run, always in a hemmed-in place, and different regions lead in
  different seeds.

  ![Polities in 2000 BCE: along the Nile, Mesopotamia, the Indus, the Ganges, China, the Sahel and the Niger](docs/images/app_phase6_polities.png)

- Game Phase 7: courts and organizations. People like and resent each other for reasons the chronicle can
  show, and carry thwarted ambition and fear. Warbands, priesthoods, noble houses, sects and governors'
  households have leaders, officers, power, loyalty and grievances; they back claimants in succession wars,
  plot coups, split, get banned, and outlive the dynasties they serve. Rulers build monuments, reform, raise
  taxes, execute and dismiss; too many elites for too few offices strains the treasury. Prophets and other
  exceptional figures turn up about six times a century.

  ![A chief's page: a warband leader who lost a civil war for a kingdom's throne and broke away with a chiefdom of his own](docs/images/app_phase7_figure.png)

- Game Phase 8: technology. 43 crafts and kinds of learning, from pottery and the plough to writing, iron and
  printing, kept in a data file. Whole peoples carry common knowledge, and priests and scribes carry learning,
  so a realm whose scribes are scattered loses writing while its farmers keep farming. Peoples invent things
  when need presses and pick them up from neighbours. Metals need ore within reach. Island peoples too few to
  keep a craft alive lose it. Writing is invented in a few places, often after word of it from elsewhere, and
  scripts are adapted from people to people. Inventors get names once their people can write. In the typical
  run copper comes around 4600 BCE, bronze 4000, writing 2800 and iron 2300.

  ![Metals in use in 1500 BCE; lighter where a realm writes. The inspector lists what the people of one place know](docs/images/app_phase8_technology.png)

  ![The page for writing: its first invention, the realms that worked it out after word of it, and the scripts that followed](docs/images/app_phase8_writing.png)

- Next: Phase 9, conflict.
