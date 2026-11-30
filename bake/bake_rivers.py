"""Bake river drainage into a world file: DOWN, TOPO, UPAR, RORD.

Hydrology runs on the elevation raster, not on the hex grid (hex-level routing
produces nonsense rivers), then is aggregated to cells:

1. Sea level is set to the glacial low stand (-130 m), so rivers are defined
   across continental shelves too. At runtime a river simply ends at the first
   cell that is sea at the current sea level.
2. Depressions are filled with priority-flood + epsilon (Barnes et al. 2014),
   draining everything to the sea except a curated list of endorheic basins
   (Caspian, Aral, Dead Sea, Lake Eyre, Great Basin, Tarim, Chad, ...), which
   act as inland sinks.
3. Each pixel flows to its steepest-descent neighbour (D8, true distances on
   the sphere); flow accumulation gives upstream area per pixel.
4. Per cell, the outlet is the pixel with the largest upstream area. Following
   its flow path to the first pixel in another cell gives the downstream cell.

Sections written:
    DOWN  i32  downstream cell; -1 = flows to the sea (at -130 m) or ends in a sink
    TOPO  i32  all cells ordered so every cell comes before its downstream cell
    UPAR  f32  upstream catchment area, km^2: land area (at -130 m) of the cell and
               everything upstream of it on the DOWN graph
    RORD  u8   Strahler stream order on the cell graph (1 = headwater)

Usage:
    python bake_rivers.py world_f77.s8w data/etopo2022_4arcmin.nc world_f77.s8w
"""

from __future__ import annotations

import argparse
import heapq
import sys
import time

import numpy as np
from numba import njit
from scipy.spatial import cKDTree

from bake_elevation import load_raster
from make_grid import lonlat_to_xyz
from worldfile import Section, read_world, update_world

# numba's on-disk cache needs a writable source tree; skip it inside a frozen exe
_CACHE = not getattr(sys, "frozen", False)

SEA_LEVEL = -130.0          # lowest sea level the game uses
EPSILON = 1e-4              # m; gradient imposed across filled depressions
KM_PER_DEG = 111.32

# Endorheic basins kept as inland sinks: (lon, lat, search radius km). The
# lowest pixel within the radius becomes the sink.
SINKS = {
    "Caspian Sea": (50.5, 42.0, 300),
    "Aral Sea": (60.0, 45.0, 200),
    "Lake Balkhash": (75.0, 46.5, 200),
    "Lop Nur / Tarim": (90.3, 40.3, 250),
    "Great Lakes Depression (Mongolia)": (93.0, 48.5, 300),
    "Gobi (Juyan / Ejin)": (101.0, 42.2, 250),
    "Eastern Gobi": (111.0, 43.5, 300),
    "Qaidam Basin": (94.5, 37.0, 250),
    "Changtang (northern Tibet)": (87.0, 34.0, 300),
    "Turpan Depression": (89.2, 42.6, 80),
    "Dead Sea": (35.5, 31.5, 60),
    "Qattara Depression": (27.0, 29.7, 150),
    "Lake Chad": (14.5, 13.3, 200),
    "Okavango Delta": (22.9, -19.3, 150),
    "Danakil Depression": (40.3, 14.2, 80),
    "Lake Turkana": (36.0, 3.5, 120),
    "Sistan Basin": (61.3, 31.0, 150),
    "Lake Eyre": (137.3, -28.4, 200),
    "Great Salt Lake": (-112.5, 41.1, 150),
    "Death Valley": (-116.8, 36.2, 60),
    "Altiplano (Poopó / Uyuni)": (-67.3, -19.5, 200),
}

BURN_DEPTH = 500.0          # m; how far mapped river lines are lowered for routing only
BURN_MAX_SCALERANK = 6      # Natural Earth rivers up to this rank are burned in


