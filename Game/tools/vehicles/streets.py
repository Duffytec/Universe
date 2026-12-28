"""Bake a town kit into BC1 texture arrays and bounded instanced meshes."""

from dataclasses import replace
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
import numpy as np
from PIL import Image
from embreex.rtcore_scene import EmbreeScene
from embreex.mesh_construction import TriangleMesh
from tevy import Tevy
from bank import Finish, albedo
from readers import extent

# Near, middle and distant triangle budgets. The names are pinned in inputs.json.
LANDMARKS = [
    ("StreetShop", "corner-shop-block", (6650, 1510, 242)),
    ("StreetEstate", "public-housing-slab", (10010, 1970, 252)),
    ("StreetOffice", "office-tower", (9150, 2190, 212)),
    ("StreetApartments", "apartment-block", (10480, 1970, 261)),
]
PROPS = [
    ("StopFrame", "glass-bus-shelter", (2930, 562, 124)),
    ("StreetBench", "park-bench", (940, 306, 94)),
    ("StreetCycle", "city-bicycle", (3460, 625, 124)),
    ("StreetVendor", "drink-vending-machine-white", (1092, 253, 66)),
    ("StreetHydrant", "fire-hydrant", (810, 212, 66)),
    ("StreetPost", "mailbox-row", (170, 0, 62)),
    ("StreetBin", "street-recycling-bin", (72, 0, 20)),
    ("StreetPole", "utility-pole", (1320, 529, 192)),
    ("RoofTanks", "rooftop-water-tank", (825, 212, 52)),
    ("RoofDish", "rooftop-satellite-dish-small", (586, 188, 58)),
    ("RoofCooling", "rooftop-condenser-pair", (316, 147, 48)),
    ("RoofHandler", "rooftop-air-handler", (198, 0, 52)),
    ("RoofVents", "rooftop-vent-stacks", (344, 153, 46)),
    ("InsulatedCrate", "cooler-box", (3076, 672, 116)),
]


def roof(parts):
    # Bake vertical support from the actual roofs. Quantised normalised heights
    # are independent of the final parcel scale and require neither a BVH nor
    # the full triangle set during flight.
    points = np.concatenate([p.pos for p in parts]).astype("f4")
    base = np.cumsum([0] + [len(p.pos) for p in parts])
    tri = np.concatenate([p.tri + int(offset) for p, offset in zip(parts, base)])
    scene = EmbreeScene()
    mesh = TriangleMesh(scene, points, tri.astype("i4"))
    low, high = extent(parts)
    size = 24
    ds = (np.arange(size * 3) + 0.5) / (size * 3)
    x, z = np.meshgrid(
        low[0] + (high[0] - low[0]) * ds, low[2] + (high[2] - low[2]) * ds
    )
    p = (
        np.stack([x, np.full_like(z, high[1] + 2.0), z], axis=-1)
        .reshape(-1, 3)
        .astype("f4")
    )
    dirs = np.zeros_like(p)
    dirs[:, 1] = -1.0
    depth = scene.run(p, dirs, query="DISTANCE")
    level = 1.0 - (depth - 2.0) / (high[1] - low[1])
    height = level.reshape(size, 3, size, 3).max((1, 3))
    return np.rint(np.clip(height, 0.0, 1.0) * 255.0).astype(int)


