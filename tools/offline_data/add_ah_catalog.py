"""Add the AHC1 section (the auction house catalog, docs/AUCTION_HOUSE_DESIGN.md) to a world pack:
    make the catalog with build_ah_catalog.cpp (see its header), then
    python3 add_ah_catalog.py data/offline_ek.w3do /tmp/ahc1.bin --out data/offline_ek.w3do
Re-run both after the pack's ITEM / loot / vendor / quest / spell sections change."""
import argparse
import os
import struct
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_world_sql  # noqa: F401  (registers WoWVita's section tags)
from export_offline_data import read_pack, write_pack


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("catalog")
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    raw = open(a.pack, "rb").read()
    compressed = any(struct.unpack_from("<4sIII", raw, 12 + 16 * i)[3] == 1 for i in range(struct.unpack_from("<I", raw, 8)[0]))
    _, sec = read_pack(a.pack)
    body = open(a.catalog, "rb").read()
    version, n = struct.unpack_from("<II", body, 0)
    assert version == 1 and len(body) == 8 + 17 * n, "AHC1 layout changed: update add_ah_catalog.py"
    sec["AHC1"] = body
    write_pack(a.out, sec, compress=compressed)
    _, back = read_pack(a.out)
    missing = [k for k in sec if k not in back]
    if missing:
        print("sections lost (not in TAGS):", missing)
        return 1
    print(f"{a.out}: AHC1 {n} items")
    return 0


if __name__ == "__main__":
    sys.exit(main())
