"""Minimal text-export DBCs for synthetic clients (G04): every text export gates --all/--ui/
--texts-only now, so a fixture that converts a whole set needs one row of each table those
exports read, as a full client has. Only tables that are not already there are written, so a
richer fixture (gen_water_data's Light.dbc, gen_creature_data's AreaTable.dbc) keeps its own.
  gen_min_text_dbcs.py <Data dir>"""
import os
import struct
import sys

out = sys.argv[1]


def dbc(fields, rows, strings=b"\0"):
    recs = b"".join(
        struct.pack("<" + "".join("f" if isinstance(v, float) else "i" if v < 0 else "I" for v in r), *r)
        for r in rows
    )
    return b"WDBC" + struct.pack("<IIII", len(rows), fields, fields * 4, len(strings)) + recs + strings


os.makedirs(os.path.join(out, "DBFilesClient"), exist_ok=True)


def w(name, fields, rows, strings=b"\0"):
    path = os.path.join(out, "DBFilesClient", name)
    if not os.path.exists(path):
        open(path, "wb").write(dbc(fields, rows, strings))


# Spell.dbc: 173 fields, name column 120 (spell 78 calibrates it), rank 129, description 138.
strings = b"\0Heroic Strike\0Rank 1\0A strong attack.\0"
row = [0] * 173
row[0] = 78
row[120] = 1
row[129] = 15
row[138] = 22
w("Spell.dbc", 173, [row], strings)
w("SkillLineAbility.dbc", 12, [[1, 26, 78] + [0] * 9])
strings = b"\0Swords\0"
row = [0] * 22
row[0] = 43
row[1] = 6
row[3] = 1
w("SkillLine.dbc", 22, [row], strings)
w("FactionTemplate.dbc", 14, [[1] + [0] * 13])
w("Faction.dbc", 37, [[1] + [0] * 36])
strings = b"\0Fishing Lure +25\0"
row = [0] * 24
row[0] = 263
row[13] = 1
w("SpellItemEnchantment.dbc", 24, [row], strings)
# ItemRandomProperties: the suffix column is calibrated by "of ..." names (20 rows).
strings = b"\0"
rows = []
for i in range(20):
    name = f"of Testing {i}".encode()
    row = [0] * 14
    row[0] = 1000 + i
    row[5] = len(strings)
    strings += name + b"\0"
    rows.append(row)
w("ItemRandomProperties.dbc", 14, rows, strings)
w("SpellCastTimes.dbc", 4, [[1, 0, 0, 0]])
w("SpellDuration.dbc", 4, [[21, 120000, 0, 120000]])
w("SpellRange.dbc", 3, [[1, 0.0, 0.0]])
w("SpellRadius.dbc", 4, [[13, 10.0, 0.0, 10.0]])
w("TalentTab.dbc", 16, [[1] + [0] * 11 + [1, 0, 0, 0]])
w("Talent.dbc", 15, [[1, 1, 0, 0, 78] + [0] * 10])
w("TaxiNodes.dbc", 14, [[1, 0, 0.0, 0.0, 0.0] + [0] * 9])
w("TaxiPath.dbc", 4, [[1, 1, 1, 100]])
w("TaxiPathNode.dbc", 9, [[1, 1, 0, 0, 0.0, 0.0, 0.0, 0, 0]])
w("Lock.dbc", 25, [[1] + [0] * 24])
w("AreaTrigger.dbc", 10, [[1, 0, 0.0, 0.0, 0.0, 5.0, 0.0, 0.0, 0.0, 0.0]])
w("Emotes.dbc", 3, [[1, 0, 10]])
w("WorldSafeLocs.dbc", 5, [[1, 0, 0.0, 0.0, 0.0]])
w("Light.dbc", 12, [[1, 0, 0.0, 0.0, 0.0, 0.0, 0.0, 1, 0, 0, 0, 0]])
w("LightIntBand.dbc", 34, [[1] + [0] * 33])
w("AreaTable.dbc", 28, [[100] + [0] * 27])
w("CreatureDisplayInfo.dbc", 16, [])
w("CreatureModelData.dbc", 8, [])
w("SpellVisual.dbc", 9, [])
w("SpellVisualKit.dbc", 8, [])
w("SpellVisualEffectName.dbc", 3, [])
