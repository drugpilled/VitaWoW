"""Add the creature inhabit types (INHB section) to an existing world pack, from a vMaNGOS world dump, without rebuilding the
rest of it: creature_template.inhabit_type (INHABIT_GROUND 1 / INHABIT_WATER 2 / INHABIT_AIR 4) of every creature the pack
has, which Creature::CanWalk / CanSwim / CanFly read. The default 3 (ground and water) is not stored: u32 n, then n x
(u32 entry, u8 inhabit type) for the creatures that differ.
    python3 add_inhabit_types.py data/offline_ek.w3do --sql mangos.sql --out data/offline_ek.w3do
Running it twice writes the same section."""
import argparse
import os
import struct
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_world_sql as ews
from add_equipment import creature_entries
from export_offline_data import read_pack, write_pack


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--sql", nargs="+", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    raw = open(a.pack, "rb").read()
    compressed = any(struct.unpack_from("<4sIII", raw, 12 + 16 * i)[3] == 1
                     for i in range(struct.unpack_from("<I", raw, 8)[0]))
    _, sec = read_pack(a.pack)
    ews.WANTED = {"creature_template"}
    tables = ews.load_dump(a.sql)
    rows = ews.build_inhabit(tables, creature_entries(sec["CREA"]), sec)
    write_pack(a.out, sec, compress=compressed)
    _, back = read_pack(a.out)
    assert back["INHB"] == sec["INHB"]
    missing = [k for k in sec if k not in back]
    if missing:
        print("sections lost (not in TAGS):", missing)
        return 1
    print(f"{a.out}: {rows} creatures with a non-default inhabit type")
    return 0


if __name__ == "__main__":
    sys.exit(main())
