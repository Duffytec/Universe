"""Sample JRC 2018 built height into eight bytes per Natural Earth place.

Usage: python Game/tools/heights.py build/height-sources
NumPy is the only third party module. Fetches only overview bands and
index ranges pinned in heights.json. Game startup never loads a GeoTIFF.
"""

import concurrent.futures, hashlib, json, pathlib, struct, sys, time, urllib.request, zlib
import numpy as np

HERE = pathlib.Path(__file__).resolve().parent
manifest = json.loads((HERE / "heights.json").read_text(encoding="utf8"))
layers = manifest["sources"]
base = (
    pathlib.Path(sys.argv[1])
    if len(sys.argv) > 1
    else pathlib.Path("build/height-sources")
)


# Restricted to these two known tiled, single-channel, little-endian COGs.
def parse(data):
    big = data[2] == 43

    def scalar(f, i):
        return struct.unpack_from("<" + f, data, i)[0]

    cur = scalar("Q", 8) if big else scalar("I", 4)
    levels = []
    while cur:
        n = scalar("Q" if big else "H", cur)
        cur += 8 if big else 2
        fields = {}
        for j in range(n):
            tag, ty, c, addr = struct.unpack_from(
                "<HHQQ" if big else "<HHII", data, cur
            )
            fields[tag] = (addr, ty, c)
            cur += 20 if big else 12
        levels.append(fields)
        cur = scalar("Q" if big else "I", cur)
    return levels


def fetch(i, start, stop):
    key = f"{i}_{start}_{stop}"
    digest = manifest["ranges"][key]
    p = base / (key + ".bin")
    if p.exists():
        b = p.read_bytes()
    else:
        req = urllib.request.Request(
            layers[i], headers={"Range": f"bytes={start}-{stop}"}
        )
        with urllib.request.urlopen(req, timeout=65) as r:
            if r.status != 206:
                raise IOError("Missing TIFF range response")
            b = r.read(stop - start + 2)
    if hashlib.sha256(b).hexdigest() != digest:
        raise ValueError("Unexpected source bytes at " + key)
    if not p.exists():
        p.write_bytes(b)
    return b


def tiles(i, level=3):
    h = parse(fetch(i, 0, 65535))
    q = h[level]
    b = fetch(i, h[3][324][0], h[5][324][0] - 1)

    def ints(k):
        offset, ty, n = q[k]
        return np.frombuffer(
            b, "<u8" if ty == 16 else "<u4", count=n, offset=offset - h[3][324][0]
        ).astype("int64")

    return q, ints(324), ints(325)


def bands(i):
    q, a, b = tiles(i)
    k = 0
    chunks = []
    while k < len(a):
        end = k + 1
        while end < len(a) and a[end] + b[end] - a[k] < 4 * 1024 * 1024:
            end += 1
        chunks.append((i, int(a[k]), int(a[end - 1] + b[end - 1] - 1), k, end))
        k = end
    return chunks


def obtain(args):
    for n in range(4):
        try:
            return len(fetch(*args[:3]))
        except Exception as e:
            if n == 3:
                raise
            time.sleep(1.0 + n)


def sites(source):
    data = source.read_bytes()
    magic, n = struct.unpack_from("<8sI", data)
    assert magic == b"FTTOWN01"
    pos = 12
    rows = []
    for i in range(n):
        x, y, k, l = struct.unpack_from("<iiBB", data, pos)
        pos += 10
        rows.append((data[pos : pos + l].decode("ascii"), x * 1e-6, y * 1e-6, k))
        pos += l
    assert pos == len(data)
    return rows


