#!/bin/bash
# the box test after the sphere test of a doodad (box_cull.hpp): a box with a point in view is never culled
set -e
T=$(cd "$(dirname "$0")" && pwd)
g++ -std=c++17 -O1 -g -Wall -Wextra -fsanitize=address,undefined -I"$T/../source" -I"$T/../../common" "$T/box_cull_test.cpp" "$T/../source/wmo_portals.cpp" -o "${TMPDIR:-/tmp}/box_cull_test"
"${TMPDIR:-/tmp}/box_cull_test"
