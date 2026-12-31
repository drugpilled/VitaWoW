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

constexpr uint16_t kSaveVersion = 48; // 48: each character's bound instances (script data, boss flags, doors, creature respawn times, reset times; parity item 9); 47: used objects' respawn timers and pool draws on the open world (12a); 46: the current pet's stance/autocast (+ which pet they belong to) and the stabled pets' (remainders 14); 45: each quest-log entry keeps its sparse log slot (Q4); 44: each roster character's drunk value (F11); 43: auctions keep their item's temporary enchant (I9); 42: script saved variables (SET_SERVER_VARIABLE / CONDITION_SAVED_VARIABLE); 41: pet renamed-once + pet-training reset cost/time, current and stabled (P1); 40: transport entry + deck offset at logout (T2); 39: on-use spell charges of stored, banked, worn items (I5); 38: auctions keep their item's permanent enchant and random property (parity audit I4); // 37: crafted provenance of stored, worn, mailed items; // 36: the auction house market (refresh timer, generations), auctions' active-play time left; // 35: soulbound worn items; // 34: equipped stack quantities; // 33: selected ammunition; // 32: reserved heirloom metadata;   // 31: mail attachment metadata;
//   // 30: companion bag and worn item metadata; 29: companion AutoGear, starting-equipment origin, heirlooms, carried bag, per-character Party Management; 28: companion slot locks, the wardrobe and outfits, display-only appearances; 27: each character's own companions; 26: whether the character has seen their race's intro cinematic; 25: the Ritual of Summoning mark; 24: item properties; 23: buffs and cooldowns; 22: the bank's bags and every bank item's slot; 21: worn bags and every stored item's slot; 20: a hearthstone for every character (once, from the update); 19: an unfinished flight; 18: raid lockouts; 17: bank, auctions, mail templates; 16: pet happiness, loyalty, stable; 15: enchantments; 14: bag items' flags; 13: failed quests; 12: explored zones, rest; 11: a ghost's body; 10: the pet; 9: companions' given items; 8: durability; 7: exploration objectives reached; 2 (WoWVita): each character's quest log and quests done; 3: spell book, action bar; 4: skills, talent resets;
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
    // save 27: each character's own companions (bots / botGiven are the active character's working copy)
    std::array<std::array<CharacterProfile, kMaxParty>, 4> rosterBots{};
    std::array<std::array<uint32_t, kMaxParty>, 4> rosterBotGiven{};
    // save 28: transmog - each character's unlocked appearances (item entries) and ten saved outfits (slot -> item entry)
    std::array<std::vector<uint32_t>, 4> rosterWardrobe{};
    std::array<std::array<std::array<uint32_t, 19>, 10>, 4> rosterOutfits{};
    std::array<uint16_t, 4> rosterOutfitUsed{};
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
        ItemEnchants itemEnch{};
        uint8_t itemFlags = 0;
        uint16_t itemDurLost = 0;                                          // version 8: the item's wear
        uint32_t mailTemplate = 0;                                         // version 17: MailTemplate.dbc (a quest's letter)
        uint16_t itemCrafted = 0;                                          // version 37: the attachment's crafted units
    };
    std::array<std::vector<Letter>, 4> rosterMail{};
    // version 9: which of each companion's equipment slots hold an item the player traded it (it keeps those)
    std::array<uint32_t, kMaxParty> botGiven{};
    uint32_t nextMailId = 1;
    // version 18 (batch H): each character's raid lockouts (Raid.Lockouts): the raid, when it resets, its dead bosses' spawns
    struct RaidLock { uint32_t map = 0; int64_t resetAt = 0; std::vector<uint32_t> dead; };
    std::array<std::vector<RaidLock>, 4> rosterLocks{};
    // version 47 (parity item 9): each character's instance saves - the state of the dungeons and raids they left
    std::array<std::vector<SavedInstance>, 4> rosterInst{};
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
        // version 36 (docs/AUCTION_HOUSE_DESIGN.md): time left in active play (the market does not move while the game is
        // off; expireAt is only read from older saves), the crafted units of the stack (section 5)
        uint32_t leftMs = 0;
        uint16_t crafted = 0;
        ItemEnchants ench;   // version 38 perm + random property (I4), version 43 temp enchant too (I9): all survive listing/cancel/expiry/sale
    };
    // version 23: each character's buffs and cooldowns (vMaNGOS character_aura, character_spell_cooldown)
    std::array<std::vector<SavedAura>, 4> rosterAuras{};
    std::array<std::vector<SavedCooldown>, 4> rosterCooldowns{};
    std::vector<Auction> auctions;
    uint32_t nextAuctionId = 1;
    // version 36: the generated markets (Alliance, Horde, neutral): the generation (each scheduled refresh rolls a new
    // one from its seed, so the stock is rebuilt exactly on load) and the generated listings bought out of it
    struct AhMarket { uint32_t generation = 0; uint64_t seed = 0; std::vector<uint16_t> taken; };
    std::array<AhMarket, 3> ahMarkets{};
    uint64_t ahSeed = 0;            // the account's market seed (0: none yet)
    uint32_t ahRefreshLeftMs = 0;   // active play until the next scheduled refresh (0: not started)
    uint32_t ahRefreshes = 0;       // scheduled refreshes so far
    // version 42: the scripts' saved variables (SET_SERVER_VARIABLE 54, read by CONDITION_SAVED_VARIABLE 11).
    // vMaNGOS keeps them in its database (ObjectMgr::SetSavedVariable with SaveToDb), server-wide rather
    // than per character, so one map for the whole save; an older save reads empty (every variable 0).
    std::map<uint32_t, uint32_t> savedVariables;
    // version 47: used objects (vMaNGOS gameobject_respawn): respawn due times and pool draws, open world only
    // (an instance resets, as upstream); server-wide like savedVariables; an older save: none, all objects fresh
    std::vector<SavedGoState> goState;
};

