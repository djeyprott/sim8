"""Checks the elevation sections of a world file.  Usage: python test_elevation.py world_f77.s8w"""

import sys

import numpy as np
from scipy.spatial import cKDTree

from bake_elevation import land_fraction
from make_grid import lonlat_to_xyz
from worldfile import read_world


def main(path):
    _, s = read_world(path)
    hyps, elev, rugg = s["HYPS"].astype(float), s["ELEV"].astype(float), s["RUGG"]
    area, pos = s["AREA"].astype(float), s["CPOS"].astype(float)
    tree = cKDTree(pos)
    ok = True

    def check(name, cond):
        nonlocal ok
        print(f"[{'PASS' if cond else 'FAIL'}] {name}")
        ok &= bool(cond)

    def cell_at(lon, lat):
        return tree.query(lonlat_to_xyz(np.array([lon]), np.array([lat])))[1][0]

    check("HYPS has 17 levels per cell", hyps.shape == (len(pos), 17))
    check("HYPS non-decreasing in every cell", np.all(np.diff(hyps, axis=1) >= 0))
    check("mean elevation lies within each cell's min..max",
          np.all((elev >= hyps[:, 0] - 1) & (elev <= hyps[:, -1] + 1)))
    check("ruggedness non-negative", np.all(rugg >= 0))

    land_now = (land_fraction(hyps, 0.0) * area).sum() / 1e6
    land_lgm = (land_fraction(hyps, -120.0) * area).sum() / 1e6
    check(f"present land area {land_now:.1f} M km^2 (Earth: ~149)", 144 < land_now < 154)
    check(f"glacial low stand adds land ({land_lgm - land_now:+.1f} M km^2 at -120 m)", land_lgm > land_now + 5)

    places = {
        "Doggerland (North Sea)": (3.0, 54.5),
        "Beringia (Bering Strait)": (-169.0, 65.5),
        "Sunda shelf (Java Sea)": (110.0, -5.0),
    }
    for name, (lon, lat) in places.items():
        c = cell_at(lon, lat)
        now, low = land_fraction(hyps[c:c + 1], 0.0)[0], land_fraction(hyps[c:c + 1], -120.0)[0]
        check(f"{name}: sea now ({now:.2f}), land at -120 m ({low:.2f})", now < 0.3 and low > 0.7)

    tibet = cell_at(88.0, 33.0)
    check(f"Tibetan plateau high (mean {elev[tibet]:.0f} m)", elev[tibet] > 4000)
    check(f"deep trenches present (deepest cell floor {hyps[:, 0].min():.0f} m)", hyps[:, 0].min() < -7000)

    pent = s["PENT"]
    pf = land_fraction(hyps[pent], -130.0)
    check(f"all pentagons fully ocean even at -130 m (max land fraction {pf.max():.2f})", np.all(pf == 0))
    return ok


if __name__ == "__main__":
    sys.exit(0 if main(sys.argv[1]) else 1)
