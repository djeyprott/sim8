"""Render a world file's river network to PNG.
Usage: python preview_rivers.py world_f77.s8w world_f77_rivers.png [--region lon0 lon1 lat0 lat1]"""

import argparse

import numpy as np
from scipy.spatial import cKDTree

from bake_elevation import land_fraction
from make_grid import lonlat_to_xyz, xyz_to_lonlat
from worldfile import read_world


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("world")
    ap.add_argument("out")
    ap.add_argument("--region", nargs=4, type=float, default=(-180, 180, -60, 85))
    ap.add_argument("--min-area", type=float, default=20000, help="km^2 catchment to draw")
    args = ap.parse_args()

    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.collections import LineCollection
    from matplotlib.colors import ListedColormap

    _, s = read_world(args.world)
    pos = s["CPOS"].astype(float)
    lon, lat = xyz_to_lonlat(pos)
    down, upar = s["DOWN"], s["UPAR"].astype(float)
    now = land_fraction(s["HYPS"], 0.0)
    low = land_fraction(s["HYPS"], -130.0)

    lo0, lo1, la0, la1 = args.region
    res = max((lo1 - lo0) / 1800, 0.05)
    gl = np.arange(lo0 + res / 2, lo1, res)
    gt = np.arange(la1 - res / 2, la0, -res)
    LON, LAT = np.meshgrid(gl, gt)
    _, idx = cKDTree(pos).query(lonlat_to_xyz(LON.ravel(), LAT.ravel()))
    idx = idx.reshape(LON.shape)
    state = np.where(now >= 0.5, 2, np.where(low >= 0.5, 1, 0))

    segs, widths, colors = [], [], []
    for c in np.where((down >= 0) & (upar >= args.min_area))[0]:
        d = down[c]
        if abs(lon[c] - lon[d]) > 180:
            continue
        segs.append([(lon[c], lat[c]), (lon[d], lat[d])])
        widths.append(0.3 + 1.1 * np.log10(upar[c] / args.min_area + 1) ** 1.3)
        colors.append("#1f4e8c" if now[c] >= 0.5 else "#6fa8dc")

    fig, ax = plt.subplots(figsize=(16, 16 * (la1 - la0) / (lo1 - lo0) + 0.8))
    ax.imshow(state[idx], extent=(lo0, lo1, la0, la1), interpolation="nearest",
              cmap=ListedColormap(["#eef4fa", "#f3e2c6", "#d9e4c8"]), vmin=0, vmax=2)
    ax.add_collection(LineCollection(segs, linewidths=widths, colors=colors, capstyle="round"))
    meta_sinks = [k for k in ("Caspian Sea",)]
    ax.set_xlim(lo0, lo1); ax.set_ylim(la0, la1); ax.set_aspect("equal")
    ax.set_title(f"Rivers with catchment >= {args.min_area:,.0f} km² (dark: on today's land; light: across "
                 f"glacial shelves). Beige = land only at low sea level.")
    fig.tight_layout()
    fig.savefig(args.out, dpi=110)


if __name__ == "__main__":
    main()
