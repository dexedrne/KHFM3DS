#!/usr/bin/env python3
"""python3 -I tools/n3ds/he03fix.py DISC.iso OUT/he03fix.bin

The two scripts an English patch left out of he03.ard (the Olympus Coliseum's arena, sets 4 and 7: the feet of the Guard Armor), taken from he07.ard of the
same disc, which has them whole, and compared with he06.ard's.  For 3ds/kh1/ on the card of the disc's owner (host/port/ovl.c ard_mend); it is the game's own
data: never shared, never in the build."""
import struct, sys
from pathlib import Path
sys.dont_write_bytecode = True
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "shift"))
from extract_kingdom import Image, decompress, parse_idx, kh_hash  # noqa: E402

def main():
    img = Image(Path(sys.argv[1])); f = img.root_files(); lba, size = f["KINGDOM.IDX"]; base = f["SYSTEM.CNF"][0]
    idx = {h: (fl, s, z) for h, fl, s, z in parse_idx(img.read_bytes(lba, size))}
    def parts(name, st, js):
        fl, s, z = idx[kh_hash(name)]; raw = img.read_bytes(base + s, z); b = decompress(raw) if fl & 1 else raw
        a = struct.unpack_from("<34i", b, 0)[7 + st]; h = struct.unpack_from("<12i", b, a)
        return [b[a + h[j]:a + h[j + 1]] for j in js]
    p = parts("he07.ard", 20, (5, 6))
    if p != parts("he06.ard", 4, (6, 7)) or [len(x) for x in p] != [0x5C00] * 2: sys.exit("this disc has them otherwise: nothing written")
    Path(sys.argv[2]).write_bytes(b"KHF1" + struct.pack("<3I", 0x5C00, 0x5C00, 0) + p[0] + p[1])
main()
