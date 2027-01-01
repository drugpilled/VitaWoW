// offline_server.hpp — the OfflineSession: the "server-equivalent" layer of offline mode.
//
// It has two jobs:
//   1. own the local account: one realm, a character list, creation and deletion (no SRP, no TCP),
//   2. translate between the existing GameSession packet interface and the authoritative World.
//
// Data flow (all on the main thread, never recursive):
//
//   GameSession::send(CMSG) -> WorldClient::packetSink -> OfflineSession::onClientPacket (queue)
//   OfflineSession::update -> drain queue -> World::step(50 ms) -> packets -> GameSession::handle
//
// Nothing here duplicates the login protocol: the session only produces the packets a 1.12.1 world
// server would have produced after LOGIN_VERIFY_WORLD.
#pragma once
#include "offline_companion_dialogue.hpp"

#include <array>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#include "../client.hpp"
#include "offline_core.hpp"
#include "offline_save.hpp"
#include "offline_auction.hpp"

namespace w3n {
namespace offline {

// AuctionHouse.dbc depositPercent of an auction house id (offline_server.cpp)
float auctionDepositPercent(uint32_t house);

class OfflineSession {
public:
    using PacketSink = std::function<void(uint16_t opcode, const Bytes& data)>;

    // langCode: the player's chosen language ("ruRU", ...; nullptr/unknown = English). Quest,
    // gossip, creature, item, page and gameobject texts serve in it where the pack's LTXT
    // section has them, English per entry otherwise (offline_core.hpp: LocSurface).
    void setup(const WorldData* data, const char* savePath, const char* langCode = nullptr);
    void setLanguage(const char* langCode);   // a later pick; texts already queried stay as sent
    const std::string& language() const { return langCode_; }
    static std::vector<std::string> jobSuiteNames();              // `.dbg jobtest` suites (offline_jobtest.cpp)
    static std::string jobSuiteTitle(const std::string& job);

    // WoWVita: the four companions (the game turns them off unless offline_party.txt exists - see login.cpp)

    void setParty(bool on) { partyEnabled_ = on; }

    bool party() const { return partyEnabled_; }
    // WoWVita: diagnostics (login.cpp writes them to offline_trace.txt): NPC interaction and each opcode the
    // offline server does not handle (once per opcode)
    std::function<void(const std::string&)> trace;
    // Load the profile, or create a fresh one. The four companions come from the .w3do templates.
    // On failure openFailure() says why (A6-18): only Unreadable may be quarantined.
    bool open(std::string& err);
    OfflineOpenFailure openFailure() const { return openFailure_; }
    // Non-empty when open() restored an older copy because the main save was
    // unusable: the login screen says so instead of silently rolling back.
    const std::string& openNotice() const { return openNotice_; }
    bool save(std::string* err = nullptr);
    bool saveAsync(std::string* err = nullptr);   // the autosave: the file written by a background thread

    // ---- local character selection (the glue screens' world_.characters() mirrors this list)
    const std::vector<Character>& characters() const { return chars_; }
    int createCharacter(const CharCreateInfo& c);     // returns a CHAR_CREATE_* code
    // /export files (net/char_export.cpp): every character listed in export/index.txt becomes a roster slot (up to four);
    // returns how many came in, their names in 'names'. A file that came in is renamed *.done and leaves the index.
    int importExports(std::vector<std::string>* names = nullptr);
    int importCharacter(const std::string& text, std::string* name = nullptr);   // one file's text: a CHAR_CREATE_* code
    int deleteCharacter(uint64_t guid);
    void clearSlotExtras(size_t slot);   // a new character's slot: nothing left from a deleted one
    uint64_t freeGuid() const;           // a roster guid nobody has              // returns a CHAR_DELETE_* code
    bool enterWorld(uint64_t guid, uint32_t nowMs, float pos[3], float* orient);
    // Sync profiles, save, detach. False when the final save failed (S6-D08):
    // the caller must tell the player before they walk away from the session.
    bool leaveWorld(std::string* err = nullptr);

