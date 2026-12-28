#!/bin/bash
# #368: water is the zone's colour with the ripples added.
#   run_water_color.sh
set -e
T=$(cd "$(dirname "$0")" && pwd)
OUT=${OUT:-/tmp/w3d_water_color}; mkdir -p "$OUT"
g++ -std=c++20 -g -O1 -Wall -Wextra -fsanitize=address,undefined -I"$T/../../common" "$T/water_color_test.cpp" -o "$OUT/water_color_test"
"$OUT/water_color_test"
