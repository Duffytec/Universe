"""Coastal plains outside the harbour charts, at 448 m in the ground plane.
Read only WorldCover v200 overview ranges. See Game/data/NOTICE.md.
Run python Game/tools/lowlands.py path/to/range-cache output.bin
Use --refresh only to regenerate the checked source manifest.
"""

import argparse
import json
import struct
import time
import urllib.parse
import urllib.request
import xml.etree.ElementTree as ET
import zlib
from collections import defaultdict
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

import numpy as np
from water import HERE, SIDE, WorldCover, fingerprint, parse, sites

PIN = HERE / "lowlands.json"
PITCH = 448
GRID = 1125
R = 6371008.8


def anchors(path):
    # Keep the high-resolution water chart association, even if a town is
    # subsequently moved onto a more suitable terrace by the game.
    selections = []
    with path.open("rb") as f:
        tag, count, n = struct.unpack("<8sII", f.read(16))
        assert tag == b"FTBANK01"
        for _ in range(count):
            i, flag = struct.unpack("<HB", f.read(3))
            f.seek(17 * 17, 1)
            if flag:
                selections.append(i)
                codes = np.frombuffer(f.read(196), "u1")
                mixed = sum(
                    int((((codes >> k) & 3) == 2).sum()) for k in range(0, 8, 2)
                )
                f.seek(mixed * 8, 1)
        assert len(selections) == n and f.read() == b""
    return selections


def names():
    # The ESA bucket contains ocean-only gaps. Do not interpret an HTTP
    # failure for an existing map tile as an ocean.
    inventory = set()
    args = {"list-type": "2", "prefix": "v200/2021/map/"}
    while True:
        url = (
            "https://esa-worldcover.s3.eu-central-1.amazonaws.com/?"
            + urllib.parse.urlencode(args)
        )
        with urllib.request.urlopen(url, timeout=60) as response:
            root = ET.fromstring(response.read())
        for node in root.iterfind(".//{*}Key"):
            if node.text.endswith("_Map.tif"):
                inventory.add(node.text.split("_")[-2])
        more = root.findtext("{*}NextContinuationToken")
        if not more:
            break
        args["continuation-token"] = more
    if len(inventory) < 2400:
        raise ValueError("Incomplete WorldCover inventory")
    return inventory


def normal(lon, lat):
    return np.array([np.cos(lon) * np.cos(lat), np.sin(lat), np.sin(lon) * np.cos(lat)])


