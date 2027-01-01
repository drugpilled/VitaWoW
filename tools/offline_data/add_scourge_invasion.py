"""Add the Scourge Invasion's spawns to an existing world pack, from a vMaNGOS world dump, without
rebuilding the rest of it (docs/PARITY_REMAINING.md section 3 item 10, stages 1, 4 and 6):

* SCIN: the creature and gameobject spawns of game events 90-95 (the six attacked zones: Winterspring, Tanaris,
  Azshara, the Blasted Lands, the Eastern Plaguelands, the Burning Steppes) - the Necropolis objects and their
  health/proxy/relay helpers, the summoning circles (a Necrotic Shard each), the minion finders and the camp
  doodads - plus the Argent Dawn: event 17's quest set (the emissaries/messenger, the recruiters and scouts,
  the Keeper of the Rolls, Commander Helleran, the crystal lieutenants and the quartermaster/outfitter; the
  rest of event 17 is the cut low-level quests' set), the victory-tier champions of events
  96/97/98 and event 99's quartermasters/outfitters and banners. The exporter drops these spawns (the event
  is disabled in the database and hardcoded in the core: HardcodedEvents::ScourgeInvasionEvent starts a zone,
  the script in src/scripts/world/scourge_invasion.cpp runs it), so they ride in their own section and
  net/offline/offline_scourge.cpp materializes a camp only while its zone is under attack and the player is
  near, and an Argent spawn only while its tier stands.
* The creature templates those spawns need that the pack lacks (16995 Mouth of Kel'Thuzad, 16398 Necropolis
  Proxy, 16386 Necropolis Relay, stage 2's 16230 Cultist Engineer / 16143 Shadow of Doom, stage 3's
  city-attack 16394 Pallid Horror / 16382 Patchwork Terror / 16383 Flameshocker, stage 4's Argent Dawn
  16285 / 16359 / 16384 / 16395 / 16433 / 16434 / 16435 / 16436 / 16786 / 16787 and stage 6's quest set
  16241 / 16255 / 16281 / 16361 / 16478 / 16494; built the way
  add_creatures.py builds one) and the gameobject templates of the SCIN objects (the Necropolises, circles,
  undead fires, skull piles, Argent Dawn banners). The cultist's gossip menu/option/script, its 8-runes
  condition, the Necrotic Rune item and the Shadow's loot ride in a full export (the engine names the
  entries); a pack patched only by this script still needs those rows from a rebuild if it lacks them. The
  city attacks need no spawns (HardcodedEvents summons the Pallid at a hardcoded spot on a special waypoint
  path the pack already carries); their CAI1 records (template auras) come from add_creature_ai.py.
* GOSP (stage 4): the champions' gossip menu 7230 (its rows, options and menu-of entries) and the npc_text
  rows of the emissary gossip tree and that menu, appended if the pack lacks them. Their gossip scripts
  (72301-72303, the Mark of the Dawn casts), conditions (7200-7202) and spells/items already ride in a full
  export (SCR2/COND carry every script/condition); their CEQP equipment rows are merged in below, and
  CAI1 records come from add_creature_ai.py --ids 16241 16255 16281 16285 16359 16361 16384 16395 16433
  16434 16435 16436 16478 16494 16786 16787.
* The event quests (stage 6): QST3 records for the 24 quests in QUESTS below, their QRXP rows and QMAL
  reward letters (the Keeper's letter after 9154, the thank-you letters after the front-line letters), and
  the front-line letter drops on the Flameshocker's loot table (the camp minions' tables already carry
  them; the Flameshocker's was truncated at the exporter's cap before these quests were admitted, so a
  rebuild keeps them as quest items). Their items, reputation rows (QREP carries every quest) and the
  letters' start_quest rows already ride in a full export. Quest 9303 has no quest_template row in the
  dump and 9319 is Midsummer's, so neither is here.

The spells and broadcast texts the engine casts/says by number come with the existing scripts:
    python3 add_spells.py data/offline_ek.w3do --sql mangos.sql --out data/offline_ek.w3do --ids 27866 27887 27888 27895 28041 28056 28078 28090 28132 28197 28198 28199 28201 28234 28313 28314 28319 28320 28321 28323 28326 28329 28330 28344 28345 28346 28349 28351 28364 28365 28366 28367 28373 28386 28395 28424 28449 28681 28699 29826 30088 30089 30090 31315
    python3 add_texts.py data/offline_ek.w3do --sql mangos.sql --out data/offline_ek.w3do --ids 8436 12109 12112 12176 12180 12198 12199 12200 12201 12202 12203 12204 12205 12206 12207 12209 12243 12299 12300 12301 12302 12318 12325 12326 12327 12328 12329 12330 12331 12342 12343 12398 12399 12402 12403 12420 12421 12422 12434 12435 12474 12475 12476 12477 12478 13121 13122 13123 13124 13125 13126 13163 13164 13165
Idempotent: SCIN is rebuilt whole, templates and GOSP rows already in the pack are skipped.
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
from merge_quests import quest_records

g, num = ews.g, ews.num
ZONE_EVENTS = (90, 91, 92, 93, 94, 95)   # Winterspring, Tanaris, Azshara, Blasted Lands, E. Plaguelands, Burning Steppes
ARGENT_EVENTS = (96, 97, 98, 99)         # 50 / 100 / 150 victories, invasions done (HandleDefendedZones)
# event 17's Argent Dawn quest set (the rest of 17 is the cut low-level quests' set): emissary, messenger,
# recruiter, scout, Keeper of the Rolls, Commander Helleran, Lieutenants Orrin/Rukag, quartermaster, outfitter
EVENT17 = (16241, 16255, 16281, 16285, 16359, 16361, 16478, 16494, 16786, 16787)
CREATURES = (16995, 16398, 16386, 16230, 16143, 16394, 16382, 16383,   # Mouth, Proxy, Relay, Cultist, Shadow, Pallid, Patchwork, Flameshocker
             16285, 16359, 16384, 16395, 16433, 16434, 16435, 16436, 16786, 16787,   # stage 4's Argent Dawn
             16241, 16255, 16281, 16361, 16478, 16494)   # stage 6's quest givers/enders
# stage 6: the event quests (zone -368 plus the quartermasters'/outfitters' rune turn-ins)
QUESTS = (9085, 9094, 9153, 9154, 9247, 9292, 9295, 9299, 9300, 9301, 9302, 9304, 9310, 9317, 9318,
          9320, 9321, 9333, 9334, 9335, 9336, 9337, 9341, 9343)
LETTER_ITEMS = (22970, 22972, 22973, 22974, 22975, 22977)   # the front-line letters the minions drop (1%)
CHAMPIONS = (16384, 16395, 16433, 16434, 16435, 16436)   # gossip menu 7230
NPC_TEXTS = (8434, 8471, 8480, 8481, 8482, 8483, 8484, 8486, 8525, 8526, 8527, 8551, 8554, 8555, 8573, 8593, 8594)


def scourge_rows(tables):
    """(event, is_go, map, guid, entry, x, y, z, o, rot) for the attacked zones' and Argent spawns, sorted."""
    rows = []
    for ev_table, sp_table, is_go in (("game_event_creature", "creature", 0),
                                      ("game_event_gameobject", "gameobject", 1)):
        spawns = {int(num(g(r, "guid"))): r for r in tables.get(sp_table, [])}
        for r in tables.get(ev_table, []):
            ev = int(num(g(r, "event")))
            if ev not in ZONE_EVENTS + ARGENT_EVENTS + (17,):
                continue
            s = spawns.get(int(num(g(r, "guid"))))
            if not s or (ev == 17 and int(num(g(s, "id", "entry"))) not in EVENT17):
                continue
            rot = [num(g(s, f"rotation{i}")) for i in range(4)] if is_go else [0.0] * 4
            rows.append((ev, is_go, int(num(g(s, "map"))), int(num(g(s, "guid"))),
                         int(num(g(s, "id", "entry"))), num(g(s, "position_x")), num(g(s, "position_y")),
                         num(g(s, "position_z")), num(g(s, "orientation")), rot))
    rows.sort(key=lambda r: (r[0], r[1], r[4], r[3]))
    return rows


