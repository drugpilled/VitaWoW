"""Add the holidays (game_event) to the shipped world pack, leaving the rest of it as it is.

The shipped pack was built over time (patched sections, merged maps), so a full re-export is not byte-for-byte the same
world. This takes two exports of the same dump - one by an exporter that drops the holidays (the "base", e.g. the
exporter before GEVT) and one that keeps them (the "candidate", today's export_world_sql.py) - and adds to the shipped
pack only what the candidate has more: the holidays' creatures and objects (templates and spawns), their quests, loot,
vendors, gossip, AI, scripts' texts, spells, and the GEVT section (the calendar and what each event gates).

    python3 merge_holidays.py data/offline_ek.w3do base.w3do candidate.w3do out.w3do

A shipped pack that has GEVT already takes any later delta the same way (base and candidate then by exporters that
differ only in that change, with the same calendar): the pack's own GEVT stays.

* Records with a key (a creature entry, a quest, a loot id, a spawn's database guid ...) are added when the shipped pack
  lacks the key. A record whose key the base has too is not touched (the shipped pack's own version stays).
* Spawns (SPWN / GOBJ) are appended after the shipped ones, with the sections that run parallel to them (SPWX, MAP2,
  SHOK's object guids, SPWH's indices), so no existing index moves.
Every section the two exports differ in must be one this script knows, or it stops."""
import argparse
import os
import struct
import sys
import zlib
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from export_offline_data import MAGIC, read_pack  # noqa: E402
from merge_quests import quest_records, text_rows, cai_records  # noqa: E402


def u8(b, p):
    return b[p]


def u16(b, p):
    return struct.unpack_from("<H", b, p)[0]


def u32(b, p=0):
    return struct.unpack_from("<I", b, p)[0]


def s_end(b, p):
    """The end of a pack string (u16 length, bytes) at p."""
    return p + 2 + u16(b, p)


# ---------------------------------------------------------------- record splitting
class Table:
    """One counted list of records inside a section: rows (raw bytes) and where the list ends."""

    def __init__(self, raw, start, end_of):
        self.rows = []
        n = u32(raw, start)
        p = start + 4
        for _ in range(n):
            q = end_of(raw, p)
            self.rows.append(bytes(raw[p:q]))
            p = q
        self.end = p

    def pack(self):
        return struct.pack("<I", len(self.rows)) + b"".join(self.rows)


def fixed(w):
    return lambda b, p: p + w


def crea_end(b, p):
    p = s_end(b, s_end(b, p + 4)) + 67
    return p + 1 + 4 * b[p]


def gobj_tpl_end(b, p):
    return s_end(b, p + 24) + 96 + 9


def var_end(head, count_at, count_size, item):
    """A record: `head` bytes with a count at `count_at` (u8 / u16), then count x `item` bytes."""
    def end(b, p):
        n = b[p + count_at] if count_size == 1 else u16(b, p + count_at)
        return p + head + n * item
    return end


def cai_end(b, p):
    return p + 45 + 4 * b[p + 44]


def text_end(b, p):
    return s_end(b, s_end(b, p + 4)) + 9


def option_end(b, p):
    p = s_end(b, p + 9) + 4 + 4 + 4 + 4 + 1 + 4
    return s_end(b, p) + 4


def cadd_end(b, p):
    return p + 15 + 4 * b[p + 14]


