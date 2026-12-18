"""Add the WPWD section (creature_movement / _template / _special wander_distance: random moves round a waypoint during its
wait, vMaNGOS WaypointMovementGenerator) to an existing world pack, keyed by the pack's own WPS2 paths:
    python3 add_waypoint_wander.py data/offline_ek.w3do --sql mangos.sql --out data/offline_ek.w3do"""
import argparse
import os
import struct
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_world_sql as ews
from export_offline_data import read_pack, write_pack


def wps2_paths(b):
    n = struct.unpack_from("<I", b, 0)[0]
    o = 4
    out = {}
    for _ in range(n):
        kind, key, k = struct.unpack_from("<BIH", b, o)
        o += 7
        out[(kind, key)] = k
        o += k * 24
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--sql", nargs="+", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    raw = open(a.pack, "rb").read()
    compressed = any(struct.unpack_from("<4sIII", raw, 12 + 16 * i)[3] == 1 for i in range(struct.unpack_from("<I", raw, 8)[0]))
    _, sec = read_pack(a.pack)
    paths = wps2_paths(sec["WPS2"])
    ews.WANTED = {"creature_movement", "creature_movement_template", "creature_movement_special"}
    tables = ews.load_dump(a.sql)
    rows = {}
    for kind, t, col in ((0, "creature_movement", "id"), (1, "creature_movement_template", "entry"), (2, "creature_movement_special", "id")):
        for r in tables.get(t, []):
            rows.setdefault((kind, int(ews.num(ews.g(r, col)))), []).append(r)
    wd = []
    for (kind, key), count in sorted(paths.items()):
        pts = sorted(rows.get((kind, key), []), key=lambda r: int(ews.num(ews.g(r, "point"))))
        if len(pts) != count:
            continue   # (not the same path as the pack's)
        for i, r in enumerate(pts):
            w = float(ews.num(ews.g(r, "wander_distance", default=0)))
            if w > 0:
                wd.append((kind, key, i, w))
    b = bytearray(struct.pack("<I", len(wd)))
    for kind, key, i, w in wd:
        b += struct.pack("<BIHf", kind, key, i, w)
    sec["WPWD"] = bytes(b)
    write_pack(a.out, sec, compress=compressed)
    _, back = read_pack(a.out)
    missing = [k for k in sec if k not in back]
    if missing:
        print("sections lost (not in TAGS):", missing)
        return 1
    print(f"{a.out}: WPWD {len(wd)} points")
    return 0


if __name__ == "__main__":
    sys.exit(main())
