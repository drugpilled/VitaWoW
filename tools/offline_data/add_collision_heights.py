"""Add the display collision heights (COLH section) to an existing world pack, without rebuilding the
rest of it: for every CreatureDisplayInfo row whose model has a usable collision height, the two
numbers Unit::UpdateModelData / GetCollisionHeight need (the breath threshold, PARITY_REMAINING
item 11) - collisionHeight / modelScale and the display's native scale (modelScale x the display's
scale). Displays with no usable height are left out; the engine keeps the 2.0 yd default for them,
as upstream does. The numbers are client data, so they come from 1.12.1 DBC extracts as CSV
(CreatureModelData.dbc / CreatureDisplayInfo.dbc with their usual column names), not from the
world dump:
    python3 add_collision_heights.py data/offline_ek.w3do --model-data CreatureModelData.csv \
        --display-info CreatureDisplayInfo.csv --out data/offline_ek.w3do
Running it twice writes the same section. A pack rebuilt from the dump has no COLH (the dump has
no collision heights); run this again after a rebuild."""
import argparse
import csv
import os
import struct
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_world_sql  # noqa: F401  (extends export_offline_data.TAGS with every pack section)
from export_offline_data import Bin, read_pack, write_pack


def build_colh(model_csv, display_csv):
    models = {}
    with open(model_csv, newline="") as f:
        for r in csv.DictReader(f):
            models[int(r["ID"])] = (float(r["ModelScale"]), float(r["CollisionHeight"]))
    rows = []
    with open(display_csv, newline="") as f:
        for r in csv.DictReader(f):
            model = models.get(int(r["ModelID"]))
            if not model:
                continue
            model_scale, collision_height = model
            display_scale = float(r["CreatureModelScale"])
            # UpdateModelData: only a positive collision height and model scale are used
            if collision_height <= 0 or model_scale <= 0 or display_scale <= 0:
                continue
            rows.append((int(r["ID"]), collision_height / model_scale, model_scale * display_scale))
    rows.sort()
    b = Bin()
    b.u32(len(rows))
    for display, ratio, native_scale in rows:
        b.u32(display)
        b.f32(ratio)
        b.f32(native_scale)
    return bytes(b.b), len(rows)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--model-data", required=True)
    ap.add_argument("--display-info", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    raw = open(a.pack, "rb").read()
    compressed = any(struct.unpack_from("<4sIII", raw, 12 + 16 * i)[3] == 1
                     for i in range(struct.unpack_from("<I", raw, 8)[0]))
    _, sec = read_pack(a.pack)
    sec["COLH"], rows = build_colh(a.model_data, a.display_info)
    write_pack(a.out, sec, compress=compressed)
    _, back = read_pack(a.out)
    assert back["COLH"] == sec["COLH"]
    missing = [k for k in sec if k not in back]
    if missing:
        print("sections lost (not in TAGS):", missing)
        return 1
    print(f"{a.out}: {rows} displays with a collision height")
    return 0


if __name__ == "__main__":
    sys.exit(main())
