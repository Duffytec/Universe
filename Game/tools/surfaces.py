"""Pack CC0 snow data and the public-domain Earth atlas into GPU channels.
Usage: python Game/tools/surfaces.py Snow010A_1K-JPG.zip NE1_50M_SR_W.zip"""

from pathlib import Path
import sys, io, zipfile, hashlib
import numpy as np
from PIL import Image
from bptc import write_map

out = Path(__file__).resolve().parents[1] / "data"


def verify(path, digest):
    path = Path(path)
    if hashlib.sha256(path.read_bytes()).hexdigest() != digest:
        raise ValueError(f"Unexpected archive {path}")
    return zipfile.ZipFile(path)


with verify(
    sys.argv[1], "06852017cc69c885b4ee375f4dc8cf16184456b7f6f02de821fb7d2f3cbe8768"
) as z:

    def plane(name):
        im = Image.open(io.BytesIO(z.read("Snow010A_1K-JPG_" + name + ".jpg")))
        assert im.size == (1024, 1024)
        return np.asarray(im).astype(np.float32)

    normal = plane("NormalGL")[:, :, :2]
    mean = plane("Color") @ np.array([0.213, 0.715, 0.072])
    value = mean * plane("AmbientOcclusion") / 255.0
    snow = np.dstack((normal, value, plane("Roughness"))).round().astype("u1")
    write_map(out / "snow.bc7", snow)
    print("Snow", snow.shape)
with verify(
    sys.argv[2], "9e85417223414bbed425aea5dca0f0b4c5661fc94d4f14494140a21a08dfa450"
) as z:
    atlas = Image.open(io.BytesIO(z.read("NE1_50M_SR_W/NE1_50M_SR_W.tif")))
    assert atlas.size == (10800, 5400) and atlas.mode == "RGB"
    # RGB8 mip zero, south-to-north to match the land mask.
    earth = np.asarray(atlas.resize((2048, 1024), Image.Resampling.LANCZOS))[
        ::-1
    ].copy()
    write_map(out / "earth.bc7", earth)
    print("Earth", earth.shape)
