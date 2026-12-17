"""Copy quests (and the creature AI they lean on) from a fresh export into the shipped pack, leaving the rest of it as it is.

The shipped pack was built over time (patched sections, merged maps), so a full re-export is not byte-for-byte the same
world; this takes only what is named:
    python3 merge_quests.py data/offline_ek.w3do candidate.w3do out.w3do --quests 6661 6662 --creatures 13016

* --quests: QST3 records, their SHOK hooks (start / complete scripts, spell casts), QRSP, QREP and QSKL rows, and the
  quest start / end script rows (SCR2) the hooks name, when the pack lacks them.
* --creatures: their EventAI events (EVAI) and the scripts the events run (EVSC, with the generic scripts those start).
* every text a copied script says (BTXT / BTX2), when missing.
A candidate comes from export_world_sql.py over the same dump (see .github/workflows/tram-data.yml)."""
import argparse
import os
import struct
import sys
import zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from export_offline_data import MAGIC, read_pack  # noqa: E402

SCRIPT_ROW = 76   # EVSC / SCR2 rows: u8 kind, u32 id, u32 delay, u16 cmd, 4 x u32, u32, u32, u8, u32, 4 x i32, 4 x f32, u32
EVAI_ROW = 47


def u32(b, p=0):
    return struct.unpack_from("<I", b, p)[0]


def fixed(raw, w, off=0):
    n = u32(raw, off)
    end = off + 4 + n * w
    return [raw[off + 4 + i * w:off + 4 + (i + 1) * w] for i in range(n)], end


def pack_rows(rows):
    return struct.pack("<I", len(rows)) + b"".join(rows)


def quest_records(b):
    """QST3 -> [(id, raw, hooks)]: walks the layout export_world_sql.py writes."""
    p = 4
    out = []

    def take(fmt):
        nonlocal p
        v = struct.unpack_from(fmt, b, p)
        p += struct.calcsize(fmt)
        return v[0] if len(v) == 1 else v

    def skip_s():
        nonlocal p
        p += 2 + struct.unpack_from("<H", b, p)[0]

    for _ in range(u32(b)):
        start = p
        qid = take("<I")
        take("<HHIIB")
        for _ in range(6):
            skip_s()
        k = take("<B")
        p += 4 * k
        take("<I")
        for _ in range(2):
            k = take("<B")
            p += 4 * k
        for _ in range(4):
            take("<IHIH")
            skip_s()
        p += 6 + 6 * 6 + 4 * 6 + 8
        for _ in range(2):
            k = take("<B")
            p += 4 * k
        out.append((qid, b[start:p]))
    assert p == len(b), "QST3 layout changed: update merge_quests.py"
    return out


def text_rows(raw):
    p, out = 4, []
    for _ in range(u32(raw)):
        start = p
        entry = u32(raw, p)
        p += 4
        for _ in range(2):
            p += 2 + struct.unpack_from("<H", raw, p)[0]
        p += 9
        out.append((entry, raw[start:p]))
    assert p == len(raw), "BTXT layout changed"
    return out


def cai_records(raw):
    """CAI1: entry -> its whole record (45 fixed bytes, then a u32 per creature aura)."""
    out, p = {}, 4
    for _ in range(u32(raw)):
        na = raw[p + 44]
        out[u32(raw, p)] = raw[p:p + 45 + 4 * na]
        p += 45 + 4 * na
    return out


