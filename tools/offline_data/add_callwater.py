"""Call of Water (2986) and Trek to Ashenvale (990): the two quests the exporter left out, put into a shipped pack.

    python3 add_callwater.py data/offline_ek.w3do candidate.w3do out.w3do

* 2986 "Call of Water" (Narm Skychaser, Thousand Needles): the vMaNGOS database gives it no ender (no creature, object, area
  trigger, script, spell or C++ completes or hands it in), and the pack offers it the same way: it is taken, sits in the log
  complete and unhandable, and keeps Call of Water (1530) from being taken until it is abandoned.
* 990 "Trek to Ashenvale" (Sentinel Selarin, ender Raene Wolfrunner): Selarin has no spawn; the engine summons him when
  Escape Through Force / Stealth (994 / 995) is handed in to Terenthis (QuestComplete_npc_terenthis, klQuestRewardedPre), so
  his creature template, equipment, AI row and his creature_movement_template path ride along too.

The candidate is an export of the same dump made by the current export_world_sql.py (see .github/workflows/tram-data.yml for
the --map list); the quests, their hooks and rows come from merge_quests.py, the creature's rows are copied here. Running it
again on its own output changes nothing."""
import os
import struct
import subprocess
import sys
import tempfile
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from export_offline_data import MAGIC, read_pack  # noqa: E402

QUESTS = (990, 2986)
CREATURES = (3694,)


def u32(b, p=0):
    return struct.unpack_from("<I", b, p)[0]


def crea_records(raw):
    """CREA -> {entry: record bytes} (the layout readCreatures reads)."""
    p, out = 4, {}
    for _ in range(u32(raw)):
        s = p
        entry = u32(raw, p)
        p += 4
        for _ in range(2):
            p += 2 + struct.unpack_from("<H", raw, p)[0]
        p += 4 + 2 + 2 + 4 + 4 + 4 + 4 + 2 + 2 + 4 + 1 + 4 + 1 + 1 + 4 + 20 + 4
        p += 1 + 4 * raw[p]
        out[entry] = raw[s:p]
    assert p == len(raw), "CREA layout changed"
    return out


def cai_records(raw):
    out, p = {}, 4
    for _ in range(u32(raw)):
        na = raw[p + 44]
        out[u32(raw, p)] = raw[p:p + 45 + 4 * na]
        p += 45 + 4 * na
    return out


def wayp_records(raw):
    """WAYP -> {(kind, key): record}: u8 kind, u32 key, u16 count, 20 bytes a node."""
    p, out = 4, {}
    for _ in range(u32(raw)):
        s = p
        kind, key, k = struct.unpack_from("<BIH", raw, p)
        p += 7 + 20 * k
        out[(kind, key)] = raw[s:p]
    assert p == len(raw), "WAYP layout changed"
    return out


def ceqp_parse(raw):
    """CEQP -> (templates {id: record}, creature -> template pairs, spawn pairs)."""
    p = 4 - 4
    n = u32(raw, p)
    p += 4
    tpl = {}
    for _ in range(n):
        s = p
        tid, k = struct.unpack_from("<IB", raw, p)
        p += 5 + k * (2 + 36)
        tpl[tid] = raw[s:p]
    nc = u32(raw, p)
    p += 4
    cre = [(u32(raw, p + 8 * i), u32(raw, p + 8 * i + 4)) for i in range(nc)]
    p += 8 * nc
    ns = u32(raw, p)
    p += 4
    spn = raw[p:p + 8 * ns]
    p += 8 * ns
    assert p == len(raw), "CEQP layout changed"
    return tpl, cre, spn


def ceqp_build(tpl, cre, spn):
    return (struct.pack("<I", len(tpl)) + b"".join(tpl.values()) + struct.pack("<I", len(cre))
            + b"".join(struct.pack("<II", a, b) for a, b in cre) + struct.pack("<I", len(spn) // 8) + spn)


def crlv_records(raw):
    return {u32(raw, 4 + 14 * i): raw[4 + 14 * i:4 + 14 * (i + 1)] for i in range(u32(raw))}


def write_pack(path, version, sections):
    offset = 12 + 16 * len(sections)
    table, payload = bytearray(), bytearray()
    for tag, raw in sections.items():
        stored = zlib.compress(raw, 9)
        table += struct.pack("<4sIII", tag.encode("ascii"), offset, len(stored), 1)
        payload += stored
        offset += len(stored)
    with open(path, "wb") as f:
        f.write(MAGIC + struct.pack("<HHI", version, 0, len(sections)) + table + payload)


def main():
    if len(sys.argv) != 4:
        sys.exit(__doc__)
    base_path, cand_path, out_path = sys.argv[1:4]
    tmp = tempfile.mkdtemp(prefix="callwater_")
    mid = os.path.join(tmp, "mid.w3do")
    here = os.path.dirname(os.path.abspath(__file__))
    subprocess.run([sys.executable, os.path.join(here, "merge_quests.py"), base_path, cand_path, mid,
                    "--quests", *map(str, QUESTS)], check=True)
    version, base = read_pack(mid)
    _, cand = read_pack(cand_path)
    report = []

    cb, cc = crea_records(base["CREA"]), crea_records(cand["CREA"])
    miss = [e for e in CREATURES if e not in cc]
    if miss:
        sys.exit(f"not in the candidate's creatures: {miss}")
    add = [e for e in CREATURES if e not in cb]
    if add:
        base["CREA"] = struct.pack("<I", len(cb) + len(add)) + base["CREA"][4:] + b"".join(cc[e] for e in add)
    report.append(f"creatures +{len(add)}")

    ab, ac = cai_records(base["CAI1"]), cai_records(cand["CAI1"])
    add_ai = [e for e in CREATURES if e not in ab and e in ac]
    if add_ai:
        base["CAI1"] = struct.pack("<I", len(ab) + len(add_ai)) + base["CAI1"][4:] + b"".join(ac[e] for e in add_ai)
    report.append(f"AI rows +{len(add_ai)}")

    wb, wc = wayp_records(base["WAYP"]), wayp_records(cand["WAYP"])
    add_w = [k for k in wc if k[0] == 1 and k[1] in CREATURES and k not in wb]
    if add_w:
        base["WAYP"] = struct.pack("<I", len(wb) + len(add_w)) + base["WAYP"][4:] + b"".join(wc[k] for k in add_w)
    report.append(f"paths +{len(add_w)}")

    tb, cb2, sb = ceqp_parse(base["CEQP"])
    tc, cc2, _ = ceqp_parse(cand["CEQP"])
    have_c = {e for e, _ in cb2}
    add_eq = [(e, t) for e, t in cc2 if e in CREATURES and e not in have_c]
    for e, t in add_eq:
        if t in tc and t not in tb:
            tb[t] = tc[t]
    if add_eq:
        base["CEQP"] = ceqp_build(tb, cb2 + add_eq, sb)
    report.append(f"equipment +{len(add_eq)}")

    lb, lc = crlv_records(base["CRLV"]), crlv_records(cand["CRLV"])
    add_l = [e for e in CREATURES if e not in lb and e in lc]
    if add_l:
        base["CRLV"] = struct.pack("<I", len(lb) + len(add_l)) + base["CRLV"][4:] + b"".join(lc[e] for e in add_l)
    report.append(f"levels +{len(add_l)}")

    write_pack(out_path, version, base)
    _, check = read_pack(out_path)
    assert check == base
    print(f"{out_path}: " + ", ".join(report))
    return 0


if __name__ == "__main__":
    sys.exit(main())
