"""Add the item/object check sections (IRNK, GORQ, GPL2, GOSN) to an existing world pack.

PARITY_REMAINING section 3 items 16/22: item honor-rank requirements, game-object
use requirements, pool chance / respawn range and object script names were not in
the shipped pack, so the engine could not enforce them. export_world_sql.py now
writes these sections on a rebuild (item_object_check_sections); this puts the same
sections into the shipped pack without rebuilding the rest of it:
    python3 add_item_checks.py data/offline_ek.w3do --sql mangos.sql --out data/offline_ek.w3do
Running it twice replaces the sections with identical bytes."""
import argparse
import os
import struct
import sys
import zlib
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import export_world_sql as ews  # noqa: E402
from export_offline_data import MAGIC, read_pack  # noqa: E402

TABLES = {"item_template", "gameobject_requirement", "pool_gameobject",
          "pool_gameobject_template", "gameobject", "gameobject_template"}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--sql", nargs="+", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    version, base = read_pack(a.pack)
    ews.WANTED = TABLES
    tables = ews.load_dump(a.sql)
    sections = ews.item_object_check_sections(tables)
    base.update(sections)
    # (written like add_call_of_water.py: every section kept, whatever the exporter's TAGS list knows)
    offset = 12 + 16 * len(base)
    table, payload = bytearray(), bytearray()
    for tag, raw in base.items():
        stored = zlib.compress(raw, 9)
        table += struct.pack("<4sIII", tag.encode("ascii"), offset, len(stored), 1)
        payload += stored
        offset += len(stored)
    with open(a.out, "wb") as f:
        f.write(MAGIC + struct.pack("<HHI", version, 0, len(base)) + table + payload)
    _, check = read_pack(a.out)
    assert check == base
    for tag, raw in sorted(sections.items()):
        print(f"{a.out}: {tag} {struct.unpack_from('<I', raw)[0]} rows, {len(raw)} bytes")
    return 0


if __name__ == "__main__":
    sys.exit(main())
