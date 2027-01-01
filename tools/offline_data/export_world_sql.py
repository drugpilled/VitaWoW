#!/usr/bin/env python3
"""WoWVita: a whole-continent offline world pack (.w3do) from a full CMaNGOS / vMaNGOS world database dump.

The upstream exporter (export_offline_data.py) reads small INSERT files with column lists. A full dump
(mysqldump: CREATE TABLE + one extended INSERT per line, no column list, often .sql.gz) is read here instead,
with the CMaNGOS classic-db and vMaNGOS column names. What it adds over the sample:

* every visible creature spawn of the map (no tile clipping needed: the client's spawn grid keeps only the
  creatures around the player in memory),
* creature stats, XP by level, loot with reference tables and money,
* hostility from the converter's factions.txt (FactionTemplate.dbc): red creatures attack, yellow ones only
  fight back (HOST pairs with bit 31 set, see net/offline/offline_core.hpp).

Spells, companions and the start point stay those of the sample (the offline core implements a documented
spell subset only).

    python3 export_world_sql.py --sql ClassicDB_1_12_1.sql.gz --factions factions.txt --map 0 --out offline.w3do
"""
import argparse
import json
import gzip
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_offline_data as _eod  # noqa: E402
import localized_text as _ltxt  # noqa: E402  (the LTXT section: offline texts in other languages)
from export_offline_data import (Bin, build_sample, read_pack, split_sql_values,  # noqa: E402
                                 validate_sections, write_pack, write_report)

_eod.TAGS = tuple(_eod.TAGS) + ("QRSP", "EXBX", "TAVN", "ISET", "LGRP", "CRLV", "PETX", "PETL", "PETC", "VEND", "QST2", "QLOT", "GOBJ", "QST3", "SPL2", "SCHN", "TRNR", "PSTA", "PCRE", "ITM2", "AGIR", "MAPS", "SAFF", "SPRC", "SKLA", "SKL2", "STOT", "SKIN", "FISH", "TAXI", "STPS", "TRAN", "MNTD", "TPTR", "CAI1", "SPWX", "CSPL", "EVAI", "EVSC", "BTXT", "WAYP", "CGRP", "CLNK", "CADD", "FTPL", "FACT", "OKRP", "RSPL", "QREP", "IREP", "ATTP", "MAPT", "GYZN", "ATQR", "SCR2", "COND", "WPS2", "GOSP", "BTX2", "SHOK", "ESCT", "ITM3", "ENCH", "QMAL", "ESC2", "HOOK", "MAP2", "DOOR", "PTRN", "SPWH", "CHSP", "PICK", "FGEN", "QSKL", "SSTG", "CSTF", "CSPR", "RPRP", "PAUR", "THRT", "CLST", "CMUL", "PGTX", "CEQP", "CEQI", "SPDS", "QRXP", "VND2", "GEVT", "IRSP", "WPWD", "AHC1", "CADI", "SPGR", "IRTG", "PNGN", "LCND", "QGRT", "RSVN", "ATRG", "BTSN", "WTHR", "TGRT", "GPOI", "INHB", "COLH", "VNDK", "IRNK", "GORQ", "GPL2", "GOSN", "SCIN")   # pack7: BTSN/WTHR were built but unlisted, so write_pack dropped them   # WoWVita's sections (older readers skip unknown tags)

WANTED = {"creature_template", "creature_equip_template", "creature", "creature_loot_template", "reference_loot_template",
          "item_template", "creature_model_info", "creature_spawn_entry", "npc_vendor", "npc_vendor_template",
          "quest_template", "creature_questrelation", "creature_involvedrelation",
          "gameobject", "gameobject_template", "gameobject_loot_template", "gameobject_questrelation",
          "gameobject_involvedrelation", "pool_gameobject", "pool_template", "gameobject_requirement",
          # vMaNGOS names of the same things
          "creature_display_info_addon", "pool_gameobject_template",
          # WoWVita step 2 (vMaNGOS): spells, ranks, trainers, character stats and start data, factions
          "spell_template", "spell_chain", "npc_trainer", "npc_trainer_template", "player_levelstats",
          "player_classlevelstats", "player_xp_for_level", "playercreateinfo", "playercreateinfo_spell",
          "playercreateinfo_item", "playercreateinfo_action", "skill_line_ability", "creature_spells", "faction_template",
          "player_crit_per_agility", "player_dodge_per_agility", "pet_spell_data", "pet_levelstats", "petcreateinfo_spell",
          # WoWVita step 3: talents' spell modifiers, procs, the skills spells give
          "spell_affect", "spell_proc_event", "spell_group", "spell_group_stack_rules", "spell_elixir",
          # WoWVita step 4: professions
          "skinning_loot_template", "pickpocketing_loot_template", "fishing_loot_template", "skill_fishing_base_level",
          # WoWVita step 5: travel
          "taxi_nodes", "spell_target_position", "transports", "taxi_path_transitions", "page_text",
          # WoWVita step 6: creature AI
          "creature_ai_events", "creature_ai_scripts", "creature_movement", "creature_movement_template",
          "creature_groups", "creature_linking", "creature_addon", "broadcast_text", "generic_scripts",
          # WoWVita step 7: reputation, mail, dungeons
          "faction", "creature_onkill_reputation", "reputation_spillover_template", "mail_loot_template",
          "areatrigger_teleport", "areatrigger_template", "map_template", "game_graveyard_zone",
          "areatrigger_involvedrelation", "game_weather",
          # parity sweep 4: exploration XP, the inns (rested XP)
          "exploration_basexp", "areatrigger_tavern",
          # batch B: the database scripts (events, gossip, quest start / end, spells, objects, waypoints), escorts,
          # gossip menus, conditions
          "event_scripts", "gossip_scripts", "quest_start_scripts", "quest_end_scripts", "spell_scripts",
          "gameobject_scripts", "creature_movement_scripts", "creature_movement_special", "script_waypoint",
          "script_escort_data", "gossip_menu", "gossip_menu_option", "npc_text", "npc_gossip", "conditions", "points_of_interest",
          # batch C: what items hold (clams, sacks, lockboxes) and what disenchanting gives
          "item_loot_template", "disenchant_loot_template", "spell_enchant_charges", "spell_proc_item_enchant", "item_enchantment_template", "spell_pet_auras", "spell_threat", "item_required_target", "pet_name_generation",
          # batch G: the C++ scripts' area triggers
          "scripted_areatrigger", "areatrigger_scripts",
          # the 2026 vMaNGOS schema (modernize): creature stats by class and level, the charm spells
          "creature_classlevelstats", "creature_charm_spells",
          # TARGET_UNIT_SCRIPT_NEAR_CASTER (38) / GAMEOBJECT_ (40) / LOCATION_ (46): who a spell can be aimed at
          "spell_script_target",
          # holidays (Winter Veil, Hallow's End, Lunar Festival ...): scheduled offline from the console's clock, see build_events
          "game_event", "game_event_creature", "game_event_gameobject", "game_event_quest", "game_event_creature_data",
          # offline languages (LTXT): the locales_* tables, wherever the dump has them
          "locales_quest", "locales_creature", "locales_item", "locales_npc_text", "locales_gameobject",
          "locales_page_text", "locales_gossip_menu_option", "locales_quest_greeting", "locales_broadcast_text",
          "quest_greeting", "npc_trainer_greeting", "reserved_name"}   # pack7/8: greetings, reserved names, areatrigger scripts

# batch B: the database script tables after creature_ai_scripts (0) and generic_scripts (1), by their kind in SCR2
SCRIPT_TABLES = ("event_scripts", "gossip_scripts", "quest_start_scripts", "quest_end_scripts", "spell_scripts",
                 "gameobject_scripts", "creature_movement_scripts")

# bundle rebuild: database scripts the engine hand-ports itself; packing them too double-runs the event
HANDPORTED_DB_SCRIPTS = {
    32930, 32931, 32932, 32933,   # BFD Fire of Aku'mai waves (offline_kalimdor_dungeons.cpp kBfdWaves)
    799801, 799802, 799803, 799804, 799805, 799806, 799807, 799808, 799809, 799810,
    # Blastmaster Emi Shortfuse / Grubbis (offline_ek_dungeons.cpp tickGrubbis hand-runs the walk,
    # packs, charges and cave-ins; upstream's DB-script map-event version double-runs and fails it)
}

HERBS = {"Peacebloom", "Silverleaf", "Earthroot", "Mageroyal", "Briarthorn", "Swiftthistle", "Stranglekelp", "Bruiseweed",
         "Wild Steelbloom", "Grave Moss", "Kingsblood", "Liferoot", "Fadeleaf", "Goldthorn", "Khadgar's Whisker",
         "Wintersbite", "Firebloom", "Purple Lotus", "Arthas' Tears", "Sungrass", "Blindweed", "Ghost Mushroom",
         "Gromsblood", "Golden Sansam", "Dreamfoil", "Mountain Silversage", "Plaguebloom", "Icecap", "Black Lotus",
         "Bloodthistle"}
GO_TYPES = {0, 1, 2, 3, 5, 6, 7, 8, 9, 10, 11, 13, 18, 19, 20, 22, 23, 25}   # door, button, quest giver, chest, generic, trap, chair, spell focus,
                                                      # text, goober, transport, camera, ritual, mailbox, auction house, spellcaster,
                                                      # meeting stone, fishing hole
# pack5 (T5): the spellcaster (22) was the one omitted type the runtime already handles end to end
# (offline_objects.cpp case 22: partyOnly, charges) - only summoned ones rode along as templates, so a
# spawned one (the Portal to Inner Maraudon 178404) never appeared. The rest stay out, on purpose:
# binder 4 / map object 14 / guardpost 21 have no vMaNGOS Use case and unknown spawn volume (map
# objects may duplicate the TRAN transports); areadamage 12 needs its periodic-damage tick first;
# mo_transport 15 is the moving-transport system, not a static spawn; duel arbiter 16 / fishing node 17
# are summoned-only and their templates already ride along; flagstand 24 / flagdrop 26 are battleground
# flags; mini-game 27 / lottery 28 are unused in 1.12; capture point 29 / aura generator 30 need the
# world-PvP event runtime. Admitting any of those is a bundle/runtime item, not a format-compatible fix.
GO_NO_MODEL = {6}   # (server-only traps have no model: spawned all the same, the client is never told)
# remainders 55: Onyxia's Whelp Spawner (176510) is a model-less generic whose
# spawns the no-model filter dropped entirely - the template rode along, zero
# spawns did, so the egg pits could never hatch (instance_onyxia_lair casts
# Summon Whelp 17646 from each spawner). Keep its spawns; format-compatible.
GO_NO_MODEL_SPAWNS = {176510}
# pack5: spell effects whose misc value is a creature template that must ride along. 73 SUMMON_POSSESSED
# (the Eye of Kilrogg 4277 - the runtime eye path needs its template) and 74 SUMMON_TOTEM (the slotless
# totem: Ward of Zum'rah 7785, Ward of Zanzil, Healing Ward, Atal'ai Skeleton Totem, Battle Chicken,
# Battle Standards) were missing, so those templates never reached the pack. 85 summons a player, 93 is
# EffectUnused upstream and 109 revives the caster's own pet: none names a template.
SUMMON_EFFECTS = {28, 41, 42, 56, 73, 74, 87, 88, 89, 90, 97, 112}
# pack5 (P1): the pet skill lines (SkillLineAbility skill_id): the seventeen families, 231, and the
# general pet line 270. A pet spell on one of these lines belongs in PTRN even at 0 training points -
# petCanLearn reads the line, and dropping the row made every pet able to learn it.
PET_SKILL_LINES = {203, 208, 209, 210, 211, 212, 213, 214, 215, 217, 218, 231, 236, 251, 270, 653, 654, 655, 656}


# Kalimdor audit: C++ gossip scripts the 2021 database still names but the vMaNGOS core no longer has (moved to newer
# database rows): the option that completes the quest (their story pages are not reproduced - in-house)
# Kalimdor dungeons: timed casts the engine's hand port does itself, with their conditions (offline_kalimdor_dungeons.cpp)
HANDPORTED_CASTS = {"boss_nefarian": (22539, 22686, 22687, 20691, 23364, 22992),
                    "boss_victor_nefarius": (17507, 22663),   # remainders 44: extracted lists double-ran hand rotations
                    "mob_giant_eye_tentacle": (26134,),   # remainders 44: double-cast beside hand timer
                    "boss_mr_smite": (6432,), "boss_dathrohan_balnazzar": (17288,), "boss_moam": (25684, 15550, 18941, 25754),   # (remainders 37: Drain Mana script effect never drained; stone froze nothing) "boss_buru": (1834, 20512, 24721, 96, 25640), "boss_ayamiss": (25725, 25749, 25748, 3391, 25852), "boss_marli": (24084,), "boss_ironaya": (8374, 10101, 11876),
                    "boss_magister_kalendris": (17146, 22919, 17287, 7645),   # (remainders 31: Mind Blast's repeat is stance-dependent, Dominate Mind skips his victim)
                    "boss_kromcrush": (22859, 19134, 22857),   # (remainders 47: cleave/shout timers, Retaliation and the Reaver call are the engine port's)
                    "boss_guards": (10101, 15749, 14516, 11972, 8269),   # (remainders 47: charge/bash/strike/knock-away/enrage, engine port)
                    "boss_plugger_spazzring": (8994, 13338, 13787, 12742, 12739),   # (the extracted repeats were wrong: Shadow Bolt every 1 s, Demon Armor in combat)
                    "boss_archaedas": (6524, 10252, 10258),   # (Ground Tremor + the two awakens: the engine port casts them; the extracted copies doubled)
                    "boss_landslide": (21808,),   # (Summon Shardlings only under 50 %: the engine port gates it; the extracted copy fired on the pull)
                    "boss_zevrim": (22651,),   # (Sacrifice never on a pet: the engine port picks; the extracted copy could)
                    "boss_immol_thar": (8269,),   # (Enrage plus Trample/Bite/Eye/Portal: the engine port runs the rotation; only Enrage was extracted)
                    "boss_ossirian": (25195, 25188, 25189),   # (Curse of Tongues / War Stomp / Enveloping Winds: CAST_OK timers + held threat, engine port)
                    "boss_prince_tortheldrin": (22920, 20537, 22995, 8876, 15589),   # (Arcane Blast threat wipe, Counterspell, Summon, Thrash, Whirlwind: engine port)
                    "celebras_the_cursed": (21807, 12747, 21968),   # (Wrath random target, Roots, Corrupt Forces self-interrupt: engine port)
                    "boss_alzzin_the_wildshaper": (22128, 22691, 22661, 10101, 22689, 19319, 7948, 22662),   # (remainders 29: the extracted list merged all three forms; the port gates by form)
                    "boss_tendris_warpwood": (22994,),   # (remainders 29: Enchevetrement only after the invocation pull-in)
                    "boss_king_gordok": (16727, 15708, 15572, 22886),   # (remainders 29: Sunder rests at five stacks, the charge skips his victim)
                    "boss_arcanist_doan": (13323, 8988, 9433),   # (remainders 32: bubble/detonate + timers waiting in the bubble, engine port)
                    "boss_houndmaster_loksey": (6742,),   # (remainders 32: the hound summon on the pull was missing, engine port)
                    "boss_high_inquisitor_fairbanks": (8282, 15090, 12096, 12039, 11647, 8399),   # (remainders 32: his database list is a different set, stripped at runtime; engine port)
                    "boss_doctor_theolen_krastinov": (16509, 18103, 8269),   # (remainders 33: Frenzy only under 26 %, Backhand wipes threat, engine port)
                    "boss_instructor_malicia": (17831, 11672, 10917, 10929, 9889),   # (remainders 33: her heals come in bursts of three, engine port)
                    "boss_huhuran": (26180, 26050, 26053),   # (remainders 34: Frenzy/Berserk were missing, Wyvern stops in the berserk; engine port)
                    "boss_sartura": (25174, 26083, 27680, 26527),   # (remainders 34: whirlwind phase + aggro resets; engine port)
                    "mob_sartura_royal_guard": (19813, 26038),   # (remainders 34: same, per guard; engine port)
                    "boss_venoxis": (23858, 23859, 23860, 23895, 23979, 23861, 3391, 23862, 23865, 23849, 8269),   # (remainders 34: the extracted list merged both phases; engine port)
                    "boss_jeklik": (24408, 6605, 23918, 23919, 12097, 23952, 23954, 23953, 16098),   # (remainders 35: both forms merged in extraction, engine port)
                    "boss_mandokir": (24408, 19134, 13736, 16856, 24318, 24314, 24315),   # (remainders 35: Watch/Charge/Fear chain, engine port)
                    "boss_renataki": (3391, 8269, 24337, 24649, 24698),   # (remainders 35: vanish/Ambush rotation, engine port)
                    "boss_arlokk": (24212, 15582, 24210, 3391, 24213, 12540, 15589, 24190),   # (remainders 36: troll/panther phases + vanish; engine port)
                    "boss_hakkar": (24324, 24328, 24327, 27680, 24687, 24688, 24686, 24689, 24690),   # (remainders 36: Aspects gated on living priests, Arlokk's was missing; engine port)
                    "boss_jindo": (24262, 24309, 17172, 24306, 24308, 24466),   # (remainders 36: totems/shades/banish placed by the engine port)
                    "boss_gahzranka": (16099, 22421, 24326),   # (remainders 37: extracted list doubled the hand-run rotation)
                    "boss_kurinnaxx": (26524, 26527),   # (remainders 37: Sand Trap script no-op + Enrage emote, engine port)
                    "boss_golemagg": (19798, 20553),   # (remainders 38: Earthquake only under 10 %, Trust on the ragers; engine port)
                    "boss_broodlord": (23847, 18670),   # (remainders 38: the removed Mortal Strike copy, Knock Away's threat cut; engine port)
                    "boss_garr": (20482,),   # (remainders 39: the eruption trigger picks a Firesworn, not the victim; engine port)
                    "boss_baron_geddon": (19695, 20478),   # (remainders 39: Inferno's pulses and the Armageddon latch; engine port)
                    "boss_shazzrah": (19713, 23138),   # (remainders 39: Curse aura-not-present, Gate blink/threat reset; engine port)
                    "boss_lucifron": (19702, 19703, 19460),   # (remainders 40: EventMap retry rules, Shadow Shock spent on a failed cast; engine port)
                    "boss_sulfuron": (19779,),   # (remainders 40: Inspire buffs a random friendly + himself, not his victim; engine port)
                    "boss_razorgore": (19632, 24375, 23023, 22425),   # (remainders 43: phase-2 rotation hand-run; extracted copy double-cast, incl. in phase 1)
                    "boss_vaelastrasz": (23513,),   # (remainders 43: Essence hand-cast once; extracted copy re-fired it)
                    "boss_firemaw": (23339,),   # (remainders 41: Wing Buffet's threat cut; engine port)
                    "boss_ebonroc": (23339, 23340),   # (remainders 41: Wing Buffet threat cut, Shadow aura-not-present; engine port)
                    "boss_flamegor": (23339, 23342),   # (remainders 41: Wing Buffet threat cut, Frenzy emote; engine port)
                    "mob_flesh_hunter": (25371, 25373, 25383, 25378, 3391),   # (remainders 45: Consume only drains the consumed; engine port)
                    "boss_tuubid": (25471,),   # (remainders 45: Attack Order marks a random attacker, old mark cleared; engine port)
                    "mob_qiraji_gladiator": (25164,),   # (remainders 45: Vengeance when a partner dies; engine port)
                    "npc_gurubashi_berserker": (11130, 15588, 16508, 8269),   # (remainders 51: knockback/fear threat resets + enrage, engine port)
                    "npc_hakkari_doctor": (24053, 17289),   # (remainders 51: farthest-target casts, frogs + voodoo spirit, engine port)
                    "boss_ragnaros": (20565, 20566, 21154, 20568),   # (remainders 42: Magma Blast melee gate, Might mana target, Wrath threat reset, no timed Emerge; engine port)
                    "npc_reste_mana": (14514, 15659), "npc_residual_montruosity": (13748, 22940),
                    "npc_gordok_brute": (6253, 18072, 22572, 15615),   # (remainders 49: DM scripted trash rotations hand-run; their database lists are stripped at runtime)
                    "mob_cryptguards": (28991, 28969, 26350, 28747)}   # (remainders 52: Web/Acid Spit/Cleave/Enrage hand-run in offline_naxx.cpp; the extracted copies double-cast)
QUESTLESS_ESCORTS = {"npc_disciple_of_naralex", "npc_stitches", "watcher_selkin",
                     "npc_dughal_stormwing", "npc_marshal_reginald_windsor", "npc_tobias_seecher",   # EK BRD and Kalimdor scripted escorts
                     "npc_plains_vision"}   # Mulgore: the vision Inducing Vision calls walks its path alone (offline_escorts.cpp)
# The four escorts offline_escorts.cpp ports by hand (Shakes O'Breen, Captured Arko'narin, Cork Gizelton / Rigger Gizelton, the Plains
# Vision): what they summon, what they say, and Gizelton Caravan (5943), whose giver Rigger is only ever summoned by Cork's script.
ESCORT_PORT_CREATURES = {2983, 11018, 11141, 9862, 11626, 12976, 12977}   # + Shakes's naga, the caravan's kodos and demons (spawned or summoned already)
ESCORT_PORT_QUESTS = {5943}   # the quest Rigger gives (QuestAccept_npc_rigger_gizelton)
ESCORT_PORT_SUMMONED_GIVERS = {11626}
ESCORT_PORT_TEXTS = {6372, 854, 863,   # Shakes: his yell, the naga's, his shout before the last wave
                     7506, 7475, 7330, 7331, 7332, 7333, 7505, 7474, 7310, 7311, 7312, 7334,   # the caravan's talk
                     6466, 6802, 6801,   # Arko'narin: Trey's accusation, her lines when she fights
                     1032, 1033, 1628, 1629, 1856, 7124}   # Wizzlecrank's start lines; Galen Goodward's attacked / disappear / periodic lines (parity r12)
# Scripts whose lines the engine's own (older, hand-written) scripts already say: left out of ESC2 so a rebuild does not say them twice
ESC2_ENGINE_SPEAKS = {"npc_dughal_stormwing", "npc_marshal_reginald_windsor", "npc_marshal_windsor", "npc_stitches",
                      "npc_tobias_seecher", "watcher_selkin"}
# Scripts whose aggro lines depend on who she fights (Arko'narin: Trey gets his own line): said by offline_escorts.cpp
ESC2_NO_AGGRO = {"npc_captured_arkonarin"}
# Eastern Kingdoms dungeons (offline_ek_dungeons*.cpp): the lines they say, the spells they cast, what they summon
EK_TEXTS = {8091, 8090, 8107, 8109, 8119, 8121, 8123, 8133, 8124, 8125, 8132, 8126, 8134, 8127, 8128, 8129, 8130, 8205, 8206, 8207, 8208, 8210, 8212, 8211, 8214, 8215, 8216, 8218, 8226, 8227, 8219, 8228, 8236, 8235, 8237, 8238, 8239, 8247, 8246, 8248, 8266, 8249, 8250, 8251, 8245, 8167, 8170, 8172, 8175, 8177, 8180, 8183, 8184, 14389,   # (the Great Masquerade)
            9786, 9785, 9762, 7797, 7368, 7366, 7369, 7407, 7347, 7348, 7349, 7350, 7351, 7352, 7353, 7354, 7358, 7343, 7346, 7344, 7227, 7355, 7357, 7471, 7397, 7399, 7400, 7401, 7398, 7402, 7403, 7544, 1294, 1309, 1310, 1313, 1315, 1499, 1936, 511, 277, 278, 89, 90, 91, 92, 93, 16, 10443, 2842, 5827, 5828, 1743, 1744, 4391, 4392, 4393, 4394, 4395, 4396, 4397, 4398, 1961, 1712, 1713, 1716, 1715, 8355, 8359, 8361, 1148, 1149, 1344, 1345, 2847, 6197, 6533, 2973, 2626, 6198, 6532, 6173, 6174, 6176,
            3400, 6536, 6537, 4490, 4364, 6220, 6216, 4485,
            6527, 6289, 6398, 6425, 6415, 6401, 11812, 11813, 11815, 11816, 11814, 11817, 11931, 6150, 6441, 6447, 6442,
            5430, 5635, 5640, 5709, 5722, 5720, 5721, 5824, 5538, 3881, 3929,
            6195, 6534,   # Herod's enrage / Whirlwind lines (boss_herod; the extracted events only carried the emote)
            5053, 5054, 5055, 5060, 5266, 5267, 5307, 5308, 5309, 5310,   # Plugger's warns, aggro and pickpocket yells, his idle lines
            5166, 5167, 5168, 5169, 5172, 5263, 5264, 5265, 5281, 5300, 5389, 5390,   # Rocknot's barrel walk, Phalanx, the patrol
            11160,   # Maws' death broadcast (Bay of Storms)
            6200,   # Doan's detonation line (boss_arcanist_doan, remainders 32)
            10026, 10460,   # Venoxis transform / death lines (boss_venoxis, remainders 34)
            10027, 10369, 10370, 10452, 10494, 10446, 10505, 10601, 10604, 10628, 10545,   # Jeklik / Mandokir lines (remainders 35)
            10461, 10472, 10450, 10447, 10449,   # Arlokk / Hakkar / Jin'do aggro, mark and death lines (remainders 36)
            5665, 5671, 5666, 5667, 5668, 5669, 5664, 5719, 5672, 5678, 5673, 5674}   # Rend stadium taunts (remainders 47)
EK_SPELLS = {6435, 6432, 6436, 6433, 6440, 3391, 14518, 5589, 8990, 9257, 9256, 9232, 9481, 12039, 22187, 14515, 10101, 11130, 8374, 11876,
             6524, 10254, 10255, 10259, 10347, 10252, 10258, 5568, 10260,
             27861, 27863, 27864, 27865, 17288, 24692, 20804, 12734, 16031, 27517, 24083, 24085, 24110, 22911, 3106,
             8260, 8269, 8989, 15496,   # Herod (boss_herod: Rushing Charge, Frenzy, Whirlwind, Cleave)
             8994, 13338, 13787, 12742, 12739,   # Plugger (boss_plugger_spazzring: Banish, Curse of Tongues, Demon Armor, Immolate, Shadow Bolt)
             13323, 8988, 9433, 9435, 9438, 17164, 6742, 8282, 15090, 12096, 11647, 8399,   # remainders 32: Doan / Loksey / Fairbanks (9435 absent from the shipped pack)
             16509, 18103, 17831, 11672, 10917, 10929, 9889, 12038,   # remainders 33: Theolen / Malicia / Polkelt's Dark Plague aura
             23858, 23859, 23860, 23895, 23979, 23861, 23862, 23865, 23849,   # remainders 34: Venoxis both phases + Snake Form
             23966, 24408, 6605, 23918, 23919, 12097, 23952, 23954, 23953, 16098, 23970, 19629,   # remainders 35: Jeklik + batrider bombs
             19134, 13736, 16856, 24318, 24314, 24315, 24312, 24341, 24317, 7160,   # remainders 35: Mandokir / Ohgan / spirit Revive
             24240, 24337, 24649, 24698,   # remainders 35: Renataki
             24212, 15582, 24210, 24213, 12540, 15589, 24190, 22766,   # remainders 36: Arlokk both phases + prowler Sneak
             24324, 24328, 24327, 27680, 24687, 24688, 24686, 24689, 24690,   # remainders 36: Hakkar + the five Aspects
             24262, 24309, 17172, 24306, 24308, 24466, 24261, 24307, 24458, 23198,   # remainders 36: Jin'do (totem/shade/delusion/banish absent from the shipped pack)
             24053, 17289, 24065, 24050, 15588, 16508, 16790, 24320,   # remainders 51: ZG trash (witch doctor, berserker, Son of Hakkar)
             24264, 25039, 24646, 24648, 24664, 24680, 24681, 24682, 24683, 24684, 24685}   # remainders 57: Edge of Madness (Extinguish, ghost visual, the four rotations; 25039 absent from the shipped pack)
EK_SUMMONS = {10268, 15041, 16095, 10516, 10387, 10441, 10536, 10461, 6575, 4295, 9437, 9438, 9439, 9441, 9442, 9443, 634, 7915, 1853, 16031, 10808, 10394, 11030, 10391, 10390, 10813,
              9537, 9541, 9476, 10339, 10429, 10442, 10447, 10742, 10264, 10258, 10683,
              11075, 11076, 11077, 11078, 1511, 1516, 1514,   # (EK audit: the cauldron lords, Unbagwa's apes,
              12580, 12581, 12739, 12756,   # (the Great Masquerade: Reginald Windsor, Mercutio, the Onyxia Elite Guard, Lady Onyxia)
              15467, 15893, 15894,   # (the Lunar Festival: Omen, whom fireworks at his launcher call, and the firework / cluster credit a launched rocket gives - offline_events.cpp)
              2149, 1981, 3879, 3893, 3898, 3899, 3900,   # Feero Ironhand's ambushes,
              7899, 7901, 7902,   # Cuergo's Gold's pirates
              4659, 4660, 4655,   # Melizza's Maraudine
              3998, 4001, 4003,   # the Venture Co. at Piznik's mine
              2433,   # Helcular's Remains
              14535, 14530, 14534, 14533, 14528, 14538, 14503, 14761,   # Stave of the Ancients: the demons,: Simone the Seductress, Precious the Devourer, the Cleaner, Creeping Doom
              10951, 10952, 10953, 10954, 10946, 10938, 10939, 10947, 10948, 10949, 10950, 10944, 10937, 10936, 10945,   # the Battle of Darrowshire
              # Miran's raiders, the ambushers at Huldar's
              412, 1000, 1001, 1098, 1099, 1100, 1101, 1203, 1204,   # Stitches and the Night Watch
              4969, 12923, 12924, 12925, 12936, 12937, 12938,   # Dashel's thugs, Triage's wounded,
              8421, 8391, 10290, 9621, 14748,   # Dorius / Lathoric the Black, the Felwood and Gargantuan Oozes,
              16059, 16053, 16055, 16058, 16051, 16052, 16049, 16050, 16054, 16166,   # Theldren's team, his credit,
              7361, 6215,   # Grubbis and Chomper (Emi Shortfuse's event)
              10584, 10601, 10602, 4971, 9682,   # Urok Doomhowl and his ogres, the Vilebranch Kidnappers, Slim's friend, summoned Reginald Windsor
              11368, 14965, 14988, 15117,   # remainders 35: Jeklik's bats/batriders, Ohgan, Mandokir's chained spirits
              14515, 15101, 14986, 15112, 14987,   # remainders 36: Arlokk (gong), her prowlers, Jin'do's shade/totems (15112 absent from the shipped pack)
              15009, 15010,   # remainders 51: the witch doctor's voodoo spirit and frogs
              15082, 15083, 15084, 15085, 15163}   # remainders 57: Edge of Madness bosses + Nightmare Illusion (mojo-summoned, no spawn rows)
EK_OBJECTS = {177526, 141979, 175584, 175571, 164820, 164821, 164822, 164823, 164824, 164825}   # summoned objects
# Curing the Sick (6124 Alliance / 6129 Horde): Apply Salve turns a Sickly Deer/Gazelle into the cured
# entry (npc_sickly_critter, offline_ek_quests.cpp) and that entry is the quest's objective, but the
# cured critters are never spawned, so without this their templates are left out and the quests are
# dropped as "kill target not on this map"
CURED_CRITTERS = (12297, 12299)   # NPC_CURED_GAZELLE, NPC_CURED_DEER


def engine_summoned_objects(engine_dir=None):
    """Gameobject entries the engine itself summons by number or GO_ constant (summonObject(177749, ...)
    for the Ghost Magnet's aura swirl, summonObject(GO_UROK_CIRCLE, ...) ...): their templates must ride
    along even when nothing spawns them and no spell summons them, or the summon is a silent no-op.
    The creature and spell wanted sets already scan net/offline the same way."""
    if engine_dir is None:
        engine_dir = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "net", "offline")
    constants, entries = {}, set()
    try:
        names = sorted(os.listdir(engine_dir))
    except OSError:
        return entries
    for name in names:
        if not name.endswith(".cpp"):
            continue
        try:
            with open(os.path.join(engine_dir, name), errors="ignore") as f:
                lines = f.readlines()
        except OSError:
            continue
        for ln in lines:
            if ln.lstrip().startswith("//"):
                continue
            for m in re.finditer(r"\b(GO_[A-Z0-9_]+)\s*=\s*(\d{3,6})\b", ln):
                constants[m.group(1)] = int(m.group(2))
            for m in re.finditer(r"\bsummonObject\(\s*(\d{3,6}|GO_[A-Z0-9_]+)\b", ln):
                tok = m.group(1)
                if tok.isdigit():
                    entries.add(int(tok))
                elif tok in constants:
                    entries.add(constants[tok])
                else:   # a constant defined further down the same file: resolved after the pass below
                    entries.add(tok)
    return {e if isinstance(e, int) else constants[e] for e in entries if isinstance(e, int) or e in constants}
EK_EVENT_QUESTS = {6403, 8945, 2904, 1640, 1447, 6622, 6624, 1249, 1090, 4322}   # Dead Man's Plea (the Baron run), A Fine Mess (Kernobee), Beat Bartleby, The Missing Diplomat (Dashel), Triage, Gerenzo's Orders, Jailbreak
EK_DESPAWNED = {148883, 148937, 148838, 169243, 181074}   # objects a script respawns (the Atal'ai lights, the Idol of Hakkar)

