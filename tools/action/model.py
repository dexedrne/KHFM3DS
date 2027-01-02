"""Read skeletal BAR packets and PS2 texture pages for the local field costume."""

import math
import struct

import numpy as np

R = struct.unpack_from


def world(srt, parents):
    matrices = []
    for (scale, rotation, translation), parent in zip(srt, parents):
        x, y, z = rotation[:3]
        a, b, c = map(math.cos, (x, y, z))
        d, e, f = map(math.sin, (x, y, z))
        m = np.eye(4)
        m[:3, :3] = (
            np.array(
                [
                    [c * b, c * e * d - f * a, c * e * a + f * d],
                    [f * b, f * e * d + c * a, f * e * a - c * d],
                    [-e, b * d, b * a],
                ]
            )
            * scale[:3]
        )
        m[:3, 3] = translation[:3]
        matrices.append(m if parent < 0 else matrices[parent] @ m)
    return np.array(matrices)


class Packet:
    def __init__(self, data, offset, end, palette):
        mem = np.zeros((1024, 4), dtype="<i4")
        p = offset
        mask = 0
        column = (0,) * 4
        while p < end:
            imm, n, cmd = R("<HBB", data, p)
            p += 4
            if cmd == 0:
                continue
            if cmd == 1:
                assert imm == 0x101
                continue
            if cmd == 0x20:
                (mask,) = R("<I", data, p)
                p += 4
                continue
            if cmd == 0x31:
                column = R("<4i", data, p)
                p += 16
                continue
            assert cmd in (0x65, 0x72, 0x6C, 0x78)
            dst = imm & 1023
            lanes = ((cmd >> 2) & 3) + 1
            size = 4 >> (cmd & 3)
            dtype = ("<u" if imm & 0x4000 else "<i") + str(size)
            values = np.frombuffer(data, dtype, n * lanes, p).reshape(n, lanes)
            assert dst + n <= 1024 and n
            if cmd == 0x72:
                assert mask in (0xCFCFCFCF, 0x3F3F3F3F)
            for k in range(4):
                mode = (mask >> (2 * k)) & 3 if cmd & 16 else 0
                if mode == 0:
                    mem[dst : dst + n, k] = values[:, k % lanes]
                elif mode == 2:
                    assert len(set(column)) == 1
                    mem[dst : dst + n, k] = column[0]
                else:
                    assert mode == 3
            p += (n * lanes * size + 3) & ~3
        assert p == end
        h = mem.ravel()[:16]
        verts, coord, _, nm = h[12:16]
        groups = h[10]
        assert 0 <= coord <= 1024 - verts and 0 <= h[4] <= 1024
        assert nm == len(palette) and h[7] + 4 * nm <= 1024
        self.nodes = mem[h[5] : h[5] + h[4]].copy()
        self.local = mem[coord : coord + verts].view("<f4").astype(float)
        counts = mem[h[6] :].ravel()[:nm]
        assert 0 <= verts <= 1024 and np.all(counts >= 0) and counts.sum() == verts
        self.joints = np.repeat(palette, counts)
        assert len(self.joints) == verts
        self.mix = []
        if groups:
            counts = mem[h[11] :].ravel()[:groups]
            assert 0 < groups <= 8 and np.all(counts >= 0) and counts.sum() <= 1024
            cursor = h[14] * 4
            for n, count in enumerate(counts, 1):
                for _ in range(count):
                    self.mix.append(mem.ravel()[cursor : cursor + n].copy())
                    cursor += n
                cursor = (cursor + 3) & ~3
            for indices in self.mix:
                assert min(indices) >= 0 and max(indices) < verts
                if len(indices) == 1:
                    self.local[indices, 3] = 1
                assert abs(self.local[indices, 3].sum() - 1) < 0.001
        else:
            self.local[:, 3] = 1
        assert np.isfinite(self.local).all()
        assert np.all((self.nodes[:, 2] >= 0) & (self.nodes[:, 2] < (len(self.mix) or verts)))
        assert set(self.nodes[:, 3]) <= {0, 16, 32, 48}

    def points(self, matrices):
        pts = np.einsum("nij,nj->ni", matrices[self.joints], self.local)[:, :3]
        if self.mix:
            pts = np.array([pts[idx].sum(axis=0) for idx in self.mix])
        return pts[self.nodes[:, 2]]


