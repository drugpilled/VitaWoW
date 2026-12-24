#!/usr/bin/env python3
"""Tests for localized_text.py (the LTXT pack section) and its exporter wiring.

Synthetic SQL only - no database, no game data:
    python3 tools/offline_data/test_localized_text.py
"""
import os
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import export_offline_data as eod  # noqa: E402
import localized_text as lt  # noqa: E402

DE, FR, ES, RU, PT = 3, 4, 2, 1, 5   # pack language indexes (ui::g_lang)


def dump_tables():
    """A tiny world dump's tables, locales_* included (column names as CMaNGOS)."""
    return {
        "npc_text": [{"ID": 901, "BroadcastTextID0": 900, "Probability0": 1.0}],
        "locales_quest": [{"entry": 7, "Title_loc3": "Koboldlager säubern",
                           "Details_loc3": "Dünne ihre Zahl.", "Title_loc2": "Nettoyer le camp",
                           "Title_loc6": "Limpiar el campamento", "Title_loc7": "Limpiar el campamento (MX)",
                           "Title_loc8": "Зачистка лагеря", "Title_loc1": "코볼트 소탕",
                           "Objectives_loc3": "", "ObjectiveText1_loc3": "Koboldungeziefer erschlagen"}],
        "locales_creature": [{"entry": 6, "name_loc3": "Koboldungeziefer", "subname_loc3": None}],
        "locales_item": [{"entry": 25, "name_loc3": "Abgenutztes Kurzschwert"}],
        "locales_npc_text": [{"entry": 901, "Text0_0_loc3": "Seid gegrüßt.", "Text0_1_loc3": "Seid gegrüßt (f).",
                              "Text1_0_loc3": "Kein Broadcast dafür"}],
        "locales_gameobject": [{"entry": 1234, "name_loc3": "Steckbrief"}],
        "locales_page_text": [{"entry": 42, "Text_loc3": "Deutsche Seite"}],
        "locales_gossip_menu_option": [{"menu_id": 55, "id": 2, "option_text_loc3": "Zeig mir deine Waren",
                                        "box_text_loc3": "Sicher?"}],
        "locales_quest_greeting": [{"entry": 197, "type": 0, "Greeting_loc3": "Grüße, $N."}],
        "locales_broadcast_text": [{"entry": 777, "MaleText_loc3": "Haltet ein!", "FemaleText_loc3": "Haltet ein (f)!"}],
    }


