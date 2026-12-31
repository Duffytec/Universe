"""Check an exported universe observation against its original colour pixels.

Usage: python check_scan.py PATH_TO_SCAN_DIRECTORY
No image, point-cloud or numerical packages are required.
"""
import argparse
import math
from pathlib import Path
import struct


def check_turn(details, blocks, frame):
    # Validate the capture order independently of the game. Slots are
    # reused in-place, so the most recent one need not be the last block.
    sectors = 5 if "nadir_cone_deg" in details else 4
    n = len(blocks)
    if int(details["rotation_quadrants"][0]) != 4 or n < sectors:
        raise ValueError("Incomplete scan turn")
    newest = int(details["current"][0])
    times = [float(blocks[(newest + 1 + i) % n][2]) for i in range(n)]
    if any(not math.isfinite(t) for t in times) or times != sorted(times):
        raise ValueError("Out-of-order rotating head samples")
    span = times[-1] - times[0]
    hz = (n - 1)/(span * sectors) if span > .00001 else 0.
    if not math.isclose(float(details["rotation_hz"][0]), hz, abs_tol=.002):
        raise ValueError("Rate and timestamps disagree")
    right, up, front = frame
    left, down, back = [tuple(-v for v in a) for a in frame]
    expected = [(right, up, front), (back, up, right),
                (left, up, back), (front, up, left), (right, front, down)]
    for slot, row in enumerate(blocks):
        angles = expected[slot % sectors]
        for pivot, axis in zip((11, 14, 17), angles):
            actual = list(map(float, row[pivot:pivot+3]))
            if not math.dist(actual, axis) < .00001:
                raise ValueError(f"Wrong sensor axis in rotating sector {slot}")
    print(f"{sectors} exposures per turn, {hz:.2f} Hz, pose and time order verified")


def check_trail(lines, details, points, frame):
    # A moving scan may include walls now behind the instrument. Reproject
    # each block in its own calibrated station, never in the last view.
    blocks = [row.split()[1:] for row in lines if row.startswith("station ")]
    n = int(details["strip"][0])
    if len(blocks) != n or not 1 <= n <= 12 or not 0 <= int(details["current"][0]) < n:
        raise ValueError("Bad station table")
    if "rotation_quadrants" in details:
        check_turn(details, blocks, frame)
    origin = tuple(map(float, details["origin_m"]))
    worst = offset = checked = 0
    for station, row in enumerate(blocks):
        number, size = map(int, row[:2])
        w, h = map(int, row[4:6])
        sx, sy = map(float, row[6:8])
        if number != station or size < 0 or w < 1 or h < 1 or not sx > 0 or not sy > 0:
            raise ValueError("Invalid scan station")
        centre = list(map(float, row[8:11]))
        axes = [list(map(float, row[i:i + 3])) for i in (11, 14, 17)]
        def dot(a, b):
            return a[0]*b[0] + a[1]*b[1] + a[2]*b[2]
        rot = [[dot(a, b) for b in frame] for a in axes]
        trans = [dot(a, [x-y for x, y in zip(origin, centre)]) for a in axes]
        end = offset + size * 15
        for x, y, z, *_ in struct.iter_unpack("<fffBBB", memoryview(points)[offset:end]):
            p = x, y, -z
            a, b, depth = (dot(t, p)+d for t, d in zip(rot, trans))
            if not 0 < depth <= 248.001 or not .294 < math.hypot(a, b, depth) < 248.14:
                raise ValueError("Invalid station range")
            u = (1+a/(depth*sx))*w*.5-.5
            v = (1+b/(depth*sy))*h*.5-.5
            error = max(abs(u-round(u)), abs(v-round(v)))
            worst = max(worst, error)
            # Coordinates in the joined cloud are float32 metres. At very
            # close range the rounding of the base offset becomes visible.
            if not (0 <= round(u) < w and 0 <= round(v) < h and
                    error < .002 + .00002*max(w/sx, h/sy)/depth):
                raise ValueError(f"Bad strip reprojection at station {station}: {u}, {v}")
            checked += 1
        offset = end
    if offset != len(points):
        raise ValueError("Unexpected station block size")
    print(f"{checked:,} points, {n} stations, max reprojection error {worst:.7f} px")
    return checked


def check(folder):
    lines = (folder / "calibration.txt").read_text(encoding="ascii").splitlines()
    details = {fields[0]: fields[1:] for row in lines if (fields := row.split()) and fields[0] != "#"}
    fx, fy, cx, cy = map(float, details["intrinsics"])
    width, height = map(int, details["image_px"])
    with (folder / "cloud.ply").open("rb") as stream:
        if stream.readline() != b"ply\n" or stream.readline() != b"format binary_little_endian 1.0\n":
            raise ValueError("Expected a binary little-endian PLY")
        n = None
        for line in stream:
            if line.startswith(b"element vertex "):
                n = int(line.split()[-1])
            if line == b"end_header\n":
                break
        points = stream.read()
    if n != int(details["returns"][0]) or len(points) != n * 15:
        raise ValueError("Return count or payload length mismatch")
    image = None
    if details["colour_frame"] == ["camera.bmp"]:
        image = (folder / "camera.bmp").read_bytes()
        if image[:2] != b"BM" or struct.unpack_from("<iiHH", image, 18) != (width, height, 1, 24):
            raise ValueError("Colour frame dimensions or format mismatch")
    frame = [list(map(float, details[name])) for name in ("right", "up", "forward")]
    for i, a in enumerate(frame):
        for j, b in enumerate(frame):
            if abs(sum(x * y for x, y in zip(a, b)) - (i == j)) > 1e-6:
                raise ValueError("Camera axes are not orthonormal")
    if "strip" in details:
        return check_trail(lines, details, points, frame)
    stride = (3 * width + 3) & ~3
    error = colour = 0
    views = int(details.get("views", [1])[0])
    if views not in (1, 4) or (views == 4 and image):
        raise ValueError("Unexpected camera layout")
    sides = [0] * views
    for x, y, z, r, g, b in struct.iter_unpack("<fffBBB", points):
        if views == 4:
            # Transform from the common frame into the matching lens.
            # PLY uses the graphics convention with the front along -Z.
            if abs(x) > abs(z):
                if x > 0:
                    x, z = z, -x
                    sides[1] += 1
                else:
                    x, z = -z, x
                    sides[3] += 1
            elif z > 0:
                x, z = -x, -z
                sides[2] += 1
            else:
                sides[0] += 1
            if abs(math.atan2(y, math.hypot(x, z))) > math.pi / 6 + 2 / height:
                raise ValueError("Beam outside survey elevation")
        if not -248.0 <= z < 0.0 or not 0.294 < math.hypot(x, y, z) < 248.14:
            raise ValueError("Invalid point range")
        u, v = cx - fx * x / z, cy + fy * y / z
        i, j = round(u), round(v)
        error = max(error, abs(u - i), abs(v - j))
        if not (0 <= i < width and 0 <= j < height and error < 0.002):
            raise ValueError("Reprojection outside the source pixel")
        if image:
            at = 54 + (height - 1 - j) * stride + 3 * i
            blue, green, red = image[at:at + 3]
            colour = max(colour, abs(r - red), abs(b - blue), abs(g - green))
            if colour > 5 or abs(g - green) > 3:
                raise ValueError("PLY colour differs from the source pixel beyond RGB565 precision")
    print(f"{n:,} points, {width} x {height}, max reprojection error {error:.7f} px")
    if image:
        print(f"Max RGB channel error {colour} / 255")
    if views == 4:
        print("Front, right, rear and left returns", *sides)
    return n


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    check(parser.parse_args().folder)
