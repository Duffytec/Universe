"""District hardware. Window profiles are shared with tools/elevations.py."""

import numpy as np
from bank import Finish
from tevy import Tevy

# This order also selects the two halves of wall layers 8 and 9.
MODULES = [
    ("WindowCooler", "housing-facade-window", (549, 136, 48)),
    ("WindowCage", "housing-facade-caged-window", (917, 332, 108)),
    ("WindowTerrace", "housing-facade-balcony", (1186, 348, 102)),
    ("WindowPlant", "housing-facade-ac-wall", (1554, 451, 119)),
]


def projecting(part):
    # Keep copings and thin reveals in the masonry. Real depth is
    # important on projecting condenser housings, bars and balconies.
    return part.pos[part.tri, 2].min(axis=1) < -0.129


def surface_colours(model, part):
    pbr = model.materials[part.material]["pbrMetallicRoughness"]
    colour = np.asarray(model.image(pbr["baseColorTexture"]["index"]))[:, :, :3]
    # Sample slightly inside each face to avoid the atlas gutters,
    # then store colour in existing vertex bytes. No new model skins.
    faces = part.tri
    sample = part.uv[faces]
    rgb = np.zeros_like(part.pos, dtype=np.float64)
    weight = np.zeros(len(part.pos))
    for t in (0.094, 0.26, 0.58):
        uv = (sample * (1.0 - t) + sample.mean(axis=1, keepdims=True) * t) % 1.0
        x, y = np.floor(uv.reshape(-1, 2) * colour.shape[1::-1]).astype(int).T
        np.add.at(rgb, faces.ravel(), colour[y, x])
        np.add.at(weight, faces.ravel(), 1.0)
    rgb /= weight[:, None] * 255.0
    return rgb


def fittings(bank, root):
    for label, name, limits in MODULES:
        model = Tevy(root, name, bank.work)
        body = model.parts()[-1]
        assert "body" in body.mat and abs(body.pos[:, 0].min() + 6.0) < 0.001
        part = body.subset(projecting(body))
        rgb = surface_colours(model, part)
        # Horizontal origin at the centre. Y=0 follows the floor.
        piece = part.transform(np.eye(3), (3.0, 0.0, 0.0))
        paint = Finish(np.minimum(rgb * 1.08, 1.0), 0.571, 0.184, effect=18)
        bank.add(label, [piece], lambda part, finish=paint: finish, limits, 16)

    # Pole and transformers only. Replace the short cable stubs and
    # unconnected house drops with continuous spans on the street grid.
    pole = Tevy(root, "concrete-utility-pole", bank.work)
    parts = pole.parts()
    assert len(parts) == 4
    mast = parts[2]
    assert len(mast.tri) == 7578 and abs(mast.pos[:, 1].max() - 12.05) < 0.002
    paint = Finish(surface_colours(pole, mast), 0.62, 0.12, effect=18)
    bank.add("GridMast", [mast], lambda _: paint, (2254, 702, 201), 12)

    # A shared courtyard pack, with rubber tiles on the play equipment.
    # The clear backboard is replaced with a faded opaque poly panel so
    # all three levels use the same depth-writing pass as street furniture.
    for label, name, count, limits in [
        ("GardenSlide", "apartment-playground", 7, (2850, 815, 207)),
        ("GardenHoop", "basketball-hoop", 4, (1625, 502, 123)),
    ]:
        model = Tevy(root, name, bank.work)
        parts = model.parts()
        assert len(parts) == count
        colours = []
        for part in parts:
            if part.mat == "basketball_hoop_glass":
                rgb = (0.61, 0.66, 0.64)
            elif part.mat == "basketball_hoop_net":
                rgb = (0.85, 0.83, 0.79)
            else:
                rgb = surface_colours(model, part)
            colours.append(Finish(rgb, 0.683, 0.06, effect=18))
        paints = {id(part): colour for part, colour in zip(parts, colours)}
        bank.add(label, parts, lambda p: paints[id(p)], limits, 12)