class Model:
    def __init__(self, data, blade=False, coat=False):
        h = 0x90
        assert R("<I", data, h)[0] == 3
        self.count, self.textures, self.bo, self.aux, ng = R("<HHIII", data, h + 16)
        self.bones = data[h + self.bo : h + self.bo + 64 * self.count]
        records = list(struct.iter_unpack("<4hii12f", self.bones))
        self.parents = [r[2] for r in records]
        assert all(r[0] == i and -1 <= r[2] < i for i, r in enumerate(records))
        self.srt = np.array([r[6:] for r in records]).reshape(-1, 3, 4)
        self.rest = world(self.srt, self.parents)
        self.groups = []
        assert (self.count, ng) == ((12, 2) if blade else (229, 3)) and len(records) == self.count
        section = h
        sizes = (12,31,27,17) if blade else (912,313) if coat else (121,)
        for i in range(ng):
            _, mat, _, _, dma, pal, num, _ = R("<8I", data, section + 32 + 32 * i)
            if mat != (0 if blade or coat else 1):
                continue
            assert num in sizes and section + dma + 16 * num <= len(data)
            cursor = section + pal + 4
            limit = cursor + 4 * R("<I", data, cursor - 4)[0]
            tag = section + dma
            packets = []
            while tag < section + dma + 16 * num:
                word, addr = R("<II", data, tag)
                qwc = word & 65535
                assert qwc and section + addr + 16 * qwc <= len(data) and addr >= 0
                tag += 16
                ids = []
                while R("<H", data, tag)[0]:
                    assert tag < section + dma + 16 * num
                    (j,) = R("<I", data, tag + 4)
                    assert j == R("<i", data, cursor)[0] and j < self.count
                    ids.append(j)
                    tag += 16
                    cursor += 4
                tag += 16
                if cursor < limit:
                    assert R("<i", data, cursor)[0] == -1
                    cursor += 4
                packet = Packet(data, section + addr, section + addr + 16 * qwc, ids)
                packets.append(packet)
            assert cursor == limit and tag == section + dma + 16 * num
            self.groups.append((mat, packets))
        assert len(self.groups) == (2 if blade or coat else 1)

    def mesh(self, matrices):
        points, uv, faces, mats = [], [], [], []
        for mat, packets in self.groups:
            for packet in packets:
                start = len(points)
                points.extend(packet.points(matrices))
                uv.extend(packet.nodes[:, :2] / 4096)
                for i, flag in enumerate(packet.nodes[:, 3]):
                    # Blade packets can start mid-strip. Only emit complete triangles.
                    if flag == 16 or (mat == 0 and i < 2):
                        continue
                    assert i >= 2
                    idx = start + i
                    faces.append((idx - 2, idx - 1, idx) if flag != 48 else (idx - 1, idx - 2, idx))
                    mats.append(mat)
        return tuple(map(np.array, (points, uv, faces, mats)))


def texels(page, height=256):
    """Sample a 256-wide PSMT8 image in 32-bit upload order."""
    x = np.arange(1, 256, 2)[None, :]
    assert height in (128, 256) and len(page) == 256 * height
    y = x.T if height == 256 else np.arange(128)[:, None]
    block = (y & ~15) * 256 + (x & ~15) * 2
    bank = (((y + 2) >> 2) & 1) * 4
    row = (((y & ~3) >> 1) + (y & 1)) & 7
    column = ((x + bank) & 7) * 4
    lane = ((y >> 1) & 1) + ((x >> 2) & 2)
    return np.frombuffer(page, "u1")[block + row * 512 + column + lane]
