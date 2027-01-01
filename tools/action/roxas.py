"""Convert the supported field costume locally. No disc data is needed."""

import argparse
import struct
from pathlib import Path

import numpy as np

from model import Model, texels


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
    vertices = pack(pos, uv[triangles])

    # Second 256x256 PSMT8 page, CSM1 palette four blocks past the base.
    tex = raw[226624:502780]
    if struct.unpack_from("<I", tex, 336 + 116)[0] != 0x10480:
        raise ValueError("unexpected texture transfer")
    indices = texels(tex[0x10480:0x20480])
    return b"RXH1" + indices.tobytes() + palette(tex, 140416, 16) + vertices


def pack(pos, coords):
    normals = np.cross(pos[:, 1] - pos[:, 0], pos[:, 2] - pos[:, 0])
    normals /= np.linalg.norm(normals, axis=1, keepdims=True)
    vertices = np.concatenate(
        (np.broadcast_to(normals[:, None], pos.shape) * 16384, pos * 512, coords * 8192), axis=2
    )
    if not np.isfinite(vertices).all() or np.max(np.abs(vertices)) > 32767:
        raise ValueError("out of range vertex")
    return np.rint(vertices).astype("<i2").tobytes()


def palette(tex, base, offset):
    i = np.arange(256)
    colors = np.frombuffer(tex, "u1", (976 + offset) * 4, base).reshape(-1, 4)
    clut = colors[(i & 7) + (i & 8) * 8 + (i & 16) // 2 + (i & ~31) * 4 + offset]
    order = np.where((i & 24) == 8, i + 8, np.where((i & 24) == 16, i - 8, i))
    return clut[order].tobytes()


def blade(raw):
    size, start, count = {59792: (20496, 20608, 460), 59664: (20368, 20480, 478)}.get(len(raw), (0, 0, 0))
    if not __debug__ or not count or raw[:8] != b"BAR\1\4\0\0\0":
        raise ValueError("expected W_EX010_ROXAS_DARK or W_EX010_ROXAS_LIGHT")
    if struct.unpack_from("<I4sIII4sII", raw, 16) != (4, b"w_ex", 80, size, 7, b"tim_", start, 37188):
        raise ValueError("unsupported weapon directory")
    model = Model(raw[80:80+size], blade=True)
    points, uv, faces, _ = model.mesh(model.rest)
    if faces.shape != (count, 3):
        raise ValueError("unexpected weapon topology")
    # Center the grip on joint 205. Weapon coordinates use quarter resolution
    # in the chain to fit the teeth and the end of the keychain.
    x, y, z = (points[faces] - model.rest[2, :3, 3]).transpose(2, 0, 1)
    pos = np.stack((8 + x * .84, -z * .84, -3 + y * .84), axis=2)
    tex = raw[start:start+37188]
    if struct.unpack_from("<II", tex, 28) != (512, 33280):
        raise ValueError("unsupported weapon texture")
    return (struct.pack("<I", count) + texels(tex[512:33280], 128).tobytes()
            + palette(tex, 33280, 0) + pack(pos / 4, uv[faces]))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("model", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--blade", type=Path, help="optional Roxas LIGHT or DARK field weapon")
    args = parser.parse_args()
    try:
        with args.model.open("rb") as src:
            payload = convert(src.read(529143))
        if args.blade:
            with args.blade.open("rb") as src:
                payload = b"RXH2" + payload[4:] + blade(src.read(59793))
        with args.output.open("xb") as dst:
            dst.write(payload)
    except (OSError, ValueError, AssertionError, IndexError, struct.error) as exc:
        parser.error(str(exc) or "invalid packet")
