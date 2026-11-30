"""Bake soils, cell flags, resource deposits and wild species: SOIL, CFLG, RSRC, SPCM.

    SOIL  u8 x 2   soil class, fertility (0-255)
    CFLG  u32      cell flags (bits below)
    RSRC  u32 x 3  sparse deposits: (cell, resource id, abundance 1-3)
    SPCM  u64      bitmask of wild species present (bit = index in curated.SPECIES)

Soils are derived from the world's own climate, terrain and rivers (no soil
map), so the same rules work for generated worlds: floodplains, volcanic
soils, black earths, podzols, desert soils, leached tropical soils and so on,
each with a fertility. Climate is the Late Holocene snapshot.

Cell flags:
    bit 0  FAULT       within 150 km of a plate boundary, or inside a PB2002 deforming
                       zone (orogen) such as Iran, the Alps or the Himalaya (Bird 2003)
    bit 1  VOLCANO     within 60 km of a curated Holocene volcano
    bit 2  RIVER_SHIFT large, flat, low alluvial plain where rivers change course: cells on a
                       river carrying >= 500 m^3/s in dry lands (plus flat low neighbours)
                       or >= 2000 m^3/s anywhere (Late Holocene climate); also alluvial soil
    bit 3  INLAND      below sea level but not connected to the ocean (Caspian,
                       Dead Sea, Qattara, Turpan): never flooded by the global sea level
    bit 4  ICE_TODAY   covered by ice today (permanent ice caps)

Deposits and species come from curated.py. Species are placed inside their
native-range boxes where the Early Holocene climate and terrain fit.

Usage:
    python bake_features.py world_f77.s8w data/PB2002_steps.json world_f77.s8w --orogens data/PB2002_orogens.json
"""

from __future__ import annotations

import argparse
import json
import time
from collections import deque

import numpy as np
from scipy.spatial import cKDTree

import curated
from bake_climate import biotemperature, discharge_m3s, runoff_mm
from bake_elevation import land_fraction
from make_grid import lonlat_to_xyz, xyz_to_lonlat
from worldfile import Section, read_world, update_world

R_EARTH = 6371.0088
FAULT, VOLCANO, RIVER_SHIFT, INLAND, ICE_TODAY = 1, 2, 4, 8, 16
FLAG_NAMES = {0: "FAULT", 1: "VOLCANO", 2: "RIVER_SHIFT", 3: "INLAND", 4: "ICE_TODAY"}

SOILS = [  # id, name, fertility
    (0, "none (sea)", 0),
    (1, "alluvial (fluvisol)", 230),
    (2, "volcanic (andosol)", 210),
    (3, "black earth (chernozem / mollisol)", 220),
    (4, "temperate forest (luvisol / cambisol)", 160),
    (5, "subtropical humid (acrisol)", 110),
    (6, "boreal (podzol)", 70),
    (7, "tundra (cryosol)", 20),
    (8, "desert (aridisol)", 25),
    (9, "semi-arid (calcisol / kastanozem)", 90),
    (10, "tropical leached (ferralsol)", 60),
    (11, "tropical savanna (lixisol / vertisol)", 120),
    (12, "mountain (leptosol)", 40),
    (13, "ice cap", 0),
]
FERTILITY = np.array([f for _, _, f in SOILS])


def chord(km):
    return 2 * np.sin(km / R_EARTH / 2)


def snapshot(s, key_years, sec, year):
    years = s[key_years]
    k = int(np.argmin(np.abs(years - year)))
    return s[sec].reshape(len(years), -1)[k], k


