"""sim8 world baker: one command from source data to a checked world file.

Runs every step in order, in a working folder (default: ./sim8_world):

    1. download source data (skipped for files already present)
    2. geodesic grid with pentagons placed in deep ocean
    3. per-cell elevation
    4. rivers
    5. climate snapshots
    6. ice sheets and sea level (skipped, with a note in data/fetch_log.txt, if ICE-6G_C was unavailable)
    7. soils, fault zones and other cell flags, resource deposits, wild species
    8. edge flags (rivers, navigable rivers, passes, straits) and regions
    9. checks (grid, elevation, rivers, climate and discharge, ice, features, regions)
   10. preview images

Usage:
    sim8_bake [--out DIR] [--frequency 77] [--fallback] [--skip-download]

The result is DIR/world_f<frequency>.s8w plus PNG previews and a log.
"""

from __future__ import annotations

import argparse
import contextlib
import json
import pathlib
import sys
import time


@contextlib.contextmanager
def argv(*args):
    old = sys.argv
    sys.argv = [old[0], *map(str, args)]
    try:
        yield
    finally:
        sys.argv = old


def step(name):
    print(f"\n=== {name} ===", flush=True)


ICE_SECTIONS = ("ICYR", "ICEF", "SLYR", "SLVL")


def carry_over_ice(world, previous):
    """ICE-6G_C could not be downloaded: take the ice and sea-level sections from the world of the last
    successful build, which was baked from it. Only if that world has them and this world's grid, elevation and
    cell areas (all the ice bake reads) are the same. Returns True if the sections were carried over."""
    import numpy as np
    import worldfile
    if not pathlib.Path(previous).exists():
        return False
    _, old = worldfile.read_world(previous)
    _, cur = worldfile.read_world(world)
    if not all(k in old for k in ICE_SECTIONS):
        print("the previous world has no ice sections to carry over")
        return False
    for key in ("CPOS", "ELEV", "AREA"):
        if key in cur and (key not in old or not np.array_equal(old[key], cur[key])):
            print(f"the previous world's {key} differs from this one; not carrying its ice over")
            return False
    meta = json.loads(old.get("META", b"{}"))
    ice_meta = dict(meta.get("ice_and_sea_level", {}))
    ice_meta["carried_over"] = "ICE-6G_C was unavailable; these sections are the previous build's, whose grid, " \
                               "elevation and cell areas match this world's"
    worldfile.update_world(world, world, [worldfile.Section(k, old[k]) for k in ICE_SECTIONS],
                           {"ice_and_sea_level": ice_meta})
    print("ICE-6G_C unavailable; ice sheets and sea level carried over from the previous world "
          "(grid, elevation and cell areas match)")
    return True


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", default="sim8_world", help="working folder for data and results")
    ap.add_argument("--frequency", type=int, default=77, help="grid frequency (77 ~ 100 km cells)")
    ap.add_argument("--fallback", action="store_true", help="use the small 10 arc-minute elevation grid")
    ap.add_argument("--skip-download", action="store_true", help="use files already in OUT/data")
    args = ap.parse_args()

    import bake_climate
    import bake_elevation
    import bake_features
    import bake_ice
    import bake_regions
    import bake_rivers
    import fetch_data
    import make_grid
    import preview_climate
    import preview_features
    import preview_ice
    import preview_regions
    import preview_rivers
    import preview_world
    import test_climate
    import test_elevation
    import test_features
    import test_grid
    import test_ice
    import test_regions
    import test_rivers
    import worldfile

    t0 = time.time()
    out = pathlib.Path(args.out).resolve()
    data = out / "data"
    out.mkdir(parents=True, exist_ok=True)
    f = args.frequency
    grid = out / f"grid_f{f}.s8w"
    world = out / f"world_f{f}.s8w"
    raster = data / ("earth-topography-10arcmin.nc" if args.fallback else "etopo2022_4arcmin.nc")
    rivers = data / "ne_10m_rivers_lake_centerlines.geojson"
    print(f"sim8 world baker -> {out}")

    if not args.skip_download:
        step("1/10 download source data")
        fetch_data.fetch(data, fallback=args.fallback)

    step("2/10 grid")
    with argv("--frequency", f, "--land-raster", raster, "--out", grid, "--preview", out / f"grid_f{f}.png"):
        make_grid.main()

    step("3/10 elevation")
    with argv(grid, raster, world):
        bake_elevation.main()

    step("4/10 rivers")
    with argv(world, raster, world, "--burn", rivers):
        bake_rivers.main()

    step("5/10 climate")
    with argv(world, data, world):
        bake_climate.main()

    step("6/10 ice sheets and sea level")
    derived = data / fetch_data.ICE_DERIVED
    if derived.exists():
        bake_ice.bake(world, derived, world)
    elif not carry_over_ice(world, data / fetch_data.PREVIOUS_WORLD):
        print("ICE-6G_C data not available; world baked without ice sheets and sea-level curve")
    has_ice = "ICEF" in worldfile.read_world(world)[1]

    step("7/10 soils, flags, deposits, wild species")
    bake_features.bake(world, data / "PB2002_steps.json", world, data / "PB2002_orogens.json")

    step("8/10 edge flags and regions")
    bake_regions.bake(world, world)

    step("9/10 checks")
    results = {
        "grid": test_grid.main(str(world)),
        "elevation": test_elevation.main(str(world)),
        "rivers": test_rivers.main(str(world)),
        "climate": test_climate.main(str(world)),
        "features": test_features.main(str(world)),
        "regions": test_regions.main(str(world)),
    }
    if has_ice:
        results["ice"] = test_ice.main(str(world))

    step("10/10 previews")
    preview_world.main(str(world), str(out / f"world_f{f}_elevation.png"))
    with argv(world, out / f"world_f{f}_rivers.png"):
        preview_rivers.main()
    preview_climate.main(str(world), str(out / f"world_f{f}_climate.png"))
    preview_features.main(str(world), str(out / f"world_f{f}_features.png"))
    preview_regions.main(str(world), str(out / f"world_f{f}_regions.png"))
    if has_ice:
        preview_ice.main(str(world), str(out / f"world_f{f}_ice.png"))

    failed = [k for k, ok in results.items() if not ok]
    print(f"\nDone in {time.time() - t0:.0f}s: {world}")
    if failed:
        print(f"CHECKS FAILED: {', '.join(failed)}")
        return 1
    print("All checks passed.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
