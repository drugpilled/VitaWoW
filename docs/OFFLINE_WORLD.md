# WoWVita: the whole continent offline

The upstream offline mode ships a small Northshire sample. WoWVita adds what a whole-continent pack needs:

- **Spawn grid** (`net/offline/offline_world.cpp`, `World::updateActivation`): the spawns are kept in 64-yard cells;
  every 0.5 s the creatures within 100 yd of the player get an entity in the pool (nearest first, the pool holds 160),
  those farther than 130 yd (and not chasing anyone) leave it. The client gets `SMSG_UPDATE_OBJECT` / `SMSG_DESTROY_OBJECT`
  (`SimEvent::Appear` / `Vanish`). A creature that leaves dead keeps its respawn time.
- **Neutral creatures**: a `HOST` pair whose first faction has bit 31 set means "may be attacked, only fights back"
  (`WorldData::attackable`, `World::canAttack`). Red creatures still attack on sight.
- **Hash lookups** for creatures, items, loot tables and hostility (thousands of entries).
- **Larger limits**: 16 384 creature templates, 131 072 spawns, 32 768 items and loot tables.

## Making the pack

You need a world database dump of a 1.12 server (CMaNGOS classic-db `Full_DB/ClassicDB_1_12_1_*.sql.gz`, or a
vMaNGOS world dump) and the `factions.txt` the converter writes (`w3dconv --texts-only`, or the interface step):

```
python3 tools/offline_data/export_world_sql.py --sql ClassicDB_1_12_1_z2815.sql.gz --factions factions.txt \
    --map 0 --out offline.w3do
```

Map 0 (Eastern Kingdoms) gives about 24 000 spawns, 3 300 creature kinds and 3 500 items in 0.7 MB. Copy
`offline.w3do` to `ux0:data/wowvita/offline.w3do`; without it the game uses the Northshire sample.

Languages (the `LTXT` section, `tools/offline_data/localized_text.py`): quest, creature, item, NPC/broadcast,
gameobject, page, gossip-option and quest-greeting texts in other languages ride in one extra section, keyed by
(language, surface, id, field); the English strings stay where they were and are the per-entry fallback, so a pack
without `LTXT` (every older pack) and a reader that does not know it both behave exactly as before. The exporter
reads the dump's `locales_*` tables wherever they are present (`locales_quest`, `locales_creature`, `locales_item`,
`locales_npc_text` - mapped through `npc_text.BroadcastTextID` onto the broadcast line it translates -
`locales_gameobject`, `locales_page_text`, `locales_gossip_menu_option`, `locales_quest_greeting`,
`locales_broadcast_text`). The `_locN` suffix is the MaNGOS locale index (1 koKR, 2 frFR, 3 deDE, 4 zhCN, 5 zhTW,
6 esES, 7 esMX, 8 ruRU); the pack stores the client's interface languages (ru, es - esES and esMX as one Spanish,
esES winning - de, fr) and counts koKR/zhCN/zhTW in the report without packing them. Brazilian Portuguese has no
1.12 `_locN` slot: point `--translations-ptbr DIR` at a `sql/translations/ptBR` directory and its UPDATE-style
files (against `locales_*` or the English tables) are packed as Portuguese. The exporter prints and reports the
coverage per language and surface (strings, and how many of the pack's quest/creature/item/object/page ids have a
translation), and leaves out translations for ids the pack does not carry. The shipped `data/offline_ek.w3do`
predates this and carries no `LTXT` yet: offline texts stay English until the pack is rebuilt from a dump that
has the locales tables (plus the ptBR directory).

Vendors: the pack's `VEND` section (npc_vendor / npc_vendor_template; limited-stock items left out) - talking to a
vendor opens its list, buying and selling change the backpack and the money, and backpack items can be worn
(`CMSG_AUTOEQUIP_ITEM`: weapon damage and armour follow). No buyback, repairs or bags yet.

No companions: the upstream core gives the player four AI party members; WoWVita leaves them out. An empty
`ux0:data/wowvita/saves/offline_party.txt` brings them back.

Quests (WoWVita): the `QST2` section holds every quest a player can finish on the map - given and taken by
creatures spawned there, killing creatures spawned there, gathering items their loot (`QLOT`: quest-only drops,
dropped while a quest wants them) or vendors provide. Chains (PrevQuestId / NextQuestId, any one done), race and
class masks, minimum level, source items, choice and fixed rewards, money and mangos' XP formula. The client gets
the original packets (quest giver marks, list / details / items wanted / reward, `SMSG_QUEST_QUERY_RESPONSE`,
the quest log update fields, kill / item progress). Eastern Kingdoms: 985 quests. Left out (the report lists the
counts): quests started by items or objects, objects as objectives or item sources (no gameobjects offline yet),
exploration / escort / event quests, profession and reputation quests. The pack made from the vMaNGOS world database
ships in the VPK (`romfs:/offline_ek.w3do`); an `offline.w3do` of your own is used first when it has quests.

