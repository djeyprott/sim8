"""Checks the river sections of a world file.  Usage: python test_rivers.py world_f77.s8w

Catchment areas are compared against published basin areas. Those differ
between sources by 10-20% (definitions of the basin edge, deltas, inland
deltas), so the tolerance is wide: within a factor of 0.65-1.5.
"""

import sys

import numpy as np
from scipy.spatial import cKDTree

from bake_elevation import land_fraction
from make_grid import lonlat_to_xyz
from worldfile import read_world

# name: (mouth lon, mouth lat, approximate basin area in km^2)
BASINS = {
    "Amazon": (-50.0, -0.5, 6.1e6),
    "Congo": (12.4, -6.0, 3.7e6),
    "Nile": (31.0, 31.3, 3.25e6),
    "Mississippi": (-89.3, 29.2, 3.2e6),
    "Ob (Salekhard)": (66.6, 66.5, 2.95e6),
    "Parana / La Plata": (-58.4, -34.0, 2.6e6),
    "Yenisei (Igarka)": (86.6, 67.5, 2.4e6),
    "Lena (Kyusyur)": (127.6, 70.7, 2.4e6),
    "Amur": (140.5, 52.9, 1.86e6),
    "Yangtze": (121.5, 31.4, 1.8e6),
    "Mackenzie": (-134.5, 68.5, 1.8e6),
    "Ganges-Brahmaputra": (90.5, 22.5, 1.65e6),
    "Volga (into the Caspian)": (48.0, 46.4, 1.36e6),
    "Zambezi": (36.3, -18.8, 1.39e6),
    "Indus": (67.5, 24.0, 1.1e6),
    "Murray-Darling": (139.0, -35.5, 1.06e6),
    "Tigris-Euphrates": (48.5, 30.0, 0.88e6),
    "Orinoco": (-61.5, 8.6, 0.88e6),
    "Danube": (29.6, 45.2, 0.8e6),
    "Mekong": (106.5, 9.8, 0.8e6),
    "Yellow River": (118.9, 37.8, 0.75e6),
    "Rhine": (4.1, 51.9, 0.185e6),
}
SEARCH_KM = 250.0


def main(path):
    _, s = read_world(path)
    down, topo, upar = s["DOWN"], s["TOPO"], s["UPAR"].astype(float)
    nbrs, pos = s["NBRS"], s["CPOS"].astype(float)
    n = len(down)
    ok = True

    def check(name, cond):
        nonlocal ok
        print(f"[{'PASS' if cond else 'FAIL'}] {name}")
        ok &= bool(cond)

    links = np.where(down >= 0)[0]
    check("every DOWN link goes to a neighbour", all(down[c] in nbrs[c] for c in links))
    check("TOPO is a permutation of all cells", np.array_equal(np.sort(topo), np.arange(n)))
    rank = np.empty(n, dtype=np.int64)
    rank[topo] = np.arange(n)
    check("TOPO puts every cell before its downstream cell", np.all(rank[links] < rank[down[links]]))
    check("catchment never shrinks downstream", np.all(upar[down[links]] >= upar[links] - 1e-3 * upar[links]))
    check(f"largest catchment {upar.max() / 1e6:.2f} M km^2 (Amazon ~6-7)", 5.0e6 < upar.max() < 7.5e6)

    land_now = land_fraction(s["HYPS"], 0.0) >= 0.5
    tree = cKDTree(pos)
    radius = 2 * np.sin(SEARCH_KM / 6371.0 / 2)
    print(f"\n{'river':28s} {'baked':>10s} {'reference':>10s} {'ratio':>6s}")
    within = 0
    for name, (lon, lat, ref) in BASINS.items():
        near = tree.query_ball_point(lonlat_to_xyz(np.array([lon]), np.array([lat]))[0], radius)
        near = [c for c in near if land_now[c]]
        got = max(upar[near]) if near else 0.0
        r = got / ref
        good = 0.65 <= r <= 1.5
        within += good
        print(f"{name:28s} {got / 1e6:9.2f}M {ref / 1e6:9.2f}M {r:6.2f} {'' if good else '  <-- off'}")
    print()
    check(f"{within}/{len(BASINS)} major basins within 0.65-1.5x of reference", within >= len(BASINS) - 3)
    return ok


if __name__ == "__main__":
    sys.exit(0 if main(sys.argv[1]) else 1)
