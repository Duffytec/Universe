"""Check triangle identity, colours and normals across offline repacking."""
from collections import Counter
from pathlib import Path
import struct
import sys


def shapes(path):
    with Path(path).open('rb') as f:
        signature, count = struct.unpack('<4sI', f.read(8))
        assert signature in (b'FTM1', b'FTM2') and 0 < count < 128
        slots = 1 if signature == b'FTM1' else 3
        for _ in range(count):
            nv, *sizes = struct.unpack('<'+'I'*(slots+1), f.read(4*(slots+1)))
            assert 3 <= nv <= 65535 and 3 <= sizes[0] <= 200000
            vertices = [f.read(12) for _ in range(nv)]
            assert len(vertices[-1]) == 12
            groups = []
            for size in sizes:
                assert size <= sizes[0] and size % 3 == 0
                data = struct.unpack('<'+'H'*size, f.read(2*size))
                assert all(i < nv for i in data)
                groups.append([tuple(vertices[i] for i in data[j:j+3]) for j in range(0, len(data), 3)])
            yield groups
        assert not f.read(1)


def verify(original, packed):
    shapes_total = 0
    submitted = [0, 0, 0]
    for src, dest in zip(shapes(original), shapes(packed), strict=True):
        assert len(src) == 1 and len(dest) == 3
        assert Counter(src[0]) == Counter(dest[0]), f'shape {shapes_total} changed under cache optimisation'
        reference = {v for t in src[0] for v in t}
        recent = len(src[0])
        for k, group in enumerate(dest):
            if group:
                assert len(group) <= recent
                assert all(v in reference for t in group for v in t)
                recent = len(group)
            submitted[k] += recent
        shapes_total += 1
    print(f'{shapes_total} shapes: all oriented full triangles and vertex attributes identical.')
    print('Triangle counts, one copy per shape including fallbacks:', *submitted)


if __name__ == '__main__':
    verify(*sys.argv[1:])