World objects (WoWVita, the `GOBJ` section): doors, buttons, quest givers, chests, decorations, chairs, campfires and
forges, texts, quest objects, elevators, mailboxes; within 100 yd of the player (a pool of 384). Pools (chests, herbs,
ore) show their max_limit at a time and move on after a looted one's respawn. Chests roll their loot (quest-only drops
while a quest wants them); quest objects count for "use" objectives and light up (GO_DYNFLAG_LO_ACTIVATE) while a quest
needs them; object quest givers have their quest windows. Herbs and ore say "Requires Herbalism / Mining" until the
professions come. Eastern Kingdoms: 23 560 object spawns, 1 211 quests.

Spells (WoWVita step 2, `net/offline/offline_spells.cpp`): the player casts whole spells from the pack's `SPL2` section
(vMaNGOS spell_template: 13 418 spells - every class spell, trainer spell, starting spell, item spell and creature spell,
with their triggers). Checks (power, reagents, range, cooldowns and categories, the global cooldown, stances and forms,
combo points, Overpower / Execute states, stun / silence / pacify), cast times, channels, the targets of each effect
(chains, cones, areas around the caster / target / a point, the party), the effects (damage with spell power, weapon
strikes, heals, auras, energize, leech, mana burn, dispel, interrupt, charge, combo points, triggers, learning), auras
(damage / heal / energize / leech / trigger over time, stats, resistances, attack power, damage and healing done / taken,
haste, speed, stun / root / fear / silence, absorbs, mana shield, shapeshift forms and warrior stances, stealth), persistent
areas (Blizzard, Consecration). The player's stats come from the level tables (`PSTA`: player_levelstats /
player_classlevelstats / player_xp_for_level), crit and dodge from the per-level agility rates (`AGIR`: vMaNGOS
player_crit_per_agility / player_dodge_per_agility, shipped as tools/offline_data/vmangos_agility_rates.sql) and the
worn gear's stats (`ITM2`); equip spells are passive auras. The swing
uses the attack table (miss, dodge, parry, glancing, crit), next-swing abilities (Heroic Strike), rage from damage, energy
and spirit regeneration with the five-second rule. New characters start with playercreateinfo's spells, gear, action bar
and place (`PCRE`). Trainers (`TRNR`: npc_trainer + npc_trainer_template) teach for money, by level and previous rank.
Cast times, durations, ranges and radii come from the game's own Spell*.dbc: the converter writes `spellidx.txt`
(updates/update-texts-r29-vita.cmd copies it); without it the engine guesses them and perf_events.txt says so. Companions and
creatures still use the core's simpler spells; talents, professions and pets come later.

Still missing (the offline core's own limits): traps, fishing, talents, professions, pets, pathfinding, travel between the continents, instances.
Skills and talents (WoWVita step 3, `net/offline/offline_talents.cpp`): the player's skills come from the spells it knows
(`SKLA`: skill_line_ability) - weapons and defense from 1 up to 5 per level, rising in combat by vMaNGOS's
UpdateCombatSkills chances; armor and class lines at 1/1, languages at 300 - and are saved per character. Swings and
weapon strikes use vMaNGOS's attack table (RollMeleeOutcomeAgainst: miss, dodge, parry, glancing, block, crit, crushing,
each moved by weapon skill against defense, the low-level reductions, attacks from behind). Talents come from the game's
own talents.txt (the converter writes it): a point per level from 10, the tier (5 points a row) and prerequisite rules,
each rank replacing the last; class trainers unlearn them (1 gold, then 5 more each time up to 50, a step less each
month). Talents work through their spells: stat and percentage auras, spell modifiers (`SAFF`: spell_affect, else the
spell's EffectItemType - cost, cast time, cooldown, damage, crit, crit damage, duration, range, radius ...) and procs
(`SPRC`: spell_proc_event - flags, outcomes, chances, procs per minute, cooldowns, charges). Gear needs the class's
proficiency (its PROFICIENCY spells), the item's class / race masks, level and skill. Tests: run_offline_spells.sh pack
"" net/tests/data/talents_sample.txt.

Professions (WoWVita step 4, `net/offline/offline_professions.cpp`): profession ranks come from their spells' SKILL /
SKILL_STEP effects (75 per rank), two primary professions at most (trainers show the third red), recipes that need a
skill wait for it. Herbs, veins and locked chests open with the gathering spells against the game's locks.txt (the
skill each needs), tools in the bags (`STOT`: Mining Pick, Skinning Knife, Blacksmith Hammer ...), one skill-up per node.
Looted beasts become skinnable (`SKIN`: skinning_loot_template). Recipes create their items next to their spell focus
(anvils, forges, campfires), with skill-ups by the recipe's yellow / green / grey ranks (`SKL2`). Fishing casts a bobber
onto the game's water, the fish bites 3-17 seconds before the end, the zone's fishing skill (`FISH`:
skill_fishing_base_level) and loot decide the catch, schools of fish always bite. Items are used (potions, food,
bandages, scrolls), recipes learned from their items. The pack carries every item of 1.12 now.

Both continents: the pack holds Eastern Kingdoms and Kalimdor (`--map 0,1`; the `MAPS` section gives each creature and
object spawn its continent) and the world only brings the player's continent to life. Every race starts in its own
zone (Northshire, Coldridge Valley, Deathknell, Shadowglen, Valley of Trials, Red Cloud Mesa).