# pack2: the item scripts' broadcast texts (spell_item.cpp). No database script names them, so no
# text set ever picked them up: the Chained Essence of Eranikus whispers one of 4438-4445 on summon
# (12766), Umi's Yeti emotes/says 6327/9055 and the NPC it is released beside answers (Quixxil
# 6314, Sprinkle 6301, Legacki 6306). The runtime hooks are in offline_pets.cpp summonEffect.
ITEM_SCRIPT_TEXTS = set(range(4438, 4446)) | {6327, 9055, 6314, 6301, 6306}
# pack2 carried everything the epic quests' events need (the event creatures' templates - captured
# sprite darters, Eris's peasants/warrior/archer/cleaner, the three Ancients - their lines and
# spells, and Eris's light/death-post/slain-peasant objects) while deliberately not admitting the
# quests themselves: 2969 (Freedom for All Creatures) and 7622 (Balance of Light and Shadow) are
# event quests only their C++ scripts complete, and 7632 (The Ancient Leaf)'s ender Vartrus is only
# summoned by the Irontree area-trigger script. pack4 ports those three events (Kindal's follower
# event in offline_kalimdor.cpp, Eris's defence in offline_ek_quests.cpp, at_irontree_wood in
# offline_kalimdor.cpp), so the quests are admitted below: 2969/7622 join event_done, and Vartrus
# joins the spawned set for the giver/ender gate. The shipped pack is unchanged until the bundle
# rebuild; this is format-compatible and reconvert-no.
EPIC_EVENT_QUESTS = {2969, 7622, 7632}   # admitted in pack4: their events are ported (see above)
EPIC_EVENT_CREATURES = {7997, 14484, 14485, 14486, 14489, 14503, 14524, 14525, 14526}
EPIC_EVENT_TEXTS = {4079, 4080, 4081, 5285, 4122, 4123, 4124, 4125,
                    9648, 9649, 9650, 9652, 9653, 9654, 9655, 9680, 9682, 9683, 9712, 9713, 9714, 9715, 9728}
EPIC_EVENT_SPELLS = {11981, 23072, 23073, 23107, 23108, 23119, 23127}
EPIC_EVENT_OBJECTS = {179693, 179694, 179695, 179696, 179698, 179699}
# A Pawn on the Eternal Board (8519, silithus.cpp npc_anachronos_the_ancient, ported in offline_kalimdor.cpp): the quest only that
# scene completes, the scene's cast (Anachronos, Fandral, the Kaldorei Infantry and the Qiraji army), its lines, the dragons'
# transforms and the spells they cast on the army. 9422 (Scouring the Desert) is Silithus's outdoor PvP: not admitted.
AQ_GATE_QUESTS = {8519}
AQ_GATE_CREATURES = {15381, 15382, 15423, 15414, 15421, 15422, 15424}
AQ_GATE_TEXTS = {10909, 10910, 10911, 10913, 10914, 10912, 10908, 10903, 10904, 10901, 10907, 10902, 10915, 10916, 10917, 10930,
                 10920, 10921, 10922, 10923, 10924, 10925, 10926, 10927, 10928, 10929, 10931, 10932, 10933, 10934, 10935, 11427}
# Dragons of Nightmare (offline_dragons.cpp): the four aggro lines and the dragons' special-ability lines (boss_emeriss.cpp etc.)
DRAGON_TEXTS = set(range(10880, 10888))
# Scourge Invasion (offline_scourge.cpp): the Mouth's yells, the Shadow of Doom's lines, the Pallid Horror's
# yells, Bolvar's / Sylvanas's all-clear, and stage 4's Argent emissary gossip + champions' menu lines
# (broadcast texts; their npc_text rows are SCOURGE_NPC_TEXTS below). No database script names them, so no
# text set picked them up.
SCOURGE_TEXTS = {8436, 12109, 12112, 12176, 12180, 12198, 12199, 12200, 12201, 12202, 12203, 12204, 12205,
                 12206, 12207, 12209, 12243, 12299, 12300, 12301, 12302, 12318, 12325, 12326, 12327, 12328,
                 12329, 12330, 12331, 12342, 12343, 12398, 12399, 12402, 12403, 12420, 12421, 12422, 12434,
                 12435, 12474, 12475, 12476, 12477, 12478, 13121, 13122, 13123, 13124, 13125, 13126, 13163,
                 13164, 13165}
# npc_argent_emissary's menu bodies + the champions' menu 7230 greetings (npc_text ids; GOSP carries them)
SCOURGE_NPC_TEXTS = {8434, 8471, 8480, 8481, 8482, 8483, 8484, 8486, 8525, 8526, 8527, 8551, 8554, 8555,
                     8573, 8593, 8594}
# Stage 6: event 17's Argent Dawn quest set - the emissaries/messenger (stage 4) plus the recruiters and
# scouts who send you to Light's Hope, the Keeper of the Rolls and Commander Helleran there, the crystal
# lieutenants, and the quartermaster/outfitter whose Necrotic Rune turn-ins run while the invasion does
# (event 99 stands them again once it is beaten). The rest of event 17 (the static invasion minions at the
# zones' edges, the other lieutenants, the Mouth duplicates, the tents/crates) stays dropped: the camps
# spawn their own minions, and the six low-level quests that set served are cut.
SCOURGE_EVENT17 = {16241, 16255, 16281, 16285, 16359, 16361, 16478, 16494, 16786, 16787}
AQ_GATE_OBJECTS = {180604}   # Merithra's Wake, the fog the dragon leaves on the conquerors
# parity mobs (offline_mobs.cpp): the cleansed twins of Felwood's corrupted plants (go_corrupted_plant swaps a rewarded plant for its twin)
MOBS_OBJECTS = {164881, 173325, 174609, 174685, 164882, 171940, 171943, 174612, 174613, 174614, 174615, 174714, 174715, 164883,
                174622, 174623, 174624, 174625, 174687, 164884, 173326, 174616, 174617, 174618, 174619, 174620, 174621, 174710, 174711,
                180514, 180670}   # 180514: Larksbane's prisms; 180670: Bay of Storms storm (event script 9542 summons it; no spawn)
AQ_GATE_SPELLS = {25105, 25106, 25107, 25108, 25145, 25172, 25149, 25168, 25150, 25169, 25170, 25158, 25171, 25159, 25166, 25167, 25182}
# Call of Water (2986, the Tauren shaman's breadcrumb to 1530): vMaNGOS has no creature_involvedrelation row for it at all,
# so nothing could ever complete it and the exporter dropped it. Its siblings 1528 / 1529 / 2985 (the same breadcrumb from
# the other trainers) all end at Islen Waterseer (5901), who gives 1530, and upstream's 2025 migration gave 2986 its giver
# (Narm Skychaser, 3066) and Islen's OfferRewardText but still no ender row. Supply both relations (the giver for older
# dumps) and, where a dump predates that migration, the reward text it set.
QUEST_GIVER_FIXES = {2986: [3066]}    # quest -> creature entries
QUEST_ENDER_FIXES = {2986: [5901]}
QUEST_REWARD_TEXT_FIXES = {2986: "The wind approaches you quickly from the horizon; the earth is steady beneath your feet; "
                                 "and your spirit is already warmed by fire--I would say it is time for you to learn about the "
                                 "purity of water.$B$BYour path has led you this far, and your spirit will give you the strength "
                                 "to carry on even further. But the first step is yours to take."}

KALIMDOR_HOOKS = [
    {"quests": [5126], "script": "npc_lorax", "text": "Talk to me, demon.", "type": "gossip"},
    {"quests": [3141, 2744], "script": "npc_loramus_thalipedes", "text": "Can you help me?", "type": "gossip"},
    {"quests": [5929, 5930], "script": "npc_great_bear_spirit", "text": "What do you represent, spirit?", "type": "gossip"},
]

def long_s(b, text, limit=4000):
    """A quest text: u16 length, up to 4000 bytes (the pack's other strings stop at 500)."""
    raw = (text or "").encode("utf-8")[:limit]
    b.u16(len(raw))
    b.b += raw

CREATE_RE = re.compile(r"^CREATE TABLE (?:IF NOT EXISTS )?`(\w+)`")
COL_RE = re.compile(r"^\s+`(\w+)`")
INSERT_RE = re.compile(r"^INSERT INTO `(\w+)`\s*(\(([^)]*)\))?\s*VALUES\s*", re.I)


def open_text(path):
    if path.endswith(".gz"):
        return gzip.open(path, "rt", encoding="utf-8", errors="replace", newline="")
    return open(path, "r", encoding="utf-8", errors="replace", newline="")


def _statement_done(buf):
    """True when buf (an INSERT ... VALUES ...) ends with ';' outside a string."""
    t = buf.rstrip()
    if not t.endswith(";"):
        return False
    in_str = False
    i = 0
    n = len(t)
    while i < n:
        c = t[i]
        if in_str:
            if c == "\\":
                i += 2
                continue
            if c == "'":
                if i + 1 < n and t[i + 1] == "'":
                    i += 2
                    continue
                in_str = False
        elif c == "'":
            in_str = True
        i += 1
    return not in_str


def load_dump(paths):
    """{table: [row dict]} for the WANTED tables of one or more dumps. Both mysqldump (one extended INSERT per line,
    no column list, often .sql.gz) and HeidiSQL dumps (vMaNGOS world_full_*.sql: CREATE TABLE IF NOT EXISTS, column
    lists, rows on their own lines, CRLF) are read."""
    cols, tables = {}, {}
    for path in paths:
        with open_text(path) as f:
            cur = None
            pending = None   # (table, names, text) of an INSERT spread over several lines
            for line in f:
                line = line.replace("\r\n", "\n").replace("\r", "")
                if pending is not None:
                    pending[2].append(line)
                    if _statement_done(line):
                        table, names, parts = pending
                        pending = None
                        body = "".join(parts).rstrip().rstrip(";")
                        dst = tables.setdefault(table, [])
                        for r in split_sql_values(body):
                            if len(r) == len(names):
                                dst.append(dict(zip(names, r)))
                    continue
                m = CREATE_RE.match(line)
                if m:
                    cur = m.group(1).lower()
                    cols[cur] = []
                    continue
                if cur is not None:
                    c = COL_RE.match(line)
                    if c:
                        cols[cur].append(c.group(1))
                        continue
                    if line.startswith(")"):
                        cur = None
                    continue
                m = INSERT_RE.match(line)
                if not m:
                    continue
                table = m.group(1).lower()
                if table not in WANTED:
                    continue
                names = [c.strip().strip("`") for c in m.group(3).split(",")] if m.group(3) else cols.get(table)
                if not names:
                    continue
                rest = line[m.end():]
                if not _statement_done(rest):
                    pending = (table, names, [rest])
                    continue
                body = rest.rstrip().rstrip(";")
                dst = tables.setdefault(table, [])
                for r in split_sql_values(body):
                    if len(r) == len(names):
                        dst.append(dict(zip(names, r)))
    drop_event_spawns(tables)
    return tables


# Holidays (game_event): the events the offline core schedules from the console's clock (net/offline/offline_events.cpp).
# Their spawns stay in the pack and appear only while the event runs; GEVT carries the calendar and what each event gates.
SEASONAL_NO_HOLIDAY_ID = {6, 14, 21, 28, 34, 38, 39, 40, 41, 42, 43}   # Fireworks, the Fishing Extravaganza's announcement and
                                                                     # end (14, 40), Winter Veil gifts, Noblegarden, New Year's Eve,
                                                                     # Chinese New Year, toasting goblets, July 4th, Peon Day, Minions of Omen
UNSCHEDULED_HOLIDAYS = {18, 19, 20, 25}   # Call to Arms: battleground weekends (no battlegrounds offline)
LUNAR_EVENTS = {7, 38}                    # follow the Chinese New Year's date (the database's is 2020's)
SCRIPTED_EVENTS = {43}                    # started / stopped by a script only (Minions of Omen: boss_omen, fireworks at Omen's launcher)
EASTER_EVENTS = {28}                      # Noblegarden: the database has no date (Easter Sunday)
DARKMOON = {4: 0, 5: 1, 23: 2, 24: 3}     # vMaNGOS HardcodedEvents DarkmoonFaire: Elwynn / Mulgore, running / being built
EV_PERIODIC, EV_YEARLY, EV_LUNAR, EV_EASTER, EV_DARKMOON, EV_FIREWORKS, EV_GOBLETS, EV_SCRIPTED = 0, 1, 2, 3, 4, 5, 6, 7
DATE_FIXES = {41: (None, 7, 4)}           # July 4th Fireworks: the database starts it on June 4th


def scheduled_events(tables):
    """game_event rows the offline core runs: the holidays (holiday > 0 or seasonal without an id), enabled and in patch 1.12."""
    out = {}
    for r in tables.get("game_event", []):
        try:
            e = int(num(g(r, "entry")))
            if e <= 0 or e in UNSCHEDULED_HOLIDAYS or int(num(g(r, "disabled"))) == 1:
                continue
            if "scourge invasion" in str(g(r, "description", default="")).lower():
                continue
            if int(num(g(r, "holiday"))) <= 0 and e not in SEASONAL_NO_HOLIDAY_ID:
                continue
            pmin, pmax = int(num(g(r, "patch_min", default=0))), int(num(g(r, "patch_max", default=10)))
            if not (pmin <= 10 <= pmax) or int(num(g(r, "length"))) <= 0:
                continue
            out[e] = r
        except (TypeError, ValueError):
            continue
    return out


def drop_event_spawns(tables):
    """Seasonal decorations and NPCs (game_event_creature / game_event_gameobject, event > 0: spawned only while a game
    event runs - Winter Veil trees, Hallow's End pumpkins, Lunar Festival elders, Harvest Festival, Midsummer bonfires ...)
    are in the `creature` / `gameobject` tables like any spawn. The holidays the offline core schedules (scheduled_events)
    keep theirs: GEVT says which event each belongs to. The spawns of the events it does not run are dropped: the
    battleground weekends and every disabled event (the Scourge Invasion, 1.11's world event: about 1500 spawns - Argent Dawn
    emissaries and champions in every capital, Scourge invaders at the zones' edges). A negative event (the spawn is removed
    while the event runs) is a normal spawn and stays. The other events (the AQ war effort, the elemental invasion, dungeon and
    quest events: invisible triggers, braziers, Belnistrasz) are part of the world the offline core runs, as before."""
    sched = scheduled_events(tables)
    dropped_events = set()
    for r in tables.get("game_event", []):
        try:
            e = int(num(g(r, "entry")))
            holiday = int(num(g(r, "holiday"))) > 0 or e in SEASONAL_NO_HOLIDAY_ID
            disabled = int(num(g(r, "disabled"))) == 1 or "scourge invasion" in str(g(r, "description", default="")).lower()
            if (holiday or disabled) and e not in sched:
                dropped_events.add(e)
        except (TypeError, ValueError):
            pass
    # The Scourge Invasion's spawns the core runs itself (offline_scourge.cpp): the attacked zones (90-95),
    # the victory-tier Argent Dawn (96-99), and event 17's Argent Dawn quest set (SCOURGE_EVENT17 - the
    # rest of event 17 is the cut low-level quests' set). Dropped below like the other disabled events',
    # but the rows are kept aside for the SCIN section (build_scourge; add_scourge_invasion.py patches a
    # shipped pack the same way).
    scourge = []
    for ev_table, sp_table, is_go in (("game_event_creature", "creature", 0),
                                      ("game_event_gameobject", "gameobject", 1)):
        spawns = {int(num(g(r, "guid"))): r for r in tables.get(sp_table, [])}
        for r in tables.get(ev_table, []):
            ev = int(num(g(r, "event")))
            if ev not in (17, 90, 91, 92, 93, 94, 95, 96, 97, 98, 99):
                continue
            sp = spawns.get(int(num(g(r, "guid"))))
            if sp and (ev != 17 or int(num(g(sp, "id", "entry"))) in SCOURGE_EVENT17):
                scourge.append((ev, is_go, sp))
    drop_event_spawns.scourge = scourge
    gates = {}
    for ev_table, sp_table in (("game_event_creature", "creature"), ("game_event_gameobject", "gameobject")):
        drop, gate = set(), {}
        for r in tables.get(ev_table, []):
            try:
                ev, guid = int(num(g(r, "event"))), int(num(g(r, "guid")))
            except (TypeError, ValueError):
                continue
            if ev in dropped_events:
                drop.add(guid)
            elif abs(ev) in sched and guid not in gate:   # (vMaNGOS: one event per spawn)
                gate[guid] = ev
        gates[sp_table] = gate
        if drop:
            before = len(tables.get(sp_table, []))
            tables[sp_table] = [r for r in tables.get(sp_table, []) if int(num(g(r, "guid"))) not in drop]
            print("  event %s spawns dropped (events the offline core does not run): %d" % (sp_table, before - len(tables[sp_table])))
        print("  holiday %s spawns kept, gated by their event: %d" % (sp_table, sum(1 for v in gate.values() if v > 0)))
    drop_event_spawns.gates = gates   # (not in `tables`: everything there is a list of rows)


def build_scourge(tables, sec):
    """SCIN: the Scourge Invasion's spawns (events 90-95 attacked zones, 17's Argent Dawn quest set, 96-99
    the Argent Dawn tiers; kept aside by drop_event_spawns): u32 n, n x {u16 event, u8 is_go, u8 map, u32 guid,
    u32 entry, f32 x, y, z, o, f32 rot[4]}. The core materializes a camp only while its zone is under
    attack and an Argent spawn only while its tier stands (offline_scourge.cpp); the templates ride along
    through the engine's own NPC_/summon scans and the gameobject set below."""
    rows = []
    for ev, is_go, sp in getattr(drop_event_spawns, "scourge", []):
        rot = [num(g(sp, f"rotation{i}")) for i in range(4)] if is_go else [0.0] * 4
        rows.append((ev, is_go, int(num(g(sp, "map"))), int(num(g(sp, "guid"))),
                     int(num(g(sp, "id", "entry"))), num(g(sp, "position_x")), num(g(sp, "position_y")),
                     num(g(sp, "position_z")), num(g(sp, "orientation")), rot))
    rows.sort(key=lambda r: (r[0], r[1], r[4], r[3]))
    b = Bin()
    b.u32(len(rows))
    for ev, is_go, map_id, guid, entry, x, y, z, o, rot in rows:
        b.u16(ev); b.u8(is_go); b.u8(map_id); b.u32(guid); b.u32(entry)
        b.f32(x); b.f32(y); b.f32(z); b.f32(o)
        for v in rot:
            b.f32(v)
    sec["SCIN"] = b.b


def build_events(tables, sec, report, quest_ids):
    """GEVT: the holidays the offline core runs from the console's clock (offline_events.cpp), and what each one gates.
    u32 n events: u16 id, u8 kind (0 periodic from its start, 1 yearly by date, 2 yearly by the Chinese New Year, 3 Easter,
      4 Darkmoon Faire, 5 fireworks show, 6 toasting goblets, 7 a script starts it), u16 year, u8 month, u8 day, u8 hour, u8 minute (its start,
      the server's wall clock = the console's), u32 occurrence min, u32 length min, u16 holiday id, string description;
    u32 n creature spawns: u32 guid, i16 event (> 0: there only while it runs; < 0: gone while it runs);
    u32 n object spawns: the same;
    u32 n quests: u32 quest, u16 event (game_event_quest: offered only while it runs);
    u32 n creature changes (game_event_creature_data): u32 guid, u16 event, u32 entry, u32 display, u32 equipment,
      u32 spell at the start, u32 spell at the end."""
    sched = scheduled_events(tables)
    gates = getattr(drop_event_spawns, "gates", {})
    b = Bin()
    b.u32(len(sched))
    for e in sorted(sched):
        r = sched[e]
        start = str(g(r, "start_time", default="") or "")
        m = re.match(r"(\d{4})-(\d{2})-(\d{2})[ T](\d{2}):(\d{2})", start)
        year, mon, day, hour, minute = (int(x) for x in m.groups()) if m else (0, 0, 0, 0, 0)
        if e in DATE_FIXES:
            fy, fm, fd = DATE_FIXES[e]
            mon, day = fm or mon, fd or day
        occ, length = int(num(g(r, "occurence"))), int(num(g(r, "length")))
        if e in DARKMOON:
            kind, day = EV_DARKMOON, DARKMOON[e]
        elif e == 6:
            kind = EV_FIREWORKS
        elif e == 39:
            kind = EV_GOBLETS
        elif e in EASTER_EVENTS:
            kind = EV_EASTER
        elif e in SCRIPTED_EVENTS:
            kind = EV_SCRIPTED
        elif e in LUNAR_EVENTS and year:
            kind = EV_LUNAR
        elif occ == 525600 and length < occ:
            kind = EV_YEARLY
        else:
            kind = EV_PERIODIC
        if kind in (EV_PERIODIC, EV_YEARLY, EV_LUNAR) and not year:
            print("  event %d (%s): no start date, not scheduled" % (e, g(r, "description", default="")))
            kind, occ = EV_PERIODIC, 0
        b.u16(e); b.u8(kind); b.u16(year); b.u8(mon); b.u8(day); b.u8(hour); b.u8(minute)
        b.u32(occ); b.u32(length); b.u16(int(num(g(r, "holiday")))); b.s(str(g(r, "description", default="")))
    for sp_table in ("creature", "gameobject"):
        have = {int(num(g(r, "guid"))) for r in tables.get(sp_table, [])}
        rows = sorted((guid, ev) for guid, ev in gates.get(sp_table, {}).items() if guid in have)
        b.u32(len(rows))
        for guid, ev in rows:
            b.u32(guid); b.b += struct.pack("<h", ev)
    qrows = []
    for r in tables.get("game_event_quest", []):
        try:
            q, ev, pmin = int(num(g(r, "quest"))), int(num(g(r, "event"))), int(num(g(r, "patch_min", default=0)))
        except (TypeError, ValueError):
            continue
        if ev in sched and pmin <= 10 and q in quest_ids:
            qrows.append((q, ev))
    qrows = sorted(set(qrows))
    b.u32(len(qrows))
    for q, ev in qrows:
        b.u32(q); b.u16(ev)
    have = {int(num(g(r, "guid"))) for r in tables.get("creature", [])}
    best = {}
    for r in tables.get("game_event_creature_data", []):
        try:
            guid, ev, patch = int(num(g(r, "guid"))), int(num(g(r, "event"))), int(num(g(r, "patch", default=0)))
        except (TypeError, ValueError):
            continue
        if ev not in sched or guid not in have or patch > 10:
            continue
        if (guid, ev) not in best or patch >= best[(guid, ev)][0]:
            best[(guid, ev)] = (patch, r)
    b.u32(len(best))
    for (guid, ev) in sorted(best):
        r = best[(guid, ev)][1]
        b.u32(guid); b.u16(ev)
        for c in ("entry_id", "display_id", "equipment_id", "spell_start", "spell_end"):
            b.u32(int(num(g(r, c, default=0))))
    sec["GEVT"] = b.b
    report["events"] = dict(events=len(sched), creature_gates=sum(1 for t in ("creature",) for _ in gates.get(t, {})),
                            object_gates=len(gates.get("gameobject", {})), quests=len(qrows), creature_changes=len(best))
    print("  GEVT: %d events, %d quests, %d creature changes" % (len(sched), len(qrows), len(best)))


def g(row, *names, default=0):
    """The first present, non-NULL column of several spellings (case-insensitive)."""
    low = row.get("__low")
    if low is None:
        low = {k.lower(): v for k, v in row.items()}
        row["__low"] = low
    for n in names:
        v = low.get(n.lower())
        if v is not None:
            return v
    return default


def num(v, default=0):
    try:
        return float(v)
    except (TypeError, ValueError):
        return default



def _in_build_5875(row):
    """A spell_group / spell_elixir row for the 1.12.1 client (build 5875): vMaNGOS loads
    `5875 BETWEEN build_min AND build_max`; a dump without the columns (CMaNGOS) reads as
    0/0 here and is kept, like the exporter's other build checks."""
    bmin = int(num(g(row, "build_min", default=0)))
    bmax = int(num(g(row, "build_max", default=0)))
    return bmin <= 5875 and (bmax == 0 or bmax >= 5875)


def spell_group_rows(tables):
    """pack2 (audit F8): spell_group + spell_group_stack_rules + spell_elixir, the stacking data
    that was not in the pack at all (the tables were not even WANTED, so a rebuild discarded
    them). Mirrors SpellMgr::LoadSpellGroups / LoadSpellGroupStackRules / LoadSpellElixirs:
    groups keep their database order (group_spell_id, then spell_id - the powerful-chain order),
    a negative spell_id is a subgroup and expands in place (a missing subgroup is dropped, as
    upstream drops it), stack rules take the newest build up to 5875 per group and a rule
    outside 0..3 or for a group that does not exist is dropped. Only groups with a non-default
    rule are packed: CheckSpellGroupStackRules answers DEFAULT for the rest, so their membership
    can never change stacking. Returns (members, elixirs): members are
    (spell, group, rule, order) sorted by (group, order, spell) - order is the spell's place in
    its group's expanded list, later is more powerful - and elixirs are (spell, mask)."""
    raw = {}
    for r in tables.get("spell_group", []):
        if not _in_build_5875(r):
            continue
        gid = int(num(g(r, "group_id")))
        sid = int(num(g(r, "spell_id")))
        if gid and sid:
            raw.setdefault(gid, []).append((int(num(g(r, "group_spell_id", default=0))), sid))
    for gid in raw:
        raw[gid] = [sid for _ord, sid in sorted(raw[gid])]
    rules = {}
    for r in tables.get("spell_group_stack_rules", []):
        gid = int(num(g(r, "group_id")))
        build = int(num(g(r, "build", default=0)))
        rule = int(num(g(r, "stack_rule")))
        if not gid or build > 5875 or gid not in raw:
            continue
        if gid not in rules or build >= rules[gid][0]:
            rules[gid] = (build, rule)
    rules = {gid: v for gid, v in rules.items() if v[1] < 4}   # upstream drops an invalid newest rule, it does not fall back
    def expand(gid, seen):
        out = []
        for sid in raw.get(gid, []):
            if sid < 0:
                if -sid in raw and -sid not in seen:
                    out += expand(-sid, seen | {-sid})
            else:
                out.append(sid)
        return out
    members = []
    for gid in sorted(rules):
        rule = rules[gid][1]
        if not rule:
            continue
        seen_spells = set()
        order = 0
        for sid in expand(gid, {gid}):
            if sid in seen_spells:
                continue
            seen_spells.add(sid)
            members.append((sid, gid, rule, order))
            order += 1
    members.sort(key=lambda m: (m[1], m[3], m[0]))
    elixirs = {}
    for r in tables.get("spell_elixir", []):
        entry = int(num(g(r, "entry")))
        if entry and _in_build_5875(r):
            elixirs[entry] = int(num(g(r, "mask"))) & 0xFF
    return members, sorted(elixirs.items())


def spell_group_section(tables):
    """SPGR: u32 nMembers, n x {u32 spell, u32 group, u8 rule, u16 order},
    u32 nElixirs, n x {u32 spell, u8 mask}. Older readers skip the unknown tag."""
    members, elixirs = spell_group_rows(tables)
    b = Bin()
    b.u32(len(members))
    for spell, gid, rule, order in members:
        b.u32(spell); b.u32(gid); b.u8(rule); b.u16(min(order, 65535))
    b.u32(len(elixirs))
    for spell, mask in elixirs:
        b.u32(spell); b.u8(mask)
    return b.b
# Battlegrounds have geometry in the converter output but no offline game: their spawns are never
# exported, so hasMap stays false for them instead of letting a player into an empty battleground.
BATTLEGROUND_MAPS = {30, 489, 529}
# The PvP rank halls are ordinary rooms off the capitals (Champions' Hall off Stormwind, Hall of
# Legends off Orgrimmar): like the Deeprun Tram they ride along with their continent, so a pack
# rebuild carries their people and hasMap answers true from those spawns.
HALL_MAPS = {0: 449, 1: 450}


def shipped_maps(maps, report=None):
    """The maps a pack actually exports spawns for: the ones asked for, plus the tram and the PvP
    hall of each continent asked for, minus the battlegrounds (geometry only, no offline game)."""
    out = set(maps)
    if 0 in out:
        out.add(369)   # Deeprun Tram is public Eastern Kingdoms transit, not an optional dungeon
    for continent, hall in HALL_MAPS.items():
        if continent in out:
            out.add(hall)
    for bg in sorted(out & BATTLEGROUND_MAPS):
        out.discard(bg)
        if report is not None:
            report["warn"].append(f"map {bg}: battleground spawns not exported (geometry only, no offline battleground game)")
    return out


def pet_aura_wanted(tables):
    """Every spell_pet_auras talent and the aura it gives the pet. These must join the wanted set
    before the pack's spell list is frozen, or the PAUR row ships without its spell definition
    (Soul Link's pet aura 25228 was exactly that)."""
    want = set()
    for r in tables.get("spell_pet_auras", []):
        want.add(int(num(g(r, "spell"))))
        want.add(int(num(g(r, "aura"))))
    want.discard(0)
    return want


def pet_tp_rows(tables, spells_db):
    """PTRN's pet spells: spell_id -> [training points, {skill lines}], from skill_line_ability.

    A row rides along when it costs training points (the old rule) or when its skill line is a pet
    line (PET_SKILL_LINES) even at 0 points: petCanLearn decides by the line, so a dropped 0-TP row
    read as "every pet may learn this" (audit P1). The points are the max over the spell's rows -
    the first row seen used to win, so a 0-TP family row ahead of a priced one zeroed the cost."""
    pet_tp = {}
    for r in tables.get("skill_line_ability", []):
        if int(num(g(r, "build", default=0))) > 5875:
            continue
        sid = int(num(g(r, "spell_id")))
        if sid not in spells_db:
            continue
        tp = int(num(g(r, "req_train_points", default=0)))
        sk = int(num(g(r, "skill_id")))
        if not tp and sk not in PET_SKILL_LINES:
            continue
        e_ = pet_tp.setdefault(sid, [0, set()])
        e_[0] = max(e_[0], tp)
        e_[1].add(sk)
    return pet_tp


def ptrn_section(pet_tp, pet_teach):
    """PTRN bytes: (spell, u16 points, u8 line count, u16 lines...), then teaching spell -> pet spell.
    The line cap was 16, which truncated a general ability's nineteen lines (Growl lost owl, wind
    serpent and the general line, so petCanLearn refused those families); the reader is count-driven,
    so writing them all is format-compatible."""
    pt = Bin()
    pt.u32(len(pet_tp))
    for sid, (tp, sk) in sorted(pet_tp.items()):
        lines = sorted(sk)[:32]
        pt.u32(sid); pt.u16(tp); pt.u8(len(lines))
        for x in lines:
            pt.u16(x)
    pt.u32(len(pet_teach))
    for t, l in sorted(pet_teach.items()):
        pt.u32(t); pt.u32(l)
    return pt.b


def pet_levelstat_rows(tables):
    """pet_levelstats as (entry, level, hp, mana, armor, str, agi, sta, inte, spi, dmg_min, dmg_max),
    sorted. Both spellings: vMaNGOS (entry/health/strength/.../dmg_min/dmg_max, ObjectMgr::
    LoadPetLevelInfo) and CMaNGOS (creature_entry/hp/str/...). Rows outside levels 1-63 are dropped,
    as vMaNGOS drops them."""
    rows = []
    for r in tables.get("pet_levelstats", []):
        entry = int(num(g(r, "entry", "creature_entry")))
        level = int(num(g(r, "level")))
        if not entry or not 1 <= level <= 63:
            continue
        rows.append((entry, level,
                     int(num(g(r, "health", "hp"))), int(num(g(r, "mana"))), int(num(g(r, "armor"))),
                     int(num(g(r, "strength", "str"))), int(num(g(r, "agility", "agi"))),
                     int(num(g(r, "stamina", "sta"))), int(num(g(r, "intellect", "inte", "int"))),
                     int(num(g(r, "spirit", "spi"))),
                     float(num(g(r, "dmg_min", "min_dmg", "mindmg"))),
                     float(num(g(r, "dmg_max", "max_dmg", "maxdmg")))))
    return sorted(rows)


def petl_section(tables):
    """PETL: u32 n, n x {u32 entry, u8 level, 8 x u32 stats, f32 dmg_min, f32 dmg_max}. The damage
    pair trails each row; readers of older packs (no damage columns) tell by the section length."""
    rows = pet_levelstat_rows(tables)
    pl = Bin()
    pl.u32(len(rows))
    for entry, level, hp, mana, armor, strength, agility, stamina, intellect, spirit, dmg_min, dmg_max in rows:
        pl.u32(entry); pl.u8(level)
        for v in (hp, mana, armor, strength, agility, stamina, intellect, spirit):
            pl.u32(v)
        pl.f32(dmg_min); pl.f32(dmg_max)
    return pl.b