def build_scin(rows):
    """SCIN: u32 n, n x {u16 event, u8 is_go, u8 map, u32 guid, u32 entry, f32 x, y, z, o, f32 rot[4]}."""
    b = Bin()
    b.u32(len(rows))
    for ev, is_go, map_id, guid, entry, x, y, z, o, rot in rows:
        b.u16(ev); b.u8(is_go); b.u8(map_id); b.u32(guid); b.u32(entry)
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


def add_gossip(sec, tables):
    """GOSP: append the champions' menu 7230 and the emissary npc_texts the pack lacks (stage 4), in the
    exporter's layout: menu-of pairs, menu rows, options, npc_texts, then the optional npc_gossip tail
    (kept byte for byte). Returns what was added."""
    b = sec["GOSP"]
    p = 0

    def u32():
        nonlocal p
        v = struct.unpack_from("<I", b, p)[0]
        p += 4
        return v

    def take(n):
        nonlocal p
        raw = b[p:p + n]
        p += n
        return raw

    def take_str():
        n = struct.unpack_from("<H", b, p)[0]
        return take(2 + n)

    menu_of = []
    for _ in range(u32()):
        menu_of.append((u32(), u32()))
    menu_rows = []
    for _ in range(u32()):
        menu_rows.append((u32(), u32(), u32(), u32()))
    options = []
    for _ in range(u32()):
        start = p
        menu, oid = u32(), u32()
        take(1); take_str(); take(4 + 4 + 4 + 4 + 1 + 4); take_str(); take(4)
        options.append((menu, oid, b[start:p]))
    npc_texts = []
    for _ in range(u32()):
        start = p
        tid = u32()
        take(8 * 8)
        npc_texts.append((tid, b[start:p]))
    tail = b[p:]   # the npc_gossip block, if the pack carries one
    added = []
    have_menu_of = {e for e, _ in menu_of}
    for e in CHAMPIONS:
        if e not in have_menu_of:
            menu_of.append((e, 7230))
            added.append(f"menu-of {e}")
    if not any(m == 7230 for m, *_ in menu_rows):
        for r in tables.get("gossip_menu", []):
            if int(num(g(r, "entry"))) == 7230:
                menu_rows.append((7230, int(num(g(r, "text_id"))), int(num(g(r, "script_id"))),
                                  int(num(g(r, "condition_id")))))
                added.append("menu 7230 row")
    if not any(m == 7230 for m, *_ in options):
        for r in sorted((r for r in tables.get("gossip_menu_option", [])
                         if int(num(g(r, "menu_id"))) == 7230), key=lambda r: int(num(g(r, "id")))):
            o = Bin()
            o.u32(7230); o.u32(int(num(g(r, "id")))); o.u8(int(num(g(r, "option_icon"))))
            o.s(str(g(r, "option_text", default="") or "")[:250]); o.u32(int(num(g(r, "option_id"))))
            o.u32(int(num(g(r, "npc_option_npcflag")))); o.i32(int(num(g(r, "action_menu_id"))))
            o.u32(int(num(g(r, "action_script_id")))); o.u8(int(num(g(r, "box_coded"))))
            o.u32(int(num(g(r, "box_money")))); o.s(str(g(r, "box_text", default="") or "")[:250])
            o.u32(int(num(g(r, "condition_id"))))
            options.append((7230, int(num(g(r, "id"))), bytes(o.b)))
            added.append("menu 7230 option")
    have_texts = {t for t, _ in npc_texts}
    rows = {int(num(g(r, "ID"))): r for r in tables.get("npc_text", [])}
    for tid in NPC_TEXTS:
        if tid in have_texts or tid not in rows:
            continue
        r = rows[tid]
        t = Bin()
        t.u32(tid)
        for k in range(8):
            t.u32(int(num(g(r, f"BroadcastTextID{k}"))))
            t.f32(num(g(r, f"Probability{k}")))
        npc_texts.append((tid, bytes(t.b)))
        added.append(f"npc_text {tid}")
    out = Bin()
    out.u32(len(menu_of))
    for e, m in menu_of:
        out.u32(e); out.u32(m)
    out.u32(len(menu_rows))
    for row in menu_rows:
        for v in row:
            out.u32(v)
    out.u32(len(options))
    for _, _, raw in options:
        out.b += raw
    out.u32(len(npc_texts))
    for _, raw in npc_texts:
        out.b += raw
    out.b += tail
    sec["GOSP"] = bytes(out.b)
    return added


