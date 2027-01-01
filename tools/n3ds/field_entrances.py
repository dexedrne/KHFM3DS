"""Stage lower-LCD geometry and project Final Mix WDT arrival points onto it.

Usage: field_entrances.py GAME.iso BOTTOM_SCREEN_ATLAS SD_STAGING
The atlas supplies areas.json and the KFM1 terrain plates in fieldmaps/.
Run against a fresh staging directory when switching atlas or game revisions.
"""
import argparse
import json
import math
import shutil
import struct
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "shift"))
from extract_kingdom import Image, decompress, kh_hash, parse_idx

WIDTH, HEIGHT = 320, 240
RECORD_SIZE = 64


def world_names(elf):
    table = struct.unpack_from("<I", elf, 28)[0]
    record_size, count = struct.unpack_from("<HH", elf, 42)

    def file_offset(address):
        for i in range(count):
            kind, offset, base, _, length = struct.unpack_from("<5I", elf, table + i * record_size)
            if kind == 1 and base <= address < base + length:
                return offset + address - base
        raise ValueError("World prefix outside the Final Mix executable")

    # D_002BCC28 in roomload.c contains 22 slots, including aliases and a null.
    pointer_table = file_offset(0x002BCC28)
    names = {}
    for world in range(22):
        pointer = struct.unpack_from("<I", elf, pointer_table + 4 * world)[0]
        if pointer:
            offset = file_offset(pointer)
            names.setdefault(elf[offset:offset + 2].decode("ascii"), world)
    return names


def clip_point(x, y):
    return max(0, min(WIDTH - 1, round(x))), max(0, min(HEIGHT - 1, round(y)))


def entrance_ticks(transform, entries, room_id):
    ox, oy, scale = transform
    ticks = []
    for entry in entries:
        room, x, _, z, yaw = struct.unpack_from("<i12x4f", entry)
        if room != room_id or not all(map(math.isfinite, (x, z, yaw))):
            continue
        cx, cy = ox + x * scale, oy - z * scale
        if not (0 <= cx < WIDTH and 0 <= cy < HEIGHT):
            continue
        if any(math.hypot(cx - (a + c) / 2, cy - (b + d) / 2) < 4 for a, b, c, d in ticks):
            continue
        # WDT supplies the arrival heading. The short bar has a fixed visual width.
        dx, dy = 5 * math.cos(yaw), 5 * math.sin(yaw)
        ticks.append(clip_point(cx - dx, cy - dy) + clip_point(cx + dx, cy + dy))
    return ticks


def project_world(data, prefix, world, areas, dest):
    base = struct.unpack_from("<I", data, 16)[0]
    rooms, room_bytes, arrivals, arrival_bytes = struct.unpack_from("<4I", data, base)
    if room_bytes % RECORD_SIZE or arrival_bytes % RECORD_SIZE:
        raise ValueError(f"Invalid WDT record size in {prefix}")
    if base + max(rooms + room_bytes, arrivals + arrival_bytes) > len(data):
        raise ValueError(f"Truncated WDT tables in {prefix}")
    entries = struct.iter_unpack("<64s", data[base + arrivals:base + arrivals + arrival_bytes])
    records = [entry for (entry,) in entries]
    for room_id in range(room_bytes // RECORD_SIZE):
        physical = struct.unpack_from("<i", data, base + rooms + room_id * RECORD_SIZE)[0]
        tag = f"{prefix}00_{physical + 1:02d}"
        if tag not in areas:
            continue
        room = areas[tag]
        lines = entrance_ticks(room["transform"], records, room_id)
        if not lines:
            continue
        if len(lines) > 256:
            raise ValueError(f"Too many entrance marks in {tag}")
        name = f"{world:02x}-{room_id:02x}-{Path(room['key']).stem}.ent"
        header = struct.pack("<4sH", b"ENT1", len(lines))
        (dest / name).write_bytes(header + b"".join(struct.pack("<4H", *line) for line in lines))
        yield {"world": world, "room": room_id, "tag": tag, "file": name, "ticks": len(lines)}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("iso", "atlas", "staging"):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    areas = {r["tag"]: r for r in json.loads((args.atlas / "areas.json").read_text())}
    dest = args.staging / "3ds/kh1/fieldmaps/kh2"
    dest.mkdir(exist_ok=True, parents=True)
    for key in {r["key"] for r in areas.values()}:
        src = args.atlas / "fieldmaps" / key
        with src.open("rb") as plate:
            if src.stat().st_size != 16 + WIDTH * HEIGHT * 2 or plate.read(4) != b"KFM1":
                raise ValueError(f"Bad native plate: {key}")
        shutil.copyfile(src, dest / key)

    disc = Image(args.iso)
    try:
        roots = disc.root_files()
        names = world_names(disc.read_bytes(*roots["SLPS_251.98"]))
        index = parse_idx(disc.read_bytes(*roots["KINGDOM.IDX"]))
        files = {key: (flags, sector, size) for key, flags, sector, size in index}
        report = []
        for prefix in sorted({tag[:2] for tag in areas}):
            flags, sector, size = files[kh_hash(prefix + ".wdt")]
            data = disc.read_bytes(roots["SYSTEM.CNF"][0] + sector, size)
            if flags & 1:
                data = decompress(data)
            report.extend(project_world(data, prefix, names[prefix], areas, dest))
        print(json.dumps(report, indent=2))
    finally:
        disc.f.close()


if __name__ == "__main__":
    main()
