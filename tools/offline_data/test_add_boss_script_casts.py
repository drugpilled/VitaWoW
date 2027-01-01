#!/usr/bin/env python3
"""Tests for add_boss_script_casts.py on the shipped pack (no database needed: the script's `apply` works on pack sections).

* the nine scripts extract_boss_scripts.py re-keyed in PR 427 (plus the two Naxxramas ones) reach their creatures in the pack:
  each target creature has the spell list the exporter would write, minus the spells the engine's own port casts;
* a creature whose script the engine ports completely (boss_arlokk) or whose AI is not the plain one (ward_zumrah: totem) is left alone;
* applying it again changes nothing, and it rebuilds the lists from a pack that lacks them.

    python3 tools/offline_data/test_add_boss_script_casts.py
"""
import json
import os
import struct
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import export_world_sql as ews  # noqa: E402
from export_offline_data import read_pack  # noqa: E402
import add_boss_script_casts as abc  # noqa: E402
from add_spells import spl2_ids  # noqa: E402

PACK = os.path.join(HERE, "..", "..", "data", "offline_ek.w3do")
# creature entry -> script (creature_template.script_name in the vMaNGOS dump)
WANT = {9476: "npc_watchman_doomgrip", 12460: "npc_death_talon", 12461: "npc_death_talon", 14530: "npc_solenor",
        14536: "npc_solenor", 14533: "npc_simone_seductress", 15625: "npc_twilight_corrupter", 15246: "mob_qiraji_mindslayer",
        16164: "spirit_of_naxxramas_ai", 16449: "spirit_of_naxxramas_ai",
        14515: "boss_arlokk", 11483: "npc_reste_mana", 7785: "ward_zumrah"}


class T(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        _, cls.sec = read_pack(PACK)
        cls.boss = json.load(open(os.path.join(HERE, "boss_scripts.json")))
        _, cls.in_pack = spl2_ids(cls.sec["SPL2"])

    def lists(self, sec):
        return abc.parse_cspl(sec["CSPL"]), {r[0]: r for r in abc.parse_cai1(sec["CAI1"])}

    def spells_of(self, lists, lid):
        b = lists[lid]
        n = b[4]
        return [struct.unpack_from("<I", b, 5 + i * 34)[0] for i in range(n)]

    def test_shipped_pack_has_the_lists(self):
        lists, recs = self.lists(self.sec)
        for e, sn in WANT.items():
            hand = ews.HANDPORTED_CASTS.get(sn, ())
            exp = [x[0] for x in self.boss[sn]["spells"][:8] if x[0] in self.in_pack and x[0] not in hand]
            lid = 0x40000000 + e
            if e in (14515, 11483, 7785):   # fully hand-ported, or a totem: no list
                self.assertNotEqual(recs[e][1], lid, e)
                continue
            self.assertEqual(recs[e][1], lid, "creature %d has its script's list" % e)
            self.assertEqual(self.spells_of(lists, lid), exp, e)
            self.assertTrue(exp)

    def test_idempotent_and_rebuilds(self):
        want = dict(WANT)
        sec = dict(self.sec)
        self.assertEqual(abc.apply(sec, want, self.boss) and sec["CSPL"], self.sec["CSPL"])   # (already there: same bytes)
        self.assertEqual(sec["CAI1"], self.sec["CAI1"])
        # strip the patch from a copy, then patch it back
        cai = bytearray(self.sec["CAI1"])
        for e, sl, ai, p, end in abc.parse_cai1(cai):
            if e in WANT and sl == 0x40000000 + e:
                struct.pack_into("<I", cai, p + 4, 0)
        lists = abc.parse_cspl(self.sec["CSPL"])
        for e in WANT:
            lists.pop(0x40000000 + e, None)
        cb = abc.Bin(); cb.u32(len(lists))
        for lid in sorted(lists):
            cb.b += lists[lid]
        bare = dict(self.sec); bare["CAI1"] = bytes(cai); bare["CSPL"] = bytes(cb.b)
        done = abc.apply(bare, want, self.boss)
        self.assertEqual(sorted(x[0] for x in done), [9476, 12460, 12461, 14530, 14533, 14536, 15246, 15625, 16164, 16449])
        self.assertEqual(bare["CSPL"], self.sec["CSPL"])
        self.assertEqual(bare["CAI1"], self.sec["CAI1"])
        again = dict(bare)
        abc.apply(again, want, self.boss)
        self.assertEqual(again["CSPL"], bare["CSPL"])
        self.assertEqual(again["CAI1"], bare["CAI1"])


if __name__ == "__main__":
    unittest.main()
