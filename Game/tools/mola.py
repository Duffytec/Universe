"""Pack MGS MOLA MEGDR into random-access blocks shared by OpenGL and the lander.
Source: NASA PDS Geosciences Node, MEG016, product MEGT90N000EB.
    python Game/tools/mola.py /path/to/directory/containing/megt90n000eb.img
"""
from pathlib import Path
import hashlib
import sys
import numpy as np


def bake(root):
    data = (root / 'megt90n000eb.img').read_bytes()
    if hashlib.sha256(data).hexdigest() != 'd18d9b9ab8c5516d02e157dd2cde0f1d0d160c21940e953ba22391269a545e7b':
        raise ValueError('Expected unmodified 16 pixels/degree MOLA elevation file')
    grid = np.frombuffer(data, '>i2').reshape(2880, 5760)
    # From east longitude [0,360) to [-180,180). Preserve pixel centres.
    field = np.roll(grid, 2880, axis=1)
    blocks = field.reshape(360, 8, 720, 8).swapaxes(1, 2).reshape(-1, 64).astype('i4')
    assert (blocks.min(), blocks.max()) == (-8177, 21171)
    # 31 bits for a low-gradient plane. Fit with integer moments for
    # reproducibility. The coordinates of the samples are -7,-5,...,7.
    y, x = (2 * np.indices((8, 8)) - 7).reshape(2, 64)
    mean = np.rint(blocks.sum(1) / 64).astype('i4')

    def slope(axis):
        return np.rint((blocks @ axis) / 384).clip(-128, 127).astype('i4')

    u, v = slope(x), slope(y)
    predicted7 = 7 * mean[:, None] + 2 * (u[:, None] * x + v[:, None] * y)
    plain = np.max(abs(7 * blocks - predicted7), axis=1) <= 128 * 7
    head = (mean + 8192) | ((u + 128) << 15) | ((v + 128) << 23)
    assert head.min() >= 0 and mean.min() >= -8192 and mean.max() < 24576
    decoded = predicted7 / 7.
    payloads = []
    cursor = len(head)
    span = np.ptp(blocks, axis=1)
    for bits, select in ((4, span <= 128 * 30), (8, span > 128 * 30)):
        sel = (~plain) & select
        src = blocks[sel]
        scale = span[sel, None]
        base = np.min(src, axis=1, keepdims=True)
        levels = (1 << bits) - 1
        codes = np.rint((src - base) * levels / scale).astype('u1')
        decoded[sel] = base + codes * scale / levels
        if bits == 4:
            codes = codes[:, ::2] | (codes[:, 1::2] << 4)
        words = (base & 65535) | (scale << 16)
        payload = np.hstack((words.astype('<i4').view('u1'), codes))
        head[sel] = cursor + np.arange(len(payload)) * (payload.shape[1] // 4) - (1 << 31)
        cursor += payload.size // 4
        payloads.append(payload.tobytes())
        print(bits, 'bits', len(src))
    diff = np.abs(decoded - blocks)
    print('planes', int(plain.sum()), 'mean, RMS, p95, peak error [m]',
          diff.mean(), (diff**2).mean()**0.5, np.percentile(diff, 95), diff.max())
    assert diff.max() <= 128
    blob = head.astype('<i4').tobytes() + b''.join(payloads)
    assert cursor * 4 == len(blob)
    blob += bytes(-len(blob) % (2048 * 4))
    path = Path(__file__).resolve().parents[1] / 'data' / 'mola.bin'
    path.write_bytes(b'UNMOLA01' + blob)
    print('width, rows, bytes, SHA256', 2048, len(blob) // 8192,
          path.stat().st_size, hashlib.sha256(path.read_bytes()).hexdigest())


if __name__ == '__main__':
    bake(Path(sys.argv[1]))
