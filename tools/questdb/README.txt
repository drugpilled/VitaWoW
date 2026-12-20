questdb.bin - where the objectives of quests are. Copy it to the SD card: sdmc:/3ds/w3dproto/questdb.bin

Two sources, same file format, different coverage:

Questie (version 1, zone percent) — best for a 1.12 client:
    python3 questie_import.py <QuestieDB>/data/Classic questdb.bin
  ~4100 vanilla quests. Includes creature / object / item spawns and explore triggers
  (Questie's own trigger points). Needs zone maps in ui.w3dp to turn percent into world yards.
  Questie is GPL-3; this file is derived from its data.

TrinityCore Forever (version 2, world yards) — more quests, no zone maps needed:
    python3 tdb_import.py TDB_full_world_forever_*.sql questdb.bin
  ~4219 quests of quest_template_classic_level (3847 overlap with Questie, 372 Forever-only,
  253 Questie-only mostly Turtle WoW). Now also imports quest_poi / quest_poi_points when
  present, so explore and other POI objectives get location blips. TrinityCore data is GPL-2.

The client reads both (header word 1 = zone percent, 2 = world yards) and draws the same
areas. Use the Questie file for a 1.12 server; use the Forever file for a Forever server.
Quests neither database knows are still tracked in the text tracker but have no map markers.
