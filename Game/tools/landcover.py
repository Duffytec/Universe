"""Bake categorical MODIS IGBP data from NASA GIBS, 2024 WMTS level 3.

Run python Game/tools/landcover.py [cache_dir] with Pillow and NumPy.
Each 128-sample row segment is independently addressable. No network at runtime.
"""
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
from pathlib import Path
import sys
import time
import urllib.request
import xml.etree.ElementTree as et

import numpy as np
from PIL import Image

BASE = ("https://gibs.earthdata.nasa.gov/wmts/epsg4326/best/"
        "MODIS_Combined_L3_IGBP_Land_Cover_Type_Annual/default/2024-01-01/500m/3/")
LEGEND = "https://gibs.earthdata.nasa.gov/colormaps/v1.3/MODIS_IGBP_Land_Cover_Type.xml"
HERE = Path(__file__).resolve().parent
HASHES = json.loads((HERE / "landcover.json").read_text())


def download(cache):
    def fetch(job):
        name, url = job
        file = cache / name
        if not file.exists():
            for i in range(4):
                try:
                    with urllib.request.urlopen(url, timeout=30) as reply:
                        data = reply.read()
                    break
                except OSError:
                    if i == 3:
                        raise
                    time.sleep(1 + i)
        else:
            data = file.read_bytes()
        if hashlib.sha256(data).hexdigest() != HASHES[name]:
            raise ValueError(f"Unexpected source version for {url}")
        if not file.exists():
            file.write_bytes(data)

    cache.mkdir(exist_ok=True, parents=True)
    tiles = [(f"{y}-{x}.png", f"{BASE}{y}/{x}.png") for y in range(5) for x in range(10)]
    with ThreadPoolExecutor(max_workers=4) as pool:
        list(pool.map(fetch, [("colour.xml", LEGEND), *tiles]))


def labels(cache):
    table = np.full(1 << 24, 255, np.uint8)
    for entry in et.parse(cache / "colour.xml").findall(".//ColorMapEntry"):
        r, g, b = map(int, entry.get("rgb").split(","))
        cls = int(entry.get("sourceValue", "255").split(",")[0])
        table[r << 16 | g << 8 | b] = 18 if cls == 255 else cls
    data = np.zeros((2560, 5120), np.uint8)
    for y in range(5):
        for x in range(10):
            with Image.open(cache / f"{y}-{x}.png") as tile:
                rgba = np.asarray(tile.convert("RGBA"), dtype=np.uint32)
            samples = table[rgba[:, :, 0] << 16 | rgba[:, :, 1] << 8 | rgba[:, :, 2]]
            samples[rgba[:, :, 3] == 0] = 18
            if np.any(samples == 255):
                raise ValueError(f"Unknown IGBP colour in tile {y}, {x}")
            data[y*512:y*512+512, x*512:x*512+512] = samples
    return data


def encode(cells, width=128, magic=b"FTIGBP24"):
    if not 1 <= width <= 263 or cells.shape[1] % width or len(magic) != 8 or cells.max() > 31:
        raise ValueError("invalid categorical grid")
    flat = cells.ravel()
    first = np.r_[True, flat[1:] != flat[:-1], True]
    first[::width] = True
    indices = np.flatnonzero(first)
    count = np.diff(indices)
    extended = count >= 8
    start = np.arange(len(count)) + np.cumsum(extended) - extended
    out = np.empty(len(start) + int(np.sum(extended)), dtype=np.uint8)
    out[start] = (flat[indices[:-1]] << 3) | np.minimum(count-1, 7)
    out[start[extended] + 1] = count[extended] - 8
    return magic + out.tobytes()


if __name__ == "__main__":
    cache = Path(sys.argv[1]) if len(sys.argv) > 1 else HERE.parents[1] / "build" / "landcover"
    download(cache)
    cells = labels(cache)
    data = encode(cells)
    (HERE.parent / "data" / "landcover.bin").write_bytes(data)
    print(np.bincount(cells.ravel()))
    print(f"{cells.size:,} categorical cells, {len(data):,} bytes, {hashlib.sha256(data).hexdigest()}")
