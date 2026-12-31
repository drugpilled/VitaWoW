"""Add Call of Water (quest 2986) to an existing world pack, without rebuilding the rest of it.

2986 is the Tauren shaman trainer Narm Skychaser's breadcrumb to Islen Waterseer's Call of Water
(1530). vMaNGOS has no creature_involvedrelation row for it, so nothing could complete it and the
exporter left it out of the pack entirely; its siblings 1528 / 1529 / 2985 all end at Islen (5901).
export_world_sql.py now supplies the missing relations (QUEST_GIVER_FIXES / QUEST_ENDER_FIXES) on a
rebuild; this puts the same quest into the shipped pack (QST3, plus its QRXP row if absent):
    python3 add_call_of_water.py data/offline_ek.w3do --sql mangos.sql --out data/offline_ek.w3do
Running it twice adds nothing."""
import argparse
import os
import struct
import sys
import zlib
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import export_world_sql as ews  # noqa: E402
from export_offline_data import MAGIC, Bin, read_pack  # noqa: E402
from merge_quests import quest_records, u32  # noqa: E402

QUEST = 2986


def quest_record(q, givers, enders):
    """One QST3 record, laid out as export_world_sql.py writes them (no objectives: a talk-to quest)."""
    b = Bin()
    special = int(ews.num(ews.g(q, "SpecialFlags")))
    b.u32(QUEST)
    b.u16(max(1, int(ews.num(ews.g(q, "QuestLevel")))))
    b.u16(int(ews.num(ews.g(q, "MinLevel"))))
    b.u32(int(ews.num(ews.g(q, "RequiredRaces"))))
    b.u32(int(ews.num(ews.g(q, "RequiredClasses"))))
    b.u8((1 if special & 1 else 0) | (2 if special & 2 else 0))
    reward = str(ews.g(q, "OfferRewardText", default="")) or ews.QUEST_REWARD_TEXT_FIXES.get(QUEST, "")
    for text in (str(ews.g(q, "Title", default="")), str(ews.g(q, "Details", default="")),
                 str(ews.g(q, "Objectives", default="")), str(ews.g(q, "RequestItemsText", default="")),
                 reward, str(ews.g(q, "EndText", default=""))):
        ews.long_s(b, text)
    prev = int(ews.num(ews.g(q, "PrevQuestId")))
    b.u8(1 if prev else 0)
    if prev:
        b.i32(prev)
    b.u32(int(ews.num(ews.g(q, "NextQuestInChain"))))
    for entries in (givers, enders):
        b.u8(len(entries))
        for e in entries:
            b.u32(e)
    for _ in range(4):   # kill / item objectives: none
        b.u32(0); b.u16(0); b.u32(0); b.u16(0); b.s("")
    b.u32(0); b.u16(0)   # source item: none
    for _ in range(6 + 4):   # choice / reward items: none
        b.u32(0); b.u16(0)
    b.i32(int(ews.num(ews.g(q, "RewOrReqMoney"))))
    b.u32(int(ews.num(ews.g(q, "RewMoneyMaxLevel"))))
    b.u8(0); b.u8(0)   # object givers / enders: none
    return bytes(b.b)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--sql", nargs="+", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    version, base = read_pack(a.pack)
    have = {qid for qid, _ in quest_records(base["QST3"])}
    added = 0
    if QUEST not in have:
        ews.WANTED = {"quest_template", "creature_questrelation", "creature_involvedrelation"}
        tables = ews.load_dump(a.sql)
        rows = ews.newest_patch(tables.get("quest_template", []), ("entry",))
        if QUEST not in rows:
            sys.exit(f"quest {QUEST} not in the dump")
        q = rows[QUEST]
        for k in ("ReqItemId1", "ReqItemId2", "ReqItemId3", "ReqItemId4", "ReqCreatureOrGOId1", "ReqCreatureOrGOId2",
                  "ReqCreatureOrGOId3", "ReqCreatureOrGOId4", "SrcItemId", "RewSpell", "RewSpellCast",
                  "StartScript", "CompleteScript"):
            if int(ews.num(ews.g(q, k))):
                sys.exit(f"quest {QUEST} has {k}: this script only carries the plain talk-to quest")
        def relations(table, fixes):
            found = {int(ews.num(ews.g(r, "id"))) for r in tables.get(table, [])
                     if int(ews.num(ews.g(r, "quest"))) == QUEST}
            return sorted(found | set(fixes[QUEST]))
        givers = relations("creature_questrelation", ews.QUEST_GIVER_FIXES)
        enders = relations("creature_involvedrelation", ews.QUEST_ENDER_FIXES)
        base["QST3"] = struct.pack("<I", u32(base["QST3"]) + 1) + base["QST3"][4:] + quest_record(q, givers, enders)
        added = 1
        # its experience (QRXP), if the pack has none for it yet
        xp_rows = [struct.unpack_from("<II", base["QRXP"], 4 + 8 * i) for i in range(u32(base["QRXP"]))]
        if QUEST not in {r[0] for r in xp_rows}:
            xp_rows.append((QUEST, int(ews.num(ews.g(q, "RewXP")))))
            base["QRXP"] = struct.pack("<I", len(xp_rows)) + b"".join(struct.pack("<II", *r) for r in xp_rows)
    # (written like merge_quests.py: every section kept, whatever the exporter's TAGS list knows)
    offset = 12 + 16 * len(base)
    table, payload = bytearray(), bytearray()
    for tag, raw in base.items():
        stored = zlib.compress(raw, 9)
        table += struct.pack("<4sIII", tag.encode("ascii"), offset, len(stored), 1)
        payload += stored
        offset += len(stored)
    with open(a.out, "wb") as f:
        f.write(MAGIC + struct.pack("<HHI", version, 0, len(base)) + table + payload)
    _, check = read_pack(a.out)
    assert check == base
    assert QUEST in {qid for qid, _ in quest_records(check["QST3"])}
    print(f"{a.out}: quest {QUEST} +{added}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
