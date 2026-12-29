"""Extract the official point catalogue used by berth_pack (standard library)."""

import argparse
import hashlib
from pathlib import Path
import struct
from urllib.request import urlopen
import zipfile

URL = "https://naciscdn.org/naturalearth/10m/cultural/ne_10m_ports.zip"
DIGEST = "1824cccd897a6c2ad546abbaf1f3545d51cff4bddfbda40244a1ad1ab1e4371d"


def main():
    cli = argparse.ArgumentParser()
    cli.add_argument("archive", type=Path)
    cli.add_argument("points", type=Path)
    args = cli.parse_args()
    if args.archive.exists():
        body = args.archive.read_bytes()
    else:
        with urlopen(URL, timeout=30) as f:
            body = f.read(200000)
    if hashlib.sha256(body).hexdigest() != DIGEST:
        raise ValueError("Check the version of the Natural Earth 10m port catalogue")
    if not args.archive.exists():
        args.archive.write_bytes(body)
    records = []
    with zipfile.ZipFile(args.archive) as z:
        data = z.read("ne_10m_ports.shp")
        names = z.read("ne_10m_ports.dbf")
        count, start, stride = struct.unpack_from("<IHH", names, 4)
        for i in range(count):
            kind, lon, lat = struct.unpack_from("<idd", data, 108 + 28 * i)
            if kind != 1 or not (-90 <= lat <= 90 and -180 <= lon <= 180):
                raise ValueError(f"Unexpected geometry at record {i}")
            pos = start + stride * i + 85
            name = names[pos : pos + 50].decode("utf-8").strip()
            records.append(f"{i}\t{lon:.9f}\t{lat:.9f}\t{name}\n")
    args.points.write_text("".join(records), encoding="utf-8", newline="\n")
    print("Extracted", len(records), "ports")


if __name__ == "__main__":
    main()
