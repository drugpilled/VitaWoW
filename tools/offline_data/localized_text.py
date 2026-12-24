#!/usr/bin/env python3
"""localized_text.py - the LTXT pack section: offline world texts in other languages.

The English strings stay where they always were (CREA/ITEM/QST3/GOSP/PGTX/BTXT ...).
LTXT carries only the translations, keyed by (language, surface, id, field) - the
LocSurface/LocField design in net/offline/offline_core.hpp, which the offline server
serves with per-entry English fallback. A pack without LTXT - every pack shipped
before this - loads exactly as before, and a reader that does not know LTXT skips
it like any unknown section.

Languages in the pack are the client's ui language indexes (0 en, 1 ru, 2 es,
3 de, 4 fr, 5 pt). The database's locales_* tables name theirs by the MaNGOS
locale index, the N in ``<field>_locN`` (the client DBC language order:
0 enUS/enGB, 1 koKR, 2 frFR, 3 deDE, 4 zhCN, 5 zhTW, 6 esES, 7 esMX, 8 ruRU):

    _loc8 ruRU -> 1    _loc6 esES / _loc7 esMX -> 2 (one Spanish; esES wins)
    _loc3 deDE -> 3    _loc2 frFR -> 4           ptBR translations -> 5
    _loc1 koKR, _loc4 zhCN, _loc5 zhTW are read and counted in the coverage
    report but not packed: the client has no interface language for them.

Sources, in increasing priority (later wins for the same key):
  * locales_* tables of the world dump (locales_quest, locales_creature,
    locales_item, locales_npc_text, locales_gameobject, locales_page_text,
    locales_gossip_menu_option, locales_quest_greeting, locales_broadcast_text),
    read wherever the dump has them. locales_npc_text rows are mapped through
    the English npc_text row's BroadcastTextID<slot> onto the broadcast text
    they translate (that is what the runtime serves); without the npc_text
    table they cannot be mapped and are counted and dropped.
  * a directory of ptBR translation SQL (--translations-ptbr DIR): UPDATE-style
    files (sql/translations/ptBR in the database repos), either against the
    locales_* tables (``UPDATE locales_quest SET Title_loc9='...' WHERE
    entry=7``) or straight against the English tables (``UPDATE quest_template
    SET Title='...' WHERE entry=7``). INSERT ... VALUES into locales_* is read
    too. Everything in that directory counts as ptBR whatever _locN suffix it
    uses, because 1.12 schemas have no agreed slot for Portuguese.

LTXT section format (little-endian, version 1):
    u32 version (1), u32 count
    count x { u8 language, u8 surface, u8 field, u8 reserved (0),
              u64 id, u16 byte length, UTF-8 bytes }
Records are sorted by (language, surface, id, field). Ids are the base table's
own id; a gossip option's id is (menu_id << 32) | option id and a quest
greeting's is entry | (type << 32), as in offline_core.hpp. Strings are capped
at 4000 bytes (the pack's long-string limit), cut on a UTF-8 boundary. Empty
strings are not stored: a missing translation falls back to English, exactly
as a MaNGOS server falls back for an empty _locN.
"""
import os
import re
import struct

LTXT_VERSION = 1
MAX_TEXT_BYTES = 4000

# pack language index -> locale code (ui::g_lang order; 0 = English, never stored)
LANGUAGES = {1: "ruRU", 2: "esES", 3: "deDE", 4: "frFR", 5: "ptBR"}
PTBR = 5
# database _locN suffix -> pack language (None: read + counted, not packed)
LOCN_TO_LANGUAGE = {1: None, 2: 4, 3: 3, 4: None, 5: None, 6: 2, 7: 2, 8: 1}
LOCN_CODES = {1: "koKR", 2: "frFR", 3: "deDE", 4: "zhCN", 5: "zhTW",
              6: "esES", 7: "esMX", 8: "ruRU"}

