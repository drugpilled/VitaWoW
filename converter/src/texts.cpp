// Text tables for the 3DS client (UI stages 4/6), next to spells.txt / factions.txt:
//   talents.txt  "B tab classMask order name" per TalentTab.dbc row, "T id tab row col reqTalent reqRank rank1..5"
//                per Talent.dbc row (1.12: ID, TabID, Row, Column, RankID[5] 4-8, PrereqTalent[3] 9-11,
//                PrereqRank[3] 12-14; TalentTab: ID, Name[8] 1-8, flags 9, icon 10, race mask 11, class mask 12,
//                pet mask 13, order 14, background 15)
//   taxi.txt     "N id map x y z name" per TaxiNodes.dbc row (ID, map, X, Y, Z, Name[8] 5-12) and
//                "P from to cost pathId" per TaxiPath.dbc row (ID, from, to, cost; the id last, so an older
//                build reading a newer file ignores it and a newer build reading an older file falls back
//                to matching a leg's path by its ends)
#include "conv.h"
#include "../../common/w3d_transport_periods.h"

#include <cmath>
#include <algorithm>
#include <cctype>
#include <set>

namespace w3d {

namespace {
std::string clean(std::string s) {
    for (char& c : s) if (c == '\t' || c == '\n' || c == '\r') c = ' ';
    return s;
}
std::string firstLocale(const DbcTable& t, uint32_t r, uint32_t c0, uint32_t c1) {
    // 7.14: the selected language's column, else the first translated column (the DBC may lack it).
    return clean(t.loc(r, c0, c1 > c0 ? c1 - c0 : 0));
}
// Does a UTF-8 string start with a capital letter? std::isupper only knows ASCII, so a Cyrillic or accented
// capital (Э, É, Ü, Á) read as "not a name" and the column search below missed whole languages.
bool startsWithUpper(const std::string& v) {
    if (v.empty()) return false;
    const unsigned char a = (unsigned char)v[0];
    if (a < 0x80) return std::isupper(a) != 0;
    uint32_t cp = 0;
    size_t n = 0;
    if ((a & 0xE0) == 0xC0) { cp = a & 0x1F; n = 2; }
    else if ((a & 0xF0) == 0xE0) { cp = a & 0x0F; n = 3; }
    else return false;
    if (v.size() < n) return false;
    for (size_t i = 1; i < n; ++i) {
        const unsigned char b = (unsigned char)v[i];
        if ((b & 0xC0) != 0x80) return false;
        cp = (cp << 6) | (b & 0x3F);
    }
    if (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) return true;        // Latin-1 capitals (À-Þ)
    if (cp >= 0x100 && cp <= 0x148 && !(cp & 1)) return true;       // Latin Extended-A capital / small pairs
    if (cp == 0x152 || cp == 0x178 || cp == 0x17B || cp == 0x17D) return true;   // Œ Ÿ Ż Ž
    if (cp >= 0x400 && cp <= 0x42F) return true;                    // Cyrillic capitals (Ѐ-Я, Ё included)
    return false;
}
bool writeText(const std::string& path, const std::string& s) {
    return writeFileAtomic(path, s.data(), s.size());   // checked fwrite/fclose, temp + rename
}
// Append lines to a file an earlier export wrote (the @enchant / @randprop lines of spells.txt):
// read it back and rewrite the whole file atomically, so a failed append cannot leave a torn
// spells.txt, and a missing base file is a failure instead of a file of only appended lines.
bool appendText(const std::string& path, const std::string& s) {
    std::vector<uint8_t> old;
    if (!readFileFast(path, old)) {
        std::fprintf(stderr, "cannot append to %s: it is not there\n", path.c_str());
        return false;
    }
    std::string out(old.begin(), old.end());
    out += s;
    return writeFileAtomic(path, out.data(), out.size());
}
}  // namespace

bool exportTalents(const DataDir& data, const std::string& path, bool verbose) {
    DbcTable tabs, tal;
    if (!tabs.load(data, "TalentTab.dbc") || !tal.load(data, "Talent.dbc") || tabs.fields < 15 || tal.fields < 15) {
        std::fprintf(stderr, "talents: TalentTab.dbc / Talent.dbc not found (no talents.txt)\n");
        return false;
    }
    std::string out = "# wow3ds talents: B tab classMask order name | T id tab row col reqTalent reqRank rank1..rank5\n";
    size_t nb = 0, nt = 0;
    for (uint32_t r = 0; r < tabs.records; ++r) {
        if (!tabs.u32(r, 0)) continue;
        out += "B\t" + std::to_string(tabs.u32(r, 0)) + "\t" + std::to_string(tabs.u32(r, 12)) + "\t" + std::to_string(tabs.u32(r, 14)) +
               "\t" + firstLocale(tabs, r, 1, 9) + "\n";
        ++nb;
    }
    for (uint32_t r = 0; r < tal.records; ++r) {
        if (!tal.u32(r, 0)) continue;
        out += "T";
        for (uint32_t c : {0u, 1u, 2u, 3u, 9u, 12u, 4u, 5u, 6u, 7u, 8u}) out += "\t" + std::to_string(tal.u32(r, c));
        out += "\n";
        ++nt;
    }
    if (!writeText(path, out)) return false;
    std::printf("  talents: %zu trees, %zu talents written to %s\n", nb, nt, path.c_str());
    (void)verbose;
    return true;
}

// skills.txt: "S id category name description" per SkillLine.dbc row (1.12: ID 0, CategoryID 1, SkillCostsID 2, DisplayName[8] 3-10,
// flags 11, Description[8] 12-19, flags 20, SpellIcon 21). Categories: 5 attributes, 6 weapon, 7 class, 8 armor, 9 secondary
// professions, 10 languages, 11 professions, 12 not shown (-1: also not shown).
bool exportSkills(const DataDir& data, const std::string& path, bool verbose) {
    DbcTable t;
    if (!t.load(data, "SkillLine.dbc") || t.fields < 13) {
        std::fprintf(stderr, "skills: SkillLine.dbc not found (no skills.txt)\n");
        return false;
    }
    std::string out = "# wow3ds skills: S id category name description\n";
    size_t n = 0;
    for (uint32_t r = 0; r < t.records; ++r) {
        if (!t.u32(r, 0)) continue;
        std::string name = firstLocale(t, r, 3, 11);
        if (name.empty()) continue;
        out += "S\t" + std::to_string(t.u32(r, 0)) + "\t" + std::to_string((int32_t)t.u32(r, 1)) + "\t" + name + "\t" +
               firstLocale(t, r, 12, 20) + "\n";
        ++n;
    }
    // batch M: "R skill raceMask classMask flags minLevel" per SkillRaceClassInfo.dbc row (1.12: ID 0, SkillID 1, RaceMask 2,
    // ClassMask 3, Flags 4, MinLevel 5, SkillTierID 6, SkillCostIndex 7) - flag 0x10 SKILL_FLAG_ALWAYS_MAX_VALUE
    size_t rc = 0;
    {
        DbcTable ri;
        if (ri.load(data, "SkillRaceClassInfo.dbc") && ri.fields >= 5)
            for (uint32_t r = 0; r < ri.records; ++r) {
                if (!ri.u32(r, 1)) continue;
                out += "R\t" + std::to_string(ri.u32(r, 1)) + "\t" + std::to_string(ri.u32(r, 2)) + "\t" + std::to_string(ri.u32(r, 3)) +
                       "\t" + std::to_string(ri.u32(r, 4)) + "\t" + std::to_string(ri.fields >= 6 ? ri.u32(r, 5) : 0) + "\n";
                ++rc;
            }
    }
    if (!writeText(path, out)) return false;
    std::printf("  skills: %zu skill lines, %zu race / class rows written to %s\n", n, rc, path.c_str());
    (void)verbose;
    return true;
}

// Item enchantments (7.16): what an applied enchant shows on an item card. "@enchant<TAB>id<TAB>name" from
// SpellItemEnchantment.dbc (1.12: ID 0, effects 1-3, min 4-6, max 7-9, effect args 10-12, names 13-20; 24 fields).
// Shiny Bauble applies 263 ("Fishing Lure +25"), a sharpening stone 13 ("Sharpened +3").
bool exportEnchants(const DataDir& data, const std::string& path, bool verbose) {
    DbcTable t;
    if (!t.load(data, "SpellItemEnchantment.dbc") || t.fields < 14) {
        std::fprintf(stderr, "enchants: SpellItemEnchantment.dbc not found (no @enchant lines)\n");
        return false;
    }
    uint32_t nameCol = 13;
    // calibration: the row of Fishing Lure +25 (263) has "Fishing" in the English name column (some custom clients
    // insert an extra column); fall back to 13.
    for (uint32_t r = 0; r < t.records; ++r) {
        if (t.u32(r, 0) != 263) continue;
        for (uint32_t c = 13; c < t.fields; ++c)
            if (t.str(r, c).find("Fishing") != std::string::npos) { nameCol = c; break; }
        break;
    }
    std::string out;
    size_t n = 0;
    for (uint32_t r = 0; r < t.records; ++r) {
        const uint32_t id = t.u32(r, 0);
        if (!id) continue;
        std::string name = firstLocale(t, r, nameCol, nameCol + 8);
        if (name.empty()) continue;
        out += "@enchant\t" + std::to_string(id) + "\t" + name + "\n";
        ++n;
    }
    // append to spells.txt (SpellNames::load reads both the names and the @enchant lines)
    if (!appendText(path, out)) return false;
    std::printf("  item enchantments: %zu names appended to %s (SpellItemEnchantment.dbc %u records, name column %u)\n", n,
                path.c_str(), t.records, nameCol);
    (void)verbose;
    return true;
}

// Item properties (the suffix of "Cloak of the Eagle"): "@randprop<TAB>id<TAB>name" from ItemRandomProperties.dbc (1.12: ID 0,
// internal name 1, enchants 2-4, then the localized names - the column is found by the first rows' "of ..." strings).
bool exportRandProps(const DataDir& data, const std::string& path, bool verbose) {
    DbcTable t;
    if (!t.load(data, "ItemRandomProperties.dbc") || t.fields < 6) {
        std::fprintf(stderr, "randprops: ItemRandomProperties.dbc not found (no @randprop lines)\n");
        return false;
    }
    uint32_t nameCol = 0;
    for (uint32_t c = 5; c < t.fields && !nameCol; ++c) {
        uint32_t of = 0;
        for (uint32_t r = 0; r < t.records && r < 60; ++r) { const std::string v = t.str(r, c); if (v.rfind("of ", 0) == 0) ++of; }
        if (of >= 10) nameCol = c;
    }
    if (!nameCol && t.fields == 14) {
        // The English column is empty in a localized client and no other language's suffixes start with
        // "of " ("de l'Aigle", "des Adlers", "del Águila", "орла"), so the calibration above finds nothing
        // and every suffix vanished. The 1.12 layout is exact (14 fields, names at 5): trust it when the
        // selected language's column (or its esES/esMX sibling) really holds suffixes there.
        const int li = gameLocaleIndex();
        const uint32_t cols[2] = {5u + (uint32_t)li, li == 6 ? 12u : li == 7 ? 11u : 5u + (uint32_t)li};
        for (uint32_t c : cols) {
            uint32_t named = 0;
            for (uint32_t r = 0; r < t.records && r < 60; ++r)
                if (!t.str(r, c).empty()) ++named;
            if (named >= std::min<uint32_t>(10, t.records)) { nameCol = 5; break; }
        }
    }
    if (!nameCol) { std::fprintf(stderr, "randprops: no 'of ...' name column found in ItemRandomProperties.dbc\n"); return false; }
    std::string out;
    size_t n = 0;
    for (uint32_t r = 0; r < t.records; ++r) {
        const uint32_t id = t.u32(r, 0);
        if (!id) continue;
        const std::string name = firstLocale(t, r, nameCol, nameCol + 8);
        if (name.empty()) continue;
        out += "@randprop\t" + std::to_string(id) + "\t" + name + "\n";
        ++n;
    }
    if (!appendText(path, out)) return false;
    std::printf("  item properties: %zu names appended to %s (ItemRandomProperties.dbc %u records, name column %u)\n", n, path.c_str(), t.records, nameCol);
    (void)verbose;
    return true;
}

// recipes.txt (6.38, the profession window): "R skill spell minRank trivialLow trivialHigh kind item count tools reagents" per
// SkillLineAbility.dbc row of a profession / secondary skill whose spell creates an item (effect 24) or enchants one (effect 53).
// 1.12 SkillLineAbility: ID 0, SkillLine 1, Spell 2, RaceMask 3, ClassMask 4, ExcludeRace 5, ExcludeClass 6, MinSkillLineRank 7,
// SupercededBySpell 8, AcquireMethod 9, TrivialSkillLineRankHigh 10 (grey), TrivialSkillLineRankLow 11 (green).
// Spell.dbc relative to the name column (120 in 1.12): Totem[2] -80, Reagent[8] -78, ReagentCount[8] -70, Effect[3] -59,
// EffectDieSides -56, EffectBaseDice -53, EffectBasePoints -44, EffectItemType -17. kind: 0 creates an item, 1 enchants an item.
// tools / reagents: "entry:count,entry:count" (tools count 1), "-" when none.
// 6.90: a 12th column "class:subclassMask:inventoryTypeMask" - what the spell may be cast on (EquippedItemClass -62, -1 = any;
// EquippedItemSubClassMask -61; EquippedItemInventoryTypeMask -60): an enchant offers only the items it fits (a weapon, boots ...).
bool exportRecipes(const DataDir& data, const std::string& path, bool verbose) {
    DbcTable spell, sla, line;
    if (!spell.load(data, "Spell.dbc") || !sla.load(data, "SkillLineAbility.dbc") || sla.fields < 12) {
        std::fprintf(stderr, "recipes: Spell.dbc / SkillLineAbility.dbc not found (no recipes.txt)\n");
        return false;
    }
    const int nameCol = spellNameColumn(spell);
    if (nameCol < 80) {
        std::fprintf(stderr, "recipes: the Spell.dbc name column was not found (no recipes.txt)\n");
        return false;
    }
    std::unordered_map<uint32_t, int32_t> category;   // skill line -> category (9 secondary, 11 professions)
    if (line.load(data, "SkillLine.dbc"))
        for (uint32_t r = 0; r < line.records; ++r) category[line.u32(r, 0)] = (int32_t)line.u32(r, 1);
    std::unordered_map<uint32_t, uint32_t> rowOf;
    for (uint32_t r = 0; r < spell.records; ++r) rowOf[spell.u32(r, 0)] = r;
    const uint32_t N = (uint32_t)nameCol;
    std::string out = "# wow3ds recipes: R skill spell minRank low high kind item count tools reagents class:subMask:invMask\n";
    size_t n = 0;
    auto list = [&](uint32_t row, uint32_t itemCol, uint32_t countCol, int cnt, bool counts) {
        std::string s;
        for (int k = 0; k < cnt; ++k) {
            uint32_t e = spell.u32(row, itemCol + (uint32_t)k);
            if (!e) continue;
            uint32_t c = counts ? spell.u32(row, countCol + (uint32_t)k) : 1;
            s += (s.empty() ? "" : ",") + std::to_string(e) + ":" + std::to_string(c ? c : 1);
        }
        return s.empty() ? std::string("-") : s;
    };
    for (uint32_t r = 0; r < sla.records; ++r) {
        const uint32_t skill = sla.u32(r, 1), id = sla.u32(r, 2);
        auto cat = category.find(skill);
        if (cat != category.end() && cat->second != 9 && cat->second != 11) continue;
        auto it = rowOf.find(id);
        if (it == rowOf.end()) continue;
        const uint32_t row = it->second;
        int kind = -1;
        uint32_t item = 0, count = 1;
        for (uint32_t k = 0; k < 3; ++k) {
            const uint32_t eff = spell.u32(row, N - 59 + k);
            if (eff == 24 && kind < 0) {
                kind = 0;
                item = spell.u32(row, N - 17 + k);
                const int32_t base = (int32_t)spell.u32(row, N - 44 + k);
                count = (uint32_t)std::max<int32_t>(1, base + 1);
            } else if (eff == 53 && kind < 0) {
                kind = 1;
            }
        }
        if (kind < 0 || (kind == 0 && !item)) continue;
        char head[128];
        std::snprintf(head, sizeof head, "R\t%u\t%u\t%u\t%u\t%u\t%d\t%u\t%u\t", skill, id, sla.u32(r, 7), sla.u32(r, 11), sla.u32(r, 10), kind,
                      item, count);
        char req[64];
        std::snprintf(req, sizeof req, "\t%d:%u:%u", (int32_t)spell.u32(row, N - 62), spell.u32(row, N - 61), spell.u32(row, N - 60));
        out += std::string(head) + list(row, N - 80, 0, 2, false) + "\t" + list(row, N - 78, N - 70, 8, true) + req + "\n";
        ++n;
    }
    if (!writeText(path, out)) return false;
    std::printf("  recipes: %zu written to %s\n", n, path.c_str());
    (void)verbose;
    return true;
}

bool exportTaxi(const DataDir& data, const std::string& path, bool verbose) {
    DbcTable nodes, paths;
    if (!nodes.load(data, "TaxiNodes.dbc") || nodes.fields < 6) {
        std::fprintf(stderr, "taxi: TaxiNodes.dbc not found (no taxi.txt)\n");
        return false;
    }
    bool havePaths = paths.load(data, "TaxiPath.dbc") && paths.fields >= 4;
    std::string out = "# wow3ds flight masters: N id map x y z name | P from to cost pathId\n";
    size_t nn = 0, np = 0;
    char b[96];
    for (uint32_t r = 0; r < nodes.records; ++r) {
        if (!nodes.u32(r, 0)) continue;
        std::snprintf(b, sizeof b, "N\t%u\t%u\t%.1f\t%.1f\t%.1f\t", nodes.u32(r, 0), nodes.u32(r, 1), nodes.f32(r, 2), nodes.f32(r, 3),
                      nodes.f32(r, 4));
        out += b + firstLocale(nodes, r, 5, 13) + "\n";
        ++nn;
    }
    if (havePaths)
        for (uint32_t r = 0; r < paths.records; ++r) {
            if (!paths.u32(r, 0)) continue;
            out += "P\t" + std::to_string(paths.u32(r, 1)) + "\t" + std::to_string(paths.u32(r, 2)) + "\t" + std::to_string(paths.u32(r, 3)) +
                   "\t" + std::to_string(paths.u32(r, 0)) + "\n";
            ++np;
        }
    if (!writeText(path, out)) return false;
    std::printf("  taxi: %zu nodes, %zu paths written to %s\n", nn, np, path.c_str());
    (void)verbose;
    return true;
}

// transports.txt: "T path node map x y z flags delay" per TaxiPathNode.dbc row (1.12: ID 0, PathID 1, NodeIndex 2, MapID 3,
// X/Y/Z 4-6, Flags 7, Delay 8): ships and zeppelins move along these (net/transport.cpp), and "M display z x0 y0 x1 y1"
// for every transport model with a walkable deck (convertTransports). A run without models keeps the M lines of the
// existing file.
bool exportTransports(const DataDir& data, const std::string& path, bool verbose) {
    DbcTable nodes, animProbe;
    const bool haveNodes = nodes.load(data, "TaxiPathNode.dbc") && nodes.fields >= 9;
    if (!haveNodes && !animProbe.load(data, "TransportAnimation.dbc")) {
        std::fprintf(stderr, "transports: TaxiPathNode.dbc not found (no transports.txt)\n");
        return false;
    }
    if (!haveNodes) std::fprintf(stderr, "transports: TaxiPathNode.dbc not found (no ships; elevators only)\n");
    std::string out = "# wow3ds transports: T path node map x y z flags delay | P entry serverPeriodMs | A entry timeMs x y z | M display deckZ x0 y0 x1 y1 | S display deckZ x0 y0 x1 y1\n";
    size_t nt = 0, nm = 0;
    char b[160];
    std::map<uint32_t, uint32_t> periods;
    for (const auto& p : kW3dClassicTransportPeriods) periods[p.entry] = p.periodMs;
    // Keep explicit server-specific overrides when regenerating the file.
    if (FILE* old = std::fopen(path.c_str(), "rb")) {
        while (std::fgets(b, sizeof b, old)) {
            unsigned entry = 0, period = 0;
            if (b[0] == 'P' && b[1] == '\t' && std::sscanf(b + 2, "%u %u", &entry, &period) == 2 && entry && period)
                periods[entry] = period;
        }
        std::fclose(old);
    }
    for (const auto& [entry, period] : periods) {
        std::snprintf(b, sizeof b, "P\t%u\t%u\n", entry, period);
        out += b;
    }
    for (uint32_t r = 0; haveNodes && r < nodes.records; ++r) {
        if (!nodes.u32(r, 1)) continue;
        std::snprintf(b, sizeof b, "T\t%u\t%u\t%u\t%.2f\t%.2f\t%.2f\t%u\t%u\n", nodes.u32(r, 1), nodes.u32(r, 2), nodes.u32(r, 3),
                      nodes.f32(r, 4), nodes.f32(r, 5), nodes.f32(r, 6), nodes.u32(r, 7), nodes.u32(r, 8));
        out += b;
        ++nt;
    }
    // Elevators and trams (GO type 11, stage 5.41): TransportAnimation.dbc (1.12: ID 0, TransportEntry 1, TimeSeg 2 ms, X/Y/Z 3-5,
    // MovementId 6) -> "A entry timeSeg x y z"; the server moves them along these key points (vMaNGOS ElevatorTransport).
    size_t na = 0, nae = 0;
    {
        DbcTable anim;
        if (anim.load(data, "TransportAnimation.dbc") && anim.fields >= 6) {
            std::set<uint32_t> entries;
            for (uint32_t r = 0; r < anim.records; ++r) {
                if (!anim.u32(r, 1)) continue;
                std::snprintf(b, sizeof b, "A\t%u\t%u\t%.4f\t%.4f\t%.4f\n", anim.u32(r, 1), anim.u32(r, 2), anim.f32(r, 3), anim.f32(r, 4),
                              anim.f32(r, 5));
                out += b;
                entries.insert(anim.u32(r, 1));
                ++na;
            }
            nae = entries.size();
        } else if (verbose) {
            std::printf("  transports: no TransportAnimation.dbc (elevators and trams stay where the server put them)\n");
        }
    }
    if (!transportDecks().empty() || !staticDecks().empty()) {
        for (auto& kv : transportDecks()) {
            std::snprintf(b, sizeof b, "M\t%u\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\n", kv.first, kv.second.z, kv.second.x0, kv.second.y0,
                          kv.second.x1, kv.second.y1);
            out += b;
            ++nm;
        }
        for (auto& kv : staticDecks()) {   // 6.14: platforms among the ordinary objects
            std::snprintf(b, sizeof b, "S\t%u\t%.2f\t%.2f\t%.2f\t%.2f\t%.2f\n", kv.first, kv.second.z, kv.second.x0, kv.second.y0,
                          kv.second.x1, kv.second.y1);
            out += b;
            ++nm;
        }
    } else if (FILE* f = std::fopen(path.c_str(), "rb")) {
        std::string old;
        char buf[4096];
        size_t n;
        while ((n = std::fread(buf, 1, sizeof buf, f)) > 0) old.append(buf, n);
        std::fclose(f);
        size_t at = 0;
        while (at < old.size()) {
            size_t e = old.find('\n', at);
            if (e == std::string::npos) e = old.size();
            if (old.compare(at, 2, "M\t") == 0 || old.compare(at, 2, "S\t") == 0) { out += old.substr(at, e - at) + "\n"; ++nm; }
            at = e + 1;
        }
    }
    if (!writeText(path, out)) return false;
    std::printf("  transports: %zu path nodes, %zu decks, %zu elevator key points (%zu objects) written to %s\n", nt, nm, na, nae, path.c_str());
    (void)verbose;
    return true;
}

// locks.txt: "L id type0..7 index0..7 skill0..7" per Lock.dbc row (1.12: 33 fields, action 25-32 left out) and
// "S spell lockType" for every spell with effect 33 OPEN_LOCK (Effect 61-63, EffectMiscValue 106-108 in 1.12, taken
// relative to the name column): the 3DS opens herbs / ore / chests by casting the spell its lock asks for.
bool exportLocks(const DataDir& data, const std::string& path, bool verbose) {
    DbcTable lock, spell;
    if (!lock.load(data, "Lock.dbc") || lock.fields < 25) {
        std::fprintf(stderr, "locks: Lock.dbc not found (no locks.txt)\n");
        return false;
    }
    std::string out = "# wow3ds locks: L id type x8 index x8 skill x8 | S spell lockType\n";
    size_t nl = 0, ns = 0;
    for (uint32_t r = 0; r < lock.records; ++r) {
        if (!lock.u32(r, 0)) continue;
        out += "L";
        for (uint32_t c = 0; c < 25; ++c) out += "\t" + std::to_string(lock.u32(r, c));
        out += "\n";
        ++nl;
    }
    if (spell.load(data, "Spell.dbc")) {
        int nameCol = spellNameColumn(spell);
        if (nameCol < 0) nameCol = 120;
        const uint32_t effCol = (uint32_t)nameCol - 59, miscCol = (uint32_t)nameCol - 14;
        for (uint32_t r = 0; r < spell.records; ++r)
            for (uint32_t k = 0; k < 3; ++k)
                if (spell.u32(r, effCol + k) == 33) {
                    out += "S\t" + std::to_string(spell.u32(r, 0)) + "\t" + std::to_string(spell.u32(r, miscCol + k)) + "\n";
                    ++ns;
                    break;
                }
    }
    if (!writeText(path, out)) return false;
    std::printf("  locks: %zu locks, %zu opening spells written to %s\n", nl, ns, path.c_str());
    (void)verbose;
    return true;
}

// areatriggers.txt: "A id map x y z radius length width height yaw" per AreaTrigger.dbc row (1.12: ID, ContinentID, X, Y, Z,
// Radius, Box_length, Box_width, Box_height, Box_yaw). The server holds where each one leads (areatrigger_teleport); the
// 3DS only has to say that we walked into it.
bool exportAreaTriggers(const DataDir& data, const std::string& path, bool verbose) {
    DbcTable at;
    if (!at.load(data, "AreaTrigger.dbc") || at.fields < 10) {
        std::fprintf(stderr, "areatriggers: AreaTrigger.dbc not found (no areatriggers.txt: dungeon doors will not work)\n");
        return false;
    }
    std::string out = "# wow3ds area triggers: A id map x y z radius length width height yaw\n";
    size_t n = 0;
    char b[200];
    for (uint32_t r = 0; r < at.records; ++r) {
        if (!at.u32(r, 0)) continue;
        std::snprintf(b, sizeof b, "A\t%u\t%u\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.3f\t%.5f\n", at.u32(r, 0), at.u32(r, 1), at.f32(r, 2),
                      at.f32(r, 3), at.f32(r, 4), at.f32(r, 5), at.f32(r, 6), at.f32(r, 7), at.f32(r, 8), at.f32(r, 9));
        out += b;
        ++n;
    }
    if (!writeText(path, out)) return false;
    std::printf("  areatriggers: %zu triggers written to %s\n", n, path.c_str());
    (void)verbose;
    return true;
}

// safelocs.txt (WoWVita step 7): "G id map x y z" per WorldSafeLocs.dbc row (1.12: ID, Continent, X, Y, Z, AreaName[9]):
// the graveyards a ghost is sent to (the single-player server picks one with game_graveyard_zone).
bool exportSafeLocs(const DataDir& data, const std::string& path, bool verbose) {
    DbcTable t;
    if (!t.load(data, "WorldSafeLocs.dbc") || t.fields < 5) {
        std::fprintf(stderr, "safelocs: WorldSafeLocs.dbc not found (no safelocs.txt: single player ghosts stay where they died)\n");
        return false;
    }
    std::string out = "# wowvita graveyards: G id map x y z\n";
    size_t n = 0;
    char b[128];
    for (uint32_t r = 0; r < t.records; ++r) {
        if (!t.u32(r, 0)) continue;
        std::snprintf(b, sizeof b, "G\t%u\t%u\t%.3f\t%.3f\t%.3f\n", t.u32(r, 0), t.u32(r, 1), t.f32(r, 2), t.f32(r, 3), t.f32(r, 4));
        out += b;
        ++n;
    }
    // WoWVita durability: repair costs (D level m0..m28: DurabilityCosts.dbc; Q id mod: DurabilityQuality.dbc)
    size_t nd = 0, nq = 0;
    DbcTable dc, dq;
    if (dc.load(data, "DurabilityCosts.dbc") && dc.fields >= 30)
        for (uint32_t r = 0; r < dc.records; ++r) {
            std::string l = "D\t" + std::to_string(dc.u32(r, 0));
            for (uint32_t k = 1; k < 30; ++k) l += "\t" + std::to_string(dc.u32(r, k));
            out += l + "\n";
            ++nd;
        }
    if (dq.load(data, "DurabilityQuality.dbc") && dq.fields >= 2)
        for (uint32_t r = 0; r < dq.records; ++r) {
            std::snprintf(b, sizeof b, "Q\t%u\t%.4f\n", dq.u32(r, 0), dq.f32(r, 1));
            out += b;
            ++nq;
        }
    // parity pass: item sets, "S id spell1..8 threshold1..8 skill rank" (ItemSet.dbc 1.12: ID 0, names 1-9, items 10-26,
    // SetSpellID 27-34, SetThreshold 35-42, RequiredSkill 43, RequiredSkillRank 44)
    size_t ns = 0;
    DbcTable is;
    if (is.load(data, "ItemSet.dbc") && is.fields >= 45)
        for (uint32_t r = 0; r < is.records; ++r) {
            std::string l = "S\t" + std::to_string(is.u32(r, 0));
            for (uint32_t k = 27; k < 45; ++k) l += "\t" + std::to_string(is.u32(r, k));
            out += l + "\n";
            std::string m = "T\t" + std::to_string(is.u32(r, 0));
            for (uint32_t k = 10; k < 27; ++k) m += "\t" + std::to_string(is.u32(r, k));
            out += m + "\t" + firstLocale(is, r, 1, 9) + "\n";
            ++ns;
        }
    // parity sweep 4: areas, "A id map zone exploreBit flags level" (AreaTable.dbc 1.12: ID 0, MapID 1, ParentArea 2,
    // ExploreFlag 3, Flags 4, AreaLevel 10): exploration XP and the explored-zones bits, capitals (flag 0x100) for resting
    size_t na = 0;
    DbcTable ar;
    if (ar.load(data, "AreaTable.dbc") && ar.fields >= 11)
        for (uint32_t r = 0; r < ar.records; ++r) {
            std::snprintf(b, sizeof b, "A\t%u\t%u\t%u\t%u\t%u\t%d\n", ar.u32(r, 0), ar.u32(r, 1), ar.u32(r, 2), ar.u32(r, 3), ar.u32(r, 4),
                          (int32_t)ar.u32(r, 10));
            out += b;
            ++na;
        }
    // batch C: enchantments, "E id type1..3 amount1..3 spell1..3" (SpellItemEnchantment.dbc 1.12: ID 0, Effect 1-3,
    // EffectPointsMin 4-6, EffectPointsMax 7-9, EffectArg 10-12): what an enchant on an item does
    size_t ne = 0;
    DbcTable en;
    if (en.load(data, "SpellItemEnchantment.dbc") && en.fields >= 13)
        for (uint32_t r = 0; r < en.records; ++r) {
            std::snprintf(b, sizeof b, "E\t%u\t%u\t%u\t%u\t%d\t%d\t%d\t%u\t%u\t%u\n", en.u32(r, 0), en.u32(r, 1), en.u32(r, 2), en.u32(r, 3),
                          (int32_t)en.u32(r, 4), (int32_t)en.u32(r, 5), (int32_t)en.u32(r, 6), en.u32(r, 10), en.u32(r, 11), en.u32(r, 12));
            out += b;
            ++ne;
        }
    // item properties ("of the Bear"), "R id enchant1 enchant2 enchant3" (ItemRandomProperties.dbc 1.12: ID 0, internal name 1,
    // SpellItemEnchantment ids 2-4): the three enchants a random-property item gets in its property slots
    size_t nr = 0;
    DbcTable rp;
    if (rp.load(data, "ItemRandomProperties.dbc") && rp.fields >= 5)
        for (uint32_t r = 0; r < rp.records; ++r) {
            if (!rp.u32(r, 0)) continue;
            std::snprintf(b, sizeof b, "R\t%u\t%u\t%u\t%u\n", rp.u32(r, 0), rp.u32(r, 2), rp.u32(r, 3), rp.u32(r, 4));
            out += b;
            ++nr;
        }
    // batch E: pets' diets, "F family petFoodMask minScale minScaleLevel maxScale maxScaleLevel"
    // (CreatureFamily.dbc 1.12: ID 0, MinScale 1, MinScaleLevel 2, MaxScale 3, MaxScaleLevel 4,
    // SkillLine 5-6, PetFoodMask 7; the scale columns trail so an older build reading only the diet
    // still parses the line, and a newer build reading an older safelocs.txt just has no family scale),
    // pack8: the family's Name[8] at 8 trails after a tab (Pet::InitializeDefaultName: a newly
    // tamed pet is called by its family - "Cat", "Wolf" - not by its template; an older build's
    // sscanf stops before it, a newer build reading an older file keeps the template name),
    // and the stable's prices, "T slot cost" (StableSlotPrices.dbc: ID, Cost)
    DbcTable cf;
    if (cf.load(data, "CreatureFamily.dbc") && cf.fields >= 8)
        for (uint32_t r = 0; r < cf.records; ++r) {
            std::snprintf(b, sizeof b, "F\t%u\t%u\t%g\t%u\t%g\t%u", cf.u32(r, 0), cf.u32(r, 7),
                          (double)cf.f32(r, 1), cf.u32(r, 2), (double)cf.f32(r, 3), cf.u32(r, 4));
            out += b;
            if (cf.fields >= 9) {
                const std::string famName = clean(cf.loc(r, 8));
                if (!famName.empty()) { out += '\t'; out += famName; }
            }
            out += '\n';
        }
    DbcTable sp;
    if (sp.load(data, "StableSlotPrices.dbc") && sp.fields >= 2)
        for (uint32_t r = 0; r < sp.records; ++r) {
            std::snprintf(b, sizeof b, "T\t%u\t%u\n", sp.u32(r, 0), sp.u32(r, 1));
            out += b;
        }
    DbcTable bb;   // the bank's bag slots: "K slot cost" (BankBagSlotPrices.dbc: ID, Cost)
    if (bb.load(data, "BankBagSlotPrices.dbc") && bb.fields >= 2)
        for (uint32_t r = 0; r < bb.records; ++r) {
            std::snprintf(b, sizeof b, "K\t%u\t%u\n", bb.u32(r, 0), bb.u32(r, 1));
            out += b;
        }
    // pack8: the name filters, "X pattern" (NamesProfanity.dbc: ID 0, Name 1) and "Y pattern"
    // (NamesReserved.dbc, same shape) - ValidateName's regex lists, which CheckPetName runs on a
    // pet rename (PET_NAME_PROFANE / PET_NAME_RESERVED). The pattern is the rest of the line,
    // verbatim (emacs \` and \' anchors included; the runtime translates them as vMaNGOS does).
    // An older build ignores the unknown letters; an older safelocs has no lists to check.
    for (const auto& np : {std::pair<const char*, char>{"NamesProfanity.dbc", 'X'},
                           std::pair<const char*, char>{"NamesReserved.dbc", 'Y'}}) {
        DbcTable nt;
        if (!nt.load(data, np.first) || nt.fields < 2) continue;
        for (uint32_t r = 0; r < nt.records; ++r) {
            std::string pat = nt.str(r, 1);
            for (char& c : pat) if (c == '\r' || c == '\n') c = ' ';
            if (!pat.empty()) { out += np.second; out += '\t'; out += pat; out += '\n'; }
        }
    }
    if (!writeText(path, out)) return false;
    std::printf("  safelocs: %zu graveyards, %zu repair cost levels, %zu quality mods, %zu item sets, %zu areas, %zu enchantments, %zu item properties written to %s\n",
                n, nd, nq, ns, na, ne, nr, path.c_str());
    (void)verbose;
    return true;
}

// glue.txt (stage 5.29): what the login and character screens need besides pictures.
//   T KEY<TAB>text      every string of Interface\GlueXML\GlueStrings.lua (race / class descriptions RACE_INFO_*,
//                       CLASS_INFO_*, ...); "\n" stays as the two characters
//   L code              the game language (7.18): the client sends it at login, so the server answers in it
//   O race class sex disp inv ... (12 pairs)   CharStartOutfit.dbc: the clothes a new character is shown in
//   Z area name parent  AreaTable.dbc: the area names (the character list, the zone banner); parent = the zone of a subzone
bool exportGlueTexts(const DataDir& data, const std::string& path, bool verbose) {
    std::string out = "# wow3ds glue screens: T key text | O race class sex (display invtype) x N | Z area name\n";
    std::string loc = gameLocaleDir();   // 7.18: the game language; the client announces it at login (server texts)
    if (loc.empty() || loc == "auto") loc = "enUS";
    out += "L\t" + loc + "\n";
    size_t nt = 0, no = 0, nz = 0;
    // ---- GlueStrings.lua: NAME = "text";  (Lua escapes \" \\ \n)
    std::vector<uint8_t> lua;
    if (data.read("Interface\\GlueXML\\GlueStrings.lua", lua)) {
        std::string src(lua.begin(), lua.end());
        size_t i = 0;
        while (i < src.size()) {
            size_t e = src.find('\n', i);
            if (e == std::string::npos) e = src.size();
            std::string line = src.substr(i, e - i);
            i = e + 1;
            size_t k = 0;
            while (k < line.size() && (line[k] == ' ' || line[k] == '\t')) ++k;
            size_t k0 = k;
            while (k < line.size() && (std::isalnum((unsigned char)line[k]) || line[k] == '_')) ++k;
            if (k == k0) continue;
            std::string key = line.substr(k0, k - k0);
            while (k < line.size() && line[k] == ' ') ++k;
            if (k >= line.size() || line[k] != '=') continue;
            ++k;
            while (k < line.size() && line[k] == ' ') ++k;
            if (k >= line.size() || line[k] != '"') continue;
            std::string val;
            bool closed = false;
            for (++k; k < line.size(); ++k) {
                char c = line[k];
                if (c == '\\' && k + 1 < line.size()) {
                    char n = line[++k];
                    if (n == 'n') val += "\\n";
                    else if (n == 't') val += ' ';
                    else val += n;
                } else if (c == '"') { closed = true; break; }
                else if (c != '\r' && c != '\t') val += c;
            }
            if (!closed || val.empty()) continue;
            out += "T\t" + key + "\t" + val + "\n";
            ++nt;
        }
    } else if (verbose) {
        std::fprintf(stderr, "glue: Interface\\GlueXML\\GlueStrings.lua not found (the 3DS uses its own texts)\n");
    }
    // ---- CharStartOutfit.dbc: ID, race/class/sex/outfit bytes, ItemID[N], DisplayItemID[N], InventoryType[N]
    DbcTable so;
    if (so.load(data, "CharStartOutfit.dbc") && startOutfitLayout(so)) {
        for (uint32_t r = 0; r < so.records; ++r) {
            const uint32_t rcs = so.u32(r, 1);
            const uint32_t race = rcs & 0xFF, cls = (rcs >> 8) & 0xFF, sex = (rcs >> 16) & 0xFF;
            if (!race || !cls || sex > 1) continue;
            std::string l = "O\t" + std::to_string(race) + "\t" + std::to_string(cls) + "\t" + std::to_string(sex);
            int any = 0;
            for (uint32_t k = 0; k < 12; ++k) {
                StartOutfitItem entry{};
                if (!startOutfitItem(so, r, k, entry)) continue;
                const uint32_t disp = entry.display, inv = entry.inventory;
                l += "\t" + std::to_string(disp) + "\t" + std::to_string(inv);
                ++any;
            }
            if (!any) continue;
            out += l + "\n";
            ++no;
        }
    } else if (verbose) {
        std::fprintf(stderr, "glue: CharStartOutfit.dbc not found (new characters are shown without clothes)\n");
    }
    // ---- AreaTable.dbc: ID, map, parent, ... names at 11..18 in 1.12 (eight language columns)
    DbcTable at;
    if (at.load(data, "AreaTable.dbc") && at.fields > 12) {
        uint32_t best = 0, bestCount = 0;
        // a name column: offsets at the start of a string (the byte before is 0), many different names (a small
        // number column such as the exploration level would point into the table at the same few strings)
        const size_t base = 20 + (size_t)at.records * at.recSize;
        auto columnNames = [&](uint32_t c, bool utf8Upper) {
            std::set<std::string> names;
            bool starts = true;
            for (uint32_t r = 0; r < at.records && r < 400 && starts; ++r) {
                const uint32_t off = at.u32(r, c);
                if (off == 0) continue;
                if (off >= at.strSize || at.b[base + off - 1] != 0) starts = false;
                std::string v = at.str(r, c);
                if (v.size() >= 3 && (utf8Upper ? startsWithUpper(v) : std::isupper((unsigned char)v[0]) != 0)) names.insert(v);
            }
            return starts ? (uint32_t)names.size() : 0;
        };
        const int li = gameLocaleIndex();
        const std::string& dir = gameLocaleDir();
        if (li == 0 && dir != "ruRU" && dir != "ptBR") {
            // English (and auto): the original search, unchanged - columns 8..16, ASCII capitals. The Spanish
            // columns (17/18) sit outside it, which is exactly why a Spanish client found no zone names.
            for (uint32_t c = 8; c < std::min<uint32_t>(at.fields, 17); ++c) {
                const uint32_t n = columnNames(c, false);
                if (n > bestCount) { bestCount = n; best = c; }
            }
        } else {
            // Localized: find the base column of the name group by scoring the selected language's column
            // (the esES/esMX sibling too), capitals in UTF-8 - std::isupper missed Cyrillic and accented
            // capitals, and scoring the filled column itself then adding the locale offset in loc() landed
            // on a different language's column. The 1.12 base (11) wins whenever it plausibly holds names;
            // nearby bases are only for a shifted layout.
            auto baseNames = [&](uint32_t b) {
                uint32_t n = columnNames(b + (uint32_t)li, true);
                if (li == 6 || li == 7) n = std::max(n, columnNames(b + (li == 6 ? 7u : 6u), true));
                return n;
            };
            if (baseNames(11) >= 3) {
                best = 11;
                bestCount = baseNames(11);
            } else {
                for (uint32_t b : {11u, 10u, 12u, 9u, 13u, 8u, 14u}) {
                    const uint32_t n = baseNames(b);
                    if (n > bestCount) { bestCount = n; best = b; }
                }
            }
            if (!best) {
                // The selected column is empty but another language is filled (an English column in a
                // localized client): the original search finds it and loc() falls back to it.
                for (uint32_t c = 8; c < std::min<uint32_t>(at.fields, 17); ++c) {
                    const uint32_t n = columnNames(c, true);
                    if (n > bestCount) { bestCount = n; best = c; }
                }
            }
        }
        if (best)
            for (uint32_t r = 0; r < at.records; ++r) {
                std::string v = clean(at.loc(r, best, 8));   // 7.14: best is the name group's base column; +locale inside loc()
                if (v.empty()) continue;
                out += "Z\t" + std::to_string(at.u32(r, 0)) + "\t" + v + "\t" + std::to_string(at.u32(r, 2)) + "\n";   // + the parent zone (0 = a zone)
                ++nz;
            }
    }
    if (!writeText(path, out)) return false;
    std::printf("  glue: %zu strings, %zu start outfits, %zu zone names written to %s\n", nt, no, nz, path.c_str());
    return true;
}

// emotes.txt: "E emote anim\" per Emotes.dbc row (1.12: ID, EmoteSlashCommand, AnimID, Flags, ...): SMSG_EMOTE and
// UNIT_NPC_EMOTESTATE carry the emote, the 3DS plays its animation.
bool exportEmotes(const DataDir& data, const std::string& path, bool verbose) {
    DbcTable em;
    if (!em.load(data, "Emotes.dbc") || em.fields < 3) {
        std::fprintf(stderr, "emotes: Emotes.dbc not found (no emotes.txt; the 3DS uses its built-in list)\n");
        return false;
    }
    std::string out = "# wow3ds emotes: E emote anim\n";
    size_t n = 0;
    for (uint32_t r = 0; r < em.records; ++r) {
        uint32_t id = em.u32(r, 0), anim = em.u32(r, 2);
        if (!id || anim > 500) continue;
        out += "E\t" + std::to_string(id) + "\t" + std::to_string(anim) + "\n";
        ++n;
    }
    if (!writeText(path, out)) return false;
    std::printf("  emotes: %zu written to %s\n", n, path.c_str());
    (void)verbose;
    return true;
}

// sky.txt (6.60): the colours of the sky and the fog over the day, for the 3DS client. Light.dbc volumes (1.12: ID 0, map 1, x 2, z 3,
// y 4 in 36ths of a yard on the tile grid's axes, falloff start 5, end 6, LightParams of clear weather 7) and, per LightParams, the
// LightIntBand curves of the sky and fog channels (ID = (params - 1) * 18 + channel + 1; count 1; half-minute times 2..17; BGRA 18..33).
// Channels: 2 sky top, 3 sky middle, 4 sky band 1, 5 sky band 2, 7 fog (WoWee's LightParamsProfile). Lines:
//   L map x y inner outer params storm z   x, y, z in world yards (the tile grid's, as the liquids use them); outer 0 = the map's global light
//   C params channel n t:rrggbb ...  n keys, t in half minutes of the day (0..2879)
//   F params channel n t:value ...   WoWVita: fog end (yd) / start share over the day
//   B params skybox                  6.61: the LightSkybox id of a parameter set (SKYB entry in the pool; absent: no sky model)
bool exportSky(const DataDir& data, const std::string& path, bool verbose) {
    DbcTable light, ib;
    if (!light.load(data, "Light.dbc") || light.fields < 8 || !ib.load(data, "LightIntBand.dbc") || ib.fields < 34) {
        std::fprintf(stderr, "sky: Light.dbc / LightIntBand.dbc not found (no sky.txt: the 3DS draws one fixed sky)\n");
        return false;
    }
    const float zp = 32.0f * 533.33333f;
    std::unordered_map<uint32_t, uint32_t> row;
    for (uint32_t r = 0; r < ib.records; ++r) row[ib.u32(r, 0)] = r;
    std::string out = "# wow3ds sky: L map x y inner outer params storm z | C params channel n t:rrggbb ... (t in half minutes)\n";
    std::set<uint32_t> used;
    size_t nl = 0;
    char buf[160];
    for (uint32_t r = 0; r < light.records; ++r) {
        const uint32_t params = light.u32(r, 7);
        if (!params) continue;
        float x = zp - light.f32(r, 4) / 36.0f, y = zp - light.f32(r, 2) / 36.0f;
        float inner = light.f32(r, 5) / 36.0f, outer = light.f32(r, 6) / 36.0f;
        if (light.f32(r, 2) == 0 && light.f32(r, 4) == 0 && outer <= 0) { x = y = 0; inner = outer = 0; }   // the map's global light
        // WoWVita: + the storm's parameters (field 9: rain, snow, sand), 0 when there are none
        const uint32_t storm = light.fields >= 10 ? light.u32(r, 9) : 0;
        std::snprintf(buf, sizeof buf, "L\t%u\t%.1f\t%.1f\t%.1f\t%.1f\t%u\t%u\t%.1f\n", light.u32(r, 1), x, y, inner, outer, params, storm, light.f32(r, 3) / 36.0f);
        out += buf;
        used.insert(params);
        if (storm) used.insert(storm);
        ++nl;
    }
    // 6.61: the sky model of each parameter set (LightParams column 2 -> LightSkybox.dbc id; the models are in the pool, SKYB)
    size_t nb = 0;
    {
        DbcTable lp, sbx;
        if (lp.load(data, "LightParams.dbc") && lp.fields >= 3 && sbx.load(data, "LightSkybox.dbc")) {
            std::set<uint32_t> haveBox;
            for (uint32_t r = 0; r < sbx.records; ++r) if (!sbx.str(r, 1).empty()) haveBox.insert(sbx.u32(r, 0));
            // WoWVita: the zones' sky link found nothing on a patched client; say what the tables hold, and take the column that really
            // holds LightSkybox ids (1.12: 2; a patched LightParams may have shifted it)
            uint32_t col = 2, hits[8] = {0};
            for (uint32_t r = 0; r < lp.records; ++r)
                for (uint32_t c = 1; c < 8 && c < lp.fields; ++c)
                    if (haveBox.count(lp.u32(r, c))) ++hits[c];
            for (uint32_t c = 1; c < 8 && c < lp.fields; ++c)
                if (hits[c] > hits[col]) col = c;
            std::printf("  sky link: LightParams %u rows x %u fields, LightSkybox %u rows (%zu with a model); rows pointing at one, by column 1..7: "
                        "%u %u %u %u %u %u %u; column %u used\n", lp.records, lp.fields, sbx.records, haveBox.size(), hits[1], hits[2], hits[3],
                        hits[4], hits[5], hits[6], hits[7], col);
            for (uint32_t r = 0; r < sbx.records && r < 12; ++r)
                std::printf("    LightSkybox %u: %s\n", sbx.u32(r, 0), sbx.str(r, 1).c_str());
            for (uint32_t r = 0; r < lp.records; ++r) {
                const uint32_t params = lp.u32(r, 0), box = lp.u32(r, col);
                if (!used.count(params) || !box || !haveBox.count(box)) continue;
                std::snprintf(buf, sizeof buf, "B\t%u\t%u\n", params, box);
                out += buf;
                ++nb;
            }
        }
    }
    size_t nc = 0;
    for (uint32_t params : used)
        for (uint32_t ch : {0u, 1u, 2u, 3u, 4u, 5u, 7u}) {   // WoWVita: + 0 the sun, 1 ambient light
            auto it = row.find((params - 1) * 18 + ch + 1);
            if (it == row.end()) continue;
            const uint32_t n = std::min<uint32_t>(ib.u32(it->second, 1), 16);
            if (!n) continue;
            out += "C\t" + std::to_string(params) + "\t" + std::to_string(ch) + "\t" + std::to_string(n);
            for (uint32_t k = 0; k < n; ++k) {
                const uint32_t v = ib.u32(it->second, 18 + k);
                std::snprintf(buf, sizeof buf, "\t%u:%02x%02x%02x", ib.u32(it->second, 2 + k), (v >> 16) & 255, (v >> 8) & 255, v & 255);
                out += buf;
            }
            out += "\n";
            ++nc;
        }
    // WoWVita: the fog over the day (LightFloatBand: ID = (params - 1) * 6 + channel + 1; 0 = fog end in 36ths of a yard, 1 = the
    // fog start as a share of the end):   F params channel n t:value ...   (the end written in yards)
    size_t nf = 0;
    {
        DbcTable fb;
        if (fb.load(data, "LightFloatBand.dbc") && fb.fields >= 34) {
            std::unordered_map<uint32_t, uint32_t> frow;
            for (uint32_t r = 0; r < fb.records; ++r) frow[fb.u32(r, 0)] = r;
            for (uint32_t params : used)
                for (uint32_t ch : {0u, 1u}) {
                    auto it = frow.find((params - 1) * 6 + ch + 1);
                    if (it == frow.end()) continue;
                    const uint32_t n = std::min<uint32_t>(fb.u32(it->second, 1), 16);
                    if (!n) continue;
                    out += "F\t" + std::to_string(params) + "\t" + std::to_string(ch) + "\t" + std::to_string(n);
                    for (uint32_t k = 0; k < n; ++k) {
                        float v = fb.f32(it->second, 18 + k);
                        if (!std::isfinite(v)) v = 0;
                        if (ch == 0) v /= 36.0f;
                        std::snprintf(buf, sizeof buf, "\t%u:%.3f", fb.u32(it->second, 2 + k), v);
                        out += buf;
                    }
                    out += "\n";
                    ++nf;
                }
        }
    }
    if (!nl) return false;
    if (!writeText(path, out)) return false;
    std::printf("  sky: %zu light volumes, %zu colour curves, %zu fog curves of %zu parameter sets written to %s (%zu with a sky model)\n", nl, nc, nf, used.size(), path.c_str(), nb);
    (void)verbose;
    return true;
}

// globalstrings.txt: Interface\FrameXML\GlobalStrings.lua (the locale archives hold it in the conversion
// language) as "KEY<TAB>value" lines, sorted by key, with \\ \n \t \r and \ddd escapes for the rest of the
// control characters - the same escapes lang_<code>.txt uses, so the client reads both with one unescape.
// Only top-level `KEY = "value";` assignments are taken (quoted, long-bracket and ..-concatenated literals);
// numbers, tables, functions and locals are skipped, a repeated key keeps its last value (Lua semantics).
// The header names the conversion locale so the client only uses the file as a fallback for that language.
namespace {
// If src at i opens a long bracket ([[ or [==[), returns its level and moves i past it; else -1, i unchanged.
int luaLongBracket(const std::string& src, size_t& i) {
    if (i >= src.size() || src[i] != '[') return -1;
    size_t j = i + 1;
    int level = 0;
    while (j < src.size() && src[j] == '=') { ++level; ++j; }
    if (j >= src.size() || src[j] != '[') return -1;
    i = j + 1;
    return level;
}
bool luaLongClose(const std::string& src, size_t i, int level) {   // src[i] == ']' and the matching ]==] follows
    size_t j = i + 1;
    int n = 0;
    while (j < src.size() && src[j] == '=') { ++n; ++j; }
    return n == level && j < src.size() && src[j] == ']';
}
void luaSkipSpaceAndComments(const std::string& src, size_t& i) {
    for (;;) {
        while (i < src.size() && std::isspace((unsigned char)src[i])) ++i;
        if (i + 1 >= src.size() || src[i] != '-' || src[i + 1] != '-') return;
        size_t j = i + 2;
        const int level = luaLongBracket(src, j);
        if (level < 0) {   // a line comment
            while (i < src.size() && src[i] != '\n') ++i;
            continue;
        }
        i = j;   // a block comment: to its closing bracket (or the end of the file)
        while (i < src.size() && !(src[i] == ']' && luaLongClose(src, i, level))) ++i;
        if (i < src.size()) i += (size_t)level + 2;
    }
}
// One Lua string literal at i (quoted or long-bracket); on success i is past it and out holds the value.
bool luaString(const std::string& src, size_t& i, std::string& out) {
    if (i >= src.size()) return false;
    if (src[i] == '[') {
        size_t j = i;
        const int level = luaLongBracket(src, j);
        if (level < 0) return false;
        i = j;
        if (i < src.size() && src[i] == '\n') ++i;   // Lua drops the first newline of a long string
        else if (i + 1 < src.size() && src[i] == '\r' && src[i + 1] == '\n') i += 2;
        out.clear();
        while (i < src.size() && !(src[i] == ']' && luaLongClose(src, i, level))) out += src[i++];
        if (i >= src.size()) return false;   // unterminated
        i += (size_t)level + 2;
        return true;
    }
    const char quote = src[i];
    if (quote != '"' && quote != '\'') return false;
    ++i;
    out.clear();
    while (i < src.size()) {
        const char c = src[i++];
        if (c == quote) return true;
        if (c == '\n' || c == '\r') return false;   // a raw newline ends a quoted string in Lua (a syntax error there)
        if (c != '\\') { out += c; continue; }
        if (i >= src.size()) return false;
        const char e = src[i++];
        switch (e) {
            case 'a': out += '\a'; break;
            case 'b': out += '\b'; break;
            case 'f': out += '\f'; break;
            case 'n': out += '\n'; break;
            case 'r': out += '\r'; break;
            case 't': out += '\t'; break;
            case 'v': out += '\v'; break;
            case '\n': out += '\n'; break;   // a backslash-newline is a newline in the value
            case '\r': if (i < src.size() && src[i] == '\n') ++i; out += '\n'; break;
            case 'z': while (i < src.size() && std::isspace((unsigned char)src[i])) ++i; break;
            case 'x': {
                int v = 0, n = 0;
                while (n < 2 && i < src.size() && std::isxdigit((unsigned char)src[i])) {
                    const char h = src[i++];
                    v = v * 16 + (std::isdigit((unsigned char)h) ? h - '0' : (std::tolower((unsigned char)h) - 'a' + 10));
                    ++n;
                }
                if (n) out += (char)v;
                break;
            }
            default:
                if (std::isdigit((unsigned char)e)) {   // \ddd, up to three decimal digits
                    int v = e - '0';
                    for (int n = 1; n < 3 && i < src.size() && std::isdigit((unsigned char)src[i]); ++n) v = v * 10 + (src[i++] - '0');
                    out += (char)(v & 0xFF);
                } else out += e;   // \\ \" \' and anything else: the character itself
                break;
        }
    }
    return false;   // unterminated
}
std::map<std::string, std::string> parseGlobalStrings(const std::string& srcIn) {
    std::string src = srcIn;
    if (src.size() >= 3 && (unsigned char)src[0] == 0xEF && (unsigned char)src[1] == 0xBB && (unsigned char)src[2] == 0xBF)
        src.erase(0, 3);   // a UTF-8 BOM
    std::map<std::string, std::string> kv;
    size_t i = 0;
    int depth = 0;         // { } nesting: table entries are not globals
    bool afterLocal = false;
    while (i < src.size()) {
        luaSkipSpaceAndComments(src, i);
        if (i >= src.size()) break;
        const char c = src[i];
        if (c == '{') { ++depth; ++i; afterLocal = false; continue; }
        if (c == '}') { if (depth > 0) --depth; ++i; afterLocal = false; continue; }
        if (c == '"' || c == '\'' || c == '[') {   // a string that is not an assignment value: skip it whole
            std::string dummy;
            size_t j = i;
            if (luaString(src, j, dummy)) { i = j; afterLocal = false; continue; }
            ++i;
            continue;
        }
        if (!(std::isalpha((unsigned char)c) || c == '_')) { ++i; continue; }
        const size_t k0 = i;
        while (i < src.size() && (std::isalnum((unsigned char)src[i]) || src[i] == '_')) ++i;
        const std::string key = src.substr(k0, i - k0);
        if (key == "local") { afterLocal = true; continue; }
        const bool local = afterLocal;
        afterLocal = false;
        size_t j = i;
        luaSkipSpaceAndComments(src, j);
        if (depth != 0 || local || j >= src.size() || src[j] != '=' || (j + 1 < src.size() && src[j + 1] == '=')) continue;
        ++j;
        luaSkipSpaceAndComments(src, j);
        std::string value, part;
        if (!luaString(src, j, value)) continue;   // a number / table / function / another global: not a text
        bool ok = true;
        for (;;) {   // "a" .. "b" .. [[c]]
            size_t k = j;
            luaSkipSpaceAndComments(src, k);
            if (k + 1 >= src.size() || src[k] != '.' || src[k + 1] != '.') break;
            k += 2;
            luaSkipSpaceAndComments(src, k);
            if (!luaString(src, k, part)) { ok = false; break; }   // concatenated with a non-literal: not a plain text
            value += part;
            j = k;
        }
        if (ok) kv[key] = value;
        i = j;
    }
    return kv;
}
std::string escapeGlobalValue(const std::string& s) {
    std::string o;
    for (const unsigned char c : s) {
        if (c == '\\') o += "\\\\";
        else if (c == '\n') o += "\\n";
        else if (c == '\t') o += "\\t";
        else if (c == '\r') o += "\\r";
        else if (c < 0x20 || c == 0x7F) { char b[8]; std::snprintf(b, sizeof b, "\\%03u", c); o += b; }
        else o += (char)c;
    }
    return o;
}
}  // namespace

bool exportGlobalStrings(const DataDir& data, const std::string& path, bool verbose) {
    std::vector<uint8_t> lua;
    if (!data.read("Interface\\FrameXML\\GlobalStrings.lua", lua)) {
        std::remove(path.c_str());   // no file in this conversion: a stale one from another language must not stay
        std::printf("  global strings: no Interface/FrameXML/GlobalStrings.lua in the archives (no globalstrings.txt)\n");
        (void)verbose;
        return true;
    }
    const std::map<std::string, std::string> kv = parseGlobalStrings(std::string(lua.begin(), lua.end()));
    std::string loc = gameLocaleDir();
    if (loc.empty()) loc = "auto";
    std::string out = "# globalstrings.txt: KEY<TAB>value from Interface/FrameXML/GlobalStrings.lua (locale " + loc +
                      "); \\\\ \\n \\t \\r \\ddd escapes\n";
    for (const auto& e : kv) out += e.first + "\t" + escapeGlobalValue(e.second) + "\n";
    if (!writeText(path, out)) return false;
    std::printf("  global strings: %zu written to %s (locale %s)\n", kv.size(), path.c_str(), loc.c_str());
    (void)verbose;
    return true;
}

}  // namespace w3d
