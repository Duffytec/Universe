"""Offline coastal DEM detail and ESA WorldCover permanent water masks.

python Game/tools/water.py path/to/ETOPO2022_60s.tif scratch/worldcover
Uses only the selected overview blocks of WorldCover, never the full tiles.
The downloaded ranges and cache are verified against water.json. The optional
--refresh flag is for intentional upgrades of the source manifest.
"""

import argparse
from collections import defaultdict
import concurrent.futures
import hashlib
import json
import math
from pathlib import Path
import struct
import time
import urllib.error
import urllib.request
import zlib

import numpy as np
from PIL import Image
from heights import parse, sites
from relief import SHA256

HERE = Path(__file__).resolve().parent
ROOT = "https://esa-worldcover.s3.eu-central-1.amazonaws.com/v200/2021/map/ESA_WorldCover_10m_2021_v200_"
PIN = HERE / "water.json"
SIDE = 224
PITCH = 80.0
DEMSIDE = 17
CENTRE = DEMSIDE // 2
METRES = 6371008.8 * math.pi / 180.0
STEP = 12000 // 8


def fingerprint(p):
    with p.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def elevations(rows, source):
    if fingerprint(source) != SHA256:
        raise ValueError("Wrong ETOPO source")
    Image.MAX_IMAGE_PIXELS = 240_000_000
    with Image.open(source) as im:
        assert im.mode == "F" and im.size == (21600, 10800)
        for i, (_, lon, lat, rank) in enumerate(rows):
            if rank < 11:
                continue
            x, y = int((180.0 + lon) * 60), int((90.0 - lat) * 60)
            x0, y0 = x - CENTRE, y - CENTRE
            assert (
                x0 >= 0 and y0 >= 0 and x0 + DEMSIDE <= 21600 and y0 + DEMSIDE <= 10800
            )
            field = np.asarray(im.crop((x0, y0, x0 + DEMSIDE, y0 + DEMSIDE)))
            yield i, field.copy()


def grid(lon, lat):
    # Local east and north in metres. The patch's row 0 is its northern edge.
    axis = (np.arange(SIDE) + 0.5 - SIDE * 0.5) * PITCH / METRES
    x = lon + axis / math.cos(math.radians(lat))
    y = lat - axis
    return x, y