# surfaces: offline_core.hpp LocSurface (never renumber, only append)
SURFACE_QUEST = 1
SURFACE_CREATURE = 2
SURFACE_ITEM = 3
SURFACE_GOSSIP_OPTION = 4
SURFACE_BROADCAST = 5
SURFACE_PAGE_TEXT = 6
SURFACE_GAMEOBJECT = 7
SURFACE_QUEST_GREETING = 8
SURFACE_NAMES = {SURFACE_QUEST: "quest", SURFACE_CREATURE: "creature", SURFACE_ITEM: "item",
                 SURFACE_GOSSIP_OPTION: "gossip_option", SURFACE_BROADCAST: "broadcast_text",
                 SURFACE_PAGE_TEXT: "page_text", SURFACE_GAMEOBJECT: "gameobject",
                 SURFACE_QUEST_GREETING: "quest_greeting"}

# fields: offline_core.hpp LocField; per surface, field -> database column base
# names (the _locN suffix is added for locales_* tables; the plain name is what
# an UPDATE against the English table sets).
F_NAME, F_SUBNAME, F_DESCRIPTION = 1, 2, 3
F_TITLE, F_DETAILS, F_OBJECTIVES, F_REQUEST, F_REWARD, F_END, F_COMPLETION = 4, 5, 6, 7, 8, 9, 10
F_OBJECTIVE0, F_TEXT, F_BOX_TEXT, F_MALE, F_FEMALE, F_GREETING = 11, 15, 16, 17, 18, 19
FIELDS = {
    SURFACE_QUEST: {F_TITLE: ("Title",), F_DETAILS: ("Details",), F_OBJECTIVES: ("Objectives",),
                    F_REWARD: ("OfferRewardText",), F_REQUEST: ("RequestItemsText",),
                    F_END: ("EndText",), F_COMPLETION: ("CompletionText",),
                    F_OBJECTIVE0: ("ObjectiveText1",), F_OBJECTIVE0 + 1: ("ObjectiveText2",),
                    F_OBJECTIVE0 + 2: ("ObjectiveText3",), F_OBJECTIVE0 + 3: ("ObjectiveText4",)},
    SURFACE_CREATURE: {F_NAME: ("name", "Name"), F_SUBNAME: ("subname", "SubName")},
    SURFACE_ITEM: {F_NAME: ("name", "Name"), F_DESCRIPTION: ("description", "Description")},
    SURFACE_GOSSIP_OPTION: {F_TEXT: ("option_text", "OptionText"), F_BOX_TEXT: ("box_text", "BoxText")},
    SURFACE_BROADCAST: {F_MALE: ("MaleText", "male_text"), F_FEMALE: ("FemaleText", "female_text")},
    SURFACE_PAGE_TEXT: {F_TEXT: ("Text", "text")},
    SURFACE_GAMEOBJECT: {F_NAME: ("name", "Name")},
    SURFACE_QUEST_GREETING: {F_GREETING: ("Greeting", "greeting")},
}
# npc_text has no surface of its own: Text<slot>_<gender> translates the
# broadcast text npc_text.BroadcastTextID<slot> points at (gender 0 male, 1 female)
NPC_TEXT_COLUMNS = {f"text{slot}_{gender}": (slot, gender)
                    for slot in range(8) for gender in range(2)}

# database table -> (surface, id columns, sub-id columns); surface None = npc_text.
# The locales_* name and the English table's name both map to the same surface.
TABLES = {
    "locales_quest": (SURFACE_QUEST, ("entry", "ID", "id"), ()),
    "quest_template": (SURFACE_QUEST, ("entry", "ID", "id"), ()),
    "locales_creature": (SURFACE_CREATURE, ("entry", "ID", "id"), ()),
    "creature_template": (SURFACE_CREATURE, ("entry", "Entry", "id"), ()),
    "locales_item": (SURFACE_ITEM, ("entry", "ID", "id"), ()),
    "item_template": (SURFACE_ITEM, ("entry", "Entry", "id"), ()),
    "locales_npc_text": (None, ("entry", "ID", "id"), ()),
    "npc_text": (None, ("ID", "entry", "id"), ()),
    "locales_gameobject": (SURFACE_GAMEOBJECT, ("entry", "ID", "id"), ()),
    "gameobject_template": (SURFACE_GAMEOBJECT, ("entry", "Entry", "id"), ()),
    "locales_page_text": (SURFACE_PAGE_TEXT, ("entry", "ID", "id"), ()),
    "page_text": (SURFACE_PAGE_TEXT, ("entry", "ID", "id"), ()),
    "locales_gossip_menu_option": (SURFACE_GOSSIP_OPTION, ("menu_id",), ("id",)),
    "gossip_menu_option": (SURFACE_GOSSIP_OPTION, ("menu_id",), ("id",)),
    "locales_quest_greeting": (SURFACE_QUEST_GREETING, ("entry", "ID", "id"), ("type", "Type")),
    "quest_greeting": (SURFACE_QUEST_GREETING, ("entry", "ID", "id"), ("type", "Type")),
    "locales_broadcast_text": (SURFACE_BROADCAST, ("entry", "ID", "id"), ()),
    "broadcast_text": (SURFACE_BROADCAST, ("entry", "ID", "id"), ()),
}
LOCALES_TABLES = tuple(t for t in TABLES if t.startswith("locales_"))

