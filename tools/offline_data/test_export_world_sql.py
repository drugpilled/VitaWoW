#!/usr/bin/env python3
"""Synthetic-fixture tests for the pack exporter's pet/map tables.

The shipped pack carried no pet_levelstats rows at all (PETL was four bytes) and no demon
petcreateinfo_spell rows, because neither table was in the exporter's WANTED set - a rebuild
from a full dump discarded them. Soul Link's pet aura 25228 likewise shipped as a PAUR row
without its spell definition. These tests pin the parser, the PETL encoding (damage columns
included), the pet-aura wanted set and the shipped-map rules (PvP halls ride with their
continent, battlegrounds never export spawns).

    python3 -m unittest tools.offline_data.test_export_world_sql   (from the repo root)
    python3 tools/offline_data/test_export_world_sql.py
"""
import os
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_world_sql as ews  # noqa: E402

DUMP = (
'CREATE TABLE `pet_levelstats` (\n  `entry` int,\n  `level` int,\n  `health` int,\n  `mana` int,\n  `armor` int,\n  `dmg_min` int,\n  `dmg_max` int,\n  `strength` int,\n  `agility` int,\n  `stamina` int,\n  `intellect` int,\n  `spirit` int,\n);\n'
    "INSERT INTO `pet_levelstats` VALUES (1,60,3000,0,4000,0,0,150,120,180,60,70),(1860,60,4000,2000,5000,90.5,120.5,160,90,200,80,90),(1860,0,1,1,1,1,1,1,1,1,1,1);\n"
    'CREATE TABLE `petcreateinfo_spell` (\n  `entry` int,\n  `spell1` int,\n  `spell2` int,\n  `spell3` int,\n  `spell4` int,\n  `patch_min` int,\n  `patch_max` int,\n);\n'
    "INSERT INTO `petcreateinfo_spell` VALUES (416,3110,6307,7814,4511,0,10);\n"
    'CREATE TABLE `spell_pet_auras` (\n  `spell` int,\n  `pet` int,\n  `aura` int,\n);\n'
    "INSERT INTO `spell_pet_auras` VALUES (19028,0,25228),(19578,0,19579);\n"
)


class ExporterTables(unittest.TestCase):
    def load(self):
        with tempfile.NamedTemporaryFile("w", suffix=".sql", delete=False) as f:
            f.write(DUMP)
            path = f.name
        try:
            return ews.load_dump([path])
        finally:
            os.unlink(path)

    def test_dump_keeps_pet_tables(self):
        tables = self.load()
        self.assertEqual(len(tables.get("pet_levelstats", [])), 3)
        self.assertEqual(len(tables.get("petcreateinfo_spell", [])), 1)
        self.assertIn("pet_levelstats", ews.WANTED)
        self.assertIn("petcreateinfo_spell", ews.WANTED)

    def test_petl_rows_vmangos_spelling_and_damage(self):
        rows = ews.pet_levelstat_rows(self.load())
        # level 0 dropped; sorted by entry/level; damage columns carried
        self.assertEqual(rows, [(1, 60, 3000, 0, 4000, 150, 120, 180, 60, 70, 0.0, 0.0),
                                (1860, 60, 4000, 2000, 5000, 160, 90, 200, 80, 90, 90.5, 120.5)])

    def test_petl_rows_cmangos_spelling(self):
        tables = {"pet_levelstats": [{"creature_entry": "417", "level": "60", "hp": "2500", "mana": "3000",
                                       "armor": "2000", "str": "100", "agi": "110", "sta": "140",
                                       "inte": "170", "spi": "150", "min_dmg": "70", "max_dmg": "95"}]}
        self.assertEqual(ews.pet_levelstat_rows(tables),
                         [(417, 60, 2500, 3000, 2000, 100, 110, 140, 170, 150, 70.0, 95.0)])

    def test_petl_section_layout(self):
        blob = bytes(ews.petl_section(self.load()))
        n = struct.unpack_from("<I", blob)[0]
        self.assertEqual(n, 2)
        self.assertEqual(len(blob), 4 + n * 45)   # u32 entry, u8 level, 8 x u32, 2 x f32
        entry, level = struct.unpack_from("<IB", blob, 4)
        self.assertEqual((entry, level), (1, 60))
        dmg = struct.unpack_from("<ff", blob, 4 + 45 + 37)
        self.assertEqual(dmg, (90.5, 120.5))

    def test_pet_aura_wanted_covers_soul_link_and_every_row(self):
        want = ews.pet_aura_wanted(self.load())
        self.assertIn(25228, want)    # Soul Link's pet aura: the spell definition must be packed
        self.assertIn(19028, want)    # and its talent
        self.assertIn(19579, want)    # every other row's aura too, not just Soul Link
        self.assertNotIn(0, want)

    def test_shipped_maps_halls_ride_along_battlegrounds_never(self):
        report = {"warn": []}
        self.assertEqual(ews.shipped_maps({0, 1}, report), {0, 1, 369, 449, 450})
        self.assertEqual(ews.shipped_maps({0}, report), {0, 369, 449})
        self.assertEqual(ews.shipped_maps({1}, report), {1, 450})
        # asked for explicitly or not, battleground spawns are not exported (no offline game)
        self.assertEqual(ews.shipped_maps({0, 30, 489, 529}, report), {0, 369, 449})
        self.assertEqual(len(report["warn"]), 3)
        # a lone dungeon export gains nothing
        self.assertEqual(ews.shipped_maps({33}, report), {33})


if __name__ == "__main__":
    unittest.main()