# Sections made of tables, in order: (record end, key of a row, kind) - kind "key": add rows of new keys; "spawn": runs
# parallel to the creature spawns; "gospawn": parallel to the object spawns; "index": creature spawn indices.
K32 = lambda r: u32(r, 0)  # noqa: E731
WHOLE = lambda r: r  # noqa: E731
LAYOUT = {
    "CREA": [(crea_end, K32, "key")],
    "CRLV": [(fixed(14), K32, "key")],
    "PETX": [(fixed(33), K32, "key")],
    "CSPR": [(fixed(8), K32, "key")],
    "SPWN": [(fixed(25), None, "spawn")],
    "SPWX": [(fixed(9), None, "spawn")],
    "SPWH": [(fixed(4), None, "index")],
    "LOOT": [(var_end(14, 12, 2, 10), K32, "key")],
    "LGRP": [(var_end(7, 5, 2, 1), lambda r: (r[0], u32(r, 1)), "key")],
    "VEND": [(var_end(6, 4, 2, 6), K32, "key")],
    "VND2": [(var_end(6, 4, 2, 17), K32, "key")],   # (whole vendor lists: limited stock, restock time, flags, condition)
    "HOST": [(fixed(8), WHOLE, "key")],
    "QRSP": [(fixed(12), K32, "key")],
    "QREP": [(fixed(68), K32, "key")],
    "QSKL": [(fixed(8), K32, "key")],
    "SHOK": [(fixed(28), K32, "key"), (fixed(4), None, "gospawn")],
    "GOBJ": [(gobj_tpl_end, K32, "key"), (fixed(45), None, "gospawn"), (fixed(6), K32, "key"),
             (var_end(6, 4, 2, 10), K32, "key"), (fixed(14), lambda r: (u32(r, 0), u32(r, 4)), "key")],
    "MAP2": [(fixed(2), None, "spawn"), (fixed(2), None, "gospawn")],
    "CAI1": [(cai_end, K32, "key")],
    "CSPL": [(var_end(5, 4, 1, 34), K32, "key")],
    "EVAI": [(fixed(47), K32, "key")],
    "EVSC": [(fixed(76), lambda r: (r[0], u32(r, 1)), "group")],
    "BTXT": [(text_end, K32, "text")],
    "BTX2": [(text_end, K32, "text")],
    "WAYP": [(var_end(7, 5, 2, 20), lambda r: (r[0], u32(r, 1)), "key")],
    "WPS2": [(var_end(7, 5, 2, 24), lambda r: (r[0], u32(r, 1)), "key")],
    "CGRP": [(fixed(20), lambda r: u32(r, 4), "key")],
    "CLNK": [(fixed(12), K32, "key")],
    "CADD": [(cadd_end, K32, "key")],
    "GOSP": [(fixed(8), K32, "key"), (fixed(16), WHOLE, "key"), (option_end, lambda r: (u32(r, 0), u32(r, 4)), "key"),
             (fixed(68), K32, "key")],
    "OKRP": [(fixed(25), K32, "key")],
    "CEQP": [(var_end(5, 4, 1, 38), K32, "key"), (fixed(8), K32, "key"), (fixed(8), K32, "key")],
    "CMUL": [(fixed(25), K32, "key")],
    "QLOT": [(fixed(14), lambda r: (u32(r, 0), u32(r, 4)), "key")],
    "QMAL": [(fixed(16), K32, "key"), (var_end(5, 4, 1, 9), K32, "key")],
    "SKIN": [(fixed(12), K32, "key"), (var_end(5, 4, 1, 8), K32, "key")],
    "SSTG": [(fixed(13), WHOLE, "key")],
    "CSTF": [(fixed(12), K32, "key")],
    "CHSP": [(var_end(5, 4, 1, 4), K32, "key")],
    "FGEN": [(fixed(4), K32, "key")],
    "TRNR": [(var_end(13, 11, 2, 13), K32, "key")],
}


def split(tag, raw):
    tables, p = [], 0
    if tag == "SPL2":   # u32 n, three layout counts, then the spells
        nu, ne, nf = u32(raw, 4), u32(raw, 8), u32(raw, 12)
        fixed_len = 4 + 4 * nu + 8 + 4 + 32 + 32 + 12 * ne + 12 * nf

        def spell_end(b, q):
            return s_end(b, s_end(b, q + fixed_len))
        t = Table(raw[:4] + raw[16:], 0, spell_end)
        assert t.end == len(raw) - 12, "SPL2 layout"
        return [t], raw[4:16]
    for end_of, _, _ in LAYOUT[tag]:
        t = Table(raw, p, end_of)
        tables.append(t)
        p = t.end
    assert p == len(raw), f"{tag}: layout changed (parsed {p} of {len(raw)} bytes) - update merge_holidays.py"
    return tables, None


