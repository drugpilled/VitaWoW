#!/bin/bash
# the frame replay of `.dbg profiler floor` (gxm_replay.cpp) against a pretend graphics chip
set -e
T=$(cd "$(dirname "$0")" && pwd)
g++ -std=c++20 -O1 -g -Wall -Wextra -fsanitize=address,undefined -DW3D_GXM_TEST -I"$T/../../platform/src" "$T/gxm_replay_test.cpp" "$T/../../platform/src/gxm_replay.cpp" -o "${TMPDIR:-/tmp}/gxm_replay_test"
"${TMPDIR:-/tmp}/gxm_replay_test"