_LOC_SUFFIX = re.compile(r"_loc(\d+)$", re.I)


def _int(v, default=0):
    try:
        return int(float(v))
    except (TypeError, ValueError):
        return default


def _clean(text):
    """A stored translation, or None: empty/blank means 'fall back to English'."""
    if text is None:
        return None
    text = str(text)
    return text if text.strip() else None


def _row_value(row, names):
    lowered = {str(k).lower(): v for k, v in row.items()}
    for n in names:
        if n.lower() in lowered and lowered[n.lower()] is not None:
            return lowered[n.lower()]
    return None


class LocalizedTexts:
    """(language, surface, id, field) -> text, with coverage counts.
    id is the pack's u64 id (gossip: menu<<32|option; greeting: entry|type<<32)."""

    def __init__(self):
        self.texts = {}
        self.sources = {}        # language -> {source label: strings taken from it}
        self.unsupported = {}    # _locN code -> strings read but not packed (koKR/zhCN/zhTW)
        self.npc_pending = []    # (language, npc_text id, slot, gender, text, source)
        self.npc_unmapped = 0    # npc_text translations no BroadcastTextID could be found for

    def put(self, language, surface, entry, field, text, source=""):
        text = _clean(text)
        entry = _int(entry)
        if text is None or not entry or language not in LANGUAGES:
            return False
        self.texts[(language, surface, entry, field)] = text
        if source:
            per = self.sources.setdefault(language, {})
            per[source] = per.get(source, 0) + 1
        return True

    def put_npc_text(self, language, npc_id, slot, gender, text, source=""):
        text = _clean(text)
        if text is None or not _int(npc_id) or language not in LANGUAGES:
            return False
        self.npc_pending.append((language, _int(npc_id), slot, gender, text, source))
        return True

    def resolve_npc_texts(self, tables):
        """Map pending npc_text translations onto the broadcast texts they
        translate, through the English npc_text table. Call once every source
        is in; whatever cannot be mapped is counted and dropped."""
        by_id = {}
        for row in tables.get("npc_text", []):
            by_id[_int(_row_value(row, ("ID", "entry", "id")))] = row
        for language, npc_id, slot, gender, text, source in self.npc_pending:
            row = by_id.get(npc_id)
            broadcast = _int(_row_value(row, (f"BroadcastTextID{slot}",))) if row else 0
            if not broadcast or not self.put(language, SURFACE_BROADCAST, broadcast,
                                             F_FEMALE if gender else F_MALE, text, source=source):
                self.npc_unmapped += 1
        self.npc_pending = []

    def __len__(self):
        return len(self.texts)

    # ---- locales_* tables of a world dump ---------------------------------
    def add_locales_tables(self, tables):
        """tables: {table name: [row dict]} as the exporters load a dump.
        Returns the locales_* tables that were present (even if empty)."""
        present = []
        for table in LOCALES_TABLES:
            rows = tables.get(table)
            if rows is None:
                continue
            present.append(table)
            surface, id_cols, sub_cols = TABLES[table]
            base_field = {}
            if surface is not None:
                for field, bases in FIELDS[surface].items():
                    for base in bases:
                        base_field[base.lower()] = field
            for row in rows:
                entry = _int(_row_value(row, id_cols))
                sub = _int(_row_value(row, sub_cols)) if sub_cols else 0
                packed_id = (entry << 32 | sub) if surface == SURFACE_GOSSIP_OPTION else \
                    (entry | sub << 32) if surface == SURFACE_QUEST_GREETING else entry
                # _loc7 (esMX) before _loc6 (esES): both pack as Spanish, esES wins
                cols = sorted(row.items(), key=lambda kv: 0 if str(kv[0]).lower().endswith("_loc7") else 1)
                for col, value in cols:
                    m = _LOC_SUFFIX.search(str(col))
                    if not m or _clean(value) is None:
                        continue
                    locn = int(m.group(1))
                    base = str(col)[:m.start()].lower()
                    language = LOCN_TO_LANGUAGE.get(locn)
                    if language is None:
                        if locn in LOCN_CODES:
                            code = LOCN_CODES[locn]
                            self.unsupported[code] = self.unsupported.get(code, 0) + 1
                        continue
                    if surface is None:   # locales_npc_text
                        slot_gender = NPC_TEXT_COLUMNS.get(base)
                        if slot_gender:
                            self.put_npc_text(language, entry, slot_gender[0], slot_gender[1],
                                              value, source=table)
                        continue
                    field = base_field.get(base)
                    if field is not None:
                        self.put(language, surface, packed_id, field, value, source=table)
        return present

    # ---- ptBR translation SQL ---------------------------------------------
    def add_translation_dir(self, directory, language=PTBR):
        """Read every .sql file under directory (recursively) as translations
        into `language`. Returns (files read, statements understood)."""
        files, statements = 0, 0
        for root, _dirs, names in os.walk(directory):
            for name in sorted(names):
                if not name.lower().endswith(".sql"):
                    continue
                files += 1
                with open(os.path.join(root, name), encoding="utf-8", errors="replace") as f:
                    statements += self.add_translation_sql(f.read(), language, source=name)
        return files, statements

    def add_translation_sql(self, sql, language=PTBR, source=""):
        count = 0
        for statement in _split_statements(sql):
            if _apply_update(self, statement, language, source):
                count += 1
            elif _apply_insert(self, statement, language, source):
                count += 1
        return count

    # ---- filtering / coverage / packing ------------------------------------
    def keep_only(self, keep):
        """Drop translations for ids the pack does not carry. keep maps a
        surface to the set of ids in the pack; a surface absent from keep (or
        mapped to None) is kept whole. Returns how many were dropped."""
        if not keep:
            return 0
        before = len(self.texts)
        def base_id(key):   # the id the pack's own sections carry
            return (key[2] >> 32) if key[1] == SURFACE_GOSSIP_OPTION else (key[2] & 0xFFFFFFFF)
        self.texts = {k: v for k, v in self.texts.items()
                      if keep.get(k[1]) is None or base_id(k) in keep[k[1]]}
        return before - len(self.texts)

    def coverage(self, keep=None):
        """Human-readable coverage lines: per language, strings per surface and
        (where keep gives the pack's ids) how many of those ids have at least
        one translated field. This is what the exporter prints and reports."""
        lines = []
        for language in sorted(LANGUAGES):
            mine = [k for k in self.texts if k[0] == language]
            if not mine:
                continue
            parts = []
            for surface in sorted(SURFACE_NAMES):
                keys = [k for k in mine if k[1] == surface]
                if not keys:
                    continue
                part = f"{SURFACE_NAMES[surface]} {len(keys)}"
                ids = keep.get(surface) if keep else None
                if ids:
                    covered = len({(k[2] >> 32) if surface == SURFACE_GOSSIP_OPTION
                                   else (k[2] & 0xFFFFFFFF) for k in keys} & set(ids))
                    part += f" ({covered}/{len(ids)} ids, {100.0 * covered / len(ids):.1f}%)"
                parts.append(part)
            src = self.sources.get(language, {})
            src_txt = ", ".join(f"{s}: {n}" for s, n in sorted(src.items()))
            lines.append(f"LTXT {LANGUAGES[language]}: {len(mine)} strings - "
                         + "; ".join(parts) + (f"  [from {src_txt}]" if src_txt else ""))
        if not lines:
            lines.append("LTXT: no localized texts (no locales_* tables, no --translations-ptbr); "
                         "offline texts stay English")
        if self.unsupported:
            lines.append("LTXT: read but not packed (no interface language): " +
                         ", ".join(f"{c} {n}" for c, n in sorted(self.unsupported.items())))
        if self.npc_unmapped:
            lines.append(f"LTXT: {self.npc_unmapped} npc_text translations dropped "
                         "(no npc_text BroadcastTextID to map them onto)")
        return lines

    def section_bytes(self):
        out = bytearray(struct.pack("<II", LTXT_VERSION, len(self.texts)))
        for (language, surface, entry, field), text in sorted(self.texts.items()):
            raw = text.encode("utf-8")[:MAX_TEXT_BYTES]
            raw = raw.decode("utf-8", "ignore").encode("utf-8")   # cut on a boundary
            out += struct.pack("<BBBBQH", language, surface, field, 0, entry, len(raw))
            out += raw
        return bytes(out)