def panels(p, key):
    # A wall in the source GLB is a collection of hard-edged components.
    # Crossing a UV seam can otherwise smear a cornice across several bays.
    # Leave the glazing, signs and major structural parts completely intact.
    if len(p.tri) < 1024 or key not in (
        "StreetShop",
        "StreetEstate",
        "StreetOffice",
        "StreetApartments",
        "StreetVilla",
        "StreetTower",
        "StreetAdobe",
        "StreetWorkshop",
    ):
        return p
    _, welded = np.unique(p.pos.round(5), axis=0, return_inverse=True)
    tri = welded.ravel()[p.tri]
    conn = coo_matrix(
        (np.ones(tri.size, dtype="u1"), (tri.ravel(), np.roll(tri, 1, 1).ravel())),
        shape=(int(tri.max() + 1),) * 2,
    )
    _, group = connected_components(conn, directed=False)
    tag = group[tri[:, 0]]
    a, b, c = p.pos[p.tri].transpose(1, 0, 2)
    area = np.bincount(tag, np.linalg.norm(np.cross(b - a, c - a), axis=1) * 0.5)
    limit = {
        "StreetOffice": 6.0,
        "StreetShop": 0.65,
        "StreetEstate": 7.5,
        "StreetApartments": 1.28,
        "StreetVilla": 0.584,
        "StreetTower": 1.1,
        "StreetAdobe": 0.175,
        "StreetWorkshop": 2.46 if len(p.tri) > 8000 else 0.26,
    }
    keep = area >= limit[key]
    if key != "StreetApartments":
        return p.subset(keep[tag])

    # A balcony's silhouette depends on many narrow rods. Keep the original
    # rails, end posts and crosspieces. Replace each individual spindle by a
    # two-sided strip at its actual centre, with the source material and UV.
    low = np.full((len(area), 3), np.inf)
    high = np.full_like(low, -np.inf)
    np.minimum.at(low, tag, p.pos[p.tri].min(1))
    np.maximum.at(high, tag, p.pos[p.tri].max(1))
    span = high - low
    balcony = (
        (np.maximum(high[:, 2], -low[:, 2]) > 7.1)
        & (low[:, 1] > 4.0)
        & (high[:, 1] < 19.2)
    )
    spindle = (
        balcony
        & (span[:, 1] > 0.85)
        & (span[:, 1] < 1.01)
        & (span[:, 0] < 0.032)
        & (span[:, 2] < 0.032)
    )
    keep |= balcony & ~spindle & ((span[:, 1] > 1.035) | (span[:, 2] > 1.25))
    main = p.subset(keep[tag])
    ids = np.flatnonzero(spindle)
    if not len(ids):
        return main
    _, first = np.unique(tag, return_index=True)
    center = (high[ids] + low[ids]) * 0.5
    front = np.abs(center[:, 2]) > 8.55
    side = np.where(front, np.sign(center[:, 2]), 0.0)
    out = np.where(front, 0.0, np.sign(center[:, 0]))
    normals = np.stack([out, np.zeros_like(side), side], 1)
    dx = normals[:, [2, 1, 0]] * [0.015, 0.0, -0.015]
    dy = span[ids] * [0.0, 0.5, 0.0]
    strips = np.stack(
        (center - dx - dy, center + dx - dy, center + dx + dy, center - dx + dy), 1
    )
    index = np.arange(len(ids))[:, None, None] * 4 + np.array(
        [[0, 1, 2], [2, 3, 0], [0, 2, 1], [2, 0, 3]]
    )
    uv = p.uv[p.tri[first[ids], 0]]
    return replace(
        main,
        pos=np.concatenate([main.pos, strips.reshape(-1, 3)]),
        nrm=np.concatenate([main.nrm, normals.repeat(4, axis=0)]),
        uv=np.concatenate([main.uv, uv.repeat(4, axis=0)]),
        tri=np.concatenate([main.tri, index.reshape(-1, 3) + len(main.pos)]),
    )


def glazing(p, source):
    # Identify broad vertical panes before atlas filtering. Per-pixel guesses
    # cause dark blinds to punch holes and BC1 ringing to make a wall glint.
    span = np.ptp(p.pos[p.tri], axis=1)
    height = span[:, 1]
    width = np.maximum(span[:, 0], span[:, 2])
    face = (
        (np.minimum(span[:, 0], span[:, 2]) < 0.02) & (height > 0.69) & (width > 0.53)
    )
    image = np.asarray(source.image(0).convert("RGB"))
    uv = np.minimum(np.maximum(p.uv[p.tri].mean(1), 0.0), 0.999999)
    x, y = (uv * np.array(image.shape[1::-1])).astype(int).T
    col = image[y, x].astype("i2")
    # Some panels have a warm blind over half of an otherwise blue bay.
    # Pair both halves of the same rectangle, including closed blinds.
    sizes = {
        "apartment-block": [
            (1.4, 1.6),
            (2.3, 1.6),
            (0.9, 1.8),
            (1.0, 2.35),
            (1.0, 2.2),
        ],
        "office-tower": [(1.48, 2.5), (1.48, 2.7), (1.2, 3.2)],
        "public-housing-slab": [(0.70, 1.80), (2.0, 1.0)],
        "corner-shop-block": [(1.0, 1.85), (1.4, 1.85), (1.0, 2.1)],
    }
    selected = (col[:, 0] < 133) & (col[:, 2] >= col[:, 0] - 5)
    for w, h in sizes.get(source.key, []):
        selected |= (np.abs(width - w) < 0.031) & (np.abs(height - h) < 0.031)
    bounds = np.hstack([p.pos[p.tri].min(1), p.pos[p.tri].max(1)])
    _, rect = np.unique(bounds.round(3), axis=0, return_inverse=True)
    return np.bincount(rect.ravel(), (face & selected).astype(int))[rect.ravel()] > 0