# --------------------------------------------------------------------------- factions.txt (converter output)
def load_factions(path):
    """T id faction flags our friendly hostile enemy x4 friend x4 (see net/factions.cpp)."""
    t = {}
    with open(path, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            p = line.rstrip("\n").split("\t")
            if p[0] != "T" or len(p) < 15:
                continue
            v = [int(x) for x in p[1:15]]
            t[v[0]] = dict(faction=v[1], our=v[3], friendly=v[4], hostile=v[5], enemies=v[6:10], friends=v[10:14])
    return t


def hostile_to(a, b):
    """FactionTemplate::hostileTo of the client (net/factions.cpp)."""
    if b["faction"]:
        if b["faction"] in a["enemies"]:
            return True
        if b["faction"] in a["friends"]:
            return False
    return (a["hostile"] & b["our"]) != 0


def friendly_to(a, b):
    if b["faction"]:
        if b["faction"] in a["enemies"]:
            return False
        if b["faction"] in a["friends"]:
            return True
    return (a["friendly"] & b["our"]) != 0 or (a["our"] & b["our"]) != 0


# --------------------------------------------------------------------------- the pack
def newest_patch(rows, key):
    """vMaNGOS keeps one row per content patch: take the newest one per entry (CMaNGOS has no 'patch')."""
    best = {}
    for r in rows:
        k = int(num(g(r, *key)))
        if not k:
            continue
        p = int(num(g(r, "patch", default=0)))
        if k not in best or p >= best[k][0]:
            best[k] = (p, r)
    return {k: v[1] for k, v in best.items()}


def xp_for(level, rank, ctype, mult):
    if ctype == 8:                       # critters give nothing
        return 0
    base = level * 5 + 45                # vanilla: a kill of the player's own level
    if rank in (1, 2, 3):
        base *= 2                        # elites twice
    return int(base * (mult if mult > 0 else 1.0))



SPL2_U32 = ["school", "category", "dispel", "mechanic", "attributes", "attributesEx", "attributesEx2", "attributesEx3",
            "attributesEx4", "stances", "stancesNot", "targets", "targetCreatureType", "requiresSpellFocus",
            "casterAuraState", "targetAuraState", "castingTimeIndex", "recoveryTime", "categoryRecoveryTime",
            "interruptFlags", "auraInterruptFlags", "channelInterruptFlags", "procFlags", "procChance", "procCharges",
            "maxLevel", "baseLevel", "spellLevel", "durationIndex", "powerType", "manaCost", "manCostPerLevel",
            "manaPerSecond", "rangeIndex", "stackAmount", "equippedItemClass", "equippedItemSubClassMask",
            "equippedItemInventoryTypeMask", "spellVisual1", "spellIconId", "manaCostPercentage",
            "startRecoveryCategory", "startRecoveryTime", "maxTargetLevel", "spellFamilyName", "maxAffectedTargets",
            "dmgClass", "preventionType", "customFlags"]
SPL2_E_U32 = ["effect", "effectDieSides", "effectBaseDice", "effectBasePoints", "effectMechanic", "effectImplicitTargetA",
              "effectImplicitTargetB", "effectRadiusIndex", "effectApplyAuraName", "effectAmplitude", "effectChainTarget",
              "effectItemType", "effectMiscValue", "effectTriggerSpell"]
SPL2_E_F32 = ["effectDicePerLevel", "effectRealPointsPerLevel", "effectBonusCoefficient", "effectMultipleValue",
              "effectPointsPerComboPoint", "dmgMultiplier"]


def spell_record(sb, sid, r, I, F):
    """One SPL2 spell record (spell_template row r)."""
    sb.u32(sid)
    for k in SPL2_U32:
        sb.u32(I(g(r, k)) & 0xFFFFFFFF)
    fam = I(g(r, "spellFamilyFlags"))
    sb.u32(fam & 0xFFFFFFFF); sb.u32((fam >> 32) & 0xFFFFFFFF)
    sb.f32(F(g(r, "speed")))
    for i in range(1, 9):
        sb.u32(I(g(r, f"reagent{i}")))
    for i in range(1, 9):
        sb.u32(I(g(r, f"reagentCount{i}")))
    for k in SPL2_E_U32:
        for i in (1, 2, 3):
            sb.u32(I(g(r, f"{k}{i}")) & 0xFFFFFFFF)
    for k in SPL2_E_F32:
        for i in (1, 2, 3):
            sb.f32(F(g(r, f"{k}{i}")))
    sb.s(str(g(r, "name", default="")))
    sb.s(str(g(r, "nameSubtext", default="")))


def build_creature_ai(tables, templates, used, spawn_extra, in_pack, sec, report, I, F):
    """WoWVita step 6: what the creatures' AI needs (vMaNGOS CreatureAI / CreatureEventAI / movement / groups)."""
    used_set = set(used)
    # ---- per creature template: spell list, ranges, AI name, movement, flags, auras
    lists = {I(g(r, "entry")): r for r in tables.get("creature_spells", [])}
    events_by = {}
    for r in tables.get("creature_ai_events", []):
        events_by.setdefault(I(g(r, "creature_id")), []).append(r)
    # batch H: ScriptDev's C++ creature scripts (extract_boss_scripts.py): their timed casts become a spell list, their
    # health-share casts and lines EventAI events - for the creatures the database gives neither
    try:
        boss = json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "boss_scripts.json")))
    except Exception:
        boss = {}
    synth_lists, synth_events, synth_scripts = {}, [], []
    synth_texts = set()
    boss_used = 0
    cb = Bin()
    rows = [e for e in sorted(used_set) if e in templates]
    cb.u32(len(rows))
    list_ids = set()
    for e in rows:
        t = templates[e]
        sl = I(g(t, "spell_list_id", default=0))
        if sl in lists:
            list_ids.add(sl)
        else:
            sl = 0
        ai = str(g(t, "ai_name", "AIName", default="") or "")
        ai_code = {"EventAI": 1, "NullAI": 2, "CritterAI": 3, "GuardAI": 4, "GuardEventAI": 5, "TotemAI": 6}.get(ai, 0)
        bs = boss.get(str(g(t, "script_name", default="") or ""))
        if str(g(t, "script_name", default="") or "") in ("boss_viscidus", "boss_ouro", "boss_faerlina", "boss_gluth", "boss_loatheb",
                                                                "boss_thaddius", "boss_noth", "boss_patchwerk", "boss_maexxna",
                                                                "boss_anubrekhan", "boss_grobbulus", "boss_heigan", "boss_razuvious", "boss_gothik",
                                                                "boss_highlord_mograine", "boss_sir_zeliek", "boss_thane_korthazz", "boss_lady_blaumeux",
                                                                "boss_sapphiron", "boss_kelthuzad"): bs = None   # (offline_aq / offline_naxx.cpp do them by hand)
        if bs and ai_code == 0:
            used_any = False
            if not sl:
                ent = []
                for (sid, tgt, imn, imx, rmn, rmx) in bs["spells"][:8]:
                    if sid not in in_pack: continue
                    if sid in HANDPORTED_CASTS.get(str(g(t, "script_name", default="") or ""), ()): continue   # (the engine's port casts it)
                    if rmx <= 0: rmn = rmx = 600000   # (cast once: not again this fight)
                    ent.append((sid, 100, tgt, 0, 0, 0, imn, imx, rmn, rmx))
                if ent:
                    sl = 0x40000000 + e
                    synth_lists[sl] = ent
                    list_ids.add(sl)
                    used_any = True
            evs_here = []
            if not events_by.get(e):
                for (pctv, sid, tgt, says) in bs["hp"]:
                    if sid not in in_pack: continue
                    if sid in HANDPORTED_CASTS.get(str(g(t, "script_name", default="") or ""), ()): continue   # (the engine's port: EK dungeons)
                    evs_here.append((2, [pctv, 0, 0, 0], [(15, sid, 8 if tgt == 0 else tgt)] + [(0, x, 0) for x in says[:1]]))
                for typ, key in ((4, "aggro"), (6, "death"), (5, "kill")):
                    ids = bs[key][:4]
                    if ids:
                        evs_here.append((typ, [0, 0, 5000, 10000] if typ == 5 else [0, 0, 0, 0], [(0, ids, 0)]))
            for (typ, prm, acts) in evs_here:
                eid = 0x40000000 + len(synth_events) + 1
                sid0 = 0x40000000 + len(synth_scripts) + 1
                for k, (cmd, val, tgt) in enumerate(acts):
                    synth_scripts.append((sid0, cmd, val, tgt))
                    if cmd == 0:
                        for x in (val if isinstance(val, list) else [val]): synth_texts.add(x)
                synth_events.append((eid, e, typ, prm, sid0))
                used_any = True
            if evs_here:
                ai_code = 1
            boss_used += used_any
        auras = [I(x) for x in str(g(t, "auras", default="") or "").replace(",", " ").split() if I(x) in in_pack]
        cb.u32(e); cb.u32(sl); cb.u8(ai_code)
        cb.f32(F(g(t, "detection_range", default=20))); cb.f32(F(g(t, "call_for_help_range", default=0)))
        cb.f32(F(g(t, "leash_range", default=0)))
        cb.u8(I(g(t, "movement_type", default=0))); cb.u8(I(g(t, "civilian", default=0)))
        cb.u32(I(g(t, "flags_extra", default=0))); cb.u32(I(g(t, "unit_flags", default=0)))
        cb.u32(I(g(t, "mechanic_immune_mask", default=0))); cb.u32(I(g(t, "school_immune_mask", default=0)))
        cb.u8(I(g(t, "regeneration", default=3))); cb.f32(F(g(t, "speed_walk", default=1)))
        cb.u8(min(8, len(auras)))
        for a in auras[:8]:
            cb.u32(a)
    sec["CAI1"] = cb.b
    # ---- each spawn: db guid, wander distance, movement type (same order as SPWN)
    sx = Bin()
    sx.u32(len(spawn_extra))
    for (guid, wander, mt) in spawn_extra:
        sx.u32(guid); sx.f32(wander); sx.u8(mt)
    sec["SPWX"] = sx.b
    guids = {x[0] for x in spawn_extra}
    build_creature_ai.guids = guids
    # ---- spell lists (vMaNGOS creature_spells): up to 8 spells, each with its chance, target, flags and timers
    sb = Bin()
    sb.u32(len(list_ids))
    for lid in sorted(list_ids):
        if lid in synth_lists:   # (batch H: a C++ script's timers, already in ms)
            ent = synth_lists[lid]
            sb.u32(lid); sb.u8(len(ent))
            for (sid, pr, ct, p1, p2, cf, imn, imx, rmn, rmx) in ent:
                sb.u32(sid); sb.u8(pr); sb.u8(ct); sb.u32(p1); sb.u32(p2); sb.u32(cf)
                sb.u32(imn); sb.u32(imx); sb.u32(rmn); sb.u32(rmx)
            continue
        r = lists[lid]
        ent = []
        for i in range(1, 9):
            sid = I(g(r, f"spellId_{i}"))
            if sid and sid in in_pack:
                ent.append((sid, I(g(r, f"probability_{i}")), I(g(r, f"castTarget_{i}")), I(g(r, f"targetParam1_{i}")),
                            I(g(r, f"targetParam2_{i}")), I(g(r, f"castFlags_{i}")), I(g(r, f"delayInitialMin_{i}")),
                            I(g(r, f"delayInitialMax_{i}")), I(g(r, f"delayRepeatMin_{i}")), I(g(r, f"delayRepeatMax_{i}"))))
        sb.u32(lid); sb.u8(len(ent))
        for (sid, pr, ct, p1, p2, cf, imn, imx, rmn, rmx) in ent:
            sb.u32(sid); sb.u8(min(100, pr)); sb.u8(ct); sb.u32(p1); sb.u32(p2); sb.u32(cf)
            # (seconds in the table: kept as milliseconds)
            sb.u32(imn * 1000); sb.u32(imx * 1000); sb.u32(rmn * 1000); sb.u32(rmx * 1000)
    sec["CSPL"] = sb.b
    # ---- EventAI events of the creatures in the pack, the scripts they run, the texts those say
    eb = Bin()
    evs = [r for e in sorted(used_set) for r in events_by.get(e, [])
           if I(g(r, "id")) not in HANDPORTED_DB_SCRIPTS]
    eb.u32(len(evs) + len(synth_events))
    script_ids = set()
    for (eid, cid, typ, prm, sid0) in synth_events:   # batch H: the C++ scripts' events (chance 100, not repeatable)
        eb.u32(eid); eb.u32(cid); eb.u32(0); eb.u8(typ); eb.u32(0); eb.u8(100); eb.u8(0)
        for k in range(4):
            eb.i32(prm[k])
        eb.u32(sid0); eb.u32(0); eb.u32(0)
    for r in evs:
        acts = [I(g(r, f"action{k}_script")) for k in (1, 2, 3)]
        script_ids.update(a for a in acts if a)
        eb.u32(I(g(r, "id"))); eb.u32(I(g(r, "creature_id"))); eb.u32(I(g(r, "condition_id")))
        eb.u8(I(g(r, "event_type"))); eb.u32(I(g(r, "event_inverse_phase_mask"))); eb.u8(I(g(r, "event_chance")))
        eb.u8(I(g(r, "event_flags")))
        for k in (1, 2, 3, 4):
            eb.i32(I(g(r, f"event_param{k}")))
        for a in acts:
            eb.u32(a)
    sec["EVAI"] = eb.b
    scripts = {}
    for r in tables.get("creature_ai_scripts", []):
        scripts.setdefault(("ai", I(g(r, "id"))), []).append(r)
    generic = {}
    for r in tables.get("generic_scripts", []):
        generic.setdefault(I(g(r, "id")), []).append(r)
    rows = []
    gen_ids = set()
    for sid in sorted(script_ids):
        for r in scripts.get(("ai", sid), []):
            rows.append((0, sid, r))
            if I(g(r, "command")) == 39:   # START_SCRIPT: generic_scripts by id (datalong..datalong4)
                for k in ("datalong", "datalong2", "datalong3", "datalong4"):
                    if I(g(r, k)):
                        gen_ids.add(I(g(r, k)))
            if I(g(r, "command")) == 10 and I(g(r, "dataint2")):
                gen_ids.add(I(g(r, "dataint2")))
            if I(g(r, "command")) in (61, 63, 69):   # scripted map events: the success / failure scripts (dataint2 / dataint4)
                for k in ("dataint2", "dataint4"):
                    if I(g(r, k)) > 0:
                        gen_ids.add(I(g(r, k)))
            if I(g(r, "command")) == 68 and I(g(r, "datalong")):   # START_SCRIPT_FOR_ALL
                gen_ids.add(I(g(r, "datalong")))
    for gid in sorted(gen_ids):
        if gid in HANDPORTED_DB_SCRIPTS:
            continue
        for r in generic.get(gid, []):
            rows.append((1, gid, r))
    sc = Bin()
    sc.u32(len(rows) + len(synth_scripts))
    texts = set(synth_texts)
    for (sid0, cmd, val, tgt) in synth_scripts:   # batch H: cast (15) at a target type, or talk (0, up to four texts)
        sc.u8(0); sc.u32(sid0); sc.u32(0); sc.u16(cmd)
        sc.u32(val if cmd == 15 else 0); sc.u32(0); sc.u32(0); sc.u32(0)
        sc.u32(0); sc.u32(0); sc.u8(tgt if cmd == 15 else 0)
        sc.u32(0)
        ids = (val if isinstance(val, list) else [val]) if cmd == 0 else []
        for k in range(4):
            sc.i32(ids[k] if k < len(ids) else 0)
        for k in range(4):
            sc.f32(0)
        sc.u32(0)
    dd = boss.get("__doors__", {})   # batch H: the doors a boss's death opens (the instance scripts)
    door_of = {}
    for k, v in dd.get("npc", {}).items():
        if int(k) in used_set: door_of.setdefault(int(k), set()).update(v)
    by_sn = {}
    for e in used_set:
        t = templates.get(e)
        if t: by_sn.setdefault(str(g(t, "script_name", default="") or ""), []).append(e)
    for sn, v in dd.get("script", {}).items():
        for e in by_sn.get(sn, []): door_of.setdefault(e, set()).update(v)
    db_ = Bin()
    db_.u32(len(door_of))
    for e, v in sorted(door_of.items()):
        db_.u32(e); db_.u8(len(v))
        for x in sorted(v): db_.u32(x)
    sec["DOOR"] = db_.b
    print("  C++ creature scripts (batch H): %d creatures get their casts / lines (%d spell lists, %d events)" % (boss_used, len(synth_lists), len(synth_events)))
    for (kind, sid, r) in rows:
        cmd = I(g(r, "command"))
        sc.u8(kind); sc.u32(sid); sc.u32(I(g(r, "delay"))); sc.u16(cmd)
        for k in ("datalong", "datalong2", "datalong3", "datalong4"):
            sc.u32(I(g(r, k)))
        sc.u32(I(g(r, "target_param1"))); sc.u32(I(g(r, "target_param2"))); sc.u8(I(g(r, "target_type")))
        sc.u32(I(g(r, "data_flags")))
        for k in ("dataint", "dataint2", "dataint3", "dataint4"):
            sc.i32(I(g(r, k)))
        for k in ("x", "y", "z", "o"):
            sc.f32(F(g(r, k)))
        sc.u32(I(g(r, "condition_id")))
        if cmd == 0:
            for k in ("dataint", "dataint2", "dataint3", "dataint4"):
                if I(g(r, k)) > 0:
                    texts.add(I(g(r, k)))
    sec["EVSC"] = sc.b
    build_creature_ai.rows = rows
    texts.add(1150)   # CREATURE_FLEE_TEXT ("%s attempts to run away in fear!")
    texts.update({7566, 7612, 7561, 7567, 7568, 7657, 7636, 7662, 8572, 8288, 8290, 9965, 7213})   # + remainders 43: Vael half-life, Onyxia deep-breath emote (absent shipped)   # batch H: offline_instances.cpp's lines
    texts.update({8253, 8254})   # remainders 39: Geddon's Armageddon line, Garr's massive-eruption emote (8254 absent shipped)
    texts.add(1191)   # remainders 41: Flamegor's frenzy emote (boss_flamegor)
    texts.update({8545, 8573, 9426, 9427})   # remainders 42: Majordomo last-add, Ragnaros second submerge / Might / Wrath lines
    texts.update({2301, 2318, 2355, 2320, 2421})   # batch I: the Affray (offline_quest_events.cpp)
    texts.update({9886, 9887, 9888, 9907, 9845, 9794, 9844})   # batch I + remainders 54: Vaelastrasz, Nefarius corrupting him (offline_instances.cpp)
    texts.update({11267, 11214, 11215, 11216, 11217, 11218, 11219, 11230, 11231})   # remainders 55: the scepter run's start/taunt/fail yells (absent shipped)
    texts.update({7865, 9968})   # remainders 38: Core Rager low-health emote, Broodlord leash line
    texts.update({9973, 9974, 9883, 9972, 9971, 9848, 9849, 9850, 9851, 9852, 9853, 9854, 9855, 9856})   # Nefarian
    texts.update({9961, 9962, 9963, 7980, 9592, 9591})   # Razorgore
    texts.add(11476)   # C'Thun weakened
    texts.update({5441, 5442, 5443, 5444, 5445, 5446})   # High Justice Grimstone
    texts.update({12857, 12858, 12859, 13061, 13062, 13063, 13067, 13041, 13042, 13043, 13049, 13068, 13069, 4428, 2384, 13086, 13087, 13088, 13090,
                  13072, 13073, 13074, 13075, 13076, 13077, 13078, 13029, 13031, 13032, 13033, 13028, 13051, 13052, 13053, 13097, 13034, 13010,
                  13054, 13098, 13035, 13011, 12999, 12995, 12996, 12997, 12998, 13020, 13017, 13018})   # Naxxramas (offline_naxx.cpp)
    texts.update({11115, 11343, 11345, 11695, 11346, 11347})   # the Bug Trio, Viscidus (offline_aq.cpp)
    texts.update({7797, 4428, 2384, 11442, 11443, 11444})   # remainders 34: Huhuran frenzy/berserk emotes, Sartura aggro/slay/death
    texts.update({10677})   # remainders 45: Anubisath Guardian frenzy emote
    texts.update(set(range(2221, 2229)) | {2137, 2138, 2139, 2140, 2141, 2145, 3921, 3912, 3907, 3909, 3911, 3914, 3913, 3916, 3918, 3917, 3922,
                  5391, 5392, 5396, 5397, 5394, 5395, 5400, 5399, 5398, 5401, 5402, 5405, 5403, 5393, 5404, 5406,
                  6540, 6811, 6542, 6541, 6813, 6543, 6544, 6545, 6612, 6643})   # Kalimdor audit: the followers
    texts.update({10686, 10694, 10695, 10696, 10801, 10802, 10803, 10804, 10805, 10806, 10807, 10810})   # Kalimdor audit: wind stones
    texts.update({1255, 1256, 1257, 1258, 1259, 1263, 1264, 1265, 1268, 1273, 1269, 1276, 1271, 1267, 1272, 2103, 2101, 2102, 1591, 1592,
                  4501, 9008, 9007, 4504, 4505, 4506, 4507, 3882, 3884, 3811, 3744, 3785, 6067, 3622, 4166, 9705, 9702, 9703, 9704, 9706, 9727, 9768, 8953, 8954, 8949, 8955, 8952, 8950,
                  8948, 8951, 9348, 9411, 9472, 9413, 9418, 9477, 9478, 9364, 9407, 11720, 11441, 11473, 11474, 11074, 10645, 11449, 11450, 11451})   # Kalimdor dungeons: Naralex, the gopher, Belnistrasz, Zul'Farrak, Celebras
    texts.update(EK_TEXTS)   # Eastern Kingdoms dungeons
    texts.update(ITEM_SCRIPT_TEXTS)   # pack2: Eranikus whispers, Umi's Yeti (spell_item.cpp)
    texts.update(EPIC_EVENT_TEXTS)   # pack2/pack4: Kindal / Eris lines for the epic-quest events
    texts.update(AQ_GATE_TEXTS)   # A Pawn on the Eternal Board's lines
    texts.update(DRAGON_TEXTS)   # the Dragons of Nightmare's lines
    texts.update(SCOURGE_TEXTS)   # the Scourge Invasion's lines (offline_scourge.cpp)
    bt = Bin()
    trows = [r for r in tables.get("broadcast_text", []) if I(g(r, "entry")) in texts]
    bt.u32(len(trows))
    for r in trows:
        bt.u32(I(g(r, "entry"))); bt.s(str(g(r, "male_text", default="") or "")); bt.s(str(g(r, "female_text", default="") or ""))
        bt.u8(I(g(r, "chat_type"))); bt.u32(I(g(r, "language_id"))); bt.u32(I(g(r, "emote_id1")))
    sec["BTXT"] = bt.b
    build_creature_ai.texts = {I(g(r, "entry")) for r in trows}
    # ---- waypoints: by spawn guid (creature_movement), by creature entry (creature_movement_template)
    wp = {}
    for r in tables.get("creature_movement", []):
        gid = I(g(r, "id"))
        if gid in guids:
            wp.setdefault((0, gid), []).append(r)
    for r in tables.get("creature_movement_template", []):
        e = I(g(r, "entry"))
        if e in used_set:
            wp.setdefault((1, e), []).append(r)
    wb = Bin()
    wb.u32(len(wp))
    for (kind, key), pts in sorted(wp.items()):
        pts.sort(key=lambda r: I(g(r, "point")))
        wb.u8(kind); wb.u32(key); wb.u16(len(pts))
        for r in pts:
            wb.f32(F(g(r, "position_x"))); wb.f32(F(g(r, "position_y"))); wb.f32(F(g(r, "position_z")))
            wb.f32(F(g(r, "orientation"))); wb.u32(I(g(r, "waittime")))
    sec["WAYP"] = wb.b
    # ---- formations (creature_groups) and linking (creature_linking)
    gb = Bin()
    grp = [r for r in tables.get("creature_groups", []) if I(g(r, "member_guid")) in guids]
    gb.u32(len(grp))
    for r in grp:
        gb.u32(I(g(r, "leader_guid"))); gb.u32(I(g(r, "member_guid"))); gb.f32(F(g(r, "dist"))); gb.f32(F(g(r, "angle")))
        gb.u32(I(g(r, "flags")))
    sec["CGRP"] = gb.b
    lk = Bin()
    lnk = [r for r in tables.get("creature_linking", []) if I(g(r, "guid")) in guids]
    lk.u32(len(lnk))
    for r in lnk:
        lk.u32(I(g(r, "guid"))); lk.u32(I(g(r, "master_guid"))); lk.u32(I(g(r, "flag")))
    sec["CLNK"] = lk.b
    # ---- creature_addon (by spawn guid): stand state, emote, mount, auras
    ad = {}
    for r in tables.get("creature_addon", []):
        gid = I(g(r, "guid"))
        if gid in guids and I(g(r, "patch", default=0)) <= 10:
            if gid not in ad or I(g(r, "patch", default=0)) >= I(g(ad[gid], "patch", default=0)):
                ad[gid] = r
    abn = Bin()
    abn.u32(len(ad))
    for gid, r in sorted(ad.items()):
        auras = [I(x) for x in str(g(r, "auras", default="") or "").replace(",", " ").split() if I(x) in in_pack]
        abn.u32(gid); abn.u32(max(0, I(g(r, "mount_display_id")))); abn.u8(I(g(r, "stand_state"))); abn.u8(I(g(r, "sheath_state")))
        abn.u32(I(g(r, "emote_state"))); abn.u8(min(8, len(auras)))
        for a in auras[:8]:
            abn.u32(a)
    sec["CADD"] = abn.b
    # ---- creature_addon.display_id: a spawn's own model (the Lunar Festival Revelers ...), by database guid, every row (a
    # map merged in later finds its own): u32 n, n x {u32 guid, u32 display}
    adisp = {}
    for r in tables.get("creature_addon", []):
        gid, dsp, pt = I(g(r, "guid")), I(g(r, "display_id", default=0)), I(g(r, "patch", default=0))
        if dsp > 0 and pt <= 10 and (gid not in adisp or pt >= adisp[gid][1]):
            adisp[gid] = (dsp, pt)
    adb = Bin()
    adb.u32(len(adisp))
    for gid, (dsp, _pt) in sorted(adisp.items()):
        adb.u32(gid); adb.u32(dsp)
    sec["CADI"] = adb.b
    # ---- faction templates (flags: respond to / flee from a call for help; friend and enemy masks)
    fb = Bin()
    ft = {}
    for r in tables.get("faction_template", []):
        b = I(g(r, "build", default=0))
        k = I(g(r, "id"))
        if b <= 5875 and (k not in ft or b >= I(g(ft[k], "build", default=0))):
            ft[k] = r
    fb.u32(len(ft))
    for k, r in sorted(ft.items()):
        fb.u32(k); fb.u32(I(g(r, "faction_id"))); fb.u32(I(g(r, "faction_flags"))); fb.u32(I(g(r, "our_mask")))
        fb.u32(I(g(r, "friendly_mask"))); fb.u32(I(g(r, "hostile_mask")))
        for j in (1, 2, 3, 4):
            fb.u32(I(g(r, f"enemy_faction{j}")))
        for j in (1, 2, 3, 4):
            fb.u32(I(g(r, f"friend_faction{j}")))
    sec["FTPL"] = fb.b
    report["counts_ai"] = dict(spell_lists=len(list_ids), events=len(evs), scripts=len(rows), texts=len(trows),
                               waypoint_paths=len(wp), groups=len(grp), links=len(lnk), addons=len(ad), factions=len(ft))


# pack7: three tables the exporter read (or never asked for) and then dropped, so the runtime
# had nothing to serve: quest_greeting's English text/emote (only its locales_* rows rode LTXT,
# and the quest list always said "Greetings, $N."), reserved_name (pet renames could take a
# reserved name), and areatrigger_template's script_id/condition_id/cooldown (the
# areatrigger_scripts rows rode SCR2 keyed by script id, but nothing said which trigger runs
# which script, so only one hand-ported trigger ever ran its DB script). All three are new
# optional sections older readers skip; the shipped pack is unchanged and the effect lands
# with the converter-bundle pack rebuild, reconvert-no.
def quest_greeting_section(tables):
    """QGRT: u32 n, n x {u32 entry, u8 type (0 creature, 1 gameobject), u32 emote, u32 emote
    delay, u16-len text}. vMaNGOS LoadQuestGreetings: content_default + emote_id/emote_delay,
    served in SMSG_QUESTGIVER_QUEST_LIST in place of the giver's title."""
    rows = {}
    for r in tables.get("quest_greeting", []):
        entry, typ = int(num(g(r, "entry"))), int(num(g(r, "type")))
        if not entry or typ not in (0, 1):
            continue
        text = str(g(r, "content_default", "greeting", "content", default="") or "")
        emote, delay = int(num(g(r, "emote_id"))), int(num(g(r, "emote_delay")))
        if text or emote:
            rows[(typ, entry)] = (emote, delay, text)
    b = Bin()
    b.u32(len(rows))
    for (typ, entry), (emote, delay, text) in sorted(rows.items()):
        raw = text.encode("utf-8")[:4000]
        b.u32(entry); b.u8(typ); b.u32(emote); b.u32(delay); b.u16(len(raw)); b.b += raw
    return b.b


def reserved_name_section(tables):
    """RSVN: u32 n, n x u16-len name, lowercased (vMaNGOS IsReservedName compares lowercased).
    CheckPetName refuses these with PET_NAME_RESERVED; character/petition names use the same
    table upstream."""
    names = sorted({str(g(r, "name", default="") or "").strip().lower()
                    for r in tables.get("reserved_name", [])} - {""})
    b = Bin()
    b.u32(len(names))
    for name in names:
        b.s(name)
    return b.b


def areatrigger_script_section(tables):
    """ATRG: u32 n, n x {u32 trigger id, u32 script_id, u32 condition_id, u32 cooldown secs}.
    Only rows with a DB script: vMaNGOS LoadAreaTriggers zeroes condition/cooldown when a
    trigger has neither script_id nor script_name, and a script_name-only trigger is a C++
    script the runtime hand-ports, so its gate stays with that port. Newest build <= 5875
    per id, as upstream loads it."""
    best = {}
    for r in tables.get("areatrigger_template", []):
        build = int(num(g(r, "build", default=0)))
        if build > 5875:
            continue
        tid, script = int(num(g(r, "id"))), int(num(g(r, "script_id")))
        if not tid or not script:
            continue
        if tid not in best or build >= best[tid][0]:
            best[tid] = (build, script, int(num(g(r, "condition_id"))), int(num(g(r, "cooldown"))))
    b = Bin()
    b.u32(len(best))
    for tid, (_, script, cond, cooldown) in sorted(best.items()):
        b.u32(tid); b.u32(script); b.u32(cond); b.u32(cooldown)
    return b.b


