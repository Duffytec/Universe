"""Reproducible offline DSM sampling at populated places.

Only read the 6 arc-second overview of the Copernicus GLO-90 COGs.
No network access, TIFF parsing or raster reprojection is used by the game.
"""

import argparse
import concurrent.futures
import hashlib
import io
import json
import math
import struct
import time
import urllib.request
from pathlib import Path

import numpy as np
from heights import parse, sites
from PIL import Image

HERE = Path(__file__).resolve().parent
URL = "https://copernicus-dem-90m.s3.amazonaws.com"
PLACES = HERE.parent / "data" / "places.bin"
MASS = PLACES.with_name("built.bin")
PIN = HERE / "uplands.json"
METRES = 6371008.8 * math.pi / 180.0
COUNT = 48
GRID = 192.0


def digest(data):
    return hashlib.sha256(data).hexdigest()


def coords(lon, lat):
    t = np.arange(-COUNT - 3, COUNT + 4, dtype="f8") * (GRID / METRES)
    return lon + t / math.cos(math.radians(lat)), lat - t


def name(x, y):
    return (
        f"Copernicus_DSM_COG_30_{'N' if y >= 0 else 'S'}{abs(y):02}_00_"
        f"{'E' if x >= 0 else 'W'}{abs(x):03}_00_DEM"
    )


def touched(lon, lat):
    a, b = coords(lon, lat)
    # Leave one extra texel for cross-tile interpolation at integer degrees.
    for y in range(math.floor(b[-1] - 0.004), math.floor(b[0] + 0.004) + 1):
        for x in range(math.floor(a[0] - 0.004), math.floor(a[-1] + 0.004) + 1):
            yield (x, y)


def request(key, start, end):
    req = urllib.request.Request(
        f"{URL}/{key}/{key}.tif",
        headers={
            "Range": f"bytes={start}-{end}",
            "User-Agent": "universe/3.0 (offline terrain bake, https://github.com/Duffytec/Universe)",
        },
    )
    with urllib.request.urlopen(req, timeout=44) as f:
        if f.status != 206 or not f.headers.get("Content-Range", "").startswith(
            f"bytes {start}-{end}/"
        ):
            raise OSError("Expected a partial GeoTIFF")
        data = f.read(end - start + 2)
        if len(data) != end - start + 1:
            raise OSError("Missing GeoTIFF bytes")
        return data


def retrieve(cache, xy, pins):
    key = name(*xy)
    path = cache / (key + ".cog")
    if pins is not None and key not in pins:
        raise ValueError(f"Missing pin for {key}")
    total = 0
    if path.exists():
        data = path.read_bytes()
    else:
        prefix = 1536
        head = request(key, 0, prefix - 1)
        levels = parse(head)
        meta = levels[1]
        start, _, n = meta[324]
        length = meta[325][0]
        assert n == 1 and meta[257][0] == 600 and start + length < 2_000_000
        total = start + length
        data = (
            head[:total] if total <= prefix else head + request(key, prefix, total - 1)
        )
    sha = digest(data)
    if pins is not None and sha != pins[key]:
        raise ValueError(f"Copernicus tile changed {key}")
    with Image.open(io.BytesIO(data)) as image:
        assert image.mode == "F" and image.size[1] == 1200
        tie = image.tag_v2[33922]
        assert abs(tie[3] - xy[0]) < 1e-6 and abs(tie[4] - xy[1] - 1) < 1e-6
        image.seek(1)
        assert image.mode == "F" and image.size[1] == 600
        im = np.asarray(image)
        assert np.isfinite(im).all() and np.max(np.abs(im)) < 10000.0
    if total:
        temp = path.with_suffix(".partial")
        temp.write_bytes(data)
        temp.replace(path)
    return key, sha, total


def fetch(cache, rows, refresh):
    places = digest(PLACES.read_bytes())
    buildings = digest(MASS.read_bytes())
    source = None
    if not refresh:
        pin = json.loads(PIN.read_bytes())
        if pin["places"] != places:
            raise ValueError("Wrong gazetteer")
        if pin["buildings"] != buildings:
            raise ValueError("Wrong built-up field")
        source = pin["tiles"]
    keys = sorted({xy for _, lon, lat, _ in rows.values() for xy in touched(lon, lat)})
    print("GLO-90 overview cells", len(keys), flush=True)
    cache.mkdir(parents=True, exist_ok=True)

    def run(xy):
        for k in range(6):
            try:
                return retrieve(cache, xy, source)
            except (OSError, TimeoutError) as e:
                if k >= 5:
                    raise
                if k > 0:
                    print(name(*xy), str(e), flush=True)
                time.sleep(2**k)

    hashes = {}
    total = 0
    issues = []
    start = time.monotonic()
    with concurrent.futures.ThreadPoolExecutor(max_workers=8) as pool:
        tasks = {pool.submit(run, xy): xy for xy in keys}
        for completed in concurrent.futures.as_completed(tasks):
            try:
                key, sha, size = completed.result()
                hashes[key] = sha
                total += size
                if len(hashes) % 50 == 0 or len(hashes) == len(keys):
                    print(
                        len(hashes),
                        total // 1024,
                        "kiB",
                        "%.1f s" % (time.monotonic() - start),
                        flush=True,
                    )
            except (OSError, ValueError, RuntimeError, struct.error) as e:
                issues.append((tasks[completed], repr(e)))
                print("Error", issues[-1], flush=True)
    if issues:
        raise OSError(f"Cannot read {len(issues)} cells")
    if refresh:
        PIN.write_text(
            json.dumps(
                {"buildings": buildings, "places": places, "tiles": hashes},
                sort_keys=True,
                indent=1,
            )
            + "\n",
            encoding="utf-8",
            newline="\n",
        )


