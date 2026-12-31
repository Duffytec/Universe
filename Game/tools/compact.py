"""Pack sequential artwork in independent 64 KiB blocks, never at game startup.

Usage after regenerating artwork: python Game/tools/compact.py [glyphs vehicles ...]
For maps run python Game/tools/compact.py --maps --data <installation>/data
Only run that step on a staged copy. The terrain generation tools use the raw source maps.
Use imagecodecs 2026.11.11 (LZ4 high compression). No Python dependency in the player.
"""

import argparse
import tempfile
from hashlib import sha256
from pathlib import Path
from struct import pack, unpack_from

import imagecodecs as codec

NAMES = ["arcades", "fleet", "glyphs", "grove", "milky", "night", "planets", "roofing", "vehicles", "walls"]
MAPS = [
    "built", "climate", "earth.bc7", "landcover", "lanes", "lowlands",
    "overflight", "range.bc7", "relief", "shops", "tidal",
]
ROOT = Path(__file__).resolve().parents[1] / "data"
TAG = b"FTLZ4B01"
STEP = 65536


def encode(raw):
    if not 0 < len(raw) <= 64 * 1024 * 1024:
        raise ValueError("Unexpected art size")
    output = bytearray(TAG + pack("<I", len(raw)))
    for at in range(0, len(raw), STEP):
        block = raw[at : at + STEP]
        frame = codec.lz4_encode(block, level=10, hc=True, header=False) if block.strip(b"\0") else b""
        if len(frame) >= len(block):
            frame = block
        output.extend(pack("<I", len(frame)))
        output.extend(frame)
    return output


def decode(packed):
    if packed[:8] != TAG:
        raise ValueError("Missing art header")
    size = unpack_from("<I", packed, 8)[0]
    if not 0 < size <= 64 * 1024 * 1024:
        raise ValueError("Bad unpacked size")
    raw = bytearray()
    at = 12
    while len(raw) < size:
        n = min(size - len(raw), STEP)
        length = unpack_from("<I", packed, at)[0]
        at += 4
        if length > n or at + length > len(packed):
            raise ValueError("Bad block extent")
        data = packed[at : at + length]
        at += length
        if length == 0:
            data = bytes(n)
        elif length != n:
            data = codec.lz4_decode(bytes(data), header=False, out=n)
        if len(data) != n:
            raise ValueError("Short decode")
        raw.extend(data)
    if at != len(packed):
        raise ValueError("Unexpected trailer")
    return bytes(raw)


def convert(directory, name, check=False, source=None):
    if name in MAPS and not check and directory.resolve() == ROOT.resolve():
        raise ValueError("Use --data on the installation copy. Survey tools read the raw source grids.")
    if name not in NAMES and name not in MAPS:
        raise ValueError(f"No streaming reader for {name}")
    path = directory / (name if "." in name else name + ".bin")
    original = path.read_bytes()
    packed = original.startswith(TAG)
    if check and not packed:
        raise ValueError(f"Unpacked development source {path}")
    raw = decode(original) if packed else original
    if source and (source / path.name).read_bytes() != raw:
        raise ValueError(f"Mismatch with reference {path}")
    payload = original if packed else encode(raw)
    if not packed:
        if decode(payload) != raw:
            raise ValueError(f"Conversion failed {path}")
        with tempfile.NamedTemporaryFile(dir=directory, delete=False) as f:
            tmp = Path(f.name)
            f.write(payload)
        try:
            if path.read_bytes() != raw or tmp.read_bytes() != payload:
                raise RuntimeError("Source or output changed")
            tmp.replace(path)
        finally:
            tmp.unlink(missing_ok=True)
    print(name, len(raw), len(payload), sha256(raw).hexdigest(), flush=True)
    return len(raw), len(payload)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("names", nargs="*")
    parser.add_argument("--data", type=Path, default=ROOT)
    parser.add_argument("--compare", type=Path, help="Directory of byte-exact uncompressed originals")
    parser.add_argument("--check", action="store_true", help="Only read and verify existing packages")
    parser.add_argument("--maps", action="store_true", help="Pack the startup maps in a staged release")
    options = parser.parse_args()
    if options.maps and options.names:
        parser.error("--maps selects the map group. Omit individual names.")
    names = MAPS if options.maps else options.names or NAMES
    stats = [convert(options.data, n, options.check, options.compare) for n in names]
    print("Totals", *map(sum, zip(*stats)))
