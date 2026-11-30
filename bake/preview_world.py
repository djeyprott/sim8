"""Render a world file's elevation and glacial coastline to PNG.
Usage: python preview_world.py world_f77.s8w world_f77_elevation.png"""

import sys

import numpy as np
from scipy.spatial import cKDTree

from bake_elevation import land_fraction
from make_grid import lonlat_to_xyz
from worldfile import read_world


def main(path, out, sea_low=-120.0, res=0.2):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.colors import ListedColormap

    _, s = read_world(path)
    pos, hyps, elev = s["CPOS"].astype(float), s["HYPS"].astype(float), s["ELEV"].astype(float)
    lon = np.arange(-180 + res / 2, 180, res)
    lat = np.arange(90 - res / 2, -90, -res)
    LON, LAT = np.meshgrid(lon, lat)
    _, idx = cKDTree(pos).query(lonlat_to_xyz(LON.ravel(), LAT.ravel()))
    idx = idx.reshape(LON.shape)                     # nearest cell = the cell containing the pixel

    now = land_fraction(hyps, 0.0)
    low = land_fraction(hyps, sea_low)
    state = np.where(now >= 0.5, 2, np.where(low >= 0.5, 1, 0))   # 0 sea, 1 exposed at low stand, 2 land

    fig, axes = plt.subplots(2, 1, figsize=(14, 14))
    ext = (-180, 180, -90, 90)
    im = axes[0].imshow(elev[idx], extent=ext, cmap="terrain", vmin=-6000, vmax=6000)
    fig.colorbar(im, ax=axes[0], shrink=0.7, label="mean cell elevation (m)")
    axes[0].set_title(f"Mean elevation per cell ({len(pos):,} cells)")
    cmap = ListedColormap(["#cfe2f3", "#e69138", "#6a8f4e"])
    axes[1].imshow(state[idx], extent=ext, cmap=cmap, vmin=0, vmax=2, interpolation="nearest")
    axes[1].set_title(f"Land today (green) and extra land at {sea_low:.0f} m sea level (orange); "
                      "cells counted as land when at least half is above sea level")
    pent = s["PENT"]
    plon = np.degrees(np.arctan2(pos[pent, 1], pos[pent, 0]))
    plat = np.degrees(np.arcsin(pos[pent, 2]))
    for ax in axes:
        ax.scatter(plon, plat, s=40, c="#d1342f", edgecolors="white", zorder=3)
        ax.set_xlim(-180, 180); ax.set_ylim(-90, 90)
    fig.tight_layout()
    fig.savefig(out, dpi=100)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
