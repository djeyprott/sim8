"""Checks soils, flags, deposits and wild species.  Usage: python test_features.py world_f77.s8w"""

import json
import sys

import numpy as np
from scipy.spatial import cKDTree

import curated
from make_grid import lonlat_to_xyz
from worldfile import read_world


def main(path):
    _, s = read_world(path)
    meta = json.loads(s["META"])
    tree = cKDTree(s["CPOS"].astype(float))
    soil, fert = s["SOIL"][:, 0], s["SOIL"][:, 1]
    flags, spcm = s["CFLG"], s["SPCM"]
    names = {c["id"]: c["name"] for c in meta["soils"]["classes"]}
    bit = {k: i for i, (k, *_rest) in enumerate(curated.SPECIES)}
    ok = True

    def check(name, cond):
        nonlocal ok
        print(f"[{'PASS' if cond else 'FAIL'}] {name}")
        ok &= bool(cond)

    def cell(lon, lat):
        return tree.query(lonlat_to_xyz(np.array([lon]), np.array([lat])))[1][0]

    def has(c, key):
        return bool(int(spcm[c]) >> bit[key] & 1)

    soil_cases = [("Nile valley", 31.2, 26.5, {1}), ("Black-earth belt (Voronezh)", 40, 51, {3}), ("Finland", 27, 64, {6}),
                  ("Sahara", 15, 25, {8}), ("Amazon", -60, -3, {10, 1}), ("Siberian tundra", 130, 70, {7}),
                  ("Java (volcanic)", 110.4, -7.6, {2}), ("Tibet", 88, 33, {12}), ("Greenland", -40, 75, {13})]
    for name, lon, lat, want in soil_cases:
        c = cell(lon, lat)
        check(f"soil: {name} is {names[int(soil[c])]} (fertility {int(fert[c])})", int(soil[c]) in want)

    flag_cases = [("Japan fault zone", 138, 36, 1, True), ("North Anatolian fault", 36, 40.8, 1, True), ("Zagros / Iran deforming zone", 52, 32, 1, True),
                  ("Moscow no fault", 37.6, 55.75, 1, False), ("Vesuvius volcano", 14.43, 40.82, 2, True),
                  ("Yellow River plain shifts course", 116, 36, 4, True), ("Mesopotamia shifts course", 46, 32, 4, True), ("Mesopotamia alluvial soil", 46, 32, None, True),
                  ("Caspian is an inland depression", 51, 42, 8, True), ("Black Sea is open sea", 34, 43, 8, False),
                  ("Greenland ice today", -40, 75, 16, True)]
    for name, lon, lat, b, want in flag_cases:
        c = cell(lon, lat)
        got = int(soil[c]) == 1 if b is None else bool(flags[c] & b)
        check(f"flag: {name}", got == want)

    sp_cases = [("wheat", 39, 37, True), ("wheat", -60, -3, False), ("maize", -100, 18.3, True),
                ("rice", 116, 30, True), ("millet", 112, 35.5, True), ("potato", -70, -15.5, True),
                ("horse", 50, 48, True), ("llama & alpaca", -70, -15.5, True), ("chicken", 100, 15, True),
                ("aurochs", -95, 40, False), ("dog", -95, 40, True), ("sorghum", 32, 14, True)]
    for key, lon, lat, want in sp_cases:
        check(f"species: {key} {'present' if want else 'absent'} at ({lon}, {lat})", has(cell(lon, lat), key) == want)
    check("every curated species is placed somewhere", all(x["cells"] > 0 for x in meta["species"]))

    rs = s["RSRC"]
    n_sites = sum(len(v) for v in curated.RESOURCES.values())
    check(f"{len(rs)} deposit entries for {n_sites} curated sites, all on valid cells",
          len(rs) > 0 and rs[:, 0].max() < len(soil) and set(rs[:, 1]) == set(curated.RESOURCE_IDS.values()))
    tin = curated.RESOURCE_IDS["tin"]
    tin_cells = set(rs[rs[:, 1] == tin, 0].tolist())
    check("tin is rare (Bronze Age trade driver): fewer tin cells than copper cells",
          len(tin_cells) < (rs[:, 1] == curated.RESOURCE_IDS["copper"]).sum())
    return ok


if __name__ == "__main__":
    sys.exit(0 if main(sys.argv[1]) else 1)
