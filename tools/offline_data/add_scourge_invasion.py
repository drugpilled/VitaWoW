"""Add the Scourge Invasion's attacked-zone camps and instance bosses to an existing world pack, from a vMaNGOS
world dump, without rebuilding the rest of it (docs/PARITY_REMAINING.md section 3 item 10, stages 1 and 5):

* SCIN: the creature and gameobject spawns of game events 90-95 (the six attacked zones: Winterspring, Tanaris,
  Azshara, the Blasted Lands, the Eastern Plaguelands, the Burning Steppes) - the Necropolis objects and their
  health/proxy/relay helpers, the summoning circles (a Necrotic Shard each), the minion finders and the camp
  doodads. The exporter drops these spawns (the event is disabled in the database and hardcoded in the core:
  HardcodedEvents::ScourgeInvasionEvent starts a zone, the script in src/scripts/world/scourge_invasion.cpp runs
  it), so they ride in their own section and net/offline/offline_scourge.cpp materializes a camp only while its
  zone is under attack and the player is near. Event 17's spawns (the low-level invasion minions and the Argent
  Dawn emissaries) are not taken: the six low-level quests are cut and the rest of that set is a later stage.
  Stage 5 adds event 81 ("Boss in instance activation"): Sever (Shadowfang Keep), Lady Falther'ess (Razorfen
  Downs), Revanchion (Dire Maul), Lord Blackwood (Scholomance) and Balzaphon (Stratholme), materialized only in
  their instance for a level 60 character. The event's sixth row (guid 2350, Scorn of the Scarlet Monastery) has
  no creature spawn in the dump, so there is nothing to take for him - upstream has the same hole. The bosses'
  AI rides too: their CAI1 records (with spell list), CSPL spell lists, EventAI events/scripts and equipment
  pairs, the same rows a full export writes (add_creature_ai.py alone would drop the spell lists).
* The creature templates the camps need that the pack lacks (16995 Mouth of Kel'Thuzad, 16398 Necropolis Proxy,
  16386 Necropolis Relay, stage 2's 16230 Cultist Engineer / 16143 Shadow of Doom, and stage 3's city-attack
  16394 Pallid Horror / 16382 Patchwork Terror / 16383 Flameshocker, and stage 5's instance bosses 14682 Sever /
  14686 Lady Falther'ess / 14690 Revanchion / 14695 Lord Blackwood / 14684 Balzaphon; built the way
  add_creatures.py builds
  one) and the gameobject templates of the SCIN objects (the Necropolises, circles, undead fires and skull
  piles). The cultist's gossip menu/option/script, its 8-runes condition, the Necrotic Rune item and the
  Shadow's loot ride in a full export (the engine names the entries); a pack patched only by this script still
  needs those rows from a rebuild if it lacks them. The city attacks need no spawns (HardcodedEvents summons
  the Pallid at a hardcoded spot on a special waypoint path the pack already carries); their CAI1 records
  (template auras) come from add_creature_ai.py --ids 16394 16382 16383.

The spells and broadcast texts the engine casts/says by number come with the existing scripts:
    python3 add_spells.py data/offline_ek.w3do --sql mangos.sql --out data/offline_ek.w3do --ids 27866 27887 27888 27895 28041 28056 28078 28090 28132 28197 28198 28199 28201 28234 28313 28314 28323 28326 28329 28330 28344 28345 28346 28349 28351 28364 28365 28366 28367 28373 28386 28395 28424 28449 28681 28699 29826 31315 7645 7964 8269 8398 12096 12556 14907 15245 16331 16496 16508 16799 16838 17105 17745 20733 21390 21971 22743 28126 28533 11972
    python3 add_texts.py data/offline_ek.w3do --sql mangos.sql --out data/offline_ek.w3do --ids 8436 12112 12243 12318 12325 12326 12327 12328 12329 12330 12331 12342 12343 12420 12421 12422 13121 13122 13123 13124 13125 13126 13163 13164 13165 2384 12429
Idempotent: SCIN is rebuilt whole, templates already in the pack are skipped.
    python3 add_scourge_invasion.py data/offline_ek.w3do --sql mangos.sql --out data/offline_ek.w3do"""
