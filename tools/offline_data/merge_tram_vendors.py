"""Add the vendor goods (VEND) of every creature standing on Deeprun Tram (map 369) to a pack that already has the tram.

The tram merge (merge_tram.py) copied creatures, spawns and objects but not their vendor goods, so Nipsy (13018) opened an
empty shop. This appends only the missing VEND records of tram creatures, plus the items they sell (ITEM), from a full
candidate export; everything else in the pack is kept as it is.

usage: merge_tram_vendors.py <pack to patch> <full candidate pack> <output pack>
"""
import struct
import sys
import zlib
from export_offline_data import read_pack, MAGIC

def u(b, p=0): return struct.unpack_from("<I", b, p)[0]
def count(n): return struct.pack("<I", n)
def pack(rows): return count(len(rows)) + b"".join(rows)
def string_end(b, p): return p + 2 + struct.unpack_from("<H", b, p)[0]
def variable(b, end):
    p = 4; rows = []
    for _ in range(u(b)):
        q = end(b, p); rows.append(b[p:q]); p = q
    assert p == len(b)
    return rows
def item_end(b, p): return string_end(b, string_end(b, p + 4)) + 56
def vend_end(b, p): return p + 6 + 6 * struct.unpack_from("<H", b, p + 4)[0]
def maps(b):
    n = u(b)
    return [struct.unpack_from("<H", b, 4 + 2 * i)[0] for i in range(n)], 4 + 2 * n

base_path, cand_path, out_path = sys.argv[1:4]
version, a = read_pack(base_path)
_, b = read_pack(cand_path)

# the tram's creatures: the spawns of map 369 in the base pack (SPWN rows: creature entry first)
am, _ = maps(a["MAP2"])
spwn = [a["SPWN"][4 + 25 * i:4 + 25 * (i + 1)] for i in range(u(a["SPWN"]))]
tram = {u(spwn[i]) for i, m in enumerate(am) if m == 369}
assert tram, "map 369 has no creatures in this pack"

av = variable(a["VEND"], vend_end)
bv = variable(b["VEND"], vend_end)
have = {u(x) for x in av}
add = [x for x in bv if u(x) in tram - have]
items = {u(x, p) for x in add for p in range(6, len(x), 6)}
a["VEND"] = pack(av + add)
have_items = {u(x) for x in variable(a["ITEM"], item_end)}
b_items = {u(x) for x in variable(b["ITEM"], item_end)}
missing_items = items - have_items
assert missing_items <= b_items, "a vendor item has no template in the candidate: %s" % sorted(missing_items - b_items)
if missing_items:
    bi = {u(x): x for x in variable(b["ITEM"], item_end)}
    a["ITEM"] = pack(variable(a["ITEM"], item_end) + [bi[i] for i in sorted(missing_items)])

# the same check the merge does: every tram creature that sells in the candidate sells here
now = {u(x) for x in variable(a["VEND"], vend_end)}
lost = sorted(e for e in tram if e in {u(x) for x in bv} and e not in now)
assert not lost, "tram vendors still without goods: %s" % lost

offset = 12 + 16 * len(a)
table = bytearray(); payload = bytearray()
for tag, raw in a.items():
    stored = zlib.compress(raw, 9)
    table += struct.pack("<4sIII", tag.encode("ascii"), offset, len(stored), 1)
    payload += stored
    offset += len(stored)
with open(out_path, "wb") as f:
    f.write(MAGIC + struct.pack("<HHI", version, 0, len(a)) + table + payload)
_, check = read_pack(out_path)
assert check == a
print("added %d vendors (%d items); tram vendors now %d" % (len(add), len(missing_items), len(now & tram)))
