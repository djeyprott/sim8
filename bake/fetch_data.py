"""Download the source datasets the baking tools use.

Elevation: ETOPO 2022 ice surface (NOAA NCEI), every 4th point of the 60
arc-second grid (4 arc-minutes, ~58 MB), from NOAA's ERDDAP server.
Cite: NOAA National Centers for Environmental Information. 2022: ETOPO 2022
15 Arc-Second Global Relief Model. DOI: 10.25921/fd45-gt74.

River lines: Natural Earth 1:10m rivers and lake centre-lines (public domain,
naturalearthdata.com), used to burn mapped rivers into the flow-routing surface.

Plate boundaries: PB2002 (Bird 2003, G-Cubed 4:1027) as GeoJSON from
github.com/fraxen/tectonicplates (ODC-By 1.0), for fault zones.

Climate: PaleoClim (Brown et al. 2018, Scientific Data 5:180254, CC BY 4.0;
paleoclim.org) at 10 arc-minutes: Younger Dryas, Early, Mid and Late Holocene,
plus present day from CHELSA (Karger et al. 2017).

Ice sheets and sea level: ICE-6G_C (VM5a), PMIP4 10 arc-minute version, every
500 years from 13 ka to the present (Peltier, Argus & Drummond 2015; Argus et
al. 2014), from LSCE's PMIP4 share. Reduced on download to one compact file
(ice6g_c_derived.npz). Optional: if it cannot be downloaded, the world is baked
without ice and the reason is written to fetch_log.txt.

Fallback elevation (--fallback): ETOPO1 ice surface at 10 arc-minutes from the
Fatiando project (github.com/fatiando-data/earth-topography-10arcmin).

Usage: python fetch_data.py [--dest DIR] [--fallback] [--no-climate] [--no-ice]
"""

from __future__ import annotations

import argparse
import pathlib
import time
import urllib.parse
import urllib.request
import zipfile

ETOPO2022_4MIN = (
    "https://oceanwatch.pifsc.noaa.gov/erddap/griddap/ETOPO_2022_v1_60s.nc?z"
    "%5B(-89.99166666666666):4:(89.99166666666667)%5D"
    "%5B(0.008333333333325754):4:(359.9916666666667)%5D"
)
NE_RIVERS = ("https://raw.githubusercontent.com/nvkelso/natural-earth-vector/master/geojson/"
             "ne_10m_rivers_lake_centerlines.geojson")
PALEOCLIM = "http://sdmtoolbox.org/paleoclim.org/data/"

ELEVATION = {"etopo2022_4arcmin.nc": ETOPO2022_4MIN}
PB2002 = "https://raw.githubusercontent.com/fraxen/tectonicplates/master/GeoJSON/"
RIVERS = {"ne_10m_rivers_lake_centerlines.geojson": NE_RIVERS,
          "PB2002_steps.json": PB2002 + "PB2002_steps.json",
          "PB2002_orogens.json": PB2002 + "PB2002_orogens.json"}
