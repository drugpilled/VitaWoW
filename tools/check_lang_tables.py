#!/usr/bin/env python3
"""Language table completeness: every tr("en", "ru") / trFormat("en", "ru", ...) key in
game/source and net, every realm option name/help/value shown through trText (the table in
net/offline/offline_options.cpp), and every
English key registered for trText in the built-in Russian tables (the kExact / kTemplate /
kPrefix / kExactOffline / kTemplateOffline Pair arrays in game/source/ui_style.cpp), must have an entry
in each bundled interface table (data/lang_deDE.txt, lang_esES.txt, lang_frFR.txt, lang_ptBR.txt),
or that language silently falls back to English for the line.

The tables are English<TAB>translation, one per line, with \\n / \\t escapes; lines without a tab
are comments (the loader in ui_style.cpp skips them). Russian is built in (tr's second argument),
so there is no lang_ruRU.txt to check. tr() calls whose first argument is not a string literal
(race/rank/phrase arrays and the like) cannot be extracted here; those keys live in the tables
already, and the identical-key-set check below keeps all four tables carrying them.

Also checked: no duplicate keys (the loader keeps the first), no empty translations, and the
printf specifiers / {BUTTON} placeholders of a translation match its English key.

    python3 tools/check_lang_tables.py [repo-root]
"""
import os
import re
import sys

ROOT = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
TABLES = ("deDE", "esES", "frFR", "ptBR")


def decode_escapes(raw):
    """Contents of a C++ "..." literal -> the string it denotes."""
    out = []
    i = 0
    simple = {'n': '\n', 't': '\t', 'r': '\r', '\\': '\\', '"': '"', "'": "'",
              'a': '\a', 'b': '\b', 'f': '\f', 'v': '\v'}
    while i < len(raw):
        c = raw[i]
        if c != '\\':
            out.append(c)
            i += 1
            continue
        i += 1
        if i >= len(raw):
            out.append('\\')
            break
        e = raw[i]
        if e in '01234567':
            j = i
            while j < len(raw) and j < i + 3 and raw[j] in '01234567':
                j += 1
            out.append(chr(int(raw[i:j], 8)))
            i = j
        elif e == 'x':
            j = i + 1
            while j < len(raw) and raw[j] in '0123456789abcdefABCDEF':
                j += 1
            out.append(chr(int(raw[i + 1:j], 16)))
            i = j
        elif e == 'u':
            out.append(chr(int(raw[i + 1:i + 5], 16)))
            i += 5
        elif e == 'U':
            out.append(chr(int(raw[i + 1:i + 9], 16)))
            i += 9
        elif e == '\n':
            i += 1  # line continuation
        else:
            out.append(simple.get(e, e))
            i += 1
    return ''.join(out)


def tokenize(text):
    """(kind, value, line) tokens; comments dropped, string/char literals decoded."""
    toks = []
    i, n, line = 0, len(text), 1
    while i < n:
        c = text[i]
        if c == '\n':
            line += 1
            i += 1
            continue
        if c in ' \t\r\f\v':
            i += 1
            continue
        if text.startswith('//', i):
            j = text.find('\n', i)
            i = n if j < 0 else j
            continue
        if text.startswith('/*', i):
            j = text.find('*/', i + 2)
            j = n if j < 0 else j + 2
            line += text.count('\n', i, j)
            i = j
            continue
        m = (re.match(r'(?:u8|u|U|L)?R"([^ \t()\\]{0,16})\(', text[i:])
             if c == 'R' or text[i:i + 2] in ('u8', 'uR', 'UR', 'LR') else None)
        if m:  # raw string
            end = ')' + m.group(1) + '"'
            j = text.find(end, i + m.end())
            if j < 0:
                raise ValueError(f'unterminated raw string at line {line}')
            toks.append(('str', text[i + m.end():j], line))
            line += text.count('\n', i, j + len(end))
            i = j + len(end)
            continue
        m = (re.match(r'(?:u8|u|U|L)?"', text[i:])
             if c == '"' or text[i:i + 2] in ('u8', 'u"', 'U"', 'L"') else None)
        if m:
            j = i + m.end()
            buf = []
            while j < n and text[j] != '"':
                if text[j] == '\\':
                    buf.append(text[j:j + 2])
                    j += 2
                else:
                    buf.append(text[j])
                    j += 1
            toks.append(('str', decode_escapes(''.join(buf)), line))
            i = j + 1
            continue
        if c == "'":
            j = i + 1
            j += 2 if j < n and text[j] == '\\' else 1
            if j < n and text[j] == "'":
                toks.append(('char', text[i:j + 1], line))
                i = j + 1
                continue
            toks.append(('punct', c, line))
            i += 1
            continue
        if c.isalpha() or c == '_':
            j = i
            while j < n and (text[j].isalnum() or text[j] == '_'):
                j += 1
            toks.append(('id', text[i:j], line))
            i = j
            continue
        if c.isdigit():
            j = i
            while j < n and (text[j].isalnum() or text[j] in "._'"):
                j += 1
            toks.append(('num', text[i:j], line))
            i = j
            continue
        if text.startswith('::', i):
            toks.append(('punct', '::', line))
            i += 2
            continue
        toks.append(('punct', c, line))
        i += 1
    return toks


