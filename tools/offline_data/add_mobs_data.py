"""Add what the parity mobs scripts (net/offline/offline_mobs*.cpp) use to an existing world pack, without rebuilding the
rest of it: the broadcast texts (add_texts.py), the spells (add_spells.py), the creature templates the pack lacks
(add_creatures.py) and the object templates only summoned / swapped in (the smoke over the Tainted Keg, the cleansed
Felwood plants) from a fresh export (export_world_sql.py over the same dump).
    python3 add_mobs_data.py data/offline_ek.w3do --cand candidate.w3do --sql mangos.sql --out data/offline_ek.w3do
Every step skips what the pack already has, so running it twice adds nothing."""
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
from add_objects import parse_gobj, write_gobj  # noqa: E402

# quests and quest objects (offline_mobs.cpp)
TEXTS = [2283, 8398, 2704, 3012]
SPELLS = [8593, 3607, 6821, 20786, 20783, 16597, 16596, 16600, 16599, 16601, 16598]
CREATURES = [12921]
OBJECTS = [1730, 178207] + sorted(ews.MOBS_OBJECTS)
# the caravan (offline_mobs_epl.cpp)
TEXTS += [12118]
# engineering toys and novelty pets (offline_mobs_pets.cpp)
TEXTS += [10167]
SPELLS += [4044, 4048, 19809, 4507, 4092, 4043, 13260, 13259, 13168, 23060, 9591, 24207, 23845, 14813, 14823]
OBJECTS += [165578]
# Silithus Field Duty (offline_mobs_silithus.cpp): Larksbane's 25 broadcast texts, the Hunter-Killer, the prisms, the fighters' spells,
# and Krug's nine script_texts (-1780131 .. -1780139: no broadcast text exists for them, they ride under the positive number)
TEXTS += [10762] + list(range(10829, 10834)) + list(range(10836, 10855))
SPELLS += [15588, 25821, 11427, 25815, 17138]
CREATURES += [15620]
SCRIPT_TEXTS = list(range(1780131, 1780140))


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
        cur, nxt = os.path.join(tmp, "a.w3do"), os.path.join(tmp, "b.w3do")
        shutil.copyfile(a.pack, cur)
        run("add_texts.py", cur, "--sql", *a.sql, "--out", nxt, "--ids", *TEXTS)
        shutil.move(nxt, cur)
        run("add_script_texts.py", cur, "--sql", *a.sql, "--out", nxt, "--ids", *SCRIPT_TEXTS)
        shutil.move(nxt, cur)
        run("add_creatures.py", cur, "--sql", *a.sql, "--out", nxt, "--ids", *CREATURES)
        shutil.move(nxt, cur)
        run("add_spells.py", cur, "--sql", *a.sql, "--out", nxt, "--ids", *SPELLS)
        shutil.move(nxt, cur)
        version, base = read_pack(cur)
        _, cand = read_pack(a.cand)
        bt, bs, bp, bl, bq = parse_gobj(base["GOBJ"])
        ct = parse_gobj(cand["GOBJ"])[0]
        new_go = [e for e in OBJECTS if e not in bt and e in ct]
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
        print(f"{a.out}: object templates +{len(new_go)} ({[e for e in OBJECTS if e not in bt]} missing from the candidate)")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
