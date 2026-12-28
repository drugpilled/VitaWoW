// offline_options.hpp — WoWVita: the single-player realm's rules, like a server owner's mangosd.conf.
// Every rule the player may want differently from stock vMaNGOS is one option here: the Settings > Realm page cycles
// them, offline_realm.conf keeps them (key = value lines, comments with #), and the world reads the globals below.
#pragma once

#include <cstdint>

namespace w3n {
namespace offline {

// Social aggro (vMaNGOS CallAssistance / CallForHelp): a pulled creature's same-faction neighbours within 10 yd join
// 1.5 s later, and a creature dragged 10 yd from home calls for help. On by default (stock vMaNGOS).
inline bool g_socialAggro = true;
// Durability (vMaNGOS Player::DurabilityLoss*): gear loses 10 % on death, 25 % more at a spirit healer, a point now and
// then in combat; at 0 it is broken (no stats) until repaired. Off: gear never wears and shows full.
inline bool g_durability = true;

// The rest of the realm (offline_options.cpp has the table, its names and the file).
struct RealmRules {
    float xpKill = 1.0f, xpQuest = 1.0f;     // Rate.XP.Kill / Rate.XP.Quest
    float dropItems = 1.0f, dropMoney = 1.0f; // Rate.Drop.Item.* / Rate.Drop.Money
    float respawn = 1.0f;                    // creature respawn time multiplier (1 = the database's times)
    bool groupXp = true;        // companions count as a group for kill XP (vMaNGOS Group::RewardGroupAtKill), else solo XP
    bool companionPets = true;  // hunter / warlock companions keep a pet, shamans drop totems (partybots)
    bool companionCc = true;
    bool auctionBot = true;     // the auction house market (docs/AUCTION_HOUSE_DESIGN.md): generated stock, the player's auctions sell at refreshes
    float auctionRefresh = 2.0f; // AuctionHouse.Refresh: hours of active play between the market's refreshes    // batch D: companions crowd-control a second enemy (Polymorph, Shackle, traps ...)
    bool deathSickness = true;  // resurrection sickness at the spirit healer (level 11+)
    bool guardsHelp = true;     // GuardAI: guards attack mobs hostile to players near them
    bool crittersFlee = true;   // CritterAI: a hurt critter runs
    bool itemSets = true;       // item set bonuses
    bool lootGroups = true;     // one item of a loot group per kill (off: every entry rolls on its own)
    float xpExplore = 1.0f;     // Rate.XP.Explore
    float rest = 1.0f;          // Rate.Rest.* (0: no rested XP)
    bool fallDamage = true;     // Rate.Damage.Fall (on = x1)
    bool drowning = true;       // breath, deep-water fatigue, lava (MirrorTimer.*)
    bool raidAllies = true;     // batch H: a raid fills with temporary allies when you enter it (they leave with you)
    float raidSize = 40.0f;     // batch H: the most a raid holds here (the raid's own limit at most) - fewer is lighter on the Vita
    bool mcRunes = true;        // batch J: Molten Core's runes must be doused (Aqual Quintessence) for Majordomo (vMaNGOS go_rune_MC)
    bool raidLockouts = false;
    bool holidays = true;       // WoWVita: the holidays (Winter Veil, Hallow's End ...) come and go by the console's date (vMaNGOS game_event)
    bool partyHardcore = false;   // Party Management: false Casual (heirloom starting gear), true Hardcore (ordinary recruitment gear)
    float cityCitizens = 0.0f;  // stage 1 of the pseudo players (offline_citizens.cpp): the most citizens about in your own capitals; 0 = off
    float dayLength = 2.0f;     // WoWVita: real hours a game day takes (the sky, the light); a realm keeps the real clock (24)
    // Map grid residency (vMaNGOS GridUnload / GridCleanUpDelay / Visibility.Distance.*): conf-only keys,
    // not Settings > Realm rows. A grid a DB script loaded a creature into stays resident this long after
    // the player leaves its neighbourhood (stock: 5 minutes, minimum 1 minute in the conf).
    bool gridUnload = true;
    uint32_t gridCleanUpDelayMs = 300000;
    float visibilityContinents = 100.0f;   // grid activation distance, continents (vMaNGOS default; was 90)
    float visibilityInstances = 170.0f;    // ... and instances
};
inline RealmRules g_realm;
// The old realm-wide "Companion.AutoGear" switch, replaced by each companion's own AutoGear. Only read from the conf (and
// written back unchanged) so a save older than version 29 can carry it over to its companions once.
inline bool g_legacyCompanionAutoGear = true;

// Per-version (offline is classic-only): saves/classic/offline_realm.conf. nullptr path = that file.
// (the first two switches' old files: present = off; read when there is no offline_realm.conf yet)


// The options as a list (for the Realm page): a name, the value as text, a short help line; cycle() steps the value.
int realmOptionCount();
const char* realmOptionName(int i);
const char* realmOptionHelp(int i);
const char* realmOptionValue(int i);   // "On" / "Off" / "x2" ...
bool realmOptionIsDefault(int i);
void realmOptionCycle(int i, int dir);  // +1 next value, -1 previous
void realmResetDefaults();
bool realmLoad(const char* path = nullptr);   // false: no file (the defaults, and the old switch files)
bool realmSave(const char* path = nullptr);

}  // namespace offline
}  // namespace w3n
