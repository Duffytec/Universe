"""Repack the original Solar System Scope CC BY 4.0 maps for GL 3.3.
Run with a directory containing the original files, or --fetch DIR to fill it.
Source and credits: https://www.solarsystemscope.com/textures/
"""
from pathlib import Path
import argparse
import hashlib
import urllib.request
import numpy as np
from PIL import Image

BASE = "https://www.solarsystemscope.com/textures/download/"
MAPS = {
    "2k_mercury.jpg": "5a5c80607f643496bac9a631e71957def35ed788895f18b678ac849c2b38e48a",
    "2k_venus_atmosphere.jpg": "225012ad4911730605c4e189ca2a3bf674fce50cc48aab4102b936b47d6991ac",
    "2k_earth_daymap.jpg": "767ee1dc6eb3802699bfccf6f264880f8acd0b80de3191cd24984fe279b07b7c",
    "2k_mars.jpg": "2d187f3e77a98eaa8cea5f4cc722f633c122ef170b9e94ace6b5fb6cbc3f8e01",
    "2k_jupiter.jpg": "b0f04d005350252636b0e3396fc592548cbd9e9126b269d32d5c6abd4b0e4f2b",
    "2k_saturn.jpg": "54a900ca9bf7ab62e70f862852759abdf342e6d6436a95a2fe9ebdb6bcd3bbac",
    "2k_uranus.jpg": "d15239d46f82d3ea13d2b260b5b29b2a382f42f2916dae0694d0387b1204a09d",
    "2k_neptune.jpg": "cb42ea82709741d28b0af44d8b283cbc6dbd0c521a7f0e1e1e010ade00977df6",
    "2k_moon.jpg": "2764ba6535ea0481a062846ee033cc7a909dae05b31a8fd13f3e98f3a7fd92bd",
    "2k_earth_clouds.jpg": "fffd7f68d41b37274822150e54a6ef605af1d3ec35624d9f628c3b896bfa42ed",
    "2k_saturn_ring_alpha.png": "4b0644b2f3ef259fd0bfaedd9dc52f9e7d9738f65f50363e8c4dd19f650d7334",
}
OUT = Path(__file__).resolve().parents[1] / "data" / "planets.bin"
WIDTH, HEIGHT = 1536, 768


def read_source(directory, name, fetch):
    file = directory / name
    if fetch and not file.is_file():
        with urllib.request.urlopen(BASE + name, timeout=45) as stream:
            data = stream.read()
        if hashlib.sha256(data).hexdigest() != MAPS[name]:
            raise ValueError("Unexpected source bytes for " + name)
        file.write_bytes(data)
    if hashlib.sha256(file.read_bytes()).hexdigest() != MAPS[name]:
        raise ValueError("Unexpected local bytes for " + name)
    return Image.open(file)


def rgtc1(plane):
    """One 8-byte unsigned RGTC1 block per 4x4 luminance tile."""
    h, w = plane.shape
    data = np.pad(plane, ((0, -h % 4), (0, -w % 4)), mode="edge")
    pixels = data.reshape((h + 3) // 4, 4, (w + 3) // 4, 4).transpose(0, 2, 1, 3)
    pixels = pixels.reshape(-1, 16).astype(np.int32)
    hi, lo = pixels.max(axis=1), pixels.min(axis=1)
    span = np.maximum(hi - lo, 1)[:, None]
    rank = (7 * (hi[:, None] - pixels) + span // 2) // span
    index = np.array([0, 2, 3, 4, 5, 6, 7, 1], dtype=np.uint8)[rank]
    blocks = hi.astype(np.uint64) | (lo.astype(np.uint64) << 8)
    for j in range(16):
        blocks |= index[:, j].astype(np.uint64) << (16 + 3 * j)
    return blocks.astype("<u8").tobytes()


def chain(stream, images, w, h, luminance):
    while True:
        for image in images:
            level = np.asarray(image.resize((w, h), Image.Resampling.LANCZOS))[::-1]
            stream.write(rgtc1(level) if luminance else level[:, :, :2].tobytes())
        if w == h == 1:
            break
        w, h = max(1, w // 2), max(1, h // 2)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    parser.add_argument("--fetch", action="store_true")
    args = parser.parse_args()
    if args.fetch:
        args.directory.mkdir(parents=True, exist_ok=True)
    luma, chroma = [], []
    for name in MAPS:
        image = read_source(args.directory, name, args.fetch)
        if name.endswith(".png"):
            ring = image.convert("RGBA").resize((2048, 1), Image.Resampling.BOX)
            continue
        if image.size != (2048, 1024):
            raise ValueError("Unexpected size of " + name)
        y, cb, cr = image.convert("YCbCr").split()
        luma.append(y)
        # Resize chroma channels independently. PIL "LA" would premultiply the
        # first chroma component by the second when downsampling.
        chroma.append(Image.merge("RGB", (cb, cr, cb)))
    with OUT.open("wb") as stream:
        stream.write(b"FTPLAN01")
        chain(stream, luma, WIDTH, HEIGHT, True)
        chain(stream, chroma, WIDTH // 4, HEIGHT // 4, False)
        stream.write(ring.tobytes())
    print(OUT.name, OUT.stat().st_size, hashlib.sha256(OUT.read_bytes()).hexdigest())


if __name__ == "__main__":
    main()
