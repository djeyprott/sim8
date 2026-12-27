"""Bake climate snapshots into a world file: CYRS, TMEA, TAMP, PANN, PSEA.

Source: PaleoClim (Brown et al. 2018, CC BY 4.0) bioclimatic variables at 10
arc-minutes for six periods of the last 17,000 years, plus the Last Glacial
Maximum and present day from CHELSA (Karger et al. 2017). Each period is stored
as one snapshot dated at its midpoint. The game uses them two ways: replayed in
order ("Earth as it was"), or as a palette of climate states that its own random
global climate moves between, from full ice age to warm interglacial.

    snapshot                    period (ka BP)     stored year
    Last Glacial Maximum (LGM)  ca. 21             -19050
    Heinrich Stadial 1 (HS1)    17.0 - 14.7        -13900
    Bolling-Allerod (BA)        14.7 - 12.9        -11850
    Younger Dryas (YDS)         12.9 - 11.7        -10350
    Early Holocene (EH)   11.7 - 8.326        -8063
    Mid Holocene (MH)     8.326 - 4.2         -4313
    Late Holocene (LH)    4.2 - 0.3            -300
    Present (CHELSA)      1979 - 2013 CE       1996
    (BP = before 1950; negative years = BCE)

Per cell (area-weighted over the land pixels it contains):

    TMEA  i16  mean annual temperature, 0.01 C                (bio_1)
    TAMP  i16  seasonal temperature amplitude, 0.01 C         ((bio_10 - bio_11) / 2)
    PANN  u16  annual precipitation, mm                        (bio_12)
    PSEA  u8   precipitation seasonality, coefficient of variation in %, capped at 255 (bio_15)
    FSUM  u8   one layer, not per snapshot: the share of a cell's river water that comes from rain in
               the warm half of the year, 0-255, from the Late Holocene snapshot (see summer_flood)

All four are laid out [K][N]: snapshot-major. Cells with no land pixels in a
period (open ocean, and shelves the source treats as sea) are filled from the
nearest cells that have data, with temperatures corrected for elevation at
6.5 C/km.

Also here: reference implementations of runoff and discharge (runoff_mm,
discharge_m3s) that the game can mirror.

Usage:
    python bake_climate.py world_f77.s8w data world_f77.s8w
"""

from __future__ import annotations

import argparse
import io
import pathlib
import time
import zipfile

import numpy as np
from scipy.spatial import cKDTree

from make_grid import lonlat_to_xyz
from worldfile import Section, read_world, update_world

SNAPSHOTS = [   # (label, file, year)
    ("Last Glacial Maximum (CHELSA)", "chelsa_LGM_v1_2B_r10m.zip", -19050),
    ("Heinrich Stadial 1", "HS1_v1_10m.zip", -13900),
    ("Bolling-Allerod", "BA_v1_10m.zip", -11850),
    ("Younger Dryas", "YDS_v1_10m.zip", -10350),
    ("Early Holocene", "EH_v1_10m.zip", -8063),
    ("Mid Holocene", "MH_v1_10m.zip", -4313),
    ("Late Holocene", "LH_v1_10m.zip", -300),
    ("Present (CHELSA 1979-2013)", "CHELSA_cur_V1_2B_r10m.zip", 1996),
]
LAPSE_RATE = 6.5 / 1000.0      # C per m
FILL_NEIGHBOURS = 8
SECONDS_PER_YEAR = 365.25 * 86400


def read_bio(zip_path, var):
    """One bioclimatic layer -> (lat 1-D, lon 1-D, values 2-D float with NaN for no data)."""
    from PIL import Image, TiffImagePlugin  # noqa: F401  (explicit so exe builds bundle the TIFF reader)
    Image.MAX_IMAGE_PIXELS = None
    with zipfile.ZipFile(zip_path) as z:
        name = next(n for n in z.namelist() if n.split("/")[-1] == f"{var}.tif")
        im = Image.open(io.BytesIO(z.read(name)))
        a = np.array(im).astype(np.float64)
        nodata = im.tag_v2.get(42113)
        tfw = [float(x) for x in z.read(name[:-4] + ".tfw").decode().split()]
    if nodata is not None:
        a[a == float(nodata)] = np.nan
    dx, dy, x0, y0 = tfw[0], tfw[3], tfw[4], tfw[5]     # world file: centre of the upper-left pixel
    lon = x0 + dx * np.arange(a.shape[1])
    lat = y0 + dy * np.arange(a.shape[0])
    return lat, lon, a


