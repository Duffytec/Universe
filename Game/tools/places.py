"""Bake Natural Earth populated places (v5.1.2 simple) into the offline world seed table.

Run python Game/tools/places.py optional/path/to/ne_10m_populated_places_simple.zip
No shapefile library, country boundaries, address data or map service required.
"""
import hashlib
import io
from pathlib import Path
import struct
import sys
import unicodedata
import urllib.request
import zipfile

URL = "https://naturalearth.s3.amazonaws.com/10m_cultural/ne_10m_populated_places_simple.zip"
SHA = "2963ee08f7743f13f37d5243acd77a2f7a510e26a36c7e04b920f1b381f2b251"


def records(raw):
    if hashlib.sha256(raw).hexdigest() != SHA:
        raise ValueError("Unexpected Natural Earth source version")
    with zipfile.ZipFile(io.BytesIO(raw)) as z:
        db = z.read("ne_10m_populated_places_simple.dbf")
    count, start, stride = struct.unpack_from("<IHH", db, 4)
    fields, off = {}, 1
    for i in range(32, start - 1, 32):
        name, width = db[i:i + 11].strip(b"\0").decode(), db[i + 16]
        fields[name] = slice(off, off + width)
        off += width
    assert off == stride
    for i in range(count):
        p = start + i * stride
        row = db[p:p + stride]
        if row[0] != 32:
            continue
        name = row[fields["nameascii"]].strip().decode("utf-8")
        label = unicodedata.normalize("NFKD", name).encode("ascii", "ignore").strip()[:63]
        x, y = [round(float(row[fields[k]]) * 1_000_000) for k in ("longitude", "latitude")]
        rank = int(row[fields["rank_max"]])
        assert abs(x) <= 180000000 and abs(y) <= 90000000 and 0 <= rank <= 16
        yield struct.pack("<iiBB", x, y, rank, len(label)) + label


if __name__ == "__main__":
    source = Path(sys.argv[1]).read_bytes() if len(sys.argv) > 1 else urllib.request.urlopen(URL, timeout=40).read()
    rows = list(records(source))
    blob = struct.pack("<8sI", b"FTTOWN01", len(rows)) + b"".join(rows)
    (Path(__file__).resolve().parents[1] / "data" / "places.bin").write_bytes(blob)
    print(len(rows), "sites,", len(blob), "bytes,", hashlib.sha256(blob).hexdigest())
