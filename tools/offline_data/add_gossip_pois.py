"""Add to an existing world pack, from a vMaNGOS world dump, without rebuilding the rest of it (parity items 13b / 13c):

* the gossip menus of gameobjects (questgiver data3, goober data19) with their options, npc_text and the texts those use,
  which the pack's GOSP section did not carry (only the creatures' menus and the scripts' were exported);
* GPOI: the points_of_interest the options' action_poi_id name (SMSG_GOSSIP_POI) and which (menu, option) names which,
  for every menu GOSP then holds.
    python3 add_gossip_pois.py data/offline_ek.w3do --sql mangos.sql --out data/offline_ek.w3do
Idempotent: a menu the pack already has is left alone, GPOI is rebuilt whole."""
import argparse
import os
import struct
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_world_sql as ews
from export_offline_data import Bin, read_pack, write_pack
from add_objects import parse_gobj
from merge_quests import text_rows

g, num = ews.g, ews.num


def I(v):
    try:
        return int(v)
    except (TypeError, ValueError):
        return int(num(v))


def F(v):
    return float(num(v))


class Rd:
    def __init__(self, raw):
        self.raw, self.p = raw, 0

    def u32(self):
        v = struct.unpack_from("<I", self.raw, self.p)[0]
        self.p += 4
        return v

    def take(self, n):
        v = self.raw[self.p:self.p + n]
        self.p += n
        return v

    def s(self):
        n = struct.unpack_from("<H", self.raw, self.p)[0]
        self.p += 2 + n


