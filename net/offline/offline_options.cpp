// offline_options.cpp — WoWVita: the single-player realm's rules (Settings > Realm, offline_realm.conf).
#include "offline_options.hpp"

#include "../../common/save_paths.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cctype>
#include <cstring>
#include <string>

namespace w3n {
namespace offline {

namespace {

constexpr float kRates[] = {0.5f, 1.0f, 1.5f, 2.0f};
constexpr float kRespawn[] = {0.25f, 0.5f, 1.0f, 2.0f};   // (the respawn time: x0.25 = four times as fast)
constexpr float kRest[] = {0.0f, 0.5f, 1.0f, 2.0f};
constexpr float kAhRefresh[] = {0.5f, 1.0f, 2.0f, 3.0f, 4.0f, 6.0f, 8.0f, 12.0f};   // (hours of active play)
constexpr float kCitizens[] = {0.0f, 4.0f, 8.0f, 12.0f};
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
        {"Rate.Drop.Item", "Item drops", "Multiplies the chance of each item dropping", nullptr, &g_realm.dropItems, kRates, 4, 1.0f, false},
        {"Rate.Drop.Money", "Money drops", "Multiplies the money creatures drop", nullptr, &g_realm.dropMoney, kRates, 4, 1.0f, false},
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
        {"City.Citizens", "City citizens", "Extra people browsing and strolling in your own capitals. Experimental: turn it down if a city runs slowly", nullptr, &g_realm.cityCitizens, kCitizens, 4, 0.0f, false},
        {"Party.Hardcore", "Party Management", "Casual: new hires get scaling companion heirlooms. Hardcore: ordinary level gear to upgrade. Changes only affect newly hired companions.", &g_realm.partyHardcore, nullptr, nullptr, 0, 0, false},
    };
    n = (int)(sizeof t / sizeof t[0]);
    return t;
}

Opt* at(int i) {
    int n = 0;
    Opt* t = table(n);
    return i >= 0 && i < n ? &t[i] : nullptr;
}

int choiceIndex(const Opt& o) {
    int best = 0;
    for (int k = 0; k < o.nChoices; ++k)
        if (std::fabs(o.choices[k] - *o.f) < std::fabs(o.choices[best] - *o.f)) best = k;
    return best;
}

bool fileExists(const char* p) {
    if (FILE* f = std::fopen(p, "rb")) { std::fclose(f); return true; }
    return false;
}

}  // namespace

int realmOptionCount() { int n = 0; table(n); return n; }
const char* realmOptionName(int i) { const Opt* o = at(i); return o ? o->name : ""; }
const char* realmOptionHelp(int i) { const Opt* o = at(i); return o ? o->help : ""; }

const char* realmOptionValue(int i) {
    static char buf[16];
    const Opt* o = at(i);
    if (!o) return "";
    if (o->b) return o->b == &g_realm.partyHardcore ? (*o->b ? "Hardcore" : "Casual") : *o->b ? "On" : "Off";
    if (o->choices == kCitizens && *o->f < 0.5f) return "Off";
    if (o->choices == kCitizens) { std::snprintf(buf, sizeof buf, "%g", (double)*o->f); return buf; }
    std::snprintf(buf, sizeof buf, (o->choices == kDayLength || o->choices == kAhRefresh) ? "%g h" : "x%g", (double)*o->f);
    return buf;
}

bool realmOptionIsDefault(int i) {
    const Opt* o = at(i);
    if (!o) return true;
    return o->b ? *o->b == o->defB : std::fabs(*o->f - o->defF) < 0.001f;
}

void realmOptionCycle(int i, int dir) {
    Opt* o = at(i);
    if (!o) return;
    if (o->b) { *o->b = !*o->b; return; }
    const int k = choiceIndex(*o);
    *o->f = o->choices[((k + (dir < 0 ? -1 : 1)) % o->nChoices + o->nChoices) % o->nChoices];
}

