"""Add the VND2 section (whole vendor lists with their limited-stock goods, restock times and conditions) to an existing
world pack, from a vMaNGOS world dump, without rebuilding the rest of it:
    python3 add_vendor_stock.py data/offline_ek.w3do --sql mangos.sql --out data/offline_ek.w3do"""
import argparse
import os
import struct
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_world_sql as ews
from export_offline_data import read_pack, write_pack
from add_equipment import creature_entries


def pack_items(item):
    """The item entries of the ITEM section (u32 n, n x {u32 entry, str name, str desc, 56 bytes})."""
    n, p, out = struct.unpack_from("<I", item, 0)[0], 4, set()
    for _ in range(n):
        out.add(struct.unpack_from("<I", item, p)[0])
        p += 4
        for _ in range(2):
            p += 2 + struct.unpack_from("<H", item, p)[0]
        p += 56
    assert p == len(item), "ITEM layout changed: update add_vendor_stock.py"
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
    ews.WANTED = {"npc_vendor", "npc_vendor_template", "creature_template", "item_template"}   # (only these: faster)
    tables = ews.load_dump(a.sql)
    ctpl = ews.newest_patch(tables.get("creature_template", []), ("entry",))
    vendors = {e for e in creature_entries(sec["CREA"]) if int(ews.num(ews.g(ctpl.get(e, {}), "NpcFlags", "npc_flags", "npcflag"))) & 0x4}
    out, limited = ews.build_vendors2(tables, sec, {}, pack_items(sec["ITEM"]), vendors)
    write_pack(a.out, sec, compress=compressed)
    _, back = read_pack(a.out)
    missing = [k for k in sec if k not in back]
    if missing:
        print("sections lost (not in TAGS):", missing)
        return 1
    print(f"{a.out}: VND2 {len(out)} vendors, {limited} limited goods")
    return 0


if __name__ == "__main__":
    sys.exit(main())