    bool inWorld() const { return inWorld_; }
    uint64_t playerGuid() const { return playerGuid_; }
    uint32_t mapId() const { return mapId_; }
    World& world() { return world_; }
    const World& world() const { return world_; }
    const OfflineSaveData& saveData() const { return save_; }
    const std::string& lastError() const { return lastError_; }    void setGroundQuery(bool (*fn)(float, float, float, float*)) { world_.setGroundQuery(fn); }
    uint8_t (*dialogueDisplayRace)(uint32_t) = nullptr;
    void setSink(PacketSink s) { sink_ = std::move(s); }
    void setCharacterName(const std::string& name) { save_.player.name = name; }

    // ---- the internal logical message interface
    void onClientPacket(uint16_t opcode, const Bytes& data, uint32_t nowMs);
    void update(uint32_t nowMs);

    struct Stats {
        uint32_t packetsIn = 0, packetsOut = 0, updates = 0, loots = 0, kills = 0, deaths = 0, steps = 0;
        uint32_t maxOutQueue = 0;
    } stats;

private:
    std::vector<uint16_t> unhandledSeen_;
    bool companionMenuOpen_ = false;
    uint32_t companionResumeAt_ = 0;
    bool saveSoon_ = false, saveTraced_ = false;
    float clockDayLength_ = -1.0f;   // WoWVita: the day length the client was last told
    uint32_t gameEventsNextMs_ = 0;   // WoWVita: the next look at the console's clock for the holidays (offline_events.cpp)
    std::vector<uint16_t> currentGameEvents() const;
    void sendClock(uint16_t op);
    // WoWVita: vMaNGOS Weather - one per zone with game_weather chances, regenerated every 10 minutes (ChangeWeatherInterval)
    struct WeatherState { uint32_t type = 0; float grade = 0; uint32_t nextMs = 0; bool made = false; };
    std::unordered_map<uint32_t, WeatherState> weather_;
    uint32_t weatherZoneSent_ = 0xFFFFFFFFu;
    Rng weatherRng_;
    bool weatherRegenerate(uint32_t zone, WeatherState& w);
    void weatherUpdate(uint32_t nowMs);
    void sendWeather(const WeatherState& w, bool instant);
    bool partyEnabled_ = true;   // (the core and its tests: on; the game sets it from offline_party.txt)
    // ---- setup / profile
    void defaultPlayer();
    void refreshCharacters();
    void prepareCompanions();   // the active character's companions: templates refreshed, new ones made
    void syncProfiles();
    void loginPackets(uint32_t nowMs, bool afterTransfer = false);

    // ---- packet helpers
    void send(uint16_t op) { send(op, Bytes{}); }
    void send(uint16_t op, const Writer& w) { send(op, w.b); }
    void send(uint16_t op, Bytes data);
    void flush();
    void sendUpdateObject(const Bytes& body);
    void sendSelfFields();
    void sendInventory();
    void sendPartyList();
    void sendPartyStats();
    void sendChat(uint8_t type, uint64_t sender, const std::string& text, const std::string& name = std::string());
    void sendCreatureQuery(uint32_t entry);
    void sendPlayerName(uint64_t guid);
    void sendItemQuery(uint32_t entry);
    void sendSpellStart(const Entity& caster, uint32_t spell, uint64_t target, uint32_t castMs, uint8_t school);
    void sendSpellGo(const Entity& caster, uint32_t spell, uint64_t target, uint8_t school, bool triggered = false);
    void sendCastFailed(const Entity& caster, uint32_t spell, uint8_t reason);

