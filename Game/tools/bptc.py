"""Offline BC7 packing for the atlas, horizon and snow surface.

The horizon alpha is coverage. In the snow file alpha is roughness and
cannot be premultiplied. Filter all channels independently, including
the one-pixel mips of non-square images.
"""

from pathlib import Path
import argparse
import hashlib
import struct

import ispc_texcomp as bc
import numpy as np
from PIL import Image


def preserve_silhouette(data, blocks):
    """Restrict blocks crossing a binary ridge line to separate alpha indices."""
    rows, cols = data.shape[0] // 4, data.shape[1] // 4
    tile = (
        data.reshape(rows, 4, cols, 4, 4).transpose(0, 2, 1, 3, 4).reshape(-1, 4, 4, 4)
    )
    # Keep the encoder's best RGB fit where its coverage error is already
    # small. Only override blocks that bleed across the ridge line.
    decoded = np.asarray(
        Image.frombytes("RGBA", (cols * 4, rows * 4), blocks, "bcn", 7)
    )
    error = np.abs(decoded[:, :, 3].astype("i2") - data[:, :, 3])
    mask = error.reshape(rows, 4, cols, 4).max((1, 3)).ravel() > 12
    edge = tile[mask]
    if not len(edge):
        return blocks
    # Modes 4/5, channel 3 selected. Opaque and transparent texels retain
    # their own endpoints even when the red and green channels vary sharply.
    settings = bc.BC7EncSettings(
        [False, False, True, False], [4] * 8, False, 64, 64, 64, 3, 4, 4
    )
    surface = bc.RGBASurface(edge.tobytes(), 4, len(edge) * 4)
    result = np.frombuffer(blocks, "u1").reshape(-1, 16).copy()
    result[mask] = np.frombuffer(
        bc.compress_blocks_bc7(surface, settings), "u1"
    ).reshape(-1, 16)
    output = result.tobytes()
    decoded = np.asarray(
        Image.frombytes("RGBA", (cols * 4, rows * 4), output, "bcn", 7)
    )
    if np.any((decoded[:, :, 3] > 127) != (data[:, :, 3] > 127)):
        raise ValueError("Mountain silhouette changed")
    return output


def write_map(file, image, levels=0, silhouette=False):
    h, w, c = image.shape
    if c == 3:
        image = np.dstack([image, np.full((h, w), 255, dtype="u1")])
    profile = bc.BC7EncSettings.from_profile("alpha_slow" if c == 4 else "slow")
    if not levels:
        levels = max(w, h).bit_length()
    with file.open("wb") as f:
        f.write(struct.pack("<8s3I", b"FTBPTC01", w, h, levels))
        for level in range(levels):
            if level:
                h, w = max(1, h // 2), max(1, w // 2)
                image = np.stack(
                    [
                        np.asarray(
                            Image.fromarray(a).resize((w, h), Image.Resampling.BOX)
                        )
                        for a in image.transpose(2, 0, 1)
                    ],
                    2,
                )
            data = np.pad(image, ((0, -h % 4), (0, -w % 4), (0, 0)), mode="edge")
            rows, cols = data.shape[0] // 4, data.shape[1] // 4
            # Only complete rows of transparent black can be skipped.
            lines = np.flatnonzero(data.any((1, 2)))
            used = int(lines[-1] // 4 + 1) if len(lines) else 0
            f.write(struct.pack("<I", used))
            if used:
                surface = bc.RGBASurface(data[: 4 * used].tobytes(), 4 * cols, 4 * used)
                buf = bc.compress_blocks_bc7(surface, profile)
                if len(buf) != 16 * used * cols:
                    raise ValueError((level, rows, cols, len(buf)))
                if silhouette and level == 0:
                    buf = preserve_silhouette(data[: 4 * used], buf)
                f.write(buf)
    print(
        file.name,
        file.stat().st_size,
        hashlib.sha256(file.read_bytes()).hexdigest(),
        flush=True,
    )


if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("horizon", type=Path, help="RGBA file produced by tools/range.cpp")
    p.add_argument(
        "--output",
        type=Path,
        default=Path(__file__).resolve().parents[1] / "data" / "range.bc7",
    )
    args = p.parse_args()
    write_map(
        args.output, np.fromfile(args.horizon, "u1").reshape(512, 3072, 4), 3, True
    )
