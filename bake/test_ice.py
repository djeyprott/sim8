"""Checks the ice-sheet and sea-level sections of a world file.
Usage: python test_ice.py world_f77.s8w"""

import sys

import numpy as np
from scipy.spatial import cKDTree

from bake_elevation import land_fraction
from make_grid import lonlat_to_xyz
from worldfile import read_world


def main(path):
    _, s = read_world(path)
    years, sl = s["ICYR"], s["SLVL"].astype(float)
    k, n = len(years), len(s["CPOS"])
    ice = s["ICEF"].reshape(k, n) / 255.0
    tree = cKDTree(s["CPOS"].astype(float))
    ok = True

    def check(name, cond):
        nonlocal ok
        print(f"[{'PASS' if cond else 'FAIL'}] {name}")
        ok &= bool(cond)

    def cell(lon, lat):
        return tree.query(lonlat_to_xyz(np.array([lon]), np.array([lat])))[1][0]

    def at(year):
        return int(np.argmin(np.abs(years - year)))

    check(f"{k} samples, oldest first ({years[0]} .. {years[-1]})", k >= 20 and np.all(np.diff(years) > 0))
    check("SLYR matches ICYR", np.array_equal(s["SLYR"], years))
    check(f"present sea level ~0 ({sl[-1]:+.1f} m)", abs(sl[-1]) < 3)
    start = at(-10000)
    check(f"sea level around 10,000 BCE {sl[start]:+.0f} m (expected roughly -40 to -80)", -80 < sl[start] < -40)
    check("sea level rises (almost) monotonically", np.all(np.diff(sl) > -3))
    check(f"oldest sample is a full ice age ({years[0]}: {sl[0]:+.0f} m)", years[0] <= -17000 and sl[0] < -100)

    hudson, sweden = cell(-85, 60), cell(16, 63)
    greenland, antarctica = cell(-40, 75), cell(0, -80)
    check(f"Hudson Bay under the Laurentide ice at {years[start]} ({ice[start, hudson]:.2f}) and free today "
          f"({ice[-1, hudson]:.2f})", ice[start, hudson] > 0.5 and ice[-1, hudson] < 0.05)
    check(f"Scandinavian ice in central Sweden at {years[start]} ({ice[start, sweden]:.2f}), gone today",
          ice[start, sweden] > 0.3 and ice[-1, sweden] < 0.05)
    check("Greenland and Antarctic interiors always ice",
          ice[:, greenland].min() > 0.9 and ice[:, antarctica].min() > 0.9)
    big_ice = [(y, (ice[i] * s["AREA"]).sum() / 1e6) for i, y in enumerate(years)]
    check(f"grounded ice shrinks from {big_ice[0][1]:.1f} to {big_ice[-1][1]:.1f} M km^2",
          big_ice[0][1] > big_ice[-1][1] * 1.3)

    dogger = cell(3, 54.5)
    hy = s["HYPS"][dogger:dogger + 1]
    lf_start = land_fraction(hy, sl[start])[0]
    lf_now = land_fraction(hy, sl[-1])[0]
    drown = next((int(y) for y, lev in zip(years, sl) if land_fraction(hy, lev)[0] < 0.5), None)
    check(f"Doggerland is land around 10,000 BCE ({lf_start:.2f}), sea today ({lf_now:.2f}); "
          f"half drowned by {drown}", lf_start > 0.5 and lf_now < 0.3)

    print("\nyear      sea level  grounded ice (M km^2)")
    for i in range(0, k, 2):
        print(f"{years[i]:7d}  {sl[i]:+8.1f} m  {big_ice[i][1]:8.1f}")
    return ok


if __name__ == "__main__":
    sys.exit(0 if main(sys.argv[1]) else 1)
