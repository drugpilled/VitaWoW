#!/bin/bash
# the distance test of a run of objects (range_cull.hpp): nothing in range is lost
set -e
T=$(cd "$(dirname "$0")" && pwd)
for o in "-O1 -fsanitize=address,undefined" "-O3 -ffast-math -fno-finite-math-only"; do
    g++ -std=c++17 $o -g -Wall -Wextra -I"$T/../source" "$T/range_cull_test.cpp" -o "${TMPDIR:-/tmp}/range_cull_test"
    "${TMPDIR:-/tmp}/range_cull_test"
done
