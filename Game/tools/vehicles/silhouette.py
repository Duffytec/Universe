"""Small closed street meshes, with orthographic colour from the actual GLBs.

Architectural models consist of many thin disconnected panes and rails.
A generic triangle reduction tends to remove a whole wall first. For the
two lower detail ranges we fit sealed shapes in the original local frame.
No per-city image is rendered, stored or read by the game.
"""

import struct
import numpy as np
from scipy.ndimage import distance_transform_edt, maximum_filter, gaussian_filter
from PIL import Image
from embreex.rtcore_scene import EmbreeScene
from embreex.mesh_construction import TriangleMesh

from readers import extent
from bank import albedo
from tevy import Tevy

# Outward normal axis, sign. Texture U follows the other horizontal axis.
VIEWS = ((2, -1), (2, 1), (0, -1), (0, 1), (1, 1))


def axes(face):
    axis, sign = VIEWS[face]
    return (2 if axis == 0 else 0, 2 if axis == 1 else 1, axis, sign)


def layout(bank, table):
    tiles = []
    for key, _, _ in table:
        size = np.array(bank.meshes[key][0][3:])
        extent = max(128.0, min(300.0, 85.0 + 3.46 * size.max())) * 1.056
        pixels = ((np.maximum(64.0, size / size.max() * extent) + 11) // 4 * 4).astype(
            int
        )
        for view in range(5):
            a, b, _, _ = axes(view)
            tiles.append((int(pixels[b]), int(pixels[a]), key, view))
    # Deterministic largest-first skyline, aligned to BC1 blocks.
    result = {}
    skyline = np.zeros((2, bank.side), int)
    for h, w, key, view in sorted(tiles, reverse=True):
        offsets = np.lib.stride_tricks.sliding_window_view(skyline, w, axis=1).max(2)
        page, x = np.unravel_index(offsets.argmin(), offsets.shape)
        y = offsets[page, x]
        assert y + h <= bank.side - 136, (key, view, y + h)
        skyline[page, x : x + w] = y + h
        result[key, view] = tuple(map(int, (page, x + 4, y + 4, w - 8, h - 8)))
    return result


class Scan:
    def __init__(self, f):
        self.f = f
        self.parts = f.parts()
        self.lo, self.hi = extent(self.parts)
        self.scene = EmbreeScene()
        self.buffers = [
            TriangleMesh(self.scene, p.pos.astype("f4"), p.tri.astype("i4"))
            for p in self.parts
        ]
        self.images = {}

    def project(self, view, width, height):
        a, b, axis, sign = axes(view)
        # Four samples per texel. All images stay in exactly the same
        # orientation as their projected coordinates on the sealed mesh.
        n, m = width * 2, height * 2
        y, x = np.mgrid[:m, :n]
        rays = np.zeros((n * m, 3), "f4")
        rays[:, a] = self.lo[a] + ((x.ravel() + 0.5) / n) * (self.hi[a] - self.lo[a])
        rays[:, b] = self.lo[b] + ((y.ravel() + 0.5) / m) * (self.hi[b] - self.lo[b])
        rays[:, axis] = self.hi[axis] + 1.0 if sign > 0 else self.lo[axis] - 1.0
        d = np.zeros_like(rays)
        d[:, axis] = -sign
        hit = self.scene.run(rays, d, query="INTERSECT", output=1)
        rgb = np.zeros_like(rays)
        lit = np.zeros(len(rgb), dtype="u1")
        for k, q in enumerate(self.parts):
            mask = hit["geomID"] == k
            if not mask.any():
                continue
            mat = self.f.materials[q.material]
            col = albedo(mat).rgb
            if mat["name"].endswith("_lit"):
                lit[mask] = 255
            texture = mat.get("pbrMetallicRoughness", {}).get("baseColorTexture")
            if texture is not None:
                index = texture["index"]
                if index not in self.images:
                    self.images[index] = np.array(self.f.image(index).convert("RGB"))
                im = self.images[index]
                ids = q.tri[hit["primID"][mask]]
                u, v = hit["u"][mask], hit["v"][mask]
                bary = np.stack((1.0 - u - v, u, v), axis=1)
                uv = np.einsum("ij,ijk->ik", bary, q.uv[ids])
                px, py = np.floor(uv * im.shape[1::-1]).astype(int).T
                col = im[py % im.shape[0], px % im.shape[1]] * col / 255.0
            rgb[mask] = col * 255.0
        # A shallow baked ambient term preserves recessed bays in oblique
        # views. No directional light is baked into the diffuse texture.
        missing = (hit["geomID"] < 0).reshape(m, n)
        assert not missing.all()
        indices = distance_transform_edt(
            missing, return_distances=False, return_indices=True
        )
        rgb = rgb.reshape(m, n, 3)[tuple(indices)]
        depth = -hit["tfar"].reshape(m, n)[tuple(indices)]
        size = max(self.hi - self.lo)
        ao = np.clip((maximum_filter(depth, size=7) - depth) / (size * 0.028), 0.0, 1.0)
        rgb *= 1.0 - 0.293 * gaussian_filter(ao, 0.719)[:, :, None]
        rgb = np.clip(
            rgb.reshape(height, 2, width, 2, 3).mean((1, 3)), 0.0, 255.0
        ).astype("u1")
        lamps = lit.reshape(height, 2, width, 2).mean((1, 3)).astype("u1")
        return Image.fromarray(
            np.pad(rgb, ((4, 4), (4, 4), (0, 0)), mode="edge")
        ), Image.fromarray(lamps)


