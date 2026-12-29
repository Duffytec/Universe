"""Blender offline export of the four CC0 vegetation types.

Use with --factory-startup -Y. No imported scripts, modifiers, geometry
nodes or rigs are evaluated. Input hashes are pinned in habitat.json.
"""

import json
import sys
import hashlib
import struct
from pathlib import Path

import bpy
import numpy as np


# Mesh object, leaf material slots. Other faces are solid bark.
OBJECTS = [
    ("fir_sapling_medium", "fir_sapling_medium_b_LOD2", (1,)),
    ("tree_small_02", "tree_small_02_LOD1", (1,)),
    ("searsia_lucida", "searsia_lucida_f_LOD2", (1,)),
    ("grass_medium_01", "grass_medium_01_tall_a_LOD2", (0,)),
]


def extract(a, key, k, dtype):
    grid = np.empty(len(a) * k, dtype=dtype)
    a.foreach_get(key, grid)
    return grid.reshape((-1, k))


def leaf_groups(p, seed=712820):
    # Resample the high-poly canopy as oriented sprigs at actual leaf
    # centroids. UV patches come from the left-hand sprig on the sheet.
    rng = np.random.default_rng(seed)
    key = np.floor(p * 18.0).astype(np.int32)
    _, index = np.unique(key, return_inverse=True, axis=0)
    index = index.ravel()
    count = np.bincount(index)
    avg = np.column_stack([np.bincount(index, weights=v) for v in p.T]) / count[:, None]
    n = len(avg)
    angle = rng.uniform(0, np.pi * 2.0, n)
    side = np.column_stack([np.cos(angle), np.zeros(n), np.sin(angle)])
    radial = np.column_stack([-np.sin(angle), np.zeros(n), np.cos(angle)])
    tilt = rng.uniform(-1.5, 1.5, n)[:, None]
    vertical = np.array([0, 1, 0])[None, :] * np.cos(tilt) + radial * np.sin(tilt)
    h = rng.uniform(0.035, 0.068, (n, 1))
    f = np.clip(count[:, None] * 0.011, 0.33, 1.0)
    ht = vertical * h * (0.67 + f * 0.33)
    span = side * h * 0.657
    groups = np.stack(
        [avg - ht - span, avg - ht + span, avg + ht + span, avg + ht - span], axis=1
    )
    st = np.tile(
        np.array([[0.006, 0.014], [0.443, 0.014], [0.443, 0.989], [0.006, 0.989]]),
        (n, 1),
    )
    ix = np.arange(n)[:, None] * 4 + [0, 1, 2, 0, 2, 3]
    return groups.reshape(-1, 3), st, ix.reshape(-1, 3)


def crown(p):
    """Vary the tops of the leaders before reducing either wood or leaves."""
    x, y, z = p.T
    # Preserve the base, open the asymmetric fork and lower the far ends of
    # branches. Both the real mesh and its directional views fit below 1.
    lift = np.clip((y - 0.19) * 1.28, 0.0, 1.0)
    lateral = ((x - 0.057) * 1.31) ** 2 + (z - 0.117) ** 2
    leader = 0.061 * np.cos(13.0 * x + 2.6 * z) + 0.057 * np.sin(16.0 * z - 4.1 * x)
    leader += 0.025 * np.sin(24.0 * x + 15.0 * z)
    y += lift * (leader - 0.62 * lateral)
    y *= 0.965 / y.max()
    z *= 0.90