def sample(cache, lon, lat):
    # GeoTIFF pixel-is-point: the first two source points have centre
    # 0.25 overview samples into the geocell. Blend across tile borders.
    a, b = coords(lon, lat)
    total = np.zeros((len(a), len(a)))
    weight = np.zeros_like(total)
    for x, y in touched(lon, lat):
        with Image.open(cache / (name(x, y) + ".cog")) as im:
            im.seek(1)
            raster = np.asarray(im, dtype="f8")
        h, w = raster.shape
        u = (a - x) * w - 0.25
        v = (y + 1 - b) * h - 0.25

        def axes(u, width):
            left = np.floor(u).astype("i4")
            f = u - left
            for p, k in [(left, 1.0 - f), (left + 1, f)]:
                yield np.clip(p, 0, width - 1), k * ((p >= 0) & (p < width))

        for i, c in axes(u, w):
            for j, d in axes(v, h):
                amount = np.outer(d, c)
                weight += amount
                total += amount * raster[np.ix_(j, i)]
    assert weight.min() > 0.88 and weight.max() < 1.12
    return total / weight


def remove_spikes(h):
    # A 3x3 opening removes isolated high surfaces. Limit its action
    # on mountains, where cutting every narrow crest would erase rock.
    windows = np.lib.stride_tricks.sliding_window_view
    around = windows(h, (3, 3))
    low = around.min((2, 3))
    high = around.max((2, 3))
    opened = windows(low, (3, 3)).max((2, 3))
    slope = high[1:-1, 1:-1] - low[1:-1, 1:-1]
    p = h[2:-2, 2:-2]
    limit = 7.0 + 14.0 * np.clip((96.0 - slope) / 65.0, 0.0, 1.0)
    result = p - np.clip(p - opened, 0.0, limit)
    # Very short ridges retain at least a quarter of their original height.
    result = 0.74 * result + 0.26 * p
    result = result[1:-1, 1:-1] * 0.829 + 0.171 * windows(result, (3, 3)).mean((2, 3))
    return result


def choose(h, rank):
    # Grid spacing varies by relief. Lowland ports retain a separate
    # shoreline at much finer resolution regardless of the terrain budget.
    rough = np.ptp(h)
    err = 0.0
    step = 1
    for r in [2, 4]:
        small = h[::r, ::r]
        width = len(h)
        u = np.arange(width) / r
        i = np.minimum(u.astype(int), len(small) - 2)
        f = u - i
        row = small[:, i] * (1.0 - f) + small[:, i + 1] * f
        interp = (row[i].T * (1.0 - f) + row[i + 1].T * f).T
        e = np.abs(interp - h)
        if (
            rough > 242.0
            or np.percentile(e, 98) > 7.2
            or e.max() > 32.0
            or (rank >= 13 and rough > 71.0)
            or (r == 4 and (rough > 54.0 or rank >= 13))
        ):
            break
        step = r
        err = e.max()
    return np.rint(h[::step, ::step]).astype("i4"), float(err)


def codes(h):
    # Predict from the closest two edges and clamp the gradient across ridges.
    a = np.pad(h, ((1, 0), (1, 0)), mode="edge")
    left = a[1:, :-1]
    north = a[:-1, 1:]
    pred = np.clip(
        left + north - a[:-1, :-1], np.minimum(left, north), np.maximum(left, north)
    )
    pred[0, 1:] = h[0, :-1]
    pred[1:, 0] = h[:-1, 0]
    delta = (h - pred).ravel()[1:]
    zz = np.where(delta < 0, -delta * 2 - 1, delta * 2)
    assert zz.max() < 32768 and len(zz) % 8 == 0
    return zz.reshape(-1, 8)


def pack(field):
    # One width nibble per eight consecutive samples. A flat group has
    # a zero width, while a long steep slope can still use very few bits.
    c = codes(field)
    bits = np.ceil(np.log2(c.max(1) + 1.0)).astype("u1")
    assert len(bits) % 2 == 0 and bits.max() <= 15
    out = bytearray((bits[::2] + 16 * bits[1::2]).tobytes())
    for row, b in zip(c.tolist(), bits.tolist()):
        v = 0
        for z in reversed(row):
            v = (v << b) | z
        out.extend(v.to_bytes(b, "little"))
    return out