def build_scripts2(tables, sec, report, I, F, used_set, go_spawns, quests_out, in_pack, templates):
    """batch B: the database scripts the creature AI step left out (vMaNGOS ScriptMgr: event, gossip, quest start /
    end, spell, object and waypoint scripts), conditions, gossip menus, escorts (script_waypoint), quests' hooks."""
    # ---- SCR2: the rows of each script table by kind (2 event .. 8 creature_movement), area trigger scripts
    # (kind 1, started by area trigger id), and the generic_scripts
    # (kind 1) they start that EVSC does not have; COND: the conditions
    have_generic = set()
    for (kind, sid, r) in getattr(build_creature_ai, "rows", []):
        if kind == 1:
            have_generic.add(sid)
    generic = {}
    for r in tables.get("generic_scripts", []):
        generic.setdefault(I(g(r, "id")), []).append(r)
    rows = []
    for r in tables.get("areatrigger_scripts", []):
        rows.append((1, I(g(r, "id")), r))
    for kind, tab in enumerate(SCRIPT_TABLES, start=2):
        for r in tables.get(tab, []):
            if I(g(r, "id")) in HANDPORTED_DB_SCRIPTS:
                continue
            rows.append((kind, I(g(r, "id")), r))
    todo = list(rows)
    seen = set(have_generic)
    while todo:
        kind, sid, r = todo.pop()
        refs = []
        if I(g(r, "command")) == 39:
            refs = [I(g(r, k)) for k in ("datalong", "datalong2", "datalong3", "datalong4") if I(g(r, k))]
        elif I(g(r, "command")) == 10 and I(g(r, "dataint2")):
            refs = [I(g(r, "dataint2"))]
        elif I(g(r, "command")) in (61, 63, 69):   # scripted map events: success / failure scripts
            refs = [I(g(r, k)) for k in ("dataint2", "dataint4") if I(g(r, k)) > 0]
        elif I(g(r, "command")) == 68 and I(g(r, "datalong")):
            refs = [I(g(r, "datalong"))]
        for gid in refs:
            if gid in seen:
                continue
            seen.add(gid)
            for gr in generic.get(gid, []):
                rows.append((1, gid, gr))
                todo.append((1, gid, gr))
    sc = Bin()
    sc.u32(len(rows))
    texts = set()
    for (kind, sid, r) in rows:
        cmd = I(g(r, "command"))
        sc.u8(kind); sc.u32(sid); sc.u32(I(g(r, "delay"))); sc.u16(cmd)
        for k in ("datalong", "datalong2", "datalong3", "datalong4"):
            sc.u32(I(g(r, k)))
        sc.u32(I(g(r, "target_param1"))); sc.u32(I(g(r, "target_param2"))); sc.u8(I(g(r, "target_type")))
        sc.u32(I(g(r, "data_flags")))
        for k in ("dataint", "dataint2", "dataint3", "dataint4"):
            sc.i32(I(g(r, k)))
        for k in ("x", "y", "z", "o"):
            sc.f32(F(g(r, k)))
        sc.u32(I(g(r, "condition_id")))
        if cmd == 0:
            for k in ("dataint", "dataint2", "dataint3", "dataint4"):
                if I(g(r, k)) > 0:
                    texts.add(I(g(r, k)))
    sec["SCR2"] = sc.b
    cnd = Bin()
    crows = tables.get("conditions", [])
    cnd.u32(len(crows))
    for r in crows:
        cnd.u32(I(g(r, "condition_entry"))); cnd.i32(I(g(r, "type")))
        for k in ("value1", "value2", "value3", "value4"):
            cnd.i32(I(g(r, k)))
        cnd.u8(I(g(r, "flags")))
    sec["COND"] = cnd.b
    # ---- WPS2: waypoints with their scripts (creature_movement by spawn guid, _template by entry,
    # _special by id: what START_WAYPOINTS picks)
    guids = {x for x in getattr(build_creature_ai, "guids", set())}
    wp = {}
    for r in tables.get("creature_movement", []):
        gid = I(g(r, "id"))
        if gid in guids:
            wp.setdefault((0, gid), []).append(r)
    for r in tables.get("creature_movement_template", []):
        e = I(g(r, "entry"))
        if e in used_set:
            wp.setdefault((1, e), []).append(r)
    for r in tables.get("creature_movement_special", []):
        wp.setdefault((2, I(g(r, "id"))), []).append(r)
    wb = Bin()
    wb.u32(len(wp))
    for (kind, key), pts in sorted(wp.items()):
        pts.sort(key=lambda r: I(g(r, "point")))
        wb.u8(kind); wb.u32(key); wb.u16(len(pts))
        for r in pts:
            wb.f32(F(g(r, "position_x"))); wb.f32(F(g(r, "position_y"))); wb.f32(F(g(r, "position_z")))
            wb.f32(F(g(r, "orientation"))); wb.u32(I(g(r, "waittime"))); wb.u32(I(g(r, "script_id", default=0)))
    sec["WPS2"] = wb.b
    # WPWD: the points with a wander_distance (random moves round the point during its wait): u8 kind, u32 key, u16 index, f32
    wd = []
    for (kind, key), pts in sorted(wp.items()):
        for idx_, r in enumerate(pts):
            w_ = F(g(r, "wander_distance", default=0))
            if w_ > 0:
                wd.append((kind, key, idx_, w_))
    wdb = Bin()
    wdb.u32(len(wd))
    for kind, key, idx_, w_ in wd:
        wdb.u8(kind); wdb.u32(key); wdb.u16(idx_); wdb.f32(w_)
    sec["WPWD"] = wdb.b
    # ---- GOSP: gossip menus (the creatures' and those scripts switch to), their options and texts (npc_text)
    menu_of = {}
    for e in sorted(used_set):
        t = templates.get(e)
        m = I(g(t, "gossip_menu_id", default=0)) if t else 0
        if m:
            menu_of[e] = m
    menus_by = {}
    for r in tables.get("gossip_menu", []):
        menus_by.setdefault(I(g(r, "entry")), []).append(r)
    opts_by = {}
    for r in tables.get("gossip_menu_option", []):
        opts_by.setdefault(I(g(r, "menu_id")), []).append(r)
    want = set(menu_of.values())
    want.add(0)   # parity r13: menu 0, the default options a menu with no rows of its own falls back to
    # 13b: a gameobject's gossip menu (questgiver data3, goober data19; only its plain gossip options show)
    for r in tables.get("gameobject_template", []):
        typ = I(g(r, "type"))
        m = I(g(r, "data3")) if typ == 2 else I(g(r, "data19")) if typ == 10 else 0
        if m and (m in menus_by or m in opts_by):
            want.add(m)
    want.add(202)   # Kalimdor dungeons: the Disciple of Naralex's menu once the Fanglords are dead (SetDefaultGossipMenuId)
    for (kind, sid, r) in rows:
        if I(g(r, "command")) == 84 and I(g(r, "datalong")):
            want.add(I(g(r, "datalong")))
    menus = set()
    todo = list(want)
    while todo:
        m = todo.pop()
        if m in menus or (m not in menus_by and m not in opts_by):
            continue
        menus.add(m)
        for o in opts_by.get(m, []):
            if I(g(o, "action_menu_id")) > 0:
                todo.append(I(g(o, "action_menu_id")))
    npc_texts = {I(g(r, "ID")): r for r in tables.get("npc_text", [])}
    gb = Bin()
    gb.u32(len(menu_of))
    for e, m in sorted(menu_of.items()):
        gb.u32(e); gb.u32(m)
    mrows = [r for m in sorted(menus) for r in menus_by.get(m, [])]
    gb.u32(len(mrows))
    text_ids = set()
    for r in mrows:
        gb.u32(I(g(r, "entry"))); gb.u32(I(g(r, "text_id"))); gb.u32(I(g(r, "script_id"))); gb.u32(I(g(r, "condition_id")))
        text_ids.add(I(g(r, "text_id")))
    orows = [r for m in sorted(menus) for r in sorted(opts_by.get(m, []), key=lambda r: I(g(r, "id")))]
    gb.u32(len(orows))
    for r in orows:
        gb.u32(I(g(r, "menu_id"))); gb.u32(I(g(r, "id"))); gb.u8(I(g(r, "option_icon")))
        gb.s(str(g(r, "option_text", default="") or "")[:250]); gb.u32(I(g(r, "option_id")))
        gb.u32(I(g(r, "npc_option_npcflag"))); gb.i32(I(g(r, "action_menu_id"))); gb.u32(I(g(r, "action_script_id")))
        gb.u8(I(g(r, "box_coded"))); gb.u32(I(g(r, "box_money"))); gb.s(str(g(r, "box_text", default="") or "")[:250])
        gb.u32(I(g(r, "condition_id")))
    # parity r13: npc_gossip - a spawn's own greeting text when it has no menu (GetGossipTextId)
    ng_rows = sorted({(I(g(r, "npc_guid", "guid")), I(g(r, "textid", "text_id"))) for r in tables.get("npc_gossip", [])})
    ng_rows = [(guid, t) for guid, t in ng_rows if guid and t in npc_texts]
    text_ids.update(t for _, t in ng_rows)
    text_ids.update(SCOURGE_NPC_TEXTS)   # stage 4: npc_argent_emissary's menu bodies (a C++ gossip tree)
    trows = [npc_texts[t] for t in sorted(text_ids) if t in npc_texts]
    gb.u32(len(trows))
    for r in trows:
        gb.u32(I(g(r, "ID")))
        for k in range(8):
            b = I(g(r, f"BroadcastTextID{k}")); gb.u32(b); gb.f32(F(g(r, f"Probability{k}")))
            if b:
                texts.add(b)
    gb.u32(len(ng_rows))   # trailing block: older readers stop at the npc_texts
    for guid, t in ng_rows:
        gb.u32(guid); gb.u32(t)
    sec["GOSP"] = gb.b
    # ---- GPOI (13c): points_of_interest the options' action_poi_id names, and which option names which
    poi_rows = {I(g(r, "entry")): r for r in tables.get("points_of_interest", [])}
    links = [(I(g(r, "menu_id")), I(g(r, "id")), I(g(r, "action_poi_id"))) for r in orows if I(g(r, "action_poi_id")) in poi_rows]
    pb = Bin()
    used_poi = sorted({p for _, _, p in links})
    pb.u32(len(used_poi))
    for p in used_poi:
        r = poi_rows[p]
        pb.u32(p); pb.f32(F(g(r, "x"))); pb.f32(F(g(r, "y"))); pb.u32(I(g(r, "icon"))); pb.u32(I(g(r, "flags"))); pb.u32(I(g(r, "data")))
        pb.s(str(g(r, "icon_name", default="") or "")[:250])
    pb.u32(len(links))
    for m, i, p in links:
        pb.u32(m); pb.u32(i); pb.u32(p)
    sec["GPOI"] = pb.b
    # ---- SHOK: quests' start / complete scripts and spell casts; the object spawns' database guids (GOBJ order)
    hk = Bin()
    qh = [q for q in quests_out if q.get("startScript") or q.get("completeScript") or any(q.get("spellCasts", []))]
    hk.u32(len(qh))
    for q in qh:
        hk.u32(q["id"]); hk.u32(q.get("startScript", 0)); hk.u32(q.get("completeScript", 0))
        for sp in (q.get("spellCasts") or [0, 0, 0, 0])[:4]:
            hk.u32(sp)
    hk.u32(len(go_spawns))
    for sp in go_spawns:
        hk.u32(sp.get("guid", 0))
    sec["SHOK"] = hk.b
    # ---- ESCT: escorts (script_waypoint): the creature, its quest, faction, the path
    kept = {q["id"] for q in quests_out}
    quest_of = {}
    for r in tables.get("creature_questrelation", []):
        e, qid = I(g(r, "id")), I(g(r, "quest"))
        if qid in kept:
            quest_of.setdefault(e, []).append(qid)
    pts_by = {}
    for r in tables.get("script_waypoint", []):
        pts_by.setdefault(I(g(r, "entry")), []).append(r)
    # bundle: upstream moved the Disciple of Naralex escort to a DB-script map event
    # (script_waypoint 3678 deleted, script_name cleared); its path is creature_movement_special
    # 367801. The engine hand-runs the ritual, so keep feeding it the escort def from there.
    if 3678 not in pts_by:
        pts_by[3678] = [{"entry": 3678, "pointid": I(g(r, "point")), "location_x": g(r, "position_x"),
                         "location_y": g(r, "position_y"), "location_z": g(r, "position_z"),
                         "waittime": 0}
                        for r in tables.get("creature_movement_special", []) if I(g(r, "id")) == 367801]
    esc_faction = {I(g(r, "creature_id")): I(g(r, "escort_faction")) for r in tables.get("script_escort_data", [])}
    eb = Bin()
    esc = [(e, q) for e in sorted(pts_by) if e in used_set for q in sorted(quest_of.get(e, []))
           if (int(num(g(next((x for x in tables.get("quest_template", []) if I(g(x, "entry")) == q), {}), "SpecialFlags"))) & 2)
           or (e == 9023 and q == 4322)]   # BRD's C++ QuestAccept starts Marshal Windsor's escort
    # (Kalimdor dungeons: escorts no quest starts - the C++ script starts them; quest 0)
    esc += [(e, 0) for e in sorted(pts_by) if e in used_set and (e == 3678 or str(g(templates.get(e), "script_name", default="") or "") in QUESTLESS_ESCORTS)]
    # remainders 45: Willix the Importer's escort (quest 1144, npc_willix_the_importer
    # QuestAccept starts it) never reached the pack - the shipped pack has no escort
    # def for 4500, so accepting the quest started nothing
    if 4500 in pts_by and 4500 in used_set and (4500, 1144) not in esc:
        esc.append((4500, 1144))
    eb.u32(len(esc))
    for e, qid in esc:
        pts = sorted(pts_by[e], key=lambda r: I(g(r, "pointid")))
        eb.u32(e); eb.u32(qid); eb.u32(esc_faction.get(e, 0)); eb.u16(len(pts))
        for r in pts:
            eb.f32(F(g(r, "location_x"))); eb.f32(F(g(r, "location_y"))); eb.f32(F(g(r, "location_z"))); eb.u32(I(g(r, "waittime")))
    sec["ESCT"] = eb.b
    # ---- ESC2 (batch G): the C++ escort scripts' waypoint actions (extract_escorts.py -> escort_scripts.json): lines,
    # ambushes, the point the quest completes at, running; the start / aggro lines
    import json as _json
    jpath = os.path.join(os.path.dirname(os.path.abspath(__file__)), "escort_scripts.json")
    escj = _json.load(open(jpath)) if os.path.exists(jpath) else {}
    escj["__hooks__"] = list(escj.get("__hooks__", [])) + KALIMDOR_HOOKS
    e2 = Bin()
    rows2 = []
    for e in sorted({e for e, _ in esc}):
        t = templates.get(e)
        sn = str(g(t, "script_name", default="") or "") if t else ""
        info = escj.get(sn)
        if not info or sn in ESC2_ENGINE_SPEAKS:
            continue
        if sn in ESC2_NO_AGGRO:
            info = dict(info, aggro=[])
        pts = sorted({I(g(r, "pointid")) for r in pts_by.get(e, [])})
        rows2.append((e, info, pts))
    e2.u32(len(rows2))
    kinds = {"say": 1, "summon": 2, "complete": 3, "run": 4, "cast": 5}
    for e, info, pts in rows2:
        e2.u32(e); e2.u8(2 if info.get("run") is None else (1 if info["run"] else 0))
        e2.u16(len(pts))
        for pid in pts:
            e2.u32(pid)
        for lst in (info.get("start", []), info.get("aggro", [])):
            e2.u8(min(8, len(lst)))
            for x in lst[:8]:
                e2.u32(x); texts.add(x)
        acts = [(int(pid), a) for pid, al in info.get("points", {}).items() for a in al]
        e2.u16(len(acts))
        for pid, a in acts:
            k = kinds.get(a[0], 0)
            e2.u32(pid); e2.u8(k); e2.u32(int(a[1]))
            xyz = a[2:6] if a[0] == "summon" else (0, 0, 0, 0)
            for v in xyz:
                e2.f32(float(v or 0))
            if a[0] == "say":
                texts.add(int(a[1]))
    sec["ESC2"] = e2.b
    texts.update(ESCORT_PORT_TEXTS)
    # ---- HOOK (batch G): event quests the C++ scripts complete - 1 an area trigger, 2 a creature's gossip option, 3 an object
    kept_q = {q["id"] for q in quests_out}
    by_script_c, by_script_g, by_script_a = {}, {}, {}
    for e, t in templates.items():
        sn = str(g(t, "script_name", default="") or "")
        if sn:
            by_script_c.setdefault(sn, []).append(e)
    for r in tables.get("gameobject_template", []):
        sn = str(g(r, "script_name", "ScriptName", default="") or "")
        if sn:
            by_script_g.setdefault(sn, set()).add(I(g(r, "entry")))
    for r in tables.get("scripted_areatrigger", []):
        by_script_a.setdefault(str(g(r, "script_name", default="") or ""), []).append(I(g(r, "entry")))
    hrows = []
    for h in escj.get("__hooks__", []):
        for qid in h.get("quests", []):
            if qid not in kept_q:
                continue
            ids = (by_script_a if h["type"] == "at" else by_script_c if h["type"] == "gossip" else by_script_g).get(h["script"], [])
            for x in sorted(ids):
                hrows.append(({"at": 1, "gossip": 2, "go": 3}[h["type"]], x, qid, h.get("text") or ""))
    hb2 = Bin()
    hb2.u32(len(hrows))
    for k, x, qid, text in hrows:
        hb2.u8(k); hb2.u32(x); hb2.u32(qid); hb2.s(text[:200])
    sec["HOOK"] = hb2.b
    # ---- BTX2: the texts these use that BTXT does not have
    have = getattr(build_creature_ai, "texts", set())
    bt = Bin()
    tr = [r for r in tables.get("broadcast_text", []) if I(g(r, "entry")) in texts and I(g(r, "entry")) not in have]
    bt.u32(len(tr))
    for r in tr:
        bt.u32(I(g(r, "entry"))); bt.s(str(g(r, "male_text", default="") or "")); bt.s(str(g(r, "female_text", default="") or ""))
        bt.u8(I(g(r, "chat_type"))); bt.u32(I(g(r, "language_id"))); bt.u32(I(g(r, "emote_id1")))
    sec["BTX2"] = bt.b
    # ---- BTSN: broadcast_text.sound_id for the texts in the pack (DoScriptText plays it).
    # pack2: `texts` here is only this function's set (SCR2/GOSP/ESC2 lines); the BTXT texts
    # build_creature_ai packed are in `have`, and their sounds were silently left out.
    bt = Bin()
    sounds = {}
    for r in tables.get("broadcast_text", []):
        entry, sound = I(g(r, "entry")), I(g(r, "sound_id"))
        if sound and (entry in texts or entry in have):
            sounds.setdefault(entry, sound)
    bt.u32(len(sounds))
    for entry, sound in sorted(sounds.items()):
        bt.u32(entry); bt.u32(sound)
    sec["BTSN"] = bt.b
    sec["QGRT"] = quest_greeting_section(tables)   # pack7 (Q6): quest_greeting text/emote
    sec["RSVN"] = reserved_name_section(tables)    # pack7 (P1): reserved_name
    sec["ATRG"] = areatrigger_script_section(tables)   # pack7 (T4): areatrigger script/condition/cooldown
    report["counts_scripts2"] = dict(script_rows=len(rows), conditions=len(crows), waypoint_paths=len(wp),
                                     gossip_creatures=len(menu_of), gossip_menus=len(mrows), gossip_options=len(orows),
                                     npc_texts=len(trows), quest_hooks=len(qh), escorts=len(esc))


def build_reputation(tables, used, sec, report, I, F):
    """WoWVita step 7: vMaNGOS ReputationMgr's data (Faction.dbc rows, kill / quest rewards, spillover, requirements)."""
    def newest(rows, key, build_col="build"):
        out = {}
        for r in rows:
            b = I(g(r, build_col, default=0))
            if b > 5875:
                continue
            k = I(g(r, key))
            if k not in out or b >= I(g(out[k], build_col, default=0)):
                out[k] = r
        return out
    fb = Bin()
    fac = newest(tables.get("faction", []), "id")
    fb.u32(len(fac))
    for k, r in sorted(fac.items()):
        fb.u32(k); fb.i32(I(g(r, "reputation_list_id")))
        for j in (1, 2, 3, 4):
            fb.u32(I(g(r, f"base_rep_race_mask{j}")))
        for j in (1, 2, 3, 4):
            fb.u32(I(g(r, f"base_rep_class_mask{j}")))
        for j in (1, 2, 3, 4):
            fb.i32(I(g(r, f"base_rep_value{j}")))
        for j in (1, 2, 3, 4):
            fb.u32(I(g(r, f"reputation_flags{j}")))
        fb.u32(I(g(r, "team"))); fb.s(str(g(r, "name", default="") or ""))
    sec["FACT"] = fb.b
    used_set = set(used)
    ok = {}
    for r in tables.get("creature_onkill_reputation", []):
        e = I(g(r, "creature_id"))
        if e in used_set and (e not in ok or I(g(r, "patch", default=0)) >= I(g(ok[e], "patch", default=0))) and I(g(r, "patch", default=0)) <= 10:
            ok[e] = r
    ob = Bin()
    ob.u32(len(ok))
    for e, r in sorted(ok.items()):
        ob.u32(e)
        ob.u32(I(g(r, "RewOnKillRepFaction1"))); ob.u8(I(g(r, "MaxStanding1"))); ob.u8(I(g(r, "IsTeamAward1"))); ob.i32(I(g(r, "RewOnKillRepValue1")))
        ob.u32(I(g(r, "RewOnKillRepFaction2"))); ob.u8(I(g(r, "MaxStanding2"))); ob.u8(I(g(r, "IsTeamAward2"))); ob.i32(I(g(r, "RewOnKillRepValue2")))
        ob.u8(I(g(r, "TeamDependent")))
    sec["OKRP"] = ob.b
    sb = Bin()
    sp = tables.get("reputation_spillover_template", [])
    sb.u32(len(sp))
    for r in sp:
        sb.u32(I(g(r, "faction")))
        for j in (1, 2, 3, 4):
            sb.u32(I(g(r, f"faction{j}"))); sb.f32(F(g(r, f"rate_{j}"))); sb.u8(I(g(r, f"rank_{j}")))
    sec["RSPL"] = sb.b
    qb = Bin()
    qs = newest(tables.get("quest_template", []), "entry", "patch")
    rows = []
    for k, r in sorted(qs.items()):
        vals = [I(g(r, f"RewRepFaction{j}")) for j in range(1, 6)]
        if any(vals) or I(g(r, "RequiredMinRepFaction")) or I(g(r, "RequiredMaxRepFaction")) or I(g(r, "RepObjectiveFaction")):
            rows.append((k, r))
    qb.u32(len(rows))
    for k, r in rows:
        qb.u32(k)
        for j in range(1, 6):
            qb.u32(I(g(r, f"RewRepFaction{j}"))); qb.i32(I(g(r, f"RewRepValue{j}")))
        qb.u32(I(g(r, "RequiredMinRepFaction"))); qb.i32(I(g(r, "RequiredMinRepValue")))
        qb.u32(I(g(r, "RequiredMaxRepFaction"))); qb.i32(I(g(r, "RequiredMaxRepValue")))
        qb.u32(I(g(r, "RepObjectiveFaction"))); qb.i32(I(g(r, "RepObjectiveValue")))
    sec["QREP"] = qb.b
    kb_ = Bin()   # Kalimdor audit: QSKL - u32 n, {u32 quest, u16 skill, u16 value} (SatisfyQuestSkill)
    sk_rows = [(k, I(g(r, "RequiredSkill")), I(g(r, "RequiredSkillValue"))) for k, r in sorted(qs.items()) if I(g(r, "RequiredSkill"))]
    kb_.u32(len(sk_rows))
    for k, sk, sv in sk_rows:
        kb_.u32(k); kb_.u16(sk); kb_.u16(sv)
    sec["QSKL"] = kb_.b
    ib = Bin()
    its = newest(tables.get("item_template", []), "entry", "patch")
    rows = [(k, r) for k, r in sorted(its.items()) if I(g(r, "required_reputation_faction"))]
    ib.u32(len(rows))
    for k, r in rows:
        ib.u32(k); ib.u32(I(g(r, "required_reputation_faction"))); ib.u8(I(g(r, "required_reputation_rank")))
    sec["IREP"] = ib.b
    report["counts_rep"] = dict(factions=len(fac), onkill=len(ok), spillover=len(sp))


def build_dungeons(tables, sec, report, I, F):
    """WoWVita step 7: area triggers that teleport, maps (instances), graveyards by zone, exploration triggers."""
    tb = Bin()
    tp = {}
    for r in tables.get("areatrigger_teleport", []):
        k = I(g(r, "id"))
        if I(g(r, "patch", default=0)) <= 10 and (k not in tp or I(g(r, "patch", default=0)) >= I(g(tp[k], "patch", default=0))):
            tp[k] = r
    tb.u32(len(tp))
    for k, r in sorted(tp.items()):
        tb.u32(k); tb.u16(I(g(r, "required_level"))); tb.u32(I(g(r, "required_condition"))); tb.u32(I(g(r, "target_map")))
        for c in ("target_position_x", "target_position_y", "target_position_z", "target_orientation"):
            tb.f32(F(g(r, c)))
        tb.s(str(g(r, "name", default="") or "")); tb.s(str(g(r, "message", default="") or ""))
    sec["ATTP"] = tb.b
    mb = Bin()
    mt = {}
    for r in tables.get("map_template", []):
        k = I(g(r, "entry"))
        if I(g(r, "patch", default=0)) <= 10 and (k not in mt or I(g(r, "patch", default=0)) >= I(g(mt[k], "patch", default=0))):
            mt[k] = r
    mb.u32(len(mt))
    for k, r in sorted(mt.items()):
        mb.u32(k); mb.u32(I(g(r, "parent"))); mb.u8(I(g(r, "map_type"))); mb.u32(I(g(r, "linked_zone")))
        mb.u16(I(g(r, "player_limit"))); mb.u32(I(g(r, "reset_delay")))
        mb.i32(I(g(r, "ghost_entrance_map"))); mb.f32(F(g(r, "ghost_entrance_x"))); mb.f32(F(g(r, "ghost_entrance_y")))
        mb.s(str(g(r, "map_name", default="") or ""))
    sec["MAPT"] = mb.b
    gb = Bin()
    gy = [r for r in tables.get("game_graveyard_zone", []) if I(g(r, "build_min", default=0)) <= 5875]
    gb.u32(len(gy))
    for r in gy:
        gb.u32(I(g(r, "id"))); gb.u32(I(g(r, "ghost_zone"))); gb.u32(I(g(r, "faction")))
    sec["GYZN"] = gb.b
    qb = Bin()
    aq = tables.get("areatrigger_involvedrelation", [])
    qb.u32(len(aq))
    for r in aq:
        qb.u32(I(g(r, "id"))); qb.u32(I(g(r, "quest")))
    sec["ATQR"] = qb.b
    # WoWVita: the weather of each zone (vMaNGOS game_weather: rain / snow / storm chances per season, %)
    wb = Bin()
    wz = tables.get("game_weather", [])
    wb.u32(len(wz))
    cols = [f"{s}_{k}_chance" for s in ("spring", "summer", "fall", "winter") for k in ("rain", "snow", "storm")]
    for r in sorted(wz, key=lambda r: I(g(r, "zone"))):
        wb.u32(I(g(r, "zone")))
        for c in cols: wb.u8(max(0, min(100, I(g(r, c)))))
    sec["WTHR"] = wb.b
    report["counts_dungeons"] = dict(teleports=len(tp), maps=len(mt), graveyards=len(gy), explore=len(aq), weather=len(wz))

def build_vendors2(tables, sec, report, pack_items, vendor_entries):
    """VND2: whole vendor lists in npc_vendor slot order, limited-stock goods included (VEND left them out): u32 n,
    n x {u32 creature, u16 count, count x {u32 item, u16 buy count, u16 maxcount, u32 incrtime, u8 itemflags,
    u32 condition_id}}. The engine restocks a limited item by its buy count every incrtime seconds
    (Creature::UpdateVendorItemCurrentCount) and hides goods the player may not see (Player::IsVendorItemVisible)."""
    direct, tmpl = {}, {}
    for r in tables.get("npc_vendor", []):
        direct.setdefault(int(num(g(r, "entry"))), []).append(r)
    for r in tables.get("npc_vendor_template", []):
        tmpl.setdefault(int(num(g(r, "entry"))), []).append(r)
    ctpl = newest_patch(tables.get("creature_template", []), ("entry",))
    itpl = newest_patch(tables.get("item_template", []), ("entry",))
    out, limited, kinds = [], 0, {}
    for e in sorted(vendor_entries):
        rows = [(r, 1) for r in direct.get(e, [])]
        vt = int(num(g(ctpl.get(e, {}), "VendorTemplateId", "vendor_id")))
        if vt:
            rows += [(r, 2) for r in tmpl.get(vt, [])]
        goods, seen = [], set()
        for r, kind in sorted(rows, key=lambda rk: int(num(g(rk[0], "slot", default=0)))):
            item = int(num(g(r, "item")))
            if item not in pack_items:
                continue
            kinds.setdefault(e, {})[item] = kinds.get(e, {}).get(item, 0) | kind
            if item in seen:
                continue
            seen.add(item)
            mc = max(0, int(num(g(r, "maxcount", default=0))))
            limited += 1 if mc else 0
            goods.append((item, max(1, int(num(g(itpl.get(item, {}), "BuyCount", "buy_count", default=1)))), min(65535, mc),
                          max(0, int(num(g(r, "incrtime", default=0)))), int(num(g(r, "itemflags", default=0))) & 0xFF,
                          max(0, int(num(g(r, "condition_id", default=0))))))
        if goods:
            out.append((e, goods[:255]))
    b = Bin()
    b.u32(len(out))
    for e, goods in out:
        b.u32(e); b.u16(len(goods))
        for item, bc, mc, it, fl, cond in goods:
            b.u32(item); b.u16(min(65535, bc)); b.u16(mc); b.u32(it); b.u8(fl); b.u32(cond)
    sec["VND2"] = b.b
    # VNDK (parity r13): which list each good is on, so a vendor option's menu type (1 normal /
    # 2 template, "seasonal fare" beside "goods") can show only its own list
    kb = Bin()
    krows = [(e, [(item, kinds[e][item]) for item, *_ in goods if item in kinds.get(e, {})]) for e, goods in out if kinds.get(e)]   # in goods order, so the 255 cap never drops a shown good's kind
    kb.u32(len(krows))
    for e, items in krows:
        kb.u32(e); kb.u16(min(255, len(items)))
        for item, kind in items[:255]:
            kb.u32(item); kb.u8(kind)
    sec["VNDK"] = kb.b
    report["vendors2"] = dict(vendors=len(out), limited=limited)
    return out, limited


def build_quest_xp(tables, sec, report):
    """QRXP: quest_template.RewXP, the experience vMaNGOS gives for a quest (Quest::XPValue scales it down for players 6+
    levels above the quest). Quests without a row give none. u32 n, n x {u32 quest, u32 xp}."""
    rows = newest_patch(tables.get("quest_template", []), ("entry",))
    xp = sorted((e, int(num(g(r, "RewXP", default=0)))) for e, r in rows.items() if int(num(g(r, "RewXP", default=0))) > 0)
    b = Bin()
    b.u32(len(xp))
    for e, v in xp:
        b.u32(e); b.u32(v)
    sec["QRXP"] = b.b
    report["quest_xp"] = len(xp)
    return xp


def build_item_required_spell(tables, sec, report):
    """IRSP: item_template.required_spell, a spell the player must know to use the item (Player::CanUseItem:
    EQUIP_ERR_NO_REQUIRED_PROFICIENCY) - the engineers' goggles, the specialisation patterns. u32 n, n x {u32 item, u32 spell}."""
    its = newest_patch(tables.get("item_template", []), ("entry",))
    rows = sorted((e, int(num(g(r, "required_spell", default=0)))) for e, r in its.items() if int(num(g(r, "required_spell", default=0))) > 0)
    b = Bin()
    b.u32(len(rows))
    for e, sp in rows:
        b.u32(e); b.u32(sp)
    sec["IRSP"] = b.b
    report["item_required_spell"] = len(rows)
    return rows


def build_item_required_target(tables, sec, report):
    """IRTG: item_required_target (Item::IsTargetValidForItemUse, checked in HandleUseItemOpcode
    before the cast: SPELL_FAILED_BAD_TARGETS). u32 n, n x {u32 item, u8 type (1 a living creature
    of the entry, 2 a dead one), u32 target entry}. The table was not WANTED, so a rebuild
    discarded it and such an item worked on anything. Rows vMaNGOS rejects at load
    (LoadItemRequiredTarget: type past MAX_ITEM_REQ_TARGET_TYPE) are left out."""
    rows = []
    for r in tables.get("item_required_target", []):
        item, typ, tgt = int(num(g(r, "entry"))), int(num(g(r, "type"))), int(num(g(r, "target_entry")))
        if item and tgt and 1 <= typ <= 2:
            rows.append((item, typ, tgt))
    rows = sorted(set(rows))
    b = Bin()
    b.u32(len(rows))
    for item, typ, tgt in rows:
        b.u32(item); b.u8(typ); b.u32(tgt)
    sec["IRTG"] = b.b
    report["item_required_target"] = len(rows)
    return rows


def item_object_check_sections(tables):
    """r17 (PARITY_REMAINING section 3 items 16/22): the checks the pack did not carry.
    IRNK item_template.required_honor_rank / required_city_rank (Player::CanUseItem
    CANT_EQUIP_RANK, BuyItemFromVendor BUY_ERR_RANK_REQUIRE): u32 n, {u32 item, u8 honor, u8 city}.
    GORQ gameobject_requirement (GameObject::IsUseRequirementMet): {u32 go guid, u8 type, u32 req guid}.
    GPL2 pool chance (pool_gameobject.chance, else pool_gameobject_template.chance by entry;
    PoolGroup::RollOne) and the respawn range's top (gameobject.spawntimesecsmax;
    GameObjectData::GetRandomRespawnTime): {u32 go guid, f32 chance, u32 respawnMaxMs},
    only spawns with a chance or a range. GOSN gameobject_template.script_name by entry:
    {u32 entry, string name} - the name the hand ports answer to, now in the pack."""
    its = newest_patch(tables.get("item_template", []), ("entry",))
    rows = sorted((e, int(num(g(r, "required_honor_rank", default=0))), int(num(g(r, "required_city_rank", default=0))))
                  for e, r in its.items()
                  if num(g(r, "required_honor_rank", default=0)) or num(g(r, "required_city_rank", default=0)))
    b = Bin(); b.u32(len(rows))
    for e, honor, city in rows:
        b.u32(e); b.u8(honor); b.u8(city)
    out = {"IRNK": bytes(b.b)}
    rows = sorted({(int(num(g(r, "guid"))), int(num(g(r, "reqType"))), int(num(g(r, "reqGuid"))))
                   for r in tables.get("gameobject_requirement", []) if num(g(r, "guid"))})
    b = Bin(); b.u32(len(rows))
    for guid, typ, req in rows:
        b.u32(guid); b.u8(typ); b.u32(req)
    out["GORQ"] = bytes(b.b)
    chance_guid = {int(num(g(r, "guid"))): num(g(r, "chance")) for r in tables.get("pool_gameobject", [])}
    chance_entry = {int(num(g(r, "id"))): num(g(r, "chance")) for r in tables.get("pool_gameobject_template", [])}
    rows = []
    for r in tables.get("gameobject", []):
        guid, entry = int(num(g(r, "guid"))), int(num(g(r, "id", "entry")))
        if not guid:
            continue
        chance = chance_guid.get(guid, 0) or chance_entry.get(entry, 0)
        lo, hi = int(num(g(r, "spawntimesecsmin", "spawntimesecs", default=0))), int(num(g(r, "spawntimesecsmax", default=0)))
        respawn_max = hi * 1000 if lo > 0 and hi > lo else 0
        if chance or respawn_max:
            rows.append((guid, float(chance), respawn_max))
    rows = sorted(set(rows))
    b = Bin(); b.u32(len(rows))
    for guid, chance, respawn_max in rows:
        b.u32(guid); b.f32(chance); b.u32(respawn_max)
    out["GPL2"] = bytes(b.b)
    gts = newest_patch(tables.get("gameobject_template", []), ("entry",))
    rows = sorted((e, str(g(r, "script_name", default="") or "")) for e, r in gts.items()
                  if str(g(r, "script_name", default="") or ""))
    b = Bin(); b.u32(len(rows))
    for e, name in rows:
        b.u32(e); b.s(name)
    out["GOSN"] = bytes(b.b)
    return out


def build_item_object_checks(tables, sec, report):
    sections = item_object_check_sections(tables)
    sec.update(sections)
    report["item_object_checks"] = {tag: len(raw) for tag, raw in sections.items()}
    return sections