    // ---- client packet handlers
    void handleMovement(const Bytes& data, uint32_t nowMs, uint16_t op = 0);
    void handleAttack(const Bytes& data, uint32_t nowMs);
    void handleCast(const Bytes& data, uint32_t nowMs);
    void handleLoot(uint16_t op, const Bytes& data, uint32_t nowMs);
    void handleChat(const Bytes& data, uint32_t nowMs);
    void handleDeath(uint16_t op, const Bytes& data, uint32_t nowMs);
    void handleQuery(uint16_t op, const Bytes& data, uint32_t nowMs);
    void handleVendor(uint16_t op, const Bytes& data, uint32_t nowMs);   // WoWVita
    void sendListInventory(uint64_t npc, uint32_t menuType = 3);   // menuType: 1 npc_vendor / 2 npc_vendor_template / 3 both
    // parity audit (S1): Creature::GetVendorItemCurrentCount / UpdateVendorItemCurrentCount, Player::IsVendorItemVisible
    struct VendorStock { uint32_t count = 0, lastIncr = 0, delay = 0; };
    std::unordered_map<uint64_t, std::unordered_map<uint32_t, VendorStock>> vendorStock_;   // by vendor guid, item (not saved, like vMaNGOS)
    uint32_t vendorClock() const;
    uint32_t vendorCurrentCount(uint64_t npc, const VendorGoods& g);
    uint32_t vendorUseStock(uint64_t npc, const VendorGoods& g, uint32_t used);
    bool vendorItemVisible(const Entity& npc, const VendorGoods& g) const;
    // parity audit (S2): Player::AddItemToBuyBackSlot / HandleBuybackItem - the 12 buyback slots (not saved, like vMaNGOS)
    struct BuybackSlot { BagItem item; uint32_t price = 0, stamp = 0; };
    std::array<BuybackSlot, 12> buyback_{};
    int buybackCurrent_ = 0;
    void addBuyback(const BagItem& item, uint32_t price, uint32_t nowMs);
public:
    const BagItem& buybackItemForTest(int slot) const { return buyback_[(size_t)slot].item; }
    int64_t vendorClockSkewForTest = 0;
private:
    // WoWVita: companions as on Microbot WoW (".z ..." and the innkeeper's hiring)
    void companionCommand(const std::string& args, uint32_t nowMs);
    void debugCommand(const std::string& args, uint32_t nowMs);   // the test mode (offline_debug.cpp): .dbg ...
    // offline_jobtest.cpp: the `.dbg jobtest <job>` suites past Mining and Riding (false: no such suite)
    bool runJobSuite(const std::string& job, uint32_t nowMs, const std::function<void(bool, const std::string&)>& check);