def extract(rows):
    # Invert the World Mollweide grid transform at the Natural Earth point.
    lon, lat = np.deg2rad(np.array([r[1:3] for r in rows])).T
    theta = lat.copy()
    for step in range(18):
        theta -= (2.0 * theta + np.sin(2.0 * theta) - np.pi * np.sin(lat)) / np.maximum(
            0.000001, 2.0 + 2.0 * np.cos(2.0 * theta)
        )
    x = 2.0 * np.sqrt(2.0) / np.pi * 6378137.0 * lon * np.cos(theta)
    y = np.sqrt(2.0) * 6378137.0 * np.sin(theta)
    m = 7
    coords = np.arange(-m, m + 1, dtype=int)
    p, q = np.meshgrid(coords, coords)
    x = ((x + 18041000.0) * 45103.0 / 36082000.0).astype(int)[:, None] + p.ravel()
    y = ((9000000.0 - y) * 22500.0 / 18000000.0).astype(int)[:, None] + q.ravel()
    ok = (x >= 0) & (x < 45103) & (y >= 0) & (y < 22500)
    ids = np.where(ok, x // 512 + (y // 512) * 89, -1).ravel()
    ix = (x % 512 + y % 512 * 512).ravel()
    order = ids.argsort()
    bound = np.searchsorted(ids[order], np.arange(3917))
    values = np.zeros((2, x.size), dtype="f4")
    for i in [0, 1]:
        h, a, b = tiles(i)
        for layer, start, stop, k, end in bands(i):
            buf = fetch(i, start, stop)
            for j in range(k, end):
                if bound[j] == bound[j + 1]:
                    continue
                mask = order[bound[j] : bound[j + 1]]
                d = zlib.decompress(buf[a[j] - start : a[j] - start + b[j]])
                assert len(d) == 4 * 512 * 512
                values[i, mask] = np.frombuffer(d, "<f4")[ix[mask]]
    return values.reshape(2, len(rows), 2 * m + 1, 2 * m + 1)


def profiles(values):
    # These are regional guides, not heights of individual surveyed buildings.
    # At native 100 m resolution ANBH is mean building height, AGBH is volume
    # divided by cell area. Their ratio on overviews is only a density proxy.
    result = bytearray()
    y, x = np.mgrid[-7:8, -7:8]
    d = np.hypot(x, y)
    for a, b in values.transpose(1, 0, 2, 3):
        good = (a > 1.0) & (b > 0.005)
        if good.sum() < 3:
            result += bytes(8)
            continue
        central = good & (d <= 2.3)
        if np.count_nonzero(central) < 3:
            central = good
        core = float(np.quantile(a[central], 0.64))
        typical = float(np.quantile(a[good], 0.50))
        peak = float(np.max(a[good]))
        high = float(np.quantile(a[good], 0.95))
        density = float(np.sum(b[good]) / np.sum(a[good]))
        # Direction of highest clustered volume. No claim to actual street locations.
        weight = (
            good
            * np.maximum(0.0, a - typical)
            * np.maximum(0.0, b)
            / (1.0 + 0.13 * d * d)
        )
        offset = [np.sum(weight * q) / max(0.01, np.sum(weight)) for q in (x, y)]
        n = [
            4 * core,
            4 * typical,
            3 * high,
            2 * peak,
            255 * density,
            128 + 22 * offset[0],
            128 + 22 * offset[1],
            good.sum(),
        ]
        result += np.clip(np.rint(n), 0, 255).astype("u1").tobytes()
    return result


def districts(rows, values):
    # At the larger centres retain the neighbourhood, not just its mean.
    # One byte per 800 m cell: square-root height and a density proxy.
    net, gross = values
    chosen = np.flatnonzero(np.array([row[3] for row in rows]) >= 11)
    valid = (net > 1.0) & (gross > 0.005)
    height = np.clip(np.rint(2.0 * np.sqrt(np.maximum(0.0, net))), 1, 15).astype("u1")
    filled = np.clip(np.rint(24.0 * gross / np.maximum(1.0, net)), 1, 15).astype("u1")
    layers = np.where(valid, height * 16 + filled, 0).astype("u1")
    out = bytearray(struct.pack("<8sI", b"FTGRID01", len(chosen)))
    for i in chosen:
        out += struct.pack("<H", int(i)) + layers[i].tobytes()
    return out


if __name__ == "__main__":
    source = HERE.parent / "data" / "places.bin"
    if hashlib.sha256(source.read_bytes()).hexdigest() != manifest["places"]:
        raise ValueError("These records must match the Natural Earth gazetteer")
    rows = sites(source)
    base.mkdir(parents=True, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as ex:
        for i in range(2):
            list(ex.map(obtain, bands(i)))
    values = extract(rows)
    grid = districts(rows, values)
    (HERE.parent / "data" / "built.bin").write_bytes(grid)
    print("districts", len(grid), hashlib.sha256(grid).hexdigest())
    p = profiles(values)
    assert len(p) == 8 * len(rows)
    b = struct.pack("<8sI", b"FTCITY01", len(rows)) + p
    (HERE.parent / "data" / "heights.bin").write_bytes(b)
    print(len(rows), sum(n > 0 for n in p[7::8]), len(b), hashlib.sha256(b).hexdigest())
