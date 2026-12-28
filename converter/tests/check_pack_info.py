#!/usr/bin/env python3
"""w3dconv --info against hostile packs (Tier0 G06, S6-C14).

The diagnostic must validate at least as strictly as the client reader and
never size an allocation from an unchecked header claim: entryCount in the
billions, duplicate entries, an insane PINF, and model/texture/water blobs
whose headers name arrays outside the blob are all refused plainly (exit 2),
while a sound pack passes. Usage: check_pack_info.py <w3dconv> <workdir>
"""
import os
import struct
import subprocess
import sys

FOURCC = lambda s: struct.unpack("<I", s.encode())[0]
TERR, TEX, MODL, WATR, PINF = (FOURCC(x) for x in ("TERR", "TEX ", "MODL", "WATR", "PINF"))
TILE = 31 * 64 + 31
TS = 533.33333


def align(b):
    while len(b) % 16:
        b.append(0)
    return len(b)


def pack(entries, entry_count=None):
    """entries: [(type, id, blob)] -> pack bytes, index at the end."""
    body = bytearray(16)
    index = []
    for typ, eid, blob in entries:
        off = align(body)
        body += blob
        index.append((typ, eid, off, len(blob)))
    index_off = align(body)
    for e in index:
        body += struct.pack("<IIII", *e)
    struct.pack_into("<IIII", body, 0, FOURCC("W3DP"), 5,
                     len(index) if entry_count is None else entry_count, index_off)
    return bytes(body)


def pinf(kind=0, revision=26, reserved0=0):
    return struct.pack("<IHHHHIII", 0x1234, kind, 0, 0, 0, 0, revision, reserved0) + struct.pack("<I", 1)


def texture(mips=1, data_size=None):
    need = 64 * 32 * 2
    h = struct.pack("<HHBBBBI", 64, 32, 0, mips, 0, 0, need if data_size is None else data_size)
    return h + b"\0" * (16 - len(h)) + b"\0" * need


def model(off_submeshes=None, tex_count=1):
    # W3dModelHeader (120 bytes) + texIds + submesh + 4 verts + 6 indices
    hdr = bytearray(120)
    struct.pack_into("<3f", hdr, 0, 0.01, 0.01, 0.01)          # posScale
    struct.pack_into("<3f", hdr, 24, -1, -1, -1)               # bmin
    struct.pack_into("<3f", hdr, 36, 1, 1, 1)                  # bmax
    struct.pack_into("<f", hdr, 48, 2.0)                       # radius
    struct.pack_into("<IIII", hdr, 52, 4, 6, 1, tex_count)     # counts
    blob = bytearray(hdr)
    off_tex = len(blob); blob += struct.pack("<I", 42)
    off_sub = len(blob); blob += struct.pack("<HBBII", 0, 0, 0, 0, 6)
    off_vert = len(blob); blob += b"\0" * (4 * 16)
    off_idx = len(blob); blob += struct.pack("<6H", 0, 1, 2, 0, 2, 3)
    struct.pack_into("<IIII", blob, 68, off_tex,
                     off_sub if off_submeshes is None else off_submeshes, off_vert, off_idx)
    return bytes(blob)


def terrain():
    # W3dTerrainHeader (88 bytes): one batch, one texture, a quad
    hdr = bytearray(88)
    struct.pack_into("<II", hdr, 0, 31, 31)
    struct.pack_into("<3f", hdr, 20, 0.01, 0.01, 0.01)         # posScale
    struct.pack_into("<I", hdr, 44, 9)                         # gridSize
    struct.pack_into("<IIII", hdr, 48, 4, 6, 1, 1)             # counts
    blob = bytearray(hdr)
    off_tex = len(blob); blob += struct.pack("<I", 42)
    batch = bytearray(52)
    struct.pack_into("<I", batch, 16, 6)                       # indexCount[0]
    struct.pack_into("<3f", batch, 40, 1, 1, 1)                # bmax
    off_batch = len(blob); blob += batch
    verts = bytearray(4 * 16)
    struct.pack_into("<hh", verts, 16, 100, 0)
    struct.pack_into("<hh", verts, 32, 100, 100)
    struct.pack_into("<hh", verts, 48, 0, 100)
    off_vert = len(blob); blob += verts
    off_idx = len(blob); blob += struct.pack("<6H", 0, 1, 2, 0, 2, 3)
    struct.pack_into("<IIII", blob, 64, off_tex, off_batch, off_vert, off_idx)
    return bytes(blob)