def walk_gosp(raw):
    """menu_of, menu rows, options as (menu, id, bytes), texts as (id, bytes)."""
    r = Rd(raw)
    menu_of = [(r.u32(), r.u32()) for _ in range(r.u32())]
    rows = [(r.u32(), r.u32(), r.u32(), r.u32()) for _ in range(r.u32())]
    opts = []
    for _ in range(r.u32()):
        st = r.p
        menu, oid = r.u32(), r.u32()
        r.take(1)        # icon
        r.s()            # text
        r.take(4 * 4)    # option_id, npcflag, action_menu, script
        r.take(1 + 4)    # coded, money
        r.s()            # box text
        r.take(4)        # condition
        opts.append((menu, oid, raw[st:r.p]))
    texts = []
    for _ in range(r.u32()):
        st = r.p
        tid = r.u32()
        r.take(8 * 8)
        texts.append((tid, raw[st:r.p]))
    assert r.p == len(raw), "GOSP layout changed"
    return menu_of, rows, opts, texts


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--sql", nargs="+", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    version, sec = read_pack(a.pack)
    tables = ews.modernize(ews.load_dump(a.sql))
    menu_of, rows, opts, texts = walk_gosp(sec["GOSP"])
    have_menus = {m for m, *_ in rows} | {m for m, _, _ in opts}
    menus_by, opts_by = {}, {}
    for r in tables.get("gossip_menu", []):
        menus_by.setdefault(I(g(r, "entry")), []).append(r)
    for r in tables.get("gossip_menu_option", []):
        opts_by.setdefault(I(g(r, "menu_id")), []).append(r)
    templates = parse_gobj(sec["GOBJ"])[0]
    todo = []
    for t in templates.values():
        m = t["data"][3] if t["type"] == 2 else t["data"][19] if t["type"] == 10 else 0
        if m:
            todo.append(m)
    new = []
    seen = set(have_menus)
    while todo:
        m = todo.pop()
        if m in seen or (m not in menus_by and m not in opts_by):
            continue
        seen.add(m)
        new.append(m)
        for o in opts_by.get(m, []):
            if I(g(o, "action_menu_id")) > 0:
                todo.append(I(g(o, "action_menu_id")))
    new.sort()
    npc_texts = {I(g(r, "ID")): r for r in tables.get("npc_text", [])}
    have_text = {t for t, _ in texts}
    b_rows, b_opts, b_texts = Bin(), Bin(), Bin()
    new_rows, new_opts, new_texts = 0, 0, 0
    need_bt = set()
    for m in new:
        for r in menus_by.get(m, []):
            b_rows.u32(I(g(r, "entry"))); b_rows.u32(I(g(r, "text_id"))); b_rows.u32(I(g(r, "script_id"))); b_rows.u32(I(g(r, "condition_id")))
            new_rows += 1
            tid = I(g(r, "text_id"))
            if tid in npc_texts and tid not in have_text:
                have_text.add(tid)
                nr = npc_texts[tid]
                b_texts.u32(tid)
                for k in range(8):
                    b = I(g(nr, f"BroadcastTextID{k}"))
                    b_texts.u32(b); b_texts.f32(F(g(nr, f"Probability{k}")))
                    if b:
                        need_bt.add(b)
                new_texts += 1
        for r in sorted(opts_by.get(m, []), key=lambda r: I(g(r, "id"))):
            b_opts.u32(I(g(r, "menu_id"))); b_opts.u32(I(g(r, "id"))); b_opts.u8(I(g(r, "option_icon")))
            b_opts.s(str(g(r, "option_text", default="") or "")[:250]); b_opts.u32(I(g(r, "option_id")))
            b_opts.u32(I(g(r, "npc_option_npcflag"))); b_opts.i32(I(g(r, "action_menu_id"))); b_opts.u32(I(g(r, "action_script_id")))
            b_opts.u8(I(g(r, "box_coded"))); b_opts.u32(I(g(r, "box_money"))); b_opts.s(str(g(r, "box_text", default="") or "")[:250])
            b_opts.u32(I(g(r, "condition_id")))
            new_opts += 1
    if new:
        out = Bin()
        out.u32(len(menu_of))
        for e, m in menu_of:
            out.u32(e); out.u32(m)
        out.u32(len(rows) + new_rows)
        for r4 in rows:
            for v in r4:
                out.u32(v)
        out.b += b_rows.b
        out.u32(len(opts) + new_opts)
        for _, _, raw in opts:
            out.b += raw
        out.b += b_opts.b
        out.u32(len(texts) + new_texts)
        for _, raw in texts:
            out.b += raw
        out.b += b_texts.b
        sec["GOSP"] = bytes(out.b)
    # the broadcast texts the new npc_text lines use
    have_b = {e for e, _ in text_rows(sec["BTXT"])} | {e for e, _ in text_rows(sec["BTX2"])}
    add = [r for r in tables.get("broadcast_text", []) if I(g(r, "entry")) in need_bt and I(g(r, "entry")) not in have_b]
    if add:
        bt = Bin()
        for r in add:
            bt.u32(I(g(r, "entry"))); bt.s(str(g(r, "male_text", default="") or "")); bt.s(str(g(r, "female_text", default="") or ""))
            bt.u8(I(g(r, "chat_type"))); bt.u32(I(g(r, "language_id"))); bt.u32(I(g(r, "emote_id1")))
        sec["BTX2"] = struct.pack("<I", struct.unpack_from("<I", sec["BTX2"])[0] + len(add)) + sec["BTX2"][4:] + bytes(bt.b)
    # GPOI over every menu the pack now holds
    menu_of, rows, opts, texts = walk_gosp(sec["GOSP"])
    held = {(m, i) for m, i, _ in opts}
    poi_rows = {I(g(r, "entry")): r for r in tables.get("points_of_interest", [])}
    links = sorted((I(g(r, "menu_id")), I(g(r, "id")), I(g(r, "action_poi_id"))) for r in tables.get("gossip_menu_option", [])
                   if (I(g(r, "menu_id")), I(g(r, "id"))) in held and I(g(r, "action_poi_id")) in poi_rows)
    pb = Bin()
    used = sorted({p for _, _, p in links})
    pb.u32(len(used))
    for p in used:
        r = poi_rows[p]
        pb.u32(p); pb.f32(F(g(r, "x"))); pb.f32(F(g(r, "y"))); pb.u32(I(g(r, "icon"))); pb.u32(I(g(r, "flags"))); pb.u32(I(g(r, "data")))
        pb.s(str(g(r, "icon_name", default="") or "")[:250])
    pb.u32(len(links))
    for m, i, p in links:
        pb.u32(m); pb.u32(i); pb.u32(p)
    sec["GPOI"] = bytes(pb.b)
    write_pack(a.out, sec, compress=True)
    read_pack(a.out)
    print(f"{a.out}: menus +{len(new)} ({new_rows} rows, {new_opts} options, {new_texts} texts, {len(add)} broadcast texts); "
          f"GPOI {len(used)} points, {len(links)} links")
    return 0


if __name__ == "__main__":
    sys.exit(main())