import argparse
import os
import struct
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_world_sql as ews
from export_offline_data import Bin, read_pack, write_pack
from add_creatures import crea_ids
from add_objects import parse_gobj, write_gobj

g, num = ews.g, ews.num
ZONE_EVENTS = (81, 90, 91, 92, 93, 94, 95)   # instance bosses; Winterspring, Tanaris, Azshara, Blasted Lands, E. Plaguelands, Burning Steppes
CREATURES = (16995, 16398, 16386, 16230, 16143, 16394, 16382, 16383,
             14682, 14686, 14690, 14695, 14684)   # Mouth, Proxy, Relay, Cultist, Shadow, Pallid, Patchwork, Flameshocker; Sever, Falther'ess, Revanchion, Blackwood, Balzaphon
BOSSES = (14682, 14686, 14690, 14695, 14684)   # stage 5: the event 81 instance bosses (Scorn 14693 has no spawn in the dump)


def scourge_rows(tables):
    """(event, is_go, map, guid, entry, x, y, z, o, rot) for the attacked zones' spawns, sorted."""
    rows = []
    for ev_table, sp_table, is_go in (("game_event_creature", "creature", 0),
                                      ("game_event_gameobject", "gameobject", 1)):
        spawns = {int(num(g(r, "guid"))): r for r in tables.get(sp_table, [])}
        for r in tables.get(ev_table, []):
            ev = int(num(g(r, "event")))
            if ev not in ZONE_EVENTS:
                continue
            s = spawns.get(int(num(g(r, "guid"))))
            if not s:
                continue
            rot = [num(g(s, f"rotation{i}")) for i in range(4)] if is_go else [0.0] * 4
            rows.append((ev, is_go, int(num(g(s, "map"))), int(num(g(s, "guid"))),
                         int(num(g(s, "id", "entry"))), num(g(s, "position_x")), num(g(s, "position_y")),
                         num(g(s, "position_z")), num(g(s, "orientation")), rot))
    rows.sort(key=lambda r: (r[0], r[1], r[4], r[3]))
    return rows


def build_scin(rows):
    """SCIN: u32 n, n x {u16 event, u8 is_go, u16 map, u32 guid, u32 entry, f32 x, y, z, o, f32 rot[4]}."""
    b = Bin()
    b.u32(len(rows))
    for ev, is_go, map_id, guid, entry, x, y, z, o, rot in rows:
        b.u16(ev); b.u8(is_go); b.u16(map_id); b.u32(guid); b.u32(entry)
        b.f32(x); b.f32(y); b.f32(z); b.f32(o)
        for v in rot:
            b.f32(v)
    return bytes(b.b)


def add_creatures(sec, tables):
    n, have = crea_ids(sec["CREA"])
    rows = {}
    for r in tables.get("creature_template", []):
        e = int(num(g(r, "entry")))
        if int(num(g(r, "patch", default=0))) <= 10 and (e not in rows or
                int(num(g(r, "patch", default=0))) >= int(num(g(rows[e], "patch", default=0)))):
            rows[e] = r
    models = {int(num(g(r, "modelid", "display_id"))): r for r in tables.get("creature_model_info", [])}
    cb = Bin()
    cb.b += sec["CREA"]
    added = []
    for entry in CREATURES:
        if entry in have:
            continue
        t = rows.get(entry)
        if not t:
            print(f"creature {entry}: not in the dump, skipped")
            continue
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
        disp = next(d for d in [int(num(g(t, f"ModelId{i}", f"display_id{i}", f"modelid_{i}")))
                                for i in (1, 2, 3, 4)] if d)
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
    return added