class Skin:
    def __init__(self, tiles, key, layers, effect=84):
        self.effect = effect
        self.layers = layers
        self.tiles = tiles
        self.key = key
        self.vertices = bytearray()
        self.indices = [[], []]

    def polygon(self, view, corners, kind=0):
        # kind 0 belongs to both radii, 1 is a mid-range feature, 2 far.
        v = np.array(corners, dtype=float)
        n = np.cross(v[1] - v[0], v[2] - v[0])
        a, b, j, sign = axes(min(view, 4))
        if view == 5:
            sign = -1
        if n[j] * sign < 0:
            v = v[::-1]
            n = -n
        n = n / np.linalg.norm(n)
        assert np.isfinite(n).all() and v.min() >= 0.0 and v.max() <= 1.0
        start = len(self.vertices) // 20
        page, x, y, w, h = self.tiles[self.key, min(view, 4)]
        for p in v:
            pos = np.rint((p * 2.0 - 1.0) * 32767.0).astype(int)
            uv = (np.array([x, y]) + p[[a, b]] * [w, h]) / 1024.0
            self.vertices += struct.pack(
                "<3h3b3B2e4B",
                *pos,
                *np.rint(n * 127.0).astype(int),
                248,
                248,
                248,
                *uv,
                self.layers[page],
                180,
                5,
                self.effect,
            )
        for k in range(1, len(v) - 1):
            for level, t in enumerate(self.indices):
                if not kind or kind == level + 1:
                    t.extend((start, start + k, start + k + 1))

    def mass(self, l, r, f, b, h, base=0.0, kind=0, ridge=None):
        # An optional (axis, location, peak) supplies two roof pitches
        # and closes the triangular gable on both supporting walls.
        assert l < r and f < b and base < h
        axes = (0, 1, 2) if not ridge or ridge[0] == 2 else (2, 1, 0)
        if axes[0] == 2:
            l, r, f, b = f, b, l, r

        def wall(j, points):
            view = (2, 3, 0, 1, 4, 5)[j] if axes[0] == 2 else j
            self.polygon(view, [[p[t] for t in axes] for p in points], kind)

        if base > 0.0:
            wall(5, [(l, base, f), (r, base, f), (r, base, b), (l, base, b)])
        for i, z in enumerate((f, b)):
            wall(i, [(l, base, z), (r, base, z), (r, h, z), (l, h, z)])
        for i, x in enumerate((l, r)):
            section = [(x, base, f), (x, base, b), (x, h, b)]
            if ridge:
                section.append((x, ridge[2], ridge[1]))
            section.append((x, h, f))
            wall(i + 2, section)
        top = [(f, h), (b, h)]
        if ridge:
            top.insert(1, (ridge[1], ridge[2]))
        for (a, y), (z, w) in zip(top, top[1:]):
            wall(4, [(l, y, a), (r, y, a), (r, w, z), (l, w, z)])

    def finish(self, bank):
        dimensions, original = bank.meshes[self.key]
        v, front, _, _ = struct.unpack_from("<4I", original)
        first = np.frombuffer(original, dtype="<u2", count=front, offset=16 + 20 * v)
        used, ix = np.unique(first, return_inverse=True)
        base = np.frombuffer(original, dtype="V20", count=v, offset=16)[used]
        n = len(used) + len(self.vertices) // 20
        assert n <= 65535
        mid, far = self.indices
        assert len(far) > 0 and len(far) <= len(mid) <= front
        header = struct.pack("<4I", n, front, len(mid), len(far))
        ids = np.concatenate(
            (ix.ravel(), np.array(mid) + len(used), np.array(far) + len(used))
        )
        output = (
            header + base.tobytes() + bytes(self.vertices) + ids.astype("<u2").tobytes()
        )
        bank.meshes[self.key] = (dimensions, output)
        report = bank.report[self.key]
        report.update(
            vertices=n,
            lod=[front // 3, len(mid) // 3, len(far) // 3],
            bytes=len(output),
        )
        print(self.key, "sealed", n, *report["lod"], flush=True)


def model(s):
    # Normalised dimensions measured on the source shells, not city lots.
    # Door canopies and small roof access structures disappear at distance.
    p = s.mass
    if s.key == "StreetShop":
        p(0.066, 0.995, 0.073, 0.997, 0.785)
        p(0.0, 0.081, 0.241, 0.969, 0.773, kind=1)
        p(0.209, 0.984, 0.0, 0.089, 0.216, 0.189, 1)
        p(0.701, 0.937, 0.696, 0.933, 0.983, 0.773, 1)
    elif s.key == "StreetEstate":
        p(0.002, 0.998, 0.117, 0.895, 0.867)
        for j in range(4):
            a = 0.08 + 0.235 * j
            p(a, a + 0.132, 0.029, 0.129, 0.881, 0.164, 1)
        p(0.378, 0.594, 0.795, 0.978, 0.976, 0.784, 1)
    elif s.key == "StreetOffice":
        p(0.048, 0.952, 0.271, 0.938, 0.823)
        p(0.007, 0.998, 0.171, 0.997, 0.125)
        p(0.241, 0.758, 0.47, 0.772, 0.898, 0.811)
        p(0.427, 0.569, 0.0, 0.274, 0.071, 0.0, 1)
        p(0.304, 0.379, 0.651, 0.725, 0.992, 0.886, 1)
    elif s.key == "StreetApartments":
        p(0.012, 0.988, 0.087, 0.912, 0.888)
        for a in (0.116, 0.434, 0.752):
            p(a, a + 0.132, 0.0, 0.096, 0.824, 0.181, 1)
            p(a, a + 0.132, 0.906, 0.986, 0.824, 0.181, 1)
        p(0.383, 0.622, 0.573, 0.726, 0.976, 0.877, 1)
    elif s.key == "StreetCottage":
        p(0.031, 0.969, 0.212, 0.953, 0.466, ridge=(2, 0.56, 0.868))
        p(0.354, 0.642, 0.037, 0.231, 0.489, ridge=(0, 0.5, 0.608))
        p(0.381, 0.619, 0.203, 0.504, 0.704, 0.365, 1, (0, 0.5, 0.815))
        p(0.676, 0.745, 0.497, 0.562, 0.994, 0.799, 1)
    elif s.key == "StreetHouse":
        p(0.032, 0.969, 0.202, 0.974, 0.465, ridge=(2, 0.586, 0.904))
        p(0.34, 0.66, 0.048, 0.216, 0.321, ridge=(0, 0.50, 0.386))
        p(0.314, 0.38, 0.481, 0.562, 0.998, 0.752, 1)
    elif s.key == "StreetGarage":
        p(0.044, 0.956, 0.136, 0.978, 0.673, ridge=(0, 0.5, 0.998))
        p(0.041, 0.959, 0.002, 0.156, 0.036, 0.0, 1)
    elif s.key == "StreetMarket":
        p(0.012, 0.978, 0.144, 0.918, 0.756, ridge=(2, 0.492, 0.995))
        p(0.095, 0.896, 0.059, 0.153, 0.592, 0.523, 1)
        p(0.316, 0.723, 0.901, 0.974, 0.486, 0.0, 1)
    elif s.key == "StreetAdobe":
        p(0.298, 0.784, 0.146, 0.921, 0.832)
        p(0.698, 0.987, 0.246, 0.89, 0.62)
        p(0.038, 0.31, 0.612, 0.856, 0.502)
        p(0.034, 0.059, 0.047, 0.782, 0.412, 0.0, 1)
        p(0.057, 0.308, 0.062, 0.109, 0.377, 0.0, 1)
        p(0.397, 0.445, 0.634, 0.708, 0.982, 0.828, 1)
    elif s.key == "StreetVilla":
        p(0.016, 0.984, 0.024, 0.969, 0.755, 0.161, 1)
        p(0.016, 0.984, 0.024, 0.969, 0.755, 0.0, 2)
        p(0.012, 0.984, 0.383, 0.957, 0.2, 0.0, 1)
        for x in (0.03, 0.339, 0.639, 0.926):
            p(x, x + 0.029, 0.031, 0.083, 0.179, 0.0, 1)
        p(0.549, 0.817, 0.617, 0.939, 0.893, 0.745)
        p(0.635, 0.75, 0.72, 0.817, 0.989, 0.884, 1)
    elif s.key == "StreetTower":
        p(0.003, 0.997, 0.236, 0.91, 0.92)
        for x in (0.199, 0.675):
            p(x, x + 0.156, 0.212, 0.683, 0.971, 0.897, 1)
            p(x, x + 0.117, 0.03, 0.283, 0.072, 0.0, 1)
        for a in (0.027, 0.413, 0.817):
            p(a, a + 0.138, 0.901, 0.986, 0.908, 0.073, 1)
    elif s.key == "StreetWorkshop":
        p(0.016, 0.982, 0.113, 0.972, 0.821, ridge=(0, 0.5, 0.993))
        p(0.049, 0.206, 0.0, 0.12, 0.328, 0.006, 1)
    elif s.key == "StreetSchool":
        p(0.276, 0.991, 0.27, 0.725, 0.803)
        p(0.018, 0.316, 0.19, 0.887, 0.864)
        p(0.307, 0.473, 0.151, 0.278, 0.765, 0.0, 1)
        p(0.177, 0.968, 0.08, 0.986, 0.008, 0.0, 1)
        p(0.651, 0.839, 0.452, 0.607, 0.956, 0.798, 1)
    elif s.key == "StreetDepot":
        p(0.007, 0.989, 0.087, 0.984, 0.843, ridge=(2, 0.53, 0.998))
        p(0.003, 0.998, 0.0, 0.095, 0.009, 0.0, 1)
    else:
        raise ValueError(s.key)


def streetscape(bank, root, table):
    tiles = layout(bank, table)
    pages = [
        Image.new("RGB", (bank.side, bank.side), (121, 129, 130)) for _ in range(2)
    ]
    lights = [Image.new("L", (1024, 1024)) for _ in pages]
    for key, slug, _ in table:
        scan = Scan(Tevy(root, slug, bank.work))
        for i in range(5):
            page, x, y, w, h = tiles[key, i]
            image, glow = scan.project(i, w, h)
            lights[page].paste(glow, (x, y))
            pages[page].paste(image, (x - 4, y - 4))
        del scan
    # Fold two bands of a 512 by 256 light mask into the unused lower
    # eighth of its own atlas page. No extra bindings or texture layers.
    for page, mask in zip(pages, lights):
        mask = mask.resize((512, 256), Image.Resampling.BOX)
        for i in range(2):
            page.paste(mask.crop((0, 128 * i, 512, 128 * (i + 1))), (i * 512, 896))
    layers = [bank.texture("facades-" + str(i), p) for i, p in enumerate(pages)]
    for key, _, _ in table:
        shell = Skin(tiles, key, layers)
        model(shell)
        shell.finish(bank)
