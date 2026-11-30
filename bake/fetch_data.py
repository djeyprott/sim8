"""Download the source datasets the baking tools use into bake/data/.

Elevation, preferred: ETOPO 2022 (NOAA NCEI, ice surface), thinned to every 4th
point of the 60 arc-second grid (4 arc-minutes, ~58 MB), served by NOAA's ERDDAP.
Cite: NOAA National Centers for Environmental Information. 2022: ETOPO 2022
15 Arc-Second Global Relief Model. DOI: 10.25921/fd45-gt74.

Elevation, fallback: ETOPO1 ice surface at 10 arc-minutes prepared by the
Fatiando project (github.com/fatiando-data/earth-topography-10arcmin,
DOI 10.5281/zenodo.5882203). Coarser; mountains are smoothed.

River lines: Natural Earth 1:10m rivers and lake centre-lines (public domain,
naturalearthdata.com), used to burn mapped rivers into the flow-routing surface.

Usage: python fetch_data.py [--fallback]
"""

import pathlib
import sys
import urllib.request

DATA = pathlib.Path(__file__).parent / "data"
ETOPO2022_4MIN = (
    "https://oceanwatch.pifsc.noaa.gov/erddap/griddap/ETOPO_2022_v1_60s.nc?z"
    "%5B(-89.99166666666666):4:(89.99166666666667)%5D"
    "%5B(0.008333333333325754):4:(359.9916666666667)%5D"
)
NE_RIVERS = ("https://raw.githubusercontent.com/nvkelso/natural-earth-vector/master/geojson/"
             "ne_10m_rivers_lake_centerlines.geojson")
FILES = {"etopo2022_4arcmin.nc": ETOPO2022_4MIN, "ne_10m_rivers_lake_centerlines.geojson": NE_RIVERS}
FALLBACK = {
    "ne_10m_rivers_lake_centerlines.geojson": NE_RIVERS,
    "earth-topography-10arcmin.nc":
        "https://github.com/fatiando-data/earth-topography-10arcmin/releases/download/v1/earth-topography-10arcmin.nc",
}

if __name__ == "__main__":
    DATA.mkdir(exist_ok=True)
    files = FALLBACK if "--fallback" in sys.argv else FILES
    for name, url in files.items():
        dest = DATA / name
        if dest.exists():
            print(f"have {dest}")
            continue
        print(f"downloading {name} ...")
        urllib.request.urlretrieve(url, dest)
        print(f"wrote {dest} ({dest.stat().st_size:,} bytes)")
