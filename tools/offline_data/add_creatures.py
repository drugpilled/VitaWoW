"""Add creature templates (CREA records) to an existing world pack from a vMaNGOS world dump, without rebuilding the rest
of it: the creatures net/offline summons or references by number that the pack lacks, named with --ids (the Felwood "Rescue Jaedenar"
escort's summons are 11141 Spirit of Trey Lightforge and 11018 Arko'narin; add_aq_gate.py names the Anachronos scene's). The record is built
the way export_world_sql.build() builds one (levels, health/armor/damage from creature_classlevelstats through
modernize(), xp, speed, reach/bounding from creature_model_info); loot, equipment, AI and spawns are other sections and
come with their own scripts. A template already in the pack is skipped, so running it twice adds nothing.
    python3 add_creatures.py data/offline_ek.w3do --sql mangos.sql --out data/offline_ek.w3do [--ids 11141 11018]"""
import argparse
import os
import struct
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_world_sql as ews
from export_offline_data import Bin, read_pack, write_pack

DEFAULT_IDS = ()


def crea_ids(b):
    """Entries of a CREA section (and the offset after its last record: the records are variable-length)."""
    n = struct.unpack_from("<I", b, 0)[0]
    p, ids = 4, set()
    for _ in range(n):
        ids.add(struct.unpack_from("<I", b, p)[0])
        p += 4
        for _ in range(2):
            p += 2 + struct.unpack_from("<H", b, p)[0]
        # display, mn/mx, faction, hp, armor, xp, dmin/dmax, atk, pt, power, rank, ctype, npc, scale, speed, aggro, reach,
        # bound, loot, trailing u8
        p += 4 + 2 * 2 + 4 * 4 + 2 * 2 + 4 + 1 + 4 + 1 + 1 + 4 + 4 * 5 + 4 + 1
    return n, ids


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--sql", nargs="+", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--ids", nargs="*", type=int, default=[])
    a = ap.parse_args()
    ews.WANTED = {"creature_template", "creature_classlevelstats", "creature_charm_spells", "creature_model_info"}
    tables = ews.modernize(ews.load_dump(a.sql))
    raw = open(a.pack, "rb").read()
    compressed = any(struct.unpack_from("<4sIII", raw, 12 + 16 * i)[3] == 1 for i in range(struct.unpack_from("<I", raw, 8)[0]))
    _, sec = read_pack(a.pack)
    n, have = crea_ids(sec["CREA"])
    rows = {}
    for r in tables.get("creature_template", []):
        e = int(ews.num(ews.g(r, "entry")))
        if int(ews.num(ews.g(r, "patch", default=0))) <= 10 and (e not in rows or int(ews.num(ews.g(r, "patch", default=0))) >= int(ews.num(ews.g(rows[e], "patch", default=0)))):
            rows[e] = r
    models = {int(ews.num(ews.g(r, "modelid", "display_id"))): r
              for r in tables.get("creature_model_info", [])}
    want = sorted(set(DEFAULT_IDS) | set(a.ids))
    cb = Bin()
    cb.b += sec["CREA"]
    added = []
    for entry in want:
        if entry in have:
            continue
        t = rows.get(entry)
        if not t:
            print(f"creature {entry}: not in the dump, skipped")
            continue
        g, num = ews.g, ews.num
        mn = int(num(g(t, "MinLevel", "level_min", "minlevel", default=1))) or 1
        mx = int(num(g(t, "MaxLevel", "level_max", "maxlevel", default=mn))) or mn
        hp = int(num(g(t, "MinLevelHealth", "health_min", "minhealth")))
        if hp <= 0:
            hp = max(20, mn * 25)
        dm = num(g(t, "DamageMultiplier", "damage_multiplier", default=1.0)) or 1.0
        dmin = int(num(g(t, "MinMeleeDmg", "dmg_min", "mindmg", default=2)) * dm)
        dmax = int(num(g(t, "MaxMeleeDmg", "dmg_max", "maxdmg", default=4)) * dm)
        mana = int(num(g(t, "MinLevelMana", "mana_min", "minmana")))
        rank = int(num(g(t, "Rank", "rank")))
        ctype = int(num(g(t, "CreatureType", "type")))
        faction = int(num(g(t, "Faction", "FactionAlliance", "faction", "faction_a")))
        disp = next(d for d in [int(num(g(t, f"ModelId{i}", f"display_id{i}", f"modelid_{i}"))) for i in (1, 2, 3, 4)] if d)
        mi = models.get(disp, {})
        loot = int(num(g(t, "LootId", "loot_id", "lootid")))
        if not loot and int(num(g(t, "MaxLootGold", "gold_max", "maxgold"))) > 0:
            loot = entry
        scale = num(g(t, "Scale", "scale", default=1.0)) or 1.0
        cb.u32(entry); cb.s(str(g(t, "Name", "name", default=f"Creature {entry}"))[:200])
        cb.s(str(g(t, "SubName", "subname", default="") or "")[:200]); cb.u32(disp)
        cb.u16(mn); cb.u16(mx); cb.u32(faction); cb.u32(max(1, hp)); cb.u32(int(num(g(t, "Armor", "armor"))))
        cb.u32(ews.xp_for(mn, rank, ctype, num(g(t, "ExperienceMultiplier", "xp_multiplier", default=1.0))))
        cb.u16(max(1, min(65535, dmin))); cb.u16(max(1, min(65535, max(dmin, dmax))))
        cb.u32(max(500, int(num(g(t, "MeleeBaseAttackTime", "base_attack_time", "baseattacktime", default=2000)))))
        cb.u8(0); cb.u32(max(0, mana)); cb.u8(min(4, rank)); cb.u8(min(255, ctype))
        cb.u32(int(num(g(t, "NpcFlags", "npc_flags", "npcflag")))); cb.f32(scale)
        cb.f32((num(g(t, "SpeedRun", "speed_run", default=1.14286)) or 1.14286) * 7.0)
        cb.f32(min(45.0, num(g(t, "detection_range", "Detection", default=20.0)) or 20.0) if faction else 0.0)
        cb.f32(num(g(mi, "combat_reach", default=1.5)) or 1.5); cb.f32(num(g(mi, "bounding_radius", default=0.5)) or 0.5)
        cb.u32(loot); cb.u8(0)
        added.append(entry)
    struct.pack_into("<I", cb.b, 0, n + len(added))
    sec["CREA"] = bytes(cb.b)
    write_pack(a.out, sec, compress=compressed)
    _, back = read_pack(a.out)
    assert crea_ids(back["CREA"])[0] == n + len(added), "CREA parse"
    print(f"{a.out}: {len(added)} creature templates added: {added}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
