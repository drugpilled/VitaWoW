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
