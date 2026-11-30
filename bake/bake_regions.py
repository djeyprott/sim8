"""Bake edge flags and regions: EFLG, RGID, RGMR (and STRAIT/PASS cell flags in CFLG).

    EFLG  u8   per edge: 1 RIVER (a river of >= 100 m^3/s runs along it),
               2 NAVIGABLE (>= 1000 m^3/s and a gentle gradient), 4 PASS, 8 STRAIT
    RGID  i32  region of each cell; -1 for cells that are never land (even at -130 m)
    RGMR  i32  macro-region of each region

CFLG gains bit 5 (32) STRAIT and bit 6 (64) PASS for crossings that fall inside a
single cell, where no edge can carry the flag.

Passes and straits come from curated.py: each is a crossing from side A to side B;
the edges along the great-circle path are flagged.

Regions are grown from evenly spaced seeds over all cells that are land at some
point (land at -130 m). Growth is a multi-source shortest path whose step cost
rises with slope, ruggedness and crossing a divide between two large river
basins, so region borders tend to follow watersheds and mountain crests. Islands
get their own regions; tiny regions are merged into a neighbour. Macro-regions
are grown the same way with wider spacing and assigned to regions by majority.

Usage:
    python bake_regions.py world_f77.s8w world_f77.s8w
"""

from __future__ import annotations

import argparse
import heapq
import time
from collections import Counter, deque

import numpy as np
from scipy.spatial import cKDTree

import curated
from bake_climate import discharge_for
from bake_elevation import land_fraction
from make_grid import lonlat_to_xyz
from worldfile import Section, read_world, update_world

RIVER, NAVIGABLE, PASS, STRAIT = 1, 2, 4, 8
CELL_STRAIT, CELL_PASS = 32, 64
REGION_SPACING_KM = 420
MACRO_SPACING_KM = 1500
MIN_REGION_CELLS = 5
R_EARTH = 6371.0088


def chord(km):
    return 2 * np.sin(km / R_EARTH / 2)


def edge_between(nbrs, nedg, a, b):
    hit = np.where(nbrs[a] == b)[0]
    return int(nedg[a, hit[0]]) if len(hit) else -1


def path_cells(tree, lon_a, lat_a, lon_b, lat_b, step_km=10.0):
    a = lonlat_to_xyz(np.array([lon_a]), np.array([lat_a]))[0]
    b = lonlat_to_xyz(np.array([lon_b]), np.array([lat_b]))[0]
    ang = np.arccos(np.clip(a @ b, -1, 1))
    k = max(int(np.ceil(ang * R_EARTH / step_km)), 1)
    t = np.linspace(0, 1, k + 1)[:, None]
    if ang < 1e-9:
        pts = np.repeat(a[None], len(t), axis=0)
    else:
        pts = (np.sin((1 - t) * ang) * a + np.sin(t * ang) * b) / np.sin(ang)
    _, cells = tree.query(pts)
    out = [int(cells[0])]
    for c in cells[1:]:
        if c != out[-1]:
            out.append(int(c))
    return out


def grow(seeds, land, nbrs, cost_fn):
    """Multi-source Dijkstra over land cells. Returns the seed index each cell is nearest to (-1 if unreached)."""
    n = len(land)
    owner = np.full(n, -1, dtype=np.int64)
    dist = np.full(n, np.inf)
    heap = []
    for i, c in enumerate(seeds):
        dist[c] = 0.0
        owner[c] = i
        heap.append((0.0, int(c)))
    heapq.heapify(heap)
    while heap:
        d, c = heapq.heappop(heap)
        if d > dist[c]:
            continue
        for k in range(6):
            u = nbrs[c, k]
            if u < 0 or not land[u]:
                continue
            nd = d + cost_fn(c, k, u)
            if nd < dist[u]:
                dist[u] = nd
                owner[u] = owner[c]
                heapq.heappush(heap, (nd, int(u)))
    return owner


def spaced_seeds(pos, land, spacing_km, rng):
    order = rng.permutation(np.where(land)[0])
    chosen = []
    tree = None
    r = chord(spacing_km)
    batch = []
    for c in order:
        if tree is not None and tree.query_ball_point(pos[c], r, return_length=True) > 0:
            continue
        if any(np.linalg.norm(pos[c] - pos[b]) < r for b in batch):
            continue
        batch.append(c)
        if len(batch) >= 256:
            chosen.extend(batch)
            batch = []
            tree = cKDTree(pos[chosen])
    chosen.extend(batch)
    return np.array(chosen, dtype=np.int64)


def components(mask, nbrs):
    n = len(mask)
    comp = np.full(n, -1)
    cid = 0
    for s0 in np.where(mask)[0]:
        if comp[s0] >= 0:
            continue
        comp[s0] = cid
        q = deque([s0])
        while q:
            c = q.popleft()
            for u in nbrs[c]:
                if u >= 0 and mask[u] and comp[u] < 0:
                    comp[u] = cid
                    q.append(u)
        cid += 1
    return comp, cid


