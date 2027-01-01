"""Give the creatures of named C++ scripts the timed casts extract_boss_scripts.py read from them, in an existing world pack,
without rebuilding the rest of it. The extractor used to key some scripts by the wrong name (an instance file's
`Name = "instance_naxxramas"` block ran on into the next script's GetAI), so the casts of spirit_of_naxxramas_ai (Shadow
Bolt Volley) and mob_qiraji_mindslayer (Mind Flay / Mind Blast / Insanity) never reached their creatures in the shipped pack.
For each creature of the given script names that the pack has, with no spell list and no EventAI, this adds the spell list
export_world_sql.py would have written (CSPL list 0x40000000 + entry, CAI1 spell list id) from boss_scripts.json.
    python3 add_boss_script_casts.py data/offline_ek.w3do --sql mangos.sql --out data/offline_ek.w3do
            [--scripts spirit_of_naxxramas_ai mob_qiraji_mindslayer]
Running it twice writes the same sections. It patches the timed casts only; the scripts' aggro / death lines (EventAI
events and texts) still wait for a full pack rebuild. Spells the engine's own port casts (ews.HANDPORTED_CASTS, e.g. all of
boss_arlokk's) are left out, as the exporter does."""
import argparse
import json
import os
import struct
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_world_sql as ews
from export_offline_data import Bin, read_pack, write_pack
from add_spells import spl2_ids

HERE = os.path.dirname(os.path.abspath(__file__))
# The scripts extract_boss_scripts.py gained with the key fix (PR 427): two Naxxramas ones, then the nine re-keyed ones.
DEFAULT = ["spirit_of_naxxramas_ai", "mob_qiraji_mindslayer", "boss_arlokk", "npc_death_talon", "npc_pallid_horror",
           "npc_reste_mana", "npc_simone_seductress", "npc_solenor", "npc_twilight_corrupter", "npc_watchman_doomgrip",
           "ward_zumrah"]


def parse_cai1(b):
    """-> (records, order): record = [entry, spell list, ai code, rest-bytes]; the rest is kept as it is."""
    n = struct.unpack_from("<I", b, 0)[0]
    p, recs = 4, []
    for _ in range(n):
        e, sl, ai = struct.unpack_from("<IIB", b, p)
        q = p + 9 + 12 + 2 + 4 * 4 + 1 + 4   # detection, help, leash; movement, civilian; four u32; regen; speed
        na = b[q]
        end = q + 1 + 4 * na
        recs.append([e, sl, ai, p, end])
        p = end
    assert p == len(b), "CAI1 parse"
    return recs


def parse_cspl(b):
    n = struct.unpack_from("<I", b, 0)[0]
    p, lists = 4, {}
    for _ in range(n):
        lid, k = struct.unpack_from("<IB", b, p)
        end = p + 5 + k * (4 + 1 + 1 + 4 * 7)
        lists[lid] = bytes(b[p:end])
        p = end
    assert p == len(b), "CSPL parse"
    return lists


def apply(sec, want, boss):
    """Patch sec (CAI1, CSPL, with SPL2 to say which spells the pack has) in place: want = {creature entry: script name}.
    Returns [(entry, script, spells)]. Pure: no files, no database (the tests call it on synthetic and real sections)."""
    _, in_pack = spl2_ids(sec["SPL2"])
    cai = bytearray(sec["CAI1"])
    recs = parse_cai1(cai)
    lists = parse_cspl(sec["CSPL"])
    done = []
    for e, sl, ai, p, end in recs:
        sn = want.get(e)
        if not sn or sn not in boss or ai != 0:
            continue
        lid = 0x40000000 + e
        if sl not in (0, lid):
            continue   # (the database gives it a list of its own)
        hand = ews.HANDPORTED_CASTS.get(sn, ())   # (what the engine's port casts: the exporter leaves those out of the list)
        ent = [x for x in boss[sn]["spells"][:8] if x[0] in in_pack and x[0] not in hand]
        if not ent:
            continue
        lb = Bin()
        lb.u32(lid)
        lb.u8(len(ent))
        for (sid, tgt, imn, imx, rmn, rmx) in ent:
            if rmx <= 0:
                rmn = rmx = 600000   # (cast once: not again this fight)
            lb.u32(sid); lb.u8(100); lb.u8(tgt); lb.u32(0); lb.u32(0); lb.u32(0)
            lb.u32(imn); lb.u32(imx); lb.u32(rmn); lb.u32(rmx)
        lists[lid] = bytes(lb.b)
        struct.pack_into("<I", cai, p + 4, lid)
        done.append((e, sn, len(ent)))
    cb = Bin()
    cb.u32(len(lists))
    for lid in sorted(lists):
        cb.b += lists[lid]
    sec["CAI1"] = bytes(cai)
    sec["CSPL"] = bytes(cb.b)
    return done


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--sql", nargs="+", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--scripts", nargs="*", default=DEFAULT)
    a = ap.parse_args()
    raw = open(a.pack, "rb").read()
    compressed = any(struct.unpack_from("<4sIII", raw, 12 + 16 * i)[3] == 1 for i in range(struct.unpack_from("<I", raw, 8)[0]))
    _, sec = read_pack(a.pack)
    boss = json.load(open(os.path.join(HERE, "boss_scripts.json")))
    ews.WANTED = {"creature_template"}
    tables = ews.load_dump(a.sql)
    want = {}   # entry -> script name
    for r in tables.get("creature_template", []):
        sn = str(ews.g(r, "script_name", default="") or "")
        if sn in a.scripts:
            want[int(ews.g(r, "entry"))] = sn
    done = apply(sec, want, boss)
    write_pack(a.out, sec, compress=compressed)
    _, back = read_pack(a.out)
    assert back["CSPL"] == sec["CSPL"] and back["CAI1"] == sec["CAI1"]
    missing = [k for k in sec if k not in back]
    if missing:
        print("sections lost (not in TAGS):", missing)
        return 1
    print(f"{a.out}: {len(done)} creatures got their script's spell list: {done}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
