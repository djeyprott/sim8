"""Render regions, macro-regions, navigable rivers, passes and straits to PNG.
Usage: python preview_regions.py world_f77.s8w world_f77_regions.png"""

import json
import sys

import numpy as np
from scipy.spatial import cKDTree

from make_grid import lonlat_to_xyz, xyz_to_lonlat
from worldfile import read_world


def main(path, out, res=0.2):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from matplotlib.collections import LineCollection

    _, s = read_world(path)
    meta = json.loads(s["META"])
    pos = s["CPOS"].astype(float)
    clon, clat = xyz_to_lonlat(pos)
    rgid, rgmr = s["RGID"], s["RGMR"]
    lon = np.arange(-180 + res / 2, 180, res)
    lat = np.arange(85 - res / 2, -60, -res)
    LON, LAT = np.meshgrid(lon, lat)
    _, idx = cKDTree(pos).query(lonlat_to_xyz(LON.ravel(), LAT.ravel()))
    idx = idx.reshape(LON.shape)
    r = rgid[idx]
    m = np.where(r >= 0, rgmr[np.maximum(r, 0)], -1)

    rng = np.random.default_rng(3)
    pal = rng.uniform(0.45, 0.95, size=(int(rgid.max()) + 1, 3))
    img = np.where((r >= 0)[..., None], pal[np.maximum(r, 0)], np.array([0.86, 0.91, 0.96]))
    macro_edge = np.zeros(r.shape, bool)
    macro_edge[:, 1:] |= m[:, 1:] != m[:, :-1]
    macro_edge[1:, :] |= m[1:, :] != m[:-1, :]
    img[macro_edge & (m >= 0)] = (0.15, 0.15, 0.15)

    fig, ax = plt.subplots(figsize=(20, 9))
    ax.imshow(img, extent=(-180, 180, -60, 85), interpolation="nearest")
    eflg, edgc = s["EFLG"], s["EDGC"]
    segs = []
    for e in np.where(eflg & 2)[0]:
        a, b = edgc[e]
        if abs(clon[a] - clon[b]) < 180:
            segs.append([(clon[a], clat[a]), (clon[b], clat[b])])
    ax.add_collection(LineCollection(segs, colors="#1f4e8c", linewidths=1.6, label="navigable river"))
    for c in meta["crossings"]:
        cells = c["cells"]
        x, y = clon[cells].mean(), clat[cells].mean()
        if c["kind"] == "pass":
            ax.scatter(x, y, marker="^", s=50, c="k", zorder=3)
        else:
            ax.scatter(x, y, marker="x", s=50, c="#c0392b", zorder=3, linewidths=2)
    ax.set_xlim(-180, 180); ax.set_ylim(-60, 85)
    reg = meta["regions"]
    ax.set_title(f"{reg['count']} regions (colours), {reg['macro_count']} macro-regions (dark borders); "
                 "navigable rivers (blue), passes (black triangles), straits (red crosses)")
    fig.tight_layout()
    fig.savefig(out, dpi=90)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