def regions(s, land, rng):
    nbrs = s["NBRS"]
    n = len(land)
    pos = s["CPOS"].astype(np.float64)
    elev = s["ELEV"].astype(float)
    rugg = s["RUGG"].astype(float)
    edgl = s["EDGL"].astype(float)
    nedg = s["NEDG"]
    down, topo, upar = s["DOWN"], s["TOPO"], s["UPAR"].astype(float)
    basin = np.arange(n)
    for c in topo[::-1]:                       # downstream cells first
        if down[c] >= 0:
            basin[c] = basin[down[c]]
    big_basin = upar[basin] >= 50_000

    def cost(c, k, u):
        e = nedg[c, k]
        slope = abs(elev[c] - elev[u]) / 100.0
        rough = (rugg[c] + rugg[u]) / 600.0
        divide = 2.0 if basin[c] != basin[u] and big_basin[c] and big_basin[u] else 0.0
        return edgl[e] * (1.0 + slope + rough + divide)

    seeds = spaced_seeds(pos, land, REGION_SPACING_KM, rng)
    owner = grow(seeds, land, nbrs, cost)
    # land components no seed reached (small islands) become regions of their own
    comp, _ = components(land, nbrs)
    nxt = owner.max() + 1
    for cid in np.unique(comp[land & (owner < 0)]):
        owner[comp == cid] = nxt
        nxt += 1
    # merge tiny regions into the neighbouring region they share most edges with
    for _ in range(3):
        sizes = Counter(owner[land].tolist())
        changed = False
        for r, size in sizes.items():
            if size >= MIN_REGION_CELLS:
                continue
            cells = np.where(owner == r)[0]
            border = Counter(int(owner[u]) for c in cells for u in nbrs[c]
                             if u >= 0 and land[u] and owner[u] != r)
            if border:
                owner[cells] = border.most_common(1)[0][0]
                changed = True
        if not changed:
            break
    # relabel 0..R-1
    labels = {r: i for i, r in enumerate(sorted(set(owner[land].tolist())))}
    rgid = np.full(n, -1, dtype=np.int32)
    rgid[land] = [labels[r] for r in owner[land]]

    macro_seeds = spaced_seeds(pos, land, MACRO_SPACING_KM, rng)
    mowner = grow(macro_seeds, land, nbrs, cost)
    # islands no macro seed reached join the macro-region of the nearest reached cell
    reached = np.where(land & (mowner >= 0))[0]
    lost = np.where(land & (mowner < 0))[0]
    if len(lost):
        _, j = cKDTree(pos[reached]).query(pos[lost])
        mowner[lost] = mowner[reached[j]]
    nreg = int(rgid.max()) + 1
    rgmr = np.zeros(nreg, dtype=np.int64)
    for r in range(nreg):
        rgmr[r] = Counter(mowner[rgid == r].tolist()).most_common(1)[0][0]
    mlabels = {m: i for i, m in enumerate(sorted(set(rgmr.tolist())))}
    rgmr = np.array([mlabels[m] for m in rgmr], dtype=np.int32)
    return rgid, rgmr


def bake(world_in, world_out, seed=7):
    t0 = time.time()
    _, s = read_world(world_in)
    pos = s["CPOS"].astype(np.float64)
    n = len(pos)
    tree = cKDTree(pos)
    nbrs, nedg = s["NBRS"], s["NEDG"]
    eflg = np.zeros(len(s["EDGC"]), dtype=np.uint8)
    cflg = s["CFLG"].copy() if "CFLG" in s else np.zeros(n, dtype=np.uint32)

    q = discharge_for(s, -300)
    elev, edgl = s["ELEV"].astype(float), s["EDGL"].astype(float)
    down = s["DOWN"]
    for c in np.where((down >= 0) & (q >= 100))[0]:
        e = edge_between(nbrs, nedg, c, down[c])
        if e < 0:
            continue
        eflg[e] |= RIVER
        gradient = abs(elev[c] - elev[down[c]]) / edgl[e]        # m per km
        if q[c] >= 1000 and gradient < 1.0:
            eflg[e] |= NAVIGABLE

    crossings = []
    for table, eb, cb, kind in ((curated.PASSES, PASS, CELL_PASS, "pass"),
                                (curated.STRAITS, STRAIT, CELL_STRAIT, "strait")):
        for name, la, pa, lb, pb in table:
            cells = path_cells(tree, la, pa, lb, pb)
            edges = [e for a, b in zip(cells, cells[1:]) if (e := edge_between(nbrs, nedg, a, b)) >= 0]
            for e in edges:
                eflg[e] |= eb
            if not edges:
                cflg[cells[0]] |= cb
            crossings.append({"name": name, "kind": kind, "cells": cells, "edges": edges})

    land = land_fraction(s["HYPS"], -130.0) >= 0.05
    rgid, rgmr = regions(s, land, np.random.default_rng(seed))
    sizes = np.bincount(rgid[rgid >= 0])
    update_world(world_in, world_out, [
        Section("EFLG", eflg),
        Section("CFLG", cflg),
        Section("RGID", rgid),
        Section("RGMR", rgmr),
    ], {
        "edge_flags": {"1": "RIVER", "2": "NAVIGABLE", "4": "PASS", "8": "STRAIT"},
        "cell_flags_extra": {"32": "STRAIT", "64": "PASS"},
        "crossings": crossings,
        "regions": {"count": int(len(sizes)), "macro_count": int(rgmr.max()) + 1,
                    "cells_median": int(np.median(sizes)), "cells_max": int(sizes.max()),
                    "spacing_km": REGION_SPACING_KM, "macro_spacing_km": MACRO_SPACING_KM, "seed": seed},
    })
    print(f"  edges: river {int((eflg & RIVER > 0).sum())}, navigable {int((eflg & NAVIGABLE > 0).sum())}, "
          f"pass {int((eflg & PASS > 0).sum())}, strait {int((eflg & STRAIT > 0).sum())}; "
          f"single-cell crossings {sum(1 for c in crossings if not c['edges'])}")
    print(f"  regions: {len(sizes)} (median {int(np.median(sizes))} cells, max {sizes.max()}), "
          f"macro-regions {int(rgmr.max()) + 1}")
    print(f"wrote {world_out} ({time.time() - t0:.1f}s)")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("world_in")
    ap.add_argument("world_out")
    ap.add_argument("--seed", type=int, default=7)
    a = ap.parse_args()
    bake(a.world_in, a.world_out, a.seed)


if __name__ == "__main__":
    main()