def skylight(xyz):
    """Estimate visible sky through the neighbouring leaf bundles offline."""
    centres = xyz.reshape(-1, 4, 3).mean(axis=1)
    delta = centres[None, :, :] - centres[:, None, :]
    up = delta[:, :, 1]
    span = 0.0047 + 0.18 * up**2
    column = np.exp(-(delta[:, :, 0] ** 2 + delta[:, :, 2] ** 2) / span)
    density = np.sum(column * (up > 0.018) / (1.0 + 53.0 * up**2), axis=1)
    ambient = np.clip(0.32 + 0.748 * np.exp(-density * 0.144), 0.345, 1.0)
    # Neighbour density bends the diffuse normal away from thicker branches.
    kernel = np.exp(-np.sum(delta**2, axis=-1) * 93.0)
    n = -np.einsum("ij,ijk->ik", kernel, delta)
    n += (centres - [0.052, 0.64, 0.113]) * [1.0, 0.63, 1.0]
    n[:, 1] += 0.096
    n /= np.maximum(np.linalg.norm(n, axis=1), 1.0e-6)[:, None]
    return np.repeat(n, 4, axis=0), np.repeat(ambient, 4)


def stem(p, index, step, surface=None):
    # Weld the woody skeleton independently of the cutout foliage.
    _, inverse = np.unique(
        np.rint(p * step).astype(np.int16), axis=0, return_inverse=True
    )
    inverse = inverse.ravel()
    vertices = np.column_stack([np.bincount(inverse, weights=c) for c in p.T])
    vertices /= np.bincount(inverse)[:, None]
    tri = inverse[index]
    keep = np.flatnonzero(
        (tri[:, 0] != tri[:, 1]) & (tri[:, 0] != tri[:, 2]) & (tri[:, 1] != tri[:, 2])
    )
    keep = keep[np.unique(np.sort(tri[keep], axis=1), axis=0, return_index=True)[1]]
    tri = tri[keep]
    if surface is not None:
        # Share welded positions across the seam but keep distant UV islands
        # separate. The right half of the broadleaf sheet is unused by sprigs.
        angles = surface[keep].reshape(-1, 2)
        key = np.c_[tri.ravel(), np.floor(angles * 12.0)]
        ids, faces = np.unique(key, axis=0, return_inverse=True)
        faces = faces.ravel()
        st = np.column_stack([np.bincount(faces, weights=c) for c in angles.T])
        st /= np.bincount(faces)[:, None]
        st = st * [0.49, 0.99] + [0.505, 0.005]
        return vertices[ids[:, 0].astype(int)], st, faces.reshape(-1, 3)
    ids, faces = np.unique(tri, return_inverse=True)
    return vertices[ids], np.zeros((len(ids), 2)), faces.reshape(-1, 3)


