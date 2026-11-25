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

Vendors: the pack's `VEND` section (npc_vendor / npc_vendor_template; limited-stock items left out) - talking to a
vendor opens its list, buying and selling change the backpack and the money, and backpack items can be worn
(`CMSG_AUTOEQUIP_ITEM`: weapon damage and armour follow). No buyback, repairs or bags yet.

No companions: the upstream core gives the player four AI party members; WoWVita leaves them out. An empty
`ux0:data/wowvita/offline_party.txt` brings them back.

Quests (WoWVita): the `QST2` section holds every quest a player can finish on the map - given and taken by
creatures spawned there, killing creatures spawned there, gathering items their loot (`QLOT`: quest-only drops,
dropped while a quest wants them) or vendors provide. Chains (PrevQuestId / NextQuestId, any one done), race and
class masks, minimum level, source items, choice and fixed rewards, money and mangos' XP formula. The client gets
the original packets (quest giver marks, list / details / items wanted / reward, `SMSG_QUEST_QUERY_RESPONSE`,
the quest log update fields, kill / item progress). Eastern Kingdoms: 985 quests. Left out (the report lists the
counts): quests started by items or objects, objects as objectives or item sources (no gameobjects offline yet),
exploration / escort / event quests, profession and reputation quests. The pack made from the CMaNGOS classic-db
ships in the VPK (`romfs:/offline_ek.w3do`); an `offline.w3do` of your own is used first when it has quests.

World objects (WoWVita, the `GOBJ` section): doors, buttons, quest givers, chests, decorations, chairs, campfires and
forges, texts, quest objects, elevators, mailboxes; within 100 yd of the player (a pool of 384). Pools (chests, herbs,
ore) show their max_limit at a time and move on after a looted one's respawn. Chests roll their loot (quest-only drops
while a quest wants them); quest objects count for "use" objectives and light up (GO_DYNFLAG_LO_ACTIVATE) while a quest
needs them; object quest givers have their quest windows. Herbs and ore say "Requires Herbalism / Mining" until the
professions come. Eastern Kingdoms: 23 560 object spawns, 1 211 quests.

Still missing (the offline core's own limits): traps, fishing, trainers, talents, creature spells beyond the
documented subset, pathfinding, other maps. The start is Northshire Abbey.

Test: `net/tests/run_offline_grid.sh offline.w3do`.
