"""Add A Pawn on the Eternal Board (quest 8519) and its scene to an existing world pack, without rebuilding the rest of it
(offline_kalimdor.cpp ports silithus.cpp's npc_anachronos_the_ancient and the Scarab Gong):

* the quest (QST3, its hooks, rewards) from a fresh export (merge_quests.py --quests 8519),
* the scene's lines (BTX2) from the same export,
* the creature templates the scene summons - Anachronos the Ancient, Fandral Staghelm, the Kaldorei Infantry, the Qiraji
  Wasp / Drone / Tank and the Anubisath Conqueror (add_creatures.py),
* Merithra's Wake (the object template only) and the champion's announcement text,
* the spells the dragons cast (add_spells.py: transforms, Wake, Vengeance, Molten Rain, Time Stop, Prismatic Barrier, Glyph of
  Warding, Call Ancients, Shatter Hammer).
    python3 add_aq_gate.py data/offline_ek.w3do --cand candidate.w3do --sql mangos.sql --out data/offline_ek.w3do
The candidate comes from export_world_sql.py over the same dump (see .github/workflows/tram-data.yml). Every step skips what
the pack already has, so running it twice adds nothing. 9422 (Scouring the Desert) is Silithus's outdoor PvP and is not added."""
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
from add_objects import parse_gobj, write_gobj  # noqa: E402


def run(*args):
    subprocess.run([sys.executable, os.path.join(HERE, args[0])] + [str(a) for a in args[1:]], check=True)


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
        run("merge_quests.py", cur, a.cand, nxt, "--quests", *sorted(ews.AQ_GATE_QUESTS))
        shutil.move(nxt, cur)
        run("add_creatures.py", cur, "--sql", *a.sql, "--out", nxt, "--ids", *sorted(ews.AQ_GATE_CREATURES))
        shutil.move(nxt, cur)
        run("add_spells.py", cur, "--sql", *a.sql, "--out", nxt, "--ids", *sorted(ews.AQ_GATE_SPELLS))
        shutil.move(nxt, cur)
        # the scene's lines (merge_quests copies only what a copied script says)
        version, base = read_pack(cur)
        _, cand = read_pack(a.cand)
        have = {e for e, _ in text_rows(base["BTXT"])} | {e for e, _ in text_rows(base["BTX2"])}
        cand_txt = dict(text_rows(cand["BTXT"]))
        cand_txt.update(dict(text_rows(cand["BTX2"])))
        add = [cand_txt[t] for t in sorted(ews.AQ_GATE_TEXTS - have) if t in cand_txt]
        missing = sorted(t for t in ews.AQ_GATE_TEXTS - have if t not in cand_txt)
        if missing:
            print("texts not in the candidate:", missing)
        base["BTX2"] = struct.pack("<I", u32(base["BTX2"]) + len(add)) + base["BTX2"][4:] + b"".join(add)
        # Merithra's Wake: the object's template only (the scene summons it; there is no spawn)
        bt, bs, bp, bl, bq = parse_gobj(base["GOBJ"])
        ct = parse_gobj(cand["GOBJ"])[0]
        new_go = [e for e in sorted(ews.AQ_GATE_OBJECTS) if e not in bt and e in ct]
        for e in new_go:
            bt[e] = ct[e]
        if new_go:
            base["GOBJ"] = write_gobj(bt, bs, bp, bl, bq)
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
        print(f"{a.out}: texts +{len(add)}, object templates +{len(new_go)}")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