def add_loot_tables(sec, tables):
    """The loot tables CREATURES' templates name that the pack lacks (a money-only creature's table is its own
    entry, as the exporter builds it; pack validation rejects a template naming a missing table)."""
    # CREA -> {entry: loot id} (the walk add_escorts.crea_loot does)
    b, loot_of = sec["CREA"], {}
    p = 4
    for _ in range(struct.unpack_from("<I", b, 0)[0]):
        e = struct.unpack_from("<I", b, p)[0]
        p += 4
        for _ in range(2):
            p += 2 + struct.unpack_from("<H", b, p)[0]
        p += 4 + 2 * 2 + 4 * 4 + 2 * 2 + 4 + 1 + 4 + 1 + 1 + 4 + 4 * 5 + 4 + 1
        loot_of[e] = struct.unpack_from("<I", b, p - 5)[0]
    kept, have, p = [], set(), 4
    for _ in range(struct.unpack_from("<I", sec["LOOT"], 0)[0]):
        start = p
        lid = struct.unpack_from("<I", sec["LOOT"], p)[0]
        p += 14 + 10 * struct.unpack_from("<H", sec["LOOT"], p + 12)[0]
        have.add(lid)
        kept.append(sec["LOOT"][start:p])
    templates = {}
    for r in tables.get("creature_template", []):
        e = int(num(g(r, "entry")))
        if int(num(g(r, "patch", default=0))) <= 10 and (e not in templates or
                int(num(g(r, "patch", default=0))) >= int(num(g(templates[e], "patch", default=0)))):
            templates[e] = r
    items, refs = {}, {}
    for r in tables.get("creature_loot_template", []):
        items.setdefault(int(num(g(r, "entry"))), []).append(r)
    for r in tables.get("reference_loot_template", []):
        refs.setdefault(int(num(g(r, "entry"))), []).append(r)

    def expand(rows):
        """(item, chance %, min, max): reference rows (mincountOrRef < 0) expand one level, their chance-0
        group sharing the parent chance equally (the exporter's rule); conditional and quest-chance rows are
        left out (this patcher has no LCND/quest-drop rows to carry them)."""
        out_rows = []
        for r in rows:
            if int(num(g(r, "patch_min", default=0))) > 10 or int(num(g(r, "patch_max", default=10))) < 10:
                continue
            if int(num(g(r, "condition_id", default=0))):
                continue
            chance = num(g(r, "ChanceOrQuestChance", "chance"))
            if chance < 0:
                continue
            ref = int(num(g(r, "mincountOrRef", "mincount", "min_count", default=1)))
            if ref < 0:
                group = [x for x in refs.get(-ref, [])
                         if not int(num(g(x, "condition_id", default=0)))]
                for x in group:
                    xc = num(g(x, "ChanceOrQuestChance", "chance"))
                    out_rows.append((int(num(g(x, "item"))),
                                     chance * (xc / 100.0 if xc else 1.0 / max(1, len(group))),
                                     max(1, int(num(g(x, "mincountOrRef", default=1)))),
                                     max(1, int(num(g(x, "maxcount", "max_count", default=1))))))
            else:
                out_rows.append((int(num(g(r, "item"))), chance, max(1, ref),
                                 max(1, int(num(g(r, "maxcount", "max_count", default=1))))))
        return out_rows[:96]

    added, out = [], Bin()
    out.u32(0)   # count, patched below
    for raw in kept:
        out.b += raw
    for entry in CREATURES:
        lid = loot_of.get(entry, 0)
        if not lid or lid in have or lid in added:
            continue
        t = templates.get(entry, {})
        rows = expand(items.get(lid, []))
        out.u32(lid)
        out.u32(int(num(g(t, "MinLootGold", "gold_min", "mingold"))))
        out.u32(int(num(g(t, "MaxLootGold", "gold_max", "maxgold"))))
        out.u16(len(rows))
        for item, chance, mn, mx in rows:
            out.u32(item)
            out.u16(min(10000, max(1, int(chance * 100))) if chance > 0 else 0)
            out.u16(mn)
            out.u16(mx)
        added.append(lid)
    struct.pack_into("<I", out.b, 0, len(kept) + len(added))
    sec["LOOT"] = bytes(out.b)
    return added


