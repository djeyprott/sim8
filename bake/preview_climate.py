"""Render a world file's climate to PNG: present temperature and rainfall, Younger Dryas
cooling, Mid-Holocene rainfall change, and present-day river discharge.
Usage: python preview_climate.py world_f77.s8w world_f77_climate.png"""

import sys

import numpy as np
from scipy.spatial import cKDTree

from bake_climate import discharge_m3s, runoff_mm
from bake_elevation import land_fraction
from make_grid import lonlat_to_xyz, xyz_to_lonlat
from worldfile import read_world


def main(path, out, res=0.25):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.collections import LineCollection
    from matplotlib.colors import LogNorm, TwoSlopeNorm

    _, s = read_world(path)
    k, n = len(s["CYRS"]), len(s["CPOS"])
    T = s["TMEA"].reshape(k, n) / 100.0
    A = s["TAMP"].reshape(k, n) / 100.0
    P = s["PANN"].reshape(k, n).astype(float)
    pos = s["CPOS"].astype(float)
    lf = land_fraction(s["HYPS"], 0.0)
    sea = lf < 0.5

    lon = np.arange(-180 + res / 2, 180, res)
    lat = np.arange(85 - res / 2, -60, -res)
    LON, LAT = np.meshgrid(lon, lat)
    _, idx = cKDTree(pos).query(lonlat_to_xyz(LON.ravel(), LAT.ravel()))
    idx = idx.reshape(LON.shape)

    def img(v):
        return np.ma.masked_where(sea[idx], v[idx])

    fig, axes = plt.subplots(3, 2, figsize=(18, 16))
    ext = (-180, 180, -60, 85)
    panels = [
        (axes[0, 0], img(T[-1]), "Mean annual temperature today (C)", dict(cmap="RdYlBu_r", vmin=-30, vmax=30)),
        (axes[0, 1], img(P[-1]), "Annual precipitation today (mm)",
         dict(cmap="YlGnBu", norm=LogNorm(vmin=20, vmax=4000))),
        (axes[1, 0], img(T[0] - T[-1]), "Last Glacial Maximum minus today: temperature (C)",
         dict(cmap="RdBu_r", norm=TwoSlopeNorm(0, -15, 5))),
        (axes[1, 1], img(P[int(np.argmin(np.abs(s["CYRS"] + 4313)))] - P[-1]), "Mid Holocene minus today: precipitation (mm)",
         dict(cmap="BrBG", norm=TwoSlopeNorm(0, -400, 400))),
    ]
    for ax, im, title, kw in panels:
        h = ax.imshow(im, extent=ext, interpolation="nearest", **kw)
        fig.colorbar(h, ax=ax, shrink=0.8)
        ax.set_title(title)

    # discharge map
    land = lf * s["AREA"].astype(float)
    Q = discharge_m3s(runoff_mm(T[-1], A[-1], P[-1]), land, s["DOWN"], s["TOPO"])
    cl, ct = xyz_to_lonlat(pos)
    down = s["DOWN"]
    segs, widths = [], []
    for c in np.where((down >= 0) & (Q >= 100) & ~sea)[0]:
        d = down[c]
        if abs(cl[c] - cl[d]) > 180:
            continue
        segs.append([(cl[c], ct[c]), (cl[d], ct[d])])
        widths.append(0.25 + 0.9 * np.log10(Q[c] / 100 + 1) ** 1.4)
    ax = axes[2, 0]
    ax.imshow(np.ma.masked_where(~sea[idx], np.ones(idx.shape)), extent=ext, cmap="Blues", vmin=0, vmax=6)
    ax.add_collection(LineCollection(segs, linewidths=widths, colors="#1f4e8c"))
    ax.set_xlim(-180, 180); ax.set_ylim(-60, 85)
    ax.set_title("River discharge today (lines drawn for >= 100 m³/s; width ~ log discharge)")

    ax = axes[2, 1]
    w = land / land.sum()
    ax.plot(s["CYRS"], (T * w).sum(axis=1), "o-", color="#c0392b", label="mean land temperature (C)")
    ax2 = ax.twinx()
    ax2.plot(s["CYRS"], (P * w).sum(axis=1), "s--", color="#2e86c1", label="mean land precipitation (mm)")
    ax.set_xlabel("year (negative = BCE)")
    ax.set_title("Snapshots: land averages")
    ax.legend(loc="upper left"); ax2.legend(loc="lower right")
    for a in axes.ravel()[:5]:
        a.set_aspect("equal")
    fig.tight_layout()
    fig.savefig(out, dpi=90)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
