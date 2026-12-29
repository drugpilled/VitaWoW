#!/bin/bash
# the queue between the game and the drawing thread: with the thread checker, then with the memory checkers
set -e
T=$(cd "$(dirname "$0")" && pwd)
# the Vita's std::mutex does nothing and its std::condition_variable crashes (platform/src/lock.hpp)
if grep -rnE 'std::(recursive_|shared_|timed_)?(mutex|condition_variable|call_once|scoped_lock|unique_lock)' "$T/../../platform/src" \
    --include=*.cpp --include=*.hpp --include=*.h | grep -vE '^[^:]*:[0-9]+:[[:space:]]*//'; then
  echo "platform/src: use compat::Mutex / Guard / Condition (lock.hpp)"; exit 1
fi
O="${TMPDIR:-/tmp}/command_ring_test"
for s in thread address,undefined; do
  g++ -std=c++17 -O1 -g -Wall -Wextra -fsanitize=$s "$T/command_ring_test.cpp" -o "$O" -pthread
  "$O"
done