def water(tile_y=31, off_batches=None):
    # W3dWaterHeader (76 bytes): one batch over a quad, tile 31_31 at origin 0,0
    hdr = bytearray(76)
    struct.pack_into("<II", hdr, 0, 31, tile_y)
    struct.pack_into("<f", hdr, 16, 10.0)                      # origin[2]
    struct.pack_into("<3f", hdr, 20, 0.01, 0.01, 0.01)         # posScale
    struct.pack_into("<IIII", hdr, 44, 4, 6, 1, 1)             # counts
    blob = bytearray(hdr)
    off_tex = len(blob); blob += struct.pack("<I", 42)
    batch = bytearray(36)
    struct.pack_into("<I", batch, 8, 6)                        # indexCount
    struct.pack_into("<3f", batch, 24, 1, 1, 1)                # bmax
    off_batch = len(blob); blob += batch
    off_vert = len(blob); blob += b"\0" * (4 * 16)
    off_idx = len(blob); blob += struct.pack("<6H", 0, 1, 2, 0, 2, 3)
    struct.pack_into("<IIII", blob, 60, off_tex,
                     off_batch if off_batches is None else off_batches, off_vert, off_idx)
    return bytes(blob)


def main():
    conv, work = sys.argv[1], sys.argv[2]
    os.makedirs(work, exist_ok=True)
    sound = [(PINF, 0, pinf()), (TERR, TILE, terrain()), (WATR, TILE, water()),
             (MODL, 7, model()), (TEX, 42, texture())]
    cases = [
        ("sound pack", pack(sound), 0),
        ("entryCount billions", pack(sound, entry_count=0xFFFFFFFF), 2),
        ("duplicate entry", pack(sound + [(MODL, 7, model())]), 2),
        ("insane PINF revision", pack([(PINF, 0, pinf(revision=0xFFFFFFFF))] + sound[1:]), 2),
        ("overlay from revision 0", pack([(PINF, 0, pinf(kind=3, reserved0=0))] + sound[1:]), 2),
        ("model submeshes past blob", pack(sound[:3] + [(MODL, 7, model(off_submeshes=0xFFFFFFF0)), sound[4]]), 2),
        ("model tex count overflow", pack(sound[:3] + [(MODL, 7, model(tex_count=0xFFFFFFFF)), sound[4]]), 2),
        ("texture zero mips", pack(sound[:4] + [(TEX, 42, texture(mips=0))]), 2),
        ("texture dataSize past blob", pack(sound[:4] + [(TEX, 42, texture(data_size=0xFFFFFFFF))]), 2),
        ("water wrong tile", pack(sound[:2] + [(WATR, TILE, water(tile_y=30))] + sound[3:]), 2),
        ("water batches past blob", pack(sound[:2] + [(WATR, TILE, water(off_batches=0xFFFFFFF0))] + sound[3:]), 2),
        ("tiny texture entry", pack(sound[:4] + [(TEX, 42, b"\0" * 8)]), 2),
        ("tiny model entry", pack(sound[:3] + [(MODL, 7, b"\0" * 8), sound[4]]), 2),
    ]
    bad = 0
    for name, data, want in cases:
        path = os.path.join(work, "case.w3dp")
        with open(path, "wb") as fh:
            fh.write(data)
        r = subprocess.run([conv, "--info", path], capture_output=True, text=True, timeout=60)
        ok = r.returncode == want
        print(f"{'ok  ' if ok else 'FAIL'} {name}: exit {r.returncode} (want {want})")
        if not ok:
            bad += 1
            print(r.stdout[-2000:], r.stderr[-2000:])
    print(f"pack --info: {len(cases)} cases, {bad} failures")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())
