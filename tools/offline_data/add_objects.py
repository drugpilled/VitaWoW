"""Add the object spawns of the given types (default: traps, cameras, auction houses, fishing holes) from a fresh export to
the shipped pack, leaving the rest of the pack as it is (like merge_quests.py):
    python3 add_objects.py data/offline_ek.w3do candidate.w3do out.w3do [--types 6 13 20 25]

The spawns are appended at the end of GOBJ's spawn list, so every list kept by spawn index grows with them: MAP2's object
maps and SHOK's object guids. Their templates, pools (GOBJ's pool table) and loot tables (a fishing hole's catch) come along
when the pack lacks them. A spawn already in the pack (same database guid) is skipped, so running it twice adds nothing.
A candidate comes from export_world_sql.py over the same dump."""
import argparse
import os
import struct
import sys
import zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from export_offline_data import MAGIC, read_pack  # noqa: E402
from merge_quests import u32  # noqa: E402

SPAWN = struct.Struct("<I4f4fIIB")   # entry, x y z o, rotation, respawn ms, pool, state


def parse_gobj(raw):
    p = 0

    def take(n):
        nonlocal p
        v = raw[p:p + n]
        p += n
        return v
    templates = {}
    for _ in range(u32(take(4))):
        st = p
        entry, typ, display = struct.unpack("<III", take(12))
        take(12)                                   # faction, flags, size
        take(struct.unpack("<H", take(2))[0])      # name
        data = struct.unpack("<24I", take(96))
        take(9)                                    # gather, money min / max
        templates[entry] = dict(raw=raw[st:p], type=typ, display=display, data=data)
    spawns = [take(SPAWN.size) for _ in range(u32(take(4)))]
    pools = {}
    for _ in range(u32(take(4))):
        pid, mx = struct.unpack("<IH", take(6))
        pools[pid] = mx
    loot = {}
    for _ in range(u32(take(4))):
        st = p
        lid, m = struct.unpack("<IH", take(6))
        take(10 * m)
        loot[lid] = raw[st:p]
    qloot = [take(14) for _ in range(u32(take(4)))]
    assert p == len(raw), (p, len(raw))
    return templates, spawns, pools, loot, qloot


def write_gobj(templates, spawns, pools, loot, qloot):
    out = bytearray(struct.pack("<I", len(templates)))
    for t in templates.values():
        out += t["raw"]
    out += struct.pack("<I", len(spawns)) + b"".join(spawns)
    out += struct.pack("<I", len(pools)) + b"".join(struct.pack("<IH", k, v) for k, v in pools.items())
    out += struct.pack("<I", len(loot)) + b"".join(loot.values())
    out += struct.pack("<I", len(qloot)) + b"".join(qloot)
    return bytes(out)


def parse_map2(raw):
    n = u32(raw)
    cre = list(struct.unpack_from(f"<{n}H", raw, 4))
    p = 4 + 2 * n
    m = u32(raw, p)
    return cre, list(struct.unpack_from(f"<{m}H", raw, p + 4))


def split_shok(raw):
    """SHOK: the quest hooks (28-byte rows), then the object spawns' database guids."""
    p = 4 + u32(raw) * 28
    n = u32(raw, p)
    return raw[:p], list(struct.unpack_from(f"<{n}I", raw, p + 4))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("base")
    ap.add_argument("cand")
    ap.add_argument("out")
    ap.add_argument("--types", type=int, nargs="+", default=[6, 13, 20, 25])
    a = ap.parse_args()
    version, base = read_pack(a.base)
    _, cand = read_pack(a.cand)
    bt, bs, bp, bl, bq = parse_gobj(base["GOBJ"])
    ct, cs, cp, cl, cq = parse_gobj(cand["GOBJ"])
    bcre, bmap = parse_map2(base["MAP2"])
    _, cmap = parse_map2(cand["MAP2"])
    bhooks, bguid = split_shok(base["SHOK"])
    _, cguid = split_shok(cand["SHOK"])
    assert len(bmap) == len(bs) == len(bguid) and len(cmap) == len(cs) == len(cguid)
    have = set(bguid)
    types = set(a.types)
    added = {"spawns": 0, "templates": 0, "pools": 0, "loot": 0}
    for i, raw in enumerate(cs):
        entry = u32(raw)
        t = ct.get(entry)
        if not t or t["type"] not in types or cguid[i] in have:
            continue
        if entry not in bt:
            bt[entry] = t
            added["templates"] += 1
            if t["type"] in (3, 25) and t["data"][1] and t["data"][1] in cl and t["data"][1] not in bl:
                bl[t["data"][1]] = cl[t["data"][1]]
                bq += [r for r in cq if u32(r) == t["data"][1]]
                added["loot"] += 1
        pool = SPAWN.unpack(raw)[10]
        if pool and pool not in bp and pool in cp:
            bp[pool] = cp[pool]
            added["pools"] += 1
        bs.append(raw)
        bmap.append(cmap[i])
        bguid.append(cguid[i])
        have.add(cguid[i])
        added["spawns"] += 1
    base["GOBJ"] = write_gobj(bt, bs, bp, bl, bq)
    base["MAP2"] = struct.pack("<I", len(bcre)) + struct.pack(f"<{len(bcre)}H", *bcre) + \
        struct.pack("<I", len(bmap)) + struct.pack(f"<{len(bmap)}H", *bmap)
    base["SHOK"] = bhooks + struct.pack("<I", len(bguid)) + struct.pack(f"<{len(bguid)}I", *bguid)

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
    print(f"{a.out}: " + ", ".join(f"{k} +{v}" for k, v in added.items()))
    return 0


if __name__ == "__main__":
    sys.exit(main())
