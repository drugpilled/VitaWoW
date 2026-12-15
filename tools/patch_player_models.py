"""Copy only race-model CMDL entries between W3DP v5 pool sets.

Usage: python patch_player_models.py ORIGINAL NEW OUTPUT
OUTPUT must not exist. Copy the resulting common*.w3dp files over the
corresponding original packs (back them up first). No input is modified.
Use two conversions of the same client assets; textures and CHRS stay old.
"""
import argparse
import re
import shutil
import struct
from pathlib import Path

H = struct.Struct("<4sIII")
E = struct.Struct("<4sIII")
LIMIT = 0xffffffff

def scan(folder):
    packs = sorted(p for p in folder.iterdir()
                   if re.fullmatch(r"common(?:[0-9]+)?\.w3dp", p.name))
    if not packs:
        raise ValueError("No common packs in " + str(folder))
    entries, indexes, parts = {}, {}, {}
    for p in packs:
        with p.open("rb") as f:
            magic, version, n, at = H.unpack(f.read(H.size))
            if magic != b"W3DP" or version != 5 or at + n*E.size > p.stat().st_size:
                raise ValueError("Invalid pack: " + str(p))
            f.seek(at)
            rows = [E.unpack(f.read(E.size)) for _ in range(n)]
            indexes[p] = rows
            for t, i, off, size in rows:
                if off < H.size or off % 16 or off + size > at or (t != b"PINF" and (t,i) in entries):
                    raise ValueError("Invalid or duplicate entry in " + str(p))
                if t == b"PINF":
                    if size < 28: raise ValueError("Short PINF")
                    pos = f.tell(); f.seek(off)
                    build, kind, part, count = struct.unpack("<IHHH", f.read(10))
                    f.seek(pos)
                    if kind != 1 or part in parts: raise ValueError("Invalid pool part")
                    parts[part] = (build,count)
                else:
                    entries[t,i] = (p,off,size)
    if len(parts) != len(packs) or set(parts) != set(range(len(packs))) or len(set(parts.values())) != 1 or next(iter(parts.values()))[1] != len(packs):
        raise ValueError("Incomplete or mixed pool set")
    return entries, indexes

def read(entry):
    p, off, size = entry
    with p.open("rb") as f:
        f.seek(off)
        return f.read(size)

def models(entries):
    result = {}
    for (t,i), e in entries.items():
        if t == b"CHRS":
            data = read(e)
            if len(data) < 32: raise ValueError("Short CHRS")
            race, sex, model = struct.unpack_from("<III", data)
            result[race,sex] = model
    if not result: raise ValueError("No player models")
    return result

def transfer(old, new, output):
    a, indexes = scan(old)
    b, _ = scan(new)
    am, bm = models(a), models(b)
    replacements = {}
    for race, model in am.items():
        if race not in bm: raise ValueError("Missing donor race/sex " + str(race))
        if bm[race] != model: raise ValueError("Model IDs differ for " + str(race))
        key = (b"CMDL", model)
        if key not in a or key not in b: raise ValueError("Missing model " + str(race))
        if read(a[key]) != read(b[key]):
            replacements[key] = b[key]
            print("Replace race/sex", race, "model", hex(model))
    if not replacements:
        print("No changed player models.")
        return
    output.mkdir()
    try:
        for p, rows in indexes.items():
            if not any((t,i) in replacements for t,i,_,_ in rows):
                continue
            with (output / p.name).open("wb") as dst:
                dst.write(bytes(H.size))
                index = []
                for t,i,off,size in rows:
                    src, start, length = replacements.get((t,i), (p,off,size))
                    dst.write(bytes((-dst.tell()) % 16))
                    at = dst.tell()
                    if at + length > LIMIT: raise ValueError("Pack exceeds FAT32 limit")
                    with src.open("rb") as f:
                        f.seek(start)
                        remaining = length
                        while remaining:
                            chunk = f.read(min(remaining, 1024*1024))
                            if not chunk: raise ValueError("Truncated input")
                            dst.write(chunk)
                            remaining -= len(chunk)
                    index.append((t,i,at,length))
                dst.write(bytes((-dst.tell()) % 16))
                at = dst.tell()
                if at + len(index)*E.size > LIMIT: raise ValueError("Index exceeds FAT32 limit")
                for row in index: dst.write(E.pack(*row))
                dst.seek(0)
                dst.write(H.pack(b"W3DP",5,len(index),at))
            print("Written", p.name)
    except BaseException:
        shutil.rmtree(output)
        raise
    print("Done. Back up original packs, then copy ONLY the output files over them.")

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("original","new","output"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    try:
        transfer(args.original, args.new, args.output)
    except (OSError, ValueError, KeyError, struct.error) as exc:
        parser.exit(1, "Error: " + str(exc) + "\n")
