"""Pack shaded albedo and two-channel normals for the landscape.

Source files are verified against the pinned CC0 assets in habitat.json.
Run this script with --fetch to populate an empty input directory, then
export the vegetation meshes with Blender as explained in data/NOTICE.md.
"""
from pathlib import Path
import argparse
import hashlib
import json
import urllib.request

import numpy as np
from PIL import Image

from planets import rgtc1

HERE = Path(__file__).resolve().parent
OUTPUT = HERE.parent / "data"
SOURCE = HERE / "habitat.json"
USER_AGENT = "FarTide/3.0 (https://github.com/Duffytec/Universe; offline game scenery builder)"
MATERIALS = ("leafy_grass", "rocky_terrain_02", "rock_face_04", "asphalt_03")


def check(folder, fetch):
    entries = json.loads(SOURCE.read_text("utf8"))
    for rel, fingerprint, url in entries:
        item = folder / rel
        if fetch and not item.exists():
            item.parent.mkdir(parents=True, exist_ok=True)
            req = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
            with urllib.request.urlopen(req, timeout=180) as response:
                buf = response.read()
                if hashlib.sha256(buf).hexdigest() != fingerprint:
                    raise ValueError(f"Unexpected contents for {rel}")
                item.write_bytes(buf)
        if hashlib.sha256(item.read_bytes()).hexdigest() != fingerprint:
            raise ValueError(f"Invalid source {rel}")


def surface(folder, key):
    def read(tag, mode):
        path = folder / key / f"{key}_{tag}_1k.jpg"
        return np.asarray(Image.open(path).convert(mode), dtype=np.float32) if path.is_file() else None

    color, normal, cavity = read("diff", "RGB"), read("nor_gl", "RGB"), read("ao", "L")
    if cavity is not None:
        color *= (.56 + .44 / 255. * cavity[:, :, None])
    # Normalize by material, retain scanned fine colour variation.
    avg = color.mean((0, 1))
    color = color * (np.array([108., 108., 108.]) / np.maximum(avg, 1.))
    source = Image.fromarray(np.clip(color, 0., 255.).astype("u1"))
    nor = Image.fromarray(normal.astype("u1"))
    return source, nor


def pack_ground(folder, path):
    materials = [surface(folder, key) for key in MATERIALS]
    with path.open("wb") as f:
        f.write(b"FTSOIL01")
        for channel in range(2):
            for lod in range(10):
                n = 512 >> lod
                for material in materials:
                    img = material[channel].resize((n, n), Image.Resampling.LANCZOS)
                    rgba = np.asarray(img)[::-1]
                    if channel:
                        a = np.frombuffer(rgtc1(rgba[:, :, 0]), dtype="<u8")
                        b = np.frombuffer(rgtc1(rgba[:, :, 1]), dtype="<u8")
                        f.write(np.stack((a, b), axis=1).tobytes())
                    else:
                        f.write(rgba.tobytes())
    print(path.name, path.stat().st_size, hashlib.sha256(path.read_bytes()).hexdigest())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--fetch", action="store_true")
    args = parser.parse_args()
    check(args.directory, args.fetch)
    pack_ground(args.directory, OUTPUT / "soil.bin")
