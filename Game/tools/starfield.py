"""Bake the far sidereal background. See data/NOTICE.md for sources and licensing.
uv run --with OpenEXR --with pillow --with numpy python Game/tools/starfield.py build/v3/refs/Stars
"""
import csv
import hashlib
from pathlib import Path
import sys
import numpy as np
import OpenEXR
from PIL import Image

W, H = 3072, 1536
data = Path(__file__).resolve().parents[1] / "data"
source = Path(sys.argv[1])
mw = source / "milkyway_2020_8k.exr"
ngc = source / "NGC/database_files/NGC.csv"


def check(path, sha):
    with path.open("rb") as f:
        digest = hashlib.file_digest(f, "sha256").hexdigest()
    if digest != sha:
        raise ValueError(f"{path}: {digest}")


check(mw, "361d1961647af073b3b3e4aea4fca85f15b3c9d915e0c8c4befb02520dadd10a")
check(ngc, "f02f85165c06ff79dbea74f8d20987cc49a3b73af722d4667a8d9ccbdf7ed195")


def raster():
    # The celestial EXR starts in the north, right ascension increases to
    # the left. Game textures start in the south and increase to the right.
    sky = OpenEXR.File(str(mw)).channels()["RGB"].pixels
    rgb = np.empty((H, W, 3), np.float32)
    for channel in range(3):
        arr = np.clip(sky[::-1, ::-1, channel].astype("f"), 0, .33)
        rgb[:, :, channel] = np.asarray(Image.fromarray(arr).resize((W, H), Image.Resampling.LANCZOS))
    del sky
    avg = np.maximum(rgb.mean(axis=2, keepdims=True), .00002)
    # A restrained display stretch in low light, with a cooler black point.
    value = .69 * (1. - np.exp(-7.85 * np.maximum(0, avg - .00046) ** .9))
    chroma = np.clip((rgb - avg) / (avg + .005), -.43, .51)
    return value * ((.818, .968, 1.218) + 1.31 * chroma)


def degrees(angle):
    a, m, s = map(float, angle.lstrip("+-").split(":"))
    return (-1 if angle.startswith("-") else 1) * (a + m / 60 + s / 3600)


def nebulae(canvas):
    # Exponential disks + subpixel elliptical core. This models apparent
    # structure using catalogue measurements, not photographic morphology.
    count = 0
    with ngc.open(encoding="utf-8") as csvfile:
        for row in csv.DictReader(csvfile, delimiter=";"):
            mag = float(row["V-Mag"] or row["B-Mag"] or 99)
            if row["Type"] != "G" or not row["MajAx"] or mag >= 12:
                continue
            # Both Magellanic Clouds are already resolved in Gaia.
            if row["Name"] == "NGC0292":
                continue
            dec = degrees(row["Dec"])
            x = (degrees(row["RA"]) / 24 + .5) % 1 * W - .5
            y = (dec / 180 + .5) * H - .5
            co = max(.015, np.cos(np.radians(dec)))
            a = H / (180 * 120) * float(row["MajAx"])
            b = H / (180 * 120) * float(row["MinAx"] or row["MajAx"])
            theta = np.radians(float(row["PosAng"] or 0))
            dx = int((1.65 * a + 3) / co) + 1
            dy = int(1.65 * a + 3) + 1
            j, i = np.mgrid[max(0, int(y)-dy):min(H, int(y)+dy+1), int(x)-dx:int(x)+dx+1]
            east, north = (i - x)*co, j - y
            u = east*np.sin(theta) + north*np.cos(theta)
            v = east*np.cos(theta) - north*np.sin(theta)
            r = np.sqrt(u*u/(a*a+.51) + v*v/(b*b+.43))
            peak = min(.41, .054 * 10**(.151 * (10 - mag)))
            # Position angle is measured from north through east.
            elliptic = row["Hubble"].startswith("E")
            contrast = np.ones_like(r)
            if not elliptic and a > 2.2:
                pitch = np.arctan2(v / max(.1, b), u / a) - np.log(r+.12)*3
                contrast += .24 * np.sin(2*pitch) - .11 * np.sin(4*pitch)
            disk = peak * np.exp(-2.33*r) * contrast
            core = .83 * peak * np.exp(-4.7*r*r)
            tint = (1., .881, .713) if elliptic else (.782, .91, 1.12)
            canvas[j, i % W] += disk[:, :, None]*tint + core[:, :, None]*(1., .897, .741)
            count += 1
    return count


def pack(rgb):
    # Y at full resolution and two signed differences per 4x4 block.
    # Decode once into the existing sky textures. No extra texture units.
    rgb = np.clip(rgb*255, 0, 255).astype("f")
    y = (rgb[..., 0] + 2*rgb[..., 1] + rgb[..., 2]) * .25
    def chroma(channel):
        delta = (rgb[..., channel] - y).reshape(H//4, 4, W//4, 4)
        return np.clip(np.rint(delta.mean(axis=(1, 3))), -127, 127).astype("i1")
    path = data / "milky.bin"
    with path.open("wb") as output:
        np.rint(y).astype("u1").tofile(output)
        np.stack((chroma(0), chroma(2)), axis=2).tofile(output)
    print(path, path.stat().st_size, "Y", np.percentile(y, [5, 50, 90, 99, 99.9]))


sky = raster()
print("OpenNGC galaxies", nebulae(sky))
pack(sky)
