"""Bake licensed retail furniture into the facade arrays. No asset download at runtime.

The eight scenes follow signs.STOCK. Each occupies one 512² colour layer and a
256² coverage/ambient-shadow layer. All views are orthographic in local metres.
Room rays, the lit ceiling and reflections are evaluated in facade.glsl.
"""

import argparse
import json
import math
import struct
import sys
from functools import lru_cache
from hashlib import sha256
from pathlib import Path
from urllib.request import urlopen

import ispc_texcomp as bc
import numpy as np
from embreex.mesh_construction import TriangleMesh
from embreex.rtcore_scene import EmbreeScene
from facades import bc4
from PIL import Image
from scipy.ndimage import distance_transform_edt, gaussian_filter

sys.path.insert(0, str(Path(__file__).parent / "vehicles"))
from readers import extent, norm
from tevy import Tevy

MANIFEST = json.loads(Path(__file__).with_suffix(".json").read_bytes())
ROOT = Path(__file__).resolve().parents[1]
SPAN, RISE, DEPTH = 6.48, 2.67, 3.46


def fetch(assets, offline):
    for name, (version, size, digest) in MANIFEST.items():
        key = f"{name}/v{version}/lod0.glb"
        dest = assets / "tevy" / key
        if dest.is_file() or offline:
            raw = dest.read_bytes()
        else:
            with urlopen("https://tevy.dev/models/" + key, timeout=90) as response:
                raw = response.read(size + 1)
        if len(raw) != size or sha256(raw).hexdigest() != digest or raw[:4] != b"glTF":
            raise ValueError(key)
        meta = json.loads(raw[20 : 20 + struct.unpack_from("<I", raw, 12)[0]])
        if "CC0 1.0" not in meta["asset"]["copyright"]:
            raise ValueError("Unexpected license " + key)
        if not dest.is_file():
            dest.parent.mkdir(parents=True, exist_ok=True)
            dest.write_bytes(raw)
        # Tevy() looks for one pinned version under each slug.
        if next(dest.parent.parent.glob("v*/lod0.glb")) != dest:
            raise ValueError("Use a separate cache for " + key)


@lru_cache(maxsize=12)
def load(name):
    model = Tevy(assets, name, work)
    # Source +Z faces the street, Y grows towards the ceiling.
    return model, list(model.iterate())


@lru_cache(maxsize=12)
def paint(name, index):
    return np.asarray(load(name)[0].image(index))


class Display:
    """A rear elevation, a return or a free-standing island."""

    def __init__(self):
        self.parts = []

    def add(self, name, x, y=0.0, z=0.0, scale=1.0, angle=0.0, tint=(1.0, 1.0, 1.0)):
        model, parts = load(name)
        lo, hi = extent(parts)
        c, s = math.cos(angle), math.sin(angle)
        basis = np.array([[c, 0.0, s], [0.0, 1.0, 0.0], [-s, 0.0, c]]) * scale
        foot = (lo + hi) * 0.5
        foot[1] = lo[1]
        base = np.array([x, y, z]) - basis @ foot
        for p in parts:
            # The street window supplies the outer layer of glass. Preserve
            # what can be seen through the transparent front of appliances.
            if p.mat in (
                "shelf_glass_0",
                "door_glass_0",
                "chiller_glass",
                "gauge_glass_0",
                "display-case-set_glass_case_table_glass",
            ):
                continue
            if name == "bakers-awning-stall":
                # Keep the bread table under the shop's own awning.
                p = p.subset(p.pos[p.tri, 1].max(axis=1) < 1.53)
            m = model.materials[p.material]
            src = m.get("pbrMetallicRoughness", {})
            texture = src.get("baseColorTexture", {}).get("index")
            color = np.power(src.get("baseColorFactor", [1.0] * 4)[:3], 1.0 / 2.2) * tint
            if p.mat.startswith("bottle_glass"):
                color = {"amber": (0.665, 0.31, 0.107), "green": (0.19, 0.381, 0.202)}.get(
                    p.mat.split("_")[-2], (0.612, 0.557, 0.427)
                )
            self.parts.append((p.transform(basis, base), name, texture, np.array(color)))


