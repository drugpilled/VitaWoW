#!/bin/bash
set -e
T=$(cd "$(dirname "$0")" && pwd)
OUT=${OUT:-/tmp/w3d_collision_streamer}
mkdir -p "$OUT"
g++ -std=gnu++20 -O1 -g -DW3D_PC_TEST -fsanitize=address,undefined \
    -I"$T/stub" -I"$T/../source" -I"$T/../../common" \
    "$T/collision_streamer_test.cpp" "$T/../source/streamer.cpp" "$T/../source/hlod.cpp" \
    "$T/../source/objcoll.cpp" "$T/../source/fx.cpp" "$T/../source/wmo_portals.cpp" "$T/stub/ctru_stub.cpp" -lpthread -o "$OUT/collision_streamer"
# The original PC stub intentionally allocates lock/event implementations for
# process lifetime; the fixture explicitly verifies linear and texture frees.
ASAN_OPTIONS=detect_leaks=0 "$OUT/collision_streamer" "$OUT"
# Exercise the 3x3 visual-ring shrink and linear collision fallback too.
W3D_HEAP_FREE_MB=2 ASAN_OPTIONS=detect_leaks=0 "$OUT/collision_streamer" "$OUT"

# Replay the actual geometry-only fixture captured by the client debug path.
g++ -std=c++20 -Wall -Wextra -Werror -O2 "$T/../../tools/perflog/replay_collision.cpp" -o "$OUT/replay_collision"
"$OUT/replay_collision" "$OUT/collision-fixture.w3dp.probe" 3 3 10 4 3 > "$OUT/replay.txt"
grep -q 'wall=0 endpoint 4.0000 3.0000' "$OUT/replay.txt"
grep -q 'exact static floor corridor=covered' "$OUT/replay.txt"
rm -f "$OUT/collision-fixture.w3dp.probe"