    bool godMode_ = false;
    bool godHold_ = false;                      // the profiler runs: invulnerable whatever godMode_ says
    uint32_t heldMap_ = 0;
    float heldPos_[3] = {};                     // where it began
    float dbgSpeed_ = 1.0f;   // .dbg speed: the run speed multiplier
    bool hireCompanion(uint8_t cls, int role, uint8_t race, int gender, uint32_t nowMs, int spec = -1, uint64_t innkeeper = 0);
    static std::string money(uint32_t copper);
    bool playerHorde() const;
    bool nearInnkeeper() const;
    int basicsDone() const;
    void basicsEvent(int what, uint32_t nowMs);
    // WoWVita: quests (the quest giver's windows, the quest log fields, progress lines)
    bool questHello(uint64_t npc, const Entity& v, bool vendor, uint32_t nowMs);
    // batch B: the database's gossip menus (gossip_menu / _option, npc_text, conditions, gossip_scripts)
    bool dbGossipHello(uint64_t npc, Entity& v, uint32_t nowMs);
    void sendStableList(uint64_t npc);   // batch E
    // batch F: the bank, the auction house (and its bot), quests' letters
    void handleBank(uint16_t op, const Bytes& data, uint32_t nowMs);
    void resendBankAndBag(uint8_t bagBefore, uint8_t bankBefore);
    void showBank(uint64_t npc);   // SMSG_SHOW_BANK; the banker is remembered for bankUsable
    bool bankUsable() const;       // vMaNGOS Player::CanUseBank: the banker is alive, a banker and near
    uint64_t bankNpc_ = 0;
    void handleAuction(uint16_t op, const Bytes& data, uint32_t nowMs);
    uint32_t auctionHouseOf(const Entity& npc) const;
    void writeAuction(Writer& w, const OfflineSaveData::Auction& a);
    void auctionMail(uint8_t toSlot, uint32_t house, uint32_t item, uint32_t count, uint32_t money, uint32_t result, uint16_t durLost = 0, uint16_t crafted = 0, const ItemEnchants& ench = ItemEnchants());
    // docs/AUCTION_HOUSE_DESIGN.md: the generated markets, their scheduled refresh (active play only), the sales
    uint32_t auctionRefreshIntervalMs() const;
    void auctionTick(uint32_t elapsedMs);
    AhMarket ahMarket_;
    uint32_t lastAuctionTick_ = 0;
public:
    OfflineSaveData& saveForTest() { return save_; }
    bool dbGossipSendForTest(uint64_t npc, Entity& v, uint32_t menu, uint32_t nowMs) { return dbGossipSend(npc, v, menu, true, nowMs); }
    bool goGossipSendForTest(uint64_t guid, Entity& go, uint32_t menu, uint32_t nowMs) { return goGossipSend(guid, go, menu, nowMs); }
    bool goGossipSelectForTest(uint64_t guid, Entity& go, uint32_t opt, uint32_t nowMs, const std::string& code = "") { return goGossipSelect(guid, go, opt, nowMs, code); }
    bool dbGossipSelectForTest(uint64_t npc, Entity& v, uint32_t opt, uint32_t nowMs, const std::string& code = "") { return dbGossipSelect(npc, v, opt, nowMs, code); }
    void sendListInventoryForTest(uint64_t npc, uint32_t menuType) { sendListInventory(npc, menuType); }
    void flushForTest() { flush(); }   // direct calls queue packets; tests flush to see them
    bool dbGossipHelloForTest(uint64_t npc, Entity& v, uint32_t nowMs) { return dbGossipHello(npc, v, nowMs); }
    bool omarionSelectForTest(uint64_t npc, uint32_t opt, uint32_t nowMs) { return omarionSelect(npc, opt, nowMs); }
    void omarionHelloForTest(uint64_t npc) { omarionHello(npc); }
    bool argentSelectForTest(uint64_t npc, uint32_t opt, uint32_t nowMs) { return argentSelect(npc, opt, nowMs); }
    void argentHelloForTest(uint64_t npc) { argentHello(npc); }
    void auctionTickForTest(uint32_t elapsedMs) { auctionTick(elapsedMs); }
    AhMarket& ahMarketForTest() { return ahMarket_; }
private:
    uint64_t stableNpc_ = 0;
    bool dbGossipSend(uint64_t npc, Entity& v, uint32_t menu, bool force, uint32_t nowMs);
    // mob_craftsman_omarion (instance_naxxramas.cpp): a C++ gossip tree of its own (options 33000 ..)
    void omarionMenu(uint64_t npc, uint32_t menu, const std::vector<std::pair<uint32_t, uint32_t>>& opts);
    void omarionHello(uint64_t npc);
    bool omarionSelect(uint64_t npc, uint32_t opt, uint32_t nowMs);
    // npc_argent_emissary (scourge_invasion.cpp): a C++ gossip tree of its own (options 34001 .. 34011)
    void argentMenu(uint64_t npc, uint32_t textId, const std::vector<std::pair<uint32_t, uint32_t>>& opts);
    void argentHello(uint64_t npc);
    bool argentSelect(uint64_t npc, uint32_t opt, uint32_t nowMs);
    bool dbGossipSelect(uint64_t npc, Entity& v, uint32_t opt, uint32_t nowMs, const std::string& code = "");
    uint32_t npcGossipTextOf(const Entity& v) const;   // npc_gossip's text for this spawn (0: none)
    uint64_t dbGossipNpc_ = 0;
    // 13b / 13c: a gameobject's gossip menu (goober data19, questgiver data3; only option type 0), SMSG_GOSSIP_POI
    bool goGossipSend(uint64_t guid, Entity& go, uint32_t menu, uint32_t nowMs);
    bool goGossipSelect(uint64_t guid, Entity& go, uint32_t opt, uint32_t nowMs, const std::string& code = "");
    void sendGossipPoi(uint32_t poi);
    uint32_t dbGossipMenu_ = 0;
    std::vector<const GossipOptionDef*> dbGossipOpts_;
    std::vector<GossipOptionDef> dbGossipSynthetic_;   // Q6: flag services a DB menu lacks (no menu 0 in the pack)
    void writeGossipQuests(Writer& w, const Entity& v, bool innkeeper);
    void handleQuestGiver(uint16_t op, const Bytes& data, uint32_t nowMs);
    void sendQuestDetails(uint64_t npc, const QuestDef& q);
    void sendQuestRequestItems(uint64_t npc, const QuestDef& q, bool completable);
    void sendQuestOfferReward(uint64_t npc, const QuestDef& q);
    void sendQuestQuery(uint32_t id);
    void sendQuestLog();
    void resendBag(uint8_t before);
    int storedIndex(uint8_t bag, uint8_t slot) const;   // bags: the stored item at a client address (255, 23..38 / 19..22, s), -1 none
    const Entity* questNpc(uint64_t npc, bool* innkeeper) const;
    void sendLootWindow(Entity& corpse);
    // WoWVita: world objects
    void sendObjectsAround();
    void refreshObjectFlags();
    void useObject(uint64_t guid, uint32_t nowMs);
    bool questObjectHello(uint64_t guid, const Entity& go);
    std::unordered_map<uint64_t, uint32_t> goDyn_;   // the dynamic flags the client has of each object
    // WoWVita step 2: the spell engine on the wire (whole spells, stats, auras, trainers)
    void engineFields(uint32_t nowMs);                                  // auras / stats / forms / roots of changed units
    void sendEngineCastResult(uint32_t spell, uint8_t code);
    void setupEngineCharacter(int active);                              // spell book + action bar of the character
    void startingKit(CharacterProfile& p, std::vector<uint32_t>& book, std::vector<uint32_t>& bar) const;
    const TrainerInfo* trainerFor(const Entity& v) const;
    bool trainerEligible(const Entity& v) const;   // IsTrainerOf: the option shows only for a trainer of yours
    std::string trainerRequirement(const TrainerInfo& t, const Entity& v) const;
    void sendTrainerList(uint64_t npc, const Entity& v);
    void trainerBuy(uint64_t npc, uint32_t spell, uint32_t nowMs);
    uint8_t trainerState(const TrainerLine& l, uint32_t* learned) const;
    void sendSpellBook();
    void sendActionBar();
    std::vector<uint32_t> actionBar_;   // 120 buttons: action | type << 24
    bool rootSent_ = false;
    float speedSent_ = 7.0f, swimSent_ = 4.722222f, backSent_ = 4.5f;
    uint32_t displaySent_ = 0;
    uint8_t formSent_ = 0, powerTypeSent_ = 0xFF;
    uint32_t moveCounter_ = 1;
    uint32_t talentPointsSent_ = 0xFFFFFFFF;   // WoWVita step 3
    size_t skillSlotsSent_ = 0;
    uint32_t nextTalentCheck_ = 0;
    void sendTalentResetMenu(uint64_t npc);
    // ---- WoWVita step 5: travel (flight masters, inns and the hearthstone, other continents, ships and zeppelins)
    void handleTravel(uint16_t op, const Bytes& data, uint32_t nowMs);
    void sendInitialReputations();   // WoWVita step 7
    void handleMail(uint16_t op, const Bytes& data, uint32_t nowMs);
    void handleAreaTrigger(const Bytes& data, uint32_t nowMs);
    void handleRepair(const Bytes& data, uint32_t nowMs);
    void durabilityTick();
    void companionTick(uint32_t nowMs);
    void speakCompanion(int slot, CompanionDialogue event, uint32_t nowMs);
    void speakParty(CompanionDialogue event, uint32_t nowMs);
    std::array<uint64_t, kMaxGroup> dialogueManaGuid_{};
    std::array<bool, kMaxGroup> dialogueLowMana_{};
    // Last spoken variant plus one (zero means no previous line), per speaker and event.
    std::array<uint64_t, kMaxGroup> dialogueVariantGuid_{};
    std::array<std::array<uint8_t, static_cast<unsigned>(CompanionDialogue::Count)>, kMaxGroup> dialogueLastVariant_{};
    RacialEncounterState dialogueEncounters_;
    RacialEncounterState dialogueCreatureEncounters_;
    DialogueFrequency dialogueFrequency_[kMaxGroup]{};
    DialoguePartyGate dialoguePartyGate_;
    bool dialogueNearInn_ = false;
    bool dialogueCombat_ = false;
    std::array<uint64_t, kMaxGroup> dialoguePetGuid_{};
    std::array<bool, kMaxGroup> dialoguePetAlive_{};
    void petTick(uint32_t nowMs);
    // parity sweep 4: exploration, rest, falls, mirror timers
    void environmentTick(uint32_t nowMs);
    uint32_t playerFlags() const;
    uint32_t playerBytes2() const;
    uint32_t playerBytes3() const;   // remainders 22 (F11): gender | (drunk & 0xFFFE)
    void sendMirror(uint32_t type, uint32_t value, uint32_t max, int32_t scale, uint32_t spell = 0);
    void stopMirror(uint32_t type);
    struct Mirror { bool active = false; uint32_t ms = 60000, pulseMs = 0, maxMs = 0; };   // maxMs: duration last tick
    Mirror breath_, fatigue_;
    uint32_t feignMirrorSpell_ = 0, feignMirrorEndMs_ = 0;   // T3: the feign bar last sent (resent only on change)
    int32_t lavaPulseMs_ = 0;   // T3: ms toward the next lava pulse (first at 1000, then every 2000)
    uint32_t envLastMs_ = 0, envRestCheckMs_ = 0;
    bool falling_ = false;
    float fallStartZ_ = 0.0f;
    uint32_t fallPrevFlags_ = 0;   // T3: HandleFall needs the previous packet's FALLINGFAR
    uint64_t fallTransportGuid_ = 0;
    static constexpr uint16_t kExploredZones1 = 1111;   // PLAYER_EXPLORED_ZONES_1 (UNIT_END + 0x39B)
    void sendPetSpells(uint32_t nowMs);
    void handlePet(uint16_t op, const Bytes& data, uint32_t nowMs);
    uint64_t petSent_ = 0;
    uint32_t raidWarnMap_ = 0;   // remainders 21: the raid whose reset warnings are armed
    uint8_t raidWarned_ = 0;     // which of 3600/900/300/60 s have been sent
    void handleCompanionGear(const Bytes& data, uint32_t nowMs);
    // Transmog (appearance only): the wardrobe, ten outfits, display-only looks for the player and hired companions
    void handleTransmog(const Bytes& data, uint32_t nowMs);
    void sendTransmogState(uint8_t status);
    void unlockAppearances();
    bool nearTransmogrifier() const;
    uint32_t lastWardrobeScan_ = 0;
    bool resOfferSent_ = false;
    uint32_t lastCompanionFields_ = 0;
    struct CompSent {
        uint64_t guid = 0; uint32_t display = 0, maxHp = 0, maxPower = 0; uint8_t powerType = 0, level = 0;
        std::array<uint32_t, 19> items{};
        bool operator==(const CompSent& o) const {
            return guid == o.guid && display == o.display && maxHp == o.maxHp && maxPower == o.maxPower && powerType == o.powerType &&
                   level == o.level && items == o.items;
        }
    };
    std::array<CompSent, kMaxGroup> compSent_{};
    // issue #28 item 5: the health and power last sent for each companion - regeneration emits no event, so without this the
    // client kept the value of the last hit or heal (a companion buffed with Fortitude looked stuck at its unbuffed health)
    struct CompVitals { uint64_t guid = 0; int32_t hp = -1; uint32_t power = 0xFFFFFFFFu; };
    std::array<CompVitals, kMaxGroup> compVitals_{};
    bool durabilitySwitchSeen_ = true;
    bool itemSetsSeen_ = true;
    void sendGhostState(bool ghost);
    void ghostTeleport(float x, float y, float z, uint32_t nowMs);
    void resurrect(int percent, bool sickness, uint32_t nowMs);
    struct Corpse { bool set = false; uint32_t map = 0; float x = 0, y = 0, z = 0; uint32_t reclaimAtMs = 0; };
    Corpse corpse_;
    bool corpseSent_ = false;
    static constexpr uint64_t kCorpseGuid = 0xF101000000000001ull;   // HIGHGUID_CORPSE: the one body
    void sendCorpse();
    void removeCorpse();
    static constexpr uint32_t kCorpseReclaimDelay = 30000;   // vMaNGOS: 30 s
    void sendMailList(uint64_t box);
    void mailArrivals(bool login);
    static constexpr uint64_t kRosterGuid = 0x100;   // a letter's sender: the roster slot's character (CharacterProfile guid)
    void sendReputationChanges();
    void sendForcedReactions();   // SMSG_SET_FORCED_REACTIONS: aura 139's forced ranks + the Ashbringer's Scarlet Crusade
    bool isFlightMaster(const Entity& e) const { return e.objType == 3 && (e.npcFlags & 0x8u); }
    bool learnTaxiAt(const Entity& npc, uint32_t nowMs);          // SMSG_NEW_TAXI_PATH (+ the line) when it is new
    void sendTaxiMenu(uint64_t npc, const Entity& v, uint32_t nowMs);
    void sendBindPoint();
    void sendCinematicStart(uint32_t cinematicId);   // SMSG_TRIGGER_CINEMATIC
    void sendFlightSpline(uint32_t nowMs);
    void travelTick(uint32_t nowMs);                              // teleports, the mount, ships
    void sendWorldAfterTransfer(uint32_t nowMs);                  // after SMSG_NEW_WORLD: everything again
public:
    // batch H: raids (offline_raid.cpp)
    int raidSizeFor(uint32_t map) const;
    int fillRaidAllies(uint32_t map, uint32_t nowMs);
    void releaseRaidAllies();
    void raidAlliesForMap(uint32_t map, uint32_t nowMs);
    uint32_t raidResetDays(uint32_t map) const;
    int64_t raidResetTime(uint32_t map, int64_t now) const;
    bool raidBossLocked(uint32_t map, uint32_t spawnIndex) const;
    void raidBossDied(uint32_t map, uint32_t spawnIndex);
    std::string raidLockText() const;
    std::vector<OfflineSaveData::RaidLock>& locks();
    const std::vector<OfflineSaveData::RaidLock>& locks() const;
    void applyRaidLocks(uint32_t map);
    std::vector<SavedInstance> exportInstances();   // parity item 9: the instance saves for the roster slot (raids: their reset day)
    int64_t raidResetAt(uint32_t map, int64_t now) const;   // remainders 21: a lock's expiry, else the schedule
    void sendRaidResetWarning(uint32_t map, bool entry);    // SMSG_RAID_INSTANCE_MESSAGE
    void raidResetTick();                                   // the 3600/900/300/60 s warnings while inside
    void sendBeastTraining();
    void openLockedDoors();
private:
    void transferTo(uint32_t map, float x, float y, float z, float o, uint32_t nowMs, uint32_t shipEntry = 0,
                    const float* shipOffset = nullptr);
    struct Ship {
        uint32_t entry = 0, display = 0, period = 0, pathId = 0;
        uint64_t guid = 0;
        float speed = 0, accel = 0;
        const TransportPath* path = nullptr;
        bool sent = false;
        uint32_t lastMap = 0xFFFFFFFFu;
    };
    std::vector<Ship> ships_;
    bool shipsBuilt_ = false;
    uint64_t shipEpochMs_ = 0;        // the realm clock the ships run on (wall time: they are where they would be)
    uint32_t shipProgress(const Ship& s, uint32_t nowMs) const;
    void buildShips();
    void sendShipCreate(Ship& s, uint32_t nowMs);
    uint64_t onShip_ = 0;             // the transport the client stands on (its movement's ONTRANSPORT)
    uint64_t controlSent_ = 0;        // the unit SMSG_CLIENT_CONTROL_UPDATE gave the client (0: itself)
    float shipOffset_[4] = {0, 0, 0, 0};
    uint32_t mountSent_ = 0xFFFFFFFFu, unitFlagsSent_ = 0xFFFFFFFFu, nextShipTick_ = 0;
    uint32_t botMountSent_[kMaxGroup];   // #145: each companion's UNIT_MOUNTDISPLAYID as last sent (0xFFFFFFFF: unsent)
    uint32_t trackSent_[2] = {0, 0};   // batch L
public:
    size_t shipCount() const { return ships_.size(); }
    uint64_t shipGuid(size_t i) const { return i < ships_.size() ? ships_[i].guid : 0; }
    bool shipPose(size_t i, uint32_t nowMs, TransportPose* out) const;
    uint32_t currentMapForTest() const { return mapId_; }
    void setMapForTest(uint32_t m) { mapId_ = m; }   // remainders 21: raid reset warning tick
    bool ghostForTest() const { return ghost_; }
    void injectForTest(uint16_t op, const Bytes& b) { incoming_.emplace_back(op, b); }
    bool corpseForTest() const { return corpse_.set; }
    float corpseXForTest() const { return corpse_.x; }
    float corpseYForTest() const { return corpse_.y; }
    void sendSelfFieldsForTest() { sendSelfFields(); }
    uint64_t shipEpochOverride = 0;   // (tests: the ships' clock)
    std::string rosterName(int i) const { return i >= 0 && i < 4 && save_.roster[(size_t)i].used ? save_.roster[(size_t)i].name : std::string(); }
private:
public:
    int companionCap() const;
    int basicsDoneForTest() const { return basicsDone(); }
    bool emergencyHome() { return world_.homeTeleport(); }   // WoWVita: /unstuck home (offline, no cooldown)
    std::string companionStatus() const;   // WoWVita: party size / next fee / The Basics (the Allies page shows it)
    bool dismissCompanionForTest(int slot, uint32_t nowMs) { return dismissCompanion(slot, nowMs); }
    bool hireCompanionForTest(uint8_t cls, int role, uint8_t race, int gender, uint32_t nowMs, int spec) { return hireCompanion(cls, role, race, gender, nowMs, spec); }
private:
    bool dismissCompanion(int slot, uint32_t nowMs);
    std::string companionLine(int i) const;
    std::string creatureName(const Entity& e) const;
    // LTXT lookup in the chosen language, English base text per entry when untranslated.
    const std::string& loc(LocSurface surface, uint64_t id, LocField field, const std::string& fallback) const {
        return data_ ? data_->locOr(surface, id, field, lang_, fallback) : fallback;
    }
    const std::string& questTitle(const QuestDef& q) const { return loc(LocSurface::Quest, q.id, LocField::Title, q.title); }
    void sendInnkeeperMenu(uint64_t npc, uint32_t page);
    bool isInnkeeper(const Entity& e) const;
    static constexpr uint32_t kInnText = 0x57E000;   // the innkeeper's NPC text ids (+0 greeting, +1 hire, +2 dismiss)