def blocks(lon, lat):
    # Inverse of the ground projection in Geography.cpp. The port offset
    # cancels because both the chart centre and the grid use the same frame.
    centre, phi, angle = np.radians([122.0, 31.0, 101.0])
    front = normal(centre, phi)
    north = np.array(
        [-np.cos(centre) * np.sin(phi), np.cos(phi), -np.sin(centre) * np.sin(phi)]
    )
    east = np.array([-np.sin(centre), 0.0, np.cos(centre)])
    u = east * np.cos(angle) + north * np.sin(angle)
    v = east * np.sin(angle) - north * np.cos(angle)
    base = normal(*np.radians([lon, lat]))
    x, z = base @ u, base @ v
    mag = np.hypot(x, z)
    scale = R * np.arctan2(mag, front @ base) / max(1.0e-15, mag)
    axis = (np.arange(SIDE) + 0.5 - SIDE / 2) * PITCH
    X, Z = x * scale + axis[None, :], z * scale + axis[:, None]
    arc = np.hypot(X, Z) / R
    s = np.sinc(arc / np.pi) / R
    c = np.cos(arc)
    a, b, d = [f * c + (X * l + Z * k) * s for f, l, k in zip(front, u, v)]
    ix = np.floor(np.degrees(np.arctan2(d, a)) * 375).astype("i4").ravel()
    iy = np.floor(-np.degrees(np.arcsin(b)) * 375).astype("i4").ravel()
    pages = (iy // GRID) * 128 + (ix // GRID + 60)
    for page in np.unique(pages):
        row, col = divmod(page.item(), 128)
        lat = -3 * (row + 1)
        lon = 3 * (col - 60)
        tile = f"{'N' if lat >= 0 else 'S'}{abs(lat):02}{'E' if lon >= 0 else 'W'}{abs(lon):03}"
        k = np.flatnonzero(pages == page)
        yield tile, k.astype("u2"), (iy[k] % GRID * GRID + ix[k] % GRID).astype("i4")


def tile5(reader, name):
    head = reader.read_range(name, 0, 32767)
    spec = parse(head)[5]
    if any(
        spec[k][0] != v
        for k, v in [
            (256, GRID),
            (257, GRID),
            (258, 8),
            (259, 8),
            (322, 1024),
            (323, 1024),
        ]
    ):
        raise ValueError("Unexpected COG layout")

    def table(key):
        offset, ty, n = spec[key]
        assert ty == 4 and n == 4
        return np.frombuffer(head, "<u4", n, offset).astype("i8")

    pos, sz = table(324), table(325)
    lo, hi = int(pos.min()), int((pos + sz).max())
    if not 0 < hi - lo < 5 * 1024 * 1024:
        raise ValueError("Invalid overview range")
    buf = reader.read_range(name, lo, hi - 1)
    out = np.empty((GRID, GRID), "u1")
    for k, (offset, size) in enumerate(zip(pos - lo, sz)):
        data = zlib.decompress(buf[offset : offset + size])
        rows, cols = divmod(k, 2)
        sub = out[rows * 1024 : (rows + 1) * 1024, cols * 1024 : (cols + 1) * 1024]
        sub[:] = np.frombuffer(data, "u1").reshape(1024, 1024)[
            : sub.shape[0], : sub.shape[1]
        ]
    return out.ravel()


def encode(output, ids, values):
    with output.open("wb") as f:
        f.write(struct.pack("<8sII", b"FTDELTA1", len(ids), PITCH))
        for city, mask in zip(ids, values):
            pieces = (
                mask.reshape(SIDE // 8, 8, SIDE // 8, 8)
                .transpose(0, 2, 1, 3)
                .reshape(-1, 64)
            )
            mixed = pieces.any(1) & ~pieces.all(1)
            modes = pieces.all(1).astype("u1") + mixed.astype("u1") * 2
            layout = modes[::4] + 4 * modes[1::4] + 16 * modes[2::4] + 64 * modes[3::4]
            f.write(struct.pack("<H", city))
            f.write(layout.tobytes())
            f.write(np.packbits(pieces[mixed], bitorder="little").tobytes())


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("cache", type=Path)
    p.add_argument("output", type=Path)
    p.add_argument("--refresh", action="store_true")
    args = p.parse_args()
    src = HERE.parent / "data"
    check = {k: fingerprint(src / k) for k in ["places.bin", "tidal.bin"]}
    reader = WorldCover(args.cache, True)
    if not args.refresh:
        doc = json.loads(PIN.read_text(encoding="utf8"))
        if doc["inputs"] != check:
            raise ValueError("Unexpected coastal inputs")
        reader.refresh = False
        reader.pinned = doc["ranges"]
    ids = anchors(src / "tidal.bin")
    cities = sites(src / "places.bin")
    tasks = defaultdict(list)
    mask = np.ones((len(ids), SIDE * SIDE), dtype=bool)
    for n, i in enumerate(ids):
        for tile, k, s in blocks(*cities[i][1:3]):
            tasks[tile].append((n, k, s))
    omitted = sorted(set(tasks) - names()) if args.refresh else doc["ocean"]
    todo = sorted(set(tasks) - set(omitted))
    print(
        len(ids),
        "plains,",
        len(todo),
        "maps,",
        len(omitted),
        "ocean sectors",
        flush=True,
    )

    def read(tile):
        for trial in range(5):
            try:
                data = tile5(reader, tile)
                for n, k, s in tasks[tile]:
                    mask[n, k] = data[s] == 80
                return
            except (ValueError, OSError, zlib.error) as exc:
                if trial == 4:
                    print(tile, exc, flush=True)
                    return tile
                time.sleep(trial + 1)

    failed = []
    with ThreadPoolExecutor(max_workers=6) as pool:
        for i, err in enumerate(pool.map(read, todo), 1):
            if err:
                failed.append(err)
            if i % 50 == 0:
                print(i, "/", len(todo), flush=True)
    if failed:
        raise ValueError(f"Missing tiles {failed}")
    if args.refresh:
        PIN.write_text(
            json.dumps(
                {"inputs": check, "ocean": omitted, "ranges": reader.digests},
                sort_keys=True,
                indent=1,
            )
            + "\n",
            encoding="utf8",
            newline="\n",
        )
    if not args.refresh and reader.digests != reader.pinned:
        raise ValueError("Unused source digest")
    encode(args.output, ids, mask)
    print(
        "water pixels",
        mask.sum(),
        "of",
        mask.size,
        "bytes",
        args.output.stat().st_size,
        flush=True,
    )


if __name__ == "__main__":
    main()
