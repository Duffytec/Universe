"""Convert HYG 4.1 (CC BY-SA 4.0) into a bounded, little-endian local sky."""
import csv
import hashlib
import pathlib
import struct
import sys

source = pathlib.Path(sys.argv[1])
if hashlib.sha256(source.read_bytes()).hexdigest() != "d9f69fd86bbf90a4e4d52b4c5c53eacfa6dfc0bfdef85bfd94f095e0bebe4ebd":
    sys.exit("Expected the original hygdata_v41.csv. See Game/data/NOTICE.md")
target = pathlib.Path(__file__).resolve().parents[1] / "data" / "hyg41.bin"
stars = bytearray()
names = []
spectra = {"": 0}
meta = bytearray()
with source.open(encoding="utf-8", newline="") as f:
    for row in csv.DictReader(f):
        d, m = float(row["dist"]), float(row["mag"])
        if d >= 100000 or (d > 40 and m > 8 and not row["proper"]):
            continue
        index = len(stars) // 24
        pos = [float(row[k]) for k in ("x", "y", "z")] if d else [0, 0, 0]
        stars += struct.pack("<5fI", *pos, float(row["absmag"]), float(row["ci"] or 0.65), int(row["id"]))
        key = row["spect"].strip()
        code = spectra.setdefault(key, len(spectra))
        assert code < 32768 and len(key) < 16 and key.isascii()
        meta += struct.pack("<H", code | (0 if row["ci"] else 0x8000))
        if row["proper"]:
            names.append(f'{index} {row["proper"]}')
target.write_bytes(stars)
table = b"".join(struct.pack("<16s", name.encode("ascii")) for name in spectra)
target.with_suffix(".spectra").write_bytes(struct.pack("<II",len(stars)//24,len(spectra))+meta+table)
target.with_suffix(".txt").write_bytes(("\n".join(names) + "\n").encode())
print(len(stars) // 24, "sources,", len(names), "names,", len(stars), "bytes")