def add_go_templates(sec, tables, entries):
    templates, spawns, pools, loot, qloot = parse_gobj(sec["GOBJ"])
    rows = {}
    for r in tables.get("gameobject_template", []):
        e = int(num(g(r, "entry")))
        if int(num(g(r, "patch", default=0))) <= 10 and (e not in rows or
                int(num(g(r, "patch", default=0))) >= int(num(g(rows[e], "patch", default=0)))):
            rows[e] = r
    added = []
    for entry in sorted(entries):
        if entry in templates:
            continue
        t = rows.get(entry)
        if not t:
            print(f"gameobject {entry}: not in the dump, skipped")
            continue
        b = Bin()
        b.u32(entry); b.u32(int(num(g(t, "type")))); b.u32(int(num(g(t, "displayId", "display_id"))))
        b.u32(int(num(g(t, "faction")))); b.u32(int(num(g(t, "flags"))))
        b.f32(num(g(t, "size", default=1.0)) or 1.0); b.s(str(g(t, "name", default=""))[:200])
        data = [int(num(g(t, f"data{i}"))) & 0xFFFFFFFF for i in range(24)]
        for v in data:
            b.u32(v)
        b.u8(0); b.u32(int(num(g(t, "mingold")))); b.u32(int(num(g(t, "maxgold"))))
        templates[entry] = dict(raw=bytes(b.b), type=int(num(g(t, "type"))),
                                display=int(num(g(t, "displayId", "display_id"))), data=tuple(data))
        added.append(entry)
    sec["GOBJ"] = write_gobj(templates, spawns, pools, loot, qloot)
    return added