def collection(bank, root, table, columns, heights):
    # The source UV islands stay intact. Four texel skirts isolate adjacent
    # tiles through the first mips without a texture binding per prop.
    items = [
        (label, Tevy(root, key, bank.work), limits) for label, key, limits in table
    ]
    side = bank.side // columns
    atlas = Image.new("RGB", (bank.side, bank.side), (96, 105, 107))
    for i, (_, source, _) in enumerate(items):
        tile = (
            source.image(0)
            .convert("RGB")
            .resize((side - 8, side - 8), Image.Resampling.LANCZOS)
        )
        full = np.pad(np.array(tile), ((4, 4), (4, 4), (0, 0)), mode="edge")
        atlas.paste(
            Image.fromarray(full), ((i % columns) * side, (i // columns) * side)
        )
    layer = bank.texture("streets-" + str(columns), atlas)
    for i, (label, source, limits) in enumerate(items):
        models = []
        pane = []
        finishes = {}
        original = source.parts()
        lo, hi = extent(original)
        shift = -(lo + hi) * 0.5
        shift[1] = -lo[1]
        origin = np.array([(i % columns) * side, (i // columns) * side])
        for p in original:
            m = source.materials[p.material]
            name = m["name"]
            if name in ("frit", "vending_glass"):
                continue
            p = panels(p, label).transform(np.eye(3), shift)
            material = albedo(m)
            glass = (
                glazing(p, source)
                if columns == 2 and not name.endswith("_lit")
                else None
            )
            if "glass" in name:
                material = Finish((0.119, 0.175, 0.193), 0.12, 0.48, effect=2)
                pane.append(p)
            else:
                if "baseColorTexture" in m.get("pbrMetallicRoughness", {}):
                    assert m["pbrMetallicRoughness"]["baseColorTexture"]["index"] == 0
                    p = replace(p, uv=(origin + 4 + (side - 8) * p.uv) / bank.side)
                    effect = (
                        (13 if name.endswith("_lit") else 12)
                        if columns == 2
                        else (14 if label == "StreetVendor" else 0)
                    )
                    material = replace(
                        material, layer=layer, rough=0.69, metal=0.024, effect=effect
                    )
                elif name in ("led", "lightbox"):
                    material = replace(material, effect=3)
                if glass is not None and glass.any():
                    slot = 10000 + p.material
                    models.append(replace(p.subset(glass), material=slot))
                    finishes[slot] = replace(material, effect=15)
                    p = p.subset(~glass)
                models.append(p)
            finishes[p.material] = material
        paint = lambda p: finishes[p.material]
        if columns == 2:
            limits = (sum(len(p.tri) for p in models), limits[1], limits[2])
        bank.add(label, models, paint, limits, 12 if columns == 2 else 8)
        if pane:
            assert label == "StopFrame"
            bank.add("StopGlass", pane, paint, (300, 116, 40), 0)
        if columns == 2:
            add_roof(heights, label, models)


# The order is shared with Districts.h. A parcel is just an index and its
# extents. No house models, textures or collider meshes are made per city.
NEIGHBOURS = [
    ("StreetCottage", "red-cottage", (6020, 982, 164)),
    ("StreetHouse", "village-house", (10100, 1160, 184)),
    ("StreetGarage", "garage", (2520, 487, 93)),
    ("StreetMarket", "village-shop", (2360, 473, 108)),
    ("StreetAdobe", "adobe-house", (5820, 925, 145)),
    ("StreetVilla", "korean-villa-block", (10580, 2160, 233)),
    ("StreetTower", "korean-apartment-tower", (18520, 3100, 341)),
    ("StreetWorkshop", "workshop-building", (9790, 1360, 172)),
    ("StreetSchool", "school-building", (10420, 2126, 269)),
    ("StreetDepot", "warehouse", (5940, 1060, 143)),
]


def add_roof(heights, label, models):
    heights.append("{ // " + label)
    for row in roof(models):
        heights.append("    " + ", ".join(map(str, row)) + ",")
    heights.append("},")


def neighbourhoods(bank, root, heights):
    models = [Tevy(root, key, bank.work) for _, key, _ in NEIGHBOURS]
    pages = [Image.new("RGB", (1024, 1024), (120, 122, 121)) for _ in range(3)]
    maps = {}

    def stamp(slot, texture, page, x, y, w=512, h=512, start=0.0, repeat=False):
        source = models[slot].image(texture).convert("RGB")
        # Some generated UVs are indexed into a narrow strip of a square.
        # Repack only this strip, retaining space for the smaller plinths.
        top = int(start * source.height)
        if top:
            source = source.crop((0, top, source.width, source.height))
        inside = source.resize((w - 8, h - 8), Image.Resampling.LANCZOS)
        padded = np.pad(
            np.asarray(inside),
            ((4, 4), (4, 4), (0, 0)),
            mode="wrap" if repeat else "edge",
        )
        pages[page].paste(Image.fromarray(padded), (x, y))
        maps[(slot, texture)] = (
            page,
            np.array([x + 4, y + 4]),
            np.array([w - 8, h - 8]),
            start,
            repeat,
        )

    for j in range(4):
        stamp(j, 0, 0, (j % 2) * 512, (j // 2) * 512)
    stamp(4, 0, 1, 0, 0)
    stamp(5, 0, 1, 512, 0, 512, 256, 0.75)
    stamp(6, 0, 1, 512, 256, 512, 256, 0.65625)
    stamp(7, 0, 1, 0, 512)
    stamp(7, 3, 1, 512, 512)
    # Repeated brick, steel and paving. The map id also selects the UV tile
    # in the fragment shader. Only these surfaces need repeat sampling.
    for k, (j, idx) in enumerate(
        [(8, v) for v in (0, 3, 6, 13, 16, 19, 22, 28)]
        + [(9, v) for v in (0, 3, 6, 9, 18, 21, 24)]
        + [(8, 9)]
    ):
        stamp(j, idx, 2, (k % 4) * 256, (k // 4) * 256, 256, 256, repeat=k != 15)
    layers = [bank.texture("neighbours-" + str(i), im) for i, im in enumerate(pages)]
    for j, ((label, _, limits), f) in enumerate(zip(NEIGHBOURS, models)):
        source = f.parts()
        lo, hi = extent(source)
        shift = -(lo + hi) * 0.5
        shift[1] = -lo[1]
        pieces = []
        finishes = {}

        def add(p, finish):
            slot = len(pieces)
            pieces.append(replace(p, material=slot))
            finishes[slot] = finish

        for p in source:
            m = f.materials[p.material]
            name = m["name"]
            if j == 9 and (
                p.node == "structure" or name.startswith(("floor_", "liner_"))
            ):
                continue  # interior girders and liners are sealed behind opaque siding
            if name.startswith("fence_"):
                continue  # no alpha-tested fence stretched across the school court
            p = panels(p, label).transform(np.eye(3), shift)
            if not len(p.tri):
                continue
            tex = m.get("pbrMetallicRoughness", {}).get("baseColorTexture")
            mat = albedo(m)
            glass = None
            if tex:
                index = tex["index"]
                page, xy, span, start, repeat = maps[j, index]
                effect = 12
                if repeat:
                    effect = 32 + int(xy[0] // 256) + 4 * int(xy[1] // 256)
                else:
                    if j == 3:
                        # A handful of roof faces cross zero. Keep them inside
                        # the same store rather than sampling an adjacent home.
                        uv = np.where(p.uv < -0.0001, p.uv + 1.0, p.uv)
                    else:
                        uv = p.uv
                    assert np.min(uv[:, 1]) >= start - 0.001
                    if name.endswith("_lit"):
                        effect = 65 + 2 * j
                    elif name.startswith("windows_"):
                        effect = 64 + 2 * j
                    elif j < 7 and j != 2:
                        glass = glazing(p, f)
                    cropped = (uv - [0.0, start]) / [1.0, 1.0 - start]
                    p = replace(
                        p, uv=(xy + span * np.clip(cropped, 0.0, 1.0)) / bank.side
                    )
                mat = replace(
                    mat, layer=layers[page], rough=0.691, metal=0.039, effect=effect
                )
            elif name.endswith("glass"):
                mat = replace(mat, effect=64 + 2 * j, rough=0.17)
            elif "emissiveFactor" in m:
                mat = replace(mat, effect=3)
            if glass is not None and glass.any():
                add(p.subset(glass), replace(mat, effect=64 + 2 * j))
                if glass.all():
                    continue
                p = p.subset(~glass)
            add(p, mat)
        bank.add(label, pieces, lambda p: finishes[p.material], limits, 12)
        add_roof(heights, label, pieces)


def streets(bank, root, game):
    heights = [
        "// Normalised top surfaces extracted from the CC0 meshes.",
        "// clang-format off",
    ]
    collection(bank, root, LANDMARKS, 2, heights)
    neighbourhoods(bank, root, heights)
    from silhouette import streetscape

    streetscape(bank, root, LANDMARKS + NEIGHBOURS)
    collection(bank, root, PROPS, 4, heights)
    heights.append("// clang-format on")
    (game / "Roofs.inc").write_text(
        "\n".join(heights) + "\n", encoding="utf-8", newline="\n"
    )
