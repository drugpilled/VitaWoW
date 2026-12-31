"""Add what the four ported escorts need to an existing world pack, without rebuilding the rest of it (offline_escorts.cpp ports
arathi_highlands.cpp npc_shakes_o_breen, felwood.cpp npc_captured_arkonarin, desolace.cpp npc_cork_gizelton / npc_rigger_gizelton and
mulgore.cpp npc_plains_vision):

* Gizelton Caravan (quest 5943, Rigger Gizelton gives it, Smeed Scrabblescrew takes it in), from a fresh export (merge_quests.py)
  - vMaNGOS has both relations; the exporter dropped the quest because Rigger is only ever summoned by Cork's script,
* the creature templates the scripts summon that the pack lacks - Rigger Gizelton and the Kolkar Ambusher / Waylayer (add_creatures.py),
* the spells Arko'narin casts - Strength of Arko'narin, Mortal Strike, Cleave - and Inducing Vision (add_spells.py),
* the escort rows: the Plains Vision's path (ESCT, no quest), and the waypoint actions of Arko'narin's escort (ESC2: the lines, the run,
  the Strength spell; her summons and her aggro lines are the engine's), from the same export,
* the lines the scripts say (BTX2) when the pack lacks them.
    python3 add_escorts.py data/offline_ek.w3do --cand candidate.w3do --sql mangos.sql --out data/offline_ek.w3do
The candidate comes from export_world_sql.py over the same dump (see .github/workflows/tram-data.yml). Every step skips what the pack
already has, so running it twice adds nothing."""
import argparse
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import zlib
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import export_world_sql as ews  # noqa: E402
from export_offline_data import MAGIC, read_pack  # noqa: E402
from merge_quests import text_rows, u32  # noqa: E402

QUESTS = [5943]
CREATURES = [2983, 11018, 11141, 9862, 11626, 12976, 12977]
SPELLS = [18163, 16856, 15496, 4981]
ESC2_ENTRIES = [11016]   # Captured Arko'narin (Shakes and Cork have no waypoint actions)
VISION = 2983


def run(*args):
    subprocess.run([sys.executable, os.path.join(HERE, args[0])] + [str(a) for a in args[1:]], check=True)


def crea_loot(b):
    """CREA -> {entry: loot table id} (the same walk add_creatures.crea_ids does; the last five bytes of a record are loot + u8)."""
    n = struct.unpack_from("<I", b, 0)[0]
    p, out = 4, {}
    for _ in range(n):
        e = struct.unpack_from("<I", b, p)[0]
        p += 4
        for _ in range(2):
            p += 2 + struct.unpack_from("<H", b, p)[0]
        p += 4 + 2 * 2 + 4 * 4 + 2 * 2 + 4 + 1 + 4 + 1 + 1 + 4 + 4 * 5 + 4 + 1
        out[e] = struct.unpack_from("<I", b, p - 5)[0]
    return out


def loot_tables(b):
    """LOOT -> {id: raw table}."""
    p, out = 4, {}
    for _ in range(u32(b)):
        start = p
        lid = u32(b, p)
        n = struct.unpack_from("<H", b, p + 12)[0]
        p += 14 + 10 * n
        out[lid] = b[start:p]
    assert p == len(b), "LOOT layout changed"
    return out


def esct_rows(b):
    """ESCT -> {entry: [raw records]} (an entry with several quests has several)."""
    p, out = 4, {}
    for _ in range(u32(b)):
        start = p
        e = u32(b, p)
        k = struct.unpack_from("<H", b, p + 12)[0]
        p += 14 + 16 * k
        out.setdefault(e, []).append(b[start:p])
    assert p == len(b), "ESCT layout changed"
    return out


