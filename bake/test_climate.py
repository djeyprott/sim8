"""Checks the climate sections of a world file.  Usage: python test_climate.py world_f77.s8w

Includes present-day river discharge (runoff routed down the baked rivers)
compared with observed mean discharge at the mouth. Observed values are
approximate long-term means (natural flow where dams changed it); tolerance is
a factor of 2. The Nile is expected to be too high: the model has no channel
evaporation losses, and the real Nile loses most of its water in the Sudd and
the desert.
"""

import sys

import numpy as np
from scipy.spatial import cKDTree

from bake_climate import discharge_m3s, runoff_mm
from bake_elevation import land_fraction
from make_grid import lonlat_to_xyz
from test_rivers import BASINS
from worldfile import read_world

# approximate observed mean discharge at the mouth, m^3/s
DISCHARGE = {
    "Amazon": 209000, "Congo": 41000, "Nile": 2800, "Mississippi": 16800, "Ob (Salekhard)": 12500,
    "Parana / La Plata": 18000, "Yenisei (Igarka)": 18000, "Lena (Kyusyur)": 16800, "Amur": 11400,
    "Yangtze": 30000, "Mackenzie": 9900, "Ganges-Brahmaputra": 38000, "Volga (into the Caspian)": 8000,
    "Zambezi": 3400, "Indus": 6600, "Murray-Darling": 770, "Tigris-Euphrates": 1750, "Orinoco": 33000,
    "Danube": 6500, "Mekong": 16000, "Yellow River": 2000, "Rhine": 2300,
}


def main(path):
    _, s = read_world(path)
    years = s["CYRS"]
    k, n = len(years), len(s["CPOS"])
    T = s["TMEA"].reshape(k, n) / 100.0
    A = s["TAMP"].reshape(k, n) / 100.0
    P = s["PANN"].reshape(k, n).astype(float)
    pos = s["CPOS"].astype(float)
    tree = cKDTree(pos)
    ok = True

    def check(name, cond):
        nonlocal ok
        print(f"[{'PASS' if cond else 'FAIL'}] {name}")
        ok &= bool(cond)

    def cell(lon, lat):
        return tree.query(lonlat_to_xyz(np.array([lon]), np.array([lat])))[1][0]

    check(f"{k} snapshots in increasing time order {list(years)}", k == 8 and np.all(np.diff(years) > 0))
    lgm, yds, mh = (int(np.where(years == y)[0][0]) for y in (-19050, -10350, -4313))
    check(f"temperatures within -80..40 C ({T.min():.0f}..{T.max():.0f}; ice-age ice sheets reach -70)", T.min() > -80 and T.max() < 40)
    check("amplitudes non-negative and below 40 C", A.min() >= 0 and A.max() < 40)
    check("precipitation within 0..12,000 mm", P.min() >= 0 and P.max() < 12000)

    sahara, congo, antarctica = cell(15, 25), cell(22, -1), cell(60, -80)
    denmark, mali = cell(10, 56), cell(-2, 20)
    check(f"Sahara today is desert ({P[-1, sahara]:.0f} mm)", P[-1, sahara] < 100)
    check(f"Congo basin hot and wet ({T[-1, congo]:.1f} C, {P[-1, congo]:.0f} mm)",
          T[-1, congo] > 20 and P[-1, congo] > 1400)
    check(f"Antarctic interior frozen ({T[-1, antarctica]:.1f} C)", T[-1, antarctica] < -30)
    d = T[yds, denmark] - T[-1, denmark]
    check(f"Younger Dryas cold in Denmark ({d:+.1f} C vs today)", d < -4)

    land = land_fraction(s["HYPS"], 0.0) * s["AREA"].astype(float)
    dT = ((T[yds] - T[-1]) * land).sum() / land.sum()
    check(f"Younger Dryas land average colder than today ({dT:+.1f} C)", dT < -1)
    dL = ((T[lgm] - T[-1]) * land).sum() / land.sum()
    check(f"Last Glacial Maximum colder still ({dL:+.1f} C vs today)", dL < dT - 1)
    check(f"southern Sahara wetter in the Mid Holocene ({P[mh, mali]:.0f} vs {P[-1, mali]:.0f} mm today)",
          P[mh, mali] > P[-1, mali])

    R = runoff_mm(T[-1], A[-1], P[-1])
    total = (R * land).sum() / 1e6
    check(f"global runoff {total:,.0f} km^3/yr (observed ~40,000)", 30000 < total < 50000)

    Q = discharge_m3s(R, land, s["DOWN"], s["TOPO"])
    U = s["UPAR"]
    lf = land_fraction(s["HYPS"], 0.0)
    radius = 2 * np.sin(250.0 / 6371.0 / 2)
    print(f"\n{'river':28s} {'baked':>9s} {'observed':>9s} {'ratio':>6s}   (m^3/s, present day)")
    within = 0
    for name, (lon, lat, _) in BASINS.items():
        near = [c for c in tree.query_ball_point(lonlat_to_xyz(np.array([lon]), np.array([lat]))[0], radius)
                if lf[c] >= 0.5]
        c = max(near, key=lambda c: U[c])
        r = Q[c] / DISCHARGE[name]
        good = 0.5 <= r <= 2.0
        within += good
        print(f"{name:28s} {Q[c]:9.0f} {DISCHARGE[name]:9d} {r:6.2f}{'' if good else '  <-- off'}")
    print()
    check(f"{within}/{len(DISCHARGE)} rivers within 0.5-2x of observed discharge", within >= len(DISCHARGE) - 4)

    if "FSUM" in s:   # when rivers flood: summer-fed (basin irrigation) or winter-fed (perennial canals)
        F = s["FSUM"] / 255.0

        def river(lon, lat):
            near = tree.query_ball_point(lonlat_to_xyz(np.array([lon]), np.array([lat]))[0], radius)
            return max(near, key=lambda c: U[c])
        nile, euph, tigr, ganges = river(31.2, 30.0), river(46.0, 31.0), river(44.4, 33.3), river(85.1, 25.6)
        check(f"the Nile is summer-fed ({F[nile]:.2f}), the Euphrates ({F[euph]:.2f}) and Tigris ({F[tigr]:.2f}) are not",
              F[nile] > 0.6 and F[euph] < 0.5 and F[tigr] < 0.5)
        check(f"the Ganges is summer-fed ({F[ganges]:.2f})", F[ganges] > 0.6)
    return ok


if __name__ == "__main__":
    sys.exit(0 if main(sys.argv[1]) else 1)
