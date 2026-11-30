"""Bake ice sheets and the sea-level curve into a world file: ICYR, ICEF, SLYR, SLVL.

Source: ICE-6G_C (VM5a) as prepared for PMIP4 on a 10 arc-minute grid, one file
per 500 years from 26 ka (the Last Glacial Maximum) to today (Peltier, Argus & Drummond 2015, JGR Solid Earth 120:450-487;
Argus et al. 2014, GJI 198:537-563). Each file has Topo (surface altitude
relative to the sea level of that time), sftlf (land mask) and sftgif (ice mask).

Two stages, so the large source files never need to leave the machine that
downloaded them:

1. extract: the raw files -> one compact file (ice6g_c_derived.npz) with, per
   age, the grounded-ice and land masks (bit-packed) and a far-field sea-level
   estimate (median change of seafloor depth over deep, ice-free ocean).
2. bake: compact file -> per-cell sections. The far-field estimate runs ~20%
   shallow (the seafloor itself sinks under the added water), so the stored sea
   level is instead calibrated on coastlines: for each age, the single sea level
   at which this world's ice-free land area changes from today's by the same
   amount as ICE-6G_C's ice-free land area. That keeps the game's coastlines
   consistent with ICE-6G_C's.

    ICYR  i32           ice/sea-level sample years (negative = BCE), oldest first
                        (the game also uses these as "what the ice looks like at sea level X",
                        so ice sheets can regrow in a cold era)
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

AGES_KA = [x / 2 for x in range(52, -1, -1)]   # 26.0, 25.5, ... 0.0 ka BP: from full ice age to today
REQUIRED_KA = 13.0                              # older files are welcome but optional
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
    ages, levels, masks, lands = [], [], [], []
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
        lands.append(np.packbits(land.ravel()))
        print(f"  {age:5.1f} ka: sea level {level:7.1f} m, grounded ice {grounded.mean() * 100:5.2f}% of pixels")
    np.savez_compressed(out_path, ages_ka=np.array(ages), sea_level=np.array(levels),
                        lat=lat, lon=lon, shape=np.array(topo0.shape), ice=np.stack(masks),
                        land=np.stack(lands))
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
    far_field = levels.copy()
    if "land" in d.files:
        levels = calibrate_sea_level(d, shape, LAT, s, icef, ages)
    years = np.array([year_of(a) for a in ages], dtype=np.int32)
    order = np.argsort(years)
    years, levels, icef, far_field = years[order], levels[order], icef[order], far_field[order]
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
            "sea_level_method": "calibrated so this world's ice-free land area changes from today's by the same "
                                "amount as ICE-6G_C's ice-free land area" if "land" in d.files else
                                "far-field seafloor estimate (no land masks in the derived file)",
            "far_field_estimate_m": [round(float(x), 2) for x in far_field],
        }
    })
    print(f"  {len(years)} ice/sea-level samples, {years[0]} .. {years[-1]}; "
          f"sea level {levels[0]:.1f} m .. {levels[-1]:.1f} m")
    print(f"wrote {world_out} ({time.time() - t0:.1f}s)")


def calibrate_sea_level(d, shape, LAT, s, icef, ages):
    """For each age, the sea level at which this world's ice-free land area differs from
    today's by as much as ICE-6G_C's does."""
    from bake_elevation import land_fraction
    lat = d["lat"]
    dlat = abs(lat[1] - lat[0])
    dlon = abs(d["lon"][1] - d["lon"][0])
    px_area = (dlat * 111.32) * (dlon * 111.32 * np.cos(np.radians(LAT))).ravel()
    hyps = s["HYPS"].astype(np.float64)
    area = s["AREA"].astype(np.float64)
    npx = shape[0] * shape[1]

    def ice6g_free_land(k):
        land = np.unpackbits(d["land"][k], count=npx).astype(bool)
        ice = np.unpackbits(d["ice"][k], count=npx).astype(bool)
        return px_area[land & ~ice].sum()

    present = int(np.argmin(ages))
    ref6 = ice6g_free_land(present)
    ours0 = (area * land_fraction(hyps, 0.0) * (1 - icef[present])).sum()
    out = np.empty(len(ages))
    for k in range(len(ages)):
        target = ours0 + (ice6g_free_land(k) - ref6)
        lo, hi = -160.0, 30.0                      # land area falls as sea level rises
        for _ in range(40):
            mid = 0.5 * (lo + hi)
            if (area * land_fraction(hyps, mid) * (1 - icef[k])).sum() > target:
                lo = mid
            else:
                hi = mid
        out[k] = 0.5 * (lo + hi)
    return out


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
