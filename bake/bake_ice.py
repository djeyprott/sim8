"""Bake ice sheets and the sea-level curve into a world file: ICYR, ICEF, SLYR, SLVL.

Source: ICE-6G_C (VM5a) as prepared for PMIP4 on a 10 arc-minute grid, one file
per 500 years (Peltier, Argus & Drummond 2015, JGR Solid Earth 120:450-487;
Argus et al. 2014, GJI 198:537-563). Each file has Topo (surface altitude
relative to the sea level of that time), sftlf (land mask) and sftgif (ice mask).

Two stages, so the large source files never need to leave the machine that
downloaded them:

1. extract: the raw files -> one compact file (ice6g_c_derived.npz) with, per
   age, the grounded-ice mask (bit-packed) and the global sea level. Sea level
   is the median change of seafloor depth over deep, ice-free, far-field ocean,
   which removes most of the local glacial rebound signal.
2. bake: compact file -> per-cell sections.

    ICYR  i32           ice/sea-level sample years (negative = BCE), oldest first
    ICEF  u8  [KI][N]   grounded-ice fraction of each cell, 0-255
    SLYR  i32           same years as ICYR
    SLVL  f32           global sea level relative to present, m

Usage:
    python bake_ice.py extract data/ice6g data/ice6g_c_derived.npz
    python bake_ice.py bake world_f77.s8w data/ice6g_c_derived.npz world_f77.s8w
"""

from __future__ import annotations

import argparse
import pathlib
import sys
import time

import numpy as np
from scipy.spatial import cKDTree

from make_grid import lonlat_to_xyz
from worldfile import Section, read_world, update_world

AGES_KA = [x / 2 for x in range(26, -1, -1)]   # 13.0, 12.5, ... 0.0 ka BP
BP_ZERO = 1950


def ice_file(age):
    a = f"{age:g}"
    return f"I6_C.VM5a_10min.{a}.nc"


def year_of(age_ka):
    return int(round(BP_ZERO - age_ka * 1000))


def _read(path):
    from netCDF4 import Dataset
    with Dataset(path) as ds:
        v = ds.variables
        lat = np.asarray(v["lat"][:] if "lat" in v else v["latitude"][:], dtype=np.float64)
        lon = np.asarray(v["lon"][:] if "lon" in v else v["longitude"][:], dtype=np.float64)
        topo = np.ma.filled(v["Topo"][:].astype(np.float32), np.nan).squeeze()
        land = np.ma.filled(v["sftlf"][:].astype(np.float32), 0).squeeze() > 50
        ice = np.ma.filled(v["sftgif"][:].astype(np.float32), 0).squeeze() > 50
    return lat, lon, topo, land, ice


def extract(raw_dir, out_path):
    raw_dir = pathlib.Path(raw_dir)
    lat, lon, topo0, land0, ice0 = _read(raw_dir / ice_file(0.0))
    LAT = np.broadcast_to(lat[:, None], topo0.shape)
    far_field = (topo0 < -1000) & ~ice0 & ~land0 & (np.abs(LAT) < 50)
    ages, levels, masks = [], [], []
    for age in AGES_KA:
        path = raw_dir / ice_file(age)
        if not path.exists():
            print(f"  missing {path.name}; skipped")
            continue
        _, _, topo, land, ice = _read(path)
        ok = far_field & np.isfinite(topo)
        level = -float(np.median(topo[ok] - topo0[ok]))
        grounded = ice & land
        ages.append(age)
        levels.append(level)
        masks.append(np.packbits(grounded.ravel()))
        print(f"  {age:5.1f} ka: sea level {level:7.1f} m, grounded ice {grounded.mean() * 100:5.2f}% of pixels")
    np.savez_compressed(out_path, ages_ka=np.array(ages), sea_level=np.array(levels),
                        lat=lat, lon=lon, shape=np.array(topo0.shape), ice=np.stack(masks))
    return out_path


def bake(world_in, derived, world_out):
    t0 = time.time()
    _, s = read_world(world_in)
    d = np.load(derived)
    ages, levels = d["ages_ka"], d["sea_level"]
    lat, lon = d["lat"], d["lon"]
    shape = tuple(d["shape"])
    lon = np.where(lon > 180, lon - 360, lon)
    LON, LAT = np.meshgrid(lon, lat)
    w = np.cos(np.radians(LAT.ravel()))
    pos = s["CPOS"].astype(np.float64)
    n = len(pos)
    _, cell = cKDTree(pos).query(lonlat_to_xyz(LON.ravel(), LAT.ravel()), workers=-1)
    wsum = np.bincount(cell, weights=w, minlength=n)
    # cells too small to catch a pixel would be NaN; the 10' grid is finer than any cell
    icef = np.empty((len(ages), n))
    for k in range(len(ages)):
        m = np.unpackbits(d["ice"][k], count=shape[0] * shape[1]).astype(bool)
        icef[k] = np.bincount(cell, weights=w * m, minlength=n) / np.maximum(wsum, 1e-12)
    years = np.array([year_of(a) for a in ages], dtype=np.int32)
    order = np.argsort(years)
    years, levels, icef = years[order], levels[order], icef[order]
    update_world(world_in, world_out, [
        Section("ICYR", years),
        Section("ICEF", np.clip(np.round(icef * 255), 0, 255).astype(np.uint8).ravel()),
        Section("SLYR", years.copy()),
        Section("SLVL", levels.astype(np.float32)),
    ], {
        "ice_and_sea_level": {
            "source": "ICE-6G_C (VM5a), PMIP4 10 arc-minute version; Peltier, Argus & Drummond 2015; "
                      "Argus et al. 2014",
            "years": years.tolist(),
            "sea_level_m": [round(float(x), 2) for x in levels],
            "ice": "grounded ice (ice mask and land mask) area fraction per cell, [KI][N]",
            "sea_level_method": "median change of seafloor depth over deep (<-1000 m), ice-free ocean within 50 deg "
                                "of the equator, relative to the present",
        }
    })
    print(f"  {len(years)} ice/sea-level samples, {years[0]} .. {years[-1]}; "
          f"sea level {levels[0]:.1f} m .. {levels[-1]:.1f} m")
    print(f"wrote {world_out} ({time.time() - t0:.1f}s)")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)
    e = sub.add_parser("extract")
    e.add_argument("raw_dir")
    e.add_argument("out")
    b = sub.add_parser("bake")
    b.add_argument("world_in")
    b.add_argument("derived")
    b.add_argument("world_out")
    a = ap.parse_args()
    if a.cmd == "extract":
        extract(a.raw_dir, a.out)
    else:
        bake(a.world_in, a.derived, a.world_out)


if __name__ == "__main__":
    sys.exit(main())
