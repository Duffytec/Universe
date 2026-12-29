"""Original elevations for office and housing districts.

A tile is four floors tall. Local coordinates start at the foot of the wall.
The sampler takes a horizontal derivative before wrapping the last column.
Keep exposure, room occupancy and the reflected skyline out of the bake.
"""

import numpy as np


def elevation(kind):
    # Rasterise a single floor at 4x final resolution. Stack four copies so
    # distant mip levels average the same way as the rest of the wall kit.
    size = 2048
    pitch = 4 if kind < 3 else 6
    u = (np.arange(size, dtype=np.float32)[None, :] + 0.5) * (pitch / size)
    y = (np.arange(size // 4, dtype=np.float32)[:, None] + 0.5) * (4.0 / size)
    x = u % 1
    index = np.floor(u)
    out = np.empty((size // 4, size, 4), dtype=np.uint8)
    rgb = out[:, :, :3]
    glass = out[:, :, 3]

    def paint(mask, colour, trans=0):
        mask = np.broadcast_to(mask, glass.shape)
        rgb[mask] = colour
        glass[mask] = trans

    def line(axis, centre, radius):
        return abs(axis - centre) <= radius

    def stripe(low, high, colour):
        paint((y > low) & (y < high), colour)

    def window(lo, hi, w, panes, frame, transom, lit=255):
        # Dark reveals, enamel outer and inner beads, a projecting drip
        # edge, a transom with a darker head, paired central mullions.
        left = (1 - w) * 0.5
        side = np.minimum(x, 1 - x) - left
        d = np.minimum(np.minimum(y - lo, hi - y), side)
        paint(d > -0.018, (37, 41, 40))
        paint(d > -0.009, frame)
        paint(d > 0.006, (27, 31, 34))
        pane = d > 0.017
        paint(pane, (38, 48, 56), lit)
        paint(pane & (y > hi - 0.066), (33, 44, 51), int(lit * 0.84))
        bar = abs((((x - left) / w * panes) + 0.5) % 1 - 0.5) * w / panes
        if transom > 0:
            bar = np.minimum(bar, abs(y - transom))
        paint(pane & (bar < 0.013), (28, 31, 32))
        paint(pane & (bar < 0.008), frame)
        paint((side > -0.021) & line(y, lo - 0.017, 0.006), (145, 146, 137))

    out[:] = (99, 99, 94, 0)
    if kind == 0:
        # Ribbon windows between concrete parapets and metal coping.
        stripe(0.864, 0.958, (67, 68, 65))
        stripe(0.22, 0.285, (84, 84, 81))
        stripe(0.26, 0.27, (123, 123, 119))
        stripe(0.195, 0.222, (49, 51, 50))
        stripe(0.019, 0.032, (60, 56, 54))
        paint(line(x % 0.5, 0.25, 0.0042), (66, 66, 63))
        window(0.294, 0.865, 0.975, 4, (94, 97, 95), 0)
    if kind == 1:
        # Tall paired openings separated by limestone fins.
        out[:] = (59, 55, 51, 0)
        window(0.095, 0.918, 0.81, 2, (71, 69, 65), 0.759)
        flank = np.minimum(x, 1 - x)
        paint(flank < 0.106, (44, 44, 46))
        paint(flank < 0.079, (99, 101, 100))
        paint(flank < 0.05, (121, 118, 112))
        paint((flank < 0.081) & line(y, 0.054, 0.005), (74, 72, 67))
        paint((flank > 0.11) & line(y, 0.024, 0.009), (33, 36, 38))
    if kind == 2:
        # Full height coated units separated by narrow pressure plates.
        out[:] = (28, 42, 52, 0)
        paint((y > 0.169) & (y < 0.931), (30, 43, 53), 255)
        paint((y >= 0.931) | (y < 0.169), (32, 49, 58), 92)
        seal = abs((x * 3 + 0.5) % 1 - 0.5) / 3
        paint((seal < 0.009) | line(y, 0.932, 0.011), (24, 29, 32))
        paint((seal < 0.0035) | line(y, 0.932, 0.005), (64, 73, 78))
        paint(line(y, 0.167, 0.006), (21, 27, 30))
        paint(line(x, 0.021, 0.003), (34, 40, 45))
    if kind == 3:
        # Service stacks and glazed winter gardens alternate with rooms.
        paint(index < 2, (65, 72, 78))
        paint(index == 5, (88, 77, 65))
        stripe(0.938, 0.989, (77, 75, 69))
        stripe(0.903, 0.941, (110, 109, 106))
        paint(line(x, 0.028, 0.005), (62, 64, 63))
        wide = index < 2
        window(np.where(wide, 0.204, 0.305), np.where(wide, 0.887, 0.794),
               np.select([wide, index == 5], [0.885, 0.391], default=0.637),
               np.where(wide, 3, 2), (75, 79, 81), 0.669)
        duct = (index == 5) & line(x, 0.164, 0.091) & (y > 0.292) & (y < 0.693)
        paint(duct, (45, 48, 49))
        paint(duct & ((y * 27) % 1 < 0.43), (92, 93, 89))
    if kind == 4:
        # Recessed walkway. The transparent rail is in front of the
        # simulated room so neither light nor reflections wash it out.
        out[:] = (84, 82, 78, 0)
        stripe(0.704, 0.932, (49, 49, 48))
        stripe(0.893, 0.989, (104, 103, 99))
        stripe(0.873, 0.891, (136, 134, 128))
        window(0.104, 0.843, 0.886, 2, (69, 70, 68), 0.732, 223)
        rail = (y > 0.08) & (y < 0.378)
        paint(rail & (index < 3), (51, 63, 67), 61)
        paint(rail & (index >= 3) & ((x * 15) % 1 < 0.226), (49, 55, 56))
        paint(rail & line(x % 0.5, 0.025, 0.013), (47, 48, 45))
        stripe(0.349, 0.377, (42, 43, 42))
        stripe(0.377, 0.392, (108, 110, 107))
        stripe(0.027, 0.067, (116, 115, 109))
        paint(line(x, 0.018, 0.011), (125, 124, 119))
        paint(line(x, 0.047, 0.008), (50, 53, 51))
        paint((index == 5) & (x > 0.454) & (y > 0.161) & (y < 0.84), (84, 87, 89))
        paint((index == 5) & (x > 0.55) & (x < 0.908) & (y > 0.32) & (y < 0.72), (39, 42, 44))
        paint((index == 5) & (x > 0.55) & (x < 0.908) & (y > 0.32) & (y < 0.72)
              & ((y * 22) % 1 < 0.49), (76, 78, 77))
    return np.tile(out, (4, 1, 1))


def layers():
    return [elevation(i) for i in range(5)]