def soils(s, lf0, lf_low, volcanic, ice_now, river_shift, q):
    t, _ = snapshot(s, "CYRS", "TMEA", -300)
    a, _ = snapshot(s, "CYRS", "TAMP", -300)
    p, _ = snapshot(s, "CYRS", "PANN", -300)
    t, a, p = t / 100.0, a / 100.0, p.astype(float)
    pet = 58.93 * biotemperature(t, a)
    ai = np.where(pet > 0, p / np.maximum(pet, 1e-9), 9.9)          # aridity index
    elev, rugg = s["ELEV"].astype(float), s["RUGG"].astype(float)

    cls = np.full(len(t), 4)                                          # temperate forest by default
    cls[(t >= 14) & (p > 1000)] = 5
    steppe = (ai >= 0.5) & (ai < 0.9) | (ai >= 0.9) & (ai < 1.25) & (a >= 12)   # incl. continental forest-steppe
    cls[steppe & (t >= 0) & (t <= 18)] = 3
    cls[(t > 18) & (p <= 1500)] = 11
    cls[(t > 20) & (p > 1500)] = 10
    cls[(t < 3) & (ai >= 0.5)] = 6
    cls[(ai >= 0.2) & (ai < 0.5)] = 9
    cls[ai < 0.2] = 8
    cls[t < -6] = 7
    cls[volcanic & (p > 400) & (t > -2)] = 2
    cls[((q >= 3000) & (rugg < 40) & (elev < 300) | river_shift) & (t > -2)] = 1
    cls[(rugg > 450) | (elev > 3500)] = 12
    cls[ice_now] = 13
    cls[lf_low < 0.05] = 0
    return cls.astype(np.uint8), FERTILITY[cls].astype(np.uint8)


def inland_depressions(nbrs, lf0, hyps):
    """Water cells (land fraction < 0.5 at today's sea level) not connected to the open ocean.
    Partly-land cells (< 0.95 land) let water through, so narrow straits stay open."""
    n = len(lf0)
    passable = lf0 < 0.95
    # seed from the world ocean only: the largest connected group of cells that are
    # entirely well below sea level (deep inland basins like the Caspian form their own groups)
    deep = hyps[:, -1] < -50
    comp = np.full(n, -1)
    sizes = []
    for start in np.where(deep)[0]:
        if comp[start] >= 0:
            continue
        cid, size = len(sizes), 0
        comp[start] = cid
        stack = [start]
        while stack:
            c = stack.pop()
            size += 1
            for u in nbrs[c]:
                if u >= 0 and deep[u] and comp[u] < 0:
                    comp[u] = cid
                    stack.append(u)
        sizes.append(size)
    seeds = np.where(comp == int(np.argmax(sizes)))[0]
    reached = np.zeros(n, dtype=bool)
    reached[seeds] = True
    q = deque(seeds.tolist())
    while q:
        c = q.popleft()
        for u in nbrs[c]:
            if u >= 0 and not reached[u] and passable[u]:
                reached[u] = True
                q.append(u)
    return (lf0 < 0.5) & ~reached