Travel (WoWVita step 5, `net/offline/offline_travel.cpp`, the server side in `offline_server.cpp`): every race starts
knowing its capital's flight path (vMaNGOS PlayerTaxi::InitTaxiNodes); talking to a flight master learns its node
(`TAXI`: taxi_nodes, with the mounts' displays) and opens the flight map. Flights follow the game's own TaxiPathNode
points (the converter's transports.txt; a leg of taxi.txt is matched to the path that ends at its two nodes), with
taxi_path_transitions (`TPTR`) between legs, 32 yd/s, each leg paid when it starts, on the flight master's gryphon /
wyvern / hippogryph; nothing fights a flying player. Innkeepers offer "Make this inn your home"; the hearthstone and
Astral Recall go to the bind point, mage teleports and portals to spell_target_position (`STPS`). A teleport to the
other continent is SMSG_TRANSFER_PENDING + SMSG_NEW_WORLD, the old continent's world goes and the new one comes up.
Ships and zeppelins (`TRAN`: transports) sail their TaxiPathNode paths on the wall clock, the same simulation the client
runs; standing on one (the client's ONTRANSPORT movement) carries the player across with it. Riding mounts show
(`MNTD`: the mount creatures' displays). The save (version 5) keeps the known flight paths and the bind point.

Creature AI (WoWVita step 6, `net/offline/offline_creature_ai.cpp`): the vMaNGOS rules for who notices whom (detection
range, a yard per level difference, at least 5 yd; defensive creatures do not aggro), creature spell lists (`CSPL`:
creature_spells, every 1.2 s with their chances, targets, flags and timers; ranged casters stand back and cast), cast
through the whole-spell engine so they can be interrupted, pushed back and resisted; calling for assistance (the same
faction within 10 yd, 1.5 s later) and for help (call_for_help_range away from home); leashing (50 yd from where the fight
began and 12 s without being hit, or leash_range) and evading home at full health. EventAI (`EVAI` / `EVSC`:
creature_ai_events and creature_ai_scripts, generic_scripts) with phases, chances and repeat timers runs the script
commands creatures use most: talking (`BTXT`: broadcast_text, sent as monster say / yell / emote), emotes, casting,
fleeing for help at low health, phases, summons, despawns, flags, melee / chase switches, auras, invincibility, stand
state, faction. Out of combat creatures wander (wander_distance), walk their waypoints (`WAYP`: creature_movement), keep
formation (`CGRP`: creature_groups) and wear their addon's stand state, emote, mount and auras (`CADD`, `CAI1`).

Reputation, mail, dungeons (WoWVita step 7). Reputation (`net/offline/offline_reputation.cpp`; `FACT`, `OKRP`, `RSPL`,
`QREP`, `IREP`) follows vMaNGOS ReputationMgr: base standings by race and class, kills (gray kills give 20 %) and quests
(less once you outlevel them) with spillover, at war, and the reaction it gives creatures. Honored or better takes 10 %
off at vendors and flight masters, and vendor items and quests can require a rank. Mail works between the save's own
characters: 30c postage, items, money, COD, 30 days. The save keeps reputation, letters, and exploration
objectives. Dungeons (`ATTP`: areatrigger_teleport, `MAPT`: map_template) are entered through their area triggers, with a
level check. Each keeps its dead until it resets, 30 minutes after you leave. Death is vMaNGOS's flow: release to the
nearest graveyard of your side (`GYZN`: game_graveyard_zone, and the converter's safelocs.txt from WorldSafeLocs.dbc; from
a dungeon, the graveyard outside its entrance). Then either walk back and reclaim the body after 30 s at half health, or
take the spirit healer's resurrection with Resurrection Sickness from level 11. A ghost whose body lies in a dungeon comes
back to life at its door. Exploration objectives (`ATQR`: areatrigger_involvedrelation) are met when you reach their
trigger.

Durability (`net/offline/offline_durability.cpp`, switchable on the Companions page): worn gear loses 10 % on death and
25 % more (the backpack too) at a spirit healer, and a point on 0.5 % of hits taken and dealt. A broken item gives no
stats. Anvil vendors (npc flag 0x4000) repair it at DurabilityCosts x DurabilityQuality (from the converter's
safelocs.txt), with the reputation discount. The save is version 8.

Companions (WoWVita step 8, `net/offline/offline_companions.cpp`, rotations in `offline_bots.cpp`): hired companions (and
the "Start with 4" party) are whole characters in the spell engine. They know every spell their class trainers and class
quests teach at their level, in its highest rank. They spend talent points for their spec (a standard build, from the
converter's talents.txt). They wear the best items for their level among the pack's obtainable ones, plus anything better
the player trades them. Their stats come from the same race, class, level and gear tables as the player's. In a fight they
follow a priority rotation per spec. Out of combat they keep party buffs, armors and aspects up, eat and drink, and
resurrect the dead (the player gets the usual resurrection request). The save is version 9.

Test: `net/tests/run_offline_grid.sh offline.w3do`.