def parse_arg(toks, i):
    """One call argument: (literal value or None, index of the ',' or ')' after it)."""
    if i < len(toks) and toks[i][0] == 'str':
        parts = []
        j = i
        while j < len(toks) and toks[j][0] == 'str':  # adjacent-literal concatenation
            parts.append(toks[j][1])
            j += 1
        if j < len(toks) and toks[j][1] in (',', ')'):
            return ''.join(parts), j
    depth = 0
    j = i
    while j < len(toks):
        v = toks[j][1]
        if depth == 0 and v in (',', ')'):
            break
        if v in ('(', '[', '{'):
            depth += 1
        elif v in (')', ']', '}'):
            depth -= 1
        j += 1
    return None, j


def extract_keys():
    """(tr literal keys, trText table keys, per-array trText counts, non-literal tr call count)."""
    tr_keys, nonliteral = {}, 0
    files = []
    for base in ('game/source', 'net'):
        for dp, dn, fn in os.walk(os.path.join(ROOT, base)):
            dn[:] = [d for d in dn if d != 'tests']
            files += [os.path.join(dp, f) for f in sorted(fn)
                      if f.endswith(('.cpp', '.hpp', '.h', '.cc', '.cxx'))]
    for path in files:
        toks = tokenize(open(path, encoding='utf-8').read())
        for idx, (kind, val, line) in enumerate(toks):
            if kind != 'id' or val not in ('tr', 'trFormat'):
                continue
            if idx and toks[idx - 1][1] == '.':
                continue
            if idx + 1 >= len(toks) or toks[idx + 1][1] != '(':
                continue
            en, _ = parse_arg(toks, idx + 2)
            if en is None:
                # the declaration/definition in ui_style (const char* en, ...) is not a call
                if idx + 2 < len(toks) and toks[idx + 2][1] != 'const':
                    nonliteral += 1
                continue
            tr_keys.setdefault(en, (os.path.relpath(path, ROOT), line))
    # trText's built-in Russian tables: the kExact[] / kTemplate[] / kPrefix[] Pair arrays in
    # ui_style.cpp (exact lines, %s templates, and known prefixes), plus the companion-dialogue /
    # offline-server kExactOffline[] / kTemplateOffline[]. Every registered English key
    # must be in the bundled tables too, or that language falls back to English for the line.
    trtext_keys = {}
    trtext_counts = {'kExact': 0, 'kTemplate': 0, 'kPrefix': 0,
                     'kExactOffline': 0, 'kTemplateOffline': 0}
    toks = tokenize(open(os.path.join(ROOT, 'game/source/ui_style.cpp'), encoding='utf-8').read())
    for idx, (kind, val, line) in enumerate(toks):
        if kind == 'id' and val in trtext_counts \
                and idx + 1 < len(toks) and toks[idx + 1][1] == '[':
            depth, i = 0, idx
            while i < len(toks):
                if toks[i][1] == '{':
                    depth += 1
                elif toks[i][1] == '}':
                    depth -= 1
                    if depth == 0:
                        break
                elif (toks[i][0] == 'str' and i + 3 < len(toks) and toks[i + 1][1] == ','
                      and toks[i + 2][0] == 'str' and toks[i + 3][1] in ('}', ',')):
                    trtext_keys.setdefault(toks[i][1], toks[i][2])
                    trtext_counts[val] += 1
                    i += 2
                i += 1
    # Realm rows are shown through trText(realmOptionName/Help/Value(i)): the name and
    # help literals of the offline_options table, plus the value shapes it formats.
    realm_keys = {'On', 'Off', 'Hardcore', 'Casual', '%g h', 'x%g'}
    src = open(os.path.join(ROOT, 'net/offline/offline_options.cpp'), encoding='utf-8').read()
    for m in re.finditer(r'\{"(?:[^"\\]|\\.)*",\s*"((?:[^"\\]|\\.)*)",\s*"((?:[^"\\]|\\.)*)",\s*&', src):
        realm_keys.add(decode_escapes(m.group(1)))
        realm_keys.add(decode_escapes(m.group(2)))
    return tr_keys, trtext_keys, trtext_counts, nonliteral, realm_keys


