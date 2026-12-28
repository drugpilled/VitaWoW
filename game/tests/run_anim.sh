#!/bin/bash
# The animation stage: the state machine of creature_view.cpp on hand-made models and the session's animation
# events (unit_state.cpp) after the recorded fight of net/tests/run_stage5.sh.
#   run_anim.sh [fight.w3dl]
set -e
P=$(cd "$(dirname "$0")/.." && pwd)
OUT=${OUT:-/tmp/w3d_anim}; mkdir -p "$OUT"
N="$P/../net"
g++ -std=gnu++20 -O1 -g -fsanitize=address,undefined -Wall -I"$P/tests/stub" -I"$P/source" -I"$P/../common" -I"$N" \
    "$P/tests/anim_test.cpp" "$P/source/creature_view.cpp" "$P/source/unit_state.cpp" \
    "$N/game.cpp" "$N/game_social.cpp" "$N/char_export.cpp" "$N/game_spells.cpp" "$N/game_items.cpp" "$N/game_life.cpp" "$N/factions.cpp" \
    "$N/game_factions.cpp" "$N/game_vendor.cpp" "$N/game_quests.cpp" "$N/game_group.cpp" "$N/game_pet.cpp" "$N/game_friends.cpp" \
    "$N/game_services.cpp" "$N/game_mail.cpp" "$N/game_auction.cpp" "$N/game_trade.cpp" "$N/game_water.cpp" "$N/tables.cpp" "$N/result_text.cpp" \
    "$N/objects.cpp" "$N/transport.cpp" "$N/movement.cpp" "$N/client.cpp" "$N/crypto.cpp" "$N/socket.cpp" "$N/inflate.cpp" -o "$OUT/anim_test"
"$OUT/anim_test" "${1:-/tmp/w3d_stage5/fight.w3dl}"
g++ -std=gnu++20 -O1 -g -fsanitize=address,undefined -Wall -I"$P/source" -I"$P/../common" \
    "$P/tests/crowd_render_test.cpp" -o "$OUT/crowd_render_test"
"$OUT/crowd_render_test"

pose_flags=(-std=gnu++20 -O3 -ffp-contract=off -Wall -I"$P/../common")
g++ "${pose_flags[@]}" -DW3D_TEST_VECTOR_POSE -c "$P/tests/vector_pose_test.cpp" -o "$OUT/vector_pose.o"
g++ "${pose_flags[@]}" "$P/tests/vector_pose_test.cpp" "$OUT/vector_pose.o" -o "$OUT/vector_pose_test"
"$OUT/vector_pose_test"

# Poses and terrain share a worker. Exercise both with the live event implementation.
platform="$P/../platform"
g++ -std=gnu++20 -O2 -pthread -ffunction-sections -fdata-sections -Wl,--gc-sections \
    -I"$platform/include" -I"$platform/tools/khr/include" -I"$P/source" -I"$P/../common" \
    "$P/tests/terrain_visibility_test.cpp" "$platform/src/ctru_common.cpp" -o "$OUT/terrain_visibility_test"
timeout 45 "$OUT/terrain_visibility_test"

for op in multiply translate; do
    gcc -O2 -ffp-contract=off -I"$platform/include" -c "$platform/src/maths/mtx_$op.c" -o "$OUT/mtx_$op.o"
done
g++ -std=gnu++20 -O2 -ffp-contract=off -DW3D_TEST_VECTOR_POSE -I"$platform/include" -I"$P/source" -I"$P/../common" \
    "$P/tests/skin_stream_test.cpp" "$OUT/mtx_multiply.o" "$OUT/mtx_translate.o" \
    -o "$OUT/skin_stream_test"
"$OUT/skin_stream_test"
bash "$P/tests/run_display_retry.sh"
bash "$P/tests/run_world_work.sh"
