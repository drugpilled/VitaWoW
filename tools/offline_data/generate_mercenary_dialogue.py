"""Compile the authored mercenary bank into a checked, allocation-free table."""
from pathlib import Path
import json
import re

ROOT = Path(__file__).resolve().parents[2]
RACES = ['Human', 'Orc', 'Dwarf', 'Night Elf', 'Undead', 'Tauren', 'Gnome', 'Troll']
ALIASES = {'hire.accepted': 'HireAccepted', 'world.new_zone': 'NewZone',
           'world.major_city': 'MajorCity', 'world.inn': 'InnEntered'}

def generate():
    events = []
    for line in (ROOT / 'docs/MERCENARY_TEMPORARY_LINES.txt').read_text(encoding='utf-8').splitlines():
        match = re.match(r'\[([a-z_.]+)\]', line)
        if match:
            events.append((match[1], {}))
        elif events and ':' in line and line.startswith('  '):
            race, text = line.strip().split(':', 1)
            if race in RACES:
                if race in events[-1][1]: raise ValueError('duplicate race line')
                events[-1][1][race] = text.strip()
    assert len(events) == 40 and len({key for key, _ in events}) == 40
    assert all(set(lines) == set(RACES) for _, lines in events)
    names = [ALIASES.get(key, ''.join(part.title() for part in re.split(r'[._]', key))) for key, _ in events]
    out = ['// Generated from docs/MERCENARY_TEMPORARY_LINES.txt. Do not edit by hand.',
           '#pragma once', '#include <cstdint>', 'namespace w3n { namespace offline {',
           'enum class MercenaryLine : uint8_t {', ',\n'.join('    '+name for name in names)+',', '    Count', '};',
           'inline const char* mercenaryLine(MercenaryLine event, uint8_t race) {',
           '    if (race < 1 || race > 8 || event >= MercenaryLine::Count) return nullptr;',
           '    static const char* const lines[][8] = {']
    out += ['        {' + ', '.join(json.dumps(lines[r], ensure_ascii=True) for r in RACES) + '},' for _, lines in events]
    out += ['    };', '    return lines[static_cast<unsigned>(event)][race - 1];', '}', '} }', '']
    (ROOT / 'net/offline/offline_mercenary_dialogue.hpp').write_text('\n'.join(out), encoding='utf-8')
    print('Generated 40 events / 320 race-specific lines.')

if __name__ == '__main__': generate()
