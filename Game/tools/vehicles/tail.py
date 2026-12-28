"""Road trim on the Concept. Project the lamps onto the actual panel once at bake time."""

import numpy as np
from embreex.rtcore_scene import EmbreeScene
from embreex.mesh_construction import TriangleMesh
from bank import Finish
from readers import Part, norm

coating = {
    "housing": Finish((0.061, 0.071, 0.087), 0.24, 0.43),
    "plate": Finish((0.915, 0.946, 0.932), 0.43, 0.15),
    "letters": Finish((0.043, 0.063, 0.094), 0.345),
    "badge": Finish((0.125, 0.362, 0.58), 0.388, 0.16),
    "lamp": Finish((0.91, 0.054, 0.021), 0.141, 0.24, effect=4),
    "lens": Finish((0.389, 0.014, 0.018), 0.127, 0.224),
    "reverse": Finish((0.49, 0.562, 0.593), 0.149, 0.412, effect=7),
    "chrome": Finish((0.699, 0.776, 0.824), 0.233, 0.92),
    "reflector": Finish((0.688, 0.031, 0.017), 0.174, 0.24),
}


def equipment(parts):
    # The input is already in metres in the chassis reference frame.
    scene = EmbreeScene()
    mesh = [
        TriangleMesh(scene, p.pos.astype("f4"), p.tri.astype("i4"))
        for p in parts
        if p.mat.startswith("Paint 1")
    ]
    assert mesh
    items = []

    def quads(key, points):
        pos = np.array(points)
        n = norm(np.cross(pos[1] - pos[0], pos[3] - pos[0]))
        items.append(
            Part(
                "StreetEquipment",
                key,
                -1,
                pos,
                np.tile(n, (4, 1)),
                np.zeros((4, 2)),
                np.array([[0, 1, 2], [0, 2, 3]]),
            )
        )

    def box(key, x, y, z, w, h, d):
        mid = np.array([x, y, z])
        ax = np.diag((w, h, d)) * 0.5
        for j in range(3):
            for side in (-1, 1):
                if side == -1 and j == 2:
                    continue
                a, b = side * ax[(j + 1) % 3], ax[(j + 2) % 3]
                c = mid + side * ax[j]
                quads(key, [c - a - b, c + a - b, c + a + b, c - a + b])

    def strip(key, x0, x1, mid, w, lift, steps=14):
        st = np.linspace(x0, x1, steps + 1)
        y = mid + 0.061 * st**2 + 0.114 * st**6
        rays = np.stack(
            (
                np.repeat(st, 2),
                np.column_stack((y - w * 0.5, y + w * 0.5)).reshape(-1),
                np.full(len(st) * 2, 3.0),
            ),
            axis=1,
        ).astype("f4")
        hit = scene.run(
            rays, np.full_like(rays, [0.0, 0.0, -1.0]), query="INTERSECT", output=1
        )
        assert (hit["primID"] >= 0).all()
        rays[:, 2] += lift - hit["tfar"]
        for k in range(steps):
            a, b, c, d = rays[k * 2 : k * 2 + 4]
            quads(key, [a, c, d, b])
            if key == "housing":
                drop = np.array([0.0, 0.0, lift + 0.016])
                quads(key, [a - drop, c - drop, c, a])
                quads(key, [b, d, d - drop, b - drop])
                if k == 0:
                    quads(key, [a, b, b - drop, a - drop])
                if k == steps - 1:
                    quads(key, [c - drop, d - drop, d, c])

    strip("housing", -0.847, 0.847, 0.641, 0.096, 0.011, 36)
    strip("lens", -0.826, 0.826, 0.655, 0.048, 0.016, 36)
    strip("lamp", -0.822, 0.822, 0.666, 0.016, 0.021, 36)
    for sign in [-1, 1]:

        def band(key, start, end, h, w, d, n):
            strip(key, *sorted((sign * start, sign * end)), h, w, d, n)

        band("lamp", 0.453, 0.81, 0.643, 0.019, 0.022, 10)
        band("reverse", 0.293, 0.419, 0.619, 0.012, 0.017, 4)
        band("reflector", 0.663, 0.812, 0.336, 0.026, 0.011, 8)
        for k in range(3):
            box(
                "housing",
                sign * (0.278 + 0.121 * k),
                0.225,
                1.918 - 0.019 * k,
                0.026,
                0.148,
                0.162,
            )
    # Embossed registration and a small blue fleet mark. No atlas or external font.
    box("housing", 0.0, 0.467, 2.015, 0.469, 0.143, 0.046)
    box("plate", 0.0, 0.467, 2.039, 0.438, 0.116, 0.005)
    box("badge", -0.194, 0.467, 2.043, 0.048, 0.116, 0.006)
    # FT · 12048, seven segment numerals with a centred stem on the T.
    chars = ["afeg", "ai", "bc", "abdeg", "abcdef", "bcfg", "abcdefg"]
    segments = {
        "a": (0, 0.035, 0.036, 0.009),
        "d": (0, -0.035, 0.036, 0.009),
        "g": (0.0, 0.0, 0.036, 0.009),
        "b": (0.016, 0.018, 0.009, 0.035),
        "c": (0.016, -0.018, 0.009, 0.035),
        "e": (-0.016, -0.018, 0.009, 0.035),
        "f": (-0.016, 0.018, 0.009, 0.035),
        "i": (0.0, 0.0, 0.01, 0.069),
    }
    for i, strokes in enumerate(chars):
        left = -0.132 + i * 0.049 + (0.016 if i >= 2 else 0.0)
        for code in strokes:
            x, y, w, h = segments[code]
            x += left
            y += 0.467
            quads(
                "letters",
                [
                    [x + a * w * 0.5, y + b * h * 0.5, 2.044]
                    for a, b in [(-1, -1), (1, -1), (1, 1), (-1, 1)]
                ],
            )
    box("letters", -0.05, 0.467, 2.043, 0.012, 0.012, 0.005)
    for sign in [-1, 1]:
        box("chrome", sign * 0.116, 0.533, 2.039, 0.007, 0.007, 0.007)
    return items
