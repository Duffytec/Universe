"""Pack the four overflight clipmap levels for launch and re-entry.

Run the C++ overflight tool first. Each alpha value encodes ocean, land or
roof coverage for illumination. Keep it linear and separate from albedo.
"""
import argparse
import hashlib
from pathlib import Path
import struct

import ispc_texcomp as bc
import numpy as np
from PIL import Image

from bptc import preserve_silhouette


def pack(source: Path, output: Path):
    size, layers = 512, 4
    stack = np.fromfile(source, "u1").reshape(layers, size, size, 4)
    profile = bc.BC7EncSettings.from_profile("alpha_slow")
    levels = size.bit_length()
    blob = bytearray(struct.pack("<8s4I", b"FTBPTA01", size, size, levels, layers))
    for level in range(levels):
        if level:
            size //= 2
            pixels = stack.reshape(layers, size, 2, size, 2, 4)
            stack = ((pixels.sum((2, 4), dtype="u2") + 2) // 4).astype("u1")
        # Independently pad each of the final 2x2 and 1x1 images, so
        # compressed blocks never straddle two physical ground scales.
        images = np.pad(stack, ((0, 0), (0, -size % 4), (0, -size % 4), (0, 0)), "edge")
        edge = images.shape[1]
        src = bc.RGBASurface(images.tobytes(), edge, edge * layers)
        blocks = bc.compress_blocks_bc7(src, profile)
        if len(blocks) != layers * edge * edge:
            raise ValueError("Invalid BC7 data")
        if not level:
            # Use independent alpha indices at sharp boundaries. This also
            # protects pixels where all three material classes meet.
            blocks = preserve_silhouette(images.reshape(-1, edge, 4), blocks)
        decoded = Image.frombytes("RGBA", (edge, edge * layers), blocks, "bcn", 7)
        reconstructed = np.asarray(decoded).reshape(images.shape)[:, :size, :size]
        error = np.abs(reconstructed.astype("i2") - stack)
        if not level:
            alpha = reconstructed[:, :, :, 3]
            original = stack[:, :, :, 3]
            if np.any((alpha < 21) != (original < 21)) or np.any((alpha > 127) != (original > 127)):
                raise ValueError("Shoreline or roof mask changed")
        print(size, "MAE", error.mean((0, 1, 2)).round(3), "max", error.max((0, 1, 2)))
        blob.extend(struct.pack("<I", layers * edge // 4))
        blob.extend(blocks)
    output.write_bytes(blob)
    print(output, len(blob), hashlib.sha256(blob).hexdigest())


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", type=Path, help="RGBA data from tools/overflight.cpp")
    parser.add_argument("--output", type=Path,
                        default=Path(__file__).resolve().parents[1] / "data" / "overflight.bin")
    args = parser.parse_args()
    pack(args.source, args.output)