def add_boss_ai(sec, tables):
    """Stage 5: the instance bosses' AI rows (CAI1 with spell list, CSPL lists, EVAI events, EVSC scripts,
    CEQP equipment), appended where the pack lacks them - the rows export_world_sql.build_creature_ai /
    build_equipment write for a creature the engine names. Idempotent."""
    from add_creature_ai import cai_ids, EVAI_SIZE, EVSC_SIZE
    Ii = lambda v: int(num(v))
    templates = {}
    for r in tables.get("creature_template", []):
        e = Ii(g(r, "entry"))
        if Ii(g(r, "patch", default=0)) <= 10 and (e not in templates or
                Ii(g(r, "patch", default=0)) >= Ii(g(templates[e], "patch", default=0))):
            templates[e] = r
    lists = {Ii(g(r, "entry")): r for r in tables.get("creature_spells", [])}
    # CSPL: append the bosses' spell lists the pack lacks
    b, have_lists, p = sec["CSPL"], set(), 4
    for _ in range(struct.unpack_from("<I", b, 0)[0]):
        have_lists.add(struct.unpack_from("<I", b, p)[0])
        p += 5 + b[p + 4] * (4 + 1 + 1 + 4 * 7)
    assert p == len(b), "CSPL parse"
    sb, added_lists = Bin(), []
    sb.b += b
    for e in BOSSES:
        lid = Ii(g(templates.get(e, {}), "spell_list_id", default=0))
        if not lid or lid in have_lists or lid not in lists:
            continue
        r, ent = lists[lid], []
        for i in range(1, 9):
            sid = Ii(g(r, f"spellId_{i}"))
            if sid:
                ent.append((sid, i))
        sb.u32(lid); sb.u8(len(ent))
        for sid, i in ent:
            sb.u32(sid); sb.u8(min(100, Ii(g(r, f"probability_{i}")))); sb.u8(Ii(g(r, f"castTarget_{i}")))
            sb.u32(Ii(g(r, f"targetParam1_{i}"))); sb.u32(Ii(g(r, f"targetParam2_{i}")))
            sb.u32(Ii(g(r, f"castFlags_{i}")))
            for k in ("delayInitialMin", "delayInitialMax", "delayRepeatMin", "delayRepeatMax"):
                sb.u32(Ii(g(r, f"{k}_{i}")) * 1000)   # seconds in the table, milliseconds in the pack
        added_lists.append(lid)
    struct.pack_into("<I", sb.b, 0, struct.unpack_from("<I", b, 0)[0] + len(added_lists))
    sec["CSPL"] = bytes(sb.b)
    # CAI1: append a record per boss the pack lacks, spell list included
    n, have = cai_ids(sec["CAI1"])
    cai, added = Bin(), []
    cai.b += sec["CAI1"]
    for e in BOSSES:
        if e in have or e not in templates:
            continue
        t = templates[e]
        ai = str(g(t, "ai_name", "AIName", default="") or "")
        code = {"EventAI": 1, "NullAI": 2, "CritterAI": 3, "GuardAI": 4, "GuardEventAI": 5,
                "TotemAI": 6}.get(ai, 0)
        auras = [Ii(x) for x in str(g(t, "auras", default="") or "").replace(",", " ").split()]
        lid = Ii(g(t, "spell_list_id", default=0))
        cai.u32(e); cai.u32(lid if lid in lists else 0); cai.u8(code)
        cai.f32(num(g(t, "detection_range", default=20))); cai.f32(num(g(t, "call_for_help_range", default=0)))
        cai.f32(num(g(t, "leash_range", default=0)))
        cai.u8(Ii(g(t, "movement_type", default=0))); cai.u8(Ii(g(t, "civilian", default=0)))
        cai.u32(Ii(g(t, "flags_extra", default=0))); cai.u32(Ii(g(t, "unit_flags", default=0)))
        cai.u32(Ii(g(t, "mechanic_immune_mask", default=0))); cai.u32(Ii(g(t, "school_immune_mask", default=0)))
        cai.u8(Ii(g(t, "regeneration", default=3))); cai.f32(num(g(t, "speed_walk", default=1)))
        cai.u8(min(8, len(auras)))
        for x in auras[:8]:
            cai.u32(x)
        added.append(e)
    struct.pack_into("<I", cai.b, 0, n + len(added))
    sec["CAI1"] = bytes(cai.b)
    # EVAI / EVSC: the bosses' EventAI events and the scripts they run (add_creature_ai.py's rows)
    ev = Bin(); ev.b += sec["EVAI"]
    have_ev = {struct.unpack_from("<I", sec["EVAI"], 4 + EVAI_SIZE * i)[0]
               for i in range(struct.unpack_from("<I", sec["EVAI"], 0)[0])}
    n_ev, script_ids = 0, set()
    for r in tables.get("creature_ai_events", []):
        if Ii(g(r, "creature_id")) not in BOSSES or Ii(g(r, "id")) in have_ev:
            continue
        acts = [Ii(g(r, f"action{k}_script")) for k in (1, 2, 3)]
        script_ids.update(x for x in acts if x)
        ev.u32(Ii(g(r, "id"))); ev.u32(Ii(g(r, "creature_id"))); ev.u32(Ii(g(r, "condition_id")))
        ev.u8(Ii(g(r, "event_type"))); ev.u32(Ii(g(r, "event_inverse_phase_mask")))
        ev.u8(Ii(g(r, "event_chance"))); ev.u8(Ii(g(r, "event_flags")))
        for k in (1, 2, 3, 4):
            ev.i32(Ii(g(r, f"event_param{k}")))
        for x in acts:
            ev.u32(x)
        n_ev += 1
    struct.pack_into("<I", ev.b, 0, struct.unpack_from("<I", sec["EVAI"], 0)[0] + n_ev)
    sec["EVAI"] = bytes(ev.b)
    sc = Bin(); sc.b += sec["EVSC"]
    n_sc = struct.unpack_from("<I", sec["EVSC"], 0)[0]
    have_sc = {(sec["EVSC"][4 + EVSC_SIZE * i],
                struct.unpack_from("<I", sec["EVSC"], 4 + EVSC_SIZE * i + 1)[0]) for i in range(n_sc)}
    add_sc = 0
    for r in tables.get("creature_ai_scripts", []):
        sid = Ii(g(r, "id"))
        if sid not in script_ids or (0, sid) in have_sc:
            continue
        assert Ii(g(r, "command")) != 39, "START_SCRIPT chains are not followed here"
        sc.u8(0); sc.u32(sid); sc.u32(Ii(g(r, "delay"))); sc.u16(Ii(g(r, "command")))
        for k in ("datalong", "datalong2", "datalong3", "datalong4"):
            sc.u32(Ii(g(r, k)))
        sc.u32(Ii(g(r, "target_param1"))); sc.u32(Ii(g(r, "target_param2"))); sc.u8(Ii(g(r, "target_type")))
        sc.u32(Ii(g(r, "data_flags")))
        for k in ("dataint", "dataint2", "dataint3", "dataint4"):
            sc.i32(Ii(g(r, k)))
        for k in ("x", "y", "z", "o"):
            sc.f32(num(g(r, k)))
        sc.u32(Ii(g(r, "condition_id")))
        add_sc += 1
    struct.pack_into("<I", sc.b, 0, n_sc + add_sc)
    sec["EVSC"] = bytes(sc.b)
    # CEQP: Lord Blackwood's / Balzaphon's equipment, surgically (a full add_equipment.py rebuild shrinks
    # CEQP/CEQI against the shipped pack): append missing equipment templates and creature pairs in place
    items = {}
    for r in tables.get("item_template", []):
        e = Ii(g(r, "entry"))
        if Ii(g(r, "patch", default=0)) <= 10 and (e not in items or
                Ii(g(r, "patch", default=0)) >= Ii(g(items[e], "patch", default=0))):
            items[e] = r
    def slot(item):
        r = items.get(item) if item else None
        if not r:
            return (0, 0, 0)
        info0 = ((Ii(g(r, "class")) & 0xFF) | (Ii(g(r, "subclass")) & 0xFF) << 8 |
                 (Ii(g(r, "material")) & 0xFF) << 16 | (Ii(g(r, "inventory_type")) & 0xFF) << 24)
        return (Ii(g(r, "display_id")), info0, Ii(g(r, "sheath")) & 0xFF)
    b = sec["CEQP"]
    p, have_eq = 4, set()
    for _ in range(struct.unpack_from("<I", b, 0)[0]):
        have_eq.add(struct.unpack_from("<I", b, p)[0])
        p += 5 + b[p + 4] * (2 + 3 * 12)
    nc_at = p
    nc = struct.unpack_from("<I", b, p)[0]; p += 4
    have_pair = {struct.unpack_from("<I", b, p + 8 * i)[0] for i in range(nc)}
    pairs_at, rest = p, b[p + 8 * nc:]
    equip_rows = {}
    for r in tables.get("creature_equip_template", []):
        if Ii(g(r, "patch_min", default=0)) <= 10 <= Ii(g(r, "patch_max", default=10)):
            equip_rows.setdefault(Ii(g(r, "entry")), []).append(r)
    want_eq = {e: Ii(g(templates.get(e, {}), "equipment_id", default=0)) for e in BOSSES}
    new_eq = sorted({eq for eq in want_eq.values() if eq and eq not in have_eq and eq in equip_rows})
    new_pairs = sorted((e, eq) for e, eq in want_eq.items() if eq and e not in have_pair)
    if new_eq or new_pairs:
        out = Bin()
        out.u32(struct.unpack_from("<I", b, 0)[0] + len(new_eq))
        out.b += b[4:nc_at]
        for eid in new_eq:
            rows = equip_rows[eid][:255]
            out.u32(eid); out.u8(len(rows))
            for r in rows:
                out.u16(min(0xFFFF, Ii(g(r, "probability", default=1))))
                for k in (1, 2, 3):
                    for v in slot(Ii(g(r, f"item{k}"))):
                        out.u32(v)
        out.u32(nc + len(new_pairs))
        out.b += b[pairs_at:pairs_at + 8 * nc]
        for e, eq in new_pairs:
            out.u32(e); out.u32(eq)
        out.b += rest
        sec["CEQP"] = bytes(out.b)
    return added, added_lists, n_ev, add_sc, new_pairs


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--sql", nargs="+", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    # load_dump drops the disabled events' spawns (drop_event_spawns); SCIN is exactly those rows for 81 + 90-95.
    ews.drop_event_spawns = lambda tables: None
    tables = ews.modernize(ews.load_dump(a.sql))
    rows = scourge_rows(tables)
    raw = open(a.pack, "rb").read()
    compressed = any(struct.unpack_from("<4sIII", raw, 12 + 16 * i)[3] == 1
                     for i in range(struct.unpack_from("<I", raw, 8)[0]))
    _, sec = read_pack(a.pack)
    sec["SCIN"] = build_scin(rows)
    crea = add_creatures(sec, tables)
    loot = add_loot_tables(sec, tables)
    go = add_go_templates(sec, tables, {r[4] for r in rows if r[1]})
    ai = add_boss_ai(sec, tables)
    write_pack(a.out, sec, compress=compressed)
    _, back = read_pack(a.out)
    missing = [k for k in sec if k not in back]
    if missing:
        print("sections lost (not in TAGS):", missing)
        return 1
    assert back["SCIN"] == sec["SCIN"], "SCIN round trip"
    print(f"{a.out}: SCIN {len(rows)} spawns, creature templates +{crea}, loot tables +{loot}, "
          f"gameobject templates +{go}, boss AI (CAI1 +{ai[0]}, CSPL +{ai[1]}, EVAI +{ai[2]}, EVSC +{ai[3]}, "
          f"equipment pairs +{ai[4]})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
