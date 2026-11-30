"""Generate the sim8 geodesic hex grid and write its GRID/EDGE sections.

The grid is the dual of a class-I geodesic subdivision of an icosahedron:
cell centres are the subdivision's vertices, cell corners are the circumcentres
of its triangles. There are 10*f^2 + 2 cells, of which exactly 12 (the original
icosahedron vertices) are pentagons. The whole grid is rotated so those 12
pentagons sit as far from present-day land as possible.

Usage:
    python make_grid.py --frequency 77 --out grid_f77.s8w --preview grid_f77.png
"""

from __future__ import annotations

import argparse
import time

import numpy as np
from scipy.spatial import ConvexHull, cKDTree
from scipy.spatial.transform import Rotation

from worldfile import Section, json_section, write_world

EARTH_RADIUS_KM = 6371.0088
BAKER_VERSION = "make_grid 1.0"


# --------------------------------------------------------------------------
# Geometry helpers

def normalize(v):
    return v / np.linalg.norm(v, axis=-1, keepdims=True)


def arc(a, b):
    """Great-circle angle between unit vectors (rows)."""
    return 2.0 * np.arcsin(np.clip(np.linalg.norm(a - b, axis=-1) / 2.0, 0.0, 1.0))


def spherical_triangle_area(a, b, c):
    """Area (steradians) of spherical triangles, vectorised (Van Oosterom & Strackee)."""
    num = np.abs(np.einsum("ij,ij->i", a, np.cross(b, c)))
    den = 1.0 + np.einsum("ij,ij->i", a, b) + np.einsum("ij,ij->i", b, c) + np.einsum("ij,ij->i", c, a)
    return 2.0 * np.arctan2(num, den)


def lonlat_to_xyz(lon_deg, lat_deg):
    lon, lat = np.radians(lon_deg), np.radians(lat_deg)
    return np.stack([np.cos(lat) * np.cos(lon), np.cos(lat) * np.sin(lon), np.sin(lat)], axis=-1)


def xyz_to_lonlat(p):
    return np.degrees(np.arctan2(p[:, 1], p[:, 0])), np.degrees(np.arcsin(np.clip(p[:, 2], -1, 1)))


# --------------------------------------------------------------------------
# Subdivision

def icosahedron():
    phi = (1 + 5 ** 0.5) / 2
    v = np.array([[-1, phi, 0], [1, phi, 0], [-1, -phi, 0], [1, -phi, 0],
                  [0, -1, phi], [0, 1, phi], [0, -1, -phi], [0, 1, -phi],
                  [phi, 0, -1], [phi, 0, 1], [-phi, 0, -1], [-phi, 0, 1]], dtype=np.float64)
    v = normalize(v)
    faces = ConvexHull(v).simplices
    return v, faces


# Barycentric weights w are warped to atan(w*tan(a))/a before projecting onto the
# sphere. Plain linear-then-normalise makes cells near face centres about twice
# the area of cells near the pentagons; a ~ 0.8 evens them out to within ~13%.
WARP = 0.8


def subdivide(f, warp=WARP):
    """Return (vertices, triangles); vertices 0..11 are the icosahedron's (the pentagons)."""
    base, faces = icosahedron()
    index = {}
    verts = []

    def vid(weights):
        # weights: tuple of (base_vertex, integer weight); exact key for shared points
        key = tuple(sorted((b, w) for b, w in weights if w > 0))
        i = index.get(key)
        if i is None:
            w = np.array([w for _, w in key], dtype=np.float64) / f
            if warp > 0:
                w = np.arctan(w * np.tan(warp)) / warp
            p = sum(base[b] * wi for (b, _), wi in zip(key, w))
            i = len(verts)
            index[key] = i
            verts.append(p)
        return i

    for b in range(12):            # register pentagons first so they get ids 0..11
        vid(((b, f),))

    tris = []
    for A, B, C in faces:
        grid = {}
        for i in range(f + 1):
            for j in range(f + 1 - i):
                k = f - i - j
                grid[i, j] = vid(((A, k), (B, i), (C, j)))
        for i in range(f):
            for j in range(f - i):
                tris.append((grid[i, j], grid[i + 1, j], grid[i, j + 1]))
                if i + j < f - 1:
                    tris.append((grid[i + 1, j], grid[i + 1, j + 1], grid[i, j + 1]))

    verts = normalize(np.array(verts))
    tris = np.array(tris, dtype=np.int64)
    # Orient every triangle counter-clockwise seen from outside.
    a, b, c = verts[tris[:, 0]], verts[tris[:, 1]], verts[tris[:, 2]]
    flip = np.einsum("ij,ij->i", np.cross(b - a, c - a), a) < 0
    tris[flip] = tris[flip][:, [0, 2, 1]]
    return verts, tris


