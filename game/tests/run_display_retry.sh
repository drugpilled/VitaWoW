#!/bin/bash
# A model that failed to load on arrival is loaded again while its unit stays in view (real streamer, stubbed libctru).
set -e
T=$(cd "$(dirname "$0")" && pwd)
OUT=${OUT:-/tmp/w3d_display_retry}
mkdir -p "$OUT"
g++ -std=gnu++20 -O1 -g -DW3D_PC_TEST -fsanitize=address,undefined \
    -I"$T/stub" -I"$T/../source" -I"$T/../../common" \
    "$T/display_retry_test.cpp" "$T"/../source/{streamer,creature_view,hlod,objcoll,fx,wmo_portals}.cpp \
    "$T/stub/ctru_stub.cpp" -lpthread -o "$OUT/display_retry"
ASAN_OPTIONS=detect_leaks=0 "$OUT/display_retry" "$OUT"
