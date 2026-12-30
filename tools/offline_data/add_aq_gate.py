"""Add the Ahn'Qiraj gate events' rows to the shipped world pack, leaving the rest of it as it is.

net/offline/offline_aqgate.cpp runs "A Pawn on the Eternal Board" (8519, started by the Crystalline Tear, completed by
Anachronos' scene) and the Scarab Gong's gate opening ("Bang a Gong!" 8743, already in the pack). They need rows the pack
lacks: quest 8519, the scene's creatures (Anachronos the Ancient, Fandral Staghelm, Kaldorei Infantry, Qiraji Wasp / Drone /
Tank, Anubisath Conqueror, the dragons' trigger, the four dragon-form models), the broadcast texts 10901-10935 and 11427, the
transform / wake / vengeance / molten rain / time stop spells and Merithra's Wake (object 180604).

export_world_sql.py is run twice over the same dump - once as today's exporter (the candidate), once with W3D_NO_AQGATE=1
(the base: the same exporter without those rows and without offline_aqgate.cpp in its engine scans) - and merge_holidays.py
adds to the shipped pack only what the candidate has more. Other workers' pack changes are untouched: the two exports differ
in the gate's rows only. The translations of the new texts (LTXT) are not merged; English is the fallback.

    python3 tools/offline_data/add_aq_gate.py data/offline_ek.w3do --sql /path/to/mangos.sql --out data/offline_ek.w3do [--work DIR]

Running it twice adds nothing the second time."""
import argparse
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
MAPS = "0,1,33,34,36,43,47,48,70,90,109,129,189,209,229,230,249,289,309,349,369,389,409,429,469,509,531,533"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--sql", nargs="+", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--work", default="/tmp/aq_gate_work", help="scratch directory for the two exports")
    ap.add_argument("--maps", default=MAPS)
    a = ap.parse_args()
    os.makedirs(a.work, exist_ok=True)
    base, cand = os.path.join(a.work, "base.w3do"), os.path.join(a.work, "candidate.w3do")
    for out, env_extra in ((base, {"W3D_NO_AQGATE": "1"}), (cand, {})):
        env = dict(os.environ)
        env.pop("W3D_NO_AQGATE", None)
        env.update(env_extra)
        r = subprocess.run([sys.executable, os.path.join(HERE, "export_world_sql.py"), "--sql"] + a.sql + ["--map", a.maps, "--out", out],
                           env=env, stdout=subprocess.DEVNULL)
        if r.returncode != 0:
            sys.exit(f"export to {out} failed ({r.returncode})")
    # (a temporary file first: the pack may be both input and output, and a failed merge must not leave half a pack)
    tmp = a.out + ".aqgate.tmp"
    r = subprocess.run([sys.executable, os.path.join(HERE, "merge_holidays.py"), a.pack, base, cand, tmp, "--ignore", "LTXT"])
    if r.returncode != 0:
        if os.path.exists(tmp):
            os.remove(tmp)
        sys.exit("merge failed; the pack is unchanged")
    os.replace(tmp, a.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
