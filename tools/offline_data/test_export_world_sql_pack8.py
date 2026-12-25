#!/usr/bin/env python3
"""Synthetic-fixture tests for the pack8 exporter batch (remaining pack absences).

* Q6 trainer greeting: npc_trainer_greeting was not in the exporter's wanted set, so a pack
  rebuild discarded it and every trainer window showed the generic stand-in line instead of
  that trainer's own greeting (SendTrainerList). TGRT carries entry + content_default; an
  empty row is kept because upstream sends the empty greeting, and a repeated entry's last
  row wins as upstream's map assignment does.

(The batch's other two items - the pet family default name and the profane/reserved DBC
regex lists - ride the converter's safelocs.txt, not this exporter; they are covered by the
pack8 block in the ONLY_AUDIT host suite.)

    python3 tools/offline_data/test_export_world_sql_pack8.py
"""
import os
import struct
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_world_sql as ews  # noqa: E402


def read_tgrt(blob):
    n, = struct.unpack_from("<I", blob)
    off = 4
    rows = {}
    for _ in range(n):
        entry, ln = struct.unpack_from("<IH", blob, off)
        off += 6
        rows[entry] = blob[off:off + ln].decode()
        off += ln
    assert off == len(blob)
    return rows


class Pack8Exporter(unittest.TestCase):
    def test_trainer_greeting_table_is_wanted_and_tag_registered(self):
        self.assertIn("npc_trainer_greeting", ews.WANTED)
        self.assertIn("TGRT", ews._eod.TAGS)   # write_pack only writes listed tags

    def test_tgrt_section_shape(self):
        tables = {"npc_trainer_greeting": [
            {"entry": 5145, "content_default": "Ready to learn the ways of the light?"},
            {"entry": 5145, "content_default": "Last row wins."},
            {"entry": 2630, "content_default": ""},          # empty greeting: a row all the same
            {"entry": 0, "content_default": "no entry, dropped"},
            {"content_default": "no entry column, dropped"},
        ]}
        sec, report = {}, {}
        rows = ews.build_trainer_greetings(tables, sec, report)
        self.assertEqual(rows, {5145: "Last row wins.", 2630: ""})
        self.assertEqual(read_tgrt(bytes(sec["TGRT"])), rows)
        self.assertEqual(report["trainer_greetings"], 2)

    def test_tgrt_absent_table_is_an_empty_section(self):
        sec, report = {}, {}
        self.assertEqual(ews.build_trainer_greetings({}, sec, report), {})
        self.assertEqual(read_tgrt(bytes(sec["TGRT"])), {})


if __name__ == "__main__":
    unittest.main()
