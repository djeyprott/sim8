"""Render soils, fertility, wild species, hazards and deposits to PNG.
Usage: python preview_features.py world_f77.s8w world_f77_features.png"""

import json
import sys

import numpy as np
from scipy.spatial import cKDTree

import curated
from bake_elevation import land_fraction
from make_grid import lonlat_to_xyz, xyz_to_lonlat
from worldfile import read_world


def main(path, out, res=0.25):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.colors import ListedColormap

    _, s = read_world(path)
    meta = json.loads(s["META"])
    pos = s["CPOS"].astype(float)
    clon, clat = xyz_to_lonlat(pos)
    sea = land_fraction(s["HYPS"], 0.0) < 0.5
    lon = np.arange(-180 + res / 2, 180, res)
    lat = np.arange(85 - res / 2, -60, -res)
    LON, LAT = np.meshgrid(lon, lat)
    _, idx = cKDTree(pos).query(lonlat_to_xyz(LON.ravel(), LAT.ravel()))
    idx = idx.reshape(LON.shape)
    ext = (-180, 180, -60, 85)
    soil, fert = s["SOIL"][:, 0].astype(int), s["SOIL"][:, 1].astype(float)
    flags, spcm = s["CFLG"], s["SPCM"]

    fig, axes = plt.subplots(2, 2, figsize=(20, 12))
    classes = meta["soils"]["classes"]
    colors = ["#dbe9f4", "#2e7d32", "#6d4c41", "#212121", "#8bc34a", "#cddc39", "#80cbc4", "#b0bec5",
              "#f5deb3", "#d7b377", "#c0392b", "#e67e22", "#9e9e9e", "#ffffff"]
    ax = axes[0, 0]
    ax.imshow(soil[idx], extent=ext, cmap=ListedColormap(colors), vmin=-0.5, vmax=len(colors) - 0.5,
              interpolation="nearest")
    handles = [plt.Rectangle((0, 0), 1, 1, color=colors[c["id"]]) for c in classes[1:]]
    ax.legend(handles, [f"{c['name']} ({c['fertility']})" for c in classes[1:]], loc="lower left", fontsize=7,
              ncol=2, framealpha=0.9)
    ax.set_title("Soil classes (fertility 0-255)")

    ax = axes[0, 1]
    h = ax.imshow(np.ma.masked_where(sea[idx], fert[idx]), extent=ext, cmap="YlGn", vmin=0, vmax=240)
    fig.colorbar(h, ax=ax, shrink=0.7)
    ax.set_title("Soil fertility")

    ax = axes[1, 0]
    plants = [i for i, sp in enumerate(curated.SPECIES) if sp[3] == "plant"]
    count = np.zeros(len(pos))
    for b in plants:
        count += (spcm >> np.uint64(b)) & np.uint64(1)
    h = ax.imshow(np.ma.masked_where(sea[idx], count[idx]), extent=ext, cmap="viridis", vmin=0, vmax=6)
    fig.colorbar(h, ax=ax, shrink=0.7)
    ax.set_title("Wild ancestors of crops per cell (Early Holocene ranges)")

    ax = axes[1, 1]
    base = np.where(sea, 0, 1)
    base = np.where((flags & 1) & ~sea, 2, base)
    base = np.where(flags & 8, 3, base)
    ax.imshow(base[idx], extent=ext, cmap=ListedColormap(["#dbe9f4", "#efe9dc", "#f4c7c3", "#4a90c2"]),
              vmin=-0.5, vmax=3.5, interpolation="nearest")
    v = np.array([(x[1], x[2]) for x in curated.VOLCANOES])
    ax.scatter(v[:, 0], v[:, 1], marker="^", s=30, c="#b71c1c", label="volcano")
    markers = {"copper": ("#d35400", "o"), "tin": ("#7f8c8d", "s"), "iron": ("#34495e", "D"),
               "gold": ("#f1c40f", "*"), "silver": ("#bdc3c7", "*"), "salt": ("#ecf0f1", "h"),
               "obsidian": ("#000000", "v")}
    for res_name, sites in curated.RESOURCES.items():
        c, m = markers.get(res_name, ("#8e44ad", "P"))
        ax.scatter([x[1] for x in sites], [x[2] for x in sites], marker=m, s=28, c=c, edgecolors="k",
                   linewidths=0.4, label=res_name)
    ax.legend(loc="lower left", fontsize=7, ncol=3, framealpha=0.9)
    ax.set_title("Fault zones (pink), inland depressions (blue), volcanoes and deposits")
    for a in axes.ravel():
        a.set_xlim(-180, 180); a.set_ylim(-60, 85)
    fig.tight_layout()
    fig.savefig(out, dpi=85)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
