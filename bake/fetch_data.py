"""Download the source datasets the baking tools use into bake/data/.

Currently: the 10 arc-minute ETOPO1 ice-surface grid prepared by the Fatiando
project (https://github.com/fatiando-data/earth-topography-10arcmin,
DOI 10.5281/zenodo.5882203). See that repository for its license and citation.
To use ETOPO 2022 (60 arc-second) instead, download it from NOAA NCEI and pass
its path to make_grid.py and bake_elevation.py.
"""

import pathlib
import urllib.request

DATA = pathlib.Path(__file__).parent / "data"
FILES = {
    "earth-topography-10arcmin.nc":
        "https://github.com/fatiando-data/earth-topography-10arcmin/releases/download/v1/earth-topography-10arcmin.nc",
}

if __name__ == "__main__":
    DATA.mkdir(exist_ok=True)
    for name, url in FILES.items():
        dest = DATA / name
        if dest.exists():
            print(f"have {dest}")
            continue
        print(f"downloading {url}")
        urllib.request.urlretrieve(url, dest)
        print(f"wrote {dest} ({dest.stat().st_size:,} bytes)")