def burn_mask(geojson_path, lat, lon, max_rank=BURN_MAX_SCALERANK):
    """Rasterise Natural Earth river centre-lines onto the elevation grid.

    Coarse rasters miss narrow gorges (the Congo's Livingstone Falls, the
    Danube's Iron Gates), so whole basins spill out the wrong way. Burning the
    mapped river lines into the routing surface fixes that ("stream burning").
    Only flow routing uses the burned surface; elevation sections are untouched.
    """
    import json
    nlat, nlon = len(lat), len(lon)
    dlat, dlon = lat[1] - lat[0], lon[1] - lon[0]
    step = 0.25 * min(abs(dlat), abs(dlon))
    mask = np.zeros(nlat * nlon, dtype=bool)
    feats = json.load(open(geojson_path))["features"]
    used = 0
    for f in feats:
        rank = f["properties"].get("scalerank")
        if rank is None or rank > max_rank or f["geometry"] is None:
            continue
        g = f["geometry"]
        lines = g["coordinates"] if g["type"] == "MultiLineString" else [g["coordinates"]]
        for line in lines:
            pts = np.asarray(line, dtype=np.float64)[:, :2]
            if len(pts) < 2:
                continue
            seg = np.diff(pts, axis=0)
            nstep = np.maximum(np.ceil(np.abs(seg).max(axis=1) / step), 1).astype(int)
            t = np.concatenate([np.linspace(0, 1, k, endpoint=False) for k in nstep] + [[1.0]])
            idx = np.concatenate([np.full(k, i) for i, k in enumerate(nstep)] + [[len(seg) - 1]])
            p = pts[idx] + seg[idx] * t[:, None]
            r = np.clip(np.round((p[:, 1] - lat[0]) / dlat).astype(int), 0, nlat - 1)
            c = np.round((p[:, 0] - lon[0]) / dlon).astype(int) % nlon
            mask[r * nlon + c] = True
        used += 1
    return mask, used


# Neighbour offsets (dlat, dlon)
OFFSETS = np.array([(-1, -1), (-1, 0), (-1, 1), (0, -1), (0, 1), (1, -1), (1, 0), (1, 1)], dtype=np.int64)


@njit(cache=_CACHE)
def _priority_flood(z, outlet, nlat, nlon, eps):
    """Fill depressions so every non-outlet pixel has a strictly lower neighbour."""
    zf = z.copy()
    closed = outlet.copy()
    heap = [(0.0, np.int64(0))]
    heap.pop()
    n = nlat * nlon
    # seed with outlet pixels that touch a non-outlet pixel
    for i in range(n):
        if not outlet[i]:
            continue
        r, c = i // nlon, i % nlon
        edge = False
        for k in range(8):
            rr = r + OFFSETS[k, 0]
            if rr < 0 or rr >= nlat:
                continue
            cc = (c + OFFSETS[k, 1]) % nlon
            if not outlet[rr * nlon + cc]:
                edge = True
                break
        if edge:
            heapq.heappush(heap, (zf[i], np.int64(i)))
    while len(heap) > 0:
        h, i = heapq.heappop(heap)
        r, c = i // nlon, i % nlon
        for k in range(8):
            rr = r + OFFSETS[k, 0]
            if rr < 0 or rr >= nlat:
                continue
            cc = (c + OFFSETS[k, 1]) % nlon
            j = rr * nlon + cc
            if closed[j]:
                continue
            closed[j] = True
            if zf[j] <= h:
                zf[j] = h + eps
            heapq.heappush(heap, (zf[j], j))
    return zf


@njit(cache=_CACHE)
def _d8(zf, outlet, nlat, nlon, dy, dx_row):
    """Steepest-descent receiver for every pixel (-1 for outlets)."""
    n = nlat * nlon
    rec = np.full(n, -1, dtype=np.int64)
    for i in range(n):
        if outlet[i]:
            continue
        r, c = i // nlon, i % nlon
        best, bj = 0.0, -1
        for k in range(8):
            rr = r + OFFSETS[k, 0]
            if rr < 0 or rr >= nlat:
                continue
            cc = (c + OFFSETS[k, 1]) % nlon
            j = rr * nlon + cc
            ddy = OFFSETS[k, 0] * dy
            ddx = OFFSETS[k, 1] * 0.5 * (dx_row[r] + dx_row[rr])
            dist = np.sqrt(ddy * ddy + ddx * ddx)
            s = (zf[i] - zf[j]) / dist
            if s > best:
                best, bj = s, j
        rec[i] = bj
    return rec


@njit(cache=_CACHE)
def _accumulate(order, rec, area):
    acc = area.copy()
    for i in order:
        j = rec[i]
        if j >= 0:
            acc[j] += acc[i]
    return acc