def quest_record(q, prev, givers, enders):
    """One QST3 record, laid out as export_world_sql.py writes them for a kept quest."""
    b = Bin()
    special = int(num(g(q, "SpecialFlags")))
    b.u32(int(num(g(q, "entry"))))
    b.u16(max(1, int(num(g(q, "QuestLevel")))))
    b.u16(int(num(g(q, "MinLevel"))))
    b.u32(int(num(g(q, "RequiredRaces"))))
    b.u32(int(num(g(q, "RequiredClasses"))))
    b.u8((1 if special & 1 else 0) | (2 if special & 2 else 0))
    reward = str(g(q, "OfferRewardText", default="") or "")
    for text in (str(g(q, "Title", default="")), str(g(q, "Details", default="")),
                 str(g(q, "Objectives", default="")), str(g(q, "RequestItemsText", default="")),
                 reward, str(g(q, "EndText", default=""))):
        ews.long_s(b, text)
    b.u8(len(prev))
    for v in prev:
        b.i32(v)
    b.u32(int(num(g(q, "NextQuestInChain"))))
    for entries in (givers, enders):
        b.u8(len(entries))
        for e in entries:
            b.u32(e)
    for i in (1, 2, 3, 4):
        c, n = int(num(g(q, f"ReqCreatureOrGOId{i}"))), int(num(g(q, f"ReqCreatureOrGOCount{i}")))
        if c < 0 and n:
            b.u32(0x80000000 | -c); b.u16(min(n, 63))
        elif c and n:
            b.u32(c); b.u16(min(n, 63))
        else:
            b.u32(0); b.u16(0)
        it, ic = int(num(g(q, f"ReqItemId{i}"))), int(num(g(q, f"ReqItemCount{i}")))
        b.u32(it if it and ic else 0); b.u16(min(ic, 65535) if it and ic else 0)
        b.s(str(g(q, f"ObjectiveText{i}", default="") or ""))
    b.u32(int(num(g(q, "SrcItemId")))); b.u16(int(num(g(q, "SrcItemCount"))))
    for k in ("RewChoiceItemId", "RewItemId"):
        for i in range(1, 7 if k == "RewChoiceItemId" else 5):
            b.u32(int(num(g(q, f"{k}{i}")))); b.u16(int(num(g(q, f"{k.replace('Id', 'Count')}{i}"))))
    b.i32(int(num(g(q, "RewOrReqMoney"))))
    b.u32(int(num(g(q, "RewMoneyMaxLevel"))))
    b.u8(0); b.u8(0)   # object givers / enders: none of these quests has any
    return bytes(b.b)


