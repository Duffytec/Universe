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
    key = np.floor(p * 18.).astype(np.int32)
    _, index = np.unique(key, return_inverse=True, axis=0)
    index = index.ravel()
    count = np.bincount(index)
    avg = np.column_stack([np.bincount(index, weights=v) for v in p.T]) / count[:, None]
    n = len(avg)
    angle = rng.uniform(0, np.pi * 2., n)
    side = np.column_stack([np.cos(angle), np.zeros(n), np.sin(angle)])
    radial = np.column_stack([-np.sin(angle), np.zeros(n), np.cos(angle)])
    tilt = rng.uniform(-1.5, 1.5, n)[:, None]
    vertical = np.array([0, 1, 0])[None, :] * np.cos(tilt) + radial * np.sin(tilt)
    h = rng.uniform(.045, .074, (n, 1))
    f = np.clip(count[:, None] * .011, .33, 1.)
    ht = vertical * h * (.67 + f * .33)
    span = side * h * .657
    groups = np.stack([avg - ht - span, avg - ht + span, avg + ht + span, avg + ht - span], axis=1)
    st = np.tile(np.array([[.006, .014], [.443, .014], [.443, .989], [.006, .989]]), (n, 1))
    ix = np.arange(n)[:, None] * 4 + [0, 1, 2, 0, 2, 3]
    return groups.reshape(-1, 3), st, ix.reshape(-1, 3)


def stem(p, index, step):
    # Weld the woody skeleton independently of the cutout foliage.
    _, inverse = np.unique(np.rint(p * step).astype(np.int16), axis=0, return_inverse=True)
    inverse = inverse.ravel()
    vertices = np.column_stack([np.bincount(inverse, weights=c) for c in p.T])
    vertices /= np.bincount(inverse)[:, None]
    tri = inverse[index]
    tri = tri[(tri[:, 0] != tri[:, 1]) & (tri[:, 0] != tri[:, 2]) & (tri[:, 1] != tri[:, 2])]
    tri = tri[np.unique(np.sort(tri, axis=1), axis=0, return_index=True)[1]]
    ids, faces = np.unique(tri, return_inverse=True)
    return vertices[ids], np.zeros((len(ids), 2)), faces.reshape(-1, 3)


def export(obj, slot, material, stream):
    mesh = obj.data
    mesh.calc_loop_triangles()
    positions = extract(mesh.vertices, "co", 3, "f4").astype("f8") @ np.asarray(obj.matrix_world.to_3x3()).T
    # Blender Z-up to engine Y-up, normalize by canopy height.
    p = positions[:, [0, 2, 1]] * [1., 1., -1.]
    p /= p[:, 1].max()
    p[:, 1] = np.maximum(p[:, 1], -.18)
    luv = mesh.attributes["UVMap"]
    uv = extract(luv.data, "vector", 3 if luv.data_type == "FLOAT_VECTOR" else 2, "f4")[:, :2]
    vertex = extract(mesh.loops, "vertex_index", 1, "i4")[:, 0]
    faces = extract(mesh.loop_triangles, "loops", 3, "i4")
    mats = extract(mesh.loop_triangles, "material_index", 1, "i4")[:, 0]
    leaves = np.isin(mats, material)
    blocks = []
    if np.any(~leaves):
        groups = vertex[faces[~leaves]]
        ids, index = np.unique(groups, return_inverse=True)
        blocks.append((4, stem(p[ids], index.reshape(-1, 3), [120, 87, 51, 96][slot])))
    loops = faces[leaves]
    if slot == 1:
        blocks.append((slot, leaf_groups(p[np.unique(vertex[loops])])))
    else:
        pos = p[vertex[loops].ravel()]
        angles = uv[loops.ravel()]
        # Keep seams. Multiple faces can share the same (vertex, UV).
        attrs, ids, compressed = np.unique(np.c_[vertex[loops].ravel(), np.rint(angles * 32767)],
                                          axis=0, return_index=True, return_inverse=True)
        blocks.append((slot, (pos[ids], angles[ids], compressed.reshape(-1, 3))))
    result, triangles, base = [], [], 0
    dtype = np.dtype([("p", "<i2", 3), ("n", "i1", 3), ("map", "u1"), ("uv", "<u2", 2),
                      ("ambient", "u1"), ("spare", "u1")])
    assert dtype.itemsize == 16
    for layer, (xyz, st, groups) in blocks:
        # Bent normals on the canopy approximate diffuse transmission
        # through thousands of small leaves.
        normal = xyz - [0., .52 if slot == 1 else .24, 0.]
        normal[:, 1] *= .46
        normal[:, 1] += .092
        normal /= np.maximum(np.linalg.norm(normal, axis=1), 1e-8)[:, None]
        vertices = np.zeros(len(xyz), dtype=dtype)
        vertices["p"] = np.clip(np.rint(xyz * 32767), -32767, 32767)
        vertices["n"] = np.rint(normal * 127.)
        vertices["map"] = layer
        vertices["uv"] = np.rint(np.clip(st, 0, 1) * 65535.)
        spread = np.hypot(xyz[:, 0], xyz[:, 2])
        vertices["ambient"] = np.clip(137 + 132 * spread + 91 * xyz[:, 1], 100, 255)
        result.append(vertices)
        triangles.append(base + groups)
        base += len(vertices)
    assert 0 < base <= 65535
    index = np.concatenate(triangles).astype("<u2")
    stream.write(struct.pack("<II", base, index.size))
    stream.write(np.concatenate(result).tobytes())
    stream.write(index.tobytes())
    print("MODEL", obj.name, "initial", len(p), "packed", base, "faces", len(index),
          "UV", np.min(uv, 0), np.max(uv, 0))


def main(folder):
    source = Path(__file__).resolve().with_name("habitat.json")
    checked = {k: sha for k, sha, url in json.loads(source.read_text("utf8"))}
    with (folder / "grove.geom").open("wb") as stream:
        for i, (asset, name, leaves) in enumerate(OBJECTS):
            rel = asset + "/" + asset + "_1k.blend"
            file = folder / rel
            if hashlib.sha256(file.read_bytes()).hexdigest() != checked[rel]:
                raise ValueError(f"Invalid source {rel}")
            bpy.ops.wm.open_mainfile(filepath=str(file), load_ui=False, use_scripts=False)
            export(bpy.data.objects[name], i, leaves, stream)


main(Path(sys.argv[sys.argv.index("--") + 1]).resolve())
