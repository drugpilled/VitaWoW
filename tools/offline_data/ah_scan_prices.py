"""Historical auction house prices for the single-player market (docs/AUCTION_HOUSE_DESIGN.md section 4).

Reads Auctioneer (Auc-Advanced) scan snapshots - AucScanData.lua files - and writes one row per item:
    item, baseline unit price (copper), scans the item was seen in, listings per scan, units per scan,
    the two most common stack sizes
The baseline of one scan is the quantity-weighted 25th percentile of the unit buyouts (what a buyer pays for the cheaper
part of the market, outliers above ignored); the item's baseline is the median of its scans' baselines.

Source used for the shipped table (tools/offline_data/ah_prices_classic.csv): the Classic (1.13, Vanilla items and
prices) scans of one realm, Dec 2019 - Feb 2020, github.com/jon-rutledge/WoW_AuctionHouse Data/Archive (71 files):
    git clone --filter=blob:none --no-checkout https://github.com/jon-rutledge/WoW_AuctionHouse
    (cd WoW_AuctionHouse && for f in $(git ls-tree -r HEAD --name-only | grep ScanData); do git show HEAD:$f > ../scans/$(basename $f); done)
    python3 ah_scan_prices.py scans/*.lua --out ah_prices_classic.csv
"""
import argparse
import collections
import re
import statistics
import sys

TOKEN = re.compile(r'"((?:[^"\\]|\\.)*)"|(-?\d+(?:\.\d+)?(?:e-?\d+)?)|(nil|true|false)|([{},])')


def records(rope):
    """The auctions of one Auctioneer 'rope' string: lists of field values ('return {{...},{...}}')."""
    body = rope[rope.index("{"):]
    depth, cur, out = 0, None, []
    for m in TOKEN.finditer(body):
        s, num, kw, p = m.groups()
        if p == "{":
            depth += 1
            if depth == 2:
                cur = []
        elif p == "}":
            if depth == 2:
                out.append(cur)
            depth -= 1
        elif p == ",":
            continue
        elif depth == 2:
            cur.append(s if s is not None else float(num) if num is not None else None if kw == "nil" else kw == "true")
    return out


def lua_strings(text):
    """The rope strings of an AucScanData.lua file (the quoted 'return {...}' entries)."""
    for m in re.finditer(r'^\s*"(return \{.*)",\s*(?:--.*)?$', text, re.M):
        yield m.group(1).encode().decode("unicode_escape", errors="ignore")


def weighted_quantile(pairs, q):
    pairs = sorted(pairs)
    total = sum(w for _, w in pairs)
    acc = 0
    for v, w in pairs:
        acc += w
        if acc >= q * total:
            return v
    return pairs[-1][0]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("scans", nargs="+")
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    per_scan = []   # [{item: [(unit, count)]}]
    for path in a.scans:
        seen = {}
        for rope in lua_strings(open(path, encoding="utf-8", errors="ignore").read().replace("\r", "")):
            for r in records(rope):
                # Auc-Advanced image columns: 11 count, 17 buyout, 23 item id (1-based)
                if len(r) < 23 or not isinstance(r[22], float):
                    continue
                item, count, buyout = int(r[22]), int(r[10] or 1), r[16] or 0
                if count >= 1:
                    seen.setdefault(item, []).append((buyout / count if buyout else 0.0, count))
        per_scan.append(seen)
        print(f"{path}: {len(per_scan[-1])} items", file=sys.stderr)
    items = sorted({i for s in per_scan for i in s})
    n = len(per_scan)
    with open(a.out, "w") as f:
        f.write("item,price,scans,listings,units,stack1,stack2\n")
        for i in items:
            prices, listings, units, stacks = [], 0, 0, collections.Counter()
            for s in per_scan:
                lst = s.get(i)
                if not lst:
                    continue
                listings += len(lst)
                units += sum(c for _, c in lst)
                stacks.update(c for _, c in lst)
                bo = [(u, c) for u, c in lst if u > 0]
                if bo:
                    prices.append(weighted_quantile(bo, 0.25))
            if not prices:
                continue
            common = [c for c, _ in stacks.most_common(2)] + [0]
            f.write(f"{i},{round(statistics.median(prices))},{len(prices)},{listings / n:.2f},{units / n:.1f},{common[0]},{common[1]}\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
