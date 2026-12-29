"""Build far-forest views and BC3 mips from the four local tree meshes' texture sheets."""

from pathlib import Path

import ispc_texcomp as bc
import numpy as np
from PIL import Image


SPANS = (1.25, 1.50, 1.25)


def copse(sheets, species, variant):
    """Draw a single 27 m wide stand from nine directions in tree space.

    Heights and colour are shared across all views. The horizontal extent is
    44 m, the front extent 30 m. Preserve ground contact and the open spaces
    between low branches. The game never builds the constituent tree meshes.
    """
    rng = np.random.default_rng(94517 + species * 607 + variant)
    trees = []
    count = 15 if species == 0 else 11
    for i in range(count):
        az = (i + rng.uniform(-0.4, 0.4)) * 2.4
        r = 12.2 * np.sqrt(i / count)
        h = rng.uniform(10.4, 23.1) * (1.083 - 0.022 * r)
        p = np.array([np.cos(az) * r, 0.5 * h - 10.8, np.sin(az) * r])
        yaw = int(rng.integers(4))
        tint = rng.uniform(0.77, 1.12) * rng.uniform(0.93, 1.06, 3)
        trees.append((p, h, yaw, tint))
    for k in range(9):
        a = k % 4 * np.pi * 0.5
        el = [0.0, 0.25 * np.pi, 0.5 * np.pi][k // 4]
        right = np.array([np.cos(a), 0.0, -np.sin(a)])
        front = np.array([np.sin(a) * np.cos(el), np.sin(el), np.cos(a) * np.cos(el)])
        up = np.cross(front, right)
        w, span = 44, 30 if k < 4 else 44
        side = 384
        buf = Image.new("RGBA", (side, side))
        for p, h, yaw, tint in sorted(trees, key=lambda t: t[0] @ front):
            idx = k if k == 8 else k // 4 * 4 + (k + yaw) % 4
            rgb = sheets[species, idx].copy()
            # Skylight attenuates through the lower branches of each stand.
            shade = 0.66 + 0.34 * np.clip(np.linspace(0.0, 1.6, len(rgb)) - 0.14, 0, 1)
            rgb[:, :, :3] = np.minimum(255, rgb[:, :, :3] * tint * shade[:, None, None])
            im = Image.fromarray(rgb)
            if k == 8:
                im = im.rotate(yaw * 90)
            dx, dy = (
                round(h * SPANS[species] / w * side),
                round(h * SPANS[species] / span * side),
            )
            x = round((0.5 + p @ right / w) * side - dx * 0.5)
            y = round((0.5 + p @ up / span) * side - dy * 0.5)
            buf.alpha_composite(im.resize((dx, dy), Image.Resampling.BOX), dest=(x, y))
        yield buf.resize((192, 192), Image.Resampling.BOX)


def mip_chain(images, side):
    """Average in the same byte space as the original GL_RGBA8 mip chain.

    Do not bleed unmasked colours into empty neighbours. Keep the triangles'
    fractional coverage in a separate 8-byte alpha block.
    """
    tiles = np.stack([np.asarray(i) for i in images])
    while side:
        stride = (side + 3) & -4
        if side == stride:
            padded = tiles
        else:
            d = stride - side
            padded = np.pad(tiles, ((0, 0), (0, d), (0, d), (0, 0)), mode="edge")
        surface = bc.RGBASurface(padded.tobytes(), stride, stride * len(images))
        data = bc.compress_blocks_bc3(surface)
        assert len(data) == stride * stride * len(images)
        yield data
        if side <= 1:
            break
        if side & 1:
            tiles = np.stack(
                [
                    np.asarray(Image.fromarray(t).resize((1, 1), Image.Resampling.BOX))
                    for t in tiles
                ]
            )
        else:
            q = tiles.reshape(len(images), side // 2, 2, side // 2, 2, 4)
            tiles = ((q.sum((2, 4), dtype=np.uint16) + 2) >> 2).astype("u1")
        side //= 2


def horizon():
    """Rasterize a periodic canopy envelope once, with crown self-occlusion.

    R/G/B store local leaf tone. Alpha gives height for directional lighting.
    No individual leaves, meshes or repeated terrain lookups at the horizon.
    """
    rng = np.random.default_rng(9467)
    n = 512
    heights = np.zeros((n, n))
    tint = np.zeros((n, n, 3))
    y, x = np.mgrid[-14:15, -14:15]
    for px, py in rng.uniform(0, n, (4950, 2)):
        ay, ax = (y + int(py)) % n, (x + int(px)) % n
        radius = rng.uniform(3.8, 8.4)
        top = rng.uniform(13, 23)
        # Off-centre branches keep the silhouette from reading as spheres.
        h = 1.0 - ((x - px % 1) ** 2 + (y - py % 1) ** 2) / (radius * radius)
        for dx, dy in rng.normal(0.0, radius * 0.36, (4, 2)):
            h = np.maximum(
                h,
                rng.uniform(0.61, 1.2)
                - 3.75 * ((x - dx) ** 2 + (y - dy) ** 2) / (radius * radius),
            )
        h = np.where(h > 0, top - 9 + 9 * np.sqrt(np.maximum(h, 0)), 0)
        live = h > heights[ay, ax]
        b, a = ay[live], ax[live]
        heights[b, a] = h[live]
        tint[b, a] = (
            np.array([0.86, 0.94, 0.88])
            * rng.uniform(0.62, 1.0)
            * rng.uniform(0.88, 1.1, 3)
        )
    heights += rng.normal(0, 0.72, heights.shape)
    occlusion = np.zeros_like(heights)
    for d in (2, 5, 9):
        for j, i in ((0, d), (0, -d), (d, 0), (-d, 0)):
            delta = np.roll(heights, (j, i), axis=(0, 1)) - heights
            occlusion += np.clip(delta / d, 0, 1) / 12
    tint *= (1.0 - 0.78 * occlusion)[:, :, None]
    return np.uint8(np.clip(np.dstack((tint, heights / 26.0)) * 255, 0, 255))


def pack(raw, target):
    if raw[:8] != b"FTTREE01":
        raise ValueError("Expected the uncompressed canopy bake")
    near = len(raw) - (192 * 192 * 27 + 512 * 512 * 4) * 4
    far = near + 512 * 512 * 4 * 4
    leaves = np.frombuffer(raw[near:far], "u1").reshape(4, 512, 512, 4)
    crown = np.frombuffer(raw[far:], "u1").reshape(3, 9, 192, 192, 4)
    atlas = [Image.fromarray(t) for t in crown.reshape(27, 192, 192, 4)]
    for species in range(2):
        for variant in range(2):
            atlas.extend(copse(crown, species, variant))
    assert len(atlas) == 63 and 0 < near < 1 << 20
    data = bytearray(b"FTTREE02")
    data.extend(raw[8:near])
    # Restrict every projected quad to the non-empty part of its own
    # directional view. Include a halo for the bilinear mip footprints.
    for tile in atlas:
        y, x = np.where(np.asarray(tile)[:, :, 3] >= 14)
        data.extend(
            bytes(
                [
                    max(0, int(x.min()) - 3),
                    max(0, int(y.min()) - 3),
                    min(192, int(x.max()) + 4),
                    min(192, int(y.max()) + 4),
                ]
            )
        )
    for mip in mip_chain([*leaves, horizon()], 512):
        data.extend(mip)
    for mip in mip_chain(atlas, 192):
        data.extend(mip)
    Path(target).write_bytes(data)
    print(f"Canopy atlas + 4 meshes, {len(raw)} to {len(data)} bytes")