def unescape(s):
    """The loader's unescape (ui_style.cpp): \\n, \\t, and \\x -> x for anything else."""
    out, i = [], 0
    while i < len(s):
        if s[i] == '\\' and i + 1 < len(s):
            c = s[i + 1]
            out.append('\n' if c == 'n' else '\t' if c == 't' else c)
            i += 2
        else:
            out.append(s[i])
            i += 1
    return ''.join(out)


def esc(s):
    return s.replace('\\', '\\\\').replace('\n', '\\n').replace('\t', '\\t')


def specs(s):
    return re.findall(r'%[#0\- +]*\d*(?:\.\d+)?[a-zA-Z%]', s)


def main():
    tr_keys, trtext_keys, trtext_counts, nonliteral, realm_keys = extract_keys()
    wanted = set(tr_keys) | set(trtext_keys) | realm_keys
    print(f'tr()/trFormat() literal keys: {len(tr_keys)}; realm trText keys: {len(realm_keys)}; '
          f'trText table keys: {len(trtext_keys)} '
          f'({", ".join(f"{name} {count}" for name, count in trtext_counts.items())}); '
          f'union: {len(wanted)}; non-literal tr() calls (array-fed, not extracted): {nonliteral}')
    errors = []
    for name, count in trtext_counts.items():
        if not count:
            errors.append(f'no keys extracted from {name}[] in game/source/ui_style.cpp '
                          f'(array renamed or removed? update extract_keys())')
    key_sets = {}
    for lang in TABLES:
        path = os.path.join(ROOT, 'data', f'lang_{lang}.txt')
        if not os.path.exists(path):
            errors.append(f'{lang}: data/lang_{lang}.txt is missing')
            continue
        table = {}
        for lineno, line in enumerate(open(path, encoding='utf-8').read().splitlines(), 1):
            if '\t' not in line:
                continue  # comment, as the loader treats it
            key, value = line.split('\t', 1)
            key, value = unescape(key), unescape(value)
            if key in table:
                errors.append(f'{lang}:{lineno}: duplicate key {esc(key)!r} (the loader keeps the first)')
            if not value.strip():
                errors.append(f'{lang}:{lineno}: empty translation for {esc(key)!r}')
            if specs(key) != specs(value):
                errors.append(f'{lang}:{lineno}: printf specifiers differ for {esc(key)!r}: {value!r}')
            if sorted(re.findall(r'\{[A-Za-z]+\}', key)) != sorted(re.findall(r'\{[A-Za-z]+\}', value)):
                errors.append(f'{lang}:{lineno}: {{BUTTON}} placeholders differ for {esc(key)!r}: {value!r}')
            table.setdefault(key, value)
        key_sets[lang] = set(table)
        missing = wanted - set(table)
        for key in sorted(missing):
            where = (f'{tr_keys[key][0]}:{tr_keys[key][1]}' if key in tr_keys
                     else 'net/offline/offline_options.cpp realm table' if key in realm_keys
                     else f'ui_style.cpp trText table line {trtext_keys[key]}')
            errors.append(f'{lang}: missing {esc(key)!r} (from {where})')
        print(f'{lang}: {len(table)} entries, {len(wanted & set(table))}/{len(wanted)} required keys, '
              f'{len(missing)} missing')
    langs = [lang for lang in TABLES if lang in key_sets]
    for lang in langs[1:]:
        if key_sets[lang] != key_sets[langs[0]]:
            only_a = sorted(key_sets[langs[0]] - key_sets[lang])
            only_b = sorted(key_sets[lang] - key_sets[langs[0]])
            errors.append(f'{langs[0]} and {lang} key sets differ: '
                          f'only in {langs[0]}: {[esc(k) for k in only_a[:10]]}; '
                          f'only in {lang}: {[esc(k) for k in only_b[:10]]}')
    if errors:
        print(f'\n{len(errors)} problem(s):')
        for e in errors[:100]:
            print(' ', e)
        if len(errors) > 100:
            print(f'  ... and {len(errors) - 100} more')
        return 1
    print('all language tables complete')
    return 0


if __name__ == '__main__':
    sys.exit(main())
