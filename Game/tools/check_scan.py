"""Check an exported universe observation against its original colour pixels.

Usage: python check_scan.py PATH_TO_SCAN_DIRECTORY
No image, point-cloud or numerical packages are required.
"""
import argparse
import math
from pathlib import Path
import struct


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
