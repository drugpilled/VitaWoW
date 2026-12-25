#!/usr/bin/env python3
"""Synthetic-fixture tests for the pack7 exporter batch (remaining pack absences).

Three tables the exporter dropped, each verified missing on main before the fix:

* Q6 quest_greeting: only its locales_* rows rode LTXT; the English content_default and
  emote never reached the pack, so every multi-quest giver's list said "Greetings, $N.".
  Now QGRT (entry, type, emote, delay, text), served in SMSG_QUESTGIVER_QUEST_LIST.
* P1 reserved_name: never even in WANTED, so CheckPetName could not refuse a reserved
  pet name. Now RSVN (lowercased names), refused as PET_NAME_RESERVED.
* T4 areatrigger_template script_id/condition_id/cooldown: areatrigger_scripts rows rode
  SCR2 keyed by script id, but nothing keyed them to a trigger, so only one hand-ported
  trigger ran its DB script. Now ATRG (trigger, script, condition, cooldown), run by
  handleAreaTrigger the Map::StartAreaTriggerScript way.

All three are new optional sections older readers skip; the shipped pack is unchanged
and the effect lands with the converter-bundle pack rebuild, reconvert-no.

    python3 tools/offline_data/test_export_world_sql_pack7.py
"""
import os
import struct
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_world_sql as ews  # noqa: E402


def read_str(blob, off):
    n, = struct.unpack_from("<H", blob, off)
    return blob[off + 2:off + 2 + n].decode("utf-8"), off + 2 + n


class Pack7Exporter(unittest.TestCase):
    def test_quest_greeting_section(self):
        tables = {"quest_greeting": [
            {"entry": 100, "type": 0, "content_default": "Well met, $N.", "emote_id": 66, "emote_delay": 1500},
            {"entry": 200, "type": 1, "content_default": "The board is full.", "emote_id": 0, "emote_delay": 0},
            {"entry": 100, "type": 1, "content_default": "Same entry, object side.", "emote_id": 0, "emote_delay": 0},
            {"entry": 300, "type": 2, "content_default": "Bad type, dropped.", "emote_id": 0, "emote_delay": 0},
            {"entry": 400, "type": 0, "content_default": "", "emote_id": 0, "emote_delay": 0},   # nothing to serve
            {"entry": 500, "type": 0, "content_default": "", "emote_id": 25, "emote_delay": 500},  # emote only: kept
        ]}
        blob = bytes(ews.quest_greeting_section(tables))
        n, = struct.unpack_from("<I", blob)
        self.assertEqual(n, 4)
        off, rows = 4, {}
        for _ in range(n):
            entry, typ, emote, delay = struct.unpack_from("<IBII", blob, off)
            text, off = read_str(blob, off + 13)
            rows[(typ, entry)] = (emote, delay, text)
        self.assertEqual(off, len(blob))
        self.assertEqual(rows[(0, 100)], (66, 1500, "Well met, $N."))
        self.assertEqual(rows[(1, 200)], (0, 0, "The board is full."))
        self.assertEqual(rows[(1, 100)], (0, 0, "Same entry, object side."))
        self.assertEqual(rows[(0, 500)], (25, 500, ""))

    def test_reserved_name_section(self):
        self.assertIn("reserved_name", ews.WANTED)
        tables = {"reserved_name": [{"name": "Thrall"}, {"name": "JAINA"}, {"name": "thrall"},
                                    {"name": "  "}, {"name": None}]}
        blob = bytes(ews.reserved_name_section(tables))
        n, = struct.unpack_from("<I", blob)
        self.assertEqual(n, 2)   # lowercased, deduped, blanks out
        off, names = 4, []
        for _ in range(n):
            name, off = read_str(blob, off)
            names.append(name)
        self.assertEqual(names, ["jaina", "thrall"])
        self.assertEqual(off, len(blob))

    def test_areatrigger_script_section(self):
        tables = {"areatrigger_template": [
            {"id": 10, "script_id": 1001, "condition_id": 55, "cooldown": 60, "build": 5875},
            {"id": 10, "script_id": 9999, "condition_id": 0, "cooldown": 0, "build": 6000},  # past 1.12.1
            {"id": 11, "script_id": 0, "condition_id": 55, "cooldown": 60, "build": 5875},   # no DB script: gate is the C++ port's
            {"id": 12, "script_id": 1002, "condition_id": 0, "cooldown": 0},                 # no build column: kept
            {"id": 13, "script_id": 1003, "condition_id": 0, "cooldown": 30, "build": 4000},
            {"id": 13, "script_id": 1004, "condition_id": 7, "cooldown": 90, "build": 5875},  # newest <= 5875 wins
        ]}
        blob = bytes(ews.areatrigger_script_section(tables))
        n, = struct.unpack_from("<I", blob)
        self.assertEqual(n, 3)
        rows = {}
        for i in range(n):
            tid, script, cond, cooldown = struct.unpack_from("<IIII", blob, 4 + 16 * i)
            rows[tid] = (script, cond, cooldown)
        self.assertEqual(rows[10], (1001, 55, 60))
        self.assertEqual(rows[12], (1002, 0, 0))
        self.assertEqual(rows[13], (1004, 7, 90))
        self.assertNotIn(11, rows)

    def test_sections_registered_for_writing(self):
        for tag in ("QGRT", "RSVN", "ATRG"):
            self.assertIn(tag, ews._eod.TAGS)

    def test_no_built_section_is_dropped_by_write_pack(self):
        # write_pack only writes tags listed in TAGS. BTSN (broadcast sounds, pack2) and
        # WTHR (game_weather) were built into sec but never listed, so both silently never
        # reached a pack even on a rebuild - the reader side has handled them all along.
        import re
        src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)),
                                "export_world_sql.py")).read()
        built = set(re.findall(r'sec\["([A-Z0-9]{4})"\]\s*=', src))
        self.assertEqual(sorted(t for t in built if t not in ews._eod.TAGS), [])


if __name__ == "__main__":
    unittest.main()
