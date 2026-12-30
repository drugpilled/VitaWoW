#!/bin/bash
# the queue between the game and the drawing thread: with the thread checker, then with the memory checkers
set -e
T=$(cd "$(dirname "$0")" && pwd)
O="${TMPDIR:-/tmp}/command_ring_test"
for s in thread address,undefined; do
  g++ -std=c++17 -O1 -g -Wall -Wextra -fsanitize=$s "$T/command_ring_test.cpp" -o "$O" -pthread
  "$O"
done
