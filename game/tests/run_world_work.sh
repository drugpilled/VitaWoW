#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../.."
D=$(mktemp -d)
trap 'rm -rf "$D"' EXIT
flags=(-std=gnu++20 -O2 -ffp-contract=off -ffunction-sections -fdata-sections -Wl,--gc-sections -Iplatform/include -Icommon -Igame/source)
for variant in scalar vector; do
    opt=()
    if [[ $variant == vector ]]; then opt+=(-DW3D_TEST_MIX); fi
    g++ "${flags[@]}" "${opt[@]}" game/tests/mix_compare.cpp -o "$D/mixer"
    "$D/mixer" > "$D/$variant"
done
cmp "$D/scalar" "$D/vector"
echo "4096 audio blocks matched including queue state"
g++ "${flags[@]}" game/tests/heap_watch_test.cpp -o "$D/heap"
"$D/heap"
g++ "${flags[@]}" game/tests/world_work_test.cpp game/source/{spellfx,hud,ui_assets}.cpp -o "$D/world"
"$D/world"
g++ "${flags[@]}" game/tests/fx_test.cpp game/source/fx.cpp -o "$D/fx"
"$D/fx"
g++ "${flags[@]}" game/tests/char_light_test.cpp -o "$D/light"
"$D/light"
g++ "${flags[@]}" game/tests/fx_order_test.cpp -o "$D/order"
"$D/order"
