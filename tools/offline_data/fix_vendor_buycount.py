"""Restore the bundle size (item_template buy_count: ammo comes 200 to a purchase) in a pack's VND2 section.

VND2 was first exported reading the column as "BuyCount" only; the dump spells it buy_count, so every good
landed with a buy count of 1 and vendors sold single bullets at the stack's price. The older VEND section in
the same pack has the true counts, and a buy count is the item's own, so copy it across by item:
    python3 fix_vendor_buycount.py data/offline_ek.w3do --out data/offline_ek.w3do
Goods only VND2 carries (limited stock) keep their count: nothing in the pack says otherwise for them."""
import argparse
import os
import struct
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_world_sql  # noqa: F401  (registers the extra section tags write_pack must keep)
import export_offline_data as eod
from export_offline_data import read_pack, write_pack


def bundles(vend):
    """Item -> buy count, from the VEND section (u32 n, n x {u32 creature, u16 count, count x {u32 item, u16 buy count}})."""
    n, p, out = struct.unpack_from("<I", vend, 0)[0], 4, {}
    for _ in range(n):
        _, count = struct.unpack_from("<IH", vend, p)
        p += 6
        for _ in range(count):
            item, buy_count = struct.unpack_from("<IH", vend, p)
            p += 6
            if buy_count > 1:
                assert out.get(item, buy_count) == buy_count, f"item {item}: conflicting buy counts in VEND"
                out[item] = buy_count
    assert p == len(vend), "VEND layout changed: update fix_vendor_buycount.py"
    return out


def fix(vnd2, bundle):
    """VND2 with each lost buy count restored (u32 n, n x {u32 creature, u16 count, count x {u32 item, u16 buy
    count, u16 maxcount, u32 incrtime, u8 flags, u32 condition}}); returns the new section and how many changed."""
    out = bytearray(vnd2)
    n, p, fixed = struct.unpack_from("<I", vnd2, 0)[0], 4, 0
    for _ in range(n):
        _, count = struct.unpack_from("<IH", vnd2, p)
        p += 6
        for _ in range(count):
            item, buy_count = struct.unpack_from("<IH", vnd2, p)
            if buy_count == 1 and item in bundle:
                struct.pack_into("<H", out, p + 4, bundle[item])
                fixed += 1
            p += 17
    assert p == len(vnd2), "VND2 layout changed: update fix_vendor_buycount.py"
    return bytes(out), fixed


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    raw = open(a.pack, "rb").read()
    compressed = any(struct.unpack_from("<4sIII", raw, 12 + 16 * i)[3] == 1 for i in range(struct.unpack_from("<I", raw, 8)[0]))
    _, sec = read_pack(a.pack)
    unwritable = [k for k in sec if k not in eod.TAGS]
    if unwritable:   # never rewrite a pack this script would shrink
        print("sections write_pack does not know (not in TAGS):", unwritable)
        return 1
    sec["VND2"], fixed = fix(sec["VND2"], bundles(sec["VEND"]))
    write_pack(a.out, sec, compress=compressed)
    _, back = read_pack(a.out)
    missing = [k for k in sec if k not in back]
    if missing:
        print("sections lost (not in TAGS):", missing)
        return 1
    assert back["VND2"] == sec["VND2"]
    print(f"{a.out}: VND2 buy counts restored on {fixed} goods")
    return 0


if __name__ == "__main__":
    sys.exit(main())