def arrange(trade):
    rear, left, right, island = (Display() for i in range(4))
    if trade == 0:
        for x in (-2.16, 0.0, 2.16):
            rear.add("coffee-bar-counter", x, scale=(1.785, 0.94, 1.0), tint=(0.83, 0.71, 0.59))
            for j in (-1, 0, 1):
                rear.add("oak-kitchen-open-shelf", x + j * 0.704, 1.61, scale=(1.16, 0.91, 1.0))
                for row in range(3):
                    rear.add(
                        "crusty-bread-loaf",
                        x + j * 0.704 + 0.2 * (row - 1),
                        0.902,
                        0.16,
                        1.03,
                        angle=0.642 * row,
                    )
        for side in (left, right):
            side.add("bakers-awning-stall", 0.0)
            for k in range(4):
                side.add("oak-kitchen-open-shelf", -0.92 + k * 0.61, 1.63)
        island.add("bakers-awning-stall", -1.63, scale=(1.16, 1.0, 1.0))
        island.add("glass-table-display-case", 1.86, scale=(1.53, 1.0, 1.0))
        for i in range(8):
            island.add("crusty-bread-loaf", 0.91 + 0.27 * i, 0.942, 0.02, 1.16, angle=i * 0.29)
        island.add("snake-plant-in-concrete-pot", 1.02, 1.23, scale=0.72)
    if trade == 1:
        rear.add("back-bar-shelves", -1.33, scale=(1.039, 0.955, 1.0))
        for x in (0.924, 2.13):
            rear.add("coffee-bar-counter", x)
            rear.add("oak-kitchen-open-shelf", x, 1.647, scale=(1.52, 0.91, 1.0))
        rear.add("espresso-machine", 0.924, 0.958)
        for i in range(4):
            rear.add("espresso-cup", 1.72 + 0.159 * i, 0.96, 0.23)
        left.add("back-bar-shelves", 0.0, scale=(1.0, 0.94, 1.0))
        for wall, positions in ((right, [-0.767, 0.74]), (island, [-2.28, 0.05, 2.22])):
            for i, x in enumerate(positions):
                wall.add("bentwood-cafe-chair", x - 0.443, angle=1.19)
                wall.add("marble-bistro-table", x, z=0.08)
                wall.add("bentwood-cafe-chair", x + 0.411, z=0.2, angle=-1.78)
                wall.add("takeaway-coffee-cup", x - 0.119, 0.755)
                if i != 1:
                    wall.add("dried-flowers-in-jug", x + 0.09, 0.755, scale=0.59)
    if trade == 2:
        rear.add("glass-door-fridge-row", -1.283)
        rear.add("grocery-shelf-run", 1.906)
        for side in (left, right):
            side.add("grocery-shelf-run", -0.27)
            side.add("stacked-shopping-baskets", 1.29)
        island.add("checkout-counter", -1.231, angle=0.14)
        for i in range(3):
            x = 1.283 + 0.679 * i
            island.add("wooden-crate", x)
            island.add("crate-of-apples", x, 0.603, angle=0.088 * i)
    if trade == 3:
        for i in range(8):
            for row in (0, 1):
                rear.add("washing-machine", -2.65 + 0.751 * i, row * 0.95, scale=1.108)
        for j in range(4):
            left.add("washing-machine", -1.17 + 0.76 * j, scale=1.14)
            left.add("oak-kitchen-open-shelf", -1.17 + 0.76 * j, 1.49, scale=(1.21, 0.913, 0.97))
        right.add("stainless-prep-table-long", -0.5)
        right.add("stacked-shopping-baskets", -0.81, 0.904)
        right.add("snake-plant-in-concrete-pot", 1.14, scale=1.46)
        island.add("stainless-prep-table-long", -1.811)
        island.add("stacked-shopping-baskets", -2.28, 0.918)
        island.add("bentwood-cafe-chair", 1.465, angle=-0.42)
        island.add("bentwood-cafe-chair", 2.07, angle=-0.297)
        island.add("snake-plant-in-concrete-pot", 2.789, scale=1.19)
    if trade == 4:
        rear.add("tool-chest-bench", -1.62, scale=1.08)
        rear.add("tyre-machine-set", 1.57)
        left.add("tool-chest-bench", 0.0)
        right.add("mountain-bicycle", -0.337, 0.31, angle=1.57)
        right.add("road-bicycle", 0.6, 1.349, angle=-1.57)
        for i, name in enumerate(("mountain-bicycle", "city-bicycle", "road-bicycle")):
            island.add(name, (i - 1) * 2.11, angle=(1.312 if i != 1 else -1.309))
    if trade == 5:
        for layer, count in ((rear, 6), (left, 3), (right, 3)):
            for i in range(count):
                layer.add(
                    "bookshelf",
                    (i - (count - 1) / 2) * 1.048,
                    scale=(1.11, 1.197, 1.0),
                    tint=(1.196, 1.213, 1.141) if i % 3 == 0 else (1.47, 1.397, 1.291),
                )
        for k, x in enumerate((-1.773, 1.772)):
            island.add("coffee-bar-counter", x, scale=(1.72, 0.813, 1.0), tint=(0.615, 0.598, 0.537))
            for j in range(6):
                column = x + (j - 2.5) * 0.302
                if (j + 2 * k) % 4 == 0:
                    for row in range(4):
                        island.add(
                            "lying-book-stack", column, 0.782 + 0.096 * row, 0.17, angle=0.16 * row
                        )
                else:
                    island.add(
                        "upright-book-row" if j % 2 else "book-row-with-leaning-book",
                        column,
                        0.782,
                        scale=(0.977, 1.0 + 0.048 * j, 1.0),
                    )
            island.add("dried-flowers-in-jug", x - 0.39, 0.782, -0.24, 0.74)
    if trade == 6:
        rear.add("tool-chest-bench", 1.629, scale=1.078)
        for x in (-2.578, -1.411, -0.502):
            rear.add("wooden-crate", x, scale=(1.507, 1.371, 1.0))
            rear.add("paint-bucket", x, 0.828, scale=1.38)
            rear.add("oak-kitchen-open-shelf", x, 1.52, scale=(1.403, 0.943, 1.0))
        rear.add("paint-bucket", -2.116, angle=0.83)
        left.add("tool-chest-bench", 0.0)
        right.add("stainless-prep-table-long", -0.479)
        for i in range(3):
            right.add("paint-bucket", -0.94 + 0.36 * i, 0.92)
        for i in range(7):
            if i == 3:
                continue
            x = (i - 3) * 0.868
            island.add("wooden-crate", x, scale=(1.414, 1.115, 1.0))
            for j in range(2 + (i * 5) % 3):
                island.add(
                    "paint-bucket",
                    x + (j % 2 - 0.5) * 0.409,
                    0.668 + (j // 2) * 0.291,
                    scale=1.07,
                    angle=0.4 * i,
                    tint=(0.91, 0.766, 0.49) if i % 2 else (0.63, 0.77, 0.93),
                )
    if trade == 7:
        rear.add("potted-alley-plants", -1.085, scale=1.121)
        rear.add("sunflower", 2.45, scale=1.12, angle=1.42)
        rear.add("bird-of-paradise-plant", 1.694)
        for j in range(3):
            x = -2.31 + 1.32 * j
            rear.add("plank-plant-shelf", x, 1.266)
            rear.add("dried-flowers-in-jug", x, 1.488)
            rear.add("snake-plant-in-concrete-pot", x + 0.413, 1.488, scale=0.84)
        for side in (left, right):
            side.add("potted-houseplant", -0.71, scale=1.167)
            side.add("bird-of-paradise-plant", 0.821, scale=1.467, angle=0.85)
        for k in range(6):
            if k == 2:
                continue
            x = -2.69 + k * 1.059
            h = (0.46, 0.574, 0.39, 0.736, 0.542, 0.452)[k]
            island.add("wooden-crate", x, scale=(1.29, h / 0.6, 1.0))
            for i in (-1, 1):
                island.add(
                    "tulip-cluster",
                    x + 0.156 * i,
                    h - 0.021,
                    angle=0.942 * k + 0.62 * i,
                    scale=1.0 + 0.19 * i,
                )
        island.add("bird-of-paradise-plant", -2.312, 0.03, -0.54, 1.43)
        island.add("sunflower", 2.338, 0.19, -0.52, angle=1.41)
    return rear, left, right, island


def photograph(panel, width, height, span, trade, front=False, draft=False):
    # One Embree tree per elevation, including repeated pieces. No ray
    # queries or material tables from the original meshes survive export.
    geometry = EmbreeScene()
    verts = []
    faces = []
    normals = []
    uvs = []
    end = []
    base = 0
    last = 0
    for p, _, _, _ in panel.parts:
        verts.append(p.pos)
        normals.append(p.nrm)
        uvs.append(p.uv)
        faces.append(p.tri.astype(np.int32) + base)
        base += len(p.pos)
        last += len(p.tri)
        end.append(last)
    vertices = np.concatenate(verts).astype("f4")
    tri = np.concatenate(faces).astype("i4")
    _mesh = TriangleMesh(geometry, vertices, tri)  # Keep the Embree mesh alive for all passes.
    width *= 1 if draft else 2
    height *= 1 if draft else 2
    u, v = np.meshgrid((np.arange(width) + 0.5) / width, (np.arange(height) + 0.5) / height)
    x, y = (u - 0.5) * span, v * RISE
    start = np.stack([x, y, np.full_like(x, 4.0)], axis=-1).reshape(-1, 3).astype("f4")
    dirs = np.zeros_like(start)
    dirs[:, 2] = -1.0
    hits = geometry.run(start, dirs, query="INTERSECT", output=1)
    ok = hits["geomID"] >= 0
    pid = hits["primID"][ok]
    weights = np.stack([1.0 - hits["u"][ok] - hits["v"][ok], hits["u"][ok], hits["v"][ok]], axis=1)

    def values(series):
        return np.einsum("nv,nvi->ni", weights, np.concatenate(series)[tri[pid]])

    st = values(uvs) % 1.0
    n = norm(values(normals))
    n[n[:, 2] < 0] *= -1.0
    owner = np.searchsorted(end, pid, side="right")
    # Stable material order for the few interior textured meshes.
    pigment = np.zeros_like(n)
    for i, (_, name, slot, color) in enumerate(panel.parts):
        take = owner == i
        if not take.any():
            continue
        if slot is not None:
            pic = paint(name, slot)
            ix = (st[take, 0] * pic.shape[1]).astype(int) % pic.shape[1]
            iy = (st[take, 1] * pic.shape[0]).astype(int) % pic.shape[0]
            pigment[take] = pic[iy, ix, :3] / 255.0
        else:
            pigment[take] = 1.0
        pigment[take] *= color
    background = [
        (0.628, 0.49, 0.352),
        (0.578, 0.473, 0.354),
        (0.627, 0.657, 0.617),
        (0.711, 0.764, 0.758),
        (0.426, 0.414, 0.375),
        (0.69, 0.603, 0.473),
        (0.585, 0.56, 0.49),
        (0.541, 0.586, 0.505),
    ][trade]
    col = np.zeros_like(start)
    col[~ok] = background
    col[ok] = pigment
    low = vertices[:, 2].min() - 0.015
    pos = start.copy()
    pos[:, 2] = low
    pos[ok, 2] = 4.0 - hits["tfar"][ok]
    normal = np.zeros_like(pos)
    normal[:, 2] = 1.0
    normal[ok] = n
    # Floor contact, diffuse occlusion and broad light from the street.
    # Wall shadows fall forward and down from the ceiling track.
    rays = 2 if draft else 14
    ao = np.zeros(len(pos), np.float32)
    key = np.zeros_like(ao)
    offset = pos + normal * 0.002
    offset[:, 2] += 0.001
    for i in range(rays):
        a = 2.399963229728653 * i
        r = math.sqrt((i + 0.5) / rays)
        direction = np.array([r * math.cos(a), r * math.sin(a), math.sqrt(1.0 - r * r)])
        hemisphere = np.tile(direction, (len(pos), 1)).astype("f4")
        distance = geometry.run(offset, hemisphere, query="DISTANCE")
        ao += 1.0 - np.minimum(distance, 0.65) / 0.65
        hemisphere[:, 0] = 0.17 * direction[0] + 0.118
        hemisphere[:, 1] = 0.76 + 0.19 * direction[1]
        hemisphere[:, 2] = 0.73
        distance = geometry.run(offset, hemisphere, query="DISTANCE")
        key += np.clip((normal * hemisphere).sum(1), 0.0, 1.0) * (distance > 2.18)
    ao = 1.0 - 0.634 * ao / rays
    px, py = pos[:, 0], pos[:, 1]
    spot = (0.5 + 0.5 * np.cos(px * 2.0 * np.pi / (span / (4 if span > 5 else 2)))) ** 3
    soft = np.maximum(0.0, normal @ np.array([-0.435, 0.414, 0.79]))
    gain = (0.394 + 0.333 * soft + 0.497 * key / rays) * ao
    gain *= 0.82 + 0.39 * (py / RISE) + 0.294 * spot * np.exp(-1.418 * (py - 1.88) ** 2)
    gain *= 1.0 - 0.267 * np.exp(-py * 4.71)
    gain *= 1.0 - 0.22 * np.exp((np.abs(px) - span * 0.5) * 7.0)
    col *= gain[:, None]
    # Semi-gloss streaks from light fittings, mostly on steel and glass.
    shine = norm(np.array([[0.096, 0.489, 1.0]]))[0]
    col += np.maximum(0.0, normal @ shine)[:, None] ** 27 * (0.136 + 0.081 * spot[:, None])
    col = col.reshape(height, width, 3)
    ok = ok.reshape(height, width)
    if front:
        # Pad the colour by a few texels under silhouette edges. This lets
        # the linear coverage mip go to zero without a black fringe.
        dist, where = distance_transform_edt(~ok, return_indices=True)
        col = col[where[0], where[1]]
        col[dist > width * 0.019] = 0.0
    else:
        wall = (~ok) * (0.53 + 0.332 * (y < 0.168) + 0.172 * (y > 2.53))
        line = (np.abs((x * 1.296) % 1.0 - 0.5) < 0.007) * 0.224 + (np.abs(y - 0.123) < 0.016) * 0.331
        if trade in (0, 2, 3, 6):
            line += 0.167 * ((y * 3.51) % 1.0 < 0.055) + 0.113 * ((x * 1.98) % 1.0 < 0.029)
        col *= 1.0 - (wall * line)[:, :, None]
    return np.uint8(np.clip(col * 255.0 + 0.5, 0.0, 255.0)), np.uint8(ok) * 255


def storefront(trade, draft):
    panels = arrange(trade)
    # Pixel centres and 8 px of margin match the shader even at grazing angles.
    views = [
        (8, 8, 496, 176, SPAN),
        (8, 200, 240, 120, DEPTH),
        (264, 200, 240, 120, DEPTH),
        (8, 336, 496, 168, SPAN),
    ]
    rgba = np.zeros((512, 512, 4), np.uint8)
    for i, (x, y, w, h, span) in enumerate(views):
        rgb, alpha = photograph(panels[i], w, h, span, trade, i == 3, draft)
        if not draft:
            rgb = np.asarray(Image.fromarray(rgb).resize((w, h), Image.Resampling.LANCZOS))
            alpha = np.asarray(Image.fromarray(alpha).resize((w, h), Image.Resampling.BOX))
        area = rgba[y - 8 : y + h + 8, x - 8 : x + w + 8]
        area[:, :, :3] = np.pad(rgb, ((8, 8), (8, 8), (0, 0)), mode="edge")
        if i == 3:
            area[:, :, 3] = np.pad(alpha, 8, mode="edge")
            density = np.mean(alpha[: int(0.41 * h)], axis=0) / 255.0
            edge = gaussian_filter(np.max(alpha[: int(0.156 * h)], axis=0) / 255.0, 4.0)
            row = gaussian_filter(density, 6.0) * 0.67 + edge * 0.33
            # A second lookup in the back panel's otherwise unused mask
            # anchors the island to the tiled floor as the camera pans.
            d = np.arange(176) / 176.0
            contact = row[None, :] * np.exp(-106.0 * (d[:, None] - 0.317) ** 2)
            contact += 0.46 * np.exp(-15.0 * (1.0 - d[:, None]))
            contact += 0.46 * np.exp(-np.minimum(np.arange(w), np.arange(w)[::-1])[None, :] / 19.0)
            rgba[8:184, 8:504, 3] = np.uint8(np.clip(contact * 255.0, 0.0, 255.0))
    return rgba


def pack(layers):
    blob = bytearray(b"FTDELI01")
    for mask, side in [(False, 512), (True, 256)]:
        mip = [
            Image.fromarray(q[:, :, 3] if mask else q[:, :, :3]).resize(
                (side, side), Image.Resampling.BOX
            )
            for q in layers
        ]
        while side:
            out = []
            size = max(4, side)
            for img in mip:
                tile = img if size == side else img.resize((4, 4), Image.Resampling.NEAREST)
                if mask:
                    out.append(bc4(np.asarray(tile)))
                else:
                    raw = bc.RGBASurface(tile.convert("RGBA").tobytes(), size, size)
                    payload = bc.compress_blocks_bc1(raw)[: size * size // 2]
                    out.append(payload)
            data = np.frombuffer(b"".join(out), dtype="<u8")
            if mask:
                # Same sparse BC4 block stream as Signs::expand.
                live = data != 0
                blob.extend(np.packbits(live, bitorder="little").tobytes())
                blob.extend(data[live].tobytes())
            else:
                blob.extend(data.tobytes())
            side //= 2
            if side:
                mip = [q.resize((side, side), Image.Resampling.BOX) for q in mip]
    return blob


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("assets", type=Path)
    parser.add_argument("work", type=Path)
    parser.add_argument("--offline", action="store_true")
    parser.add_argument("--draft", action="store_true", help="Only write fast inspection views")
    opts = parser.parse_args()
    assets, work = opts.assets, opts.work
    work.mkdir(parents=True, exist_ok=True)
    fetch(assets, opts.offline)
    layers = []
    for trade in range(8):
        rgba = storefront(trade, opts.draft)
        Image.fromarray(rgba[::-1, :, :3]).save(work / f"shop-{trade}.png")
        layers.append(rgba)
        print(trade, flush=True)
    if not opts.draft:
        data = pack(layers)
        (ROOT / "data" / "arcades.bin").write_bytes(data)
        print(len(data), "bytes", sha256(data).hexdigest())