def parse_section(body):
    """LTXT bytes -> {(language, surface, id, field): text}.
    The Python mirror of the C++ loader, for tests and --verify."""
    if len(body) < 8:
        return {}
    version, count = struct.unpack_from("<II", body, 0)
    if version != LTXT_VERSION:
        return {}
    out, pos = {}, 8
    for _ in range(count):
        if pos + 14 > len(body):
            break
        language, surface, field, _reserved, entry, size = \
            struct.unpack_from("<BBBBQH", body, pos)
        pos += 14
        if pos + size > len(body):
            break
        text = body[pos:pos + size].decode("utf-8", "replace")
        pos += size
        if text.strip():
            out[(language, surface, entry, field)] = text
    return out


# --------------------------------------------------------------------------- SQL reading
def _split_statements(sql):
    """Split on ';' outside strings and comments (MySQL escapes honoured)."""
    out, buf, i, n = [], [], 0, len(sql)
    while i < n:
        ch = sql[i]
        if ch == "'":
            j = i + 1
            while j < n:
                if sql[j] == "\\":
                    j += 2
                    continue
                if sql[j] == "'":
                    if j + 1 < n and sql[j + 1] == "'":
                        j += 2
                        continue
                    break
                j += 1
            buf.append(sql[i:j + 1])
            i = j + 1
            continue
        if sql.startswith("--", i) or ch == "#":
            j = sql.find("\n", i)
            i = n if j < 0 else j
            continue
        if sql.startswith("/*", i):
            j = sql.find("*/", i + 2)
            i = n if j < 0 else j + 2
            continue
        if ch == ";":
            out.append("".join(buf))
            buf = []
            i += 1
            continue
        buf.append(ch)
        i += 1
    if "".join(buf).strip():
        out.append("".join(buf))
    return out


