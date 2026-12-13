// offline_save.hpp — compact, versioned, checksummed persistence for the offline profile.
//
// The whole offline profile is small (the player, four companions, quest log, party commands).
// The world itself is *not* stored: creatures, loot and templates come from the immutable .w3do pack
// and are reconstructed on load; only deliberate world changes (a killed quest target, a completed
// quest) live in the save.
//
// Writes are journaled and atomic from the caller's point of view:
//   1. the new file is written to <path>.tmp and closed (the SD card flushes on close),
//   2. the previous <path> is renamed to <path>.bak,
//   3. <path>.tmp is renamed over <path>.
// A power loss at any step leaves <path> or <path>.bak readable; the loader falls back to .bak
// when the main file is missing or fails its checksum. The format is versioned and migrated.
#pragma once

#include <array>
#include <string>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

constexpr uint16_t kQuestCompanionCount = 36;
constexpr uint16_t kSaveVersion = 33;   // 33: contracts per character; 32: intro cinematic flags with companion records; 31: temporary instant recruitment quests; 30: authored quest-chain objective migration; 29: quest-companion assignment; 27: per-character cohesion / wardrobe plus appearance-only profile overrides; 26: contracted raid-party profiles; 25: Ritual of Summoning mark; 24: item properties; 23: buffs and cooldowns; 22: bank bags; 21: worn bags; 20: per-character hearthstone; 19: flight; 18: raid lockouts; 17: bank, auctions, mail; 16: pet loyalty; 15: enchantments; 14: bag flags; 13: failed quests; 12: explored zones, rest; 11: ghost corpse; 10: pet; 9: given companion items; 8: durability; 7: exploration objectives; 2: per-character quests; 3: spell book; 4: skills and talent resets;
                                       // 5: flight paths known, the hearthstone's bind point; 6: reputation, mail

