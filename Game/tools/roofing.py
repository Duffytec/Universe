"""Original membrane, single-ply, terrace and seam metal relief in BC4.

A single monochrome material mask modulates each building's own paint.
Every full-resolution tile repeats exactly. Weathering is deliberately
separate, sampled in metres by the game over the joints and patches.
"""

from pathlib import Path

import numpy as np

from facades import ROOT, bc4


def field(material):
    # 4x supersampling resolves the lips between rolls at oblique angles.
    tiles = (8, 5, 7, 10)[material]
    pitch = (1.06, 2.16, 1.22, 0.624)[material]
    u = (np.arange(1024, dtype=np.float32) + .5) * (tiles / 1024)
    index = np.floor(u)[None, :]
    x = (u[None, :] % 1) * pitch
    y = u[:, None] * pitch
    w = tiles * pitch
    value = np.full((1024, 1024), 140., dtype=np.float32)
    rng = np.random.default_rng(41124 + material)
    value += rng.integers(-3, 4, (1, tiles))[0, index.astype(int)] * 3
    if material == 3:
        # Snap-lock seams, two stiffening ribs and paired washer heads.
        value += np.where(x < .105, -8, 5)
        value -= 61 * (x < .028)
        value += 54 * ((x >= .028) & (x < .056))
        for d in [.038, .241, .431]:
            value -= 32 * (np.abs(x - d) < .007)
            value += 25 * (np.abs(x - d - .017) < .007)
        value -= 44 * (np.hypot(x - .079, y % (pitch * 2) - .25) < .024)
        value -= 32 * (y < .021)
        return value
    if material == 2:
        # Slabs with light chamfers and replaced corners.
        z = y % pitch
        value += rng.integers(-4, 5, (tiles, tiles))[np.floor(u[:, None]).astype(int), index.astype(int)] * 3
        d = np.minimum(x, z)
        value -= 66 * (d < .018)
        value += 21 * ((d > .018) & (d < .038))
        value -= 28 * (np.minimum(pitch - x, pitch - z) < .011)
        value -= 13 * (np.minimum(d, np.minimum(pitch - x, pitch - z)) < .09)
        value += 9 * (np.minimum(d, np.minimum(pitch - x, pitch - z)) < .066)
        value -= 59 * (np.hypot(x - .069, z - .071) < .026)
        return value
    # Offset the end laps. Narrow weathered strips sit below folded joints.
    along = (y + ((index * .279) % 1) * w) % w
    value -= 41 * (x < .037)
    value += 18 * ((x >= .037) & (x < .063))
    value -= 13 * ((x > .084) & (x < .119))
    value -= 32 * (along < .042)
    value += 15 * ((along >= .042) & (along < .083))
    value += 7 * (along < .304)
    if material == 1:
        value -= 37 * ((x > pitch - .086) & (x < pitch - .04))
        value -= 51 * (np.hypot(x - pitch + .063, y % (pitch * .2) - .2) < .026)
    # Flashing repairs and rectangular patches across the joins.
    for _ in range(7 if material == 0 else 4):
        a, b = rng.uniform(.78, w - .78, 2)
        dx, dy = rng.uniform(.113, .537, 2)
        d = np.maximum(abs(u[None, :] * pitch - a) - dx, abs(y - b) - dy)
        value[d < .034] = 82
        value[d < .008] = rng.integers(105, 175)
    return value


def encode():
    data = bytearray(b"FTRFBC41")
    mip = np.array([field(i).reshape(256, 4, 256, 4).mean((1, 3)) for i in range(4)])
    side = 256
    while side:
        for layer in mip:
            if side < 4:
                layer = layer.repeat(4 // side, 0).repeat(4 // side, 1)
            data.extend(bc4(np.rint(layer).astype(np.uint8)))
        side //= 2
        if side:
            mip = mip.reshape(4, side, 2, side, 2).mean((2, 4))
    return data


if __name__ == "__main__":
    output = Path(ROOT) / "data" / "roofing.bin"
    output.write_bytes(encode())
    print(output, output.stat().st_size)