def bake(world_in, plates_json, world_out, orogens_json=None):
    t0 = time.time()
    _, s = read_world(world_in)
    pos = s["CPOS"].astype(np.float64)
    n = len(pos)
    lon, lat = xyz_to_lonlat(pos)
    tree = cKDTree(pos)
    hyps = s["HYPS"].astype(np.float64)
    lf0 = land_fraction(hyps, 0.0)
    lf_low = land_fraction(hyps, -130.0)
    has_ice = "ICEF" in s
    if has_ice:
        icef = s["ICEF"].reshape(len(s["ICYR"]), n) / 255.0
        ice_now = icef[-1] >= 0.5
    else:
        icef, ice_now = None, np.zeros(n, dtype=bool)

    # ---- flags
    flags = np.zeros(n, dtype=np.uint32)
    steps = json.load(open(plates_json))["features"]
    pts = []
    for f in steps:
        pr = f["properties"]
        pts.append((pr["STARTLONG"], pr["STARTLAT"]))
        pts.append((pr["FINALLONG"], pr["FINALLAT"]))
        pts.append((0.5 * (pr["STARTLONG"] + pr["FINALLONG"]) if abs(pr["STARTLONG"] - pr["FINALLONG"]) < 180
                    else pr["STARTLONG"], 0.5 * (pr["STARTLAT"] + pr["FINALLAT"])))
    pts = np.array(pts)
    d, _ = cKDTree(lonlat_to_xyz(pts[:, 0], pts[:, 1])).query(pos, workers=-1)
    flags[d < chord(150)] |= FAULT
    if orogens_json:
        from matplotlib.path import Path
        for f in json.load(open(orogens_json))["features"]:
            g = f["geometry"]
            polys = g["coordinates"] if g["type"] == "MultiPolygon" else [g["coordinates"]]
            for poly in polys:
                ring = np.asarray(poly[0])[:, :2]
                inside = Path(ring).contains_points(np.stack([lon, lat], axis=1))
                flags[inside] |= FAULT

    vxyz = lonlat_to_xyz(np.array([v[1] for v in curated.VOLCANOES]), np.array([v[2] for v in curated.VOLCANOES]))
    volcano_cells = set()
    for i, hit in enumerate(tree.query_ball_point(vxyz, chord(60))):
        volcano_cells.update(hit)
        volcano_cells.add(int(tree.query(vxyz[i])[1]))
    flags[list(volcano_cells)] |= VOLCANO
    vd, _ = cKDTree(vxyz).query(pos)
    volcanic = vd < chord(120)

    rugg, elev = s["RUGG"].astype(float), s["ELEV"].astype(float)
    # discharge (not catchment area) decides where real rivers build floodplains,
    # so dry desert catchments don't count
    t_lh, _ = snapshot(s, "CYRS", "TMEA", -300)
    a_lh, _ = snapshot(s, "CYRS", "TAMP", -300)
    p_lh, _ = snapshot(s, "CYRS", "PANN", -300)
    q = discharge_m3s(runoff_mm(t_lh / 100.0, a_lh / 100.0, p_lh.astype(float)),
                      s["AREA"].astype(float) * lf0, s["DOWN"], s["TOPO"])
    pet = 58.93 * biotemperature(t_lh / 100.0, a_lh / 100.0)
    dry = p_lh.astype(float) < 0.65 * pet                       # arid to dry sub-humid
    flat_low = (rugg < 120) & (elev < 300) & (lf0 >= 0.5)
    # In dry lands a modest river builds a wide, shifting irrigable plain (Nile,
    # Mesopotamia, Indus, Yellow River, Amu Darya); in humid lands only big rivers do.
    plain = flat_low & ((q >= 500) & dry | (q >= 2000))
    ring = np.zeros(n, dtype=bool)
    for c in np.where(plain & dry)[0]:
        nb = s["NBRS"][c]
        ring[nb[nb >= 0]] = True
    river_shift = plain | (ring & flat_low & dry)
    flags[river_shift] |= RIVER_SHIFT
    inland = inland_depressions(s["NBRS"], lf0, hyps)
    flags[inland] |= INLAND
    flags[ice_now] |= ICE_TODAY

    # ---- soils
    soil_cls, soil_fert = soils(s, lf0, lf_low, volcanic, ice_now, river_shift, q)

    # ---- deposits
    landish = lf0 >= 0.3
    land_tree = cKDTree(pos[landish])
    land_idx = np.where(landish)[0]
    best = {}
    deposits_meta = []
    for res, sites in curated.RESOURCES.items():
        rid = curated.RESOURCE_IDS[res]
        for site, slon, slat, ab in sites:
            xyz = lonlat_to_xyz(np.array([slon]), np.array([slat]))[0]
            dd, j = land_tree.query(xyz)
            c = int(land_idx[j]) if dd < chord(150) else int(tree.query(xyz)[1])
            best[(c, rid)] = max(best.get((c, rid), 0), ab)
            deposits_meta.append({"site": site, "resource": res, "cell": c, "abundance": ab})
    rsrc = np.array([(c, r, a) for (c, r), a in sorted(best.items())], dtype=np.uint32)

    # ---- wild species
    t_eh, _ = snapshot(s, "CYRS", "TMEA", -8063)
    p_eh, _ = snapshot(s, "CYRS", "PANN", -8063)
    t_eh, p_eh = t_eh / 100.0, p_eh.astype(float)
    if "SLVL" in s:
        k8 = int(np.argmin(np.abs(s["SLYR"] - (-8000))))
        lf_eh = land_fraction(hyps, float(s["SLVL"][k8]))
        ice_eh = icef[int(np.argmin(np.abs(s["ICYR"] - (-8000))))] >= 0.5 if has_ice else np.zeros(n, bool)
    else:
        lf_eh, ice_eh = lf0, np.zeros(n, bool)
    habitable = (lf_eh >= 0.5) & ~ice_eh
    spcm = np.zeros(n, dtype=np.uint64)
    species_meta = []
    for bit, (key, wild, becomes, kind, boxes, env) in enumerate(curated.SPECIES):
        inside = np.zeros(n, dtype=bool)
        for lo0, lo1, la0, la1 in boxes:
            inside |= (lon >= lo0) & (lon <= lo1) & (lat >= la0) & (lat <= la1)
        ok = inside & habitable
        if "t" in env:
            ok &= (t_eh >= env["t"][0]) & (t_eh <= env["t"][1])
        if "p" in env:
            ok &= (p_eh >= env["p"][0]) & (p_eh <= env["p"][1])
        if "elev" in env:
            ok &= (elev >= env["elev"][0]) & (elev <= env["elev"][1])
        spcm[ok] |= np.uint64(1) << np.uint64(bit)
        species_meta.append({"bit": bit, "key": key, "wild": wild, "becomes": becomes, "kind": kind,
                             "cells": int(ok.sum())})

    update_world(world_in, world_out, [
        Section("SOIL", np.stack([soil_cls, soil_fert], axis=1)),
        Section("CFLG", flags),
        Section("RSRC", rsrc),
        Section("SPCM", spcm),
    ], {
        "soils": {"classes": [{"id": i, "name": nm, "fertility": f} for i, nm, f in SOILS],
                  "method": "derived from Late Holocene climate (aridity index, temperature, rainfall), "
                            "terrain, catchment area and distance to volcanoes"},
        "cell_flags": {str(1 << b): nm for b, nm in FLAG_NAMES.items()},
        "faults_source": "PB2002 plate boundaries (Bird 2003), github.com/fraxen/tectonicplates, ODC-By 1.0",
        "resources": {"ids": curated.RESOURCE_IDS, "deposits": deposits_meta},
        "species": species_meta,
    })
    print(f"  soils: {np.bincount(soil_cls, minlength=len(SOILS)).tolist()}")
    print(f"  flags: fault {int((flags & FAULT > 0).sum())}, volcano {int((flags & VOLCANO > 0).sum())}, "
          f"river-shift {int((flags & RIVER_SHIFT > 0).sum())}, inland {int((flags & INLAND > 0).sum())}, "
          f"ice today {int((flags & ICE_TODAY > 0).sum())}")
    print(f"  deposits: {len(deposits_meta)} sites in {len(rsrc)} cell entries; species: "
          f"{sum(1 for x in species_meta if x['cells'] > 0)}/{len(species_meta)} placed")
    print(f"wrote {world_out} ({time.time() - t0:.1f}s)")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("world_in")
    ap.add_argument("plates_json", help="PB2002_steps.json")
    ap.add_argument("world_out")
    ap.add_argument("--orogens", default=None, help="PB2002_orogens.json (deforming zones count as fault zones)")
    a = ap.parse_args()
    bake(a.world_in, a.plates_json, a.world_out, a.orogens)


if __name__ == "__main__":
    main()
