#!/bin/sh
# WoWVita: SMALL reconvert for data revision 28 (the water's own colours over the day and its opacity) - one small file
# (commonu-water.w3dp) that lies over the packs you already have. Nothing you have is replaced.
#   tools/update-water.sh "<WoW Data folder>" [w3dconv path]
# Needs data at exactly revision 27 (converted at 27, or at 26 with the update-water files installed; keep those). Anything older needs a full conversion.
# Then copy the file next to common.w3dp on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are). Delete it there to go back.
set -eu
DATA=${1:-}
CONV=${2:-}
if [ -z "$DATA" ]; then
    printf 'Path to your WoW 1.12.1 Data folder: '
    read -r DATA
fi
if [ ! -f "$DATA/terrain.MPQ" ] && [ -f "$DATA/Data/terrain.MPQ" ]; then DATA="$DATA/Data"; fi
if [ ! -f "$DATA/terrain.MPQ" ]; then
    echo "Not found: $DATA/terrain.MPQ - choose the Data folder of a full WoW 1.12.1 client." >&2
    exit 1
fi
if [ -z "$CONV" ]; then
    if [ -x ./w3dconv ]; then CONV=./w3dconv;
    elif command -v w3dconv >/dev/null 2>&1; then CONV=w3dconv;
    else echo "w3dconv not found - build the converter or pass its path as the second argument." >&2; exit 1; fi
fi
OUT="$(dirname "$0")/wowvita-update-water"
mkdir -p "$OUT"
echo "Making the water update (revision 27 data to revision 28) - log: $OUT/log_update_water.txt"
if ! "$CONV" --data "$DATA" --vita --update-water --from-revision 27 -o "$OUT" > "$OUT/log_update_water.txt" 2>&1; then
    echo "Failed - see $OUT/log_update_water.txt. Your existing packs were not touched." >&2
    exit 1
fi
if [ ! -f "$OUT/commonu-water.w3dp" ]; then
    echo "Failed - no commonu-water.w3dp was made. See $OUT/log_update_water.txt. Your existing packs were not touched." >&2
    exit 1
fi
grep '^update-water:' "$OUT/log_update_water.txt" || true
echo
echo "Done. Copy commonu-water.w3dp from $OUT next to common.w3dp on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are)."
echo "Nothing else changes. Delete commonu-water.w3dp on the Vita to go back to the old water."
