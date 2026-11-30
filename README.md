# sim8: human history simulator

An observer game that simulates human history from 10,000 BCE to about 1800 CE.
**Earth is the board and humanity is the dice:** real geography, climate and wild
resources; procedural peoples, languages, religions, states and historical figures.

- **Design:** [docs/design.md](docs/design.md): every system, decision and the build plan.
- **Baking tools:** [bake/](bake/): Python tools that turn real-world data into the
  game's binary world file (`.s8w`).
- **Game:** C++ with Dear ImGui (not started; Phase 0 of the build plan).

## Baking a world

Requires Python 3.10+.

    cd bake
    pip install -r requirements.txt
    python fetch_data.py            # ETOPO 2022 at 4 arc-min (~58 MB); --fallback for a 2.7 MB 10 arc-min grid
    python make_grid.py --frequency 77 --land-raster data/etopo2022_4arcmin.nc --out grid_f77.s8w --preview grid_f77.png
    python bake_elevation.py grid_f77.s8w data/etopo2022_4arcmin.nc world_f77.s8w
    python test_grid.py world_f77.s8w
    python test_elevation.py world_f77.s8w
    python preview_world.py world_f77.s8w world_f77_elevation.png

| Script | What it does |
|---|---|
| `worldfile.py` | Reader/writer for the `.s8w` world file format (v1.0) |
| `make_grid.py` | Geodesic hex grid (10f²+2 cells) with the 12 pentagons placed in deep ocean |
| `bake_elevation.py` | Per-cell elevation quantiles, mean and ruggedness; `land_fraction()` at any sea level |
| `test_grid.py`, `test_elevation.py` | Topology, geometry and elevation checks |
| `preview_world.py` | Elevation map and glacial-coastline preview |
| `fetch_data.py` | Downloads source data into `bake/data/` |

Output is deterministic for a given frequency, seed, rotation count and raster.

![Elevation and glacial coastline](docs/images/world_f77_elevation.png)

## Status

- Grid at ~100 km cells: 59,292 cells, areas within ~14%, all 12 pentagons in deep ocean, fully ocean even at glacial sea level.
- Elevation from ETOPO 2022 at 4 arc-minutes (~180 samples per cell): land area 148.4 M km² today,
  +21.4 M km² at the glacial low stand (−120 m).
- Next: rivers (downstream cells and catchments from elevation).