struct OfflineSaveData {
    uint32_t version = kSaveVersion;
    uint32_t seed = 0x57334F46u;      // world seed: the same save replays the same spawn rolls
    uint32_t playTimeSec = 0;
    // Up to four local characters (the glue character screen lists them). 'player' is a working copy
    // of roster[active] for the world; it is written back before saving.
    std::array<CharacterProfile, 4> roster{};
    uint8_t rosterCount = 0;
    uint8_t active = 0;
    CharacterProfile player;
    std::array<CharacterProfile, kMaxParty> bots{};
    std::array<CharacterProfile, kRaidReserveCount> raidParty{};  // one paid contract; deployed only inside raids
    std::array<std::array<CharacterProfile, kMaxParty>, 4> rosterBots{}; // v33: party contracts by character
    std::array<std::array<CharacterProfile, kRaidReserveCount>, 4> rosterRaidParty{};
    std::array<std::array<uint32_t, kMaxParty>, 4> rosterBotGiven{};
    struct Outfit { bool valid = false; std::array<uint32_t, 19> appearance{}; };
    struct CharacterProgress {
        uint16_t cohesionLevel = 1;
        uint32_t cohesionXp = 0;
        uint64_t companionXpBuffUntil = 0, cohesionXpBuffUntil = 0; // Unix seconds
        std::vector<uint32_t> unlockedAppearances;
        std::array<Outfit, 10> outfits{}; // the ten paid outfit presets
        std::array<uint32_t, 3> quickBindSpell{};
        std::array<uint8_t, 3> quickBindCompanion{};
    };
    std::array<CharacterProgress, 4> rosterProgress{};
    std::array<std::vector<CharacterProfile>, 4> rosterCompanions{}; // v28, owned per player
    PartyCommandState commands{};
    std::vector<QuestLogEntry> quests;            // (version 1: one log for the save; read into the active character's)
    // WoWVita (version 2): per character (roster slot)
    std::array<std::vector<QuestLogEntry>, 4> rosterQuests{};
    std::array<std::vector<uint32_t>, 4> rosterDone{};
    // version 3: each character's spell book (whole spells) and action bar (120 buttons: action | type << 24)
    std::array<std::vector<uint32_t>, 4> rosterBook{};
    std::array<std::vector<uint32_t>, 4> rosterBar{};
    // version 4: skills (skill, value | max << 16 pairs) and the talent respec multiplier / its day
    std::array<std::vector<uint32_t>, 4> rosterSkills{};
    std::array<uint8_t, 4> rosterTalentResets{};
    std::array<uint32_t, 4> rosterTalentResetDay{};
    // version 5: known flight paths (vMaNGOS taximask, bit node - 1) and the bind point (map 0xFFFFFFFF: never bound)
    struct Bind { uint32_t map = 0xFFFFFFFFu, zone = 0; float x = 0, y = 0, z = 0; };
    std::array<std::array<uint32_t, 8>, 4> rosterTaxi{};
    std::array<Bind, 4> rosterBind{};
    std::array<Bind, 4> rosterMark{};   // save 25: Ritual of Summoning's recall point
    std::array<bool, 4> rosterCinematicSeen{};   // save 26: the race's intro cinematic has already played for this character
    // version 6: reputation (per reputation list id: standing on top of the base, flags; known = 0x80 in flags)
    struct Rep { int32_t standing = 0; uint8_t flags = 0; };
    std::array<std::array<Rep, 64>, 4> rosterRep{};
    std::array<bool, 4> rosterRepSet{};
    // version 6: each character's mailbox (vMaNGOS mail: letters between the account's characters)
    struct Letter {
        uint32_t id = 0;
        uint8_t type = 0;                 // 0 a player (the roster slot in senderSlot), 3 a creature
        uint8_t senderSlot = 0;
        uint32_t senderEntry = 0;
        std::string subject, body;
        uint32_t item = 0, itemCount = 0, money = 0, cod = 0, flags = 0;   // flags: 1 read, 2 returned
        uint32_t deliverAt = 0, expireAt = 0;                              // unix seconds
        uint16_t itemDurLost = 0;                                          // version 8: the item's wear
        uint32_t mailTemplate = 0;                                         // version 17: MailTemplate.dbc (a quest's letter)
    };
    std::array<std::vector<Letter>, 4> rosterMail{};
    // version 9: which of each companion's equipment slots hold an item the player traded it (it keeps those)
    std::array<uint32_t, kMaxParty> botGiven{};
    uint32_t nextMailId = 1;
    // version 18 (batch H): each character's raid lockouts (Raid.Lockouts): the raid, when it resets, its dead bosses' spawns
    struct RaidLock { uint32_t map = 0; int64_t resetAt = 0; std::vector<uint32_t> dead; };
    std::array<std::vector<RaidLock>, 4> rosterLocks{};
    // version 19 (batch K): a flight logged out of (vMaNGOS taxi_path): the route's nodes from the current leg's start, or
    // {0, TaxiPath id} for a spell's flight - it goes on from where the character is at the next login
    std::array<std::vector<uint32_t>, 4> rosterFlight{};
    // version 17 (batch F): the auction houses (the account's: the player's auctions and the auction house bot's)
    struct Auction {
        uint32_t id = 0;
        uint8_t house = 1;                // AuctionHouse.dbc id (1-3 Alliance, 4-6 Horde, 7 neutral)
        uint32_t item = 0, count = 1;
        uint32_t startBid = 0, bid = 0, buyout = 0, deposit = 0;
        uint32_t expireAt = 0;            // unix seconds
        uint8_t owner = 0;                // 0 the bot, 1 + roster slot a character
        uint8_t bidder = 0;               // 0 none, 1 + roster slot a character, 0xFF the bot
        uint16_t durLost = 0;
    };
    // version 23: each character's buffs and cooldowns (vMaNGOS character_aura, character_spell_cooldown)
    std::array<std::vector<SavedAura>, 4> rosterAuras{};
    std::array<std::vector<SavedCooldown>, 4> rosterCooldowns{};
    std::vector<Auction> auctions;
    uint32_t nextAuctionId = 1;
};

bool saveOffline(const char* path, const OfflineSaveData& data, std::string& err);
// The autosave: the same bytes, written by a background thread (the SD card's 50-200 ms are not the frame's). false: the one before failed (err).
bool saveOfflineAsync(const char* path, const OfflineSaveData& data, std::string& err);
void saveOfflineFlush();   // waits for a pending autosave
// Tries 'path', then '<path>.bak'. Returns false with a reason when both are unusable.
bool loadOffline(const char* path, OfflineSaveData& data, std::string& err);
bool offlineSaveExists(const char* path);
// Delete the save (the "delete character" path never removes the file, this is for a fresh start).
bool deleteOfflineSave(const char* path, std::string& err);

}  // namespace offline
}  // namespace w3n