def _sql_string(token):
    """A quoted MySQL string literal -> its text; None for NULL / non-strings."""
    token = token.strip()
    if len(token) < 2 or token[0] != "'" or token[-1] != "'":
        return None
    body, out, i = token[1:-1], [], 0
    escapes = {"n": "\n", "r": "\r", "t": "\t", "0": "\0", "b": "\b", "Z": "\x1a"}
    while i < len(body):
        ch = body[i]
        if ch == "\\" and i + 1 < len(body):
            out.append(escapes.get(body[i + 1], body[i + 1]))
            i += 2
        elif ch == "'" and i + 1 < len(body) and body[i + 1] == "'":
            out.append("'")
            i += 2
        else:
            out.append(ch)
            i += 1
    return "".join(out)


def _split_top(text, sep=","):
    """Split on sep outside strings and parentheses."""
    parts, buf, i, n, depth = [], [], 0, len(text), 0
    while i < n:
        ch = text[i]
        if ch == "'":
            j = i + 1
            while j < n:
                if text[j] == "\\":
                    j += 2
                    continue
                if text[j] == "'":
                    if j + 1 < n and text[j + 1] == "'":
                        j += 2
                        continue
                    break
                j += 1
            buf.append(text[i:j + 1])
            i = j + 1
            continue
        if ch == "(":
            depth += 1
        elif ch == ")":
            depth -= 1
        elif ch == sep and depth == 0:
            parts.append("".join(buf))
            buf = []
            i += 1
            continue
        buf.append(ch)
        i += 1
    parts.append("".join(buf))
    return parts


