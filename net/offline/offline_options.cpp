// offline_options.cpp — WoWVita: the single-player realm's rules (Settings > Realm, offline_realm.conf).
#include "offline_options.hpp"

#include "../../common/save_paths.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <cerrno>
#include <cstring>
#include <string>

namespace w3n {
namespace offline {

namespace {

constexpr float kRates[] = {0.5f, 1.0f, 1.5f, 2.0f};
constexpr float kRespawn[] = {0.25f, 0.5f, 1.0f, 2.0f};   // (the respawn time: x0.25 = four times as fast)
constexpr float kRest[] = {0.0f, 0.5f, 1.0f, 2.0f};
constexpr float kAhRefresh[] = {0.5f, 1.0f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f, 12.0f};   // (hours of active play)
constexpr float kDayLength[] = {0.5f, 1.0f, 2.0f, 3.0f, 4.0f, 6.0f, 12.0f, 24.0f};   // (hours; 24 = the real clock)

struct Opt {
    const char* key;
    const char* name;
    const char* help;
    bool* b;        // a switch
    float* f;       // or a rate, one of the choices
    const float* choices;
    int nChoices;
    float defF;
    bool defB;
};

Opt* table(int& n) {
    static Opt t[] = {
        {"Durability", "Durability", "Gear wears on death and in combat; repairs cost", &g_durability, nullptr, nullptr, 0, 0, true},
        {"Rate.XP.Kill", "XP from kills", "Multiplies the experience for killing creatures", nullptr, &g_realm.xpKill, kRates, 4, 1.0f, false},
        {"Rate.XP.Quest", "XP from quests", "Multiplies the experience quests give", nullptr, &g_realm.xpQuest, kRates, 4, 1.0f, false},
        {"Rate.Drop.Item", "Item drops", "Multiplies ungrouped loot chances (kills, chests, pockets, gathering, quest drops); group shares unchanged while Loot groups is on", nullptr, &g_realm.dropItems, kRates, 4, 1.0f, false},
        {"Rate.Drop.Money", "Money drops", "Multiplies loot money (kills, chests, pickpocketing) and max-level quest gold; quest money rewards unchanged", nullptr, &g_realm.dropMoney, kRates, 4, 1.0f, false},
        {"Rate.Respawn", "Respawn time", "x0.5 = creatures come back twice as fast", nullptr, &g_realm.respawn, kRespawn, 4, 1.0f, false},
        {"Group.XP", "Group XP", "Companions share kill XP like a group; off: full solo XP", &g_realm.groupXp, nullptr, nullptr, 0, 0, true},
        {"Companion.Pets", "Companion pets", "Hunters and warlocks keep a pet, shamans drop totems", &g_realm.companionPets, nullptr, nullptr, 0, 0, true},
        {"AuctionHouseBot", "Auction house market", "Stocked auction houses that buy your fairly priced auctions", &g_realm.auctionBot, nullptr, nullptr, 0, 0, true},
        {"AuctionHouse.Refresh", "Market refresh", "Hours of play between auction house restocks (and sales)", nullptr, &g_realm.auctionRefresh, kAhRefresh, 8, 2.0f, false},
        {"Companion.CrowdControl", "Companion crowd control", "Companions sheep, shackle, banish or trap a second enemy", &g_realm.companionCc, nullptr, nullptr, 0, 0, true},
        {"DeathSickness", "Res. sickness", "Spirit healer resurrection weakens you (level 11+)", &g_realm.deathSickness, nullptr, nullptr, 0, 0, true},
        {"Guards.Help", "Guards help", "Guards attack hostile mobs that attack you", &g_realm.guardsHelp, nullptr, nullptr, 0, 0, true},
        {"Critters.Flee", "Critters flee", "A hurt critter runs instead of standing there", &g_realm.crittersFlee, nullptr, nullptr, 0, 0, true},
        {"ItemSets", "Set bonuses", "Wearing enough of an item set gives its bonus", &g_realm.itemSets, nullptr, nullptr, 0, 0, true},
        {"Loot.Groups", "Loot groups", "One item of a loot group per kill; off: each rolls alone", &g_realm.lootGroups, nullptr, nullptr, 0, 0, true},
        {"Rate.XP.Explore", "XP exploring", "Multiplies the experience for discovering places", nullptr, &g_realm.xpExplore, kRates, 4, 1.0f, false},
        {"Rate.Rest", "Rested XP", "How fast rest builds up (inns, capitals, logged out); x0 = none", nullptr, &g_realm.rest, kRest, 4, 1.0f, false},
        {"Raid.MCRunes", "Molten Core runes", "Majordomo comes only once the seven runes are doused with Aqual Quintessence", &g_realm.mcRunes, nullptr, nullptr, 0, 0, true},
        {"Time.DayLength", "Day length", "Real hours one day and night take (24 = the real clock, like a realm)", nullptr, &g_realm.dayLength, kDayLength, 8, 2.0f, false},
        {"Raid.Lockouts", "Raid lockouts", "Raid bosses stay dead until the raid resets (7 / 5 / 3 days)", &g_realm.raidLockouts, nullptr, nullptr, 0, 0, false},
        {"Holidays", "Holidays", "Winter Veil, Hallow's End, the Darkmoon Faire ... come and go by the console's date and time", &g_realm.holidays, nullptr, nullptr, 0, 0, true},
        {"Party.Hardcore", "Party Management", "Casual: heirlooms for new hires, repairs 1/4. Hardcore: ordinary gear for new hires, repairs 1/2.", &g_realm.partyHardcore, nullptr, nullptr, 0, 0, false},
    };
    n = (int)(sizeof t / sizeof t[0]);
    return t;
}

Opt* at(int i) {
    int n = 0;
    Opt* t = table(n);
    return i >= 0 && i < n ? &t[i] : nullptr;
}

// A switch word: 1 / 0 (any number), on / off, true / false, yes / no (any case). Anything
// else is not a value: parsed stays false and the caller keeps the default, instead of a
// hand-edited "banana" reading as off. A number is read digit by digit, so a long one
// ("00000001", past any integer type) still reads as what it says, never truncated to 0.
bool switchValue(const std::string& w, bool& parsed) {
    if (w == "on" || w == "true" || w == "yes" || w == "y" || w == "t") { parsed = true; return true; }
    if (w == "off" || w == "false" || w == "no" || w == "n" || w == "f") { parsed = true; return false; }
    size_t i = (w.size() > 1 && (w[0] == '+' || w[0] == '-')) ? 1 : 0;
    if (i < w.size()) {
        bool any = false, digits = false;
        for (; i < w.size() && w[i] >= '0' && w[i] <= '9'; ++i) { digits = true; any = any || w[i] != '0'; }
        if (i < w.size() && (w[i] == '.' || w[i] == ',')) {   // "0.0" / "0,0" is off, "0.5" on
            ++i;
            for (; i < w.size() && w[i] >= '0' && w[i] <= '9'; ++i) { digits = true; any = any || w[i] != '0'; }
        }
        if (digits && i < w.size() && (w[i] == 'e' || w[i] == 'E')) {
            size_t j = i + 1;
            if (j < w.size() && (w[j] == '+' || w[j] == '-')) ++j;
            bool expDigits = false;
            for (; j < w.size() && w[j] >= '0' && w[j] <= '9'; ++j) expDigits = true;
            if (expDigits) i = j;
        }
        if (digits && i == w.size()) { parsed = true; return any; }
    }
    parsed = false;
    return false;
}

// The first word of a value: quotes around it are not part of it, and a tab, a comment
// (# or ;) or a closing quote ends it - "1\t# fast", "\"on\"", "off; note" all read whole.
// Anything else after the word ("on banana") is trailing junk: not a value as
// written, so the caller keeps the line whole instead of sealing the rest away.
bool trailingOk(const char* p) {
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == '"' || *p == '\'') ++p;
    return !*p || *p == '#' || *p == ';';
}
bool parseSwitch(const char* v, bool& out) {
    while (*v == ' ' || *v == '\t' || *v == '"' || *v == '\'') ++v;
    std::string w;
    for (; *v && *v != ' ' && *v != '\t' && *v != '\r' && *v != '\n' && *v != '#' && *v != ';' && *v != '"' && *v != '\''; ++v)
        w += (char)std::tolower((unsigned char)*v);
    bool parsed = false;
    const bool val = switchValue(w, parsed);
    if (!parsed || !trailingOk(v)) return false;
    out = val;
    return true;
}

bool fileExists(const char* p) {
    if (FILE* f = std::fopen(p, "rb")) { std::fclose(f); return true; }
    return false;
}

}  // namespace

// A hand-edited number as written: a comma decimal, and an exponent past double
// range ("1e999") is a huge number to clamp, not a non-number to drop; one past
// the small end ("1e-9999") is still nonzero as written, clamping to the nearest
// end instead of the zero it underflows to. Trailing junk ("2banana", "1.2.3")
// is not a value, and nan/inf spelled out stay non-values.
bool parseNumber(const char* v, double& out) {
    std::string t(v);
    {   // quotes around the number are not part of it ("1,5" / '2' read as written)
        size_t i = 0;
        while (i < t.size() && (t[i] == ' ' || t[i] == '\t' || t[i] == '"' || t[i] == '\'')) ++i;
        t.erase(0, i);
    }
    size_t signAt = 0;
    {   // a leading comma decimal (",5" / "-,5")
        size_t i = 0;
        while (i < t.size() && (t[i] == ' ' || t[i] == '\t' || t[i] == '"')) ++i;
        signAt = i;
        if (i < t.size() && (t[i] == '+' || t[i] == '-')) ++i;
        if (i + 1 < t.size() && t[i] == ',' && std::isdigit((unsigned char)t[i + 1])) t[i] = '.';
    }
    for (size_t i = 1; i + 1 < t.size(); ++i)
        if (t[i] == ',' && std::isdigit((unsigned char)t[i - 1]) && std::isdigit((unsigned char)t[i + 1])) { t[i] = '.'; break; }
    char* end = nullptr;
    errno = 0;
    const double x = std::strtod(t.c_str(), &end);
    if (end == t.c_str() || !trailingOk(end)) return false;
    if (errno == ERANGE && x == 0.0) { out = signAt < t.size() && t[signAt] == '-' ? -1e-30 : 1e-30; return true; }
    if (std::isfinite(x)) { out = x; return true; }
    if (errno == ERANGE) { out = x < 0 ? -1e30 : 1e30; return true; }
    return false;
}
bool keyIs(const std::string& key, const char* want) {
    size_t n = 0;
    while (want[n]) ++n;
    if (key.size() != n) return false;
    for (size_t i = 0; i < n; ++i)
        if (std::tolower((unsigned char)key[i]) != std::tolower((unsigned char)want[i])) return false;
    return true;
}
// The shortest decimal that reads back as the same float, so a hand-edited
// visibility distance survives a save at the precision it was written.
std::string fmtFloat(float v) {
    char b[96];
    for (int prec = 1; prec <= 9; ++prec) {
        std::snprintf(b, sizeof b, "%.*g", prec, (double)v);
        if (std::strtof(b, nullptr) == v) break;
    }
    std::string out(b);
    if (out.find_first_of("eE") != std::string::npos) {
        // A conf a player edits by hand says 0.00001, not 1e-05: expand the scientific
        // form when a plain decimal still reads back as the same float.
        for (int prec = 0; prec <= 15; ++prec) {
            std::snprintf(b, sizeof b, "%.*f", prec, (double)v);
            std::string plain(b);
            if (plain.find('.') != std::string::npos) {
                while (!plain.empty() && plain.back() == '0') plain.pop_back();
                if (!plain.empty() && plain.back() == '.') plain.pop_back();
            }
            if (std::strtof(plain.c_str(), nullptr) == v) return plain;
        }
    }
    return out;
}
bool& loadedFlag() { static bool loaded = false; return loaded; }
std::string& preservedLines() { static std::string p; return p; }   // unknown keys / comments, written back verbatim

int realmOptionCount() { int n = 0; table(n); return n; }
const char* realmOptionName(int i) { const Opt* o = at(i); return o ? o->name : ""; }
const char* realmOptionHelp(int i) { const Opt* o = at(i); return o ? o->help : ""; }

const char* realmOptionValue(int i) {
    static char buf[16];
    const Opt* o = at(i);
    if (!o) return "";
    if (o->b) return o->b == &g_realm.partyHardcore ? (*o->b ? "Hardcore" : "Casual") : *o->b ? "On" : "Off";
    std::snprintf(buf, sizeof buf, (o->choices == kDayLength || o->choices == kAhRefresh) ? "%g h" : "x%g", (double)*o->f);
    return buf;
}

bool realmOptionIsDefault(int i) {
    const Opt* o = at(i);
    if (!o) return true;
    return o->b ? *o->b == o->defB : std::fabs(*o->f - o->defF) < 0.001f;
}

void realmEnsureLoaded() {
    if (!loadedFlag()) realmLoad();
}

void realmOptionCycle(int i, int dir) {
    realmEnsureLoaded();   // a tap before offline ever started steps the saved rule, not the default over the whole conf
    Opt* o = at(i);
    if (!o) return;
    if (o->b) { *o->b = !*o->b; return; }
    // the next choice past the current value (choices ascend): a hand-edited value between
    // two choices steps to the next one, instead of nearest-choice-plus-one skipping it
    if (dir < 0) {
        const float cur = *o->f;
        *o->f = o->choices[o->nChoices - 1];
        for (int k = o->nChoices - 1; k >= 0; --k)
            if (o->choices[k] < cur - 0.001f) { *o->f = o->choices[k]; break; }
    } else {
        const float cur = *o->f;
        *o->f = o->choices[0];
        for (int k = 0; k < o->nChoices; ++k)
            if (o->choices[k] > cur + 0.001f) { *o->f = o->choices[k]; break; }
    }
}

void realmResetDefaults() {
    loadedFlag() = true;   // stock on purpose: ensure-loaded must not reload the conf over it
    g_legacyCompanionAutoGear = true;   // the stock reset resets it too, like every other rule it writes back
    g_socialAggro = true;
    g_realm.fallDamage = true;
    g_realm.drowning = true;
    g_realm.raidAllies = true;
    g_realm.raidSize = 40.0f;
    g_realm.gridUnload = true;
    g_realm.gridCleanUpDelayMs = 300000;
    g_realm.visibilityContinents = 100.0f;
    g_realm.visibilityInstances = 170.0f;
    int n = 0;
    Opt* t = table(n);
    for (int i = 0; i < n; ++i) {
        if (t[i].b) *t[i].b = t[i].defB;
        else *t[i].f = t[i].defF;
    }
}

bool realmLoad(const char* path) {
    const std::string def = savepaths::versionFile("offline_realm.conf");
    if (!path) { savepaths::migrateKnownSaveFiles(); path = def.c_str(); }   // adopt old realm rules + switch files
    realmResetDefaults();
    preservedLines().clear();
    if (savepaths::pathIsDirectory(path)) {   // a folder is not an empty conf (the legacy switch still counts)
        g_durability = !fileExists(savepaths::versionFile("offline_durability_off.txt").c_str());
        return false;
    }
    FILE* f = std::fopen(path, "rb");
    if (!f) {   // Only the legacy durability switch still counts.
        g_durability = !fileExists(savepaths::versionFile("offline_durability_off.txt").c_str());
        return false;
    }
    std::string line;
    int n = 0;
    Opt* t = table(n);
    savepaths::BoundedLineReader reader(f, 256 * 1024, 8192);
    auto keepLine = [&](const std::string& l) {   // no cap of its own: drainTail below keeps what the reader could not parse
        std::string& p = preservedLines();
        p += l; if (l.empty() || l.back() != '\n') p += '\n';
    };
    // the comments realmSave itself writes are not preserved (they would duplicate every save)
    auto generatedComment = [&](const std::string& l) {
        std::string t = l;
        while (!t.empty() && (t.back() == '\n' || t.back() == '\r' || t.back() == ' ' || t.back() == '\t')) t.pop_back();
        size_t b = t.find_first_not_of(" \t");
        if (b) t = t.substr(b == std::string::npos ? t.size() : b);
        // Exact lines only: a player's own "# Switches: mine" note is theirs, not generated.
        if (t == "# WoWVita single-player realm rules (like mangosd.conf). Settings > Realm changes them in game." ||
            t == "# Switches: 1 on, 0 off. Beneficial XP and drop rates: maximum 2 (1 = stock vMaNGOS)." ||
            t == "# Old realm-wide companion AutoGear switch: now each companion's own setting; kept only to carry it over from an older save." ||
            t == "# Map grid residency (vMaNGOS GridUnload / GridCleanUpDelay in ms, minimum 60000 /" ||
            t == "# Visibility.Distance.Continents / .Instances, the grid activation distance in yards).") return true;
        for (int i = 0; i < n; ++i) if (t == std::string("# ") + table(n)[i].help) return true;
        // Help wording an older build generated (Party Management, shortened since):
        // stale generated text is not the player's own note, so it does not ride
        // along beside the current help line forever.
        if (t == "# Casual: new hires get scaling companion heirlooms. Hardcore: ordinary level gear to upgrade. "
                 "Changes only affect newly hired companions.") return true;
        if (t == "# Casual: scaling heirlooms for new hires. Hardcore: ordinary gear to upgrade. New hires only.") return true;
        if (t == "# Casual: scaling heirlooms for new hires, companion repairs 1/4. Hardcore: ordinary gear, repairs 1/2.") return true;
        if (t == "# Multiplies ungrouped loot chances (kills, chests, pockets, gathering, quest drops); group shares unchanged") return true;
        return false;
    };
    bool durabilitySeen = false;
    auto processLine = [&](std::string line, bool tail) {   // whole, past 255 chars too: a long note is preserved, not skipped
        const std::string rawLine(line);
        char* s = line.data();
        if ((unsigned char)s[0] == 0xEF && (unsigned char)s[1] == 0xBB && (unsigned char)s[2] == 0xBF)
            s += 3;   // a UTF-8 BOM (a Windows editor's save) is not part of the first key
        while (*s == ' ' || *s == '\t') ++s;
        if (*s == '#' || *s == ';' || !*s || *s == '\n' || *s == '\r') {
            if ((*s == '#' || *s == ';') && !generatedComment(rawLine)) keepLine(rawLine);   // the player's own comments survive a save
            return;
        }
        char* eq = std::strchr(s, '=');
        if (!eq) { keepLine(rawLine); return; }   // a torn line is kept, not sealed away
        std::string key(s, (size_t)(eq - s));
        while (!key.empty() && (key.back() == ' ' || key.back() == '\t' || key.back() == '"')) key.pop_back();
        while (!key.empty() && (key.front() == ' ' || key.front() == '\t' || key.front() == '"')) key.erase(key.begin());
        char* v = eq + 1;
        while (*v == ' ' || *v == '\t' || *v == '"') ++v;
        auto keepTrailingComment = [&]() {
            for (const char* q = v; *q; ++q)
                if (*q == '#' || *q == ';') { keepLine(std::string(q)); break; }
        };
        // Retired rules (once in the table, since removed): kept as a marked comment on
        // save, never as a live-looking line a hand edit would expect to work.
        if (keyIs(key, "City.Citizens") || keyIs(key, "Damage.Fall") || keyIs(key, "Drowning") ||
            keyIs(key, "Raid.Allies") || keyIs(key, "Raid.Size") || keyIs(key, "SocialAggro")) {
            std::string kept = rawLine;
            while (!kept.empty() && (kept.back() == '\n' || kept.back() == '\r')) kept.pop_back();
            const size_t b = kept.find_first_not_of(" \t");
            keepLine("# retired (no longer used): " + (b == std::string::npos ? kept : kept.substr(b)));
            return;
        }
        if (keyIs(key, "Companion.AutoGear")) {
            bool val = false;
            const bool parsed = parseSwitch(v, val);
            if (parsed) { g_legacyCompanionAutoGear = val; if (tail) keepLine("# " + rawLine); else keepTrailingComment(); }
            else keepLine(rawLine);   // unreadable: kept as written, not sealed away by the next save
            return;
        }
        // Map grid residency (vMaNGOS mangosd.conf keys, conf-only): GridUnload, GridCleanUpDelay (ms,
        // stock 300000, vMaNGOS clamps it to at least MIN_GRID_DELAY 60000), Visibility.Distance.* (the
        // grid activation distance, clamped like vMaNGOS to [45, a grid's width]).
        if (keyIs(key, "GridUnload") || keyIs(key, "GridCleanUpDelay") ||
            keyIs(key, "Visibility.Distance.Continents") || keyIs(key, "Visibility.Distance.Instances")) {
            bool parsed = false;
            if (keyIs(key, "GridUnload")) {   // a switch like the rest: off/on/0.0 read as written
                bool val = false;
                parsed = parseSwitch(v, val);
                if (parsed) g_realm.gridUnload = val;
            } else {
                double x = 0;
                parsed = parseNumber(v, x);
                if (parsed) {
                    if (keyIs(key, "GridCleanUpDelay"))   // clamped before the cast: a huge hand-edited value overflowed it
                        g_realm.gridCleanUpDelayMs = (uint32_t)std::llround(std::min(2147483647.0, std::max(60000.0, x)));
                    else if (keyIs(key, "Visibility.Distance.Continents"))
                        g_realm.visibilityContinents = (float)std::min(532.33, std::max(45.0, x));
                    else
                        g_realm.visibilityInstances = (float)std::min(532.33, std::max(45.0, x));
                }
            }
            if (parsed && tail) keepLine("# " + rawLine);   // past the cap: never read, and a save must not make it live
            else if (parsed) keepTrailingComment();
            else keepLine(rawLine);   // unreadable (a switch word on a number, say): kept as written
            return;
        }
        bool known = false, parsed = false;
        for (int i = 0; i < n; ++i) {
            if (keyIs(key, t[i].key)) known = true;
            if (!keyIs(key, t[i].key)) continue;
            if (t[i].b) {   // 1 / 0, on / off, true / false, yes / no (any case); anything else keeps the default
                bool val = false;
                parsed = parseSwitch(v, val);
                if (parsed) *t[i].b = val;
            }
            else {
                double xd = 0;
                // a value that is not a number keeps the default: atof read "banana" as 0,
                // silently zeroing a rate (no XP, instant respawns) on a hand-edited line
                parsed = parseNumber(v, xd);
                if (parsed) {
                    const float x = (float)xd;
                    // past the range clamps to the nearest end (then the per-choice clamps
                    // below), instead of dropping to the default: 1000 read as the page's
                    // maximum, -5 as its minimum, not as stock
                    const float cx = std::min(100.0f, std::max(0.0f, x));
                    const bool rate = t[i].choices == kRates || t[i].choices == kRest;
                    *t[i].f = rate && cx > 2.0f ? 2.0f : cx;
                    if (t[i].choices == kAhRefresh) *t[i].f = std::min(12.0f, std::max(0.5f, *t[i].f));
                    if (t[i].choices == kDayLength) *t[i].f = std::min(24.0f, std::max(0.25f, *t[i].f));
                    if (t[i].choices == kRespawn) *t[i].f = std::min(2.0f, std::max(0.25f, *t[i].f));   // the page's own range: 0 was instant respawns, 100 near-empty zones
                }
            }
        }
        if (parsed && keyIs(key, "Durability")) durabilitySeen = true;
        if (tail && known && parsed) keepLine("# " + rawLine);   // past the cap it never applied; commented, it cannot override the rules above it after a save
        else if (!known || !parsed) keepLine(rawLine);   // unknown, or unreadable as written: written back as-is, not sealed away
        else keepTrailingComment();
        };
    while (reader.nextLine(line)) processLine(line, false);
    {
        // Past the caps (pad.txt has the same rule): notes ride through whole, a
        // valid known-key line there is kept as a comment so a save cannot make
        // it live over the rules above it, and its values roll back - the cap
        // still bounds what is read.
        std::string tailText = reader.byteCapped() ? line : std::string();
        tailText += reader.drainTail();
        if (!tailText.empty()) {
            const auto realmBefore = g_realm;
            const bool durabilityBefore = g_durability, legacyGearBefore = g_legacyCompanionAutoGear;
            const bool seenBefore = durabilitySeen;
            for (size_t at = 0; at < tailText.size();) {
                const size_t e = tailText.find('\n', at);
                const size_t n = e == std::string::npos ? tailText.size() - at : e - at + 1;
                processLine(tailText.substr(at, n), true);
                at += n;
            }
            g_realm = realmBefore;
            g_durability = durabilityBefore;
            g_legacyCompanionAutoGear = legacyGearBefore;
            durabilitySeen = seenBefore;
        }
    }
    // A conf from before the Durability row (or with the row deleted) never said:
    // the legacy switch file is still the player's word, not silently back on.
    if (!durabilitySeen)
        g_durability = !fileExists(savepaths::versionFile("offline_durability_off.txt").c_str());
    std::fclose(f);
    return true;
}

bool realmSave(const char* path) {
    if (!path) realmEnsureLoaded();   // never write defaults over a conf nobody read yet
    const std::string def = savepaths::versionFile("offline_realm.conf");
    if (!path) { savepaths::ensureVersionSaveDir(); path = def.c_str(); }
    std::string text =
        "# WoWVita single-player realm rules (like mangosd.conf). Settings > Realm changes them in game.\n"
        "# Switches: 1 on, 0 off. Beneficial XP and drop rates: maximum 2 (1 = stock vMaNGOS).\n\n";
    text += "# Old realm-wide companion AutoGear switch: now each companion's own setting; kept only to carry it over from an older save.\n"
            "Companion.AutoGear = " + std::to_string(g_legacyCompanionAutoGear ? 1 : 0) + "\n\n";
    int n = 0;
    Opt* t = table(n);
    char line[512];
    for (int i = 0; i < n; ++i) {
        snprintf(line, sizeof line, "# %s\n", t[i].help);
        text += line;
        if (t[i].b) snprintf(line, sizeof line, "%s = %d\n\n", t[i].key, *t[i].b ? 1 : 0);
        else {
            const bool rate = t[i].choices == kRates || t[i].choices == kRest;
            const float value = *t[i].f;
            const float shown = t[i].choices == kRespawn ? std::min(2.0f, std::max(0.25f, value)) : value;
            snprintf(line, sizeof line, "%s = %s\n\n", t[i].key, fmtFloat(rate && shown > 2.0f ? 2.0f : shown).c_str());
        }
        text += line;
    }
    text += "# Map grid residency (vMaNGOS GridUnload / GridCleanUpDelay in ms, minimum 60000 /\n"
            "# Visibility.Distance.Continents / .Instances, the grid activation distance in yards).\n";
    snprintf(line, sizeof line, "GridUnload = %d\nGridCleanUpDelay = %u\n"
             "Visibility.Distance.Continents = %s\nVisibility.Distance.Instances = %s\n",
             g_realm.gridUnload ? 1 : 0, g_realm.gridCleanUpDelayMs,
             fmtFloat(g_realm.visibilityContinents).c_str(), fmtFloat(g_realm.visibilityInstances).c_str());
    text += line;
    text += preservedLines();
    return savepaths::writeFileAtomic(path, text);
}

}  // namespace offline
}  // namespace w3n