def add_quests(sec, tables):
    """Stage 6: the event quests' QST3 records, QRXP rows and QMAL reward letters, appended if absent,
    plus the front-line letters on the Flameshocker's loot table. Returns what was added."""
    added = []
    qrows = ews.newest_patch(tables.get("quest_template", []), ("entry",))
    next_of = {}
    for qid, q in qrows.items():
        nq = int(num(g(q, "NextQuestId")))
        if nq:
            next_of.setdefault(abs(nq), []).append(qid if nq > 0 else -qid)
    def relations(table, qid):
        return sorted({int(num(g(r, "id"))) for r in tables.get(table, [])
                       if int(num(g(r, "quest"))) == qid})[:16]
    have = {qid for qid, _ in quest_records(sec["QST3"])}
    want = [qid for qid in QUESTS if qid not in have]
    for qid in want:
        if qid not in qrows:
            print(f"quest {qid}: not in the dump, skipped")
            continue
        q = qrows[qid]
        prev = ([int(num(g(q, "PrevQuestId")))] if int(num(g(q, "PrevQuestId"))) else []) + next_of.get(qid, [])
        sec["QST3"] = (struct.pack("<I", struct.unpack_from("<I", sec["QST3"], 0)[0] + 1) + sec["QST3"][4:] +
                       quest_record(q, prev[:8], relations("creature_questrelation", qid),
                                    relations("creature_involvedrelation", qid)))
        added.append(f"quest {qid}")
    # QRXP: the experience rows a full export writes for every quest with RewXP
    xp_rows = [struct.unpack_from("<II", sec["QRXP"], 4 + 8 * i)
               for i in range(struct.unpack_from("<I", sec["QRXP"], 0)[0])]
    for qid in QUESTS:
        xp = int(num(g(qrows.get(qid, {}), "RewXP", default=0)))
        if xp and qid not in {r[0] for r in xp_rows}:
            xp_rows.append((qid, xp))
            added.append(f"QRXP {qid}")
    sec["QRXP"] = struct.pack("<I", len(xp_rows)) + b"".join(struct.pack("<II", *r) for r in xp_rows)
    # QMAL: u32 n {quest, template, delay, money}, u32 n templates {template, u8 n, items}
    b = sec["QMAL"]
    n = struct.unpack_from("<I", b, 0)[0]
    mail = [struct.unpack_from("<IIII", b, 4 + 16 * i) for i in range(n)]
    p = 4 + 16 * n
    templates = {}
    template_count = struct.unpack_from("<I", b, p)[0]
    p += 4
    for _ in range(template_count):
        start = p
        tpl = struct.unpack_from("<I", b, p)[0]
        p += 5 + 9 * b[p + 4]
        templates[tpl] = b[start:p]
    assert p == len(b), "QMAL layout changed: update add_scourge_invasion.py"
    mail_loot = {}
    for r in tables.get("mail_loot_template", []):
        mail_loot.setdefault(int(num(g(r, "entry"))), []).append(r)
    for qid in QUESTS:
        q = qrows.get(qid, {})
        tpl = int(num(g(q, "RewMailTemplateId", default=0)))
        if not tpl:
            continue
        if qid not in {m[0] for m in mail}:
            mail.append((qid, tpl, max(0, int(num(g(q, "RewMailDelaySecs", default=0)))),
                         max(0, int(num(g(q, "RewMailMoney", default=0))))))
            added.append(f"QMAL {qid}")
        if tpl not in templates:
            rows = [r for r in mail_loot.get(tpl, [])
                    if int(num(g(r, "patch_min", default=0))) <= 10 <= int(num(g(r, "patch_max", default=10)))]
            t = Bin()
            t.u32(tpl); t.u8(min(8, len(rows)))
            for r in rows[:8]:
                t.u32(int(num(g(r, "item"))))
                t.u16(max(1, min(10000, int(round(num(g(r, "ChanceOrQuestChance")) * 100)))))
                t.u8(min(255, max(1, int(num(g(r, "mincountOrRef", default=1))))))
                t.u8(min(255, max(1, int(num(g(r, "maxcount", default=1))))))
                t.u8(0)
            templates[tpl] = bytes(t.b)
            added.append(f"mail template {tpl}")
    out = Bin()
    out.u32(len(mail))
    for m in mail:
        for v in m:
            out.u32(v)
    out.u32(len(templates))
    for raw in templates.values():   # pack order first, new templates appended
        out.b += raw
    sec["QMAL"] = bytes(out.b)
    # the Flameshocker's loot table: the front-line letters at their dumped 1% (the camp minions carry them)
    kept, p = [], 4
    for _ in range(struct.unpack_from("<I", sec["LOOT"], 0)[0]):
        start = p
        lid = struct.unpack_from("<I", sec["LOOT"], p)[0]
        count = struct.unpack_from("<H", sec["LOOT"], p + 12)[0]
        p += 14 + 10 * count
        raw = sec["LOOT"][start:p]
        if lid == 16383:
            have_items = {struct.unpack_from("<I", raw, 14 + 10 * i)[0] for i in range(count)}
            extra = [it for it in LETTER_ITEMS if it not in have_items]
            if extra:
                raw = (raw[:12] + struct.pack("<H", count + len(extra)) + raw[14:] +
                       b"".join(struct.pack("<IHHH", it, 100, 1, 1) for it in extra))
                added.append(f"Flameshocker letters +{len(extra)}")
        kept.append(raw)
    sec["LOOT"] = struct.pack("<I", len(kept)) + b"".join(kept)
    return added


