"""Add the AI of creatures already in a world pack (CAI1 record, EventAI events, the scripts those run) from a vMaNGOS world
dump, without rebuilding the rest of it. add_creatures.py adds a template only; a creature that comes later through a script
(Cork Gizelton's Kolkar Ambusher / Waylayer) also needs its creature_ai_events. The same rows export_world_sql.build_creature_ai
writes are appended: the creature's CAI1 record (spell list 0 unless the list is in the pack; AI name, ranges, immunities,
regeneration, auras), its events (EVAI) and the creature_ai_scripts those events run (EVSC, kind 0). Anything the pack already has
is skipped, so running it twice adds nothing. Spells the scripts cast are added with add_spells.py --ids (run it first).
    python3 add_creature_ai.py data/offline_ek.w3do --sql mangos.sql --out data/offline_ek.w3do --ids 12976 12977"""
import argparse
import os
import struct
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_world_sql as ews
from export_offline_data import Bin, read_pack, write_pack

CAI_FIXED = 4 + 4 + 1 + 12 + 1 + 1 + 16 + 1 + 4 + 1   # entry .. auras count
EVAI_SIZE = 4 + 4 + 4 + 1 + 4 + 1 + 1 + 16 + 12
EVSC_SIZE = 1 + 4 + 4 + 2 + 16 + 4 + 4 + 1 + 4 + 16 + 16 + 4