class LocalesTablesTest(unittest.TestCase):
    def collect(self):
        texts = lt.LocalizedTexts()
        present = texts.add_locales_tables(dump_tables())
        texts.resolve_npc_texts(dump_tables())
        return texts, present

    def test_locn_mapping(self):
        texts, present = self.collect()
        self.assertIn("locales_quest", present)
        t = texts.texts
        self.assertEqual(t[(DE, lt.SURFACE_QUEST, 7, lt.F_TITLE)], "Koboldlager säubern")   # _loc3 deDE
        self.assertEqual(t[(FR, lt.SURFACE_QUEST, 7, lt.F_TITLE)], "Nettoyer le camp")      # _loc2 frFR
        self.assertEqual(t[(RU, lt.SURFACE_QUEST, 7, lt.F_TITLE)], "Зачистка лагеря")       # _loc8 ruRU
        # _loc6 esES and _loc7 esMX pack as one Spanish; esES wins
        self.assertEqual(t[(ES, lt.SURFACE_QUEST, 7, lt.F_TITLE)], "Limpiar el campamento")
        # _loc1 koKR: read and counted, not packed (no interface language)
        self.assertEqual(texts.unsupported, {"koKR": 1})
        self.assertFalse(any(k[0] not in lt.LANGUAGES for k in t))

    def test_surfaces_and_fields(self):
        texts, _ = self.collect()
        t = texts.texts
        self.assertEqual(t[(DE, lt.SURFACE_CREATURE, 6, lt.F_NAME)], "Koboldungeziefer")
        self.assertEqual(t[(DE, lt.SURFACE_ITEM, 25, lt.F_NAME)], "Abgenutztes Kurzschwert")
        self.assertEqual(t[(DE, lt.SURFACE_GAMEOBJECT, 1234, lt.F_NAME)], "Steckbrief")
        self.assertEqual(t[(DE, lt.SURFACE_PAGE_TEXT, 42, lt.F_TEXT)], "Deutsche Seite")
        self.assertEqual(t[(DE, lt.SURFACE_QUEST, 7, lt.F_OBJECTIVE0)], "Koboldungeziefer erschlagen")
        # gossip option id is (menu << 32) | option, as offline_core.hpp's locGossipOptionId
        self.assertEqual(t[(DE, lt.SURFACE_GOSSIP_OPTION, (55 << 32) | 2, lt.F_TEXT)], "Zeig mir deine Waren")
        self.assertEqual(t[(DE, lt.SURFACE_GOSSIP_OPTION, (55 << 32) | 2, lt.F_BOX_TEXT)], "Sicher?")
        # quest greeting id is entry | (type << 32)
        self.assertEqual(t[(DE, lt.SURFACE_QUEST_GREETING, 197, lt.F_GREETING)], "Grüße, $N.")
        self.assertEqual(t[(DE, lt.SURFACE_BROADCAST, 777, lt.F_MALE)], "Haltet ein!")

    def test_npc_text_maps_onto_broadcast(self):
        texts, _ = self.collect()
        # locales_npc_text 901 Text0_* -> npc_text 901 BroadcastTextID0 = 900
        self.assertEqual(texts.texts[(DE, lt.SURFACE_BROADCAST, 900, lt.F_MALE)], "Seid gegrüßt.")
        self.assertEqual(texts.texts[(DE, lt.SURFACE_BROADCAST, 900, lt.F_FEMALE)], "Seid gegrüßt (f).")
        # Text1_0 has no BroadcastTextID1: counted and dropped, not packed under a wrong id
        self.assertEqual(texts.npc_unmapped, 1)

    def test_empty_and_null_are_fallback_not_stored(self):
        texts, _ = self.collect()
        self.assertNotIn((DE, lt.SURFACE_QUEST, 7, lt.F_OBJECTIVES), texts.texts)   # ""
        self.assertNotIn((DE, lt.SURFACE_CREATURE, 6, lt.F_SUBNAME), texts.texts)   # NULL

    def test_section_roundtrip(self):
        texts, _ = self.collect()
        self.assertEqual(lt.parse_section(texts.section_bytes()), texts.texts)
        self.assertEqual(lt.parse_section(b"\x02\x00\x00\x00\x00\x00\x00\x00"), {})   # unknown version
        self.assertEqual(lt.parse_section(texts.section_bytes()[:20]), {})             # truncated head

    def test_keep_only_and_coverage(self):
        texts, _ = self.collect()
        dropped = texts.keep_only({lt.SURFACE_QUEST: {7}, lt.SURFACE_CREATURE: {999}})
        self.assertEqual(dropped, 1)   # the creature translation, its entry not in the pack
        lines = texts.coverage({lt.SURFACE_QUEST: {7, 8}})
        self.assertTrue(any("deDE" in line and "quest" in line and "1/2 ids, 50.0%" in line
                            for line in lines), lines)
        self.assertTrue(any("koKR 1" in line for line in lines), lines)


PTBR_SQL = """
-- ptBR quest translations (UPDATE against the locales table, _loc9)
UPDATE `locales_quest` SET `Title_loc9`='Limpeza do Acampamento Kobold',
  `Details_loc9`='Os kobolds foram vistos perto da abadia; é hora de agir.'
  WHERE `entry`=7;
-- item names straight against the English table
UPDATE item_template SET name='Espada Curta Desgastada' WHERE entry=25;
UPDATE `creature_template` SET `name`='Escória Kobold' WHERE `entry`=6;
-- a page, a greeting, a broadcast line, an npc_text line
UPDATE locales_page_text SET Text_loc9='Página em português' WHERE entry=42;
UPDATE quest_greeting SET greeting='Saudações, $N.' WHERE entry=197 AND type=0;
UPDATE broadcast_text SET male_text='Alto lá!' WHERE entry=777;
UPDATE npc_text SET Text0_0='Saudações, viajante.' WHERE ID=901;
-- gossip option (menu + option id in the WHERE)
UPDATE gossip_menu_option SET option_text='Mostre-me suas mercadorias' WHERE menu_id=55 AND id=2;
-- INSERT form, with an escaped quote and a semicolon inside the string
INSERT INTO `locales_item` (`entry`,`description_loc9`) VALUES (25,'Não é ''nova''; serve.');
-- not a translation table: ignored
UPDATE creature SET position_x=1 WHERE guid=3;
"""


