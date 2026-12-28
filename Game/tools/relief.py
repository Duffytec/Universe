"""Make the signed five-arc-minute ETOPO overview. Offline build only.

Download the 60s surface elevation GeoTIFF from
https://www.ngdc.noaa.gov/mgg/global/relief/ETOPO2022/data/60s/60s_surface_elev_gtif/ETOPO_2022_v1_60s_N90W180_surface.tif
See data/NOTICE.md for the NOAA/NCEI citation.
"""

import argparse
import hashlib
from pathlib import Path

import numpy as np
from PIL import Image

SHA256 = "9d27d4b8ea8e76977e2988bca667d7c8fa68b927355feffcddd6b4875a7fd08e"


def compressed(data):
    """Group eight horizontal differences into a whole number of bytes.

    One byte stores two widths. Every row begins at 128 (sea level).
    Narrow groups decode without a variable-length bitstream per sample.
    """
    data = np.asarray(data, dtype="u1")
    assert data.shape == (2160, 4320)
    delta = np.diff(data, axis=1, prepend=np.full((2160, 1), 128, "u1")).view("i1")
    d = delta.reshape(-1, 8).astype("i2")
    code = (np.abs(d) * 2 - (d < 0)).astype("u1")
    bits = np.ceil(np.log2(1.0 + code.max(1))).astype("u1")
    width = bits[::2] | (bits[1::2] << 4)
    out = np.zeros((len(bits), 8), dtype="u1")
    for n in range(1, 9):
        row = bits == n
        accum = np.sum(
            code[row].astype("u8") << (np.arange(8, dtype="u8") * n), 1, dtype="<u8"
        )
        out[row] = accum.view("u1").reshape(-1, 8)
    return b"FTREL006" + width.tobytes() + out[np.arange(8) < bits[:, None]].tobytes()


def pack(source, target):
    h = hashlib.sha256()
    with source.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    if h.hexdigest() != SHA256:
        raise ValueError("Expected the NOAA ETOPO_2022_v1_60s_N90W180_surface.tif")
    Image.MAX_IMAGE_PIXELS = 240_000_000
    data = np.empty((2160, 4320), dtype="u1")
    rms = worst = 0.0
    with Image.open(source) as img:
        assert img.mode == "F" and img.size == (21600, 10800)
        for start in range(0, 2160, 40):
            a = np.asarray(img.crop((0, start * 5, 21600, (start + 40) * 5)))
            assert np.isfinite(a).all() and -12000.0 < a.min() < a.max() < 9000.0
            mean = a.reshape(40, 5, 4320, 5).mean(axis=(1, 3), dtype=np.float64)
            code = np.rint(np.sign(mean) * np.sqrt(np.abs(mean) / 0.75))
            assert code.min() > -128 and code.max() < 128
            data[start : start + 40] = code + 128
            error = np.abs(code * np.abs(code) * 0.75 - mean)
            rms += (error * error).sum()
            worst = max(worst, error.max())
    target.write_bytes(compressed(data))
    print(
        f"{target} {target.stat().st_size} bytes  quantization RMS {np.sqrt(rms / data.size):.2f} m,"
        f" maximum {worst:.2f} m relative to 5' means"
    )


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("source", type=Path)
    p.add_argument(
        "--output",
        type=Path,
        default=Path(__file__).resolve().parents[1] / "data" / "relief.bin",
    )
    args = p.parse_args()
    pack(args.source, args.output)