@njit(cache=_CACHE)
def _follow(outlet_px, rec, pix_cell, ncell, sea):
    """Downstream cell for each cell: follow its outlet pixel's path until the cell changes.
    Reaching a sea pixel ends the river (-1); an inland sink in another cell is a valid target."""
    down = np.full(ncell, -1, dtype=np.int32)
    for c in range(ncell):
        p = outlet_px[c]
        if p < 0:
            continue
        steps = 0
        while True:
            q = rec[p]
            if q < 0 or sea[q]:
                break                       # reached the sea, or this cell's own sink
            if pix_cell[q] != c:
                down[c] = pix_cell[q]
                break
            p = q
            steps += 1
            if steps > 10_000_000:
                break
    return down


def find_cycles(down):
    """Return a list of cycles (lists of cells) in the DOWN graph."""
    n = len(down)
    state = np.zeros(n, dtype=np.int8)      # 0 new, 1 on stack, 2 done
    cycles = []
    for s in range(n):
        if state[s]:
            continue
        path, c = [], s
        while c >= 0 and state[c] == 0:
            state[c] = 1
            path.append(c)
            c = int(down[c])
        if c >= 0 and state[c] == 1:
            cycles.append(path[path.index(c):])
        for p in path:
            state[p] = 2
    return cycles


def topo_order(down):
    n = len(down)
    indeg = np.bincount(down[down >= 0], minlength=n)
    stack = list(np.where(indeg == 0)[0])
    order = []
    while stack:
        c = stack.pop()
        order.append(c)
        d = down[c]
        if d >= 0:
            indeg[d] -= 1
            if indeg[d] == 0:
                stack.append(d)
    if len(order) != n:
        raise RuntimeError("DOWN graph has cycles")
    return np.array(order, dtype=np.int32)


