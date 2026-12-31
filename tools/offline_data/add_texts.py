"""Add broadcast texts (and their sounds) to an existing world pack straight from a vMaNGOS dump, without a rebuild.
    python3 add_texts.py data/offline_ek.w3do --sql mangos.sql --out data/offline_ek.w3do --ids 10880 10881 ...
Texts the pack already has (BTXT or BTX2) are skipped, so running it twice adds nothing."""
import argparse
import os
import struct
import sys
import zlib
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import export_world_sql as ews  # noqa: E402
from export_offline_data import MAGIC, read_pack  # noqa: E402
from merge_quests import text_rows, u32  # noqa: E402


def s(x):
    b = x.encode("utf-8")
    return struct.pack("<H", len(b)) + b


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--sql", nargs="+", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--ids", nargs="+", type=int, required=True)
    a = ap.parse_args()
    ews.WANTED = {"broadcast_text"}
    tables = ews.load_dump(a.sql)
    version, base = read_pack(a.pack)
    have = {e for e, _ in text_rows(base["BTXT"])} | {e for e, _ in text_rows(base["BTX2"])}
    sounds = {}
    for i in range(u32(base["BTSN"])):
        sounds[u32(base["BTSN"], 4 + 8 * i)] = u32(base["BTSN"], 8 + 8 * i)
    want = set(a.ids)
    add, found = [], set()
    for r in tables.get("broadcast_text", []):
        e = int(r["entry"])
        if e not in want:
            continue
        found.add(e)
        if e not in have:
            add.append(struct.pack("<I", e) + s(str(r.get("male_text") or "")) + s(str(r.get("female_text") or "")) +
                       struct.pack("<BII", int(r["chat_type"]), int(r["language_id"]), int(r["emote_id1"])))
        if int(r.get("sound_id") or 0) and e not in sounds:
            sounds[e] = int(r["sound_id"])
    if want - found:
        print("not in the dump:", sorted(want - found))
    base["BTX2"] = struct.pack("<I", u32(base["BTX2"]) + len(add)) + base["BTX2"][4:] + b"".join(add)
    base["BTSN"] = struct.pack("<I", len(sounds)) + b"".join(struct.pack("<II", e, v) for e, v in sorted(sounds.items()))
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
    print("added %d texts" % len(add))


if __name__ == "__main__":
    main()