    // ---- events / state
    void dispatchEvents(uint32_t nowMs);
    void sendMovementToClient(uint32_t nowMs);
    void applyEventFieldUpdates(uint32_t nowMs);
    uint64_t windStoneGuid_ = 0;   // Kalimdor audit: the wind stone whose menu is open
    std::vector<uint32_t> pendingFlight_;   // batch K: a flight to take up again
    uint32_t pendingFlightAt_ = 0;
    void equipError(uint8_t code, uint32_t level = 0, uint64_t item = 0, const std::string& why = std::string());   // batch K: SMSG_INVENTORY_CHANGE_FAILURE
    void errorLine(const std::string& text, uint32_t nowMs);
    Entity* botEntity(int i) { return world_.bot(i); }

    const WorldData* data_ = nullptr;
    int lang_ = 0;                 // ui::g_lang index (0 en, 1 ru, 2 es, 3 de, 4 fr, 5 pt)
    std::string langCode_ = "enUS";
    std::string savePath_;
    OfflineSaveData save_;
    std::vector<Character> chars_;
    World world_;
    std::vector<std::pair<uint16_t, Bytes>> incoming_;
    std::vector<std::pair<uint16_t, Bytes>> outgoing_;
    PacketSink sink_;
    bool inWorld_ = false;
    bool ghost_ = false;
    bool opened_ = false;
    uint64_t playerGuid_ = 0;
    uint32_t mapId_ = 0;
    uint64_t target_ = 0;             // CMSG_SET_SELECTION
    uint64_t lootGuid_ = 0;
    uint32_t lastPartyStats_ = 0, lastMoveSend_ = 0, lastSave_ = 0;
    uint32_t partyHash_ = 0, lastPartyFull_ = 0;
    // S6-D08: a failing autosave retries in seconds and keeps being reported
    // (at most once a minute), instead of latching silent at the 20 s cadence.
    uint32_t saveRetryAtMs_ = 0, saveWarnedAtMs_ = 0;
    bool saveFailing_ = false;
    OfflineOpenFailure openFailure_ = OfflineOpenFailure::None;
    std::string openNotice_;
    uint32_t lastInventoryItems_ = 0;  // a cheap change detector for the bag sync
    std::string lastError_;
    std::string playerName_;
};

}  // namespace offline
}  // namespace w3n
