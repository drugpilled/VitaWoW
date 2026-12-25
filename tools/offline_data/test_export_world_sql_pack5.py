#!/usr/bin/env python3
"""Synthetic-fixture tests for the pack5 exporter batch (remaining pack absences).

Three remainders, each an exporter defect rather than just a stale pack:

* ZF Wards of Zum'rah (audit D2): the ward is not spawned, Zum'rah summons it with spell 11086 -
  SPELL_EFFECT_SUMMON_TOTEM (74), the slotless totem. 74 (and 73 SUMMON_POSSESSED, the Eye of
  Kilrogg) were missing from the summon-effect sets, so those creature templates never reached
  the pack; the runtime also never dispatched effect 74.
* P1 pet talents: PTRN dropped skill_line_ability rows at 0 training points, so petCanLearn
  read a family-only 0-TP spell as learnable by every pet; and the PTRN writer capped a spell's
  skill lines at 16, truncating a general ability's nineteen (Growl lost owl/wind-serpent/270).
* T5 gameobject types: the spellcaster (22) was omitted from GO_TYPES although the runtime
  handles it end to end, so spawned spellcasters (Portal to Inner Maraudon 178404) never
  appeared and their spell was not wanted either. The other omitted types stay out on purpose
  (see the GO_TYPES comment in export_world_sql.py).

    python3 tools/offline_data/test_export_world_sql_pack5.py
"""
import os
import struct
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_world_sql as ews  # noqa: E402


def sla(sid, skill, tp, build=5875):
    return {"spell_id": sid, "skill_id": skill, "req_train_points": tp, "build": build}


class Pack5Exporter(unittest.TestCase):
    def test_summon_effects_carry_ward_and_eye_templates(self):
        self.assertIn(74, ews.SUMMON_EFFECTS)    # SUMMON_TOTEM: Ward of Zum'rah 7785 via 11086
        self.assertIn(73, ews.SUMMON_EFFECTS)    # SUMMON_POSSESSED: Eye of Kilrogg 4277
        for eff in (28, 41, 42, 56, 87, 88, 89, 90, 97, 112):
            self.assertIn(eff, ews.SUMMON_EFFECTS)
        # no creature template named: summon player, EffectUnused upstream, revive own pet
        for eff in (85, 93, 109):
            self.assertNotIn(eff, ews.SUMMON_EFFECTS)

    def test_go_types_admit_spellcaster_only_of_the_omitted(self):
        self.assertIn(22, ews.GO_TYPES)          # spellcaster: runtime case 22 handles it
        # documented bundle/runtime items, not format-compatible admissions
        for typ in (4, 12, 14, 15, 16, 17, 21, 24, 26, 27, 28, 29, 30):
            self.assertNotIn(typ, ews.GO_TYPES)

    def test_ptrn_keeps_zero_tp_pet_line_rows(self):
        tables = {"skill_line_ability": [
            sla(100, 209, 0),        # cat-only, free: the row that used to vanish
            sla(100, 270, 0),        # ...and its general line
            sla(200, 208, 0),        # wolf-only free, then a priced row for the same spell:
            sla(200, 208, 15),       # the cost is the max, not the first row seen
            sla(300, 43, 0),         # a non-pet line at 0 points stays out (not PTRN's business)
            sla(400, 209, 0, build=6000),   # later build stays out
            sla(500, 43, 25),        # priced rows ride along as before, pet line or not
            sla(600, 209, 10),       # spell not in the dump's spell table stays out
        ]}
        rows = ews.pet_tp_rows(tables, {100: {}, 200: {}, 300: {}, 400: {}, 500: {}})
        self.assertEqual(rows[100], [0, {209, 270}])
        self.assertEqual(rows[200], [15, {208}])
        self.assertEqual(rows[500], [25, {43}])
        self.assertNotIn(300, rows)
        self.assertNotIn(400, rows)
        self.assertNotIn(600, rows)

    def test_ptrn_section_writes_every_skill_line(self):
        lines = sorted(ews.PET_SKILL_LINES)
        self.assertEqual(len(lines), 19)         # seventeen families + 231 + 270
        blob = bytes(ews.ptrn_section({2649: [1, set(lines)], 100: [0, {209}]}, {900: 2649}))
        n, = struct.unpack_from("<I", blob)
        self.assertEqual(n, 2)
        off = 4
        seen = {}
        for _ in range(n):
            sid, tp, k = struct.unpack_from("<IHB", blob, off)
            off += 7
            seen[sid] = (tp, [struct.unpack_from("<H", blob, off + 2 * i)[0] for i in range(k)])
            off += 2 * k
        self.assertEqual(seen[2649], (1, lines))   # no 16-line truncation: owl 655, wind serpent 656, 270 present
        self.assertEqual(seen[100], (0, [209]))
        nt, teach, learned = struct.unpack_from("<III", blob, off)
        self.assertEqual((nt, teach, learned), (1, 900, 2649))
        self.assertEqual(off + 12, len(blob))


if __name__ == "__main__":
    unittest.main()
