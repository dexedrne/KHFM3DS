#!/usr/bin/env python3
"""The functions' marks: three instructions at the start of every function compiled with -fpatchable-function-entry=3 (profiled.py,
WHERE=1), written over the compiler's three nops in the linked program:

    mrc p15, 0, ip, c13, c0, 3      the thread's own page (ip is free at a function's start)
    str pc, [ip, #0x50]             the function just entered
    str lr, [ip, #0x54]             and who called it
(0x40 to 0x4B are the system's: what a thread wants run when it crashes; libctru's own words end at 0x1C)

host/n3ds/main.c's sampler reads both places 600 times a second and the log names the commonest: a profile of the real console,
which has no other.  python3 -I tools/n3ds/where.py out/n3ds/kh1-arm

2026-12-30: ip is NOT free where one function lies inside another (GNU C): there it is the outer one's variables.  The game has five such,
all in its lightning (src/ppp/kethdraw.nostrict.c), and marked they wrote the bolts over the thread's own page, where every call to the
system is put together: the storm in Sora's room froze the console.  So a function that reads ip before it writes it gets no mark"""
import struct, sys

path = sys.argv[1]
b = bytearray(open(path, "rb").read())
shoff, = struct.unpack_from("<I", b, 32)
shsize, shnum, shstr = struct.unpack_from("<HHH", b, 46)
sec = [struct.unpack_from("<10I", b, shoff + i * shsize) for i in range(shnum)]
name = lambda s: b[sec[shstr][4] + s[0]:].split(b"\0", 1)[0].decode()
load = [s for s in sec if s[1] == 1 and s[2] & 2]


def at(v):
    for s in load:
        if s[3] <= v < s[3] + s[5]: return s[4] + v - s[3]
    return None


def reads_ip(w):
    """(reads ip, writes ip) of an ARM instruction; in doubt it reads"""
    rn, rd, rs, rm, load_, top = w >> 16 & 15, w >> 12 & 15, w >> 8 & 15, w & 15, w >> 20 & 1, w >> 25 & 7
    if w >> 28 == 15: return (top in (1, 2, 3, 6) and rn == 12), False
    if top == 0 and w & 0x90 == 0x90:
        if w & 0x60 == 0:
            if w & 0x0F000000 == 0: return 12 in (rs, rm, rd), rn == 12             # multiplies
            return 12 in (rn, rm), rd == 12                                       # swp, ldrex, strex
        double = not load_ and w & 0x40
        store = not load_ and (w & 0x60 == 0x20 or w & 0x60 == 0x60)
        return rn == 12 or (not w >> 22 & 1 and rm == 12) or (store and rd == 12), (load_ or double) and 12 in (rd, rd + 1 if double else rd)
    if top in (0, 1):
        op = w >> 21 & 15
        if top == 1 and w >> 20 & 0xFB == 0x30: return False, rd == 12              # movw, movt
        if 8 <= op <= 11 and not load_:                                             # bx, blx, clz, mrs, msr
            return (top == 0 and rm == 12), w & 0x0FF000F0 == 0x01600010 and rd == 12
        return (op not in (13, 15) and rn == 12) or (top == 0 and (rm == 12 or (w & 0x10 and rs == 12))), not 8 <= op <= 11 and rd == 12
    if top in (2, 3):
        if top == 3 and w & 0x10: return 12 in (rn, rm, rs), rd == 12 or rn == 12   # sxth, uxtb, ubfx, smlal ...
        return rn == 12 or (top == 3 and rm == 12) or (not load_ and rd == 12), load_ and rd == 12
    if top == 4: return rn == 12 or (not load_ and w >> 12 & 1), load_ and w >> 12 & 1
    if top == 6: return rn == 12 or rd == 12 and w >> 21 & 0x7F == 0x62, False      # vldr, vstr, vldm; vmov of two
    if top == 7 and w & 0x01000010 == 0x10: return not load_ and rd == 12, load_ and rd == 12 # vmov, mcr, mrc
    return False, False


def takes_ip(o, end):
    """does any way through the function from its fourth instruction on read ip as it came in?  (a call, a return and a write of ip end a way)"""
    todo, been = [o + 12], set()
    while todo:
        q = todo.pop()
        while o <= q < end and q not in been:
            been.add(q)
            w, = struct.unpack_from("<I", b, q)
            always, top = w >> 28 == 14, w >> 25 & 7
            if top == 5 and w >> 28 != 15:                                          # b, bl
                if not w >> 24 & 1: todo.append(q + 8 + ((w & 0xFFFFFF) - (w >> 23 & 1) * 0x1000000) * 4)
                if always: break
                q += 4
                continue
            rd, wr = reads_ip(w)
            if rd: return True
            if always and (wr or w & 0x0FFFFFD0 == 0x012FFF10 or w & 0x0E108000 == 0x08108000 or w & 0x0C10F000 == 0x0410F000 or (top in (0, 1) and w >> 12 & 15 == 15 and not 8 <= w >> 21 & 15 <= 11)):
                break
            q += 4
    return False


starts = []
for s in sec:
    if name(s) == "__patchable_function_entries":
        starts += [v for v in struct.unpack_from("<%dI" % (s[5] // 4), b, s[4]) if v]
starts = sorted(set(starts))
after = dict(zip(starts, starts[1:]))
names = {}
for s in sec:
    if s[1] == 2:
        strs = sec[s[6]][4]
        for i in range(s[5] // 16):
            n, v = struct.unpack_from("<II", b, s[4] + i * 16)
            if b[s[4] + i * 16 + 12] & 15 == 2: names[v & ~1] = b[strs + n:].split(b"\0", 1)[0].decode()
left = []
done = odd = 0
for s in sec:
    if name(s) != "__patchable_function_entries": continue
    for i in range(s[5] // 4):
        v, = struct.unpack_from("<I", b, s[4] + i * 4)
        o = at(v) if v else None
        if o is None or any(w not in (0xE320F000, 0xE1A00000) for w in struct.unpack_from("<3I", b, o)):
            odd += 1
            continue
        if takes_ip(o, o + min(after.get(v, v + 4096) - v, 4096)):
            left.append(names.get(v, "%08x" % v))
            continue
        struct.pack_into("<3I", b, o, 0xEE1DCF70, 0xE58CF050, 0xE58CE054)
        done += 1
open(path, "wb").write(b)
print("n3ds where: %d functions marked, %d left as they were; %d not marked, ip is theirs: %s" % (done, odd, len(left), " ".join(left[:40])))
if any(n in names.values() and n not in left for n in ("func_001a67f0", "func_001a6c90", "func_001a72c8", "func_001a7600", "func_001a7668")): sys.exit("n3ds where: the lightning's own functions must be among those left (src/ppp/kethdraw.nostrict.c)")
sys.exit(done == 0)
