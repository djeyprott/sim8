"""Bake per-cell elevation into a world file: HYPS, ELEV, RUGG.

Every raster sample is assigned to its nearest cell centre (the grid is a
spherical Voronoi diagram, so that is exact) and weighted by the area it
covers, cos(latitude). Per cell we store:

    HYPS  i16 x 17   elevation (m) at the 0, 6.25, ..., 100 % area quantiles
    ELEV  i16        area-weighted mean elevation (m)
    RUGG  u16        area-weighted standard deviation of elevation (m)

The land fraction of a cell at any sea level comes from HYPS (see land_fraction).

Usage:
    python bake_elevation.py grid_f77.s8w ../data/etopo/earth-topography-10arcmin.nc world_f77.s8w
"""

from __future__ import annotations

import argparse
import time

import numpy as np
from scipy.spatial import cKDTree

from make_grid import lonlat_to_xyz
from worldfile import Section, read_world, update_world

QUANTILES = np.linspace(0.0, 1.0, 17)


def load_raster(path, var=None):
    """Regular lat/lon elevation grid (netCDF) -> (lat 1-D, lon 1-D, z 2-D, source description)."""
    from netCDF4 import Dataset
    with Dataset(path) as ds:
        if var is None:
            var = next(v for v, x in ds.variables.items() if x.ndim == 2)
        z = ds.variables[var]
        dims = [d.lower() for d in z.dimensions]
        lat_i = next(i for i, d in enumerate(dims) if d.startswith("lat") or d == "y")
        lon_i = next(i for i, d in enumerate(dims) if d.startswith("lon") or d == "x")
        lat = np.asarray(ds.variables[z.dimensions[lat_i]][:], dtype=np.float64)
        lon = np.asarray(ds.variables[z.dimensions[lon_i]][:], dtype=np.float64)
        vals = np.ma.filled(z[:].astype(np.float32), np.nan)
        if lat_i > lon_i:
            vals = vals.T
        desc = getattr(ds, "title", None) or getattr(ds, "description", None) or str(path)
    if lat[0] > lat[-1]:                             # make latitude ascending
        lat, vals = lat[::-1], vals[::-1]
    if np.isclose(lon[-1] - lon[0], 360.0):         # drop the duplicated seam column
        lon, vals = lon[:-1], vals[:, :-1]
    if lon.max() > 180.0:                            # 0..360 -> -180..180, kept sorted
        lon = (lon + 180.0) % 360.0 - 180.0
        order = np.argsort(lon)
        lon, vals = lon[order], vals[:, order]
    return lat, lon, vals, f"{desc} (variable '{var}', {len(lat)}x{len(lon)})"


def cell_elevation(cell_pos, lat, lon, z):
    n = len(cell_pos)
    LON, LAT = np.meshgrid(lon, lat)
    w = np.cos(np.radians(LAT)).ravel()
    keep = w > 1e-9                                  # pole rows cover no area
    xyz = lonlat_to_xyz(LON.ravel()[keep], LAT.ravel()[keep])
    zz, w = z.ravel()[keep].astype(np.float64), w[keep]
    _, cell = cKDTree(cell_pos).query(xyz)

    counts = np.bincount(cell, minlength=n)
    if counts.min() == 0:
        raise RuntimeError(f"{(counts == 0).sum()} cells received no samples; raster too coarse")

    wsum = np.bincount(cell, weights=w, minlength=n)
    mean = np.bincount(cell, weights=w * zz, minlength=n) / wsum
    var = np.bincount(cell, weights=w * (zz - mean[cell]) ** 2, minlength=n) / wsum

    # Weighted quantiles, vectorised: sort by (cell, z); within each cell the
    # mid-point cumulative weight p runs through (0, 1), so cell + p increases
    # monotonically over the whole array and one searchsorted serves every cell.
    order = np.lexsort((zz, cell))
    c, zs, ws = cell[order], zz[order], w[order]
    start = np.concatenate([[0], np.cumsum(counts)[:-1]])
    cw = np.cumsum(ws)
    cw_before = np.concatenate([[0.0], cw])[start]
    p = (cw - cw_before[c] - ws / 2) / wsum[c]
    key = c + p
    hyps = np.empty((n, len(QUANTILES)))
    first, last = start, start + counts - 1
    hyps[:, 0], hyps[:, -1] = zs[first], zs[last]
    cells = np.arange(n)
    for qi, q in enumerate(QUANTILES[1:-1], start=1):
        j = np.searchsorted(key, cells + q)
        j = np.clip(j, first + 1, last)                       # stay inside the cell
        lo, hi = j - 1, j
        span = np.where(key[hi] > key[lo], key[hi] - key[lo], 1.0)
        t = np.clip((cells + q - key[lo]) / span, 0.0, 1.0)
        val = zs[lo] + t * (zs[hi] - zs[lo])
        single = counts == 1
        hyps[:, qi] = np.where(single, zs[first], val)
    hyps = np.maximum.accumulate(hyps, axis=1)                 # guard against rounding
    return hyps, mean, np.sqrt(var), counts


def land_fraction(hyps, sea_level):
    """Fraction of each cell's area above sea_level (m), from the HYPS quantiles (vectorised)."""
    h = np.asarray(hyps, dtype=np.float64)
    i = (h <= sea_level).sum(axis=1)                 # quantiles at or below sea level
    below = np.where(i >= len(QUANTILES), 1.0, 0.0)
    mid = (i > 0) & (i < len(QUANTILES))
    r = np.arange(len(h))[mid]
    j = i[mid]
    lo, hi = h[r, j - 1], h[r, j]
    t = (sea_level - lo) / (hi - lo)                 # hi > sea_level >= lo, so hi > lo
    below[mid] = QUANTILES[j - 1] + t * (QUANTILES[j] - QUANTILES[j - 1])
    return 1.0 - below


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("world_in")
    ap.add_argument("raster")
    ap.add_argument("world_out")
    ap.add_argument("--var", default=None, help="raster variable name (default: first 2-D variable)")
    args = ap.parse_args()
    t0 = time.time()

    _, s = read_world(args.world_in)
    lat, lon, z, desc = load_raster(args.raster, args.var)
    print(f"raster: {desc}")
    hyps, mean, std, counts = cell_elevation(s["CPOS"].astype(np.float64), lat, lon, z)
    print(f"samples per cell: min {counts.min()}, median {int(np.median(counts))}, max {counts.max()} "
          f"({time.time() - t0:.1f}s)")

    area = s["AREA"].astype(np.float64)
    land_now = (land_fraction(hyps, 0.0) * area).sum()
    land_lgm = (land_fraction(hyps, -120.0) * area).sum()
    print(f"land area at present sea level: {land_now / 1e6:.1f} M km^2; at -120 m: {land_lgm / 1e6:.1f} M km^2")

    sections = [
        Section("HYPS", np.round(hyps).astype(np.int16)),
        Section("ELEV", np.round(mean).astype(np.int16)),
        Section("RUGG", np.clip(np.round(std), 0, 65535).astype(np.uint16)),
    ]
    update_world(args.world_in, args.world_out, sections, {
        "elevation_source": desc,
        "elevation_samples_per_cell": {"min": int(counts.min()), "median": int(np.median(counts)),
                                       "max": int(counts.max())},
        "land_area_km2": {"present": round(land_now), "minus_120m": round(land_lgm)},
    })
    print(f"wrote {args.world_out} ({time.time() - t0:.1f}s)")


if __name__ == "__main__":
    main()
