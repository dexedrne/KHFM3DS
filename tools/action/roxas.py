"""Convert the supported field costume locally. No disc data is needed."""

import argparse
import struct
from pathlib import Path

import numpy as np

from model import Model, head_texels


def convert(raw):
    if not __debug__:
        raise ValueError("run without -O for packet validation")
    if len(raw) != 529142 or raw[:8] != b"BAR\1\4\0\0\0":
        raise ValueError("expected the supported FAE_ROXAS.mdlx")
    entries = [struct.unpack_from("<HH4sII", raw, 16 + i * 16) for i in range(2)]
    if entries != [(4, 0, b"srko", 80, 226544), (7, 0, b"tim_", 226624, 276156)]:
        raise ValueError("unsupported model directory")
    model = Model(raw[80:226624])
    points, uv, faces, materials = model.mesh(model.rest)
    triangles = faces[materials == 1]
    if triangles.shape != (1162, 3):
        raise ValueError("unexpected head topology")
    # Field joint 150 uses X up and Y forward. Align the eyes and chin to the neck.
    x, y, z = points[triangles].transpose(2, 0, 1)
    pos = np.stack(((y - 145) * 0.83 + 6, z * 0.96 + 3.5, x * 0.92), axis=2)
    normals = np.cross(pos[:, 1] - pos[:, 0], pos[:, 2] - pos[:, 0])
    normals /= np.linalg.norm(normals, axis=1, keepdims=True)
    vertices = np.concatenate(
        (np.broadcast_to(normals[:, None], pos.shape) * 16384, pos * 512, uv[triangles] * 8192), axis=2
    )
    if not np.isfinite(vertices).all() or np.max(np.abs(vertices)) > 32767:
        raise ValueError("out of range vertex")

    # Second 256x256 PSMT8 page, CSM1 palette four blocks past the base.
    tex = raw[226624:502780]
    if struct.unpack_from("<I", tex, 336 + 116)[0] != 0x10480:
        raise ValueError("unexpected texture transfer")
    indices = head_texels(tex[0x10480:0x20480])
    i = np.arange(256)
    palette = np.frombuffer(tex, "u1", 8192, 140416).reshape(-1, 4)
    clut = palette[(i & 7) + (i & 8) * 8 + (i & 16) // 2 + (i & ~31) * 4 + 16]
    order = np.where((i & 24) == 8, i + 8, np.where((i & 24) == 16, i - 8, i))
    return b"RXH1" + indices.tobytes() + clut[order].tobytes() + np.rint(vertices).astype("<i2").tobytes()


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("model", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    try:
        with args.model.open("rb") as src:
            payload = convert(src.read(529143))
        with args.output.open("xb") as dst:
            dst.write(payload)
    except (OSError, ValueError, AssertionError, IndexError, struct.error) as exc:
        parser.error(str(exc) or "invalid packet")
