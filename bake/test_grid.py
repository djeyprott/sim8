"""Checks a grid file produced by make_grid.py.  Usage: python test_grid.py grid_f77.s8w"""

import json
import sys

import numpy as np

from worldfile import read_world

R = 6371.0088


def main(path):
    h, s = read_world(path)
    meta = json.loads(s["META"])
    f, n = h["frequency"], h["cell_count"]
    pos, nbrs, nedg, ccrn = s["CPOS"].astype(np.float64), s["NBRS"], s["NEDG"], s["CCRN"]
    corn, edgc = s["CORN"].astype(np.float64), s["EDGC"]
    ok = True

    def check(name, cond):
        nonlocal ok
        print(f"[{'PASS' if cond else 'FAIL'}] {name}")
        ok &= bool(cond)

    sides = np.where(nbrs[:, 5] < 0, 5, 6)
    check("cell count = 10f^2 + 2", n == 10 * f * f + 2 == len(pos))
    check("corner count = 2N - 4", len(corn) == 2 * n - 4)
    check("edge count = 3N - 6", len(edgc) == 3 * n - 6)
    check("Euler: corners - edges + cells = 2", len(corn) - len(edgc) + n == 2)
    check("exactly 12 pentagons, listed in PENT", (sides == 5).sum() == 12 and set(np.where(sides == 5)[0]) == set(s["PENT"]))
    check("cell centres are unit vectors", np.allclose(np.linalg.norm(pos, axis=1), 1, atol=1e-6))

    sym = all(v in nbrs[u, :sides[u]] for v in range(n) for u in nbrs[v, :sides[v]])
    check("neighbour relation is symmetric", sym)

    # Corner k must be (nearly) equidistant from the cell, neighbour k and neighbour k+1.
    worst = 0.0
    for k in range(6):
        k2 = np.where(k + 1 >= sides, 0, k + 1)
        m = k < sides
        c = corn[ccrn[m, k]]
        d0 = np.linalg.norm(c - pos[m], axis=1)
        d1 = np.linalg.norm(c - pos[nbrs[m, k]], axis=1)
        d2 = np.linalg.norm(c - pos[nbrs[np.arange(n)[m], k2[m]]], axis=1)
        worst = max(worst, np.max(np.abs(d0 - d1) / d0), np.max(np.abs(d0 - d2) / d0))
    check(f"corners are circumcentres (worst rel. error {worst:.1e})", worst < 1e-4)

    counts = np.bincount(ccrn[ccrn >= 0], minlength=len(corn))
    check("every corner shared by exactly 3 cells", np.all(counts == 3))

    # Rings run counter-clockwise seen from outside.
    ccw = True
    for k in range(5):
        a = corn[ccrn[:, k]] - pos
        b = corn[ccrn[:, k + 1]] - pos
        valid = k + 1 < sides
        ccw &= np.all(np.einsum("ij,ij->i", np.cross(a, b), pos)[valid] > 0)
    check("corner rings are counter-clockwise", ccw)

    edge_ok = all(
        set(edgc[nedg[v, k]]) == {v, nbrs[v, k]}
        for v in range(n) for k in range(sides[v]))
    check("NEDG slots point at the right edges", edge_ok)

    total = s["AREA"].astype(np.float64).sum()
    check(f"areas sum to Earth's surface ({total:,.0f} km^2)", abs(total / (4 * np.pi * R * R) - 1) < 1e-5)
    check("edge lengths positive", np.all(s["EDGL"] > 0) and np.all(s["EDGB"] > 0))

    area = s["AREA"]
    print(f"\nf={f}: {n:,} cells; spacing ~{np.median(s['EDGL']):.0f} km; "
          f"area {area.min():,.0f}-{area.max():,.0f} km^2 (max/min {area.max() / area.min():.2f})")
    print(f"pentagons: nearest present-day land {meta['pentagon_min_land_distance_km']:.0f} km or more")
    return ok


if __name__ == "__main__":
    sys.exit(0 if main(sys.argv[1]) else 1)
