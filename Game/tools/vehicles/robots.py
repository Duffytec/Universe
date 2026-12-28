"""Offline articulated Unitree G1 and the Stanford TidyBot base only."""

from pathlib import Path
from xml.etree import ElementTree as ET
import numpy as np
from scipy.spatial.transform import Rotation
from bank import Finish
from readers import Part, extent, norm

# Unitree/ROS: X forward, Y left, Z up. Game: -Z forward, X right, Y up.
GAME = np.array([[0.0, -1.0, 0.0], [0.0, 0.0, 1.0], [-1.0, 0.0, 0.0]])


def stl(file, body, material):
    data = file.read_bytes()
    n = int.from_bytes(data[80:84], "little")
    assert n > 0 and len(data) == 84 + 50 * n
    dt = np.dtype([("normal", "<f4", 3), ("vertex", "<f4", (3, 3)), ("extra", "<u2")])
    p = np.frombuffer(data, dt, count=n, offset=84)["vertex"].astype("f8")
    a, b, c = p.transpose(1, 0, 2)
    vectors = np.cross(b - a, c - a)
    keep = np.linalg.norm(vectors, axis=1) > 1.0e-13
    # Weld along curved surfaces only. Hard creases keep separate normals.
    p = p[keep]
    normals = norm(vectors[keep])
    bucket = np.rint(normals * 2.0).repeat(3, 0)
    keys = np.hstack((p.reshape(-1, 3).round(7), bucket))
    _, first, index = np.unique(keys, axis=0, return_index=True, return_inverse=True)
    pts = p.reshape(-1, 3)[first]
    nrm = np.zeros_like(pts)
    for j in range(3):
        a = norm(p[:, (j + 1) % 3] - p[:, j])
        b = norm(p[:, (j + 2) % 3] - p[:, j])
        angle = np.arccos(np.clip(np.sum(a * b, axis=1), -1.0, 1.0))
        np.add.at(nrm, index.ravel()[j::3], normals * angle[:, None])
    return Part(
        body,
        file.stem,
        material,
        pts,
        norm(nrm),
        np.zeros((len(pts), 2)),
        index.reshape(-1, 3),
    )


def vec(node, key, default="0 0 0"):
    return np.fromstring(node.get(key, default), sep=" ")


def load(root, folder, filename):
    path = root / "menagerie" / folder
    tree = ET.parse(path / filename)
    files = {
        m.get("name", Path(m.get("file")).stem): path / "assets" / m.get("file")
        for m in tree.findall("./asset/mesh")
    }
    parts = []
    joints = {}
    defaults = tree.find("./keyframe/key")
    qpos = iter(vec(defaults, "qpos")[7:]) if defaults is not None else None

    def pose(node, W, o):
        rotation = vec(node, "quat", "1 0 0 0")[[1, 2, 3, 0]]
        return W @ Rotation.from_quat(rotation).as_matrix(), o + W @ vec(node, "pos")

    def visit(node, W, o):
        name = node.get("name")
        W, o = pose(node, W, o)
        joints[name] = o
        if qpos is not None:
            for joint in node.findall("joint"):
                assert not joint.get("pos")
                W = (
                    W
                    @ Rotation.from_rotvec(vec(joint, "axis") * next(qpos)).as_matrix()
                )
        for geom in node.findall("geom"):
            if geom.get("class") != "visual" or geom.get("mesh") == "logo_link":
                continue
            mat = geom.get("material", "metal")
            piece = stl(files[geom.get("mesh")], name, mat)
            parts.append(piece.transform(*pose(geom, W, o)))
        for child in node.findall("body"):
            visit(child, W, o)

    visit(tree.find("./worldbody/body"), GAME, np.zeros(3))
    return parts, joints


def robots(bank, root, output):
    parts, joints = load(root, "unitree_g1", "g1.xml")

    def paint(p):
        if p.mat == "head_link":
            return Finish((0.078, 0.117, 0.142), 0.18, 0.518)
        if p.mat.endswith("_rubber_hand"):
            return Finish((0.097, 0.106, 0.107), 0.692, 0.047)
        if p.material == "black":
            return Finish((0.114, 0.127, 0.137), 0.443, 0.24)
        return Finish((0.835, 0.841, 0.854), 0.388, 0.438)

    def add(label, items, pivot, limits):
        bank.add(
            label, [p.transform(np.eye(3), -pivot) for p in items], paint, limits, 8
        )

    core = [p for p in parts if not p.node.startswith(("left_", "right_"))]
    low = extent(parts)[0][1]
    add("G1Body", core, np.zeros(3), (5920, 1650, 479))
    header = [
        "// Measured bind poses, in metres, generated from the G1 MJCF stand keyframe.",
        "// clang-format off",
    ]
    for side in ("left", "right"):

        def point(group):
            return joints[side + "_" + group + "_link"]

        origin = [
            point(k)
            for k in ("hip_pitch", "knee", "ankle_pitch", "shoulder_pitch", "elbow")
        ]
        chain = [
            ("Thigh", ("hip_",), (1430, 428, 118)),
            ("Shin", ("knee",), (1240, 316, 88)),
            ("Foot", ("ankle_",), (888, 248, 69)),
            ("Arm", ("shoulder_",), (1380, 332, 114)),
            ("Hand", ("elbow_", "wrist_"), (1980, 357, 106)),
        ]
        sideparts = [q for q in parts if q.node.startswith(side + "_")]
        count = 0
        for pivot, (group, prefix, limits) in zip(origin, chain):
            use = [p for p in sideparts if p.node[len(side) + 1 :].startswith(prefix)]
            count += len(use)
            add("G1" + side.title() + group, use, pivot, limits)
        assert count == len(sideparts)
        row = ["{" + ", ".join(f"{v:.10g}" for v in pivot) + "}" for pivot in origin]
        header.append("{" + ", ".join(row) + f", {low:.10g}" + "},")
    header.append("// clang-format on")
    (output / "RobotJoints.inc").write_text(
        "\n".join(header) + "\n", encoding="utf-8", newline="\n"
    )
    add("G1Distant", parts, np.array([0.0, low, 0.0]), (1367, 621, 249))
    base, _ = load(root, "stanford_tidybot", "base.xml")
    colors = {
        "black": (0.115, 0.122, 0.119),
        "dark_gray": (0.354, 0.379, 0.386),
        "gray": (0.728, 0.741, 0.726),
    }
    bank.add(
        "TidyBase",
        base,
        lambda p: Finish(colors[p.material], 0.428, 0.249),
        (3660, 721, 112),
        12,
    )
