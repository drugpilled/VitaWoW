"""Add the creature weapons (CEQP / CEQI sections) to an existing world pack, from a vMaNGOS world dump, without rebuilding
the rest of it:  python3 add_equipment.py data/offline_ek.w3do --sql mangos.sql --out data/offline_ek.w3do"""
import argparse
import os
import struct
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_world_sql as ews
from export_offline_data import read_pack, write_pack


def u(b, p=0):
    return struct.unpack_from("<I", b, p)[0]


def creature_entries(crea):
    p, out = 4, set()
    for _ in range(u(crea)):
        out.add(u(crea, p))
        p += 4
        for _ in range(2):
            p += 2 + struct.unpack_from("<H", crea, p)[0]
        p += 67
        n = crea[p]
        p += 1 + 4 * n
    assert p == len(crea), "CREA layout changed: update add_equipment.py"
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--sql", nargs="+", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    raw = open(a.pack, "rb").read()
    compressed = any(struct.unpack_from("<4sIII", raw, 12 + 16 * i)[3] == 1 for i in range(u(raw, 8)))
    _, sec = read_pack(a.pack)
    entries = creature_entries(sec["CREA"])
    sx = sec["SPWX"]
    guids = {u(sx, 4 + 9 * i) for i in range(u(sx))}
    tables = ews.modernize(ews.load_dump(a.sql))
    report = {}
    rows = ews.build_equipment(tables, entries, guids, sec, report)
    write_pack(a.out, sec, compress=compressed)
    _, back = read_pack(a.out)
    missing = [k for k in sec if k not in back]
    if missing:
        print("sections lost (not in TAGS):", missing)
        return 1
    print(f"{a.out}: {len(rows)} equipment templates, CEQP {len(sec['CEQP'])} bytes, CEQI {len(sec['CEQI'])} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