void realmResetDefaults() {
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
    g_legacyCompanionAutoGear = true;
    FILE* f = std::fopen(path, "rb");
    if (!f) {   // Only the legacy durability switch still counts.
        g_durability = !fileExists(savepaths::versionFile("offline_durability_off.txt").c_str());
        return false;
    }
    char line[256];
    int n = 0;
    Opt* t = table(n);
    while (std::fgets(line, sizeof line, f)) {
        char* s = line;
        while (*s == ' ' || *s == '\t') ++s;
        if (*s == '#' || *s == ';' || !*s) continue;
        char* eq = std::strchr(s, '=');
        if (!eq) continue;
        std::string key(s, (size_t)(eq - s));
        while (!key.empty() && (key.back() == ' ' || key.back() == '\t')) key.pop_back();
        char* v = eq + 1;
        while (*v == ' ' || *v == '\t' || *v == '"') ++v;
        if (key == "Companion.AutoGear") {
            char w[8] = {};
            for (int c = 0; c < 7 && v[c] && v[c] != '\n' && v[c] != '\r' && v[c] != ' '; ++c) w[c] = (char)std::tolower((unsigned char)v[c]);
            g_legacyCompanionAutoGear = std::atoi(w) != 0 || !std::strcmp(w, "on") || !std::strcmp(w, "true") || !std::strcmp(w, "yes");
            continue;
        }
        // Map grid residency (vMaNGOS mangosd.conf keys, conf-only): GridUnload, GridCleanUpDelay (ms,
        // stock 300000, vMaNGOS clamps it to at least MIN_GRID_DELAY 60000), Visibility.Distance.* (the
        // grid activation distance, clamped like vMaNGOS to [45, a grid's width]).
        if (key == "GridUnload" || key == "GridCleanUpDelay" ||
            key == "Visibility.Distance.Continents" || key == "Visibility.Distance.Instances") {
            char* end = nullptr;
            const double x = std::strtod(v, &end);
            if (end != v && std::isfinite(x)) {
                if (key == "GridUnload") g_realm.gridUnload = x != 0;
                else if (key == "GridCleanUpDelay")
                    g_realm.gridCleanUpDelayMs = (uint32_t)std::max(60000.0, x);
                else if (key == "Visibility.Distance.Continents")
                    g_realm.visibilityContinents = (float)std::min(532.33, std::max(45.0, x));
                else
                    g_realm.visibilityInstances = (float)std::min(532.33, std::max(45.0, x));
            }
            continue;
        }
        for (int i = 0; i < n; ++i) {
            if (key != t[i].key) continue;
            if (t[i].b) {   // 1 / 0, on / off, true / false, yes / no (any case)
                char w[8] = {};
                for (int c = 0; c < 7 && v[c] && v[c] != '\n' && v[c] != '\r' && v[c] != ' '; ++c) w[c] = (char)std::tolower((unsigned char)v[c]);
                *t[i].b = std::atoi(w) != 0 || !std::strcmp(w, "on") || !std::strcmp(w, "true") || !std::strcmp(w, "yes");
            }
            else {
                char* end = nullptr;
                const float x = std::strtof(v, &end);
                // a value that is not a number keeps the default: atof read "banana" as 0,
                // silently zeroing a rate (no XP, instant respawns) on a hand-edited line
                if (end != v && std::isfinite(x) && x >= 0.0f && x <= 100.0f) {
                    const bool rate = t[i].choices == kRates || t[i].choices == kRest;
                    *t[i].f = rate && x > 2.0f ? 2.0f : x;
                }
            }
        }
    }
    std::fclose(f);
    return true;
}

bool realmSave(const char* path) {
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
            snprintf(line, sizeof line, "%s = %g\n\n", t[i].key, (double)(rate && value > 2.0f ? 2.0f : value));
        }
        text += line;
    }
    text += "# Map grid residency (vMaNGOS GridUnload / GridCleanUpDelay in ms, minimum 60000 /\n"
            "# Visibility.Distance.Continents / .Instances, the grid activation distance in yards).\n";
    snprintf(line, sizeof line, "GridUnload = %d\nGridCleanUpDelay = %u\n"
             "Visibility.Distance.Continents = %g\nVisibility.Distance.Instances = %g\n",
             g_realm.gridUnload ? 1 : 0, g_realm.gridCleanUpDelayMs,
             (double)g_realm.visibilityContinents, (double)g_realm.visibilityInstances);
    text += line;
    return savepaths::writeFileAtomic(path, text);
}

}  // namespace offline
}  // namespace w3n