def cell_means(cell_pos, layers, lat, lon, valid):
    """Area-weighted mean of each layer per cell over valid pixels; NaN where a cell has none."""
    n = len(cell_pos)
    LON, LAT = np.meshgrid(lon, lat)
    m = valid.ravel()
    xyz = lonlat_to_xyz(LON.ravel()[m], LAT.ravel()[m])
    _, cell = cKDTree(cell_pos).query(xyz, workers=-1)
    w = np.cos(np.radians(LAT.ravel()[m]))
    wsum = np.bincount(cell, weights=w, minlength=n)
    out = []
    for a in layers:
        s = np.bincount(cell, weights=w * a.ravel()[m], minlength=n)
        with np.errstate(invalid="ignore", divide="ignore"):
            out.append(np.where(wsum > 0, s / wsum, np.nan))
    return out, wsum > 0


def fill_missing(cell_pos, elev, fields, has, temp_fields=()):
    """Inverse-distance fill from the nearest cells with data; temperatures lapse-rate corrected."""
    src = np.where(has)[0]
    dst = np.where(~has)[0]
    if len(dst) == 0:
        return fields
    d, j = cKDTree(cell_pos[src]).query(cell_pos[dst], k=FILL_NEIGHBOURS, workers=-1)
    w = 1.0 / np.maximum(d, 1e-6) ** 2
    w /= w.sum(axis=1, keepdims=True)
    z = np.maximum(elev, 0.0)                     # height above (present) sea level
    out = []
    for i, f in enumerate(fields):
        g = f.copy()
        vals = f[src][j]
        if i in temp_fields:
            vals = vals + LAPSE_RATE * (z[src][j] - z[dst][:, None])
        g[dst] = (w * vals).sum(axis=1)
        out.append(g)
    return out


PREVIOUS_WORLD = "previous_world_f77.s8w"     # written by fetch_data when a source could not be downloaded
# A rebuilt snapshot may differ from the previous world's in a few cells without the inputs having changed: a
# different Pillow/SciPy/NumPy (Linux 12.3 against the Windows build's 13.0, say) rounds a handful of half-way
# values the other way or breaks a nearest-neighbour tie the other way in the fill, up to 2 of 59,292
# cells when tested. A changed input or bake moves thousands. A guess between the two: 0.5% of cells.
CARRY_TOLERANCE = 0.005


def carry_over(cell_pos, rows, missing, data_dir):
    """Fill the snapshots whose zip could not be downloaded from the world of the last successful build.

    That world was baked from the same files on the same grid, so its rows are what this bake would make, as
    long as the grid and the inputs have not changed. Checked: the cell positions must match, and every snapshot
    this bake did compute must match the old world's row (same rounding as the saved sections) in all but
    CARRY_TOLERANCE of the cells; otherwise this raises rather than mixing old and new climate."""
    path = pathlib.Path(data_dir) / PREVIOUS_WORLD
    if not path.exists():
        raise RuntimeError(f"no climate data for {', '.join(SNAPSHOTS[s][1] for s in missing)} "
                           f"and no previous world to carry it over from")
    head, p = read_world(path)
    if p["CPOS"].shape != cell_pos.shape or not np.array_equal(p["CPOS"].astype(np.float64), cell_pos):
        raise RuntimeError("the previous world is on a different grid; cannot carry its climate over")
    years = list(p["CYRS"])
    n = len(cell_pos)
    old = {
        "TMEA": p["TMEA"].reshape(len(years), n), "TAMP": p["TAMP"].reshape(len(years), n),
        "PANN": p["PANN"].reshape(len(years), n), "PSEA": p["PSEA"].reshape(len(years), n),
    }
    tmea, tamp, pann, psea = rows
    quant = {"TMEA": lambda x: np.round(x * 100).astype(np.int16), "TAMP": lambda x: np.round(x * 100).astype(np.int16),
             "PANN": lambda x: np.clip(np.round(x), 0, 65535).astype(np.uint16),
             "PSEA": lambda x: np.clip(np.round(x), 0, 255).astype(np.uint8)}
    mine = {"TMEA": tmea, "TAMP": tamp, "PANN": pann, "PSEA": psea}
    checked, worst = 0, 0
    for s, (_, fname, year) in enumerate(SNAPSHOTS):
        if s in missing or year not in years:
            continue
        k = years.index(year)
        for key in old:
            bad = int((quant[key](mine[key][s]) != old[key][k]).sum())
            worst = max(worst, bad)
            if bad > CARRY_TOLERANCE * n:
                raise RuntimeError(f"{fname} bakes differently from the previous world ({key}: {bad:,} of {n:,} "
                                   f"cells differ), so its other snapshots cannot be carried over")
        checked += 1
    if checked == 0:
        raise RuntimeError("no snapshot to check the previous world against")
    for s in missing:
        label, fname, year = SNAPSHOTS[s]
        if year not in years:
            raise RuntimeError(f"the previous world has no {label} snapshot ({year})")
        k = years.index(year)
        tmea[s], tamp[s] = old["TMEA"][k] / 100.0, old["TAMP"][k] / 100.0
        pann[s], psea[s] = old["PANN"][k].astype(np.float64), old["PSEA"][k].astype(np.float64)
        print(f"  {label:28s} year {year:6d}: carried over from the previous world ({fname} unavailable; "
              f"{checked} recomputed snapshots match it, at most {worst:,} cells differing in a field)")
    return checked