def export(obj, slot, material, stream):
    mesh = obj.data
    mesh.calc_loop_triangles()
    positions = (
        extract(mesh.vertices, "co", 3, "f4").astype("f8")
        @ np.asarray(obj.matrix_world.to_3x3()).T
    )
    # Blender Z-up to engine Y-up, normalize by canopy height.
    p = positions[:, [0, 2, 1]] * [1.0, 1.0, -1.0]
    p /= p[:, 1].max()
    p[:, 1] = np.maximum(p[:, 1], -0.18)
    luv = mesh.attributes["UVMap"]
    uv = extract(luv.data, "vector", 3 if luv.data_type == "FLOAT_VECTOR" else 2, "f4")[
        :, :2
    ]
    vertex = extract(mesh.loops, "vertex_index", 1, "i4")[:, 0]
    faces = extract(mesh.loop_triangles, "loops", 3, "i4")
    mats = extract(mesh.loop_triangles, "material_index", 1, "i4")[:, 0]
    leaves = np.isin(mats, material)
    blocks = []
    if slot == 1:
        crown(p)
    trunk = (mats == 2) & (slot == 1)
    for mask, layer in [(~leaves & ~trunk, 4), (trunk, 5)]:
        if not np.any(mask):
            continue
        groups = vertex[faces[mask]]
        ids, index = np.unique(groups, return_inverse=True)
        surface = uv[faces[mask]] if layer == 5 else None
        blocks.append(
            (
                layer,
                stem(p[ids], index.reshape(-1, 3), [120, 80, 51, 96][slot], surface),
            )
        )
    loops = faces[leaves]
    if slot == 1:
        blocks.append((slot, leaf_groups(p[np.unique(vertex[loops])])))
    else:
        pos = p[vertex[loops].ravel()]
        angles = uv[loops.ravel()]
        # Keep seams. Multiple faces can share the same (vertex, UV).
        attrs, ids, compressed = np.unique(
            np.c_[vertex[loops].ravel(), np.rint(angles * 32767)],
            axis=0,
            return_index=True,
            return_inverse=True,
        )
        blocks.append((slot, (pos[ids], angles[ids], compressed.reshape(-1, 3))))
    result, triangles, base = [], [], 0
    dtype = np.dtype(
        [
            ("p", "<i2", 3),
            ("n", "i1", 3),
            ("map", "u1"),
            ("uv", "<u2", 2),
            ("ambient", "u1"),
            ("spare", "u1"),
        ]
    )
    assert dtype.itemsize == 16
    for layer, (xyz, st, groups) in blocks:
        # Bent normals on the canopy approximate diffuse transmission
        # through thousands of small leaves.
        normal = xyz - [0.0, 0.52 if slot == 1 else 0.24, 0.0]
        normal[:, 1] *= 0.46
        normal[:, 1] += 0.092
        normal /= np.maximum(np.linalg.norm(normal, axis=1), 1e-8)[:, None]
        vertices = np.zeros(len(xyz), dtype=dtype)
        vertices["p"] = np.clip(np.rint(xyz * 32767), -32767, 32767)
        vertices["n"] = np.rint(normal * 127.0)
        vertices["map"] = layer
        vertices["uv"] = np.rint(np.clip(st, 0, 1) * 65535.0)
        spread = np.hypot(xyz[:, 0], xyz[:, 2])
        vertices["ambient"] = np.clip(137 + 132 * spread + 91 * xyz[:, 1], 100, 255)
        if layer == slot == 1:
            normal, light = skylight(xyz)
            vertices["n"] = np.rint(normal * 127.0)
            vertices["ambient"] = np.rint(light * 255.0)
        if layer == 5:
            a, b, c = xyz[groups].transpose(1, 0, 2)
            n = np.cross(b - a, c - a)
            normal = np.zeros_like(xyz)
            for ids in groups.T:
                np.add.at(normal, ids, n)
            normal /= np.maximum(np.linalg.norm(normal, axis=1), 1e-8)[:, None]
            vertices["n"] = np.rint(normal * 127.0)
            vertices["ambient"] = np.rint(225.0 - 57.0 * np.clip(xyz[:, 1], 0.0, 1.0))
        result.append(vertices)
        triangles.append(base + groups)
        base += len(vertices)
    assert 0 < base <= 65535
    index = np.concatenate(triangles).astype("<u2")
    stream.write(struct.pack("<II", base, index.size))
    stream.write(np.concatenate(result).tobytes())
    stream.write(index.tobytes())
    print(
        "MODEL",
        obj.name,
        "initial",
        len(p),
        "packed",
        base,
        "faces",
        len(index),
        "UV",
        np.min(uv, 0),
        np.max(uv, 0),
    )


def main(folder):
    source = Path(__file__).resolve().with_name("habitat.json")
    checked = {k: sha for k, sha, url in json.loads(source.read_text("utf8"))}
    with (folder / "grove.geom").open("wb") as stream:
        for i, (asset, name, leaves) in enumerate(OBJECTS):
            rel = asset + "/" + asset + "_1k.blend"
            file = folder / rel
            if hashlib.sha256(file.read_bytes()).hexdigest() != checked[rel]:
                raise ValueError(f"Invalid source {rel}")
            bpy.ops.wm.open_mainfile(
                filepath=str(file), load_ui=False, use_scripts=False
            )
            export(bpy.data.objects[name], i, leaves, stream)


main(Path(sys.argv[sys.argv.index("--") + 1]).resolve())
