"""Add the Edge of Madness calendar (game events 29-32) to an existing world pack's GEVT section, so the four Brazier of
Madness spawns of Zul'Gurub (database guids 28704, 21608, 21609, 21610) stand only while their event runs (vMaNGOS
game_event_gameobject: Gri'lek 29, Hazza'rah 30, Renataki 31, Wushoolay 32 - 14 days each of a 56-day cycle).
Idempotent: events and gates already there are left alone; the rest of the pack is untouched.
    python3 add_edge_of_madness_events.py data/offline_ek.w3do --sql mangos.sql --out data/offline_ek.w3do"""
import argparse
import re
import struct
import sys
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_world_sql as ews
from export_offline_data import read_pack, write_pack


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--sql", nargs="+", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    raw = open(a.pack, "rb").read()
    compressed = any(struct.unpack_from("<4sIII", raw, 12 + 16 * i)[3] == 1 for i in range(struct.unpack_from("<I", raw, 8)[0]))
    _, sec = read_pack(a.pack)
    if "GEVT" not in sec:
        print("the pack has no GEVT section (merge_holidays.py first)")
        return 1
    ews.WANTED = {"game_event", "game_event_gameobject"}
    t = ews.load_dump(a.sql)
    events = {}
    for r in t.get("game_event", []):
        e = int(ews.num(ews.g(r, "entry")))
        if e in ews.EDGE_OF_MADNESS_EVENTS:
            events[e] = r
    gates = {}
    for r in t.get("game_event_gameobject", []):
        e = int(ews.num(ews.g(r, "event")))
        if e in ews.EDGE_OF_MADNESS_EVENTS:
            gates[int(ews.num(ews.g(r, "guid")))] = e
    if len(events) != 4 or len(gates) != 4:
        print("the dump lacks events 29-32 or their four object rows (%d, %d)" % (len(events), len(gates)))
        return 1
    b = sec["GEVT"]
    n = struct.unpack_from("<I", b, 0)[0]
    p = 4
    have = set()
    for _ in range(n):
        eid = struct.unpack_from("<H", b, p)[0]
        have.add(eid)
        slen = struct.unpack_from("<H", b, p + 2 + 1 + 2 + 4 + 4 + 4 + 2)[0]
        p += 2 + 1 + 2 + 4 + 4 + 4 + 2 + 2 + slen
    events_end = p
    add = bytearray()
    added = 0
    for e in sorted(events):
        if e in have:
            continue
        r = events[e]
        m = re.match(r"(\d{4})-(\d{2})-(\d{2})[ T](\d{2}):(\d{2})", str(ews.g(r, "start_time", default="")))
        year, mon, day, hour, minute = (int(x) for x in m.groups())
        desc = str(ews.g(r, "description", default="")).encode()
        add += struct.pack("<HBHBBBBIIH", e, ews.EV_PERIODIC, year, mon, day, hour, minute,
                           int(ews.num(ews.g(r, "occurence"))), int(ews.num(ews.g(r, "length"))), 0)
        add += struct.pack("<H", len(desc)) + desc
        added += 1
    # creature gates (skip), then the object gates
    q = events_end
    nc = struct.unpack_from("<I", b, q)[0]
    q += 4 + nc * 6
    go_at = q
    ng = struct.unpack_from("<I", b, q)[0]
    q += 4
    existing = {}
    for _ in range(ng):
        guid, ev = struct.unpack_from("<Ih", b, q)
        existing[guid] = ev
        q += 6
    go_end = q
    new_gates = bytearray()
    for guid, e in sorted(gates.items()):
        if guid not in existing:
            new_gates += struct.pack("<Ih", guid, e)
    out = bytearray(struct.pack("<I", n + added)) + b[4:events_end] + add + b[events_end:go_at]
    out += struct.pack("<I", ng + len(new_gates) // 6) + b[go_at + 4:go_end] + new_gates + b[go_end:]
    sec["GEVT"] = bytes(out)
    write_pack(a.out, sec, compress=compressed)
    _, back = read_pack(a.out)
    missing = [k for k in sec if k not in back]
    if missing:
        print("sections lost (not in TAGS):", missing)
        return 1
    print("%s: GEVT +%d events, +%d object gates" % (a.out, added, len(new_gates) // 6))
    return 0


if __name__ == "__main__":
    sys.exit(main())
