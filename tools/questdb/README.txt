questdb.bin - where the objectives of quests are. Copy it to the SD card: sdmc:/3ds/w3dproto/questdb.bin

Classic (1.12) only.

Questie (version 1, zone percent) — the file shipped in the tree:
    python3 questie_import.py <QuestieDB>/data/Classic questdb.bin
  ~4100 vanilla quests. Creature / object / item spawns and explore triggers.
  Needs zone maps in ui.w3dp to turn percent into world yards.
  Questie is GPL-3; this file is derived from its data.

Optional: any classic TrinityCore-style world SQL (version 2, world yards):
    python3 tdb_import.py <classic_world.sql> questdb.bin
  Same layout, world coordinates so no zone maps are required. Pulls quest_poi
  points when the tables exist. Use only a classic dump; the importer does not
  filter expansions. TrinityCore data is GPL-2.

The client reads both (header word 1 = zone percent, 2 = world yards).
Quests neither source knows are still tracked in the text tracker but have no map markers.
