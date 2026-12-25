"""The lit room of gen_wmo_data.py's house in a pack: every vertex carries the baked colour and how much of the daylight it takes
instead (the vertex alpha: 0 inside, 255 outside, between on the strip beside the door), and only that group has colours."""
import struct, sys
b = open(sys.argv[1], "rb").read()
n, idx = struct.unpack_from("<2I", b, 8)
rooms = []
for i in range(n):
    t, eid, off, size = struct.unpack_from("<4I", b, idx + i * 16)
    if t not in (struct.unpack("<I", b"MODL")[0], struct.unpack(">I", b"MODL")[0]): continue
    h = struct.unpack_from("<13f8I", b, off)
    ps, po = h[0:3], h[3:6]
    vc, _, sc, _, oT, oS, oV, _ = h[13:21]
    flags = struct.unpack_from("<HBB", b, off + oS)[2]
    colours_at = 13 * 4 + 8 * 4 + 4 + 8 + 4 + 4 + 8
    colours = struct.unpack_from("<I", b, off + colours_at)[0]
    if not (flags & 0x04) or oT < 112 or not colours: continue
    v = []
    for k in range(vc):
        p = struct.unpack_from("<3h", b, off + oV + k * 16)
        v.append(([p[a] * ps[a] + po[a] for a in range(3)], struct.unpack_from("<4B", b, off + colours + k * 4)))
    fog = struct.unpack_from("<I", b, off + colours_at + 4)[0]
    nf = struct.unpack_from("<I", b, off + fog)[0] if fog else 0
    centre_free = [struct.unpack_from("<7f4B", b, off + fog + 8 + k * 32) for k in range(nf)]
    rooms.append((eid, flags, v, centre_free))
def check(what, ok):
    print(f"{'ok  ' if ok else 'FAIL'} {what}")
    if not ok: sys.exit(1)
check(f"one coloured group ({len(rooms)})", len(rooms) == 1)
_, flags, v, fogs = rooms[0]
check("it lights what stands in it", flags & 0x10 and flags & 0x08)
door = sorted(c[3] for p, c in v if 0 < c[3] < 255)
# corners of the strip: 3 yd beside the door, and 3 yd beside and 3 yd above it: 1 - 3/6 and 1 - sqrt(18)/6
check(f"doorway strip {door}", len(door) == 4 and all(abs(a - e) <= 2 for a, e in zip(door, (75, 75, 127, 127))))
check("baked colour kept indoors and at the door", all(c[:3] == (90, 70, 50) for p, c in v if c[3] < 255))
check("floor and ceiling take the daylight", sum(c[3] == 255 for p, c in v) == 8 and sum(c[3] == 0 for p, c in v) == 16)
f = fogs[0] if fogs else None
# its middle (1, 2, 3) from the room's (0, 0, 3.1)
check(f"the room's fog, not the empty one {fogs}", len(fogs) == 1 and all(abs(a - e) < 0.01 for a, e in zip(f[:7], (1, 2, -0.1, 5, 9, 80, 20))) and f[7:] == (0x11, 0x22, 0x33, 0))
print("WMO LIGHT: PASS")