bool saveOffline(const char* path, const OfflineSaveData& data, std::string& err);
// The autosave: the same bytes, written by a background thread (the SD card's 50-200 ms are not the frame's). false: the one before failed (err).
bool saveOfflineAsync(const char* path, const OfflineSaveData& data, std::string& err);
void saveOfflineFlush();   // waits for a pending autosave
// Why a save could not be opened (Tier0 G03, A6-18). Only Unreadable — every copy
// present is genuinely corrupt — may be quarantined and replaced with a fresh
// profile. A save from a newer build, a card that cannot be read right now, or
// missing world data must leave the save exactly where it is.
enum class OfflineOpenFailure { None, NoWorldData, NewerVersion, Unavailable, Unreadable };
struct OfflineLoadReport {
    OfflineOpenFailure failure = OfflineOpenFailure::None;
    std::string source;   // suffix of the copy that loaded ("", ".tmp", ".bak", ".bak2", ".bak3", ".session-bak")
    bool restored = false;   // the main file was unusable and an older copy loaded instead
};
// Tries 'path', then '.tmp', '.bak', '.bak2', '.bak3' and the pre-session snapshot
// '.session-bak' (S3-A15/S4-C18: more than one generation, so a damaged state
// autosaved twice does not seal the loss). Returns false with a reason when no
// copy is usable; 'report' (when given) says which cause that was.
bool loadOffline(const char* path, OfflineSaveData& data, std::string& err,
                 OfflineLoadReport* report = nullptr);
// Copy the save at 'path' + 'sourceSuffix' to '<path>.session-bak': the state as
// this session found it, kept while autosaves rotate the generations, so an odd
// load can still be rolled back by hand after playing. Best effort.
bool snapshotOfflineSave(const char* path, const std::string& sourceSuffix);
bool offlineSaveExists(const char* path);
// Delete the save (the "delete character" path never removes the file, this is for a fresh start).
bool deleteOfflineSave(const char* path, std::string& err);

}  // namespace offline
}  // namespace w3n