def building_cells():
    # Same compact GHSL height and filled-area estimates used in the game.
    raw = MASS.read_bytes()
    magic, count = struct.unpack_from("<8sI", raw)
    assert magic == b"FTGRID01" and len(raw) == 12 + count * 227
    data = np.frombuffer(
        raw, dtype=[("id", "<u2"), ("mass", "u1", (15, 15))], offset=12
    )
    return {record["id"]: record["mass"] for record in data}


def projected(lon, lat):
    # World Mollweide projection of the GHSL overview, in pixel coordinates.
    lon, lat = np.deg2rad(lon), np.deg2rad(lat)
    theta = lat.copy()
    for _ in range(10):
        theta -= (2 * theta + np.sin(2 * theta) - np.pi * np.sin(lat)) / (
            2 + 2 * np.cos(2 * theta)
        )
    scale = np.sqrt(2.0) * 6378137
    u = (18041000.0 + 2.0 * scale / np.pi * lon * np.cos(theta)) * 45103.0 / 36082000.0
    v = (9000000.0 - scale * np.sin(theta)) / 800.0
    return u, v


def trim_district(height, mass, lon, lat):
    # Commercial cores contain entire groups of raised DSM pixels. Estimate
    # a lower envelope only where a separate dataset indicates tall buildings.
    # Work in two one-dimensional passes for each morphological operation.
    def envelope(data, r, op):
        for dim in [0, 1]:
            pads = [(0, 0), (0, 0)]
            pads[dim] = (r, r)
            data = op(
                np.lib.stride_tricks.sliding_window_view(
                    np.pad(data, pads, mode="edge"), 2 * r + 1, axis=dim
                ),
                axis=-1,
            )
        return data

    x, y = coords(lon, lat)
    u, v = projected(x[None, 3:-3], y[3:-3, None])
    centre = COUNT
    u = u - np.floor(u[centre, centre]) + 6.5
    v = v - np.floor(v[centre, 0]) + 6.5
    density = np.zeros_like(height)
    limit = np.zeros_like(height)
    for i in [0, 1]:
        for j in [0, 1]:
            a = np.floor(u).astype("i4") + i
            b = np.floor(v).astype("i4") + j
            values = mass[np.clip(b, 0, 14), np.clip(a, 0, 14)]
            fac = (
                (1.0 - np.abs(u - a))
                * (1.0 - np.abs(v - b))
                * ((a >= 0) & (b >= 0) & (a < 15) & (b < 15))
            )
            tall = np.square((values >> 4) * 0.5)
            density += (
                fac
                * np.clip((tall - 5.0) / 17.0, 0.0, 1.0)
                * np.clip(((values & 15) / 24.0 - 0.071) / 0.27, 0.0, 1.0)
            )
            limit += fac * tall * 2.05
    floor = envelope(envelope(height, 5, np.min), 1, np.max)
    residual = np.clip(height - floor - 1.75, 0.0, np.minimum(limit, 71.0))
    return height - residual * density * 0.88


def bake(cache, rows, output=HERE.parent / "data" / "uplands.bin"):
    bins = {}
    count = 0
    records = {}
    fields = building_cells()
    for i, (label, lon, lat, rank) in rows.items():
        raw = sample(cache, lon, lat)
        h = trim_district(remove_spikes(raw), fields[i], lon, lat)
        field, e = choose(h, rank)
        assert field.min() > -500 and field.max() < 9000
        k = len(field)
        block = pack(field)
        bins[k] = bins.get(k, 0) + 1
        records[i] = struct.pack("<HBhH", i, k, int(field[0, 0]), len(block)) + block
        count += field.size
        if label in (
            "Hong Kong",
            "Rio de Janeiro",
            "San Francisco",
            "Shanghai",
            "New York",
            "Tokyo",
            "Bogota",
            "Vancouver",
            "Beijing",
        ):
            print(
                label,
                i,
                k,
                field.min(),
                field[k // 2, k // 2],
                field.max(),
                "error",
                round(e, 1),
                "bytes",
                len(block),
            )
    payload = struct.pack("<8sI", b"FTRIDGE1", len(records)) + b"".join(
        records.values()
    )
    output.write_bytes(payload)
    print(
        "Uplands",
        len(records),
        bins,
        count,
        "samples",
        len(payload),
        "bytes",
        digest(payload),
        flush=True,
    )


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("cache", type=Path)
    parser.add_argument("--refresh", action="store_true")
    parser.add_argument("--fetch-only", action="store_true")
    args = parser.parse_args()
    rows = {i: r for i, r in enumerate(sites(PLACES)) if r[3] >= 11}
    fetch(args.cache, rows, args.refresh)
    if not args.fetch_only:
        bake(args.cache, rows)


if __name__ == "__main__":
    main()
