#!/usr/bin/env python3
"""Synthetic-fixture tests for the pack2 exporter batch.

Three remainders, all of the "the shipped pack has no rows" kind, and two of them turned out
to be exporter defects rather than just a stale pack:

* spell-group stack rules / elixir masks (audit F8): spell_group, spell_group_stack_rules and
  spell_elixir were not in WANTED, so a rebuild discarded them and no SPGR section existed.
* broadcast texts: BTSN only covered the script-table texts, silently dropping the sound of
  every BTXT text; and the item scripts' texts (Eranikus whispers 4438-4445, Umi's Yeti
  6327/9055/6314/6301/6306) were in no text set at all.
* the epic quests 2969/7622/7632: pack2 carried their creatures/texts/spells/objects while
  deliberately not admitting the quests (nothing could complete them); pack4 ports the Kindal /
  Eris / Irontree events, so the quests are admitted (event_done + Vartrus in the spawned set).

    python3 tools/offline_data/test_export_world_sql_pack2.py
"""
import os
import struct
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_world_sql as ews  # noqa: E402

DUMP = (
    'CREATE TABLE `spell_group` (\n  `group_id` int,\n  `spell_id` int,\n'
    '  `group_spell_id` int,\n  `build_min` int,\n  `build_max` int,\n);\n'
    # group 10 (exclusive): 139, 774 in group_spell_id order, plus subgroup 11's 6074;
    # group 11 itself has no rule; group 12 (powerful chain): 100 then 200;
    # group 13: a rule but only a missing subgroup and an out-of-build spell;
    # group 14: default rule only. 9999 is for a later build and must not ride along.
    "INSERT INTO `spell_group` VALUES "
    "(10,774,2,0,5875),(10,139,1,0,5875),(10,-11,3,0,5875),(11,6074,1,0,5875),"
    "(12,200,2,0,5875),(12,100,1,0,5875),(13,-99,1,0,5875),(13,9999,2,6000,7000),"
    "(14,300,1,0,5875);\n"
    'CREATE TABLE `spell_group_stack_rules` (\n  `group_id` int,\n  `stack_rule` int,\n  `build` int,\n);\n'
    # group 10: an older exclusive row superseded by a newer one, and a future row ignored;
    # group 12 powerful chain; group 13 exclusive (but no members survive); group 14 default;
    # group 15 does not exist; rule 9 is not a rule.
    "INSERT INTO `spell_group_stack_rules` VALUES "
    "(10,3,4000),(10,1,5875),(10,3,6000),(12,3,5875),(13,1,5875),(14,0,5875),(15,1,5875),(14,9,4000);\n"
    'CREATE TABLE `spell_elixir` (\n  `entry` int,\n  `mask` int,\n  `build_min` int,\n  `build_max` int,\n);\n'
    "INSERT INTO `spell_elixir` VALUES (17626,3,0,5875),(13452,1,0,5875),(18294,16,0,5875),(9999,3,6000,7000);\n"
    'CREATE TABLE `broadcast_text` (\n  `entry` int,\n  `male_text` text,\n  `female_text` text,\n'
    '  `chat_type` int,\n  `language_id` int,\n  `emote_id1` int,\n  `sound_id` int,\n);\n'
    "INSERT INTO `broadcast_text` VALUES (4438,'whisper','',4,0,0,777),(6327,'emote','',2,0,0,0),"
    "(9055,'say','',0,0,0,888);\n"
)


class Pack2Exporter(unittest.TestCase):
    def load(self):
        with tempfile.NamedTemporaryFile("w", suffix=".sql", delete=False) as f:
            f.write(DUMP)
            path = f.name
        try:
            return ews.load_dump([path])
        finally:
            os.unlink(path)

    def test_dump_keeps_spell_group_tables(self):
        tables = self.load()
        self.assertEqual(len(tables.get("spell_group", [])), 9)
        self.assertEqual(len(tables.get("spell_group_stack_rules", [])), 8)
        self.assertEqual(len(tables.get("spell_elixir", [])), 4)
        for table in ("spell_group", "spell_group_stack_rules", "spell_elixir"):
            self.assertIn(table, ews.WANTED)

    def test_spell_group_rows_rules_order_and_subgroups(self):
        members, elixirs = ews.spell_group_rows(self.load())
        self.assertEqual(members, [
            (139, 10, 1, 0),    # exclusive, database order (group_spell_id), subgroup expanded last
            (774, 10, 1, 1),
            (6074, 10, 1, 2),
            (100, 12, 3, 0),    # powerful chain: later order is more powerful
            (200, 12, 3, 1),
        ])                      # no group 13 (missing subgroup / later build), no default group 14
        self.assertEqual(elixirs, [(13452, 1), (17626, 3), (18294, 16)])

    def test_spgr_section_layout(self):
        blob = bytes(ews.spell_group_section(self.load()))
        nm, = struct.unpack_from("<I", blob)
        self.assertEqual(nm, 5)
        spell, group, rule, order = struct.unpack_from("<IIBH", blob, 4)
        self.assertEqual((spell, group, rule, order), (139, 10, 1, 0))
        ne, = struct.unpack_from("<I", blob, 4 + nm * 11)
        self.assertEqual(ne, 3)
        self.assertEqual(len(blob), 4 + nm * 11 + 4 + ne * 5)

    def test_item_script_and_epic_texts_forced(self):
        self.assertTrue(set(range(4438, 4446)) <= ews.ITEM_SCRIPT_TEXTS)   # Eranikus whispers
        self.assertTrue({6327, 9055, 6314, 6301, 6306} <= ews.ITEM_SCRIPT_TEXTS)   # Umi's Yeti
        self.assertTrue({4079, 4080, 4081, 9648, 9728} <= ews.EPIC_EVENT_TEXTS)
        self.assertEqual(ews.EPIC_EVENT_QUESTS, {2969, 7622, 7632})
        self.assertTrue({7997, 14484, 14524, 14525, 14526} <= ews.EPIC_EVENT_CREATURES)
        # pack4: the Kindal / Eris / Irontree events are ported, so the quests are admitted -
        # event_done gains them and Vartrus (14524) joins the spawned set for the ender gate.
        # Pin the source shape, since a full build needs a whole world dump.
        with open(os.path.join(os.path.dirname(os.path.abspath(__file__)),
                               "export_world_sql.py")) as f:
            src = f.read()
        self.assertIn("event_done.update(EPIC_EVENT_QUESTS)", src)
        self.assertIn("spawned.add(14524)", src)

    def test_btsn_covers_btxt_texts_not_only_script_texts(self):
        # build_scripts2's BTSN must union the BTXT set (`have`) with its own script set:
        # pin the source shape, since a full build needs a whole world dump
        with open(os.path.join(os.path.dirname(os.path.abspath(__file__)),
                               "export_world_sql.py")) as f:
            src = f.read()
        btsn = src[src.index('sec["BTSN"]') - 700:src.index('sec["BTSN"]')]
        self.assertIn("entry in texts or entry in have", btsn)


if __name__ == "__main__":
    unittest.main()
