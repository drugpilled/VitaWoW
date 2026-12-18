# Handoff: finishing WoWVita single player

For current status read `docs/MASTER_CHECKLIST.md` first, then `docs/CHECKLIST.md` (the living to-do list, player-facing first: update it in the same commit as the work), `docs/DEBUG.md` (the offline `.dbg` test commands), `docs/DEVELOPMENT.md` and `docs/PARITY_GAPS.md`.

## The project

- PS Vita client for WoW 1.12.1 with an offline single player that should match vMaNGOS 1:1.
- Fork of Raizhald's WoWVita, which is based on ponuno's WoW3DS. Both upstreams have no license file; this repo is GPL-3.0, which needs their OK.
- **Players must provide their own game data.** No Blizzard data may be included, shared or requested, in the repo, in issues, or in tests.
- Repo: `drugpilled/VitaWoW`, public. Repo settings (visibility, topics) cannot be changed through the automation proxy; the owner does that by hand.

## vMaNGOS references (the source of truth for behavior)

- Core (script command definitions, spell and AI behavior): https://github.com/vmangos/core
- Developer wiki (world database tables, setup): https://github.com/vmangos/wiki, world tables at https://github.com/vmangos/wiki/wiki/World-Database
- World database dumps and migrations: https://github.com/brotalnia/database. The pack was built from `world_full_14_june_2021` plus the migrations after it; check that repo's releases and migrations folder for the exact files.
- Do not use cMaNGOS or other mangos-zero databases: the single player must match vMaNGOS exactly.

## Where the work stands

- Almost everything on the port list is done and tested. What is left is in `docs/PARITY_GAPS.md`:
  - script commands 88–90 and 93 and creature spawn spells are implemented; command 91 still approximates grid expiry/configured activation distances (PARITY_GAPS.md).
  - Anthion's Parting Words (needs the Stratholme Ysida event)
  - Deeprun Tram map 369 is integrated; quests 6661/6662 merged in 5f09fe0f (verify in game); remaining transport timing and rendering acceptance.
  - Stormwind Rendezvous / The Great Masquerade (largest)
  - holidays: done 2026-12-17 (offline_events.cpp, the console's clock); what is not ported is in the PARITY_GAPS Holidays row
- Script command 92 (zone-wide aura) is done.
- Open bug: an invisible wall at Silverpine Forest 65.8, 26.2 (the wooden beams round the platform in Rot Hide Graveyard; their collision is wider than the model). The converter now clamps a doodad's collision hull to its drawn extent. **Not verified:** the owner must re-convert the map data with the new `w3dconv.exe` and test the spot.
- Historical pre-existing test failures (not a current baseline): run_offline.sh "idle creatures send no spline churn while idle 6 -> 9", and the Polarity Shift check (fails only in the full run, flaky).

## How the offline pack is built

- Needs a local MariaDB loaded with vMaNGOS `world_full_14_june_2021` plus migrations (dump at `/tmp/vmdb/world_2026.sql` in the old environment; rebuild it if it is gone):
  `mariadbd --user=mysql --skip-grant-tables --max_allowed_packet=1G --innodb_buffer_pool_size=2G &`
- Build the pack:
  `python3 tools/offline_data/export_world_sql.py --sql <world.sql> --map <maps> --out <file>.w3do`, then copy it to `data/offline_ek.w3do`.
  Maps: 0,1,33,34,36,43,47,48,70,90,109,129,189,209,229,230,249,289,309,329,349,389,409,429,469,509,531,533.
- The holidays (GEVT and the holiday spawns, quests, AI ...) went into the shipped pack with `tools/offline_data/merge_holidays.py`:
  `python3 merge_holidays.py data/offline_ek.w3do base.w3do candidate.w3do out.w3do`, where base is an export by the exporter before
  GEVT (git show of export_world_sql.py before 2026-12-17) and candidate today's, both over the same dump. The dump must keep
  game_event's wall-clock times: vmangos_current_dump.sh now dumps with --skip-tz-utc (a plain mysqldump moved every holiday by the
  machine's UTC offset).
- The exporter has allow-lists (EK_SUMMONS, EK_TEXTS, EK_EVENT_QUESTS, EK_OBJECTS, EK_DESPAWNED, EK_SPELLS, QUESTLESS_ESCORTS). A creature, object or text that a script uses must be in the right list or it is missing in game.
- Escort scripts keep their actions per point under "points" in `escort_scripts.json`.

## Testing

- Rebuild: `cd <build dir> && make -j8`; test binary: `offline_spells_test <pack>`.
- Section env vars: ONLY_EKDUNGEONS, ONLY_KDUNGEONS, ONLY_KALIMDOR, ONLY_DUNGEONS, ONLY_RAZORGORE, ONLY_NAXX, ONLY_BWL, ONLY_PROF, ONLY_RAID. Sections fall through to the end.
- Full suite takes 6+ minutes. Also run `bash net/tests/run_offline.sh`.
- Tests live in `net/tests/offline_spells_test.cpp`. Every ported feature has one.
- Test-only helpers: `World::testUnkillable_` keeps the test player alive.

## Engine facts that bite

- The streaming pool drops entities beyond about 130 yd. Far-away script spawns must be summoned when the player approaches.
- `Entity::keepFar` keeps a script's walker or summon in the world at any distance.
- Open-world scripted events live in `net/offline/offline_ek_quests.cpp`; dungeon scripts in `offline_ek_dungeons*.cpp` and `offline_kalimdor_dungeons.cpp`; DB script commands in `offline_db_scripts.cpp` and `offline_creature_ai.cpp`.
- Open-world gossip falls through from `instanceGossipText/Select` to `worldGossipText/Select` when there is no instance map.
- Hooks for the open world: `ekEscortPoint` (escort waypoints), `ekAreaTriggerWorld` (areatrigger ids).

## Building and shipping

- Vita builds take about 40 minutes in GitHub Actions. If vita-elf-create reports a segment overlap, raise `W3D_ELF_PAD` in `CMakeLists.txt` (now 45056).
- Pushing to main starts a build automatically. The Lite build also makes the full VPK. Cancel the push build, then dispatch:
  `gh api -X POST repos/drugpilled/VitaWoW/actions/workflows/vita.yml/dispatches -f ref=main -f 'inputs[lite]=true'`
- Built VPKs land on the `builds` branch as `VitaWoW-bNNN.vpk` and `VitaWoWLite-bNNN.vpk`. Always send numbered VPKs.
- The Windows converter (`w3dconv.exe`) is built by the "Windows converter" workflow.

## House rules from the owner

- Commit messages: no "[lite]".
- Test builds include logging/diagnostic tools up front, with one consolidated log file per run.
- The owner is American: write in English (the old Czech dev log is in `docs/upstream/`).
- The owner tests on a real Vita and reports bugs with videos and map coordinates. Be honest about what is untested.
