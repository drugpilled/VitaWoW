"""Add ScriptDev2 script_texts (the negative-numbered lines C++ scripts DoScriptText) to an existing world pack as broadcast texts,
straight from a vMaNGOS dump, without a rebuild. A script text has no broadcast_text row, so the pack keeps it under its positive
number (script_texts -1780131 becomes text 1780131: no real broadcast text is numbered that high) with its chat type, language and emote:
    python3 add_script_texts.py data/offline_ek.w3do --sql mangos.sql --out data/offline_ek.w3do --ids 1780131 1780132 ...
Texts the pack already has (BTXT or BTX2) are skipped, so running it twice adds nothing."""
import argparse
import os
import struct
import sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import export_world_sql as ews  # noqa: E402
import zlib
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
    ap.add_argument("--ids", nargs="+", type=int, required=True, help="positive numbers (script_texts entry -N is given as N)")
    a = ap.parse_args()
    ews.WANTED = {"script_texts"}
    tables = ews.load_dump(a.sql)
    version, base = read_pack(a.pack)
    have = {e for e, _ in text_rows(base["BTXT"])} | {e for e, _ in text_rows(base["BTX2"])}
    want = set(a.ids)
    add, found = [], set()
    for r in tables.get("script_texts", []):
        e = -int(r["entry"])
        if e not in want:
            continue
        found.add(e)
        if e not in have:
            add.append(struct.pack("<I", e) + s(str(r.get("content_default") or "")) + s("") +
                       struct.pack("<BII", int(r["type"]), int(r["language"]), int(r["emote"])))
    if want - found:
        print("not in the dump:", sorted(want - found))
    base["BTX2"] = struct.pack("<I", u32(base["BTX2"]) + len(add)) + base["BTX2"][4:] + b"".join(add)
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
    print(f"{a.out}: script texts +{len(add)}")


if __name__ == "__main__":
    main()
