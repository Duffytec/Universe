"""Project the same CC0 wall modules that supply the nearby hardware.

Only the resulting five pairs of texture layers go into walls.bin. The
source geometry and offline ray caster never run inside the player.
"""

import json
import sys
from hashlib import sha256
from pathlib import Path

import numpy as np
from embreex.mesh_construction import TriangleMesh
from embreex.rtcore_scene import EmbreeScene
from PIL import Image
from scipy.ndimage import distance_transform_edt, gaussian_filter

TOOLS = Path(__file__).parent / "vehicles"
sys.path.insert(0, str(TOOLS))
from fittings import MODULES, projecting
from tevy import Tevy


def project(model, crop, width, height, bay=False, stone=False, detailed=False):
    # The source +Z forward is turned to game -Z by the loader.
    # Looking from the street, increasing local X goes to the left.
    parts = model.parts()
    if bay:
        body = parts[-1]
        parts = [p for p in parts[:-1] if not p.mat.startswith("neon")] + [
            body if detailed else body.subset(~projecting(body))
        ]
    front = -15.0
    scene = EmbreeScene()
    # Keep the backing geometry alive for the ray queries below.
    _geometry = [TriangleMesh(scene, part.pos.astype("f4"), part.tri.astype("i4")) for part in parts]
    l, b, w, h = crop
    x, y = np.meshgrid(
        l + (np.arange(width) + 0.5) * w / width, b + (np.arange(height) + 0.5) * h / height
    )
    origin = np.stack([x, y, np.full_like(x, front)], axis=-1).reshape(-1, 3).astype("f4")
    directions = np.zeros_like(origin)
    directions[:, 2] = 1.0
    r = scene.run(origin, directions, query="INTERSECT", output=1)
    rgb = np.zeros_like(origin)
    glass = np.zeros(len(origin), bool)
    depth = -r["tfar"] - front
    for i, part in enumerate(parts):
        live = r["geomID"] == i
        if not live.any():
            continue
        u, v = r["u"][live], r["v"][live]
        bary = np.stack([1.0 - u - v, u, v], axis=1)
        tri = part.tri[r["primID"][live]]
        normal = np.einsum("nv,nvi->ni", bary, part.nrm[tri])
        factor = model.materials[part.material].get("pbrMetallicRoughness", {})
        texture = factor.get("baseColorTexture")
        coating = factor.get("baseColorFactor", [1.0, 1.0, 1.0, 1.0])[:3]
        if texture:
            uv = np.einsum("nv,nvi->ni", bary, part.uv[tri]) % 1.0
            image = np.asarray(model.image(texture["index"]))
            iy, ix = (
                np.floor(uv[:, 1] * image.shape[0]).astype(int),
                np.floor(uv[:, 0] * image.shape[1]).astype(int),
            )
            rgb[live] = image[iy, ix, :3] * np.power(coating, 0.455)
        else:
            rgb[live] = np.power(coating, 0.455) * 255.0
        rgb[live] *= (0.74 + 0.26 * np.minimum(1.0, np.abs(normal[:, 2])))[:, None]
        if "glass" in part.mat or "window_lit" in part.mat or "windows_lit" in part.mat:
            glass[live] = True
    ok = r["geomID"] >= 0
    if not ok.all():
        if ok.mean() < 0.985:
            raise ValueError("Insufficient facade coverage")
        mask = ~ok.reshape(height, width)
        indices = distance_transform_edt(mask, return_distances=False, return_indices=True)
        nearest = np.ravel_multi_index(indices, (height, width)).ravel()
        rgb, glass, depth = rgb[nearest], glass[nearest], depth[nearest]
    shape = height, width
    rgb = rgb.reshape(*shape, 3)
    glass = glass.reshape(shape)
    depth = depth.reshape(shape)
    if stone:
        glass |= (depth < -0.235) & (rgb[:, :, 0] < 148.0) & (rgb[:, :, 1] < 139.0)
        rgb *= 0.83
    if bay or stone:
        d = np.clip(depth - np.median(depth), -0.27, 0.4)
        for size, strength in ((0.032, 3.13), (0.128, 1.94), (0.50, 0.87)):
            rgb *= np.clip(
                1.0 - strength * (gaussian_filter(d, (height * size / h, width * size / w)) - d),
                0.64,
                1.0,
            )[:, :, None]
    # Strip fixed night light from source windows. Exposure, interior
    # parallax, blinds and sunlight belong to the live scene.
    rgb[glass] = [53.0, 61.0, 63.0]
    if not bay and not stone:
        red = np.maximum(0.0, rgb[:, :, 0] - rgb[:, :, 1])
        surface = (red > 22.0) & (~glass)
        rgb[surface] = rgb[surface, 0, None] * np.array([0.883, 0.853, 0.795])
    return np.dstack((rgb, glass * 255)).clip(0.0, 255.0).astype("u1")


def extra_layers(assets, work):
    pinned = json.loads((TOOLS / "inputs.json").read_text(encoding="utf8"))

    def load(name):
        key, _, _, size, digest = next(row for row in pinned if row[0].startswith("tevy/" + name + "/"))
        raw = (assets / key).read_bytes()
        if len(raw) != size or sha256(raw).hexdigest() != digest:
            raise ValueError("Source mismatch: " + name)
        model = Tevy(assets, name, work)
        if model.source != (assets / key):
            raise ValueError("Unpinned version: " + name)
        return model

    panels = [project(load(name), (-6.0, 0.0, 6.0, 3.0), 1024, 512, bay=True) for _, name, _ in MODULES]
    # A small wrap gutter keeps adjacent bay windows isolated at grazing angles.
    for i in (0, 2):
        pair = []
        for p in panels[i : i + 2]:
            # The fourth channel is glass coverage, not opacity. Keep it
            # independent during filtering, including over opaque plaster.
            image = np.stack(
                [
                    np.asarray(Image.fromarray(a).resize((1024, 492), Image.Resampling.LANCZOS))
                    for a in np.moveaxis(p, -1, 0)
                ],
                axis=-1,
            )
            assert image[:, :, :3].mean() > 53.0
            pair.append(np.pad(image, ((10, 10), (0, 0), (0, 0)), mode="edge"))
        yield np.vstack(pair)
    yield project(load("facade-stone-module"), (-9.0, 0.0, 9.0, 12.0), 1024, 1024, stone=True)
    nordic = project(load("nordic-house-wall-window"), (-1.0, 0.0, 2.0, 2.8), 512, 512)
    yield np.tile(nordic, (2, 2, 1))
    # Across the street budget, bake the accessories into the same projection.
    # Four lower-resolution modules share one layer. The border avoids colour
    # and glass leaks from the next balcony, even under mip filtering.
    distant = []
    for _, name, _ in MODULES:
        panel = project(load(name), (-6.0, 0.0, 6.0, 3.0), 492, 492, bay=True, detailed=True)
        distant.append(np.pad(panel, ((10, 10), (10, 10), (0, 0)), mode="edge"))
    yield np.vstack([np.hstack(distant[0::2]), np.hstack(distant[1::2])])
