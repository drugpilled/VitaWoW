"""Add spells to an existing world pack's SPL2 section, from a vMaNGOS world dump, without rebuilding the rest of it: the
spells net/offline casts by number (the same scan export_world_sql.py does) that the pack lacks, the --ids given, and
what they trigger.
    python3 add_spells.py data/offline_ek.w3do --sql mangos.sql --out data/offline_ek.w3do [--ids 8064 8065]"""
import argparse
import os
import re
import struct
import sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_world_sql as ews
from export_offline_data import Bin, read_pack, write_pack

ENGINE = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "net", "offline")
VERBS = re.compile(r"castSpell|spellInfo|hasAura|removeSpellAura|addEngineAura|knows\(|hasAuraFrom|removeAurasOf|aiTryCast|"
                   r"CastSpell|summonFor|learnSpell|removeAuras")


def I(v):
    try:
        return int(v)
    except (TypeError, ValueError):
        try:
            return int(float(v))
        except (TypeError, ValueError):
            return 0


def F(v):
    try:
        return float(v)
    except (TypeError, ValueError):
        return 0.0


def spl2_ids(b):
    n, nu, ne, nf = struct.unpack_from("<IIII", b, 0)
    assert (nu, ne, nf) == (len(ews.SPL2_U32), len(ews.SPL2_E_U32), len(ews.SPL2_E_F32)), "SPL2 layout changed"
    p, ids = 16, set()
    fixed = 4 + 4 * nu + 8 + 4 + 64 + 12 * ne + 12 * nf
    for _ in range(n):
        ids.add(struct.unpack_from("<I", b, p)[0])
        p += fixed
        for _ in range(2):
            p += 2 + struct.unpack_from("<H", b, p)[0]
    assert p == len(b), "SPL2 parse"
    return n, ids


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pack")
    ap.add_argument("--sql", nargs="+", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--ids", nargs="*", type=int, default=[])
    a = ap.parse_args()
    raw = open(a.pack, "rb").read()
    compressed = any(struct.unpack_from("<4sIII", raw, 12 + 16 * i)[3] == 1 for i in range(struct.unpack_from("<I", raw, 8)[0]))
    _, sec = read_pack(a.pack)
    n, have = spl2_ids(sec["SPL2"])
    tables = ews.modernize(ews.load_dump(a.sql))
    best = {}
    for r in tables.get("spell_template", []):
        b = I(ews.g(r, "build", default=0))
        k = I(ews.g(r, "entry"))
        if b <= 5875 and k and (k not in best or b >= I(ews.g(best[k], "build", default=0))):
            best[k] = r
    want = set(a.ids)
    for f in sorted(os.listdir(ENGINE)):
        if not f.endswith(".cpp"):
            continue
        for ln in open(os.path.join(ENGINE, f), errors="ignore"):
            if ln.lstrip().startswith("//") or not VERBS.search(ln):
                continue
            for m in re.finditer(r"(?<![\w.])(\d{3,5})(?![\w.])", ln):
                if int(m.group(1)) in best:
                    want.add(int(m.group(1)))
    add, stack = set(), [x for x in want if x not in have and x in best]
    while stack:
        sid = stack.pop()
        if sid in add or sid in have:
            continue
        add.add(sid)
        for k in (1, 2, 3):
            ts = I(ews.g(best[sid], f"effectTriggerSpell{k}"))
            if ts in best and ts not in have:
                stack.append(ts)
    sb = Bin()
    sb.b += sec["SPL2"]
    struct.pack_into("<I", sb.b, 0, n + len(add))
    for sid in sorted(add):
        ews.spell_record(sb, sid, best[sid], I, F)
    sec["SPL2"] = bytes(sb.b)
    write_pack(a.out, sec, compress=compressed)
    _, back = read_pack(a.out)
    assert spl2_ids(back["SPL2"])[0] == n + len(add)
    print(f"{a.out}: {len(add)} spells added: {sorted(add)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
