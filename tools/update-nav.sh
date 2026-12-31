#!/bin/sh
# WoWVita: SMALL reconvert for data revision 30 (the walking map offline creatures path on) - one map<ID>u-nav.w3dp per map,
# made from your converted packs and laid over them. No game client needed; nothing you have is replaced.
#   tools/update-nav.sh "<your converted classic folder>" [w3dconv path]
# Needs data at revision 29. Then copy every map*u-nav.w3dp next to common.w3dp on the Vita. Delete them there to go back.
set -eu
PACKS=${1:-}
CONV=${2:-}
if [ -z "$PACKS" ]; then
    printf 'Folder with your converted data (common.w3dp and map0.w3dp): '
    read -r PACKS
fi
if [ ! -f "$PACKS/common.w3dp" ] && [ -f "$PACKS/classic/common.w3dp" ]; then PACKS="$PACKS/classic"; fi
if [ ! -f "$PACKS/common.w3dp" ]; then
    echo "Not found: $PACKS/common.w3dp - choose the folder of your converted classic data." >&2
    exit 1
fi
if [ -z "$CONV" ]; then
    if [ -x ./w3dconv ]; then CONV=./w3dconv;
    elif command -v w3dconv >/dev/null 2>&1; then CONV=w3dconv;
    else echo "w3dconv not found - build the converter or pass its path as the second argument." >&2; exit 1; fi
fi
OUT="$(dirname "$0")/wowvita-update-nav"
mkdir -p "$OUT"
echo "Making the walking maps (revision 29 data to revision 30) - log: $OUT/log_update_nav.txt"
if ! "$CONV" --update-nav --packs "$PACKS" --from-revision 29 -o "$OUT" > "$OUT/log_update_nav.txt" 2>&1; then
    echo "Failed - see $OUT/log_update_nav.txt. Your existing packs were not touched." >&2
    exit 1
fi
grep '^update-nav:' "$OUT/log_update_nav.txt" || true
echo
echo "Done. Copy every map*u-nav.w3dp from $OUT next to common.w3dp on the Vita: ux0:data/wowvita/classic/ (or the wowvita root if that is where your packs are)."
echo "Nothing else changes. Delete the map*u-nav.w3dp files on the Vita to go back."
