"""Repack Beck et al. (2023) climate classes, doi:10.6084/m9.figshare.21789074.v2.

python Game/tools/climate.py /path/to/koppen_geiger_tif.zip
Source https://ndownloader.figshare.com/files/61012822 (CC BY 4.0).
"""

import hashlib
from io import BytesIO
from pathlib import Path
import sys
import zipfile

import numpy as np
from PIL import Image

from landcover import encode


def bake(archive):
    with zipfile.ZipFile(archive) as collection:
        tif = collection.read("1991_2020/koppen_geiger_0p1.tif")
    if (
        hashlib.sha256(tif).hexdigest()
        != "59b749fe6711e72c720ff903044eb0efb4373524ee434740ed7384a0284c155b"
    ):
        raise ValueError("unexpected climate raster")
    with Image.open(BytesIO(tif)) as image:
        if image.mode != "P" or image.size != (3600, 1800):
            raise ValueError("unexpected grid")
        cells = np.asarray(image)
    result = encode(cells, 240, b"FTKG2020")
    # Verify all samples, including oceans and the antimeridian, before writing.
    data = iter(result[8:])
    decoded = bytearray()
    for value in data:
        run = 1 + (value & 7)
        if run == 8:
            run += next(data)
        if len(decoded) % 240 + run > 240:
            raise ValueError("run crosses a scan block")
        decoded += bytes([value >> 3]) * run
    if bytes(decoded) != cells.tobytes():
        raise ValueError("climate grid failed round trip")
    target = Path(__file__).resolve().parents[1] / "data" / "climate.bin"
    target.write_bytes(result)
    print(
        f"{cells.size:,} cells, {len(result):,} bytes, {hashlib.sha256(result).hexdigest()}"
    )


if __name__ == "__main__":
    bake(Path(sys.argv[1]))