def add_equipment(sec, tables):
    """CEQP rows for this script's creatures only (their weapons), merged into the pack's section byte
    for byte elsewhere - a whole-section rebuild (add_equipment.py) also rewrites unrelated rows the
    shipped pack carries from an older dump. Returns what was added."""
    def parse(b):
        p, templates = 4, {}
        for _ in range(struct.unpack_from("<I", b, 0)[0]):
            start = p
            eid = struct.unpack_from("<I", b, p)[0]
            p += 5 + 38 * b[p + 4]
            templates[eid] = b[start:p]
        by_creature = {}
        count = struct.unpack_from("<I", b, p)[0]
        p += 4
        for _ in range(count):
            e, eq = struct.unpack_from("<II", b, p)
            p += 8
            by_creature[e] = eq
        return templates, by_creature, b[p:]   # the by-spawn tail, kept as it is
    templates, by_creature, tail = parse(sec["CEQP"])
    fresh = {}
    ews.build_equipment(tables, set(CREATURES), set(), fresh, {})
    fresh_templates, fresh_by_creature, _ = parse(fresh["CEQP"])
    added = []
    for e in CREATURES:
        eq = fresh_by_creature.get(e)
        if not eq:
            continue
        if eq not in templates and eq in fresh_templates:
            templates[eq] = fresh_templates[eq]
            added.append(f"equipment {eq}")
        if e not in by_creature:
            by_creature[e] = eq
            added.append(f"equipment-of {e}")
    out = Bin()
    out.u32(len(templates))
    for raw in templates.values():
        out.b += raw
    out.u32(len(by_creature))
    for e, eq in by_creature.items():
        out.u32(e); out.u32(eq)
    out.b += tail
    sec["CEQP"] = bytes(out.b)
    return added


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--sql", nargs="+", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    # load_dump drops the disabled events' spawns (drop_event_spawns); SCIN is exactly those rows.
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
    gossip = add_gossip(sec, tables)
    quests = add_quests(sec, tables)
    equipment = add_equipment(sec, tables)
    write_pack(a.out, sec, compress=compressed)
    _, back = read_pack(a.out)
    missing = [k for k in sec if k not in back]
    if missing:
        print("sections lost (not in TAGS):", missing)
        return 1
    assert back["SCIN"] == sec["SCIN"], "SCIN round trip"
    assert back["GOSP"] == sec["GOSP"], "GOSP round trip"
    print(f"{a.out}: SCIN {len(rows)} spawns, creature templates +{crea}, loot tables +{loot}, "
          f"gameobject templates +{go}, gossip +{gossip}, quests +{quests}, equipment +{equipment}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
