"""Pack 16 samples/degree laser altimetry in page-addressable 8x8 blocks."""
import hashlib
from pathlib import Path
import sys

import numpy as np
from selene import load


def bake(root):
    raw = load(root, "ldem_16.tif")
    if raw.mode != "F" or raw.size != (5760, 2880):
        raise ValueError("LOLA data format")
    field = np.asarray(raw) * 1000.
    print("height range [m]", field.min(), field.max())
    out = Path(__file__).resolve().parents[1] / "data" / "lola.bin"
    with out.open("wb") as stream:
        stream.write(b"FTLOLA01")
        worst, ss = 0., 0.
        for y in range(0, len(field), 80):
            src = field[y:y+80].reshape(-1, 8, 720, 8).swapaxes(1, 2).reshape(-1, 64)
            lo = np.rint(src.min(axis=1, keepdims=True)*2.)
            span = np.maximum(1., np.rint(src.max(axis=1, keepdims=True)*2.) - lo)
            if np.max(abs(lo)) > 32767 or span.max() > 65535:
                raise ValueError("LOLA range")
            code = np.clip(np.rint((src*2.-lo)*255./span), 0., 255.).astype('u1')
            residual = ((code.astype("f4")/255.*span + lo)*.5 - src).astype("f8")
            ss += np.sum(residual**2)
            worst = max(worst, np.max(abs(residual)))
            stream.write(np.hstack((lo.astype("<i2").view("u1"), span.astype("<u2").view("u1"), code)).tobytes())
    print("peak and RMS packing error [m]", worst, np.sqrt(ss / field.size))
    print(out.stat().st_size, hashlib.sha256(out.read_bytes()).hexdigest())


if __name__ == "__main__":
    bake(Path(sys.argv[1]))