def cai_ids(b):
    n = struct.unpack_from("<I", b, 0)[0]
    p, ids = 4, set()
    for _ in range(n):
        ids.add(struct.unpack_from("<I", b, p)[0])
        p += CAI_FIXED + 4 * b[p + CAI_FIXED - 1]
    assert p == len(b), "CAI1 parse"
    return n, ids


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--sql", nargs="+", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--ids", nargs="*", type=int, default=[])
    a = ap.parse_args()
    ews.WANTED = {"creature_template", "creature_ai_events", "creature_ai_scripts", "creature_classlevelstats", "creature_charm_spells", "creature_model_info"}
    tables = ews.modernize(ews.load_dump(a.sql))
    I, F, g = ews.num, ews.num, ews.g
    Ii = lambda v: int(I(v))
    raw = open(a.pack, "rb").read()
    compressed = any(struct.unpack_from("<4sIII", raw, 12 + 16 * i)[3] == 1 for i in range(struct.unpack_from("<I", raw, 8)[0]))
    _, sec = read_pack(a.pack)
    n, have = cai_ids(sec["CAI1"])
    tmpl = {}
    for r in tables.get("creature_template", []):
        e = Ii(g(r, "entry"))
        if Ii(g(r, "patch", default=0)) <= 10 and (e not in tmpl or Ii(g(r, "patch", default=0)) >= Ii(g(tmpl[e], "patch", default=0))):
            tmpl[e] = r
    want = [e for e in sorted(set(a.ids)) if e in tmpl]
    cai = Bin()
    cai.b += sec["CAI1"]
    added = []
    for e in want:
        if e in have:
            continue
        t = tmpl[e]
        ai = str(g(t, "ai_name", "AIName", default="") or "")
        code = {"EventAI": 1, "NullAI": 2, "CritterAI": 3, "GuardAI": 4, "GuardEventAI": 5, "TotemAI": 6}.get(ai, 0)
        auras = [Ii(x) for x in str(g(t, "auras", default="") or "").replace(",", " ").split()]
        cai.u32(e); cai.u32(0); cai.u8(code)   # (no spell list: the lists are other CSPL rows)
        cai.f32(F(g(t, "detection_range", default=20))); cai.f32(F(g(t, "call_for_help_range", default=0)))
        cai.f32(F(g(t, "leash_range", default=0)))
        cai.u8(Ii(g(t, "movement_type", default=0))); cai.u8(Ii(g(t, "civilian", default=0)))
        cai.u32(Ii(g(t, "flags_extra", default=0))); cai.u32(Ii(g(t, "unit_flags", default=0)))
        cai.u32(Ii(g(t, "mechanic_immune_mask", default=0))); cai.u32(Ii(g(t, "school_immune_mask", default=0)))
        cai.u8(Ii(g(t, "regeneration", default=3))); cai.f32(F(g(t, "speed_walk", default=1)))
        cai.u8(min(8, len(auras)))
        for x in auras[:8]:
            cai.u32(x)
        added.append(e)
    struct.pack_into("<I", cai.b, 0, n + len(added))
    sec["CAI1"] = bytes(cai.b)
    # events
    ev = Bin()
    ev.b += sec["EVAI"]
    have_ev = {struct.unpack_from("<I", sec["EVAI"], 4 + EVAI_SIZE * i)[0] for i in range(struct.unpack_from("<I", sec["EVAI"], 0)[0])}
    assert 4 + EVAI_SIZE * len(have_ev) <= len(sec["EVAI"])
    n_ev, script_ids = 0, set()
    for r in tables.get("creature_ai_events", []):
        if Ii(g(r, "creature_id")) not in want or Ii(g(r, "id")) in have_ev:
            continue
        acts = [Ii(g(r, f"action{k}_script")) for k in (1, 2, 3)]
        script_ids.update(x for x in acts if x)
        ev.u32(Ii(g(r, "id"))); ev.u32(Ii(g(r, "creature_id"))); ev.u32(Ii(g(r, "condition_id")))
        ev.u8(Ii(g(r, "event_type"))); ev.u32(Ii(g(r, "event_inverse_phase_mask"))); ev.u8(Ii(g(r, "event_chance")))
        ev.u8(Ii(g(r, "event_flags")))
        for k in (1, 2, 3, 4):
            ev.i32(Ii(g(r, f"event_param{k}")))
        for x in acts:
            ev.u32(x)
        n_ev += 1
    struct.pack_into("<I", ev.b, 0, struct.unpack_from("<I", sec["EVAI"], 0)[0] + n_ev)
    sec["EVAI"] = bytes(ev.b)
    # scripts (creature_ai_scripts only: START_SCRIPT chains are not followed here)
    sc = Bin()
    sc.b += sec["EVSC"]
    n_sc = struct.unpack_from("<I", sec["EVSC"], 0)[0]
    have_sc = {(sec["EVSC"][4 + EVSC_SIZE * i], struct.unpack_from("<I", sec["EVSC"], 4 + EVSC_SIZE * i + 1)[0]) for i in range(n_sc)}
    add_sc = 0
    for r in tables.get("creature_ai_scripts", []):
        sid = Ii(g(r, "id"))
        if sid not in script_ids or (0, sid) in have_sc:
            continue
        cmd = Ii(g(r, "command"))
        assert cmd != 39, "START_SCRIPT chains are not followed here"
        sc.u8(0); sc.u32(sid); sc.u32(Ii(g(r, "delay"))); sc.u16(cmd)
        for k in ("datalong", "datalong2", "datalong3", "datalong4"):
            sc.u32(Ii(g(r, k)))
        sc.u32(Ii(g(r, "target_param1"))); sc.u32(Ii(g(r, "target_param2"))); sc.u8(Ii(g(r, "target_type")))
        sc.u32(Ii(g(r, "data_flags")))
        for k in ("dataint", "dataint2", "dataint3", "dataint4"):
            sc.i32(Ii(g(r, k)))
        for k in ("x", "y", "z", "o"):
            sc.f32(F(g(r, k)))
        sc.u32(Ii(g(r, "condition_id")))
        add_sc += 1
    struct.pack_into("<I", sc.b, 0, n_sc + add_sc)
    sec["EVSC"] = bytes(sc.b)
    write_pack(a.out, sec, compress=compressed)
    _, back = read_pack(a.out)
    assert cai_ids(back["CAI1"])[0] == n + len(added)
    print(f"{a.out}: {len(added)} CAI1 records {added}, {n_ev} events, {add_sc} script rows")
    return 0


if __name__ == "__main__":
    sys.exit(main())
