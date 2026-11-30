"""Render ice-sheet retreat and the sea-level curve to PNG.
Usage: python preview_ice.py world_f77.s8w world_f77_ice.png"""

import sys

import numpy as np
from scipy.spatial import cKDTree

from bake_elevation import land_fraction
from make_grid import lonlat_to_xyz
from worldfile import read_world


def main(path, out, res=0.3):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.colors import ListedColormap

    _, s = read_world(path)
    years, sl = s["ICYR"], s["SLVL"].astype(float)
    k, n = len(years), len(s["CPOS"])
    ice = s["ICEF"].reshape(k, n) / 255.0
    pos = s["CPOS"].astype(float)
    lon = np.arange(-180 + res / 2, 180, res)
    lat = np.arange(85 - res / 2, -60, -res)
    LON, LAT = np.meshgrid(lon, lat)
    _, idx = cKDTree(pos).query(lonlat_to_xyz(LON.ravel(), LAT.ravel()))
    idx = idx.reshape(LON.shape)

    picks = [int(np.argmin(np.abs(years - y))) for y in (-19000, -10000, -6000, 1800)]
    fig = plt.figure(figsize=(18, 15))
    cmap = ListedColormap(["#d6e6f2", "#e8e2cf", "#ffffff"])   # sea, land, ice
    for p, i in enumerate(picks):
        ax = fig.add_subplot(3, 2, p + 1)
        land = land_fraction(s["HYPS"], sl[i]) >= 0.5
        state = np.where(ice[i] >= 0.5, 2, np.where(land, 1, 0))
        ax.imshow(state[idx], extent=(-180, 180, -60, 85), cmap=cmap, vmin=0, vmax=2, interpolation="nearest")
        ax.set_title(f"{-years[i]} BCE" if years[i] < 0 else f"{years[i]} CE")
        ax.set_title(f"{abs(years[i])} {'BCE' if years[i] < 0 else 'CE'}: sea level {sl[i]:+.0f} m "
                     "(white = ice, beige = land)")
    ax = fig.add_subplot(3, 1, 3)
    ax.plot(years, sl, "o-", color="#1f4e8c")
    ax.set_xlabel("year (negative = BCE)")
    ax.set_ylabel("global sea level vs today (m)")
    ax.grid(alpha=0.3)
    ax2 = ax.twinx()
    area = s["AREA"].astype(float)
    ax2.plot(years, (ice * area).sum(axis=1) / 1e6, "s--", color="#888")
    ax2.set_ylabel("grounded ice (million km²)", color="#666")
    ax.set_title("Sea level and ice volume through the game")
    fig.tight_layout()
    fig.savefig(out, dpi=90)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
