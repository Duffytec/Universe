"""Pack and independently check JPL Horizons geocentric lunar states.

python Game/tools/luna.py --fetch local-cache
Drop --fetch when moon-day.json and moon-half.json are already available.
"""
import argparse
import hashlib
import json
from pathlib import Path
import urllib.request
import numpy as np

DAY_URL = "https://ssd.jpl.nasa.gov/api/horizons.api?format=json&COMMAND=%27301%27&OBJ_DATA=NO&EPHEM_TYPE=VECTORS&CENTER=%27500%40399%27&START_TIME=%272040-01-01%2012%3A00%27&STOP_TIME=%272051-01-01%2012%3A00%27&STEP_SIZE=%271%20d%27&REF_PLANE=ECLIPTIC&REF_SYSTEM=ICRF&VEC_TABLE=2&OUT_UNITS=KM-S&CSV_FORMAT=YES"
OUT = Path(__file__).resolve().parents[1] / "data" / "luna.bin"


def vectors(root, half, fetch):
    name = root / ("moon-half.json" if half else "moon-day.json")
    if not name.exists() and fetch:
        url = DAY_URL
        if half:
            url = url.replace("2040-01-01%2012", "2040-01-02%2000").replace("2051-01-01%2012", "2051-01-01%2000")
        with urllib.request.urlopen(url, timeout=90) as stream:
            name.write_bytes(stream.read())
    src = json.loads(name.read_bytes())["result"]
    if not ("Earth (399)" in src and "Moon (301)" in src and "DE441" in src and "KM-S" in src):
        raise ValueError("Unexpected vector source")
    rows = src.split("$$SOE")[1].split("$$EOE")[0].strip().splitlines()
    body = [line.split(",") for line in rows]
    jd = np.asarray([float(words[0]) for words in body])
    target = 2466155 + (0.5 if half else 0.) + np.arange(4019 - int(half))
    if not np.array_equal(jd, target):
        raise ValueError("Unexpected epoch or interval")
    result = np.array([[float(t) for t in words[2:8]] for words in body])
    result[:, 3:6] *= 86400  # km per TDB day
    return result


def acceleration(velocities):
    # Differentiate a local degree-eight polynomial fitted to the velocity
    # samples. Use one-sided estimates only at the two ends.
    count = len(velocities)
    start = np.clip(np.arange(count) - 4, 0, count - 9)
    out = np.empty_like(velocities)
    for j in range(9):
        items = np.flatnonzero(np.arange(count) - start == j)
        moments = (np.arange(9, dtype=np.float64) - j) ** np.arange(9)[:, None]
        weights = np.linalg.solve(moments, np.eye(9)[1])
        out[items] = weights @ velocities[start[items, None] + np.arange(9)]
    return out


def main():
    args = argparse.ArgumentParser(description=__doc__)
    args.add_argument("directory", type=Path)
    args.add_argument("--fetch", action="store_true")
    ns = args.parse_args()
    if ns.fetch:
        ns.directory.mkdir(parents=True, exist_ok=True)
    data = vectors(ns.directory, False, ns.fetch)
    check = vectors(ns.directory, True, ns.fetch)
    table = np.c_[data, acceleration(data[:, 3:])]
    stored = np.rint(table * 1000)
    if not np.all(np.abs(stored) < 2**31):
        raise ValueError("Lunar state out of fixed-point range")
    # Quintic Hermite basis at t = 1/2. Half-day states do not enter the file.
    packed = stored.astype("<i4")
    p, v, a = np.split(packed.astype(float) / 1000, 3, axis=1)
    pred = .5 * (p[:-1] + p[1:]) + 5/32 * (v[:-1] - v[1:]) + 1/64 * (a[:-1] + a[1:])
    errors = np.linalg.norm(pred - check[:, :3], axis=1) * 1000
    print(len(errors), "midpoints, error in metres (mean/max)", errors.mean(), errors.max())
    if errors.max() > 50:
        raise ValueError("Check geocentric interpolation accuracy")
    OUT.write_bytes(b"FTLUNA01" + packed.tobytes())
    print(OUT.name, OUT.stat().st_size, hashlib.sha256(OUT.read_bytes()).hexdigest())


if __name__ == "__main__":
    main()