def bake(cell_pos, elev, data_dir):
    k, n = len(SNAPSHOTS), len(cell_pos)
    tmea, tamp, pann, psea = (np.empty((k, n)) for _ in range(4))
    info, missing = [], []
    for s, (label, fname, year) in enumerate(SNAPSHOTS):
        path = pathlib.Path(data_dir) / fname
        if not (path.exists() and zipfile.is_zipfile(path)):
            missing.append(s)
            info.append({"label": label, "file": fname, "year": year, "carried_over": True})
            continue
        lat, lon, t1 = read_bio(path, "bio_1")
        _, _, t10 = read_bio(path, "bio_10")
        _, _, t11 = read_bio(path, "bio_11")
        _, _, p12 = read_bio(path, "bio_12")
        _, _, p15 = read_bio(path, "bio_15")
        valid = np.isfinite(t1) & np.isfinite(t10) & np.isfinite(t11) & np.isfinite(p12)
        p15 = np.where(np.isfinite(p15), p15, 0.0)          # seasonality is undefined where it never rains
        (a, b, c, d, e), has = cell_means(cell_pos, [t1 / 10, t10 / 10, t11 / 10, p12, p15], lat, lon, valid)
        amp = (b - c) / 2
        a, amp, d, e = fill_missing(cell_pos, elev, [a, amp, d, e], has, temp_fields=(0,))
        tmea[s], tamp[s], pann[s], psea[s] = a, amp, d, e
        info.append({"label": label, "file": fname, "year": year,
                     "cells_with_data": int(has.sum()), "cells_filled": int((~has).sum())})
        print(f"  {label:28s} year {year:6d}: {has.sum():,} cells from data, {(~has).sum():,} filled")
    if missing:
        carry_over(cell_pos, (tmea, tamp, pann, psea), missing, data_dir)
    return tmea, tamp, pann, psea, info


def summer_flood(cell_pos, elev, data_dir, area, hyps, down, topo):
    """When a river floods: the share of its water that fell as rain in the warm (high-sun) half of the year.

    A river fed by summer rain (the Nile from the Ethiopian monsoon, the Indus, the Ganges) floods in late summer,
    before the cool-season crop is sown, and drains away: basin irrigation, washed of salt each year. A river fed by
    winter rain and spring snowmelt (the Tigris and Euphrates) floods at harvest, so its water must be held in canals
    and led to the fields all year: the water table rises and salt builds up (the game's salinity).

    Per pixel, from the Late Holocene bioclimatic layers: outside the tropics, where the wettest quarter sits between
    the coldest and warmest quarters (bio_8 against bio_11 and bio_10), scaled by how seasonal the rain is ((bio_16 -
    bio_17) / bio_12); inside them (|lat| < 20, blended to 28) the rains follow the sun, so the wet season is the
    summer one (the temperature test fails there: the Ethiopian rains are cooler than the dry months before them).
    Then per cell, weighted by runoff, accumulated down the rivers."""
    label, fname, year = next(x for x in SNAPSHOTS if x[2] == -300)
    path = pathlib.Path(data_dir) / fname
    lat, lon, t1 = read_bio(path, "bio_1")
    L = {v: read_bio(path, v)[2] for v in ("bio_8", "bio_10", "bio_11", "bio_12", "bio_16", "bio_17")}
    valid = np.isfinite(t1) & np.isfinite(L["bio_12"]) & np.isfinite(L["bio_8"]) & np.isfinite(L["bio_10"])
    latg = np.broadcast_to(lat[:, None], t1.shape)
    pos = np.clip((L["bio_8"] - L["bio_11"]) / np.maximum(L["bio_10"] - L["bio_11"], 1e-6), 0, 1)
    contrast = np.clip((L["bio_16"] - L["bio_17"]) / np.maximum(L["bio_12"], 1e-6), 0, 1)
    w = np.clip((np.abs(latg) - 20.0) / 8.0, 0, 1)
    share = w * (0.5 + (pos - 0.5) * contrast) + (1 - w) * (0.5 + 0.5 * contrast)
    amp = (L["bio_10"] - L["bio_11"]) / 20.0
    (sh, tm, ta, pr), has = cell_means(cell_pos, [share, t1 / 10, amp, L["bio_12"]], lat, lon, valid)
    sh, tm, ta, pr = fill_missing(cell_pos, elev, [sh, tm, ta, pr], has, temp_fields=(1,))
    from bake_elevation import land_fraction
    ro = runoff_mm(tm, ta, pr) * area * land_fraction(hyps, 0.0)
    num, den = ro * sh, ro.copy()
    for c in topo:
        d = down[c]
        if d >= 0:
            num[d] += num[c]
            den[d] += den[c]
    return np.where(den > 0, num / np.maximum(den, 1e-9), sh)


