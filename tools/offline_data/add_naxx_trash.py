"""Add what the Naxxramas trash scripts (net/offline/offline_naxx.cpp tickNaxxTrash) use to an existing
world pack, without rebuilding the rest of it:
    python3 add_naxx_trash.py data/offline_ek.w3do --sql mangos.sql --out data/offline_ek.w3do
- the gargoyle stoneform visual spell 29153 (add_spells.py);
- the coloured plague slimes' faction: the shipped pack's templates for 16783/16784/16785 carry faction
  template 35 (friendly to players), so a slime that changed colour into one of them would stop fighting
  once its script's UpdateEntry landed. In the vMaNGOS dump all four slime templates are hostile
  (faction 21 for 16243, 20 for the colours, both hostile_mask 1); the pack's base slime is template 14
  (also hostile), so the colours are set to 14 to match it.
Running it twice adds/changes nothing."""
import argparse
import os
import struct
import subprocess
import sys
import tempfile
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from export_offline_data import MAGIC, read_pack  # noqa: E402

SLIME_COLOURS = (16783, 16784, 16785)
SLIME_FACTION = 14


def patch_slime_factions(crea):
    """CREA records are variable-length (two strings); the faction u32 follows display/min/max level."""
    b = bytearray(crea)
    n = struct.unpack_from("<I", b, 0)[0]
    p, changed = 4, []
    for _ in range(n):
        entry = struct.unpack_from("<I", b, p)[0]
        p += 4
        for _ in range(2):
            p += 2 + struct.unpack_from("<H", b, p)[0]
        faction_at = p + 4 + 2 + 2   # display, min level, max level
        if entry in SLIME_COLOURS and struct.unpack_from("<I", b, faction_at)[0] != SLIME_FACTION:
            struct.pack_into("<I", b, faction_at, SLIME_FACTION)
            changed.append(entry)
        p = faction_at + 4 + 4 * 3 + 2 * 2 + 4 + 1 + 4 + 1 + 1 + 4 + 4 * 5 + 4 + 1
    assert p == len(b), "CREA parse"
    return bytes(b), changed


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--sql", nargs="+", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        mid = os.path.join(tmp, "mid.w3do")
        subprocess.run([sys.executable, os.path.join(HERE, "add_spells.py"), a.pack, "--sql", *a.sql,
                        "--out", mid, "--ids", "29153"], check=True)
        version, base = read_pack(mid)
    base["CREA"], changed = patch_slime_factions(base["CREA"])
    offset = 12 + 16 * len(base)
    table, payload = bytearray(), bytearray()
    for tag, raw in base.items():
        stored = zlib.compress(raw, 9)
        table += struct.pack("<4sIII", tag.encode("ascii"), offset, len(stored), 1)
        payload += stored
        offset += len(stored)
    with open(a.out, "wb") as f:
        f.write(MAGIC + struct.pack("<HHI", version, 0, len(base)) + table + payload)
    read_pack(a.out)
    print(f"{a.out}: slime factions fixed: {changed}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
