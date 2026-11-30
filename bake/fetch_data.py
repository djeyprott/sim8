"""Download the source datasets the baking tools use.

Elevation: ETOPO 2022 ice surface (NOAA NCEI), every 4th point of the 60
arc-second grid (4 arc-minutes, ~58 MB), from NOAA's ERDDAP server.
Cite: NOAA National Centers for Environmental Information. 2022: ETOPO 2022
15 Arc-Second Global Relief Model. DOI: 10.25921/fd45-gt74.

River lines: Natural Earth 1:10m rivers and lake centre-lines (public domain,
naturalearthdata.com), used to burn mapped rivers into the flow-routing surface.

Climate: PaleoClim (Brown et al. 2018, Scientific Data 5:180254, CC BY 4.0;
paleoclim.org) at 10 arc-minutes: Younger Dryas, Early, Mid and Late Holocene,
plus present day from CHELSA (Karger et al. 2017).

Fallback elevation (--fallback): ETOPO1 ice surface at 10 arc-minutes from the
Fatiando project (github.com/fatiando-data/earth-topography-10arcmin).

Usage: python fetch_data.py [--dest DIR] [--fallback] [--no-climate]
"""

from __future__ import annotations

import argparse
import pathlib
import time
import urllib.request

ETOPO2022_4MIN = (
    "https://oceanwatch.pifsc.noaa.gov/erddap/griddap/ETOPO_2022_v1_60s.nc?z"
    "%5B(-89.99166666666666):4:(89.99166666666667)%5D"
    "%5B(0.008333333333325754):4:(359.9916666666667)%5D"
)
NE_RIVERS = ("https://raw.githubusercontent.com/nvkelso/natural-earth-vector/master/geojson/"
             "ne_10m_rivers_lake_centerlines.geojson")
PALEOCLIM = "http://sdmtoolbox.org/paleoclim.org/data/"

ELEVATION = {"etopo2022_4arcmin.nc": ETOPO2022_4MIN}
RIVERS = {"ne_10m_rivers_lake_centerlines.geojson": NE_RIVERS}
CLIMATE = {
    "YDS_v1_10m.zip": PALEOCLIM + "YDS/YDS_v1_10m.zip",
    "EH_v1_10m.zip": PALEOCLIM + "EH/EH_v1_10m.zip",
    "MH_v1_10m.zip": PALEOCLIM + "MH/MH_v1_10m.zip",
    "LH_v1_10m.zip": PALEOCLIM + "LH/LH_v1_10m.zip",
    "CHELSA_cur_V1_2B_r10m.zip": PALEOCLIM + "chelsa_cur/CHELSA_cur_V1_2B_r10m.zip",
}
FALLBACK_ELEVATION = {
    "earth-topography-10arcmin.nc":
        "https://github.com/fatiando-data/earth-topography-10arcmin/releases/download/v1/earth-topography-10arcmin.nc",
}


def download(url, dest: pathlib.Path, tries=3):
    tmp = dest.with_name(dest.name + ".part")
    for attempt in range(1, tries + 1):
        try:
            req = urllib.request.Request(url, headers={"User-Agent": "sim8-bake/1.0"})
            with urllib.request.urlopen(req, timeout=300) as r, open(tmp, "wb") as f:
                while chunk := r.read(1 << 20):
                    f.write(chunk)
            if tmp.stat().st_size < 1000:
                raise RuntimeError(f"suspiciously small download ({tmp.stat().st_size} bytes)")
            tmp.replace(dest)
            return
        except Exception as e:                      # network hiccups: retry
            print(f"  attempt {attempt} failed: {e}")
            if attempt == tries:
                raise
            time.sleep(5 * attempt)


def fetch(dest_dir, fallback=False, climate=True):
    dest_dir = pathlib.Path(dest_dir)
    dest_dir.mkdir(parents=True, exist_ok=True)
    files = dict(FALLBACK_ELEVATION if fallback else ELEVATION)
    files.update(RIVERS)
    if climate:
        files.update(CLIMATE)
    for name, url in files.items():
        dest = dest_dir / name
        if dest.exists():
            print(f"have {dest}")
            continue
        print(f"downloading {name} ...", flush=True)
        download(url, dest)
        print(f"  wrote {dest} ({dest.stat().st_size:,} bytes)")
    return dest_dir


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dest", default=str(pathlib.Path(__file__).parent / "data"))
    ap.add_argument("--fallback", action="store_true", help="10 arc-minute elevation instead of ETOPO 2022")
    ap.add_argument("--no-climate", action="store_true", help="skip the PaleoClim climate files")
    a = ap.parse_args()
    fetch(a.dest, fallback=a.fallback, climate=not a.no_climate)