def build_cells(verts, tris):
    """Neighbour and corner rings, CCW, per cell. Slot k's corner lies between neighbours k and k+1."""
    n = len(verts)
    incident = [[] for _ in range(n)]       # per vertex: list of (tri, next_a, next_b)
    for t, (a, b, c) in enumerate(tris):
        incident[a].append((t, b, c))
        incident[b].append((t, c, a))
        incident[c].append((t, a, b))

    nbrs = np.full((n, 6), -1, dtype=np.int32)
    corners = np.full((n, 6), -1, dtype=np.int32)
    for v in range(n):
        ring = incident[v]
        by_first = {a: (t, b) for t, a, b in ring}
        start = ring[0][1]
        cur = start
        for k in range(len(ring)):
            t, nxt = by_first[cur]
            nbrs[v, k] = cur
            corners[v, k] = t
            cur = nxt
        if cur != start:
            raise RuntimeError(f"open ring at vertex {v}")
    return nbrs, corners


def circumcentres(verts, tris):
    a, b, c = verts[tris[:, 0]], verts[tris[:, 1]], verts[tris[:, 2]]
    return normalize(np.cross(b - a, c - a))   # outward because triangles are CCW


def cell_areas(verts, corner_pos, corners):
    n = len(verts)
    area = np.zeros(n)
    sides = np.where(corners[:, 5] < 0, 5, 6)
    for k in range(6):
        k2 = np.where(k + 1 >= sides, 0, k + 1)
        valid = k < sides
        c1 = corner_pos[corners[np.arange(n), k]]
        c2 = corner_pos[corners[np.arange(n), k2]]
        area += np.where(valid, spherical_triangle_area(verts, c1, c2), 0.0)
    return area


def build_edges(nbrs, corners, verts, corner_pos):
    n = len(verts)
    sides = np.where(nbrs[:, 5] < 0, 5, 6)
    edge_of_slot = np.full((n, 6), -1, dtype=np.int32)
    pairs, border = [], []
    lookup = {}
    for v in range(n):
        s = sides[v]
        for k in range(s):
            u = int(nbrs[v, k])
            key = (min(v, u), max(v, u))
            e = lookup.get(key)
            if e is None:
                e = len(pairs)
                lookup[key] = e
                pairs.append(key)
                # the shared side runs between the corners on either side of slot k
                c_prev = corners[v, (k - 1) % s]
                c_this = corners[v, k]
                border.append((c_prev, c_this))
            edge_of_slot[v, k] = e
    pairs = np.array(pairs, dtype=np.int32)
    border = np.array(border)
    length = arc(verts[pairs[:, 0]], verts[pairs[:, 1]]) * EARTH_RADIUS_KM
    border_len = arc(corner_pos[border[:, 0]], corner_pos[border[:, 1]]) * EARTH_RADIUS_KM
    return pairs, length.astype(np.float32), border_len.astype(np.float32), edge_of_slot


# --------------------------------------------------------------------------
# Pentagon placement

# Shallow shelves that were dry at glacial sea levels. Only used when no
# elevation raster is given; with one, everything above -SHELF_DEPTH m counts as land.
SHELF_BOXES = {
    "Arctic shelves (Barents to East Siberian)": (20, 180, 66, 85),
    "Beringia / Chukchi": (-180, -155, 55, 75),
    "North Sea and Baltic": (-5, 30, 50, 66),
    "Sunda shelf": (95, 120, -9, 14),
    "Yellow and East China Seas": (117, 131, 24, 41),
    "Sahul shelf (Arafura, Carpentaria)": (122, 146, -18, -7),
    "Hudson Bay": (-95, -75, 51, 66),
    "Patagonian shelf": (-70, -55, -55, -38),
}
# Enclosed seas central to sea trade: always kept free of pentagons.
TRADE_SEA_BOXES = {
    "Mediterranean and Black Sea": (-6, 42, 30, 47),
    "Persian Gulf and Red Sea": (32, 57, 12, 31),
}
SHELF_DEPTH = 130.0   # m; a little below the ~120 m glacial low stand