def _field_for_column(surface, column):
    """Column name (plain, or with any _locN suffix) -> field id, or None.
    For npc_text (surface None) the (slot, gender) pair instead."""
    base = _LOC_SUFFIX.sub("", column.strip().strip("`")).lower()
    if surface is None:
        return NPC_TEXT_COLUMNS.get(base)
    for field, bases in FIELDS[surface].items():
        if base in (b.lower() for b in bases):
            return field
    return None


_UPDATE_RE = re.compile(r"^\s*UPDATE\s+(?:IGNORE\s+)?`?(\w+)`?\s+SET\s+(.*?)(?:\s+WHERE\s+(.*))?$",
                        re.S | re.I)
_ASSIGN_RE = re.compile(r"^\s*`?(\w+)`?\s*=\s*(.*)$", re.S)
_WHERE_NUM_RE = re.compile(r"`?(\w+)`?\s*=\s*(-?\d+)")


def _apply_update(texts, statement, language, source):
    m = _UPDATE_RE.match(statement)
    if not m:
        return False
    table = m.group(1).lower()
    if table not in TABLES:
        return False
    surface, id_cols, sub_cols = TABLES[table]
    where = {c.lower(): int(v) for c, v in _WHERE_NUM_RE.findall(m.group(3) or "")}
    entry = next((where[c.lower()] for c in id_cols if c.lower() in where), 0)
    sub = next((where[c.lower()] for c in sub_cols if c.lower() in where), 0)
    if not entry:
        return False
    packed_id = (entry << 32 | sub) if surface == SURFACE_GOSSIP_OPTION else \
        (entry | sub << 32) if surface == SURFACE_QUEST_GREETING else entry
    took = False
    for assignment in _split_top(m.group(2)):
        a = _ASSIGN_RE.match(assignment)
        if not a:
            continue
        field = _field_for_column(surface, a.group(1))
        if field is None:
            continue
        value = _sql_string(a.group(2))
        if value is None:
            continue
        if surface is None:
            took = texts.put_npc_text(language, entry, field[0], field[1], value, source=source) or took
        else:
            took = texts.put(language, surface, packed_id, field, value, source=source) or took
    return took


_INSERT_RE = re.compile(r"^\s*(?:INSERT|REPLACE)\s+(?:IGNORE\s+)?INTO\s+`?(\w+)`?\s*\(([^)]*)\)\s*VALUES\s*(.*)$",
                        re.S | re.I)


def _apply_insert(texts, statement, language, source):
    m = _INSERT_RE.match(statement)
    if not m or m.group(1).lower() not in TABLES:
        return False
    surface, id_cols, sub_cols = TABLES[m.group(1).lower()]
    cols = [c.strip().strip("`") for c in m.group(2).split(",")]
    # VALUES (...) , (...) [ON DUPLICATE KEY UPDATE ...]: keep the tuples only
    body = re.split(r"\bON\s+DUPLICATE\b", m.group(3), flags=re.I)[0]
    took = False
    for tup in _split_top(body):
        tup = tup.strip()
        if not (tup.startswith("(") and tup.endswith(")")):
            continue
        values = [_sql_string(v) if v.strip().startswith("'") else
                  (None if v.strip().upper() == "NULL" else _int(v.strip(), None))
                  for v in _split_top(tup[1:-1])]
        if len(values) != len(cols):
            continue
        row = dict(zip(cols, values))
        entry = _int(_row_value(row, id_cols))
        sub = _int(_row_value(row, sub_cols)) if sub_cols else 0
        packed_id = (entry << 32 | sub) if surface == SURFACE_GOSSIP_OPTION else \
            (entry | sub << 32) if surface == SURFACE_QUEST_GREETING else entry
        for col, value in row.items():
            field = _field_for_column(surface, col)
            if field is None or not isinstance(value, str):
                continue
            if surface is None:
                took = texts.put_npc_text(language, entry, field[0], field[1], value, source=source) or took
            else:
                took = texts.put(language, surface, packed_id, field, value, source=source) or took
    return took
