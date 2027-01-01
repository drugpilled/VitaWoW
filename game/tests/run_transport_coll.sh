#!/bin/bash
# Data revision 31: a ship's decks and walls in the moving frame, end to end without game data: converter/tests/gen_transport_data.py's
# synthetic ship (GameObjectDisplayInfo 3015) -> w3dconv --transports -> a CDSP plus an OWMO entry of its collision -> transport_coll_test
# over the streamer (stubbed libctru, ASan + UBSan): the deck, the hold and the cabin roof as floors, the rail and the cabin walls as
# walls, at two poses of the moving ship.
#   run_transport_coll.sh <converter build dir with w3dconv>
# (the synthetic data has no spell / light DBCs, so w3dconv says "some text files failed" and exits 4 after writing the packs: the
# verdict is the checker's)
set -e -o pipefail
B=${1:?converter build dir}
T=$(cd "$(dirname "$0")" && pwd)
OUT=${OUT:-/tmp/w3d_transport_coll}; rm -rf "$OUT"; mkdir -p "$OUT"
C="$OUT/conv"; mkdir -p "$C/sd"
python3 "$T/../../converter/tests/gen_wmo_data.py" "$C/Data" "$C/wmo.json" > /dev/null
python3 "$T/../../converter/tests/gen_creature_data.py" "$C/Data" "$C/crt.json"
python3 "$T/../../converter/tests/gen_transport_data.py" "$C/Data" "$C/tr.json"
"$B/w3dconv" --data "$C/Data" --map Test --tiles 32 48 33 48 --transports -o "$C/sd/t.w3dp" > "$C/conv.log" 2>&1 || true
grep "transport collision" "$C/conv.log"
python3 "$T/../../converter/tests/check_transports.py" "$C/sd/t.w3dp" "$C/sd/transports.txt" "$C/tr.json" | tail -1
SRC="$T/transport_coll_test.cpp $T/../source/objcoll.cpp $T/../source/wmo_portals.cpp $T/../source/hlod.cpp $T/../source/fx.cpp $T/../source/streamer.cpp $T/../source/creature_view.cpp $T/stub/ctru_stub.cpp"
g++ -std=gnu++20 -g -O1 -DW3D_PC_TEST -I$T/stub -I$T/../source -I$T/../../common -fsanitize=address,undefined $SRC -o "$OUT/transport_coll_test" -lpthread 2> "$OUT/build.log" || { cat "$OUT/build.log"; exit 1; }
"$OUT/transport_coll_test" "$OUT/conv/sd/t.w3dp"
