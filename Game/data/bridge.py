"""universe local CAD bridge. Invoked in an isolated subprocess, never via eval."""
import math
import struct
import sys
from pathlib import Path

MAX_FACES = 2000000
# Use the modeller's bundled numeric arrays when present. There is no
# runtime installer, and a minimal FreeCAD Python still works.
try:
    import numpy as np
except ImportError:
    np = None


def write_triangles(stream, vertices, triangles, inverted=False):
    if not np.isfinite(vertices).all():
        raise ValueError('non-finite position')
    for offset in range(0, len(triangles), 32768):
        ids = triangles[offset:offset + 32768]
        if inverted:
            ids = ids[:, ::-1]
        block = np.ascontiguousarray(vertices[ids], dtype='<f4')
        stream.write(memoryview(block).cast('B'))

src, dest = map(Path, sys.argv[-2:])
record = struct.Struct('<9f')


def put(points, stream):
    for p in points:
        if not all(math.isfinite(a) for a in p):
            raise ValueError('non-finite position')
    stream.write(record.pack(*(a for p in points for a in p)))


def blender(stream):
    import bpy
    # Import raw mesh data without opening the document as an active file.
    # No scene playback, driver evaluation, scripts, add-ons or linked assets.
    with bpy.data.libraries.load(str(src), link=False) as (origin, loaded):
        if len(origin.objects) > 4096:
            raise ValueError('too many objects')
        loaded.objects = origin.objects
    count = 0
    last = None
    for obj in loaded.objects:
        if obj is None or obj.type != 'MESH' or obj.hide_render:
            continue
        if obj.library is not None or obj.data.library is not None:
            raise ValueError('external link')
        if obj.modifiers:
            raise ValueError('apply modifiers first')
        mesh = obj.data
        if len(mesh.polygons) > MAX_FACES or len(mesh.vertices) > 1500000:
            raise ValueError('mesh too large')
        transform = obj.matrix_basis.copy()
        p = obj
        while p.parent:
            transform = p.parent.matrix_basis @ p.matrix_parent_inverse @ transform
            p = p.parent
        flipped = transform.to_3x3().determinant() < 0
        if mesh != last:
            mesh.calc_loop_triangles()
        count += len(mesh.loop_triangles)
        if count > MAX_FACES:
            raise ValueError('face limit')
        if np is not None:
            if mesh != last:
                # Keep at most one shared mesh. Replicas only redo the affine transform.
                points = np.empty((len(mesh.vertices), 3), dtype=np.float32)
                mesh.vertices.foreach_get('co', points.ravel())
                tris = np.empty((len(mesh.loop_triangles), 3), dtype=np.int32)
                mesh.loop_triangles.foreach_get('vertices', tris.ravel())
                last = mesh
            if len(tris):
                t = np.asarray(transform, dtype=np.float32)[[0, 2, 1]]
                t[2] *= -1
                # No multi-threaded BLAS on the interactive game's cores.
                pos = np.einsum('ik,jk->ij', points, t[:, :3], optimize=False)
                pos += t[:, 3]
                write_triangles(stream, pos, tris, flipped)
            continue
        for face in mesh.loop_triangles:
            xyz = []
            for index in face.vertices:
                x, y, z = transform @ mesh.vertices[index].co
                xyz.append((x, z, -y))
            put(xyz[::-1] if flipped else xyz, stream)
    return count, 0.


def step(stream):
    import FreeCAD  # initializes the OpenCascade types
    import Part
    shape = Part.read(str(src))
    if shape.isNull() or not shape.isValid():
        raise ValueError('a valid solid is required')
    count = 0
    volume = 0.
    for solid in shape.Solids:
        volume += abs(solid.Volume) / 1.e6  # mm^3 to L, measured before display tessellation
        tol = max(.035, min(1., solid.BoundBox.DiagonalLength * .0006))
        vertices, faces = solid.tessellate(tol)
        count += len(faces)
        if count > MAX_FACES:
            raise ValueError('face limit')
        if np is not None:
            if faces:
                xyz = np.fromiter((c * .001 for v in vertices for c in (v.x, v.z, -v.y)),
                                  dtype=np.float32, count=3 * len(vertices)).reshape((-1, 3))
                write_triangles(stream, xyz, np.asarray(faces, dtype=np.int32))
            continue
        for face in faces:
            xyz = []
            for index in face:
                x, y, z = vertices[index]
                xyz.append((x * .001, z * .001, -y * .001))
            put(xyz, stream)
    return count, volume


with dest.open('xb') as stream:
    stream.write(bytes(16))
    count, volume = (blender if src.suffix.lower() == '.blend' else step)(stream)
    if count < 4:
        raise ValueError('empty solid')
    stream.seek(0)
    stream.write(struct.pack('<4sId', b'FTB1', count, volume))
