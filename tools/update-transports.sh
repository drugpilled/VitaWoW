#!/bin/sh
# WoWVita: SMALL reconvert for data revision 31 (ships and the Deeprun Tram; zeppelins are left as they were: their decks on every level and their walls and
# rails become solid) - one file (commonu-transports.w3dp) that lies over the packs you already have. Nothing you have is replaced.
#   tools/update-transports.sh "<WoW Data folder>" [w3dconv path]
# Needs data at exactly revision 30 (converted at 30, or at 29 with the update-nav files installed; keep them). Anything older needs a full conversion.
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
OUT="$(dirname "$0")/wowvita-update-transports"
mkdir -p "$OUT"
echo "Making the ship and tram collision update (revision 30 data to revision 31) - log: $OUT/log_update_transports.txt"
if ! "$CONV" --data "$DATA" --vita --update-transports --from-revision 30 -o "$OUT" > "$OUT/log_update_transports.txt" 2>&1; then
    echo "Failed - see $OUT/log_update_transports.txt. Your existing packs were not touched." >&2
    exit 1
fi
if [ ! -f "$OUT/commonu-transports.w3dp" ]; then
    echo "Failed - no commonu-transports.w3dp was made. See $OUT/log_update_transports.txt. Your existing packs were not touched." >&2
    exit 1
fi
grep '^update-transports:' "$OUT/log_update_transports.txt" || true
echo
echo "Done. Copy commonu-transports.w3dp from $OUT next to common.w3dp on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are)."
echo "Nothing else changes. Delete commonu-transports.w3dp on the Vita to go back to the old ships."
