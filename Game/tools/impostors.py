"""Bake directional crown views. Run after habitat.py and Blender grove.py."""

from io import BytesIO
from pathlib import Path

from forest import SPANS, pack
import argparse
import struct

import numpy as np
from PIL import Image

from habitat import OUTPUT, check

# Direction, in tree space: zero azimuth looks from +Z.
SCANS = [
    "fir_sapling_medium_twigs",
    "tree_small_02_leaves",
    "searsia_lucida",
    "grass_medium_01",
]
SPRITE = 192
NEAR = 512


def foliage(folder, name):
    def load(tag):
        return Image.open(next(folder.glob(f"*/textures/{name}_{tag}_1k.*")))

    color = load("diff").convert("RGB")
    color.putalpha(load("alpha").convert("L"))
    scaled = color.resize((NEAR, NEAR), Image.Resampling.LANCZOS)
    tex = np.asarray(scaled)[::-1].copy()
    if name == "tree_small_02_leaves":
        # The sheet also contains unpainted white UV islands between
        # the leaves. The resampled sprig omits those unrelated patches.
        tex[:, :, 3][tex[:, :, :3].min(axis=2) > 139] = 0
        # The stem has its own chart. No new layer, sampler or draw call.
        bark = Image.open(folder / "tree_small_02/textures/tree_small_02_diff_1k.jpg")
        bark = bark.convert("RGBA").resize((NEAR // 2, NEAR), Image.Resampling.LANCZOS)
        tex[:, NEAR // 2 :] = np.asarray(bark)[::-1]
    return tex


def mesh(stream):
    dtype = np.dtype(
        [
            ("p", "<i2", 3),
            ("n", "i1", 3),
            ("layer", "u1"),
            ("uv", "<u2", 2),
            ("light", "u1"),
            ("pad", "u1"),
        ]
    )
    n, f = struct.unpack("<II", stream.read(8))
    vertices = np.frombuffer(stream.read(n * 16), dtype=dtype)
    tri = np.frombuffer(stream.read(f * 2), dtype="<u2").reshape(-1, 3)
    return vertices, tri


def view(mesh, textures, k, span):
    data, tri = mesh
    a = k % 4 * np.pi / 2
    el = [0.0, np.pi / 4.0, np.pi / 2.0][k // 4]
    right = np.array([np.cos(a), 0.0, -np.sin(a)])
    front = np.array([np.sin(a) * np.cos(el), np.sin(el), np.cos(a) * np.cos(el)])
    basis = np.column_stack((right, np.cross(front, right), front))
    pos = data["p"].astype("f4") / 32767.0 - [0.0, 0.5, 0.0]
    uv = data["uv"].astype("f4") / 65535.0 * (NEAR - 1)
    # Twice the target resolution and area filtering for coverage at a distance.
    n = SPRITE * 2
    p = pos @ basis
    p[:, :2] = (p[:, :2] / span + 0.5) * n - 0.5
    depth = np.full((n, n), -1.0e4, dtype="f4")
    result = np.zeros((n, n, 4), dtype="u1")
    vmin = np.maximum(np.ceil(p[tri, :2].min(axis=1)).astype("i4"), 0)
    vmax = np.minimum(np.floor(p[tri, :2].max(axis=1)).astype("i4"), n - 1)
    xx = np.arange(n)
    shine = data["light"].astype("f4") * (1.0 / 255.0)
    layer = data["layer"].astype("i4")
    for i in np.flatnonzero((vmax >= vmin).all(axis=1)):
        x0, y0 = vmin[i]
        x1, y1 = vmax[i] + 1
        ids = tri[i]
        u, v, w = p[ids]
        ax, ay = (v - u)[:2]
        bx, by = (w - u)[:2]
        det = ax * by - ay * bx
        if abs(det) < 1.0e-8:
            continue
        dx = xx[x0:x1] - u[0]
        dy = xx[y0:y1, None] - u[1]
        a = (dx * by - dy * bx) / det
        b = (dy * ax - dx * ay) / det
        c = 1.0 - a - b
        d = c * u[2] + a * v[2] + b * w[2]
        ys, xs = np.nonzero(
            (a >= 0.0) & (b >= 0.0) & (c >= 0.0) & (d > depth[y0:y1, x0:x1])
        )
        if not len(ys):
            continue
        weights = np.stack((c[ys, xs], a[ys, xs], b[ys, xs]), axis=1)
        normals = weights @ data["n"][ids] / 127.0
        mild = (0.95 + 0.22 * normals[:, 1]) * (weights @ shine[ids])
        if layer[ids[0]] == 1:
            mild *= 1.15
        material = layer[ids[0]]
        if material == 4:
            albedo = np.tile([94, 68, 44, 255], (len(xs), 1))
        else:
            texel = np.rint(weights @ uv[ids]).astype("i4")
            albedo = textures[1 if material == 5 else material][
                texel[:, 1], texel[:, 0]
            ]
        take = albedo[:, 3] >= 95
        out_x, out_y = xs[take] + x0, ys[take] + y0
        depth[out_y, out_x] = d[ys[take], xs[take]]
        result[out_y, out_x, :3] = np.clip(
            albedo[take, :3] * mild[take, None], 0.0, 255.0
        )
        result[out_y, out_x, 3] = 255
    tile = Image.fromarray(result).resize((SPRITE, SPRITE), Image.Resampling.BOX)
    coverage = np.asarray(tile)[:, :, 3].mean() / 255.0
    if coverage < 0.02 or coverage > 0.76:
        raise ValueError(f"Unexpected canopy coverage {coverage}")
    return tile


def meadow(source, textures):
    """Convert the 121-triangle sprig into two clusters of 27 real sprigs.

    Two independent, curved crossing pairs share one texture layer. Their
    high points lean outwards so they also show from slightly above.
    """
    grass = mesh(source)
    sprigs = [
        view(grass, textures, i, 1.07).crop((44, 0, 148, SPRITE)) for i in range(4)
    ]
    rng = np.random.default_rng(6412)
    for group in range(2):
        sheet = Image.new("RGBA", (NEAR, NEAR // 2))
        for k in range(27):
            x = k / 26.0
            h = rng.uniform(0.51, 1.02) * (1.0 - 0.46 * (x * 2.0 - 1.0) ** 2)
            if k == 12:
                h = 0.993
            q = np.asarray(sprigs[int(rng.integers(4))]).copy()
            q[:, :, :3] = np.minimum(255, q[:, :, :3] * rng.uniform(0.82, 1.34))
            stem = Image.fromarray(q)
            w = int(h * 154 * rng.uniform(0.85, 1.24))
            v = int(h * 239.0)
            stem = stem.resize((w, v), Image.Resampling.LANCZOS)
            stem = stem.rotate(
                rng.uniform(-11.0, 11.0) + (x - 0.5) * 31.0, Image.Resampling.BICUBIC
            )
            sheet.alpha_composite(
                stem, dest=(int(62 + x * 381.0 - 0.5 * w), int(rng.integers(3, 11)))
            )
        textures[3][group * 256 : (group + 1) * 256] = np.asarray(sheet)

    rows, indices = [], []
    for j in range(4):
        phi = j * np.pi * 0.25
        side = np.array([np.cos(phi), 0.0, np.sin(phi)])
        lean = np.array([-side[2], 0.0, side[0]]) * (-1.0 if j % 2 else 1.0)
        height = [0.97, 0.76, 0.88, 0.695][j]
        start = 6 * j
        for i, t in enumerate([0.0, 0.42, 1.0]):
            centre = lean * (0.11 + 0.318 * t**2) + [0.0, t * height - 0.024, 0.0]
            radius = (0.63 + t * 0.22) * height
            for sign in [-1, 1]:
                p = centre + side * (radius * sign)
                n = lean * 0.6 + side * (0.68 * sign) + [0.0, 0.52 + t * 0.88, 0.0]
                n /= np.linalg.norm(n)
                st = np.array([0.5 + 0.495 * sign, (j % 2 + 0.011 + t * 0.978) * 0.5])
                rows.append(
                    (
                        np.rint(p * 32767),
                        np.rint(n * 127),
                        3,
                        np.rint(st * 65535),
                        round(117 + 135 * t),
                        0,
                    )
                )
            if i < 2:
                indices.extend(start + 2 * i + np.array([0, 1, 3, 0, 3, 2]))
    verts = np.array(rows, dtype=grass[0].dtype)
    faces = np.asarray(indices, dtype="<u2")
    return (
        struct.pack("<II", len(verts), len(faces)) + verts.tobytes() + faces.tobytes()
    )


def bake(folder, out):
    check(folder, False)
    layers = [foliage(folder, name) for name in SCANS]
    sheet = Image.new("RGBA", (SPRITE * 9, SPRITE * 3))
    source = folder / "grove.geom"
    with source.open("rb") as stream:
        for _ in range(3):
            mesh(stream)
        end = stream.tell()
        blades = meadow(stream, layers)
    with BytesIO() as f:
        f.write(b"FTTREE01")
        f.write(source.read_bytes()[:end])
        f.write(blades)
        for texture in layers:
            f.write(texture.tobytes())
        with source.open("rb") as stream:
            for species in range(3):
                m = mesh(stream)
                for k in range(9):
                    tile = view(m, layers, k, SPANS[species])
                    sheet.paste(tile, (k * SPRITE, species * SPRITE))
                    f.write(tile.tobytes())
                print("Baked", SCANS[species], flush=True)
        pack(f.getvalue(), out)
    sheet.transpose(Image.Transpose.FLIP_TOP_BOTTOM).save(folder / "contact.png")
    print(out.name, out.stat().st_size)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    bake(args.directory, OUTPUT / "grove.bin")