def _boxes(LON, LAT, boxes):
    m = np.zeros(LON.shape, dtype=bool)
    for lo0, lo1, la0, la1 in boxes.values():
        m |= (LON >= lo0) & (LON <= lo1) & (LAT >= la0) & (LAT <= la1)
    return m


def land_tree(raster=None, step_deg=0.25):
    """KD-tree of points pentagons must avoid. Returns (tree, description)."""
    if raster is not None:
        from bake_elevation import load_raster
        lat, lon, z, desc = load_raster(raster)
        LON, LAT = np.meshgrid(lon, lat)
        from global_land_mask import globe
        # Coarse rasters smooth small islands away, so also keep present-day land.
        mask = (z > -SHELF_DEPTH) | globe.is_land(LAT, LON) | _boxes(LON, LAT, TRADE_SEA_BOXES)
        info = (f"elevation above -{SHELF_DEPTH:.0f} m from {desc}, present-day land "
                "(global-land-mask), and trade seas: " + ", ".join(TRADE_SEA_BOXES))
    else:
        from global_land_mask import globe
        lat = np.arange(-90 + step_deg / 2, 90, step_deg)
        lon = np.arange(-180 + step_deg / 2, 180, step_deg)
        LON, LAT = np.meshgrid(lon, lat)
        mask = globe.is_land(LAT, LON) | _boxes(LON, LAT, {**SHELF_BOXES, **TRADE_SEA_BOXES})
        info = ("present-day coastline (global-land-mask, 0.25 deg) plus boxes: "
                + ", ".join({**SHELF_BOXES, **TRADE_SEA_BOXES}))
    return cKDTree(lonlat_to_xyz(LON[mask], LAT[mask])), info


def pentagon_clearance(tree, pent_xyz_batch):
    """Min distance (km) from each rotation's 12 pentagons to land. pent_xyz_batch: (R, 12, 3)."""
    d, _ = tree.query(pent_xyz_batch.reshape(-1, 3))
    km = 2.0 * np.arcsin(np.clip(d / 2.0, 0, 1)) * EARTH_RADIUS_KM
    return km.reshape(pent_xyz_batch.shape[:2]).min(axis=1)


def best_rotation(pent, tree, n_random, seed):
    rng = np.random.default_rng(seed)
    rots = Rotation.random(n_random, random_state=rng)
    pts = np.einsum("rij,pj->rpi", rots.as_matrix(), pent)
    score = pentagon_clearance(tree, pts)
    top = np.argsort(score)[-16:]
    best_rot, best_score = rots[int(top[-1])], float(score[top[-1]])

    # Local refinement: hill-climb from the best few with shrinking perturbations.
    for idx in top:
        cur, cur_score = rots[int(idx)], float(score[idx])
        for sigma in (0.05, 0.02, 0.008, 0.003):
            for _ in range(8):
                kicks = Rotation.from_rotvec(rng.normal(scale=sigma, size=(64, 3)))
                cand = kicks * cur
                cpts = np.einsum("rij,pj->rpi", cand.as_matrix(), pent)
                cs = pentagon_clearance(tree, cpts)
                j = int(np.argmax(cs))
                if cs[j] > cur_score:
                    cur, cur_score = cand[j], float(cs[j])
        if cur_score > best_score:
            best_rot, best_score = cur, cur_score
    return best_rot, best_score


