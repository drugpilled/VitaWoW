"""Add what offline_mobs_wild.cpp uses to an existing world pack, without rebuilding the rest of it: the broadcast texts
(add_texts.py) and the spells (add_spells.py; it also adds what they trigger) of Nagmara's Potion of Love, Rocknot's barrel walk / Phalanx / the bar patrol, Maws' death line and the
Mission: Possible Venture Co. mobs. (The Bay of Storms object template 180670 rides in MOBS_OBJECTS on a rebuild.)
    python3 add_wild_data.py data/offline_ek.w3do --sql mangos.sql --out data/offline_ek.w3do
Every step skips what the pack already has, so running it twice adds nothing."""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
TEXTS = [5000, 5001, 5002, 5003,
         5166, 5167, 5168, 5169, 5172, 5263, 5264, 5265, 5281, 5300, 5389, 5390, 11160]   # + Rocknot/Phalanx/patrol, Maws
SPELLS = [14928, 15064, 10265, 10266, 10267, 10268]


def run(*args):
    subprocess.run([sys.executable, os.path.join(HERE, args[0])] + [str(a) for a in args[1:]], check=True)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--sql", nargs="+", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    tmp = tempfile.mkdtemp()
    try:
        cur, nxt = os.path.join(tmp, "a.w3do"), os.path.join(tmp, "b.w3do")
        shutil.copyfile(a.pack, cur)
        run("add_texts.py", cur, "--sql", *a.sql, "--out", nxt, "--ids", *TEXTS)
        shutil.move(nxt, cur)
        run("add_spells.py", cur, "--sql", *a.sql, "--out", nxt, "--ids", *SPELLS)
        shutil.move(nxt, cur)
        shutil.copyfile(cur, a.out)
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