def script_refs(row):
    """The generic scripts (kind 1) and texts a script row names."""
    cmd = struct.unpack_from("<H", row, 9)[0]
    longs = struct.unpack_from("<4I", row, 11)
    ints = struct.unpack_from("<4i", row, 40)
    gens = set()
    if cmd == 39:
        gens.update(x for x in longs if x)
    elif cmd == 10 and ints[1] > 0:
        gens.add(ints[1])
    elif cmd in (61, 63, 69):
        gens.update(x for x in (ints[1], ints[3]) if x > 0)
    elif cmd == 68 and longs[0]:
        gens.add(longs[0])
    texts = {x for x in ints if x > 0} if cmd == 0 else set()
    return gens, texts


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("base")
    ap.add_argument("candidate")
    ap.add_argument("out")
    ap.add_argument("--quests", nargs="*", type=int, default=[])
    ap.add_argument("--creatures", nargs="*", type=int, default=[])
    a = ap.parse_args()
    version, base = read_pack(a.base)
    _, cand = read_pack(a.candidate)
    report = []

    # ---- quests
    have = {qid for qid, _ in quest_records(base["QST3"])}
    cq = dict(quest_records(cand["QST3"]))
    want = [q for q in a.quests if q not in have]
    missing = [q for q in want if q not in cq]
    if missing:
        sys.exit(f"not in the candidate: {missing}")
    if want:
        base["QST3"] = struct.pack("<I", u32(base["QST3"]) + len(want)) + base["QST3"][4:] + b"".join(cq[q] for q in want)
    report.append(f"quests +{len(want)}")
    hook_rows_b, hook_end_b = fixed(base["SHOK"], 28)
    hook_rows_c, _ = fixed(cand["SHOK"], 28)
    hooked = {u32(r) for r in hook_rows_b}
    new_hooks = [r for r in hook_rows_c if u32(r) in want and u32(r) not in hooked]
    base["SHOK"] = pack_rows(hook_rows_b + new_hooks) + base["SHOK"][hook_end_b:]
    for tag, w in (("QRSP", 12), ("QREP", 68), ("QSKL", 8)):
        rb, eb = fixed(base[tag], w)
        rc, _ = fixed(cand[tag], w)
        assert eb == len(base[tag]), tag
        seen = {u32(r) for r in rb}
        base[tag] = pack_rows(rb + [r for r in rc if u32(r) in want and u32(r) not in seen])
    texts_needed = set()
    # the quest start / end scripts the new hooks run (SCR2 kinds 4 / 5: quest_start_scripts / quest_end_scripts)
    scr_b, _ = fixed(base["SCR2"], SCRIPT_ROW)
    scr_c, _ = fixed(cand["SCR2"], SCRIPT_ROW)
    have_scr = {(r[0], u32(r, 1)) for r in scr_b}
    add_scr = []
    for h in new_hooks:
        start, complete = u32(h, 4), u32(h, 8)
        for kind, sid in ((4, start), (5, complete)):
            if sid and (kind, sid) not in have_scr:
                rows = [r for r in scr_c if r[0] == kind and u32(r, 1) == sid]
                add_scr += rows
                have_scr.add((kind, sid))
    for r in add_scr:
        texts_needed |= script_refs(r)[1]
    base["SCR2"] = pack_rows(scr_b + add_scr)
    report.append(f"hooks +{len(new_hooks)}, quest scripts +{len(add_scr)}")

    # ---- creature AI
    ev_b, _ = fixed(base["EVAI"], EVAI_ROW)
    ev_c, _ = fixed(cand["EVAI"], EVAI_ROW)
    have_ev = {u32(r) for r in ev_b}
    add_ev = [r for r in ev_c if u32(r, 4) in a.creatures and u32(r) not in have_ev]
    sc_b, _ = fixed(base["EVSC"], SCRIPT_ROW)
    sc_c, _ = fixed(cand["EVSC"], SCRIPT_ROW)
    have_sc = {(r[0], u32(r, 1)) for r in sc_b}
    todo = [(0, x) for r in add_ev for x in struct.unpack_from("<3I", r, 35) if x]
    add_sc = []
    while todo:
        key = todo.pop()
        if key in have_sc:
            continue
        have_sc.add(key)
        rows = [r for r in sc_c if (r[0], u32(r, 1)) == key]
        add_sc += rows
        for r in rows:
            gens, txt = script_refs(r)
            texts_needed |= txt
            todo += [(1, g) for g in gens]
    base["EVAI"] = pack_rows(ev_b + add_ev)
    # the creatures' CAI1 records (AIName = EventAI is what gives them a brain at all)
    cai_b, cai_c = cai_records(base["CAI1"]), cai_records(cand["CAI1"])
    add_cai = {e: r for e, r in cai_c.items() if e in a.creatures and e not in cai_b}
    cai_b.update(add_cai)
    base["CAI1"] = struct.pack("<I", len(cai_b)) + b"".join(cai_b.values())
    base["EVSC"] = pack_rows(sc_b + add_sc)
    report.append(f"EventAI events +{len(add_ev)}, scripts +{len(add_sc)}, AI records +{len(add_cai)}")

    # ---- texts
    have_txt = {e for e, _ in text_rows(base["BTXT"])} | {e for e, _ in text_rows(base["BTX2"])}
    cand_txt = dict(text_rows(cand["BTXT"]))
    cand_txt.update(dict(text_rows(cand["BTX2"])))
    add_txt = [cand_txt[t] for t in sorted(texts_needed - have_txt) if t in cand_txt]
    base["BTX2"] = struct.pack("<I", u32(base["BTX2"]) + len(add_txt)) + base["BTX2"][4:] + b"".join(add_txt)
    report.append(f"texts +{len(add_txt)}")

    # (written like merge_tram.py: every section kept, whatever the exporter's TAGS list knows)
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
    print(f"{a.out}: " + ", ".join(report))
    return 0


if __name__ == "__main__":
    sys.exit(main())
