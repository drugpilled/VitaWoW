#!/bin/bash
# Phase 5 core: which local lights reach a moving object and the tint they give it (char_light.hpp)
set -e
T=$(cd "$(dirname "$0")" && pwd)
g++ -std=c++17 -O1 -g -Wall -fsanitize=address,undefined -I"$T/../source" "$T/char_light_test.cpp" -o "${TMPDIR:-/tmp}/char_light_test"
"${TMPDIR:-/tmp}/char_light_test"
