#!/usr/bin/env python3
"""Spell ids the vMaNGOS core and its spell scripts cast by number (CastSpell(..., 22703), HandleShapeshiftBoosts' passives ...):
the pack must carry them or the engine cannot do what the core does. Writes core_script_spells.json (read by export_world_sql.py).
usage: extract_core_spells.py <vmangos-core checkout> <spell_template ids file: one id a line>"""
import json, os, re, sys
src, idsfile = sys.argv[1], sys.argv[2]
ids = {int(x) for x in open(idsfile) if x.strip()}
verbs = re.compile(r'CastSpell|CastCustomSpell|AddAura|ForceCast|HasAura|RemoveAurasDue|CastSpellOn|SpellId|spellId|spell_id|SPELL_[A-Z_]+\s*=|AddSpell|learnSpell|LearnSpell|AddAuraHolder|PeriodicTrigger|TriggerSpell|triggered_spell|\bspell\b.*=\s*\d')
found = set()
for root in (os.path.join(src, "src/game"), os.path.join(src, "src/scripts/spells")):
    for dp, _, fs in os.walk(root):
        for f in fs:
            if not f.endswith((".cpp", ".h")): continue
            for line in open(os.path.join(dp, f), errors="ignore"):
                if line.lstrip().startswith("//") or not verbs.search(line): continue
                for m in re.finditer(r'(?<![\w.])(\d{3,5})(?![\w.])', line):
                    if int(m.group(1)) in ids: found.add(int(m.group(1)))
json.dump(sorted(found), open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "core_script_spells.json"), "w"))
print(len(found), "spells")