class PtbrTest(unittest.TestCase):
    def test_update_styles(self):
        texts = lt.LocalizedTexts()
        with tempfile.TemporaryDirectory() as d:
            os.makedirs(os.path.join(d, "quest"))
            with open(os.path.join(d, "quest", "quest.sql"), "w", encoding="utf-8") as f:
                f.write(PTBR_SQL)
            files, statements = texts.add_translation_dir(d)
        self.assertEqual(files, 1)
        self.assertGreaterEqual(statements, 8)
        texts.resolve_npc_texts(dump_tables())
        t = texts.texts
        self.assertEqual(t[(PT, lt.SURFACE_QUEST, 7, lt.F_TITLE)], "Limpeza do Acampamento Kobold")
        self.assertIn("é hora de agir", t[(PT, lt.SURFACE_QUEST, 7, lt.F_DETAILS)])
        self.assertEqual(t[(PT, lt.SURFACE_ITEM, 25, lt.F_NAME)], "Espada Curta Desgastada")
        self.assertEqual(t[(PT, lt.SURFACE_ITEM, 25, lt.F_DESCRIPTION)], "Não é 'nova'; serve.")
        self.assertEqual(t[(PT, lt.SURFACE_CREATURE, 6, lt.F_NAME)], "Escória Kobold")
        self.assertEqual(t[(PT, lt.SURFACE_PAGE_TEXT, 42, lt.F_TEXT)], "Página em português")
        self.assertEqual(t[(PT, lt.SURFACE_QUEST_GREETING, 197, lt.F_GREETING)], "Saudações, $N.")
        self.assertEqual(t[(PT, lt.SURFACE_BROADCAST, 777, lt.F_MALE)], "Alto lá!")
        self.assertEqual(t[(PT, lt.SURFACE_BROADCAST, 900, lt.F_MALE)], "Saudações, viajante.")
        self.assertEqual(t[(PT, lt.SURFACE_GOSSIP_OPTION, (55 << 32) | 2, lt.F_TEXT)],
                         "Mostre-me suas mercadorias")

    def test_ptbr_overrides_nothing_else(self):
        texts = lt.LocalizedTexts()
        texts.add_locales_tables(dump_tables())
        texts.add_translation_sql(PTBR_SQL)
        texts.resolve_npc_texts(dump_tables())
        self.assertEqual(texts.texts[(DE, lt.SURFACE_QUEST, 7, lt.F_TITLE)], "Koboldlager säubern")
        self.assertEqual(texts.texts[(PT, lt.SURFACE_QUEST, 7, lt.F_TITLE)],
                         "Limpeza do Acampamento Kobold")


class ExporterTest(unittest.TestCase):
    """export_offline_data.build_from_sql over synthetic tables -> pack -> LTXT back out."""

    def tables(self):
        tables = dump_tables()
        tables.update({
            "creature_template": [{"entry": 6, "name": "Kobold Vermin", "display_id1": 41,
                                   "minlevel": 1, "maxlevel": 1, "faction": 32, "minhealth": 55}],
            "creature": [{"id": 6, "map": 0, "position_x": -8949.0, "position_y": -132.0,
                          "position_z": 83.0, "orientation": 3.0, "spawntimesecs": 30}],
            "item_template": [{"entry": 25, "name": "Worn Shortsword", "displayid": 1542}],
            "quest_template": [{"entry": 7, "Title": "Kobold Camp Cleanup", "Details": "Thin them.",
                                "QuestLevel": 2, "ReqCreatureOrGOId1": 6,
                                "ReqCreatureOrGOCount1": 5, "ObjectiveText1": "Kobold Vermin slain"}],
            "creature_questrelation": [{"id": 6, "quest": 7}],
        })
        return tables

    def test_pack_roundtrip(self):
        with tempfile.TemporaryDirectory() as d:
            ptbr = os.path.join(d, "ptBR")
            os.makedirs(ptbr)
            with open(os.path.join(ptbr, "quest.sql"), "w", encoding="utf-8") as f:
                f.write(PTBR_SQL)
            report = {"errors": [], "warn": []}
            sec = eod.build_from_sql(self.tables(), 0, None, report, translations_ptbr=ptbr)
            self.assertIn("LTXT", sec)
            out = os.path.join(d, "offline.w3do")
            eod.write_pack(out, sec, compress=True)
            _version, back = eod.read_pack(out)
        texts = lt.parse_section(back["LTXT"])
        self.assertEqual(texts[(DE, lt.SURFACE_QUEST, 7, lt.F_TITLE)], "Koboldlager säubern")
        self.assertEqual(texts[(PT, lt.SURFACE_QUEST, 7, lt.F_TITLE)], "Limpeza do Acampamento Kobold")
        self.assertEqual(texts[(DE, lt.SURFACE_BROADCAST, 900, lt.F_MALE)], "Seid gegrüßt.")
        # coverage was counted and reported, per language
        self.assertEqual(report["counts"]["localized_strings"], len(texts))
        self.assertTrue(any(line.startswith("LTXT deDE:") for line in report["localized"]),
                        report["localized"])
        self.assertTrue(any(line.startswith("LTXT ptBR:") for line in report["localized"]),
                        report["localized"])

    def test_no_locales_no_section(self):
        tables = self.tables()
        for table in list(tables):
            if table.startswith("locales_"):
                del tables[table]
        report = {"errors": [], "warn": []}
        sec = eod.build_from_sql(tables, 0, None, report)
        self.assertNotIn("LTXT", sec)   # an English-only pack is byte-for-byte the old shape
        self.assertEqual(report["counts"]["localized_strings"], 0)


if __name__ == "__main__":
    unittest.main(verbosity=2)
