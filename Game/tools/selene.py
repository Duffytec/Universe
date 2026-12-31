"""Bake NASA CGI Moon Kit luminance and two angular slopes. No height inversion."""
import argparse
import hashlib
import subprocess
import tempfile
from pathlib import Path

import numpy as np
from PIL import Image
from planets import rgtc1

# https://science.nasa.gov/svs/cgi-moon-kit/
SOURCE = "https://assets.science.nasa.gov/content/dam/science/cds/svs/a000000/a004700/a004720/"
FILES = {
    "ldem_16.tif": "1ea42bf44f7e9d694f79c3afa7145f97fbf06cc67372067d9fe73dce43bad796",
    "lroc_color_16bit_srgb_4k.tif": "9731fa8af425b6c2f88f277ecca82bf8c603f3743894f64ed7b25c5bfefa22ff",
}
W, H = 4096, 2048


def load(root, name):
    path = root / name
    if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != FILES[name]:
        raise ValueError("Expected " + SOURCE + name)
    return Image.open(path)


def slopes(h):
    # Float TIFF is elevation in km, relative to 1737.4 km. Row zero points
    # north in a TIFF and south on the GPU. Correct longitude near the poles.
    pitch = np.float32(2 * np.pi * 1737.4 / W)
    metric = np.sin((np.arange(H, dtype="f4") + .5) * (np.pi / H))[:, None]
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) / (2 * pitch * np.maximum(.08, metric))
    dy = np.gradient(h, axis=0) / pitch
    return [Image.fromarray(np.rint(np.clip(128. + arr * 235., 0, 255)).astype("u1"))
            for arr in (dx, dy)]


def main():
    p = argparse.ArgumentParser()
    p.add_argument("source", type=Path)
    data = Path(__file__).resolve().parents[1] / "data"
    p.add_argument("--output", type=Path, default=data / "selene.bin")
    p.add_argument("--elevation", type=Path, default=data / "lola.bin")
    p.add_argument("--pack", type=Path, help="Path to the lunar_pack executable")
    opt = p.parse_args()
    raw = load(opt.source, "ldem_16.tif")
    if raw.mode != "F" or raw.size != (5760, 2880):
        raise ValueError("LOLA data format")
    height = np.asarray(raw.resize((W, H), Image.Resampling.LANCZOS))[::-1]
    wac = load(opt.source, "lroc_color_16bit_srgb_4k.tif")
    if wac.size != (W, H):
        raise ValueError("WAC data format")
    images = [wac.convert("L").transpose(Image.Transpose.FLIP_TOP_BOTTOM)] + slopes(height)
    output = opt.output.resolve()
    # Publish only the result that passed the native stream decoder's byte test.
    with tempfile.TemporaryDirectory(dir=output.parent) as directory:
        raw_atlas = Path(directory) / "full.bin"
        bake(images, raw_atlas)
        if opt.pack:
            packed = Path(directory) / "packed.bin"
            subprocess.run([opt.pack.resolve(), opt.elevation.resolve(), raw_atlas, packed], check=True)
            packed.replace(output)
        else:
            raw_atlas.replace(output)
    print(output.stat().st_size, hashlib.sha256(output.read_bytes()).hexdigest())


def bake(images, output):
    # Low resolution first. The runtime can display any complete prefix.
    with output.open("wb") as stream:
        for i in range(12, -1, -1):
            for img in images:
                level = img.resize((W >> i, max(1, H >> i)), Image.Resampling.LANCZOS)
                a = np.asarray(level)
                for j in range(0, len(a), 128):
                    stream.write(rgtc1(a[j:j + 128]))


if __name__ == "__main__":
    main()
