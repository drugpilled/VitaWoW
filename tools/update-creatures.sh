#!/bin/sh
# WoWVita: SMALL reconvert for data revision 24 (creature animation variations) - only the creature models whose
# baked animation actually changed, as one small file (commonu-creatures.w3dp, its own slot) that lies over the packs you already have.
# No maps, no textures, no interface: minutes instead of the whole conversion, and nothing you have is replaced.
#   tools/update-creatures.sh "<WoW Data folder>" [w3dconv path]
# Needs data converted at exactly revision 23; it credits revision 24 only. Any other base still needs a full conversion.
# Then copy commonu-creatures.w3dp next to common.w3dp on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are). Delete it there to go back.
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
OUT="$(dirname "$0")/wowvita-update-creatures"
mkdir -p "$OUT"
echo "Making the creature update (revision 23 data to revision 24) - log: $OUT/log_update_creatures.txt"
if ! "$CONV" --data "$DATA" --vita --update-creatures --from-revision 23 -o "$OUT" > "$OUT/log_update_creatures.txt" 2>&1; then
    echo "Failed - see $OUT/log_update_creatures.txt. Your existing packs were not touched." >&2
    exit 1
fi
if [ ! -f "$OUT/commonu-creatures.w3dp" ]; then
    echo "Failed - no commonu-creatures.w3dp was made. See $OUT/log_update_creatures.txt. Your existing packs were not touched." >&2
    exit 1
fi
grep '^update-creatures:' "$OUT/log_update_creatures.txt" || true
echo
echo "Done. Copy $OUT/commonu-creatures.w3dp next to common.w3dp on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are)."
echo "Nothing else changes. Delete commonu-creatures.w3dp on the Vita to go back to the old creature models."
