"""Checks edge flags and regions.  Usage: python test_regions.py world_f77.s8w"""

import json
import sys
from collections import deque

import numpy as np
from scipy.spatial import cKDTree

from bake_elevation import land_fraction
from make_grid import lonlat_to_xyz
from worldfile import read_world


def main(path):
    _, s = read_world(path)
    meta = json.loads(s["META"])
    nbrs, nedg, down = s["NBRS"], s["NEDG"], s["DOWN"]
    eflg, cflg, rgid, rgmr = s["EFLG"], s["CFLG"], s["RGID"], s["RGMR"]
    tree = cKDTree(s["CPOS"].astype(float))
    ok = True

    def check(name, cond):
        nonlocal ok
        print(f"[{'PASS' if cond else 'FAIL'}] {name}")
        ok &= bool(cond)

    def cell(lon, lat):
        return tree.query(lonlat_to_xyz(np.array([lon]), np.array([lat])))[1][0]

    def river_flags_near(lon, lat, km=150):
        """Flags of the outflow edges of cells near a point, strongest river first."""
        near = tree.query_ball_point(lonlat_to_xyz(np.array([lon]), np.array([lat]))[0], 2 * np.sin(km / 6371 / 2))
        best = 0
        for c in sorted(near, key=lambda c: -s["UPAR"][c]):
            if down[c] < 0:
                continue
            k = np.where(nbrs[c] == down[c])[0]
            if len(k):
                best |= int(eflg[nedg[c, k[0]]])
        return best

    for name, lon, lat, bit in [("Nile in Egypt", 31.2, 27.0, 1), ("Amazon navigable", -55, -2.3, 2),
                                ("Yangtze navigable", 115, 30, 2), ("Mississippi navigable", -91, 33, 2),
                                ("Rhine navigable", 7.5, 50.5, 2), ("Danube navigable", 19, 46, 2)]:
        check(f"edge: {name}", river_flags_near(lon, lat) & bit)

    cr = {c["name"]: c for c in meta["crossings"]}

    def crossing_ok(name, edge_bit, cell_bit):
        c = cr[name]
        if c["edges"]:
            return all(eflg[e] & edge_bit for e in c["edges"])
        return bool(cflg[c["cells"][0]] & cell_bit)

    for name in ("Khyber Pass", "Brenner Pass", "Dariel Gorge", "Cilician Gates"):
        check(f"pass flagged: {name}", crossing_ok(name, 4, 64))
    for name in ("Strait of Gibraltar", "Bosporus", "Bab-el-Mandeb", "Bering Strait"):
        check(f"strait flagged: {name}", crossing_ok(name, 8, 32))

    land = land_fraction(s["HYPS"], -130.0) >= 0.05
    check("every cell that is ever land has a region; never-land cells have none",
          np.all(rgid[land] >= 0) and np.all(rgid[~land] == -1))
    nreg = int(rgid.max()) + 1
    contiguous = True
    for r in range(nreg):
        cells = np.where(rgid == r)[0]
        seen = {int(cells[0])}
        q = deque([int(cells[0])])
        while q:
            c = q.popleft()
            for u in nbrs[c]:
                if u >= 0 and rgid[u] == r and int(u) not in seen:
                    seen.add(int(u))
                    q.append(int(u))
        if len(seen) != len(cells):
            contiguous = False
            break
    check("every region is contiguous", contiguous)
    sizes = np.bincount(rgid[rgid >= 0])
    check(f"{nreg} regions, median {int(np.median(sizes))} cells (10-30 planned, ~ up to 40 ok), max {sizes.max()}",
          10 <= np.median(sizes) <= 40 and sizes.max() < 150)
    nmac = int(rgmr.max()) + 1
    check(f"{nmac} macro-regions, each region assigned", len(rgmr) == nreg and 40 <= nmac <= 160)
    egypt, sudan, iraq = rgmr[rgid[cell(31.2, 27)]], rgmr[rgid[cell(32.5, 15.6)]], rgmr[rgid[cell(44.4, 33.3)]]
    check("Egypt and Mesopotamia are different macro-regions", egypt != iraq)
    return ok


if __name__ == "__main__":
    sys.exit(0 if main(sys.argv[1]) else 1)