# --------------------------------------------------------------------------

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--frequency", type=int, default=77)
    ap.add_argument("--rotations", type=int, default=100000, help="random rotations to try")
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--out", default="grid.s8w")
    ap.add_argument("--preview", default=None, help="optional PNG preview")
    ap.add_argument("--land-raster", default=None,
                    help="elevation raster; pentagons then avoid everything above -130 m")
    args = ap.parse_args()
    f = args.frequency
    t0 = time.time()

    verts, tris = subdivide(f)
    n = len(verts)
    assert n == 10 * f * f + 2, n
    print(f"subdivided: {n} cells, {len(tris)} corners ({time.time() - t0:.1f}s)")

    tree, land_info = land_tree(args.land_raster)
    rot, clearance = best_rotation(verts[:12], tree, args.rotations, args.seed)
    print(f"rotation found: nearest land to any pentagon = {clearance:.0f} km ({time.time() - t0:.1f}s)")
    verts = normalize(rot.apply(verts))

    nbrs, corners = build_cells(verts, tris)
    corner_pos = circumcentres(verts, tris)
    area = cell_areas(verts, corner_pos, corners) * EARTH_RADIUS_KM ** 2
    pairs, length, border, edge_of_slot = build_edges(nbrs, corners, verts, corner_pos)
    pent = np.arange(12, dtype=np.uint32)
    d, _ = tree.query(verts[:12])
    pent_km = 2.0 * np.arcsin(np.clip(d / 2.0, 0, 1)) * EARTH_RADIUS_KM
    plon, plat = xyz_to_lonlat(verts[:12])
    print(f"topology built: {len(pairs)} edges ({time.time() - t0:.1f}s)")

    meta = {
        "world_type": "earth",          # "earth" or "generated"
        "world_seed": None,             # generator seed, for generated worlds
        "generator": BAKER_VERSION,
        "frequency": f,
        "cell_count": int(n),
        "corner_count": int(len(tris)),
        "edge_count": int(len(pairs)),
        "earth_radius_km": EARTH_RADIUS_KM,
        "rotation_xyzw": rot.as_quat().tolist(),
        "pentagon_min_land_distance_km": round(clearance, 1),
        "pentagons": [{"cell": i, "lon": round(float(plon[i]), 3), "lat": round(float(plat[i]), 3),
                       "nearest_avoided_km": round(float(pent_km[i]), 1)} for i in range(12)],
        "pentagon_avoidance": land_info,
        "cell_area_km2": {"min": float(area.min()), "mean": float(area.mean()), "max": float(area.max())},
        "seed": args.seed,
    }
    sections = [
        Section("CPOS", verts.astype(np.float32)),
        Section("AREA", area.astype(np.float32)),
        Section("NBRS", nbrs),
        Section("NEDG", edge_of_slot),
        Section("CCRN", corners.astype(np.int32)),
        Section("CORN", corner_pos.astype(np.float32)),
        Section("PENT", pent),
        Section("EDGC", pairs),
        Section("EDGL", length),
        Section("EDGB", border),
        json_section("META", meta),
    ]
    write_world(args.out, sections, frequency=f, cell_count=n,
                rotation_xyzw=tuple(rot.as_quat()), baker_version=BAKER_VERSION)
    print(f"wrote {args.out} ({time.time() - t0:.1f}s)")

    if args.preview:
        render_preview(args.preview, verts, area, f, clearance)
        print(f"wrote {args.preview}")


def render_preview(path, verts, area, f, clearance):
    import matplotlib
    matplotlib.use("Agg")
    import matplotlib.pyplot as plt
    from global_land_mask import globe

    lon, lat = xyz_to_lonlat(verts)
    land = globe.is_land(lat, lon)
    fig, (ax, ax2) = plt.subplots(2, 1, figsize=(14, 10), gridspec_kw={"height_ratios": [3, 1]})
    ax.scatter(lon[~land], lat[~land], s=1.6, c="#9fc5e8", linewidths=0)
    ax.scatter(lon[land], lat[land], s=1.6, c="#6a8f4e", linewidths=0)
    ax.scatter(lon[:12], lat[:12], s=60, c="#d1342f", edgecolors="white", zorder=3, label="pentagons")
    for i in range(12):
        ax.annotate(str(i), (lon[i], lat[i]), xytext=(4, 4), textcoords="offset points", fontsize=8)
    ax.set_xlim(-180, 180); ax.set_ylim(-90, 90); ax.set_aspect("equal")
    ax.set_title(f"Geodesic grid f={f}: {len(verts):,} cells, {land.sum():,} land at cell centres; "
                 f"nearest land to a pentagon: {clearance:.0f} km")
    ax.legend(loc="lower left")
    ax2.hist(area, bins=80, color="#555")
    ax2.set_xlabel("cell area (km²)"); ax2.set_ylabel("cells")
    ax2.set_title(f"area min {area.min():,.0f} / mean {area.mean():,.0f} / max {area.max():,.0f} km²")
    fig.tight_layout()
    fig.savefig(path, dpi=110)


if __name__ == "__main__":
    main()