def esc2_rows(b):
    """ESC2 -> {entry: raw record}."""
    p, out = 4, {}
    for _ in range(u32(b)):
        start = p
        e = u32(b, p)
        p += 5
        p += 2 + 4 * struct.unpack_from("<H", b, p)[0]
        for _ in range(2):
            p += 1 + 4 * b[p]
        p += 2 + (4 + 1 + 4 + 16) * struct.unpack_from("<H", b, p)[0]
        out[e] = b[start:p]
    assert p == len(b), "ESC2 layout changed"
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--cand", required=True)
    ap.add_argument("--sql", nargs="+", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    tmp = tempfile.mkdtemp()
    try:
        cur = os.path.join(tmp, "a.w3do")
        nxt = os.path.join(tmp, "b.w3do")
        shutil.copyfile(a.pack, cur)
        run("merge_quests.py", cur, a.cand, nxt, "--quests", *QUESTS)
        shutil.move(nxt, cur)
        run("add_creatures.py", cur, "--sql", *a.sql, "--out", nxt, "--ids", *CREATURES)
        shutil.move(nxt, cur)
        run("add_spells.py", cur, "--sql", *a.sql, "--out", nxt, "--ids", *SPELLS)
        shutil.move(nxt, cur)
        version, base = read_pack(cur)
        _, cand = read_pack(a.cand)
        report = []
        # ---- ESCT: the Plains Vision's path
        brows, crows = esct_rows(base["ESCT"]), esct_rows(cand["ESCT"])
        if VISION not in brows and VISION in crows:
            base["ESCT"] = struct.pack("<I", u32(base["ESCT"]) + len(crows[VISION])) + base["ESCT"][4:] + b"".join(crows[VISION])
            report.append("Plains Vision path +1")
        # ---- ESC2: Arko'narin's waypoint actions (replacing what an older export wrote)
        b2, c2 = esc2_rows(base["ESC2"]), esc2_rows(cand["ESC2"])
        changed = 0
        for e in ESC2_ENTRIES:
            if e in c2 and b2.get(e) != c2[e]:
                b2[e] = c2[e]
                changed += 1
        if changed:
            base["ESC2"] = struct.pack("<I", len(b2)) + b"".join(b2[e] for e in sorted(b2))
            report.append(f"escort actions {changed}")
        # ---- the loot tables of the creatures just added (the Kolkar of the ambush drop what they drop in vMaNGOS)
        bl, cl = loot_tables(base["LOOT"]), loot_tables(cand["LOOT"])
        need = {l for e, l in crea_loot(base["CREA"]).items() if e in CREATURES and l and l not in bl}
        got = [cl[l] for l in sorted(need) if l in cl]
        if got:
            base["LOOT"] = struct.pack("<I", len(bl) + len(got)) + base["LOOT"][4:] + b"".join(got)
            report.append(f"loot tables +{len(got)}")
        if need - set(cl):
            print("loot tables not in the candidate:", sorted(need - set(cl)))
        # ---- the scripts' lines
        have = {e for e, _ in text_rows(base["BTXT"])} | {e for e, _ in text_rows(base["BTX2"])}
        cand_txt = dict(text_rows(cand["BTXT"]))
        cand_txt.update(dict(text_rows(cand["BTX2"])))
        want = ews.ESCORT_PORT_TEXTS | {t for e in ESC2_ENTRIES if e in c2 for t in escort_texts(c2[e])}
        add = [cand_txt[t] for t in sorted(want - have) if t in cand_txt]
        missing = sorted(t for t in want - have if t not in cand_txt)
        if missing:
            print("texts not in the candidate:", missing)
        base["BTX2"] = struct.pack("<I", u32(base["BTX2"]) + len(add)) + base["BTX2"][4:] + b"".join(add)
        report.append(f"texts +{len(add)}")
        # ---- the quest's experience (QRXP), if the pack has none for it yet
        xp = {struct.unpack_from("<II", base["QRXP"], 4 + 8 * i)[0]: struct.unpack_from("<II", base["QRXP"], 4 + 8 * i)[1] for i in range(u32(base["QRXP"]))}
        cxp = {struct.unpack_from("<II", cand["QRXP"], 4 + 8 * i)[0]: struct.unpack_from("<II", cand["QRXP"], 4 + 8 * i)[1] for i in range(u32(cand["QRXP"]))}
        for q in QUESTS:
            if q not in xp and q in cxp:
                xp[q] = cxp[q]
        base["QRXP"] = struct.pack("<I", len(xp)) + b"".join(struct.pack("<II", q, v) for q, v in sorted(xp.items()))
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
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    return 0


def escort_texts(row):
    """The line ids an ESC2 record says (start, aggro and 'say' actions)."""
    p = 4 + 1
    p += 2 + 4 * struct.unpack_from("<H", row, p)[0]
    out = set()
    for _ in range(2):
        n = row[p]
        out.update(struct.unpack_from("<I", row, p + 1 + 4 * i)[0] for i in range(n))
        p += 1 + 4 * n
    na = struct.unpack_from("<H", row, p)[0]
    p += 2
    for i in range(na):
        point, kind, val = struct.unpack_from("<IBI", row, p + 25 * i)
        if kind == 1:
            out.add(val)
    return out


if __name__ == "__main__":
    sys.exit(main())