def build_pet_names(tables, sec, report):
    """PNGN: pet_name_generation (ObjectMgr::LoadPetNames / GeneratePetName: a summoned demon's
    name is a random half-0 word + a random half-1 word for its entry; an entry with either half
    empty falls back to the family/template name). u32 n, n x {u32 entry, u8 half, string word},
    in dump order (the lists GeneratePetName picks from). The table was not WANTED, so every
    demon was just "Voidwalker" / "Imp" / ..."""
    rows = []
    for r in tables.get("pet_name_generation", []):
        entry, word = int(num(g(r, "entry"))), str(g(r, "word", default="") or "")
        if entry and word:
            rows.append((entry, 1 if int(num(g(r, "half"))) else 0, word))
    b = Bin()
    b.u32(len(rows))
    for entry, half, word in rows:
        b.u32(entry); b.u8(half); b.s(word)
    sec["PNGN"] = b.b
    report["pet_name_parts"] = len(rows)
    return rows


def build_trainer_greetings(tables, sec, report):
    """TGRT: npc_trainer_greeting (ObjectMgr::LoadTrainerGreetings / SendTrainerList: the
    trainer window's greeting line for that creature entry, instead of the generic hello).
    u32 n, n x {u32 entry, string content_default}, sorted by entry, last row winning as
    upstream's map assignment does. The table was not WANTED, so a rebuild discarded it and
    every trainer said the stand-in line. An empty content_default row is kept: upstream
    sends that empty greeting rather than the generic one. The content_loc1..8 columns are
    not carried (no db-locale surface offline; the LTXT language packs are separate)."""
    rows = {}
    for r in tables.get("npc_trainer_greeting", []):
        entry = int(num(g(r, "entry")))
        if entry:
            rows[entry] = str(g(r, "content_default", default="") or "")
    b = Bin()
    b.u32(len(rows))
    for entry in sorted(rows):
        b.u32(entry); b.s(rows[entry])
    sec["TGRT"] = b.b
    report["trainer_greetings"] = len(rows)
    return rows


def build_disabled_spawns(tables, sec, report):
    """SPDS: the creature and object spawns vMaNGOS leaves out until a script loads them (spawn_flags SPAWN_FLAG_DISABLED,
    0x02: Creature / GameObject::LoadFromDB without force) - the Dungeon Set 2 bosses' copies, Andorov's party ...
    u32 n, n creature guids; u32 m, m object guids."""
    def flags(r):
        try:
            return int(num(g(r, "spawn_flags", default=0)))
        except (TypeError, ValueError):
            return 0
    cr = sorted({int(num(g(r, "guid"))) for r in tables.get("creature", []) if flags(r) & 2})
    go = sorted({int(num(g(r, "guid"))) for r in tables.get("gameobject", []) if flags(r) & 2})
    b = Bin()
    b.u32(len(cr))
    for x in cr: b.u32(x)
    b.u32(len(go))
    for x in go: b.u32(x)
    sec["SPDS"] = b.b
    report["disabled_spawns"] = dict(creatures=len(cr), objects=len(go))
    return cr, go


def build_inhabit(tables, entries, sec):
    """INHB: creature_template.inhabit_type (1 ground, 2 water, 4 air; Creature::CanWalk / CanSwim / CanFly) of the creatures
    in the pack, but those of the default 3 (ground and water): u32 n, then n x (u32 entry, u8 inhabit type)."""
    templates = newest_patch(tables.get("creature_template", []), ("Entry", "entry"))
    rows = []
    for e in sorted(entries):
        t = templates.get(e)
        v = int(num(g(t, "inhabit_type", default=3))) & 7 if t else 3
        if v != 3 and v != 0:
            rows.append((e, v))
    b = Bin()
    b.u32(len(rows))
    for e, v in rows:
        b.u32(e); b.u8(v)
    sec["INHB"] = b.b
    return len(rows)


def build_equipment(tables, crea_entries, guids, sec, report):
    """CEQP: creature weapons (vMaNGOS creature_equip_template / Creature::LoadEquipment / SetVirtualItem).
    u32 n, then (u32 equipment id, u8 n, then (u16 probability, 3 x (u32 display, u32 info0, u32 info1))): info0 is the
    item's class | subclass << 8 | material << 16 | inventory type << 24, info1 its sheath (UNIT_VIRTUAL_ITEM_INFO);
    u32 n, then (u32 creature entry, u32 equipment id) from creature_template.equipment_id;
    u32 n, then (u32 spawn guid, i32 equipment id) from creature_addon.equipment_id where it is not -1 (0: none)."""
    def I(v):
        return int(num(v))
    items = newest_patch(tables.get("item_template", []), ("entry",))
    def slot(item):
        r = items.get(item) if item else None
        if not r:
            return (0, 0, 0)
        info0 = (I(g(r, "class")) & 0xFF) | (I(g(r, "subclass")) & 0xFF) << 8 | (I(g(r, "material")) & 0xFF) << 16 | (I(g(r, "inventory_type")) & 0xFF) << 24
        return (I(g(r, "display_id")), info0, I(g(r, "sheath")) & 0xFF)
    templates = newest_patch(tables.get("creature_template", []), ("Entry", "entry"))
    by_creature = {}
    for e in sorted(crea_entries):
        eq = I(g(templates.get(e, {}), "equipment_id", default=0))
        if eq:
            by_creature[e] = eq
    ad = {}
    for r in tables.get("creature_addon", []):
        gid = I(g(r, "guid"))
        if gid in guids and I(g(r, "patch", default=0)) <= 10:
            if gid not in ad or I(g(r, "patch", default=0)) >= I(g(ad[gid], "patch", default=0)):
                ad[gid] = r
    by_spawn = {gid: I(g(r, "equipment_id", default=-1)) for gid, r in ad.items() if I(g(r, "equipment_id", default=-1)) >= 0}
    wanted = set(by_creature.values()) | {v for v in by_spawn.values() if v}
    wanted |= {12070, 12071, 12072}   # remainders 29: Cho'Rush's priest / shaman / mage sets (boss_chorush LoadEquipment, rolled per instance)
    # (script command 19 SET_EQUIPMENT names items directly: their display comes from ITEM / the client's item cache)
    rows = {}
    for r in tables.get("creature_equip_template", []):
        eid = I(g(r, "entry"))
        if eid not in wanted or not (I(g(r, "patch_min", default=0)) <= 10 <= I(g(r, "patch_max", default=10))):
            continue
        rows.setdefault(eid, []).append((min(0xFFFF, I(g(r, "probability", default=1))), [slot(I(g(r, f"item{k}"))) for k in (1, 2, 3)]))
    b = Bin()
    b.u32(len(rows))
    for eid in sorted(rows):
        ents = rows[eid][:255]
        b.u32(eid); b.u8(len(ents))
        for prob, slots in ents:
            b.u16(prob)
            for d, i0, i1 in slots:
                b.u32(d); b.u32(i0); b.u32(i1)
    b.u32(len(by_creature))
    for e, eq in sorted(by_creature.items()):
        b.u32(e); b.u32(eq)
    b.u32(len(by_spawn))
    for gid, eq in sorted(by_spawn.items()):
        b.u32(gid); b.i32(eq)
    sec["CEQP"] = b.b
    # (script command 19 names items directly: the display of every item an equipment script sets)
    script_items = set()
    for t in ("generic_scripts", "creature_movement_scripts", "event_scripts", "gossip_scripts", "quest_start_scripts",
              "quest_end_scripts", "spell_scripts", "gameobject_scripts", "creature_spells_scripts", "creature_ai_scripts"):
        for r in tables.get(t, []):
            if I(g(r, "command", default=-1)) == 19:
                for k in ("dataint", "dataint2", "dataint3"):
                    v = I(g(r, k, default=0))
                    if v > 0:
                        script_items.add(v)
    si = sorted(x for x in script_items if x in items)
    b2 = Bin(); b2.u32(len(si))
    for it in si:
        d, i0, i1 = slot(it)
        b2.u32(it); b2.u32(d); b2.u32(i0); b2.u32(i1)
    sec["CEQI"] = b2.b
    report.setdefault("counts", {})["equipment"] = len(rows)
    return rows