# ---------------------------------------------------------------------------
# Runoff and discharge (reference implementation for the game)

def biotemperature(tmea, tamp):
    """Holdridge biotemperature: mean over the year of monthly temperature clipped to 0..30 C,
    with months modelled as a sinusoid of the given mean and amplitude."""
    phase = np.cos(2 * np.pi * (np.arange(12) + 0.5) / 12)
    months = tmea[..., None] + tamp[..., None] * phase
    return np.clip(months, 0.0, 30.0).mean(axis=-1)


BUDYKO_N = 3.0     # Turc-Pike curve shape; tuned so 20 major rivers fit best (see test_climate.py)


def runoff_mm(tmea, tamp, pann):
    """Annual runoff (mm): precipitation minus actual evapotranspiration.
    PET from Holdridge (58.93 x biotemperature); AET from the Turc-Pike / Budyko curve
    AET = P / (1 + (P/PET)^n)^(1/n)."""
    pet = 58.93 * biotemperature(tmea, tamp)
    with np.errstate(divide="ignore", invalid="ignore", over="ignore"):
        ratio = pann / np.maximum(pet, 1e-9)
        aet = np.where(pet > 0, pann / (1.0 + ratio ** BUDYKO_N) ** (1.0 / BUDYKO_N), 0.0)
    return np.maximum(pann - aet, 0.0)


def discharge_m3s(runoff, land_area_km2, down, topo):
    """Mean discharge leaving each cell (m^3/s): runoff accumulated down the river network."""
    q = runoff / 1000.0 * land_area_km2 * 1e6 / SECONDS_PER_YEAR
    q = q.copy()
    for c in topo:
        d = down[c]
        if d >= 0:
            q[d] += q[c]
    return q


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("world_in")
    ap.add_argument("data_dir", help="folder with the PaleoClim zip files")
    ap.add_argument("world_out")
    args = ap.parse_args()
    t0 = time.time()

    _, s = read_world(args.world_in)
    pos = s["CPOS"].astype(np.float64)
    elev = s["ELEV"].astype(np.float64)
    tmea, tamp, pann, psea, info = bake(pos, elev, args.data_dir)

    years = np.array([y for _, _, y in SNAPSHOTS], dtype=np.int32)
    sections = [
        Section("CYRS", years),
        Section("TMEA", np.round(tmea * 100).astype(np.int16).ravel()),
        Section("TAMP", np.round(tamp * 100).astype(np.int16).ravel()),
        Section("PANN", np.clip(np.round(pann), 0, 65535).astype(np.uint16).ravel()),
        Section("PSEA", np.clip(np.round(psea), 0, 255).astype(np.uint8).ravel()),
    ]
    if all(k in s for k in ("DOWN", "TOPO", "AREA", "HYPS")):
        fsum = summer_flood(pos, elev, args.data_dir, s["AREA"].astype(np.float64), s["HYPS"], s["DOWN"], s["TOPO"])
        sections.append(Section("FSUM", np.clip(np.round(fsum * 255), 0, 255).astype(np.uint8)))
    update_world(args.world_in, args.world_out, sections, {
        "climate": {
            "source": "PaleoClim (Brown et al. 2018, Scientific Data 5:180254, CC BY 4.0) and CHELSA "
                      "(Karger et al. 2017), bioclimatic variables at 10 arc-minutes",
            "layout": "[K][N], snapshot-major",
            "snapshots": info,
            "fill": f"inverse-distance from {FILL_NEIGHBOURS} nearest cells with data, "
                    f"temperature lapse rate {LAPSE_RATE * 1000:.1f} C/km",
            "runoff_model": f"Turc-Pike/Budyko AET (n = {BUDYKO_N}) with Holdridge PET (58.93 x biotemperature)",
        }
    })
    print(f"wrote {args.world_out} ({time.time() - t0:.1f}s)")


if __name__ == "__main__":
    main()


def discharge_for(s, year, sea_level=0.0):
    """Discharge (m^3/s) per cell for the climate snapshot nearest `year`, with land at `sea_level`."""
    from bake_elevation import land_fraction
    years = s["CYRS"]
    k = int(np.argmin(np.abs(years - year)))
    n = len(s["CPOS"])
    t = s["TMEA"].reshape(len(years), n)[k] / 100.0
    a = s["TAMP"].reshape(len(years), n)[k] / 100.0
    p = s["PANN"].reshape(len(years), n)[k].astype(float)
    land = s["AREA"].astype(float) * land_fraction(s["HYPS"], sea_level)
    return discharge_m3s(runoff_mm(t, a, p), land, s["DOWN"], s["TOPO"])
