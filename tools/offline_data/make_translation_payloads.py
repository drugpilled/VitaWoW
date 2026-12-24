#!/usr/bin/env python3
"""Build the converter's bundled offline translation payloads.

The converter package ships one zlib-compressed LTXT file per offered
non-English language (tools/windows/offline_texts_<locale>.ltxtz). Picking a
language in the converter copies that language's payload into the conversion
(lang/<locale>/offline_texts.ltxtz); the game merges it over the offline
pack's English texts, per-entry English fallback. No network at conversion
time, and only the picked language is copied to the Vita.

Sources (open source, GPL-2.0; this project is GPL-3.0):
  * de/fr/es/ru: the locales_* tables of the vMaNGOS world database
    (vmangos/core db_latest release, mysql-dump/mangos.sql).
  * ptBR: vmangos/core sql/translations/ptBR (quest/creature/item/page/
    greeting/broadcast UPDATE SQL) - Portuguese had no official 1.12 client,
    so it lives outside the locales_* tables.

Regenerate (needs the dump .sql and a ptBR translation directory):
    python3 tools/offline_data/make_translation_payloads.py \
        --dump mangos.sql --translations-ptbr DIR \
        --out tools/windows
Coverage per language/surface is printed; payloads are deliberately not
filtered to the shipped pack's ids, so a future pack with more content is
covered without regenerating. Strings for ids the pack does not carry are
simply never served.
"""
import argparse
import hashlib
import os
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_world_sql as ews  # noqa: E402
import localized_text as lt  # noqa: E402


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--dump", required=True, help="vMaNGOS world dump .sql")
    ap.add_argument("--translations-ptbr", required=True,
                    help="directory of ptBR translation SQL files")
    ap.add_argument("--out", required=True, help="output directory")
    args = ap.parse_args()

    tables = ews.load_dump([args.dump])
    texts = lt.LocalizedTexts()
    present = texts.add_locales_tables(tables)
    texts.add_translation_dir(args.translations_ptbr)
    texts.resolve_npc_texts(tables)
    print("locales tables:", ", ".join(present))
    for line in texts.coverage():
        print(line)

    os.makedirs(args.out, exist_ok=True)
    for lang, code in sorted(lt.LANGUAGES.items()):
        sub = lt.LocalizedTexts()
        sub.texts = {k: v for k, v in texts.texts.items() if k[0] == lang}
        payload = zlib.compress(sub.section_bytes(), 9)
        path = os.path.join(args.out, f"offline_texts_{code}.ltxtz")
        with open(path, "wb") as f:
            f.write(payload)
        print(f"{path}: {len(sub.texts)} strings, {len(payload)} bytes, "
              f"sha256 {hashlib.sha256(payload).hexdigest()}")


if __name__ == "__main__":
    main()