def build(tables, factions, map_id, report, player_faction=1, maps=None, translations_ptbr=None):
    maps = shipped_maps(set(maps) if maps else {map_id}, report)   # one pack for several continents (MAP2)
    sample = build_sample()
    templates = newest_patch(tables.get("creature_template", []), ("Entry", "entry"))
    items_db = newest_patch(tables.get("item_template", []), ("entry",))
    models = {int(num(g(r, "modelid", "display_id"))): r
              for r in tables.get("creature_model_info", []) + tables.get("creature_display_info_addon", [])}

    # ---- spawns of the map (vMaNGOS: patch_min/patch_max; only those of the last patch)
    spawn_rows = []
    spawn_maps = []
    spawn_extra = []   # WoWVita step 6: (db guid, wander distance, movement type) of each spawn, in spawn order
    skipped_invisible = 0
    hidden_spawns = []   # batch I: SPWH - spawns of invisible triggers (server-side only)
    spawn_entry = {}   # CMaNGOS: id 0 = one of several entries (creature_spawn_entry); the spawn guid picks one
    for r in tables.get("creature_spawn_entry", []):
        spawn_entry.setdefault(int(num(g(r, "guid"))), []).append(int(num(g(r, "entry"))))
    for r in tables.get("creature", []):
        if int(num(g(r, "map"))) not in maps:
            continue
        pmax = g(r, "patch_max", default=None)
        if pmax is not None and int(num(pmax)) < 10:
            continue
        entry = int(num(g(r, "id", "id1", "entry")))
        alts = [x for x in (entry, int(num(g(r, "id2", default=0))), int(num(g(r, "id3", default=0))),
                            int(num(g(r, "id4", default=0))), int(num(g(r, "id5", default=0)))) if x]
        if len(alts) > 1:   # vMaNGOS: id2-id5 - the spawn is one of them (Creature::ChooseCreatureId); the guid picks
            entry = alts[int(num(g(r, "guid"))) % len(alts)]
        if not entry:
            choices = sorted(spawn_entry.get(int(num(g(r, "guid"))), []))
            if choices:
                entry = choices[int(num(g(r, "guid"))) % len(choices)]
        t = templates.get(entry)
        if not t:
            report["warn"].append(f"spawn of unknown creature {entry}")
            continue
        unit_flags = int(num(g(t, "UnitFlags", "unit_flags")))
        extra = int(num(g(t, "ExtraFlags", "flags_extra")))
        name = str(g(t, "Name", "name", default=""))
        display = [int(num(g(t, f"ModelId{i}", f"display_id{i}", f"modelid_{i}"))) for i in (1, 2, 3, 4)]
        hidden_ = 0
        if (not any(display) or unit_flags & 0x02000000 or extra & 0x80
                or "trigger" in name.lower() or "(only gm" in name.lower() or name.startswith("[")):
            # batch I: an invisible trigger / bunny (a quest's spell target, a script's caster) is kept as a server-side
            # spawn the client never sees; GM-only and test creatures, and ones without a model, stay out
            if not any(display) or "(only gm" in name.lower() or name.startswith("["):
                skipped_invisible += 1
                continue
            hidden_ = 1
        respawn = int(num(g(r, "spawntimesecsmin", "spawntimesecs", "spawntimesecsmax", default=300)))
        if hidden_: hidden_spawns.append(len(spawn_rows))
        spawn_rows.append((entry, num(g(r, "position_x")), num(g(r, "position_y")), num(g(r, "position_z")),
                           num(g(r, "orientation")), max(5000, respawn * 1000)))
        spawn_maps.append(int(num(g(r, "map"))))
        spawn_extra.append((int(num(g(r, "guid"))), float(num(g(r, "wander_distance", "spawndist", default=0))),
                            int(num(g(r, "movement_type", "MovementType", default=0)))))
    used = sorted({s[0] for s in spawn_rows})
    # parity pass: what class spells summon (pets, demons, totems, guardians): their templates come along
    _SUMMON = SUMMON_EFFECTS - {97}   # (class spells; critters come in the any-spell pass below)
    summon_entries = set()
    for r in tables.get("spell_template", []):
        try:
            if int(num(g(r, "build", default=0))) > 5875 or not int(num(g(r, "spellFamilyName", default=0))):
                continue
        except Exception:
            continue
        for k in (1, 2, 3):
            if int(num(g(r, f"effect{k}", default=0))) in _SUMMON:
                e = int(num(g(r, f"effectMiscValue{k}", default=0)))
                if e in templates:
                    summon_entries.add(e)
    for r in tables.get("petcreateinfo_spell", []):
        if int(num(g(r, "entry", default=0))) in templates:
            summon_entries.add(int(num(g(r, "entry"))))
    # batch H: the creatures the hand-ported raid encounters summon (offline_instances.cpp): Majordomo, Ragnaros,
    # the Flamewakers, the Sons of Flame, Onyxia's whelps
    summon_entries.update(e for e in (12018, 11502, 11663, 11664, 12143, 11262) if e in templates)
    # batch I: offline_quest_events.cpp's (Kirtonos, Goggeroc, Murkdeep and his warriors, the Affray's challengers and
    # Big Will, the captured thistle bear)
    summon_entries.update(e for e in (10506, 11920, 10323, 2205, 2206, 6238, 6240, 11836) if e in templates)
    summon_entries.update(e for e in (11583, 14263, 14261, 14264, 14262, 14265, 14302) if e in templates)   # BWL: Nefarian, the drakonids
    summon_entries.update(e for e in (10096, 8925, 8926, 8927, 8928, 8932, 8933, 9027, 9028, 9029, 9030, 9031, 9032,   # the Ring of Law
                                      10439, 11142, 11143, 15517, 15589,
                                      14605, 14662, 14663, 14664, 14666, 14668,
                                      12416, 12420, 12422, 12435,
                                      15725, 15726, 15728, 15334, 15802,
                                      15621, 15933, 15630, 15962, 15667, 15922, 15712, 15718, 15717,
                                      16573, 16698, 16486, 17055, 16981, 16982, 16983, 16984, 17293, 16286, 16290, 16363, 16360, 15989,
                                      15929, 15930, 16803, 16124, 16125, 16126, 16127, 16148, 16149, 16150, 16697, 16474, 17025,
                                      16427, 16428, 16429, 16441, 16775, 16776, 16777, 16778) if e in templates)   # Naxxramas's summons   # AQ's summons   # C'Thun's tentacles   # Razorgore's troops   # Nefarian's bones, totems, infernals   # Ramstein, the Postmaster, Ouro, the Eye
    summon_entries.update(e for e in (8138, 14500, 14482, 14483, 14502, 14506, 14504, 4825, 4978, 4815, 4977, 3636, 5755, 5762, 5763, 3654, 7349, 7351, 7355, 7333, 7329, 7335, 7356, 7789, 7787, 7788, 8876, 8877, 7275, 7796, 7286, 7276, 14353, 11460, 15527, 15514, 15521, 15555, 15546, 15428) if e in templates)   # Kalimdor dungeons' events
    summon_entries.update(e for e in EK_SUMMONS if e in templates)   # Eastern Kingdoms dungeons' events
    summon_entries.update(e for e in EPIC_EVENT_CREATURES if e in templates)   # pack2: Kindal's darters, Eris's event, the Ancients
    summon_entries.update(e for e in AQ_GATE_CREATURES if e in templates)   # A Pawn on the Eternal Board's cast
    summon_entries.update(e for e in ESCORT_PORT_CREATURES if e in templates)   # the four escorts (offline_escorts.cpp)
    summon_entries.update(e for e in (4490, 4100, 11876, 11560, 15625) if e in templates)   # Grenka, the Demon Spirit, Magrami Spectres, the Twilight Corrupter
    summon_entries.update(e for e in CURED_CRITTERS if e in templates)   # Curing the Sick: the cured entry is the objective (see CURED_CRITTERS)
    summon_entries.update(e for e in (15209, 15211, 15212, 15307, 15206, 15207, 15208, 15220, 15203, 15204, 15205, 15305) if e in templates)   # Kalimdor audit: the Silithus wind stones' Templars, Dukes, Lords
    # batch I: what the database scripts and spells summon (a quest's villain called by an object or an item, an escort's
    # ambush, EventAI's adds): their templates come along, so their quests (kill objectives, drops) are kept
    script_tables = ("event_scripts", "quest_start_scripts", "quest_end_scripts", "gossip_scripts", "gameobject_scripts",
                     "spell_scripts", "creature_ai_scripts", "creature_movement_scripts", "generic_scripts")
    for t_ in script_tables:
        for r in tables.get(t_, []):
            try:
                if int(num(g(r, "command", default=-1))) in (10, 27) and int(num(g(r, "datalong", default=0))) in templates:
                    summon_entries.add(int(num(g(r, "datalong"))))   # SUMMON_CREATURE, UPDATE_ENTRY (a kodo tamed ...)
            except Exception:
                pass
    _SUMMON_ANY = SUMMON_EFFECTS
    for r in tables.get("spell_template", []):
        try:
            if int(num(g(r, "build", default=0))) > 5875: continue
            for k in (1, 2, 3):
                if int(num(g(r, f"effect{k}", default=0))) in _SUMMON_ANY:
                    e = int(num(g(r, f"effectMiscValue{k}", default=0)))
                    if e in templates: summon_entries.add(e)
        except Exception:
            continue
    try:   # escort ambushes (extract_escorts.py)
        for k_, v_ in json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "escort_scripts.json"))).items():
            if k_.startswith("__"): continue
            for d_ in v_ if isinstance(v_, list) else [v_]:
                acts_ = list(d_.get("actions", [])) if isinstance(d_, dict) else []
                if isinstance(d_, dict):   # (escort_scripts.json: {point: [actions]})
                    for pa_ in (d_.get("points") or {}).values(): acts_ += pa_
                for a_ in acts_:
                    if isinstance(a_, list) and a_ and a_[0] == "summon" and len(a_) > 1 and int(a_[1]) in templates:
                        summon_entries.add(int(a_[1]))
    except Exception:
        pass
    # the creatures the engine itself names (NPC_X = 8437 constants, summonCreature(8437, ...) calls): net/offline is the list
    try:
        import re as _re2
        _eng2 = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "net", "offline")
        _npc = _re2.compile(r"\bNPC_[A-Z0-9_]+\s*=\s*(\d{3,5})|summonCreature\(\s*(\d{3,5})|summonFor\([^,]*,\s*(\d{3,5})")
        for _f in sorted(os.listdir(_eng2)):
            if not _f.endswith(".cpp"): continue
            for _ln in open(os.path.join(_eng2, _f), errors="ignore"):
                if _ln.lstrip().startswith("//"): continue
                for _m in _re2.finditer(r"\bNPC_[A-Z0-9_]+\s*=\s*(\d{3,6})", _ln): 
                    if int(_m.group(1)) in templates: summon_entries.add(int(_m.group(1)))
                for _m in _re2.finditer(r"(?:summonCreature|summonFor)\(\s*(?:[A-Za-z_*&.>-]+,\s*)?(\d{3,6})", _ln):
                    if int(_m.group(1)) in templates: summon_entries.add(int(_m.group(1)))
                for _m in _re2.finditer(r"constexpr uint32_t[^;]*", _ln):   # (constexpr uint32_t NPC_A = 1, NPC_B = 2, ...: every NPC_ in the line)
                    for _n in _re2.finditer(r"\bNPC_[A-Z0-9_]+\s*=\s*(\d{3,6})", _m.group(0)):
                        if int(_n.group(1)) in templates: summon_entries.add(int(_n.group(1)))
    except OSError:
        pass
    # what SPELL_AURA_TRANSFORM (56) turns a unit into (the Winter Revelers' looks, Hallow's End costumes and candy, the Reindeer,
    # Polymorph's sheep): the template is only read for its model (World::recalcStats), so it comes as a template alone
    transform_targets = set()
    for r in tables.get("spell_template", []):
        try:
            if int(num(g(r, "build", default=0))) > 5875:
                continue
            for k in (1, 2, 3):
                if int(num(g(r, f"effectApplyAuraName{k}", default=0))) == 56:
                    e = int(num(g(r, f"effectMiscValue{k}", default=0)))
                    if e in templates:
                        transform_targets.add(e)
        except (TypeError, ValueError):
            continue
    used = sorted(set(used) | summon_entries)
    transform_only = sorted(transform_targets - set(used))   # (a model alone: no loot, no NPC flags, no quests by it)

    # ---- creature templates
    crea, loot_ids, money_by_loot, factions_used = [], {}, {}, set()
    model_only_set = set(transform_only)
    for entry in list(used) + transform_only:
        t = templates[entry]
        model_only = entry in model_only_set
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
        display = [int(num(g(t, f"ModelId{i}", f"display_id{i}", f"modelid_{i}"))) for i in (1, 2, 3, 4)]
        disp = next(d for d in display if d)
        mi = models.get(disp, {})
        loot = int(num(g(t, "LootId", "loot_id", "lootid")))
        gold = (int(num(g(t, "MinLootGold", "gold_min", "mingold"))), int(num(g(t, "MaxLootGold", "gold_max", "maxgold"))))
        if model_only:
            loot, gold, faction = 0, (0, 0), 35
        if not loot and gold[1] > 0:
            loot = entry            # money only: a table of its own
        if loot:
            loot_ids[loot] = True
            money_by_loot.setdefault(loot, gold)
        factions_used.add(faction)
        scale = num(g(t, "Scale", "scale", default=1.0)) or 1.0
        crea.append(dict(
            entry=entry, name=str(g(t, "Name", "name", default=f"Creature {entry}")),
            sub=str(g(t, "SubName", "subname", default="") or ""), display=disp, mn=mn, mx=mx, faction=faction,
            hp=max(1, hp), armor=int(num(g(t, "Armor", "armor"))),
            xp=xp_for(mn, rank, ctype, num(g(t, "ExperienceMultiplier", "xp_multiplier", default=1.0))),
            dmin=max(1, min(65535, dmin)), dmax=max(1, min(65535, max(dmin, dmax))),
            atk=max(500, int(num(g(t, "MeleeBaseAttackTime", "base_attack_time", "baseattacktime", default=2000)))),
            pt=0, power=max(0, mana), rank=min(4, rank), ctype=min(255, ctype),
            npc=0 if model_only else int(num(g(t, "NpcFlags", "npc_flags", "npcflag"))), scale=scale,
            speed=(num(g(t, "SpeedRun", "speed_run", default=1.14286)) or 1.14286) * 7.0,
            aggro=min(45.0, num(g(t, "detection_range", "Detection", default=20.0)) or 20.0) if faction else 0.0,
            reach=num(g(mi, "combat_reach", default=1.5)) or 1.5,
            bound=num(g(mi, "bounding_radius", default=0.5)) or 0.5,
            loot=loot, skin=0 if model_only else int(num(g(t, "skinning_loot_id", "SkinningLootId", "skinloot"))),
            pick=0 if model_only else int(num(g(t, "pickpocket_loot_id", "PickpocketLootId", "pickpocketloot"))),
            spawn_spell=0 if model_only else int(num(g(t, "spawn_spell_id", default=0))),
            tflags=int(num(g(t, "type_flags", "CreatureTypeFlags"))),
            hpmax=int(num(g(t, "MaxLevelHealth", "health_max", "maxhealth"))),
            manamax=int(num(g(t, "MaxLevelMana", "mana_max", "maxmana")))))

    # ---- loot: one level of reference tables expanded, quest drops left out, max 64 entries per table
    by_entry = {}
    for r in tables.get("creature_loot_template", []):
        by_entry.setdefault(int(num(g(r, "entry"))), []).append(r)
    refs = {}
    for r in tables.get("reference_loot_template", []):
        refs.setdefault(int(num(g(r, "entry"))), []).append(r)

    quest_drops = {}   # loot id -> [(item, chance, min, max)]: dropped only while a quest wants the item

    class LE(tuple):   # (item, chance, min, max) + .grp: its loot group (parity pass; None: rolls on its own)
        grp = None     # + .cond: its condition_id (pack6 LCND; 0: unconditional)

    def le(t, grp, cond=0):
        e = LE(t)
        e.grp = grp
        e.cond = cond
        return e

    # pack6: every *_loot_template row carries a condition_id (LootMgr::LoadLootTable); the
    # exporter dropped it, so a faction/quest/skill-gated drop fell for everyone. A condition
    # the conditions table does not have makes vMaNGOS skip the row at load, so do the same.
    condition_ids = {int(num(g(r, "condition_entry"))) for r in tables.get("conditions", [])}

    def loot_cond(r):
        c = int(num(g(r, "condition_id", default=0)))
        return c if c in condition_ids else (-1 if c else 0)   # -1: unknown condition, skip the row

    def entries_of(rows, scale=1.0, depth=0, lid=None, path="", ref_cond=0):
        out = []
        groups = {}
        for r in rows:
            groups.setdefault(int(num(g(r, "groupid"))), []).append(r)
        for gid, rs in groups.items():
            explicit = sum(max(0.0, num(g(r, "ChanceOrQuestChance", "chance"))) for r in rs)
            zero = [r for r in rs if num(g(r, "ChanceOrQuestChance", "chance")) == 0]
            share = max(0.0, 100.0 - explicit) / len(zero) if (gid and zero) else 100.0
            for r in rs:
                cond = loot_cond(r)
                if cond < 0:
                    continue                                   # a condition the dump lacks: vMaNGOS skips the row
                chance = num(g(r, "ChanceOrQuestChance", "chance"))
                if chance < 0:                                 # a quest drop: in QLOT (see the quests below)
                    if lid is not None:   # (batch I: a reference table's quest drops too)
                        mq = int(num(g(r, "mincountOrRef", "mincount", default=1)))
                        quest_drops.setdefault(lid, []).append((int(num(g(r, "item"))), -chance * scale, max(1, mq),
                                                                max(1, mq, int(num(g(r, "maxcount", default=1)))),
                                                                cond or ref_cond))
                    continue
                if chance == 0:
                    chance = share
                mnc = int(num(g(r, "mincountOrRef", "mincount", default=1)))
                if mnc < 0:
                    # a reference row's condition gates the whole referenced table
                    # (LootTemplate::Process); flattening carries it onto each entry that has
                    # none of its own (both set: the entry's own wins - one field, noted in the audit)
                    if depth < 2 and -mnc in refs:
                        out += entries_of(refs[-mnc], scale * chance / 100.0, depth + 1, lid=lid,
                                          path=f"{path}/{gid}:{-mnc}", ref_cond=cond or ref_cond)
                    continue
                out.append(le((int(num(g(r, "item"))), chance * scale, max(1, mnc),
                               max(1, mnc, int(num(g(r, "maxcount", default=1))))),
                              f"{path}/{gid}" if gid else None, cond or ref_cond))
        return out

    quest_items = set()   # batch I: items quests ask for stay in a table past its 64-entry cut
    for q in tables.get("quest_template", []):
        for k in (1, 2, 3, 4):
            try:
                it_ = int(num(g(q, f"ReqItemId{k}", default=0)))
                if it_: quest_items.add(it_)
            except Exception:
                pass
    loot_tables, item_needed = [], set()
    for lid in sorted(loot_ids):
        ents = [e for e in entries_of(by_entry.get(lid, []), lid=lid) if e[0] in items_db]
        ents.sort(key=lambda e: (e[0] not in quest_items, -e[1]))
        keep_q = [e for e in ents if e[0] in quest_items]
        ents = (keep_q + [e for e in ents if e[0] not in quest_items][:max(0, 64 - len(keep_q))])[:96]
        ents.sort(key=lambda e: -e[1])
        for e in ents:
            item_needed.add(e[0])
        lo, hi = money_by_loot.get(lid, (0, 0))
        loot_tables.append((lid, lo, max(lo, hi), ents))

    # ---- vendors: npc_vendor by creature entry, plus CMaNGOS npc_vendor_template through VendorTemplateId
    direct, tmpl = {}, {}
    for r in tables.get("npc_vendor", []):
        direct.setdefault(int(num(g(r, "entry"))), []).append(r)
    for r in tables.get("npc_vendor_template", []):
        tmpl.setdefault(int(num(g(r, "entry"))), []).append(r)
    vendors = {}
    for t in crea:
        if not (t["npc"] & 0x4):
            continue
        rows = list(direct.get(t["entry"], []))
        vt = int(num(g(templates[t["entry"]], "VendorTemplateId", "vendor_id")))
        if vt:
            rows += tmpl.get(vt, [])
        goods, seen = [], set()
        for r in sorted(rows, key=lambda r: int(num(g(r, "slot", default=0)))):
            item = int(num(g(r, "item")))
            if item in seen or item not in items_db:
                continue
            if int(num(g(r, "maxcount"))) > 0:
                continue                 # limited-stock rarities: left out (no restock timers offline)
            seen.add(item)
            goods.append(item)
        if goods:
            vendors[t["entry"]] = goods[:255]
            item_needed.update(goods)

    # ---- world objects (WoWVita): doors, buttons, quest givers, chests (herbs and ore marked: they need the
    # professions), decorations, chairs, campfires and forges, texts, quest objects, elevators, mailboxes. Pooled spawns
    # (chests, herbs, ore) keep their pool: the core shows max_limit of each at a time.
    go_tmpl = newest_patch(tables.get("gameobject_template", []), ("entry",))
    pool_of = {int(num(g(r, "guid"))): int(num(g(r, "pool_entry"))) for r in tables.get("pool_gameobject", [])}
    pool_of_entry = {int(num(g(r, "id"))): int(num(g(r, "pool_entry"))) for r in tables.get("pool_gameobject_template", [])}
    pool_max = {int(num(g(r, "entry"))): max(1, int(num(g(r, "max_limit", default=1)))) for r in tables.get("pool_template", [])}
    herb_locks, ore_locks = set(), set()
    for e, t in go_tmpl.items():
        if int(num(g(t, "type"))) != 3:
            continue
        nm = str(g(t, "name", default=""))
        lock = int(num(g(t, "data0")))
        if nm in HERBS:
            herb_locks.add(lock)
        elif nm.endswith(" Vein") or nm.endswith(" Deposit"):
            ore_locks.add(lock)
    go_spawns = []
    # (Kalimdor dungeons: an object whose spawntimesecs is negative starts despawned - when a database script respawns it
    # (RESPAWN_GAMEOBJECT) or the engine's port of its C++ script does; the others stay up, as before: state | 0x80)
    respawned_by_script = set()
    for tb in ("event_scripts", "gameobject_scripts", "gossip_scripts", "quest_start_scripts", "quest_end_scripts", "spell_scripts",
               "generic_scripts", "creature_movement_scripts", "creature_ai_scripts"):
        for s_ in tables.get(tb, []):
            if int(num(g(s_, "command"))) == 9:
                respawned_by_script.add(int(num(g(s_, "datalong"))))
    despawned_entries = {179559, 179668, 179669, 179670, 179671, 179672, 179673, 179674, 179681, 20920, 179564, 300400, 300401, 300402, 300403, 300404, 300405}   # tubers, the Gordok Tribute, the Felvine Shards (remainders 46: respawned at Alzzin's death)
    despawned_entries |= EK_DESPAWNED
    for r in tables.get("gameobject", []):
        if int(num(g(r, "map"))) not in maps:
            continue
        pmax = g(r, "patch_max", default=None)
        if pmax is not None and int(num(pmax)) < 10:
            continue
        e = int(num(g(r, "id", "entry")))
        t = go_tmpl.get(e)
        if not t or int(num(g(t, "type"))) not in GO_TYPES:
            continue
        if not int(num(g(t, "displayId", "display_id"))) and int(num(g(t, "type"))) not in GO_NO_MODEL and e not in GO_NO_MODEL_SPAWNS:
            continue
        respawn = int(num(g(r, "spawntimesecsmin", "spawntimesecs", default=300)))
        go_spawns.append(dict(entry=e, x=num(g(r, "position_x")), y=num(g(r, "position_y")), z=num(g(r, "position_z")),
                              o=num(g(r, "orientation")), rot=[num(g(r, f"rotation{i}")) for i in range(4)],
                              respawn=max(5, abs(respawn)) * 1000,
                              pool=pool_of.get(int(num(g(r, "guid"))), 0) or pool_of_entry.get(e, 0),
                              state=(int(num(g(r, "state", default=1))) & 0x7F) | (0x80 if respawn < 0 and (int(num(g(r, "guid"))) in respawned_by_script or e in despawned_entries) else 0),
                              map=int(num(g(r, "map"))),
                              guid=int(num(g(r, "guid")))))
    # (WoWVita step 4: and the objects spells summon - the fishing bobber, rituals, traps - spawned or not)
    summoned = {35591, 152097, 144065, 178964, 178965, 180619, 180647}   # (and Belnistrasz's Brazier, Weegli's charge, Celebras's aura and book: offline_kalimdor_dungeons.cpp)
    summoned |= EK_OBJECTS
    summoned |= engine_summoned_objects()   # what a hand-ported script summons by number (the Ghost Magnet's aura 177749 was missing: no spawn, no spell)
    summoned |= EPIC_EVENT_OBJECTS   # pack2: Eris's light / death posts / slain peasants
    summoned |= AQ_GATE_OBJECTS   # Merithra's Wake
    summoned |= MOBS_OBJECTS      # parity mobs: the cleansed plants
    summoned.update(int(num(g(sp, "id", "entry"))) for _ev, is_go, sp in getattr(drop_event_spawns, "scourge", []) if is_go)   # SCIN's objects
    summoned.update(int(num(g(r, "entry"))) for r in tables.get("transports", []))   # (step 5: ships and zeppelins)
    for r in tables.get("spell_template", []):
        for k in (1, 2, 3):
            if int(num(g(r, f"effect{k}"))) in (50, 76, 86, 104):
                summoned.add(int(num(g(r, f"effectMiscValue{k}"))))
    # remainders 54: a linked trap's template rides too, spawned or not - go_warpwood_pod's script
    # casts its trap's spell straight from the template, and the engine cannot do that (or even
    # spring a spawned trap) when the trap template was left out of the pack
    linked_traps = set()
    for _e in {s["entry"] for s in go_spawns}:
        _t = go_tmpl.get(_e)
        if not _t:
            continue
        _typ = int(num(g(_t, "type")))
        _trap = {1: "data3", 3: "data7", 8: "data2", 10: "data12"}.get(_typ)
        if _trap and int(num(g(_t, _trap))):
            linked_traps.add(int(num(g(_t, _trap))))
    go_used = sorted({s["entry"] for s in go_spawns} | {e for e in summoned | linked_traps if e in go_tmpl})
    go_loot_rows = {}
    for r in tables.get("gameobject_loot_template", []):
        go_loot_rows.setdefault(int(num(g(r, "entry"))), []).append(r)
    go_loot_ids = set()
    go_templates = []
    for e in go_used:
        t = go_tmpl[e]
        typ = int(num(g(t, "type")))
        data = [int(num(g(t, f"data{i}"))) & 0xFFFFFFFF for i in range(24)]
        nm = str(g(t, "name", default=""))
        gather = 0
        if typ == 3:
            gather = 1 if data[0] in herb_locks and nm in HERBS else 2 if data[0] in ore_locks and (nm.endswith(" Vein") or nm.endswith(" Deposit")) else 0
            if data[1]:
                go_loot_ids.add(data[1])
        if typ == 25 and data[1]:   # a fishing hole's own loot (the school's catch)
            go_loot_ids.add(data[1])
        go_templates.append(dict(entry=e, type=typ, display=int(num(g(t, "displayId", "display_id"))),
                                 faction=int(num(g(t, "faction"))), flags=int(num(g(t, "flags"))),
                                 size=num(g(t, "size", default=1.0)) or 1.0, name=nm, data=data, gather=gather,
                                 gold=(int(num(g(t, "mingold"))), int(num(g(t, "maxgold"))))))
    go_loot, go_qloot = [], []
    go_drop_before = dict(quest_drops)
    for lid in sorted(go_loot_ids):
        quest_drops.pop(("go", lid), None)
        rows = go_loot_rows.get(lid, [])
        ents = []
        for r in rows:   # quest-only entries (negative chance) aside, like the creatures'
            ch = num(g(r, "ChanceOrQuestChance", "chance"))
            if ch < 0 and loot_cond(r) >= 0:
                mq = int(num(g(r, "mincountOrRef", "mincount", default=1)))
                go_qloot.append((lid, int(num(g(r, "item"))), -ch, max(1, mq),
                                 max(1, mq, int(num(g(r, "maxcount", default=1)))), loot_cond(r)))
        ents = [x for x in entries_of([r for r in rows if num(g(r, "ChanceOrQuestChance", "chance")) >= 0]) if x[0] in items_db]
        ents.sort(key=lambda x: -x[1])
        ents = ents[:64]
        for x in ents:
            item_needed.add(x[0])
        go_loot.append((lid, ents))
    quest_drops.clear()
    quest_drops.update(go_drop_before)
    go_spawned = set(go_used)

    # ---- WoWVita step 4: skinning (by creature) and fishing (by area / zone) loot, the zones' fishing skill
    skin_rows, fish_rows = {}, {}
    for r in tables.get("skinning_loot_template", []):
        skin_rows.setdefault(int(num(g(r, "entry"))), []).append(r)
    for r in tables.get("fishing_loot_template", []):
        fish_rows.setdefault(int(num(g(r, "entry"))), []).append(r)
    skin_ids = sorted({t["skin"] for t in crea if t["skin"]})
    # batch K: pick pocketing (pickpocketing_loot_template by the creature's pickpocket_loot_id)
    pick_rows = {}
    for r in tables.get("pickpocketing_loot_template", []):
        pick_rows.setdefault(int(num(g(r, "entry"))), []).append(r)
    pick_tables = []
    for lid in sorted({t["pick"] for t in crea if t.get("pick")}):
        ents = [x for x in entries_of(pick_rows.get(lid, [])) if x[0] in items_db]
        ents.sort(key=lambda x: -x[1])
        if ents:
            pick_tables.append((lid, ents[:32]))
            item_needed.update(x[0] for x in ents[:32])
    skin_tables, fish_tables = [], []
    for lid in skin_ids:
        ents = [x for x in entries_of(skin_rows.get(lid, [])) if x[0] in items_db]
        ents.sort(key=lambda x: -x[1])
        if ents:
            skin_tables.append((lid, ents[:32]))
            item_needed.update(x[0] for x in ents[:32])
    for lid in sorted(fish_rows):
        ents = [x for x in entries_of(fish_rows[lid]) if x[0] in items_db]
        ents.sort(key=lambda x: -x[1])
        if ents:
            fish_tables.append((lid, ents[:32]))
            item_needed.update(x[0] for x in ents[:32])
    fish_skill = [(int(num(g(r, "entry"))), int(num(g(r, "skill")))) for r in tables.get("skill_fishing_base_level", [])]

    # ---- quests (WoWVita): those a player can do offline - given and taken by creatures of this map, killing
    # creatures of this map and gathering items its creatures drop or its vendors sell. Left out: exploration /
    # event / escort quests, spell-cast and object objectives, profession and reputation quests.
    spawned = set(used)
    spawned.update(EK_SUMMONS)   # (Eastern Kingdoms dungeons: their summons give and take quests, and count as kills)
    spawned.update(ESCORT_PORT_SUMMONED_GIVERS)   # Rigger Gizelton: summoned by Cork's script, he gives Gizelton Caravan (5943)
    spawned.add(14524)   # pack4: Vartrus the Ancient, summoned by at_irontree_wood - he takes The Ancient Leaf (7632) and gives its follow-ups
    # Scourge Invasion stage 6: event 17's quest set stands only while the invasion runs (SCIN, materialized
    # for a level 60 character), the Shadow of Doom is summoned by the cultists' ritual and the necrotic
    # crystals are left by the city attacks - their quests (9153/9085, the turn-ins, the crystal quests)
    # are completable, so their givers/enders and the Shadow kill objective count as spawned.
    spawned.update(SCOURGE_EVENT17)
    spawned.update((16143, 16431, 16531))
    spawned.update((15209, 15211, 15212, 15307, 15206, 15207, 15208, 15220, 15203, 15204, 15205, 15305))   # Kalimdor audit: the wind stones' summons (offline_kalimdor.cpp) - their kills count
    # batch I: a kill objective a database script credits (SCRIPT_COMMAND_KILL_CREDIT 8): its creature need not be
    # spawned (Kodo Roundup's tamed kodos ...)
    for t_ in ("event_scripts", "quest_start_scripts", "quest_end_scripts", "gossip_scripts", "gameobject_scripts",
               "spell_scripts", "creature_ai_scripts", "creature_movement_scripts", "generic_scripts"):
        for r in tables.get(t_, []):
            try:
                if int(num(g(r, "command", default=-1))) == 8: spawned.add(int(num(g(r, "datalong", default=0))))
            except Exception:
                pass

    givers, enders = {}, {}
    for r in tables.get("creature_questrelation", []):
        e, q = int(num(g(r, "id"))), int(num(g(r, "quest")))
        if e in spawned:
            givers.setdefault(q, []).append(e)
    for r in tables.get("creature_involvedrelation", []):
        e, q = int(num(g(r, "id"))), int(num(g(r, "quest")))
        if e in spawned:
            enders.setdefault(q, []).append(e)
    go_givers, go_enders = {}, {}
    for r in tables.get("gameobject_questrelation", []):
        e, q = int(num(g(r, "id"))), int(num(g(r, "quest")))
        if e in go_spawned:
            go_givers.setdefault(q, []).append(e)
    for r in tables.get("gameobject_involvedrelation", []):
        e, q = int(num(g(r, "id"))), int(num(g(r, "quest")))
        if e in go_spawned:
            go_enders.setdefault(q, []).append(e)
    for q, es in QUEST_GIVER_FIXES.items():   # Call of Water 2986: relations vMaNGOS lacks (see above)
        for e in es:
            if e in spawned and e not in givers.get(q, []):
                givers.setdefault(q, []).append(e)
    for q, es in QUEST_ENDER_FIXES.items():
        for e in es:
            if e in spawned and e not in enders.get(q, []):
                enders.setdefault(q, []).append(e)
    loot_of = {t["entry"]: t["loot"] for t in crea}
    droppable = set()
    for lid, ents in go_loot:
        droppable.update(x[0] for x in ents)
    droppable.update(x[1] for x in go_qloot)
    for lid, _lo, _hi, ents in loot_tables:
        droppable.update(e[0] for e in ents)
    for lid, ds in quest_drops.items():
        droppable.update(d[0] for d in ds)
    for goods in vendors.values():
        droppable.update(goods)
    qrows_all = newest_patch(tables.get("quest_template", []), ("entry",))
    for q in qrows_all.values():   # items handed out by a quest count as obtainable (source items, rewards)
        for k in ("SrcItemId", "RewItemId1", "RewItemId2", "RewItemId3", "RewItemId4", "RewChoiceItemId1", "RewChoiceItemId2",
                  "RewChoiceItemId3", "RewChoiceItemId4", "RewChoiceItemId5", "RewChoiceItemId6"):
            if int(num(g(q, k, default=0))):
                droppable.add(int(num(g(q, k, default=0))))
    # batch I: the other ways an item comes - opened containers, disenchanting, skinning, fishing, letters, the database
    # scripts' CREATE_ITEM, and spells that create it (crafted, conjured, made by using another item)
    for t_ in ("item_loot_template", "disenchant_loot_template", "skinning_loot_template", "pickpocketing_loot_template", "fishing_loot_template", "mail_loot_template"):
        for r in tables.get(t_, []):
            try: droppable.add(int(num(g(r, "item"))))
            except Exception: pass
    for t_ in ("event_scripts", "quest_start_scripts", "quest_end_scripts", "gossip_scripts", "gameobject_scripts",
               "spell_scripts", "creature_ai_scripts", "generic_scripts"):
        for r in tables.get(t_, []):
            try:
                if int(num(g(r, "command", default=-1))) == 17: droppable.add(int(num(g(r, "datalong", default=0))))
            except Exception:
                pass
    for r in tables.get("spell_template", []):
        try:
            if int(num(g(r, "build", default=0))) > 5875: continue
            for k in (1, 2, 3):
                if int(num(g(r, f"effect{k}", default=0))) in (24, 59):   # CREATE_ITEM, CREATE_RANDOM_ITEM
                    droppable.add(int(num(g(r, f"effectItemType{k}", default=0))))
                elif int(num(g(r, f"effectApplyAuraName{k}", default=0))) == 86:   # CHANNEL_DEATH_ITEM (Capture Spirit ...)
                    droppable.add(int(num(g(r, f"effectItemType{k}", default=0))))
        except Exception:
            continue
    droppable.discard(0)
    next_of = {}   # NextQuestId on A: A unlocks B (mangos adds A to B's previous quests)
    for qid, q in qrows_all.items():
        nq = int(num(g(q, "NextQuestId")))
        if nq:   # parity audit Q1: a negative NextQuestId unlocks B while A is active (prev = -A), not dropped
            next_of.setdefault(abs(nq), []).append(qid if nq > 0 else -qid)
    if os.environ.get("W3D_QUEST_DEBUG"):   # (a debug pass: where the items quests need come from)
        src = {}
        def addsrc(tbl, col, tag):
            for r in tables.get(tbl, []):
                try: src.setdefault(int(num(g(r, col))), set()).add(tag)
                except Exception: pass
        for t_ in ("creature_loot_template", "reference_loot_template", "item_loot_template", "gameobject_loot_template",
                   "skinning_loot_template", "fishing_loot_template", "pickpocketing_loot_template", "disenchant_loot_template", "mail_loot_template"):
            addsrc(t_, "item", t_.replace("_loot_template", ""))
        addsrc("npc_vendor", "item", "vendor")
        for r in tables.get("spell_template", []):
            for k in (1, 2, 3):
                if int(num(g(r, f"effect{k}", default=0))) in (24, 59):
                    src.setdefault(int(num(g(r, f"effectItemType{k}", default=0))), set()).add("spell")
        for q in qrows_all.values():
            for k in ("RewItemId1", "RewItemId2", "RewItemId3", "RewItemId4", "RewChoiceItemId1", "RewChoiceItemId2", "RewChoiceItemId3",
                      "RewChoiceItemId4", "RewChoiceItemId5", "RewChoiceItemId6"):
                try: src.setdefault(int(num(g(q, k, default=0))), set()).add("quest reward")
                except Exception: pass
        for t_ in ("event_scripts", "quest_start_scripts", "quest_end_scripts", "gossip_scripts", "gameobject_scripts", "spell_scripts", "creature_ai_scripts", "generic_scripts"):
            for r in tables.get(t_, []):
                if int(num(g(r, "command", default=-1))) == 17: src.setdefault(int(num(g(r, "datalong", default=0))), set()).add("script:" + t_)
        debug_item_src = src
    else:
        debug_item_src = None
    item_givers = set()   # batch I: quests an obtainable item begins ("This Item Begins a Quest")
    for r in tables.get("item_template", []):
        try:
            sq = int(num(g(r, "start_quest", "StartQuest", default=0)))
            if sq and int(num(g(r, "entry"))) in droppable: item_givers.add(sq)
        except Exception:
            pass
    quests_out, skipped = [], {}
    # parity pass: an exploration / event quest is kept when something offline can complete it - an area trigger
    # (areatrigger_involvedrelation) or a script the pack runs (QUEST_EXPLORED, command 7)
    event_done = {int(num(g(r, "quest"))) for r in tables.get("areatrigger_involvedrelation", [])}
    for tab in SCRIPT_TABLES + ("creature_ai_scripts", "generic_scripts"):
        for r in tables.get(tab, []):
            if int(num(g(r, "command"))) == 7:
                event_done.add(int(num(g(r, "datalong"))))
    # batch B: a spell that completes it (SPELL_EFFECT_QUEST_COMPLETE, an item's or a script's), an escort
    for r in tables.get("spell_template", []):
        for k in (1, 2, 3):
            if int(num(g(r, f"effect{k}"))) == 16:
                event_done.add(int(num(g(r, f"effectMiscValue{k}"))))
    escort_entries = {int(num(g(r, "entry"))) for r in tables.get("script_waypoint", [])}
    # batch G: those the C++ scripts complete at an area trigger, a gossip option or an object (extract_escorts.py)
    import json as _json
    _jp = os.path.join(os.path.dirname(os.path.abspath(__file__)), "escort_scripts.json")
    for h in (_json.load(open(_jp)).get("__hooks__", []) if os.path.exists(_jp) else []) + KALIMDOR_HOOKS:
        event_done.update(h.get("quests", []))
    for qid, gl in givers.items():
        if any(e in escort_entries for e in gl):
            event_done.add(qid)
    event_done.update({1560, 2845, 4491, 5321})   # Kalimdor audit: the followers (offline_kalimdor.cpp)
    event_done.update({4285, 4287, 4288})   # the Un'Goro pylons
    event_done.update({938, 2460})   # Mist (a follower), the Shattered Salute (a /salute)
    event_done.update(EK_EVENT_QUESTS)   # Eastern Kingdoms dungeons: quests their scripts complete (offline_ek_dungeons*.cpp)
    event_done.update(ESCORT_PORT_QUESTS)   # Gizelton Caravan: the caravan in offline_escorts.cpp completes it at Mannoroc Coven's far side
    event_done.update(AQ_GATE_QUESTS)   # A Pawn on the Eternal Board: the scene in offline_kalimdor.cpp completes it
    event_done.update(EPIC_EVENT_QUESTS)   # pack4: Kindal's darters (2969), Eris's defence (7622), the Irontree Ancients (7632)

    # Kalimdor audit: every quest left out, with its continent (where its givers / enders stand in the full database)
    KALIMDOR_MAPS = {1, 43, 47, 48, 129, 209, 249, 349, 389, 429, 509, 531}
    entry_maps = {}
    for r in tables.get("creature", []):
        try: entry_maps.setdefault(int(num(g(r, "id"))), set()).add(int(num(g(r, "map"))))
        except Exception: pass
    go_maps = {}
    for r in tables.get("gameobject", []):
        try: go_maps.setdefault(int(num(g(r, "id"))), set()).add(int(num(g(r, "map"))))
        except Exception: pass
    all_rel = {}
    for t_, mp in (("creature_questrelation", entry_maps), ("creature_involvedrelation", entry_maps),
                   ("gameobject_questrelation", go_maps), ("gameobject_involvedrelation", go_maps)):
        for r in tables.get(t_, []):
            all_rel.setdefault(int(num(g(r, "quest"))), set()).update(mp.get(int(num(g(r, "id"))), set()))
    report.setdefault("quests_out_rows", [])
    _cur_q = [0]

    def continent(qid):
        ms = all_rel.get(qid, set())
        if not ms: return "?"
        k = any(m in KALIMDOR_MAPS for m in ms); e = any(m not in KALIMDOR_MAPS for m in ms)
        return "both" if k and e else "Kalimdor" if k else "EK"

    def skip(why):
        skipped[why] = skipped.get(why, 0) + 1
        q_ = qrows_all.get(_cur_q[0], {})
        report["quests_out_rows"].append((_cur_q[0], str(g(q_, "Title", default="")), int(num(g(q_, "QuestLevel", default=0))),
                                         int(num(g(q_, "ZoneOrSort", default=0))), continent(_cur_q[0]), why))

    # (holiday quests - ZoneOrSort -21 Hallow's End, -22 Winter Veil, -364 Darkmoon Faire, -366 Lunar Festival, -369 Midsummer,
    # -370 Brewfest, -374 Noblegarden, -376 Love is in the Air, -1002 Children's Week, -1003 Harvest Festival - are kept since the
    # holidays run offline: their givers are the event's spawns, GEVT gates game_event_quest's)
    for qid in sorted(qrows_all):
        q = qrows_all[qid]
        _cur_q[0] = qid
        if (qid not in givers and qid not in go_givers and qid not in item_givers) or (qid not in enders and qid not in go_enders):
            if debug_item_src is not None:
                print("  QDBG giver quest %d %s giver %d ender %d" % (qid, g(q, "Title", default=""), int(qid in givers or qid in go_givers), int(qid in enders or qid in go_enders)))
            skip("giver or ender not on this map")
            continue
        special = int(num(g(q, "SpecialFlags")))
        if special & 2 and qid not in event_done:
            skip("exploration / event")
            continue
        # (Kalimdor audit: profession quests - RequiredSkill / RequiredSkillValue, QSKL - and reputation objectives -
        # RepObjectiveFaction / Value, QREP - are kept now; the server checks both)
        # batch B: a spell cast on a creature / object (Player::CastedCreatureOrGO), or a spell that completes it
        spell_casts = [int(num(g(q, f"ReqSpellCast{i}"))) for i in (1, 2, 3, 4)]
        if any(sc and not int(num(g(q, f"ReqCreatureOrGOId{i + 1}"))) and qid not in event_done
               for i, sc in enumerate(spell_casts)):
            skip("spell cast objective")
            continue
        kills, items_req, bad = [], [], None
        for i in (1, 2, 3, 4):
            c = int(num(g(q, f"ReqCreatureOrGOId{i}")))
            n = int(num(g(q, f"ReqCreatureOrGOCount{i}")))
            if c < 0 and n:
                if -c not in go_spawned:
                    bad = "object not on this map"
                kills.append((0x80000000 | -c, min(n, 63), str(g(q, f"ObjectiveText{i}", default="") or "")))
            elif c and n:
                if c not in spawned:
                    bad = "kill target not on this map"
                    if os.environ.get("W3D_QUEST_DEBUG"): print("  QDBG kill %d quest %d %s" % (c, qid, g(q, "Title", default="")))
                kills.append((c, min(n, 63), str(g(q, f"ObjectiveText{i}", default="") or "")))
            else:
                kills.append((0, 0, str(g(q, f"ObjectiveText{i}", default="") or "")))
            it = int(num(g(q, f"ReqItemId{i}")))
            ic = int(num(g(q, f"ReqItemCount{i}")))
            if it and ic:
                if it not in items_db:
                    bad = "unknown item"
                elif it not in droppable and it != int(num(g(q, "SrcItemId"))):   # (Kalimdor audit: or the quest gives it)
                    bad = "item not obtainable here"
                    if debug_item_src is not None: print("  QDBG item %d quest %d %s <- %s" % (it, qid, g(q, "Title", default=""), ",".join(sorted(debug_item_src.get(it, {"none"})))))
                items_req.append((it, min(ic, 65535)))
            else:
                items_req.append((0, 0))
        if bad:
            skip(bad)
            continue
        prev = []
        pq = int(num(g(q, "PrevQuestId")))
        if pq:
            prev.append(pq)
        prev += next_of.get(qid, [])
        quests_out.append(dict(
            id=qid, level=max(1, int(num(g(q, "QuestLevel")))), minLevel=int(num(g(q, "MinLevel"))),
            races=int(num(g(q, "RequiredRaces"))), classes=int(num(g(q, "RequiredClasses"))),
            flags=(1 if special & 1 else 0) | (2 if special & 2 else 0), title=str(g(q, "Title", default="")), details=str(g(q, "Details", default="")),
            objectives=str(g(q, "Objectives", default="")), request=str(g(q, "RequestItemsText", default="")),
            reward=str(g(q, "OfferRewardText", default="")) or QUEST_REWARD_TEXT_FIXES.get(qid, ""),
            end=str(g(q, "EndText", default="")),
            prev=prev[:8], nextInChain=int(num(g(q, "NextQuestInChain"))),
            givers=sorted(set(givers.get(qid, [])))[:16], enders=sorted(set(enders.get(qid, [])))[:16],
            goGivers=sorted(set(go_givers.get(qid, [])))[:16], goEnders=sorted(set(go_enders.get(qid, [])))[:16],
            kills=kills, items=items_req,
            src=(int(num(g(q, "SrcItemId"))), int(num(g(q, "SrcItemCount")))),
            choice=[(int(num(g(q, f"RewChoiceItemId{i}"))), int(num(g(q, f"RewChoiceItemCount{i}")))) for i in range(1, 7)],
            rew=[(int(num(g(q, f"RewItemId{i}"))), int(num(g(q, f"RewItemCount{i}")))) for i in range(1, 5)],
            money=int(num(g(q, "RewOrReqMoney"))), moneyMax=int(num(g(q, "RewMoneyMaxLevel"))),
            rewSpell=int(num(g(q, "RewSpell"))), rewSpellCast=int(num(g(q, "RewSpellCast"))),
            spellCasts=spell_casts, startScript=int(num(g(q, "StartScript"))),
            mail=(int(num(g(q, "RewMailTemplateId"))), int(num(g(q, "RewMailDelaySecs"))), int(num(g(q, "RewMailMoney")))),
            completeScript=int(num(g(q, "CompleteScript")))))
    quest_items = set()
    for q in quests_out:
        for it, n in q["items"] + q["choice"] + q["rew"] + [q["src"]]:
            if it:
                quest_items.add(it)
    # the quest drops worth keeping: items a kept quest wants
    wanted = {it for q in quests_out for it, n in q["items"] if it}
    wanted.add(21142)   # remainders 55: From the Desk of Lord Victor Nefarius - no quest wants it, so the scepter-fail drop was filtered out
    go_qloot = [x for x in go_qloot if x[1] in wanted and x[1] in items_db]
    for x in go_qloot:
        quest_items.add(x[1])
    qlot = []
    for lid, ds in sorted(quest_drops.items()):
        for it, ch, mn, mx, cd in ds:
            if it in wanted and it in items_db:
                qlot.append((lid, it, ch, mn, mx, cd))
                quest_items.add(it)
    item_needed.update(quest_items)
    report["quests_skipped"] = skipped

    # ================================================================ WoWVita step 2: spells, trainers, characters
    def I(v):
        try:
            return int(v)
        except (TypeError, ValueError):
            try:
                return int(float(v))
            except (TypeError, ValueError):
                return 0

    def F(v):
        try:
            return float(v)
        except (TypeError, ValueError):
            return 0.0

    def built(rows, build_key="build"):   # vMaNGOS: rows per client build: the newest up to 1.12.1 (5875)
        best = {}
        for r in rows:
            b = I(g(r, build_key, default=0))
            if b > 5875:
                continue
            k = I(g(r, "entry"))
            if k and (k not in best or b >= I(g(best[k], build_key, default=0))):
                best[k] = r
        return best

    def in_build(r):
        bmin, bmax = I(g(r, "build_min", default=0)), I(g(r, "build_max", default=0))
        return bmin <= 5875 and (bmax == 0 or bmax >= 5875)

    spells_db = built(tables.get("spell_template", []))
    # trainers
    tmpl_trainer = {}
    for r in tables.get("npc_trainer_template", []):
        if in_build(r):
            tmpl_trainer.setdefault(I(g(r, "entry")), []).append(r)
    by_trainer = {}
    for r in tables.get("npc_trainer", []):
        if in_build(r):
            by_trainer.setdefault(I(g(r, "entry")), []).append(r)
    trainers = []
    for t in crea:
        row = templates[t["entry"]]
        if not (t["npc"] & 0x10):
            continue
        rows = list(by_trainer.get(t["entry"], [])) + list(tmpl_trainer.get(I(g(row, "trainer_id")), []))
        lines, seen = [], set()
        for r in rows:
            sid = I(g(r, "spell"))
            if not sid or sid in seen:
                continue
            seen.add(sid)
            lines.append((sid, I(g(r, "spellcost")), I(g(r, "reqskill")), I(g(r, "reqskillvalue")), I(g(r, "reqlevel"))))
        trainers.append(dict(entry=t["entry"], type=I(g(row, "trainer_type")), cls=I(g(row, "trainer_class")),
                             race=I(g(row, "trainer_race")), spell=I(g(row, "trainer_spell")), lines=lines[:255]))
    # which spells the pack carries: what can be learned or cast by a player, an item or a creature, and what those trigger
    want = set()
    for r in tables.get("skill_line_ability", []):
        if I(g(r, "build", default=0)) <= 5875:
            want.add(I(g(r, "spell_id")))
    for tr in trainers:
        for line in tr["lines"]:
            want.add(line[0])
    for r in tables.get("playercreateinfo_spell", []):
        if in_build(r):
            want.add(I(g(r, "spell")))
    for r in items_db.values():
        for i in range(1, 6):
            want.add(I(g(r, f"spellid_{i}")))
    for r in tables.get("creature_spells", []):
        for i in range(1, 9):
            want.add(I(g(r, f"spellId_{i}")))
    want.update({8326, 20584, 15007})   # WoWVita step 7: Ghost, Wisp Spirit, Resurrection Sickness
    for q in quests_out:   # parity sweep 4: the spells quests teach or cast (their learn effects follow below)
        want.update(x for x in (q.get("rewSpell", 0), q.get("rewSpellCast", 0)) if x)
    want.update(t["spawn_spell"] for t in crea if t["spawn_spell"])
    want.update(t["data"][3] for t in go_templates if t["type"] == 6 and t["data"][3])   # the traps' spells (GameObject::Update, TRAP)
    want.update(t["data"][0] for t in go_templates if t["type"] == 22 and t["data"][0])   # pack5: a spawned spellcaster's spell (the Maraudon portal's 21128; summoned ones were already covered below)
    for r in tables.get("creature_ai_scripts", []) + tables.get("generic_scripts", []):   # WoWVita step 6: EventAI casts / auras
        if I(g(r, "command")) in (14, 15, 74):
            want.add(I(g(r, "datalong")))
    for sid, r in spells_db.items():
        if I(g(r, "spellFamilyName")):
            want.add(sid)
    want.update({12721})   # spells only the core's scripts cast (Deep Wounds' bleed)
    # the engine's own hardcoded spell ids (castSpell(t, 23207 ...), spellInfo(26654) ...): whatever net/offline names, the pack carries
    try:
        import re as _re
        _eng = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "net", "offline")
        _verbs = _re.compile(r"castSpell|spellInfo|hasAura|removeSpellAura|addEngineAura|knows\(|hasAuraFrom|removeAurasOf|aiTryCast|CastSpell|summonFor|learnSpell|removeAuras")
        for _f in sorted(os.listdir(_eng)):
            if not _f.endswith(".cpp"): continue
            for _ln in open(os.path.join(_eng, _f), errors="ignore"):
                if _ln.lstrip().startswith("//") or not _verbs.search(_ln): continue
                for _m in _re.finditer(r"(?<![\w.])(\d{3,5})(?![\w.])", _ln):
                    if int(_m.group(1)) in spells_db: want.add(int(_m.group(1)))
    except OSError:
        pass
    try:   # the spells the core and its spell scripts cast by number (extract_core_spells.py): form passives, Furor, Inferno's root ...
        want.update(json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "core_script_spells.json"))))
    except Exception:
        pass
    # batch B: what the database scripts cast / add, the quest-completing spells, the taming rods' tame spells
    for tab in SCRIPT_TABLES:
        for r in tables.get(tab, []):
            if I(g(r, "command")) in (14, 15, 74):
                want.add(I(g(r, "datalong")))
    for sid, r in spells_db.items():
        if 16 in (I(g(r, "effect1")), I(g(r, "effect2")), I(g(r, "effect3"))) or \
                61 in (I(g(r, "effect1")), I(g(r, "effect2")), I(g(r, "effect3"))):
            want.add(sid)
    want.update({19597, 19677, 19676, 19678, 19679, 19680, 19684, 19681, 19682, 19683, 19685, 19686})
    for sid, r in spells_db.items():   # batch C2: enchanting, stones, oils, poisons (the spells they proc come with the
        if 53 in (I(g(r, "effect1")), I(g(r, "effect2")), I(g(r, "effect3"))) or \
                54 in (I(g(r, "effect1")), I(g(r, "effect2")), I(g(r, "effect3"))):   # converter's enchant data: all poisons')
            want.add(sid)
    for r in tables.get("spell_proc_item_enchant", []):
        want.add(I(g(r, "entry")))
    # spell_pet_auras: the talent and the aura it gives the pet must both be in the pack's spells, before
    # spell_ids is frozen below - the PAUR section adds them to `want` too, but too late (Soul Link's 25228)
    want.update(pet_aura_wanted(tables))
    want.update({20004, 20005, 20006, 20007, 13897, 24100, 24150})   # enchants' procs: Life Steal, Chilled, Unholy Curse,
                                                                     # Holy Strength (Crusader), Fiery Weapon
    for q in quests_out:
        want.update(x for x in q.get("spellCasts", []) if x)
    # the spells of the objects a spell puts up: a Mage Portal's teleport (Portal Effect: ...), a Lightwell's Renew, the rituals' completion
    # spells (Ritual of Doom) - the object casts them, no class learns them
    _go_by_entry = {}
    for _r in tables.get("gameobject_template", []):
        _go_by_entry[I(g(_r, "entry"))] = _r
    for sid, r in spells_db.items():
        for k in (1, 2, 3):
            if I(g(r, f"effect{k}")) in (50, 76, 104):
                _go = _go_by_entry.get(I(g(r, f"effectMiscValue{k}", "effect_misc_value%d" % k)))
                if not _go: continue
                _t = I(g(_go, "type"))
                if _t == 22: want.add(I(g(_go, "data0")))
                elif _t == 18: want.update({I(g(_go, "data1")), I(g(_go, "data4"))})
    want.discard(0)
    # parity pass: the summoned creatures' own spells (totems' auras / bolts, demons' Firebolt, Torment ...)
    for e in summon_entries:
        t = templates.get(e, {})
        for k in (1, 2, 3, 4):
            want.add(I(g(t, f"spell_id{k}", default=0)))
    for r in tables.get("petcreateinfo_spell", []):
        for k in (1, 2, 3, 4):
            want.add(I(g(r, f"spell{k}", default=0)))
    want.update({2649, 14916, 14917, 14918, 14919, 14920, 14921, 16827, 16828, 16829, 16830, 3009, 3010, 3266, 17253, 17255,
                 17256, 17257, 17258, 17259, 17260, 17261})   # hunter pets: Growl, Claw, Bite (their ranks)
    want.add(26392)   # Omen's Moonlight: Omen casts it as he dies (offline_events.cpp) - the spotlight and Elune's Blessing's traps
    # parity pass: item set bonuses are passive spells named only by the client's ItemSet.dbc (the converter's
    # safelocs.txt "S" lines): the pack carries the passive aura spells no class learns, so any set's bonuses are there
    for sid, r in spells_db.items():
        if (I(g(r, "attributes")) & 0x40) and 6 in (I(g(r, "effect1")), I(g(r, "effect2")), I(g(r, "effect3"))) and \
                not I(g(r, "spellLevel")) and not I(g(r, "baseLevel")):
            want.add(sid)
    try:   # batch H: what the C++ creature scripts cast (extract_boss_scripts.py)
        for k, v in json.load(open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "boss_scripts.json"))).items():
            if k.startswith("__"): continue
            want.update(x[0] for x in v["spells"])
            want.update(x[1] for x in v["hp"])
    except Exception:
        pass
    want.update({20619, 21075, 20618, 19773, 18435, 19983, 18500, 19633, 15847, 18392, 18351, 18431, 17086, 18564, 18576, 18584, 18596, 18609, 18617, 22191, 22197, 22663, 23513})   # batch H / I: offline_instances.cpp
    want.update({24573, 20544, 17683})   # remainders 38: Broodlord's 1.12 Mortal Strike, Attract Rager, Core Rager Full Heal (the last two absent from the shipped pack)
    want.update({19515, 19516, 23487, 23492, 20483, 19497, 3391})   # remainders 39: Garr's Enrage trigger/stack, Separation Anxiety + buff, Massive Eruption, Firesworn Eruption, Thrash (all but 23492/3391 absent shipped)
    want.update({19695, 19698, 20478})   # remainders 39: Geddon's Inferno + its pulse spell (19698 absent shipped) and Armageddon
    want.update({19713, 23138, 23139})   # remainders 39: Shazzrah's Curse and Gate of Shazzrah (+ its effect spell)
    want.update({19411, 20474, 20494, 20495, 19428})   # remainders 40: Magmadar's Lava Bomb dummy, its summon spells and the bomb's Conflagration
    want.update({22539, 22686, 22687, 20691, 23364, 22992, 22986, 23603, 23397, 23418, 23415, 23436, 23414, 23401, 23425, 23410, 23427, 23398, 17131, 24180, 23419, 23420, 23422, 23423, 23424, 23426})   # Nefarian (Hover/Blink visual absent shipped, bundle)
    want.update({23339, 23340, 23341, 23342, 3391})   # remainders 41: the BWL drakes' Wing Buffet / Shadow of Ebonroc / Flame Buffet / Frenzy / Thrash
    want.update({24340, 22997, 26546, 26554, 13022, 19595, 8269, 25698, 25699, 17742, 25371, 25373, 25383, 25378, 25164, 25471, 8599})   # remainders 45: AQ20 trash (Anubisath Guardian rolls, Silicate Feeder cloud, Flesh Hunter Consume, Gladiator Vengeance, Tuubid mark, Warrior Enrage)
    want.update({20534, 20620, 21086, 21087, 21090, 21094, 21095})   # remainders 42: Majordomo's teleport/Aegis/add buffs
    want.update({20565, 20566, 21154, 21155, 21387, 21388, 20563, 20564, 20567, 21859, 20568})   # remainders 42: Ragnaros's rotation + submerge visuals
    want.update({19364, 19365, 19366, 19367, 19369, 19372, 19319})   # remainders 42: Ancient Core Hound's random debuffs + Vicious Bite
    want.update({22539, 22686, 22687, 20691, 23364, 22992, 22986, 23603, 23397, 23418, 23415, 23436, 23414, 23401, 23425, 23410, 23427, 23398})   # Nefarian
    want.update({19832, 23958, 19873, 23040, 20038, 19632, 24375, 22425, 23023, 19872, 25104})   # Razorgore (+ remainders 43 Summon Player, absent shipped)
    want.update({23620, 23644, 23478})   # remainders 43: Vaelastrasz Burning Adrenaline + explosion (23620/23644 absent shipped)
    want.update({17086, 18564, 18576, 18584, 18596, 18609, 18617, 22191, 22197, 17131, 17646})   # remainders 43: Onyxia breath lanes, Heated Ground, Hover, Summon Whelp (absent shipped)
    want.update({26134, 26029, 26143, 26141, 26139, 26478, 3391, 6524, 26235, 26476, 26230,
                 26156, 26262, 16245, 26332, 26224, 26232})   # C'Thun (remainders 44: Carapace/Birth/Freeze; Mouth/Punt/Transform absent shipped, bundle)
    want.update({3391, 19983, 25812, 24213, 25807, 19408, 26561, 18813, 19128, 25790, 25646, 26662, 720, 731, 1121, 25993, 25991, 26601,
                 26575, 25989, 26034, 26036, 25937, 7393, 26007, 26613, 18943, 18941, 26006, 26607, 568, 804, 802, 26059, 26638, 26103, 26102,
                 26616, 26615, 26262, 26100, 26063, 25786, 6422, 11311, 10405, 10461, 10612,
                 26051, 26068, 26180, 26050, 26053,   # remainders 34: Huhuran Frenzy/Berserk/Wyvern/Acid Spit/Noxious Poison
                 25174, 26083, 27680, 26527, 19813, 26038})   # Sartura Cleave/Whirlwind/hard+soft Enrage, Royal Guard Knockback/Whirlwind
    want.update({11402, 15591, 17536, 25148})   # the followers' bell, canteen, horn, sleep
    want.update(EK_SPELLS)   # the Eastern Kingdoms dungeons (offline_ek_dungeons*.cpp)
    want.update(AQ_GATE_SPELLS)   # A Pawn on the Eternal Board's transforms and the spells cast on the army
    want.update(EPIC_EVENT_SPELLS)   # pack2: Kindal's Mana Burn, Eris's event spells
    want.update({12766, 17166, 17163})   # pack2: Chained Essence, Release / Unsummon Umi's Yeti (spell_item.cpp)
    want.update({7741, 5232, 1090, 8141, 6270, 6271, 8153, 7943, 7944, 7945, 7946, 7942, 7940, 7941, 7743, 12774, 11088, 13259,
                 27631, 25672, 25684, 25685, 25754, 25671, 19593, 5255, 1557, 1834, 20512, 24721, 25640, 25725, 25721, 8269, 16128, 25681, 25176, 25177, 25178,
                 25180, 25183, 25181, 25160, 25656,
                 22660, 22688, 22128, 22691, 22661, 10101, 22689, 19319, 7948, 22662, 21157,   # remainders 29/48: Alzzin's forms, spells and Dark Channeling
                 5568, 22916, 22924, 22994,   # Tendris Warpwood
                 16727, 15708, 15572, 22886,   # King Gordok
                 13745, 17290, 15331, 16170, 15305, 8376, 15982, 15234, 17194, 22883, 17139, 22884,   # Cho'Rush's three sets (no extracted list at all)
                 96, 25748, 25749, 25852,   # remainders 31: Buru's Dismember, Ayamiss's stingers and Lash
                 17146, 22919, 17287, 7645,   # Magister Kalendris's rotation
                 14514, 15659, 22936, 13748, 22940, 6253, 18072, 22572, 15615, 15716,   # remainders 49: DM scripted trash (Mana Remnant / Aberration Mana Burn / Residual / Gordok Brute)
                 22277, 22278, 22279, 22280, 22281, 23153, 23154, 23155, 23169, 23170, 23168, 23174, 23175, 23177,
                 23128, 23308, 23310, 23313, 23315, 23187})   # remainders 44: Chromaggus shimmer/afflictions/mutation/breaths
    want.update({24734, 24744, 24756, 24758, 24760, 24763, 24765, 24768, 24770, 24772, 24784, 24786, 24788, 24789, 24790, 24803, 24746})   # wind stones
    want.update({28783, 28785, 28786, 28991, 28969, 26350, 28747, 28732, 28798, 28796, 28794, 28622, 29484, 28741, 28776, 29434, 29213, 29214, 29212, 29208,
                 29209, 29210, 29211, 29247, 29248, 29249, 29216, 29230, 29231, 29256, 29268, 29226, 29239, 29217, 29224, 29225, 29227, 29238, 29255,
                 29267, 29257, 29258, 29262, 29998, 29310, 30211, 29350, 30122, 30243, 29371, 29201, 29865, 29204, 30281, 29232, 28308, 27680, 28131,
                 32309, 28169, 28240, 28157, 28206, 28137, 26662, 25646, 28374, 28371, 29685, 28125, 28134, 28135, 28089, 28059, 28084, 28062, 28085,
                 29659, 29660, 28167, 28299, 26613, 29107, 29125, 28025, 28026, 28679, 29317, 28836, 28834, 28835, 28832, 28833, 28881, 28882,
                 28884, 28883, 29061, 29060, 28529, 28542, 28534, 28547, 15847, 19983, 28522, 30101, 28524, 29327, 29328, 29423, 28478, 27810, 27819,
                 28479, 27808, 28410, 785})   # Naxxramas (offline_naxx.cpp)   # the rest of Ahn'Qiraj (offline_aq.cpp)
    # batch H: Beast Training - the hunter's teaching spells (SPELL_EFFECT_LEARN_PET_SPELL 57) and what they teach
    pet_teach = {}
    for sid, r in spells_db.items():
        for k in (1, 2, 3):
            if I(g(r, f"effect{k}")) == 57 and I(g(r, f"effectTriggerSpell{k}")):
                pet_teach[sid] = I(g(r, f"effectTriggerSpell{k}"))
    pet_tp = pet_tp_rows(tables, spells_db)   # pack5: 0-TP pet-line rows too (petCanLearn reads the line)
    # (hunter pets' teaching spells are LEARN_SPELL at the pet: effect 36, TARGET_PET)
    for sid, r in spells_db.items():
        for k in (1, 2, 3):
            tr_ = I(g(r, f"effectTriggerSpell{k}"))
            if I(g(r, f"effect{k}")) == 36 and I(g(r, f"effectImplicitTargetA{k}")) == 5 and tr_ in pet_tp:
                pet_teach[sid] = tr_
    pet_teach = {t: l for t, l in pet_teach.items() if l in spells_db}
    want.update(pet_teach.keys()); want.update(pet_teach.values()); want.update(pet_tp.keys())
    # a tameable beast's own abilities (vMaNGOS ObjectMgr::LoadPetCreateSpells: pet_spell_data by pet_spell_list_id, as
    # the teaching spells): PETC rows for the beasts
    psd = {}
    for r in tables.get("pet_spell_data", []):
        b_ = I(g(r, "build", default=0))
        if b_ > 5875: continue
        e_ = I(g(r, "entry"))
        if e_ not in psd or b_ >= psd[e_][0]:
            psd[e_] = (b_, [I(g(r, f"spell_id{k}")) for k in (1, 2, 3, 4)])
    teach_of = {}
    for t_, l_ in pet_teach.items(): teach_of.setdefault(l_, t_)
    beast_create = {}
    for e_ in set(used):
        t_ = templates.get(e_)
        if not t_ or not I(g(t_, "pet_family", default=0)): continue
        lid = I(g(t_, "pet_spell_list_id", default=0))
        if lid not in psd: continue
        sp_ = [teach_of.get(x, x) for x in psd[lid][1] if x]
        if sp_:
            beast_create[e_] = sp_
            want.update(sp_)
    build_beast_create = beast_create
    want.discard(0)
    stack = list(want)
    while stack:   # learned / triggered spells too
        r = spells_db.get(stack.pop())
        if not r:
            continue
        for k in (1, 2, 3):
            ts = I(g(r, f"effectTriggerSpell{k}"))
            if ts and ts not in want:
                want.add(ts)
                stack.append(ts)
    spell_ids = sorted(x for x in want if x in spells_db)
    in_pack = set(spell_ids)
    build_ptrn = ptrn_section(pet_tp, pet_teach)   # batch H: PTRN - pet spells' training points and skill lines
    # WoWVita step 3: which spells a spell modifier changes (spell_affect; else the spell's EffectItemType), what makes
    # an aura proc (spell_proc_event), which skill a spell belongs to (skill_line_ability)
    saff = Bin()
    rows = [r for r in tables.get("spell_affect", []) if in_build(r) and I(g(r, "entry")) in in_pack]
    saff.u32(len(rows))
    for r in rows:
        saff.u32(I(g(r, "entry"))); saff.u8(I(g(r, "effectId"))); m = I(g(r, "SpellFamilyMask")); saff.u32(m); saff.u32(m >> 32)
    sec_saff = saff.b
    sprc = Bin()
    rows = [r for r in tables.get("spell_proc_event", []) if in_build(r)]
    sprc.u32(len(rows))
    for r in rows:
        sprc.u32(I(g(r, "entry"))); sprc.u8(I(g(r, "SchoolMask"))); sprc.u16(I(g(r, "SpellFamilyName")))
        for k in (0, 1, 2):
            m = I(g(r, f"SpellFamilyMask{k}")); sprc.u32(m); sprc.u32(m >> 32)
        sprc.u32(I(g(r, "procFlags"))); sprc.u32(I(g(r, "procEx")))
        sprc.f32(F(g(r, "ppmRate"))); sprc.f32(F(g(r, "CustomChance"))); sprc.u32(I(g(r, "Cooldown")))
    sec_sprc = sprc.b
    sla_best = {}
    for r in tables.get("skill_line_ability", []):
        b = I(g(r, "build", default=0))
        k = I(g(r, "id"))
        if b <= 5875 and I(g(r, "spell_id")) in in_pack and (k not in sla_best or b >= I(g(sla_best[k], "build"))):
            sla_best[k] = r
    skla = Bin()
    skla.u32(len(sla_best))
    for r in sla_best.values():
        skla.u32(I(g(r, "spell_id"))); skla.u16(I(g(r, "skill_id"))); skla.u8(I(g(r, "learn_on_get_skill")))
        skla.u32(I(g(r, "race_mask"))); skla.u32(I(g(r, "class_mask"))); skla.u16(I(g(r, "req_skill_value")))
        skla.u32(I(g(r, "superseded_by_spell")))
        skla.u16(I(g(r, "min_value"))); skla.u16(I(g(r, "max_value")))
    sec_skla = skla.b
    # the tools a spell needs in the bags (Mining Pick, Blacksmith Hammer, Skinning Knife ...)
    stot = Bin()
    tot = [(sid, I(g(spells_db[sid], "totem1")), I(g(spells_db[sid], "totem2"))) for sid in spell_ids
           if I(g(spells_db[sid], "totem1")) or I(g(spells_db[sid], "totem2"))]
    stot.u32(len(tot))
    for sid, t1, t2 in tot:
        stot.u32(sid); stot.u32(t1); stot.u32(t2)
    sec_stot = stot.b

    sb = Bin()
    sb.u32(len(spell_ids))
    sb.u32(len(SPL2_U32)); sb.u32(len(SPL2_E_U32)); sb.u32(len(SPL2_E_F32))   # (the reader checks the layout)
    for sid in spell_ids:
        spell_record(sb, sid, spells_db[sid], I, F)
    sec_spl2 = sb.b
    # ranks
    chb = Bin()
    chains = [r for r in tables.get("spell_chain", []) if in_build(r) and I(g(r, "spell_id")) in spells_db]
    chb.u32(len(chains))
    for r in chains:
        chb.u32(I(g(r, "spell_id"))); chb.u32(I(g(r, "prev_spell"))); chb.u32(I(g(r, "first_spell")))
        chb.u8(I(g(r, "rank"))); chb.u32(I(g(r, "req_spell")))
    sec_schn = chb.b
    # trainers
    tb = Bin()
    tb.u32(len(trainers))
    for tr in trainers:
        tb.u32(tr["entry"]); tb.u8(tr["type"]); tb.u8(tr["cls"]); tb.u8(tr["race"]); tb.u32(tr["spell"])
        tb.u16(len(tr["lines"]))
        for sid, cost, sk, skv, lvl in tr["lines"]:
            tb.u32(sid); tb.u32(cost); tb.u16(sk); tb.u16(skv); tb.u8(min(255, lvl))
    sec_trnr = tb.b
    # character stats: per race / class / level the five stats, per class / level health and mana, the XP per level
    pb = Bin()
    ls = tables.get("player_levelstats", [])
    pb.u32(len(ls))
    for r in ls:
        pb.u8(I(g(r, "race"))); pb.u8(I(g(r, "class"))); pb.u8(I(g(r, "level")))
        for k in ("str", "agi", "sta", "inte", "spi"):
            pb.u16(I(g(r, k)))
    cl = tables.get("player_classlevelstats", [])
    pb.u32(len(cl))
    for r in cl:
        pb.u8(I(g(r, "class"))); pb.u8(I(g(r, "level"))); pb.u16(I(g(r, "basehp"))); pb.u16(I(g(r, "basemana")))
    xp = tables.get("player_xp_for_level", [])
    pb.u32(len(xp))
    for r in xp:
        pb.u8(I(g(r, "lvl"))); pb.u32(I(g(r, "xp_for_next_level")))
    sec_psta = pb.b
    # where each race / class starts, with what spells, items and action bar
    cb2 = Bin()
    ci = tables.get("playercreateinfo", [])
    cb2.u32(len(ci))
    for r in ci:
        cb2.u8(I(g(r, "race"))); cb2.u8(I(g(r, "class"))); cb2.u32(I(g(r, "map"))); cb2.u32(I(g(r, "zone")))
        for k in ("position_x", "position_y", "position_z", "orientation"):
            cb2.f32(F(g(r, k)))
    cs = [r for r in tables.get("playercreateinfo_spell", []) if in_build(r)]
    cb2.u32(len(cs))
    for r in cs:
        cb2.u8(I(g(r, "race"))); cb2.u8(I(g(r, "class"))); cb2.u32(I(g(r, "spell")))
    citems = tables.get("playercreateinfo_item", [])
    cb2.u32(len(citems))
    for r in citems:
        cb2.u8(I(g(r, "race"))); cb2.u8(I(g(r, "class"))); cb2.u32(I(g(r, "itemid"))); cb2.u8(I(g(r, "amount")))
        item_needed.add(I(g(r, "itemid")))
    ca = tables.get("playercreateinfo_action", [])
    cb2.u32(len(ca))
    for r in ca:
        cb2.u8(I(g(r, "race"))); cb2.u8(I(g(r, "class"))); cb2.u8(I(g(r, "button"))); cb2.u32(I(g(r, "action")))
        cb2.u8(I(g(r, "type")))
    sec_pcre = cb2.b

    # ---- items: every item of 1.12 (WoWVita step 4: what professions make, recipes, tools, mail rewards ...)
    for e in (25, 38, 2589, 750):
        item_needed.add(e)
    item_needed.update(items_db.keys())
    items = []
    for entry in sorted(item_needed):
        r = items_db.get(entry)
        if not r:
            continue
        items.append(dict(
            entry=entry, name=str(g(r, "name", default=f"Item {entry}")), desc=str(g(r, "description", default="") or ""),
            display=int(num(g(r, "displayid", "display_id"))), quality=int(num(g(r, "Quality", "quality"))),
            inv=int(num(g(r, "InventoryType", "inventory_type"))), ilvl=int(num(g(r, "ItemLevel", "item_level", default=1))),
            req=int(num(g(r, "RequiredLevel", "required_level"))), stack=max(1, int(num(g(r, "stackable", default=1)))),
            buy=int(num(g(r, "BuyPrice", "buy_price"))), sell=int(num(g(r, "SellPrice", "sell_price"))),
            armor=int(num(g(r, "armor"))), delay=int(num(g(r, "delay"))),
            dmin=num(g(r, "dmg_min1")), dmax=num(g(r, "dmg_max1")),
            cls=int(num(g(r, "class"))), sub=int(num(g(r, "subclass"))),
            buycount=max(1, int(num(g(r, "BuyCount", "buy_count", default=1))))))
    known_items = {i["entry"] for i in items}
    ib = Bin()   # WoWVita: what items do when worn / used (ITEM keeps the old fields)
    ib.u32(len(items))
    for it in items:
        r = items_db[it["entry"]]
        ib.u32(it["entry"])
        for k in range(1, 11):
            ib.u8(I(g(r, f"stat_type{k}"))); ib.i32(I(g(r, f"stat_value{k}")))
        for k in range(1, 6):
            ib.f32(F(g(r, f"dmg_min{k}"))); ib.f32(F(g(r, f"dmg_max{k}"))); ib.u8(I(g(r, f"dmg_type{k}")))
        for k in ("holy_res", "fire_res", "nature_res", "frost_res", "shadow_res", "arcane_res"):
            ib.i32(I(g(r, k)))
        ib.u32(I(g(r, "block"))); ib.f32(F(g(r, "range_mod"))); ib.u8(I(g(r, "ammo_type")))
        for k in range(1, 6):
            ib.u32(I(g(r, f"spellid_{k}"))); ib.u8(I(g(r, f"spelltrigger_{k}"))); ib.i32(I(g(r, f"spellcharges_{k}")))
            ib.i32(I(g(r, f"spellcooldown_{k}"))); ib.u32(I(g(r, f"spellcategory_{k}"))); ib.i32(I(g(r, f"spellcategorycooldown_{k}")))
        ib.u32(I(g(r, "allowable_class")) & 0xFFFFFFFF); ib.u32(I(g(r, "allowable_race")) & 0xFFFFFFFF)
        ib.u16(I(g(r, "required_skill"))); ib.u16(I(g(r, "required_skill_rank"))); ib.u8(I(g(r, "bonding")))
        ib.u32(I(g(r, "set_id"))); ib.u32(I(g(r, "max_durability"))); ib.u8(I(g(r, "sheath")))
        ib.u32(I(g(r, "start_quest"))); ib.u32(I(g(r, "page_text"))); ib.u32(I(g(r, "lock_id")))
        ib.u8(I(g(r, "food_type"))); ib.u32(I(g(r, "flags")) & 0xFFFFFFFF); ib.u32((I(g(r, "container_slots")) & 0xFF) | ((I(g(r, "bag_family")) & 0xFFFF) << 8))   # bag_family rides above the slot count

    # ---- hostility towards the player's faction template (1: Human; the companions use it too). vMaNGOS dumps carry
    # FactionTemplate (faction_template): it wins over a factions.txt
    db_ft = {}
    for r in tables.get("faction_template", []):
        fid = int(num(g(r, "id")))
        db_ft[fid] = dict(faction=int(num(g(r, "faction_id"))), our=int(num(g(r, "our_mask"))),
                          friendly=int(num(g(r, "friendly_mask"))), hostile=int(num(g(r, "hostile_mask"))),
                          enemies=[int(num(g(r, f"enemy_faction{i}"))) for i in (1, 2, 3, 4)],
                          friends=[int(num(g(r, f"friend_faction{i}"))) for i in (1, 2, 3, 4)])
    if db_ft:
        factions = db_ft
    host = []
    hostile_n = neutral_n = 0
    # every playable race's template (WoWVita step 2: Horde characters too): human, orc, dwarf, night elf, undead,
    # tauren, gnome, troll; the counts in the report are the first one's
    for pf in (player_faction, 2, 3, 4, 5, 6, 115, 116):
        me = factions.get(pf)
        if pf != player_faction and (not me or pf == player_faction):
            continue
        for f in sorted(factions_used):
            if not f or f == pf:
                continue
            ft = factions.get(f)
            if not ft or not me:
                if pf == player_faction:
                    report["warn"].append(f"faction template {f} not in factions.txt")
                continue
            if hostile_to(ft, me) or hostile_to(me, ft):
                host.append((f, pf))
                hostile_n += pf == player_faction
            elif not friendly_to(ft, me) and not friendly_to(me, ft):
                host.append((f | 0x80000000, pf))
                neutral_n += pf == player_faction

    # ---- sections
    sec = {}
    cb = Bin()
    cb.u32(len(crea))
    for t in crea:
        cb.u32(t["entry"]); cb.s(t["name"][:200]); cb.s(t["sub"][:200]); cb.u32(t["display"])
        cb.u16(t["mn"]); cb.u16(t["mx"]); cb.u32(t["faction"]); cb.u32(t["hp"]); cb.u32(t["armor"]); cb.u32(t["xp"])
        cb.u16(t["dmin"]); cb.u16(t["dmax"]); cb.u32(t["atk"]); cb.u8(t["pt"]); cb.u32(t["power"]); cb.u8(t["rank"])
        cb.u8(t["ctype"]); cb.u32(t["npc"]); cb.f32(t["scale"]); cb.f32(t["speed"]); cb.f32(t["aggro"])
        cb.f32(t["reach"]); cb.f32(t["bound"]); cb.u32(t["loot"]); cb.u8(0)
    sec["CREA"] = cb.b
    cs = Bin()
    spawn_spells = [(t["entry"], t["spawn_spell"]) for t in crea if t["spawn_spell"] and t["spawn_spell"] in in_pack]
    for t in crea:
        if t["spawn_spell"] and t["spawn_spell"] not in in_pack:
            report["warn"].append(f"creature {t['entry']}: spawn_spell_id {t['spawn_spell']} is not available for build 5875")
    cs.u32(len(spawn_spells))
    for entry, spell_id in spawn_spells:
        cs.u32(entry); cs.u32(spell_id)
    sec["CSPR"] = cs.b
    # parity pass: creatures with a level range (vMaNGOS Creature::SelectLevel: a random level, health / mana between)
    lv = Bin()
    ranged = [t for t in crea if t["mx"] > t["mn"]]
    lv.u32(len(ranged))
    for t in ranged:
        lv.u32(t["entry"]); lv.u16(t["mx"]); lv.u32(max(t["hp"], t["hpmax"])); lv.u32(max(t["power"], t["manamax"]))
    sec["CRLV"] = lv.b
    # parity pass: pets and totems (PETX: family, the template's four spells, resistances; PETL: pet_levelstats;
    # PETC: petcreateinfo_spell)
    px = Bin()
    rows = []
    spell_lists = {int(num(g(r, "entry"))): r for r in tables.get("creature_spells", [])}
    for t in crea:
        tt = templates.get(t["entry"], {})
        sp = [int(num(g(tt, f"spell_id{k}", default=0))) for k in (1, 2, 3, 4)]
        if not any(sp):
            # current vMaNGOS schema dropped spell_id1-4; the template's spells are its spell list
            lst = spell_lists.get(int(num(g(tt, "pet_spell_list_id", default=0)))) or \
                spell_lists.get(int(num(g(tt, "spell_list_id", default=0))))
            if lst:
                sp = [int(num(g(lst, f"spellId_{k}", default=0))) for k in (1, 2, 3, 4)]
        fam = int(num(g(tt, "pet_family", default=0)))
        res = [int(num(g(tt, c, default=0))) for c in ("holy_res", "fire_res", "nature_res", "frost_res", "shadow_res", "arcane_res")]
        if any(sp) or fam or any(res):
            rows.append((t["entry"], fam, sp, res))
    px.u32(len(rows))
    for e, fam, sp, res in rows:
        px.u32(e); px.u8(min(255, fam))
        for v in sp: px.u32(v)
        for v in res: px.u16(max(-32000, min(32000, v)) & 0xFFFF)
    sec["PETX"] = px.b
    sec["PETL"] = petl_section(tables)   # pet_levelstats incl. the damage columns (demon melee)
    pc = Bin()
    crow = [r for r in tables.get("petcreateinfo_spell", []) if int(num(g(r, "patch_min", default=0))) <= 10]
    have_pc = {int(num(g(r, "entry"))) for r in crow}
    beasts = [(e, v) for e, v in sorted(build_beast_create.items()) if e not in have_pc]   # batch H: tameable beasts' abilities
    pc.u32(len(crow) + len(beasts))
    for r in crow:
        pc.u32(int(num(g(r, "entry"))))
        for k in (1, 2, 3, 4): pc.u32(int(num(g(r, f"spell{k}"))))
    for e, v in beasts:
        pc.u32(e)
        for k in range(4): pc.u32(v[k] if k < len(v) else 0)
    sec["PETC"] = pc.b

    sp = Bin()
    sp.u32(len(spawn_rows))
    for (entry, x, y, z, o, respawn) in spawn_rows:
        sp.u32(entry); sp.f32(x); sp.f32(y); sp.f32(z); sp.f32(o); sp.u32(respawn); sp.u8(0)
    sec["SPWN"] = sp.b

    lb = Bin()
    lb.u32(len(loot_tables))
    for (lid, lo, hi, ents) in loot_tables:
        ents = [e for e in ents if e[0] in known_items]
        lb.u32(lid); lb.u32(lo); lb.u32(hi); lb.u16(len(ents))
        for (item, chance, mnc, mxc) in ents:
            lb.u32(item); lb.u16(max(1, min(10000, int(round(chance * 100))))); lb.u16(min(65535, mnc)); lb.u16(min(65535, mxc))
    sec["LOOT"] = lb.b

    # parity pass: loot groups (one entry of a group drops), by the order of LOOT / GOBJ / SKIN; older readers skip it
    def grp_bytes(ents):
        ids, outb = {}, []
        for e in ents:
            k = getattr(e, "grp", None)
            if k is None:
                outb.append(0)
            else:
                if k not in ids and len(ids) < 255:
                    ids[k] = len(ids) + 1
                outb.append(ids.get(k, 0))
        return outb
    lg = Bin()
    lg_tabs = [(0, lid, [e for e in ents if e[0] in known_items]) for (lid, lo, hi, ents) in loot_tables]
    lg_tabs += [(1, lid, ents) for lid, ents in go_loot]
    lg_tabs += [(2, lid, ents) for lid, ents in skin_tables]
    lg_tabs = [t for t in lg_tabs if any(getattr(e, "grp", None) is not None for e in t[2])]
    lg.u32(len(lg_tabs))
    for kind, lid, ents in lg_tabs:
        lg.u8(kind); lg.u32(lid); lg.u16(len(ents))
        for gb_ in grp_bytes(ents):
            lg.u8(gb_)
    sec["LGRP"] = lg.b

    it = Bin()
    it.u32(len(items))
    for i in items:
        it.u32(i["entry"]); it.s(i["name"][:200]); it.s(i["desc"][:200]); it.u32(i["display"]); it.u32(i["quality"])
        it.u32(i["inv"]); it.u32(i["ilvl"]); it.u32(i["req"]); it.u32(i["stack"]); it.u32(i["buy"]); it.u32(i["sell"])
        it.u32(i["armor"]); it.u32(i["delay"]); it.f32(i["dmin"]); it.f32(i["dmax"]); it.u32(i["cls"]); it.u32(i["sub"])
    sec["ITEM"] = it.b

    vb = Bin()   # WoWVita "VEND": u32 n, n x {u32 creature, u16 count, count x {u32 item, u16 buy count}}
    by_item = {i["entry"]: i for i in items}
    vlist = [(e, [x for x in goods if x in by_item]) for e, goods in sorted(vendors.items())]
    vlist = [(e, gl) for e, gl in vlist if gl]
    vb.u32(len(vlist))
    for e, gl in vlist:
        vb.u32(e); vb.u16(len(gl))
        for x in gl:
            vb.u32(x); vb.u16(min(65535, by_item[x]["buycount"]))
    sec["VEND"] = vb.b
    build_vendors2(tables, sec, report, set(by_item), {t["entry"] for t in crea if t["npc"] & 0x4})

    hb = Bin()
    hb.u32(len(host))
    for a, b in host:
        hb.u32(a); hb.u32(b)
    sec["HOST"] = hb.b

    info = Bin()   # the sample's start (Northshire Abbey) - the whole map is around it now
    info.u32(map_id); info.u32(9 if map_id == 0 else 0)
    for v in (-8949.95, -132.49, 83.53, 3.07):
        info.f32(v)
    info.s("Eastern Kingdoms (offline)" if map_id == 0 else f"map {map_id} (offline)")
    sec["INFO"] = info.b
    sec["SPEL"] = sample["SPEL"]
    sec["BOTS"] = sample["BOTS"]
    qb = Bin()
    qb.u32(0)           # (the old section: one objective per quest; WoWVita's quests are in QST2)
    sec["QUES"] = qb.b
    q2 = Bin()
    kept = [q for q in quests_out if all(not it or it in known_items for it, n in q["items"])]
    q2.u32(len(kept))
    for q in kept:
        q2.u32(q["id"]); q2.u16(q["level"]); q2.u16(q["minLevel"]); q2.u32(q["races"]); q2.u32(q["classes"])
        q2.u8(q["flags"])
        for k in ("title", "details", "objectives", "request", "reward", "end"):
            long_s(q2, q[k])
        q2.u8(len(q["prev"]))
        for v in q["prev"]:
            q2.i32(v)
        q2.u32(q["nextInChain"])
        q2.u8(len(q["givers"]))
        for v in q["givers"]:
            q2.u32(v)
        q2.u8(len(q["enders"]))
        for v in q["enders"]:
            q2.u32(v)
        for (c, n, t), (it, ic) in zip(q["kills"], q["items"]):
            q2.u32(c); q2.u16(n); q2.u32(it); q2.u16(ic); q2.s(t)
        q2.u32(q["src"][0] if q["src"][0] in known_items else 0); q2.u16(q["src"][1])
        for it, n in q["choice"]:
            q2.u32(it if it in known_items else 0); q2.u16(n)
        for it, n in q["rew"]:
            q2.u32(it if it in known_items else 0); q2.u16(n)
        q2.i32(q["money"]); q2.u32(q["moneyMax"])
        q2.u8(len(q["goGivers"]))
        for v in q["goGivers"]:
            q2.u32(v)
        q2.u8(len(q["goEnders"]))
        for v in q["goEnders"]:
            q2.u32(v)
    sec["QST3"] = q2.b   # (QST2 with the object givers / enders after each quest)
    build.quest_ids = {q["id"] for q in quests_out}   # (GEVT: game_event_quest rows of quests in the pack)
    qr = Bin()   # parity sweep 4: "QRSP" u32 n, (u32 quest, u32 RewSpell, u32 RewSpellCast)
    qrs = [q for q in quests_out if q.get("rewSpell") or q.get("rewSpellCast")]
    qr.u32(len(qrs))
    for q in qrs:
        qr.u32(q["id"]); qr.u32(q["rewSpell"]); qr.u32(q["rewSpellCast"])
    sec["QRSP"] = qr.b
    eb = Bin()   # parity sweep 4: "EXBX" exploration_basexp: u32 n, (u8 level, u32 xp)
    exr = tables.get("exploration_basexp", [])
    eb.u32(len(exr))
    for r in exr:
        eb.u8(int(num(g(r, "level")))); eb.u32(int(num(g(r, "basexp"))))
    sec["EXBX"] = eb.b
    tv = Bin()   # parity sweep 4: "TAVN" the inns: areatrigger_tavern with areatrigger_template's shape
    at_shape = {int(num(g(r, "id"))): r for r in tables.get("areatrigger_template", [])}
    tav = [int(num(g(r, "id"))) for r in tables.get("areatrigger_tavern", [])]
    tav = [t for t in tav if t in at_shape]
    tv.u32(len(tav))
    for t in tav:
        r = at_shape[t]
        tv.u32(t); tv.u16(int(num(g(r, "map_id", "map")))); tv.f32(num(g(r, "x"))); tv.f32(num(g(r, "y"))); tv.f32(num(g(r, "z")))
        tv.f32(num(g(r, "radius"))); tv.f32(num(g(r, "box_x"))); tv.f32(num(g(r, "box_y"))); tv.f32(num(g(r, "box_z"))); tv.f32(num(g(r, "box_orientation")))
    sec["TAVN"] = tv.b
    gb = Bin()
    gb.u32(len(go_templates))
    for t in go_templates:
        gb.u32(t["entry"]); gb.u32(t["type"]); gb.u32(t["display"]); gb.u32(t["faction"]); gb.u32(t["flags"])
        gb.f32(t["size"]); gb.s(t["name"])
        for v in t["data"]:
            gb.u32(v)
        gb.u8(t["gather"]); gb.u32(t["gold"][0]); gb.u32(t["gold"][1])
    gb.u32(len(go_spawns))
    for sp in go_spawns:
        gb.u32(sp["entry"]); gb.f32(sp["x"]); gb.f32(sp["y"]); gb.f32(sp["z"]); gb.f32(sp["o"])
        for v in sp["rot"]:
            gb.f32(v)
        gb.u32(sp["respawn"]); gb.u32(sp["pool"]); gb.u8(sp["state"])
    pools_used = sorted({sp["pool"] for sp in go_spawns if sp["pool"]})
    gb.u32(len(pools_used))
    for pid in pools_used:
        gb.u32(pid); gb.u16(min(65535, pool_max.get(pid, 1)))
    gb.u32(len(go_loot))
    for lid, ents in go_loot:
        gb.u32(lid); gb.u16(len(ents))
        for item, chance, mnc, mxc in ents:
            gb.u32(item); gb.u16(max(1, min(10000, int(round(chance * 100))))); gb.u16(min(65535, mnc)); gb.u16(min(65535, mxc))
    gb.u32(len(go_qloot))
    for lid, it, ch, mn, mx, _cd in go_qloot:
        gb.u32(lid); gb.u32(it); gb.u16(int(min(100.0, ch) * 100)); gb.u16(mn); gb.u16(mx)
    sec["GOBJ"] = gb.b
    sec["SPL2"] = sec_spl2
    sec["SCHN"] = sec_schn
    sec["TRNR"] = sec_trnr
    sec["PSTA"] = sec_psta
    sec["SAFF"] = sec_saff
    sec["SPRC"] = sec_sprc
    sec["SKL2"] = sec_skla
    sec["PTRN"] = build_ptrn   # batch H: Beast Training
    # ---- WoWVita step 5: flight masters' nodes (with the mounts' displays), teleport targets, ships, mount displays
    def display_of(entry):
        t = templates.get(entry)
        if not t:
            return 0
        for k in ("ModelId1", "display_id1", "modelid_1", "ModelId2", "display_id2"):
            v = int(num(g(t, k, default=0)))
            if v:
                return v
        return 0
    tb = Bin()
    tn = newest_patch(tables.get("taxi_nodes", []), ("id",))
    tb.u32(len(tn))
    for nid, r in sorted(tn.items()):
        tb.u32(nid); tb.u32(I(g(r, "map_id"))); tb.f32(F(g(r, "x"))); tb.f32(F(g(r, "y"))); tb.f32(F(g(r, "z")))
        tb.u32(display_of(I(g(r, "mount_creature_id1")))); tb.u32(display_of(I(g(r, "mount_creature_id2"))))
        tb.s(str(g(r, "name", default="")))
    sec["TAXI"] = tb.b
    sp = Bin()
    stp = [r for r in tables.get("spell_target_position", []) if in_build(r)]
    sp.u32(len(stp))
    for r in stp:
        sp.u32(I(g(r, "id"))); sp.u32(I(g(r, "target_map")))
        for k in ("target_position_x", "target_position_y", "target_position_z", "target_orientation"):
            sp.f32(F(g(r, k)))
    sec["STPS"] = sp.b
    pgt = Bin()   # page_text: books, signs, plaques (GAMEOBJECT_TYPE_TEXT, items with a page text)
    pages = [r for r in tables.get("page_text", []) if I(g(r, "entry"))]
    pgt.u32(len(pages))
    for r in pages:
        pgt.u32(I(g(r, "entry"))); pgt.u32(I(g(r, "next_page"))); pgt.s(str(g(r, "text", default="")))
    sec["PGTX"] = pgt.b
    trb = Bin()
    trs = tables.get("transports", [])
    trb.u32(len(trs))
    for r in trs:
        trb.u32(I(g(r, "entry"))); trb.u32(I(g(r, "period"))); trb.s(str(g(r, "name", default="")))
    sec["TRAN"] = trb.b
    md = Bin()
    mounts = set()
    for sid in spell_ids:
        r = spells_db[sid]
        for k in (1, 2, 3):
            if I(g(r, f"effectApplyAuraName{k}")) == 78:
                mounts.add(I(g(r, f"effectMiscValue{k}")))
    mounts = sorted(m for m in mounts if display_of(m))
    md.u32(len(mounts))
    for m in mounts:
        md.u32(m); md.u32(display_of(m))
    sec["MNTD"] = md.b
    tt = Bin()
    trans = [r for r in tables.get("taxi_path_transitions", []) if I(g(r, "build_min", default=0)) <= 5875]
    tt.u32(len(trans))
    for r in trans:
        for k in ("in_path", "out_path", "in_node", "out_node"):
            tt.u32(I(g(r, k)))
    sec["TPTR"] = tt.b
    build_creature_ai(tables, templates, used, spawn_extra, in_pack, sec, report, I, F)
    build_reputation(tables, used, sec, report, I, F)
    build_dungeons(tables, sec, report, I, F)
    build_scripts2(tables, sec, report, I, F, set(used), go_spawns, quests_out, in_pack, templates)
    sec["STOT"] = sec_stot
    def loot_bin(b, tabs):
        b.u32(len(tabs))
        for lid, ents in tabs:
            b.u32(lid); b.u8(len(ents))
            for (item, chance, mnc, mxc) in ents:
                b.u32(item); b.u16(max(1, min(10000, int(round(chance * 100))))); b.u8(min(255, mnc)); b.u8(min(255, mxc))
    kb = Bin()
    sk = [(t["entry"], t["skin"], t["tflags"]) for t in crea if t["skin"] or t["tflags"] & 0x300]
    kb.u32(len(sk))
    for e, lid, fl in sk:
        kb.u32(e); kb.u32(lid); kb.u32(fl)
    loot_bin(kb, skin_tables)
    sec["SKIN"] = kb.b
    pb_ = Bin()   # batch K: PICK - u32 n, n x {u32 creature, u32 loot id}, then the loot tables
    pk = [(t["entry"], t["pick"]) for t in crea if t.get("pick")]
    pb_.u32(len(pk))
    for e, lid in pk:
        pb_.u32(e); pb_.u32(lid)
    loot_bin(pb_, pick_tables)
    sec["PICK"] = pb_.b
    fb = Bin()
    loot_bin(fb, fish_tables)
    fb.u32(len(fish_skill))
    for a, sv in fish_skill:
        fb.u32(a); fb.u16(sv)
    sec["FISH"] = fb.b
    # the continent of every creature / object spawn (the order of SPWN and GOBJ); older readers skip it
    mb = Bin()
    mb.u32(len(spawn_maps))
    for m in spawn_maps:
        mb.u16(m)
    mb.u32(len(go_spawns))
    for sp in go_spawns:
        mb.u16(sp["map"])
    sec["MAP2"] = mb.b
    hb = Bin()
    hb.u32(len(hidden_spawns))
    for i_ in hidden_spawns: hb.u32(i_)
    sec["SPWH"] = hb.b
    # batch I: a creature's own spells (creature_template spell_id1-4) - the bar of one held (charm / possess: Razorgore)
    chb = Bin(); chs = []
    crea_entries = {t["entry"] for t in crea}
    for e in sorted(crea_entries):
        t = templates.get(e, {})
        sp = [I(g(t, f"spell_id{k}", default=0)) for k in (1, 2, 3, 4)]
        sp = [x for x in sp if x and x in in_pack]
        if sp: chs.append((e, sp))
    chb.u32(len(chs))
    for e, sp in chs:
        chb.u32(e); chb.u8(len(sp))
        for x in sp: chb.u32(x)
    # the spells aimed by spell_script_target (Spell::CheckScriptTargeting): u32 n, then (spell, type 0 object / 1 creature
    # / 2 corpse / 3 player, entry, condition)
    stg = [r for r in tables.get("spell_script_target", []) if I(g(r, "build_min", default=0)) <= 5875 and
           (I(g(r, "build_max", default=0)) == 0 or I(g(r, "build_max", default=0)) >= 5875) and I(g(r, "entry")) in in_pack]
    sb = Bin(); sb.u32(len(stg))
    for r in stg:
        sb.u32(I(g(r, "entry"))); sb.u8(I(g(r, "type"))); sb.u32(I(g(r, "targetEntry"))); sb.u32(I(g(r, "conditionId", default=0)))
    sec["SSTG"] = sb.b
    # the 2026 creature static flags (CREATURE_STATIC_FLAG_*): u32 n, then (entry, flags1, flags2) of those with any
    sfb = Bin(); sfr = []
    for e in sorted(crea_entries):
        t = templates.get(e, {})
        f1, f2 = I(g(t, "static_flags1", default=0)), I(g(t, "static_flags2", default=0))
        if str(g(t, "script_name", default="") or ""): f1 &= ~0x8   # (UNKILLABLE: a C++ script's creature - its port decides its death)
        if f1 or f2: sfr.append((e, f1, f2))
    sfb.u32(len(sfr))
    for e, f1, f2 in sfr: sfb.u32(e); sfb.u32(f1); sfb.u32(f2)
    sec["CSTF"] = sfb.b
    build_inhabit(tables, crea_entries, sec)
    build_equipment(tables, crea_entries, set(getattr(build_creature_ai, "guids", set())), sec, report)
    build_disabled_spawns(tables, sec, report)
    build_quest_xp(tables, sec, report)
    build_item_required_spell(tables, sec, report)
    build_item_required_target(tables, sec, report)
    build_item_object_checks(tables, sec, report)
    build_pet_names(tables, sec, report)
    build_trainer_greetings(tables, sec, report)
    build_events(tables, sec, report, set(getattr(build, "quest_ids", set())))
    build_scourge(tables, sec)
    sec["CHSP"] = chb.b   # (SPWH: batch H: u16 map ids (the raids: 409, 469, 509, 531, 533 - MAPS was u8)
    # batch M: FGEN - the female creatures (creature_display_info_addon gender 1 of a creature's display): their lines
    # use broadcast_text's female text (BroadcastText::GetText by the speaker's gender)
    fem = set()
    for r in tables.get("creature_display_info_addon", []):
        if int(num(g(r, "gender", default=2))) == 1: fem.add(int(num(g(r, "display_id"))))
    fg = sorted({t["entry"] for t in crea if t.get("display") in fem})
    fgb = Bin(); fgb.u32(len(fg))
    for e in fg: fgb.u32(e)
    sec["FGEN"] = fgb.b
    # crit / dodge per point of agility, per class and level (vMaNGOS player_crit_per_agility / player_dodge_per_agility)
    ab = Bin()
    agir_counts = {}
    for tname in ("player_crit_per_agility", "player_dodge_per_agility"):
        rows = tables.get(tname, [])
        ab.u32(len(rows))
        for r in rows:
            ab.u8(I(g(r, "class"))); ab.u8(I(g(r, "level"))); ab.f32(F(g(r, "rate")))
        agir_counts[tname.replace("player_", "").replace("_per_agility", "_rates")] = len(rows)
    sec["AGIR"] = ab.b
    sec["PCRE"] = sec_pcre
    sec["ITM2"] = ib.b
    # ---- batch C (ITM3): items' disenchant id, flags, lock, chance-on-hit rates; what openable items hold
    # (item_loot_template) and what disenchanting gives (disenchant_loot_template)
    in_items = {it["entry"] for it in items}
    i3 = []
    for it in items:
        r = items_db[it["entry"]]
        ppm = [F(g(r, f"spellppmrate_{k}", default=0)) for k in range(1, 6)]
        de, fl, lk = I(g(r, "disenchant_id")), I(g(r, "flags")), I(g(r, "lock_id"))
        if de or (fl & 0x4) or lk or any(ppm):
            i3.append((it["entry"], de, fl, lk, ppm))
    ilr, dlr = {}, {}
    for r in tables.get("item_loot_template", []):
        ilr.setdefault(int(num(g(r, "entry"))), []).append(r)
    for r in tables.get("disenchant_loot_template", []):
        dlr.setdefault(int(num(g(r, "entry"))), []).append(r)
    il_tables, dl_tables = [], []
    for lid in sorted(ilr):
        if lid not in in_items:
            continue
        ents = [x for x in entries_of([r for r in ilr[lid] if num(g(r, "ChanceOrQuestChance", "chance")) >= 0]) if x[0] in items_db]
        ents.sort(key=lambda x: -x[1])
        if ents:
            il_tables.append((lid, ents[:32]))
    for lid in sorted(dlr):
        ents = [x for x in entries_of(dlr[lid]) if x[0] in items_db]
        ents.sort(key=lambda x: -x[1])
        if ents:
            dl_tables.append((lid, ents[:16]))
    i3b = Bin()
    i3b.u32(len(i3))
    for (e, de, fl, lk, ppm) in i3:
        i3b.u32(e); i3b.u32(de); i3b.u32(fl); i3b.u32(lk)
        for v in ppm:
            i3b.f32(v)
    for tabs in (il_tables, dl_tables):   # (with each entry's loot group: one of a group drops)
        i3b.u32(len(tabs))
        for lid, ents in tabs:
            gids = {}
            i3b.u32(lid); i3b.u8(len(ents))
            for e in ents:
                item, chance, mnc, mxc = e
                grp = getattr(e, "grp", None)
                gi = gids.setdefault(grp, len(gids) + 1) if grp else 0
                i3b.u32(item); i3b.u16(max(1, min(10000, int(round(chance * 100))))); i3b.u8(min(255, mnc)); i3b.u8(min(255, mxc))
                i3b.u8(min(255, gi))
    sec["ITM3"] = i3b.b
    # batch C2 (ENCH): temporary enchants' charges (spell_enchant_charges), enchant procs' PPM (spell_proc_item_enchant)
    eb = Bin()
    ch = [(I(g(r, "entry")), I(g(r, "charges"))) for r in tables.get("spell_enchant_charges", [])]
    eb.u32(len(ch))
    for e, c in ch:
        eb.u32(e); eb.u16(min(65535, c))
    pp = [(I(g(r, "entry")), F(g(r, "ppmRate"))) for r in tables.get("spell_proc_item_enchant", [])]
    eb.u32(len(pp))
    for e, v in pp:
        eb.u32(e); eb.f32(v)
    sec["ENCH"] = eb.b
    # batch F (QMAL): quests' reward letters (RewMailTemplateId: MailTemplate.dbc text, mail_loot_template items, delay, money)
    qm = [(q["id"], q["mail"]) for q in quests_out if q.get("mail") and q["mail"][0]]
    mlr = {}
    for r in tables.get("mail_loot_template", []):
        mlr.setdefault(int(num(g(r, "entry"))), []).append(r)
    mb2 = Bin()
    mb2.u32(len(qm))
    for qid, (tpl, delay, money) in qm:
        mb2.u32(qid); mb2.u32(tpl); mb2.u32(max(0, delay)); mb2.u32(max(0, money))
    tpls = sorted({m[0] for _, m in qm})
    mtabs = []
    for t in tpls:
        ents = [x for x in entries_of(mlr.get(t, [])) if x[0] in items_db]
        mtabs.append((t, ents[:8]))
    mb2.u32(len(mtabs))
    for t, ents in mtabs:
        gids = {}
        mb2.u32(t); mb2.u8(len(ents))
        for e in ents:
            item, chance, mnc, mxc = e
            grp = getattr(e, "grp", None)
            gi = gids.setdefault(grp, len(gids) + 1) if grp else 0
            mb2.u32(item); mb2.u16(max(1, min(10000, int(round(chance * 100))))); mb2.u8(min(255, mnc)); mb2.u8(min(255, mxc)); mb2.u8(min(255, gi))
    sec["QMAL"] = mb2.b
    # item properties (RPRP): which items roll one (item_template random_property -> an item_enchantment_template entry) and what each
    # entry holds (the ItemRandomProperties ids with their chances: vMaNGOS GetItemEnchantMod); the three enchants of each id come from the
    # converter's safelocs.txt "R" lines
    rb = Bin()
    rpi = [(i["entry"], int(num(g(items_db[i["entry"]], "random_property", "randomproperty", default=0)))) for i in items if i["entry"] in items_db]
    rpi = [(e, v) for e, v in rpi if v]
    rb.u32(len(rpi))
    for e, v in rpi:
        rb.u32(e); rb.u32(v)
    ent_rows = [(int(num(g(r, "entry"))), int(num(g(r, "ench"))), F(g(r, "chance"))) for r in tables.get("item_enchantment_template", [])]
    ent_rows = [x for x in ent_rows if x[0] in {v for _, v in rpi}]
    rb.u32(len(ent_rows))
    for en_, pid, ch_ in ent_rows:
        rb.u32(en_); rb.u32(pid); rb.f32(ch_)
    sec["RPRP"] = rb.b
    # the auras a talent gives the pet (spell_pet_auras: the talent spell, the pet entry (0: any), the aura on the pet)
    pab = Bin()
    pau = [(int(num(g(r, "spell"))), int(num(g(r, "pet", default=0))), int(num(g(r, "aura")))) for r in tables.get("spell_pet_auras", [])]
    pab.u32(len(pau))
    for sp_, pe_, au_ in pau:
        pab.u32(sp_); pab.u32(pe_); pab.u32(au_)
        want.add(sp_); want.add(au_)
    sec["PAUR"] = pab.b
    # pack2 (audit F8): spell-group stack rules + elixir masks (SPGR) - not in the pack before
    sec["SPGR"] = spell_group_section(tables)
    # spell_threat: (spell, flat threat, multiplier) -- the multiplier scales the damage / heal threat, the flat part is Spell::HandleThreatSpells
    thb = Bin()
    thr = [(int(num(g(r, "entry"))), int(num(g(r, "threat", "Threat", default=0))), float(num(g(r, "multiplier", default=1)))) for r in tables.get("spell_threat", [])]
    thb.u32(len(thr))
    for sp_, th_, mu_ in thr:
        thb.u32(sp_); thb.u32(th_); thb.f32(mu_)
    sec["THRT"] = thb.b
    # creature_classlevelstats: (class, level) -> the numbers vMaNGOS Creature::InitStatsForLevel works from (CLST), and each template's
    # class and multipliers (CMUL); the engine builds a creature's stats from these at its real level
    clb = Bin()
    clrows = [r for r in tables.get("creature_classlevelstats", []) if int(num(g(r, "level", default=0))) > 0]
    clb.u32(len(clrows))
    for r in clrows:
        clb.u8(int(num(g(r, "class")))); clb.u16(int(num(g(r, "level"))))
        for c in ("health", "base_health", "mana", "base_mana", "armor", "strength", "agility", "stamina", "intellect", "spirit", "attack_power", "ranged_attack_power"):
            clb.f32(float(num(g(r, c, default=0))))
        clb.f32(float(num(g(r, "melee_damage", default=0)))); clb.f32(float(num(g(r, "ranged_damage", default=0))))
    sec["CLST"] = clb.b
    cmb = Bin()
    cmrows = []
    for t_ in crea:
        tt_ = templates.get(t_["entry"], {})
        if "health_multiplier" in tt_ and clrows:
            cmrows.append((t_["entry"], int(num(g(tt_, "unit_class", default=1))) or 1,
                           float(num(g(tt_, "health_multiplier", default=1))), float(num(g(tt_, "mana_multiplier", default=1))),
                           float(num(g(tt_, "armor_multiplier", default=1))), float(num(g(tt_, "damage_multiplier", default=1))),
                           float(num(g(tt_, "damage_variance", default=0.14)))))
    cmb.u32(len(cmrows))
    for en_, uc_, hm_, mm_, am_, dm_, dv_ in cmrows:
        cmb.u32(en_); cmb.u8(uc_)
        for v_ in (hm_, mm_, am_, dm_, dv_): cmb.f32(v_)
    sec["CMUL"] = cmb.b
    isb = Bin()   # parity pass: item sets (item_template set_id), "ISET": u32 n, (u32 item, u16 set)
    iset = [(i["entry"], int(num(g(items_db[i["entry"]], "set_id", "itemset", default=0)))) for i in items if i["entry"] in items_db]
    iset = [(e, st) for e, st in iset if st > 0]
    isb.u32(len(iset))
    for e, st in iset:
        isb.u32(e); isb.u16(min(65535, st))
    sec["ISET"] = isb.b
    ql = Bin()
    ql.u32(len(qlot))
    for lid, it, ch, mn, mx, _cd in qlot:
        ql.u32(lid); ql.u32(it); ql.u16(int(min(100.0, ch) * 100)); ql.u16(mn); ql.u16(mx)
    sec["QLOT"] = ql.b

    # pack6 LCND: the loot entries' condition_id, sparse - u32 n, n x {u8 kind, u32 loot id,
    # u16 index in that table as written, u32 condition}. Kinds: 0 creature LOOT, 1 object GOBJ,
    # 2 skinning, 3 pickpocket, 4 fishing, 5 item loot, 6 disenchant, 7 mail, 8 creature quest
    # drops (QLOT order, index within the loot id), 9 object quest drops (GOBJ order likewise).
    # Older readers skip the section and keep dropping for everyone, as before.
    lc = Bin()
    lc_rows = []
    def lc_add(kind, lid, ents):
        for idx, e in enumerate(ents):
            if getattr(e, "cond", 0):
                lc_rows.append((kind, lid, idx, e.cond))
    for (lid, lo, hi, ents) in loot_tables:
        lc_add(0, lid, [e for e in ents if e[0] in known_items])
    for lid, ents in go_loot:
        lc_add(1, lid, ents)
    for kind, tabs in ((2, skin_tables), (3, pick_tables), (4, fish_tables),
                       (5, il_tables), (6, dl_tables), (7, mtabs)):
        for lid, ents in tabs:
            lc_add(kind, lid, ents)
    qidx = {}
    for lid, it, ch, mn, mx, cd in qlot:
        idx = qidx.get(lid, 0); qidx[lid] = idx + 1
        if cd:
            lc_rows.append((8, lid, idx, cd))
    qidx = {}
    for lid, it, ch, mn, mx, cd in go_qloot:
        idx = qidx.get(lid, 0); qidx[lid] = idx + 1
        if cd:
            lc_rows.append((9, lid, idx, cd))
    lc.u32(len(lc_rows))
    for kind, lid, idx, cd in lc_rows:
        lc.u8(kind); lc.u32(lid); lc.u16(idx); lc.u32(cd)
    sec["LCND"] = lc.b
    report["loot_conditions"] = len(lc_rows)

    # ---- LTXT: quest / creature / item / NPC / object / page / gossip / greeting /
    # broadcast texts in other languages, from the dump's locales_* tables (where
    # present) and a ptBR translation directory; English stays the fallback, and
    # translations for ids this pack does not carry are left out
    localized = _ltxt.LocalizedTexts()
    present = localized.add_locales_tables(tables)
    if translations_ptbr:
        localized.add_translation_dir(translations_ptbr)
    localized.resolve_npc_texts(tables)
    keep = {_ltxt.SURFACE_QUEST: {q["id"] for q in kept},
            _ltxt.SURFACE_CREATURE: {c["entry"] for c in crea},
            _ltxt.SURFACE_ITEM: {i["entry"] for i in items},
            _ltxt.SURFACE_GAMEOBJECT: {t["entry"] for t in go_templates},
            _ltxt.SURFACE_PAGE_TEXT: {int(num(g(r, "entry"))) for r in tables.get("page_text", [])}}
    dropped = localized.keep_only(keep)
    if len(localized):
        sec["LTXT"] = localized.section_bytes()
    report["localized"] = localized.coverage(keep)
    if present:
        report["localized"].append("LTXT locales tables in the dump: " + ", ".join(present))
    if dropped:
        report["localized"].append(f"LTXT: {dropped} translations for ids not in this pack left out")
    report["counts"] = dict(creatures=len(crea), spawns=len(spawn_rows), invisible_skipped=skipped_invisible,
                            items=len(items), loot=len(loot_tables), hostile_factions=hostile_n,
                            neutral_factions=neutral_n, vendors=len(vlist),
                            vendor_items=sum(len(gl) for _, gl in vlist), quests=len(kept), quest_drops=len(qlot),
                            objects=len(go_templates), object_spawns=len(go_spawns), object_pools=len(pools_used),
                            player_spells=len(spell_ids), trainers=len(trainers), spell_ranks=len(chains))
    report["counts"].update(agir_counts)
    report["counts"]["localized_strings"] = len(localized)
    return sec