def sections(lon, lat):
    x, y = grid(lon, lat)
    ix = np.floor(x * STEP).astype("i4")
    iy = np.floor(-y * STEP).astype("i4")
    tile = STEP * 3
    for row in np.unique(iy // tile):
        for col in np.unique(ix // tile):
            a, b = -3 * (row + 1), 3 * col
            name = (
                ("N" if a >= 0 else "S")
                + f"{abs(a):02}"
                + ("E" if b >= 0 else "W")
                + f"{abs(b):03}"
            )
            u = ix - col * tile
            v = iy - row * tile
            for tx in np.unique(u[(u >= 0) & (u < tile)] // 1024):
                for ty in np.unique(v[(v >= 0) & (v < tile)] // 1024):
                    rx = np.flatnonzero((u // 1024 == tx) & (u < tile))
                    ry = np.flatnonzero((v // 1024 == ty) & (v < tile))
                    yield name, int(tx + 5 * ty), rx, ry, u[rx] % 1024, v[ry] % 1024


class WorldCover:
    def __init__(self, base, refresh):
        self.root = base
        base.mkdir(parents=True, exist_ok=True)
        self.refresh = refresh
        self.pinned = (
            {} if refresh else json.loads(PIN.read_text(encoding="utf8"))["ranges"]
        )
        self.digests = {}

    def read_range(self, name, start, end):
        ident = f"{name}_{start}_{end}"
        target = self.root / (ident + ".bin")
        if not self.refresh and ident not in self.pinned:
            raise ValueError("Range not in manifest " + ident)
        if target.exists():
            b = target.read_bytes()
        else:
            req = urllib.request.Request(
                ROOT + name + "_Map.tif",
                headers={
                    "Range": f"bytes={start}-{end}",
                    "User-Agent": "universe/3.0 (offline terrain generation, https://github.com/Duffytec/Universe)",
                },
            )
            with urllib.request.urlopen(req, timeout=45) as res:
                if res.status != 206 or not res.headers.get(
                    "Content-Range", ""
                ).startswith(f"bytes {start}-{end}/"):
                    raise ValueError("Expected a COG byte range")
                b = res.read(end - start + 2)
        if len(b) != end - start + 1:
            raise IOError("Partial WorldCover range")
        digest = hashlib.sha256(b).hexdigest()
        if not self.refresh and self.pinned[ident] != digest:
            raise ValueError("WorldCover bytes changed " + ident)
        self.digests[ident] = digest
        if not target.exists():
            target.write_bytes(b)
        return b

    def blocks(self, name, indices):
        head = self.read_range(name, 0, 32767)
        levels = parse(head)
        spec = levels[3]
        assert all(
            spec[k][0] == v
            for k, v in [
                (256, 4500),
                (257, 4500),
                (258, 8),
                (259, 8),
                (322, 1024),
                (323, 1024),
            ]
        )

        def items(key):
            offset, ty, n = spec[key]
            assert ty == 4 and n == 25
            return np.frombuffer(head, "<u4", n, offset).astype("i8")

        pos, sz = items(324), items(325)
        for k in indices:
            buf = self.read_range(name, int(pos[k]), int(pos[k] + sz[k] - 1))
            data = zlib.decompress(buf)
            if len(data) != 1024 * 1024:
                raise ValueError("Unexpected tile size")
            yield k, np.frombuffer(data, "u1").reshape(1024, 1024)

    def sample(self, rows, ids):
        schedule = defaultdict(lambda: defaultdict(list))
        values = np.zeros((len(ids), SIDE, SIDE), dtype="u1")
        for out, i in enumerate(ids):
            for tile, k, x, y, u, v in sections(*rows[i][1:3]):
                schedule[tile][k].append((out, x, y, u, v))

        def process(tile):
            parts = schedule[tile]
            for n in range(4):
                try:
                    for k, chunk in self.blocks(tile, sorted(parts)):
                        for out, x, y, u, v in parts[k]:
                            values[out][np.ix_(y, x)] = chunk[np.ix_(v, u)]
                    return
                except Exception as error:
                    if n == 3:
                        print(tile, str(error), flush=True)
                        return tile
                    time.sleep(1.5 + n * 1.5)

        tiles = sorted(schedule)
        print(
            f"{len(ids)} centres, {len(tiles)} tiles, {sum(map(len, schedule.values()))} blocks",
            flush=True,
        )
        failures = []
        with concurrent.futures.ThreadPoolExecutor(max_workers=6) as pool:
            for n, error in enumerate(pool.map(process, tiles)):
                if error:
                    failures.append(error)
                if n % 40 == 0:
                    print(
                        "Read",
                        n,
                        "of",
                        len(tiles),
                        len(self.digests),
                        "ranges",
                        flush=True,
                    )
        if failures:
            raise ValueError(f"Failed tiles {failures}")
        return values


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("elevation", type=Path)
    p.add_argument("scratch", type=Path)
    p.add_argument("--refresh", action="store_true")
    args = p.parse_args()
    places = HERE.parent / "data" / "places.bin"
    if (
        not args.refresh
        and fingerprint(places) != json.loads(PIN.read_text(encoding="utf8"))["places"]
    ):
        raise ValueError("Unexpected gazetteer")
    rows = sites(places)
    source = WorldCover(args.scratch, args.refresh)
    dem = dict(elevations(rows, args.elevation))
    # Clip only the lower basins and coastlines. Mountain lakes need their
    # own distinct water levels and do not use sea-level water geometry.
    ids = [i for i, h in dem.items() if np.percentile(h, 8) < 105.0]
    water = source.sample(rows, ids)
    if args.refresh:
        doc = dict(places=fingerprint(places), ranges=source.digests)
        PIN.write_text(
            json.dumps(doc, sort_keys=True, indent=1) + "\n",
            encoding="utf8",
            newline="\n",
        )
    np.savez(args.scratch / "samples.npz", values=water, ids=ids)
    encode(dem, ids, water)


def encode(dem, ids, water, output=HERE.parent / "data" / "tidal.bin"):
    # Read the 60 second source only at the 17 x 17 native neighbourhoods.
    # Distant relief already comes from the global 5 arc minute table.
    layers = {i: k for k, i in enumerate(ids)}
    with output.open("wb") as f:
        f.write(struct.pack("<8sII", b"FTBANK01", len(dem), len(ids)))
        partial = all_water = all_land = 0
        for i, h in dem.items():
            shape = np.rint(np.sign(h) * np.sqrt(np.abs(h) / 0.75))
            assert np.all(np.isfinite(shape)) and np.max(np.abs(shape)) <= 127
            f.write(struct.pack("<HB", i, int(i in layers)))
            f.write(shape.astype("i1").tobytes())
            if i not in layers:
                continue
            # Two bits per 8 x 8 block. Only mixed blocks carry a bitmap.
            mask = water[layers[i]] == 80
            blocks = (
                mask.reshape(SIDE // 8, 8, SIDE // 8, 8)
                .transpose(0, 2, 1, 3)
                .reshape(-1, 64)
            )
            wet = blocks.any(1)
            full = blocks.all(1)
            mix = wet & ~full
            code = full.astype("u1") + mix.astype("u1") * 2
            layout = code[::4] + code[1::4] * 4 + code[2::4] * 16 + code[3::4] * 64
            f.write(layout.tobytes())
            f.write(np.packbits(blocks[mix], bitorder="little").tobytes())
            partial += int(mix.sum())
            all_land += int((~wet).sum())
            all_water += int(full.sum())
    print(
        "shore",
        len(dem),
        len(ids),
        all_land,
        all_water,
        partial,
        output.stat().st_size,
        fingerprint(output),
    )


if __name__ == "__main__":
    main()
