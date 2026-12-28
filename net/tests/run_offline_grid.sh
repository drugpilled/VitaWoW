#!/bin/bash
# WoWVita: the offline spawn grid (net/tests/offline_grid_test.cpp).
#   run_offline_grid.sh [pack.w3do]   - with a whole-continent pack (tools/offline_data/export_world_sql.py) it also
#                                       walks Northshire -> Goldshire -> Stormwind -> Westfall; without one, the sample.
set -e
N=$(cd "$(dirname "$0")/.." && pwd)
OUT=${OUT:-/tmp/w3d_offline_grid}
mkdir -p "$OUT"
g++ -std=c++20 -O2 -Wall -I"$N" "$N/tests/offline_grid_test.cpp" "$N/offline/offline_world.cpp" "$N/offline/offline_data.cpp" \
    "$N/offline/offline_bots.cpp" "$N/offline/offline_quests.cpp" "$N/offline/offline_objects.cpp" "$N/offline/offline_spells.cpp" "$N/offline/offline_talents.cpp" "$N/offline/offline_professions.cpp" "$N/offline/offline_travel.cpp" "$N/offline/offline_creature_ai.cpp" "$N/offline/offline_reputation.cpp" "$N/offline/offline_durability.cpp" "$N/offline/offline_companions.cpp" "$N/offline/offline_spell_scripts.cpp" "$N/offline/offline_pets.cpp" "$N/offline/offline_options.cpp" "$N/offline/offline_environment.cpp" "$N/offline/offline_events.cpp" "$N/offline/offline_db_scripts.cpp" "$N/offline/offline_items.cpp" "$N/offline/offline_citizens.cpp" "$N/offline/offline_pvp.cpp" "$N/offline/offline_bank.cpp" "$N/offline/offline_instances.cpp" "$N/offline/offline_quest_events.cpp" "$N/offline/offline_aq.cpp" "$N/offline/offline_naxx.cpp" "$N/offline/offline_kalimdor.cpp" "$N/offline/offline_kalimdor_dungeons.cpp $N/offline/offline_ek_dungeons.cpp $N/offline/offline_ek_dungeons2.cpp $N/offline/offline_ek_dungeons3.cpp $N/offline/offline_ek_dungeons4.cpp $N/offline/offline_ek_dungeons5.cpp $N/offline/offline_ek_quests.cpp" "$N/transport.cpp" "$N/tables.cpp" "$N/offline/offline_nn.cpp" "$N/inflate.cpp" -lz -o "$OUT/offline_grid_test"
"$OUT/offline_grid_test" "$@"