def modernize(tables):
    """A dump of today's vMaNGOS world (the 2021 full dump plus sql/migrations) has a newer schema: rebuild the older
    columns the rest of this exporter reads, the way the 2026 core derives them.
      creature_template: health, mana, armor and damage are multipliers of creature_classlevelstats (by unit_class and
        level; Creature::InitStatsForLevel); unit_flags, type_flags and regeneration are static_flags1/2
        (Creature::ToggleUnitFlagsFromStaticFlags, CreatureInfo::GetTypeFlags); spell_id1-4 are creature_charm_spells.
      scripted_areatrigger is areatrigger_template's script_name; creature_movement(_template) has extra paths
        (path_id - the default is 0); transports have one row per client build; the agility rates ship in the dump."""
    def I_(v):
        try: return int(float(v))
        except Exception: return 0

    def F_(v):
        try: return float(v)
        except Exception: return 0.0
    ct = tables.get("creature_template", [])
    if ct and "health_min" not in ct[0] and "health_multiplier" in ct[0]:
        cls = {(I_(r["class"]), I_(r["level"])): r for r in tables.get("creature_classlevelstats", [])}
        top = {}
        for (c, l) in cls: top[c] = max(top.get(c, 0), l)

        def stats(c, l):
            c = c if c in top else 1
            return cls.get((c, max(1, min(l, top[c]))), {})
        charm = {}
        for r in sorted(tables.get("creature_charm_spells", []), key=lambda r: (I_(r.get("entry")), I_(r.get("slot")))):
            if I_(r.get("patch_min", 0)) <= 10 and I_(r.get("patch_max", 10)) >= 10:
                charm.setdefault(I_(r["entry"]), []).append(I_(r["spell_id"]))
        for t in ct:
            uc, mn = I_(t.get("unit_class")), max(1, I_(t.get("level_min")))
            mx = max(mn, I_(t.get("level_max")))
            lo, hi, mid = stats(uc, mn), stats(uc, mx), stats(uc, (mn + mx) // 2)
            hm, mm, am = F_(t.get("health_multiplier", 1)), F_(t.get("mana_multiplier", 1)), F_(t.get("armor_multiplier", 1))
            var = F_(t.get("damage_variance", 0.14))
            t["health_min"] = max(1, round(F_(lo.get("health")) * hm)); t["health_max"] = max(1, round(F_(hi.get("health")) * hm))
            t["mana_min"] = round(F_(lo.get("mana")) * mm); t["mana_max"] = round(F_(hi.get("mana")) * mm)
            t["armor"] = round(F_(mid.get("armor")) * am)
            avg, ravg = F_(mid.get("melee_damage")), F_(mid.get("ranged_damage"))
            t["dmg_min"], t["dmg_max"] = avg * (1 - var), avg * (1 + var)   # (damage_multiplier: applied by build())
            t["ranged_dmg_min"], t["ranged_dmg_max"] = ravg * (1 - var), ravg * (1 + var)
            t["attack_power"], t["ranged_attack_power"] = I_(mid.get("attack_power")), I_(mid.get("ranged_attack_power"))
            t["dmg_school"] = I_(t.get("damage_school")); t["dmg_multiplier"] = 1
            sf1, sf2 = I_(t.get("static_flags1")), I_(t.get("static_flags2"))
            uf = (0x100 if sf1 & 0x20 else 0) | (0x200 if sf1 & 0x40 else 0) | (0x2000000 if sf1 & 0x200 else 0) | (0x8000 if sf1 & 0x10000000 else 0)
            t.setdefault("unit_flags", uf)
            tf = 0
            for bit, out in ((0x10, 1), (0x200000, 2), (0x10000, 4), (0x800000, 8), (0x1000000, 16), (0x40000000, 32)):
                if sf1 & bit: tf |= out
            if sf2 & 8: tf |= 64
            t.setdefault("type_flags", tf)
            t.setdefault("regeneration", 0 if sf1 & 0x400 else 3)
            t.setdefault("dynamic_flags", 0)
            sp = charm.get(I_(t.get("entry")), [])
            if I_(t.get("totem_spell_id")): sp = [I_(t.get("totem_spell_id"))] + sp   # (a totem's spell was spell_id1)
            for k in (1, 2, 3, 4):
                t.setdefault(f"spell_id{k}", sp[k - 1] if k <= len(sp) else 0)
    at = tables.get("areatrigger_template", [])
    if at and "script_name" in at[0] and not any("entry" in r for r in tables.get("scripted_areatrigger", [])):
        tables["scripted_areatrigger"] = [{"entry": r["id"], "script_name": r["script_name"]} for r in at if r.get("script_name")]
    for tn in ("creature_movement", "creature_movement_template"):
        rs = tables.get(tn, [])
        if rs and "path_id" in rs[0]:
            tables[tn] = [r for r in rs if I_(r.get("path_id")) == 0]
    tr = tables.get("transports", [])
    if tr and "build" in tr[0]:
        best = {}
        for r in tr:
            b = I_(r.get("build"))
            if b <= 5875 and (I_(r["entry"]) not in best or b >= I_(best[I_(r["entry"])].get("build"))): best[I_(r["entry"])] = r
        tables["transports"] = list(best.values())
    for tn in ("player_crit_per_agility", "player_dodge_per_agility"):
        seen, out = set(), []
        for r in tables.get(tn, []):
            k = tuple(sorted((a, str(b)) for a, b in r.items() if a != "rate"))
            if k not in seen: seen.add(k); out.append(r)
        if out: tables[tn] = out
    for tn, rs in tables.items():   # ScriptMgr::LoadScripts: ORDER BY id, delay, priority (the steps of one moment in order)
        if rs and "priority" in rs[0] and "delay" in rs[0] and "command" in rs[0]:
            rs.sort(key=lambda r: (I_(r.get("id")), I_(r.get("delay")), I_(r.get("priority"))))
    gy = tables.get("game_graveyard_zone", [])
    if gy and "patch_min" in gy[0]:
        tables["game_graveyard_zone"] = [r for r in gy if I_(r.get("patch_min")) <= 10 and I_(r.get("patch_max", 10)) >= 10]
    return tables


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--sql", nargs="+", required=True, help="world dump(s): .sql or .sql.gz")
    ap.add_argument("--factions", default=None, help="factions.txt written by the converter (w3dconv --texts-only); "
                                                   "not needed with a vMaNGOS dump (it has faction_template)")
    ap.add_argument("--map", default="0", help="0 Eastern Kingdoms (default), 1 Kalimdor, or both: 0,1 (the first is the "
                                              "pack's home: its INFO spawn point)")
    ap.add_argument("--out", required=True)
    ap.add_argument("--no-compress", action="store_true")
    ap.add_argument("--translations-ptbr", metavar="DIR", default=None,
                    help="directory of ptBR translation SQL (UPDATE-style, e.g. sql/translations/ptBR); "
                         "packed into LTXT as Portuguese, English fallback")
    args = ap.parse_args()

    report = {"errors": [], "warn": []}
    print("reading the dump ...", flush=True)
    # the per-level agility rates (crit / dodge) are newer vMaNGOS tables than most dumps: they ship next to this script
    rates = os.path.join(os.path.dirname(os.path.abspath(__file__)), "vmangos_agility_rates.sql")
    tables = modernize(load_dump(list(args.sql) + ([rates] if os.path.exists(rates) else [])))
    print("  " + ", ".join(f"{k}: {len(v)}" for k, v in sorted(tables.items())), flush=True)
    for required in ("creature_template", "creature", "item_template"):
        if not tables.get(required):
            report["errors"].append(f"table {required} not found in the dump")
    if report["errors"]:
        print("\n".join(report["errors"]))
        return 1
    maps = [int(m) for m in str(args.map).split(",") if m.strip()]
    sec = build(tables, load_factions(args.factions) if args.factions else {}, maps[0], report, maps=maps,
                translations_ptbr=args.translations_ptbr)
    write_pack(args.out, sec, compress=not args.no_compress)
    _, back = read_pack(args.out)
    mine = dict(report["counts"])
    validate_sections(back, report)
    report["counts"] = dict(mine, **{k: v for k, v in report.get("counts", {}).items() if k not in mine})
    with open(args.out + ".quests_out.tsv", "w") as qf:   # (the Kalimdor audit: every quest left out, and why)
        qf.write("id\ttitle\tlevel\tzone\tcontinent\treason\n")
        for row in report.get("quests_out_rows", []):
            qf.write("\t".join(str(x) for x in row) + "\n")
    report.pop("quests_out_rows", None)
    for line in report.get("localized", []):
        print(line, flush=True)
    errs = write_report(args.out + ".report.txt", report)
    print(f"wrote {args.out} ({os.path.getsize(args.out)} bytes): " +
          ", ".join(f"{k}={v}" for k, v in report["counts"].items()) +
          f"; {len(errs)} errors, {len(report['warn'])} warnings (see {args.out}.report.txt)")
    return 1 if errs else 0


if __name__ == "__main__":
    sys.exit(main())
