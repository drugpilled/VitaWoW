#!/bin/sh
# WoWVita: SMALL reconvert for data revision 27 (every zone gets its own plants again) - only the grass of every map, as
# small files (map*u-plants.w3dp and commonu-plants.w3dp) that lie over the packs you already have. Nothing you have is replaced.
#   tools/update-plants.sh "<WoW Data folder>" [w3dconv path]
# Needs data at exactly revision 26 (converted at 26, or at 25 with the update-grass files installed). Anything older needs a full conversion.
# Then copy ALL the files next to common.w3dp on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are). Delete them there to go back.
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
OUT="$(dirname "$0")/wowvita-update-plants"
mkdir -p "$OUT"
echo "Making the plants update (revision 26 data to revision 27) - log: $OUT/log_update_plants.txt"
if ! "$CONV" --data "$DATA" --vita --update-plants --from-revision 26 -o "$OUT" > "$OUT/log_update_plants.txt" 2>&1; then
    echo "Failed - see $OUT/log_update_plants.txt. Your existing packs were not touched." >&2
    exit 1
fi
if [ ! -f "$OUT/commonu-plants.w3dp" ]; then
    echo "Failed - no commonu-plants.w3dp was made. See $OUT/log_update_plants.txt. Your existing packs were not touched." >&2
    exit 1
fi
grep '^update-plants:' "$OUT/log_update_plants.txt" || true
echo
echo "Done. Copy ALL the .w3dp files in $OUT next to common.w3dp on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are)."
echo "Nothing else changes. Delete the map*u-plants.w3dp files and commonu-plants.w3dp on the Vita to go back to the old grass."
