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
SCANS = ["fir_sapling_medium_twigs", "tree_small_02_leaves", "searsia_lucida", "grass_medium_01"]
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
    return tex


def mesh(stream):
    dtype = np.dtype([("p", "<i2", 3), ("n", "i1", 3), ("layer", "u1"), ("uv", "<u2", 2),
                      ("light", "u1"), ("pad", "u1")])
    n, f = struct.unpack("<II", stream.read(8))
    vertices = np.frombuffer(stream.read(n * 16), dtype=dtype)
    tri = np.frombuffer(stream.read(f * 2), dtype="<u2").reshape(-1, 3)
    return vertices, tri


def view(mesh, textures, k, span):
    data, tri = mesh
    a = k % 4 * np.pi / 2
    el = [0., np.pi / 4., np.pi / 2.][k // 4]
    right = np.array([np.cos(a), 0., -np.sin(a)])
    front = np.array([np.sin(a) * np.cos(el), np.sin(el), np.cos(a) * np.cos(el)])
    basis = np.column_stack((right, np.cross(front, right), front))
    pos = data["p"].astype("f4") / 32767. - [0., .5, 0.]
    uv = data["uv"].astype("f4") / 65535. * (NEAR - 1)
    # Twice the target resolution and area filtering for coverage at a distance.
    n = SPRITE * 2
    p = pos @ basis
    p[:, :2] = (p[:, :2] / span + .5) * n - .5
    depth = np.full((n, n), -1.e4, dtype="f4")
    result = np.zeros((n, n, 4), dtype="u1")
    vmin = np.maximum(np.ceil(p[tri, :2].min(axis=1)).astype("i4"), 0)
    vmax = np.minimum(np.floor(p[tri, :2].max(axis=1)).astype("i4"), n - 1)
    xx = np.arange(n)
    shine = data["light"].astype("f4") * (1. / 255.)
    layer = data["layer"].astype("i4")
    for i in np.flatnonzero((vmax >= vmin).all(axis=1)):
        x0, y0 = vmin[i]
        x1, y1 = vmax[i] + 1
        ids = tri[i]
        u, v, w = p[ids]
        ax, ay = (v - u)[:2]
        bx, by = (w - u)[:2]
        det = ax * by - ay * bx
        if abs(det) < 1.e-8:
            continue
        dx = xx[x0:x1] - u[0]
        dy = xx[y0:y1, None] - u[1]
        a = (dx * by - dy * bx) / det
        b = (dy * ax - dx * ay) / det
        c = 1. - a - b
        d = c * u[2] + a * v[2] + b * w[2]
        ys, xs = np.nonzero((a >= 0.) & (b >= 0.) & (c >= 0.) & (d > depth[y0:y1, x0:x1]))
        if not len(ys):
            continue
        weights = np.stack((c[ys, xs], a[ys, xs], b[ys, xs]), axis=1)
        normals = weights @ data["n"][ids] / 127.
        mild = (.95 + .22 * normals[:, 1]) * (weights @ shine[ids])
        material = layer[ids[0]]
        if material == 4:
            albedo = np.tile([94, 68, 44, 255], (len(xs), 1))
        else:
            texel = np.rint(weights @ uv[ids]).astype("i4")
            albedo = textures[material][texel[:, 1], texel[:, 0]]
        take = albedo[:, 3] >= 95
        out_x, out_y = xs[take] + x0, ys[take] + y0
        depth[out_y, out_x] = d[ys[take], xs[take]]
        result[out_y, out_x, :3] = np.clip(albedo[take, :3] * mild[take, None], 0., 255.)
        result[out_y, out_x, 3] = 255
    tile = Image.fromarray(result).resize((SPRITE, SPRITE), Image.Resampling.BOX)
    coverage = np.asarray(tile)[:, :, 3].mean() / 255.
    if coverage < .02 or coverage > .76:
        raise ValueError(f"Unexpected canopy coverage {coverage}")
    return tile


def bake(folder, out):
    check(folder, False)
    layers = [foliage(folder, name) for name in SCANS]
    sheet = Image.new("RGBA", (SPRITE * 9, SPRITE * 3))
    source = folder / "grove.geom"
    with BytesIO() as f:
        f.write(b"FTTREE01")
        f.write(source.read_bytes())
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