def join(tag, tables, extra):
    if tag == "SPL2":
        body = tables[0].pack()
        return body[:4] + extra + body[4:]
    return b"".join(t.pack() for t in tables)


# ---------------------------------------------------------------- the merge
def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("shipped")
    ap.add_argument("base")
    ap.add_argument("candidate")
    ap.add_argument("out")
    ap.add_argument("--ignore", nargs="*", default=[], help="sections the two exports differ in that stay as the shipped pack has them "
                    "(LTXT: the translations of the new texts; English is the fallback)")
    a = ap.parse_args()
    version, ship = read_pack(a.shipped)
    _, base = read_pack(a.base)
    _, cand = read_pack(a.candidate)
    # a pack that has the holidays already takes a later delta of the same kind (two exports by exporters that differ in
    # something else - e.g. SPELL_AURA_TRANSFORM's creature templates): its own GEVT stays
    keep_gevt = "GEVT" in ship
    if keep_gevt and base.get("GEVT") != cand.get("GEVT"):
        sys.exit("the shipped pack has GEVT already, and the two exports' calendars differ")
    if not keep_gevt and "GEVT" not in cand:
        sys.exit("the candidate has no GEVT: export it with today's export_world_sql.py")
    # a section new in the candidate that neither the base nor the shipped pack has (CADI ...) comes over whole
    new_sections = sorted(t for t in cand if t not in base and t not in ship and t != "GEVT")
    differ = sorted(t for t in set(base) | set(cand) if base.get(t) != cand.get(t) and t != "GEVT" and t not in new_sections and t not in a.ignore)
    unknown = [t for t in differ if t not in LAYOUT and t not in ("SPL2", "QST3")]
    if unknown:
        sys.exit(f"sections the exports differ in that this script does not know: {unknown}")
    report = []

    # ---- spawns: the candidate's creature / object spawns whose database guid the base lacks
    bx, cx, sx = (split("SPWX", p["SPWX"])[0][0].rows for p in (base, cand, ship))
    base_guids = {u32(r) for r in bx}
    ship_guids = {u32(r) for r in sx}
    new_c = [i for i, r in enumerate(cx) if u32(r) not in base_guids and u32(r) not in ship_guids]
    assert len({u32(cx[i]) for i in new_c}) == len(new_c), "creature spawn guids repeat"
    bgo, cgo, sgo = (split("SHOK", p["SHOK"])[0][1].rows for p in (base, cand, ship))
    base_go = {u32(r) for r in bgo}
    ship_go = {u32(r) for r in sgo}
    new_g = [i for i, r in enumerate(cgo) if u32(r) and u32(r) not in base_go and u32(r) not in ship_go]
    hidden_c = {u32(r) for r in split("SPWH", cand["SPWH"])[0][0].rows}
    n_ship_c = len(sx)
    report.append(f"creature spawns +{len(new_c)}, object spawns +{len(new_g)}")

    # ---- every other section
    for tag in differ + [t for t in ("SPWN", "SPWX", "SPWH", "MAP2", "SHOK", "GOBJ") if t not in differ]:
        if tag == "QST3":
            have = {q for q, _ in quest_records(ship["QST3"])}
            bq = {q for q, _ in quest_records(base["QST3"])}
            add = [raw for q, raw in quest_records(cand["QST3"]) if q not in bq and q not in have]
            ship["QST3"] = struct.pack("<I", u32(ship["QST3"]) + len(add)) + ship["QST3"][4:] + b"".join(add)
            report.append(f"QST3 +{len(add)}")
            continue
        st, sextra = split(tag, ship[tag])
        bt, _ = split(tag, base[tag])
        ct, _ = split(tag, cand[tag])
        kinds = LAYOUT[tag] if tag != "SPL2" else [(None, K32, "key")]
        added = []
        for k, (_, key, kind) in enumerate(kinds):
            if kind == "spawn":
                st[k].rows += [ct[k].rows[i] for i in new_c]
            elif kind == "gospawn":
                st[k].rows += [ct[k].rows[i] for i in new_g]
            elif kind == "index":
                st[k].rows += [struct.pack("<I", n_ship_c + j) for j, i in enumerate(new_c) if i in hidden_c]
            elif kind == "group":   # script rows: every row of a (kind, id) the base and the shipped pack lack
                bk = {key(r) for r in bt[k].rows}
                sk = {key(r) for r in st[k].rows}
                rows = [r for r in ct[k].rows if key(r) not in bk and key(r) not in sk]
                assert all(key(r)[1] < 0x40000000 for r in rows), f"{tag}: a synthetic script id in the holidays"
                st[k].rows += rows
            elif kind == "text":   # texts go to BTX2 when neither table has them
                continue
            else:
                bk = {key(r) for r in bt[k].rows}
                sk = {key(r) for r in st[k].rows}
                rows = [r for r in ct[k].rows if key(r) not in bk and key(r) not in sk]
                if tag in ("EVAI", "CSPL"):
                    assert all(key(r) < 0x40000000 for r in rows), f"{tag}: a synthetic id in the holidays"
                st[k].rows += rows
            added.append(len(st[k].rows))
        ship[tag] = join(tag, st, sextra)
        if tag not in ("BTXT", "BTX2"):
            report.append(f"{tag} {'/'.join(str(x) for x in added)}")

    # ---- texts: whatever the candidate has that neither shipped table has
    have = {u32(r) for t in ("BTXT", "BTX2") for r in split(t, ship[t])[0][0].rows}
    bhave = {u32(r) for t in ("BTXT", "BTX2") for r in split(t, base[t])[0][0].rows}
    ctext = {}
    for t in ("BTXT", "BTX2"):
        for r in split(t, cand[t])[0][0].rows:
            ctext.setdefault(u32(r), r)
    add = [ctext[e] for e in sorted(ctext) if e not in have and e not in bhave]
    t2, _ = split("BTX2", ship["BTX2"])
    t2[0].rows += add
    ship["BTX2"] = join("BTX2", t2, None)
    report.append(f"texts +{len(add)}")

    if not keep_gevt:
        ship["GEVT"] = cand["GEVT"]
    for t in new_sections:
        ship[t] = cand[t]
        report.append(f"{t} (new, whole)")

    # (written like merge_tram.py: every section kept, whatever the exporter's TAGS list knows)
    offset = 12 + 16 * len(ship)
    table, payload = bytearray(), bytearray()
    for tag, raw in ship.items():
        stored = zlib.compress(raw, 9)
        table += struct.pack("<4sIII", tag.encode("ascii"), offset, len(stored), 1)
        payload += stored
        offset += len(stored)
    with open(a.out, "wb") as f:
        f.write(MAGIC + struct.pack("<HHI", version, 0, len(ship)) + table + payload)
    _, check = read_pack(a.out)
    assert check == ship
    # the parallel sections still line up
    n_c = len(split("SPWN", ship["SPWN"])[0][0].rows)
    m = split("MAP2", ship["MAP2"])[0]
    n_g = len(split("GOBJ", ship["GOBJ"])[0][1].rows)
    assert n_c == len(split("SPWX", ship["SPWX"])[0][0].rows) == len(m[0].rows)
    assert n_g == len(split("SHOK", ship["SHOK"])[0][1].rows) == len(m[1].rows)
    print(f"{a.out}: " + ", ".join(report))
    return 0


if __name__ == "__main__":
    sys.exit(main())