CLIMATE = {
    "chelsa_LGM_v1_2B_r10m.zip": PALEOCLIM + "chelsa_LGM/chelsa_LGM_v1_2B_r10m.zip",
    "HS1_v1_10m.zip": PALEOCLIM + "HS1/HS1_v1_10m.zip",
    "BA_v1_10m.zip": PALEOCLIM + "BA/BA_v1_10m.zip",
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


def download(url, dest: pathlib.Path, tries=5):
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
            time.sleep(min(15 * 2 ** (attempt - 1), 120))   # 15, 30, 60, 120 s: a busy host ("503") recovers


ICE_SHARE_HOST = "https://sharebox.lsce.ipsl.fr"
ICE_SHARE_TOKEN = "1RSwVf7afj38cmG"
ICE_DERIVED = "ice6g_c_derived_26ka.npz"
# This repository's own copies: the source files and the world attached to the last successful build.
RELEASE = "https://github.com/djeyprott/sim8/releases/download/latest/"
PREVIOUS_WORLD = "previous_world_f77.s8w"
LOG = "fetch_log.txt"


def _log(dest_dir, msg):
    print(msg, flush=True)
    with open(pathlib.Path(dest_dir) / LOG, "a", encoding="utf-8") as f:
        f.write(msg + "\n")


def _head(path, n=300):
    try:
        return path.read_bytes()[:n].decode("utf-8", "replace").replace("\n", " ").replace("\r", " ")
    except OSError:
        return ""


def fetch_zip(name, urls, dest_dir):
    """A climate zip: try each source in turn, keep the first that really is a zip. Never raises; returns
    the path, or None if no source served one (the reason, and what each source sent, go to fetch_log.txt)."""
    dest = pathlib.Path(dest_dir) / name
    if dest.exists() and zipfile.is_zipfile(dest):
        print(f"have {dest}")
        return dest
    tmp = dest.with_name(dest.name + ".part")
    for url in urls:
        _log(dest_dir, f"downloading {name} from {url} ...")
        try:
            req = urllib.request.Request(url, headers={"User-Agent": "sim8-bake/1.0"})
            with urllib.request.urlopen(req, timeout=300) as r, open(tmp, "wb") as f:
                while chunk := r.read(1 << 20):
                    f.write(chunk)
        except Exception as e:
            _log(dest_dir, f"  failed: {e}")
            continue
        if zipfile.is_zipfile(tmp):
            tmp.replace(dest)
            _log(dest_dir, f"  wrote {dest} ({dest.stat().st_size:,} bytes)")
            return dest
        _log(dest_dir, f"  not a zip ({tmp.stat().st_size:,} bytes), starts: {_head(tmp)!r}")
        tmp.unlink()
    _log(dest_dir, f"{name} unavailable from every source")
    return None


def _looks_like_netcdf(path):
    with open(path, "rb") as f:
        head = f.read(4)
    return head[:3] == b"CDF" or head == b"\x89HDF"


def _webdav_list(sub=""):
    """Names (and sub-folders) in the public share, via WebDAV PROPFIND."""
    import base64
    import re
    url = f"{ICE_SHARE_HOST}/public.php/webdav/{sub}"
    auth = base64.b64encode(f"{ICE_SHARE_TOKEN}:".encode()).decode()
    req = urllib.request.Request(url, method="PROPFIND", headers={
        "Depth": "1", "Authorization": f"Basic {auth}", "User-Agent": "sim8-bake/1.0"})
    with urllib.request.urlopen(req, timeout=60) as r:
        body = r.read().decode("utf-8", "replace")
    hrefs = re.findall(r"<d:href>([^<]+)</d:href>", body, flags=re.I)
    return [urllib.parse.unquote(h.split("/public.php/webdav/", 1)[-1]) for h in hrefs]


def _ice_urls(name, folder=""):
    import urllib.parse as up
    path = up.quote("/" + folder.strip("/")) if folder else "%2F"
    return [
        (f"{ICE_SHARE_HOST}/index.php/s/{ICE_SHARE_TOKEN}/download?path={path}&files={up.quote(name)}", None),
        (f"{ICE_SHARE_HOST}/public.php/webdav/{up.quote((folder.strip('/') + '/' if folder else '') + name)}",
         ICE_SHARE_TOKEN),
        (f"{ICE_SHARE_HOST}/s/{ICE_SHARE_TOKEN}/download?path={path}&files={up.quote(name)}", None),
    ]


def _download_any(urls, dest, log):
    import base64
    for url, token in urls:
        try:
            headers = {"User-Agent": "sim8-bake/1.0"}
            if token:
                headers["Authorization"] = "Basic " + base64.b64encode(f"{token}:".encode()).decode()
            req = urllib.request.Request(url, headers=headers)
            tmp = dest.with_name(dest.name + ".part")
            with urllib.request.urlopen(req, timeout=300) as r, open(tmp, "wb") as f:
                while chunk := r.read(1 << 20):
                    f.write(chunk)
            if _looks_like_netcdf(tmp):
                tmp.replace(dest)
                return url
            log(f"    not a netCDF file from {url} ({tmp.stat().st_size} bytes)")
            tmp.unlink()
        except Exception as e:
            log(f"    failed {url}: {e}")
    return None


def fetch_ice(dest_dir):
    """Download ICE-6G_C and reduce it to ice6g_c_derived.npz. Never raises; returns the path or None."""
    import bake_ice
    dest_dir = pathlib.Path(dest_dir)
    derived = dest_dir / ICE_DERIVED
    if derived.exists():
        print(f"have {derived}")
        return derived
    raw = dest_dir / "ice6g"
    raw.mkdir(parents=True, exist_ok=True)
    log_lines = []

    def log(msg):
        print(msg, flush=True)
        log_lines.append(msg)

    folder = ""
    listed = False
    try:
        for age in bake_ice.AGES_KA:
            name = bake_ice.ice_file(age)
            dest = raw / name
            if dest.exists():
                continue
            log(f"downloading {name} ...")
            used = _download_any(_ice_urls(name, folder), dest, log)
            if used is None and not folder and not listed:
                listed = True
                log("  direct download failed; listing the share to find the files")
                try:
                    entries = _webdav_list()
                    log("  share root: " + ", ".join(entries[:50]))
                    for sub in [e for e in entries if e.endswith("/")]:
                        inner = _webdav_list(sub)
                        log(f"  {sub}: " + ", ".join(inner[:60]))
                        if any(x.endswith(name) for x in inner):
                            folder = sub
                            break
                except Exception as e:
                    log(f"  listing failed: {e}")
                if folder:
                    used = _download_any(_ice_urls(name, folder), dest, log)
            if used is None and age > bake_ice.REQUIRED_KA:
                log(f"  {name} unavailable; the ice-age end of the range will be shorter")
                continue
            if used is None:
                raise RuntimeError(f"could not download {name}")
            log(f"  ok via {used.split('?')[0]} ({dest.stat().st_size:,} bytes)")
        log("reducing ICE-6G_C to " + derived.name)
        bake_ice.extract(raw, derived)
        return derived
    except Exception as e:
        log(f"ICE-6G_C unavailable: {e}. Trying this repository's copy of {derived.name}.")
        try:
            download(RELEASE + derived.name, derived)
            log(f"  ok via {RELEASE}{derived.name} ({derived.stat().st_size:,} bytes)")
            return derived
        except Exception as e2:
            log(f"  failed: {e2}. The previous world's ice will be carried over if it matches, "
                f"otherwise the world is baked without ice sheets and sea-level curve.")
        return None
    finally:
        with open(dest_dir / LOG, "a", encoding="utf-8") as f:
            f.write("\n".join(log_lines) + "\n")


def fetch(dest_dir, fallback=False, climate=True, ice=True):
    dest_dir = pathlib.Path(dest_dir)
    dest_dir.mkdir(parents=True, exist_ok=True)
    (dest_dir / LOG).write_text("", encoding="utf-8")
    files = dict(FALLBACK_ELEVATION if fallback else ELEVATION)
    files.update(RIVERS)
    for name, url in files.items():
        dest = dest_dir / name
        if dest.exists():
            print(f"have {dest}")
            continue
        print(f"downloading {name} ...", flush=True)
        try:
            download(url, dest)
        except Exception as e:
            _log(dest_dir, f"  {url} failed ({e}); trying this repository's copy")
            download(RELEASE + name, dest)
        print(f"  wrote {dest} ({dest.stat().st_size:,} bytes)")
    missing = []
    if climate:
        for name, url in CLIMATE.items():
            if fetch_zip(name, [url, RELEASE + name], dest_dir) is None:
                missing.append(name)
    derived = fetch_ice(dest_dir) if ice else None
    if missing or (ice and derived is None):
        # What could not be downloaded is carried over from the world of the last successful build, which
        # was baked from it (bake_climate and sim8_bake check that the grid and elevation still match).
        prev = dest_dir / PREVIOUS_WORLD
        if not prev.exists():
            _log(dest_dir, f"fetching the last published world for what is missing ({', '.join(missing) or 'ICE-6G_C'})")
            try:
                download(RELEASE + "world_f77.s8w", prev)
            except Exception as e:
                _log(dest_dir, f"  failed: {e}")
    return dest_dir


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dest", default=str(pathlib.Path(__file__).parent / "data"))
    ap.add_argument("--fallback", action="store_true", help="10 arc-minute elevation instead of ETOPO 2022")
    ap.add_argument("--no-climate", action="store_true", help="skip the PaleoClim climate files")
    ap.add_argument("--no-ice", action="store_true", help="skip the ICE-6G_C ice-sheet files")
    a = ap.parse_args()
    fetch(a.dest, fallback=a.fallback, climate=not a.no_climate, ice=not a.no_ice)