def strahler(down, order):
    n = len(down)
    rord = np.ones(n, dtype=np.int32)
    best = np.zeros(n, dtype=np.int32)      # highest order among children
    count = np.zeros(n, dtype=np.int32)     # how many children have that order
    for c in order:
        if best[c] > 0:
            rord[c] = best[c] + (1 if count[c] >= 2 else 0)
        d = down[c]
        if d >= 0:
            if rord[c] > best[d]:
                best[d], count[d] = rord[c], 1
            elif rord[c] == best[d]:
                count[d] += 1
    return rord


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("world_in")
    ap.add_argument("raster")
    ap.add_argument("world_out")
    ap.add_argument("--burn", default=None,
                    help="Natural Earth river centre-lines GeoJSON to burn into the routing surface")
    args = ap.parse_args()
    t0 = time.time()

    _, s = read_world(args.world_in)
    ncell = len(s["CPOS"])
    lat, lon, zr, desc = load_raster(args.raster)
    nlat, nlon = zr.shape
    z = zr.astype(np.float64).ravel()
    dlat = abs(lat[1] - lat[0])
    dlon = abs(lon[1] - lon[0])
    dy = dlat * KM_PER_DEG
    dx_row = np.maximum(dlon * KM_PER_DEG * np.cos(np.radians(lat)), 1e-3)
    area = np.repeat(dy * dx_row, nlon)                      # km^2 per pixel

    outlet = z <= SEA_LEVEL
    LATg = np.repeat(lat, nlon)
    LONg = np.tile(lon, nlat)
    sink_px = {}
    for name, (slon, slat, rad) in SINKS.items():
        dlat_deg = rad / KM_PER_DEG
        dlon_deg = rad / (KM_PER_DEG * max(np.cos(np.radians(slat)), 0.05))
        rows = np.where(np.abs(lat - slat) <= dlat_deg)[0]
        cols = np.where(np.abs((lon - slon + 180) % 360 - 180) <= dlon_deg)[0]
        sub = (rows[:, None] * nlon + cols[None, :]).ravel()
        sub = sub[~outlet[sub]]
        p = int(sub[np.argmin(z[sub])])
        outlet[p] = True
        sink_px[name] = p
    print(f"raster {nlat}x{nlon}; sea at {SEA_LEVEL:.0f} m; {len(SINKS)} inland sinks ({time.time() - t0:.1f}s)")

    zroute = z.copy()
    burned = 0
    if args.burn:
        bm, nfeat = burn_mask(args.burn, lat, lon)
        bm &= ~outlet
        zroute[bm] -= BURN_DEPTH
        burned = int(bm.sum())
        print(f"burned {nfeat} mapped rivers into {burned:,} pixels ({time.time() - t0:.1f}s)")
    zf = _priority_flood(zroute, outlet, nlat, nlon, EPSILON)
    print(f"depressions filled; mean fill {np.mean(zf[~outlet] - zroute[~outlet]):.2f} m ({time.time() - t0:.1f}s)")
    rec = _d8(zf, outlet, nlat, nlon, dy, dx_row)
    bad = int(np.sum((rec < 0) & ~outlet))
    if bad:
        raise RuntimeError(f"{bad} land pixels have no downhill neighbour")
    land = np.where(~outlet)[0]
    order = land[np.argsort(-zf[land], kind="stable")]
    acc = _accumulate(order, rec, area)
    print(f"flow accumulated ({time.time() - t0:.1f}s)")

    pos = s["CPOS"].astype(np.float64)
    _, pix_cell = cKDTree(pos).query(lonlat_to_xyz(LONg, LATg), workers=-1)
    pix_cell = pix_cell.astype(np.int32)
    print(f"pixels assigned to cells ({time.time() - t0:.1f}s)")

    # outlet pixel per cell = land (or sink) pixel with the largest accumulation
    is_sink = np.zeros(len(z), dtype=bool)
    is_sink[list(sink_px.values())] = True
    cand = np.where((z > SEA_LEVEL) | is_sink)[0]
    o = np.lexsort((acc[cand], pix_cell[cand]))
    cand = cand[o]
    last = np.r_[np.where(np.diff(pix_cell[cand]) != 0)[0], len(cand) - 1]
    outlet_px = np.full(ncell, -1, dtype=np.int64)
    outlet_px[pix_cell[cand[last]]] = cand[last]
    upar = np.zeros(ncell, dtype=np.float64)
    has = outlet_px >= 0
    upar[has] = acc[outlet_px[has]]

    sea = outlet & ~is_sink
    down = _follow(outlet_px, rec, pix_cell, ncell, sea)

    nbrs = s["NBRS"]
    non_nbr = [c for c in range(ncell) if down[c] >= 0 and down[c] not in nbrs[c]]
    cycles = find_cycles(down)
    for cyc in cycles:
        # Break each cycle at its member with the largest catchment: follow that
        # cell's main river past every cycle member to the first cell beyond them.
        top = max(cyc, key=lambda c: upar[c])
        members = set(cyc)
        p, nxt = outlet_px[top], -1
        while True:
            q = rec[p]
            if q < 0 or sea[q]:
                break
            if pix_cell[q] not in members:
                nxt = int(pix_cell[q])
                break
            p = q
        down[top] = nxt
    if find_cycles(down):
        raise RuntimeError("cycles remain after repair")
    order_cells = topo_order(down)
    rord = strahler(down, order_cells)

    # Catchment area on the cell graph itself (land area at the low stand, summed
    # downstream), so it always agrees with DOWN. A cell that a big river only
    # clips at a corner would otherwise inherit that river's pixel-level catchment.
    from bake_elevation import land_fraction
    upar = s["AREA"].astype(np.float64) * land_fraction(s["HYPS"], SEA_LEVEL)
    for c in order_cells:
        if down[c] >= 0:
            upar[down[c]] += upar[c]
    print(f"cells: {int(has.sum())} with land at {SEA_LEVEL:.0f} m; non-neighbour links {len(non_nbr)}; "
          f"cycles broken {len(cycles)} ({time.time() - t0:.1f}s)")

    sinks_cells = {name: int(pix_cell[p]) for name, p in sink_px.items()}
    update_world(args.world_in, args.world_out, [
        Section("DOWN", down.astype(np.int32)),
        Section("TOPO", order_cells),
        Section("UPAR", upar.astype(np.float32)),
        Section("RORD", np.clip(rord, 0, 255).astype(np.uint8)),
    ], {
        "rivers": {
            "source": desc,
            "sea_level_m": SEA_LEVEL,
            "method": "priority-flood+epsilon fill, D8 steepest descent, max-accumulation cell outlets",
            "burned_rivers": (f"{args.burn} (scalerank <= {BURN_MAX_SCALERANK}, {BURN_DEPTH:.0f} m)"
                              if args.burn else None),
            "sinks": {k: {"cell": v, "lon": SINKS[k][0], "lat": SINKS[k][1]} for k, v in sinks_cells.items()},
            "non_neighbour_links": len(non_nbr),
            "cycles_broken": len(cycles),
        }
    })
    print(f"wrote {args.world_out} ({time.time() - t0:.1f}s)")


if __name__ == "__main__":
    main()
