"""Add the SPDS section (spawns vMaNGOS leaves out until a script loads them: spawn_flags SPAWN_FLAG_DISABLED) to an
existing world pack, from a vMaNGOS world dump, without rebuilding the rest of it:
    python3 add_disabled_spawns.py data/offline_ek.w3do --sql mangos.sql --out data/offline_ek.w3do"""
import argparse
import os
import struct
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_world_sql as ews
from export_offline_data import read_pack, write_pack


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--sql", nargs="+", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    raw = open(a.pack, "rb").read()
    compressed = any(struct.unpack_from("<4sIII", raw, 12 + 16 * i)[3] == 1 for i in range(struct.unpack_from("<I", raw, 8)[0]))
    _, sec = read_pack(a.pack)
    tables = ews.modernize(ews.load_dump(a.sql))
    cr, go = ews.build_disabled_spawns(tables, sec, {})
    write_pack(a.out, sec, compress=compressed)
    _, back = read_pack(a.out)
    missing = [k for k in sec if k not in back]
    if missing:
        print("sections lost (not in TAGS):", missing)
        return 1
    print(f"{a.out}: SPDS {len(cr)} creature spawns, {len(go)} object spawns")
    return 0


if __name__ == "__main__":
    sys.exit(main())
