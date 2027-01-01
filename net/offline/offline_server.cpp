// offline_server.cpp â€” the server-equivalent packet layer of offline mode.
//
// Every SMSG here is the exact 1.12.1 layout the existing GameSession already parses; every CMSG is
// the packet GameSession already sends. The placeholders of the online path (realm, SRP, sockets,
// header cipher) are absent because there is nothing to authenticate against.
#include <memory>
#include "offline_server.hpp"
#include "offline_options.hpp"
#include "../../common/save_paths.h"

#include <algorithm>
#include <tuple>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <chrono>
#include <random>
#include <sys/stat.h>

#include "../game.hpp"
#include "../movement.hpp"
#include "../charsheet.hpp"
#include <ctime>   // WoWVita step 2: the stat fields (SF::)
#include "offline_bots.hpp"
#include "offline_data.hpp"
#include "offline_events.hpp"

namespace w3n {
namespace offline {

namespace {

enum : uint16_t {
    SMSG_LOGIN_SETTIMESPEED = 0x042,
    SMSG_GAMESPEED_SET = 0x047,
    SMSG_WEATHER = 0x2F4,
    CMSG_NAME_QUERY = 0x050, SMSG_NAME_QUERY_RESPONSE = 0x051,
    CMSG_ITEM_QUERY_SINGLE = 0x056, SMSG_ITEM_QUERY_SINGLE_RESPONSE = 0x058,
    CMSG_GAMEOBJECT_QUERY = 0x05E, SMSG_GAMEOBJECT_QUERY_RESPONSE = 0x05F,
    CMSG_CREATURE_QUERY = 0x060, SMSG_CREATURE_QUERY_RESPONSE = 0x061,
    SMSG_GROUP_LIST = 0x07D, SMSG_PARTY_MEMBER_STATS = 0x07E,
    CMSG_MESSAGECHAT = 0x095, SMSG_MESSAGECHAT = 0x096,
    SMSG_UPDATE_OBJECT = 0x0A9,
    SMSG_ACTION_BUTTONS = 0x129, SMSG_INITIAL_SPELLS = 0x12A,
    CMSG_CAST_SPELL = 0x12E, CMSG_CANCEL_CAST = 0x12F, SMSG_CAST_FAILED = 0x130,
    SMSG_SPELL_START = 0x131, SMSG_SPELL_GO = 0x132, SMSG_SPELL_FAILURE = 0x133,
    SMSG_UPDATE_AURA_DURATION = 0x137,
    CMSG_SET_SELECTION = 0x13D,
    CMSG_ATTACKSWING = 0x141, CMSG_ATTACKSTOP = 0x142, SMSG_ATTACKSTART = 0x143, SMSG_ATTACKSTOP = 0x144,
    SMSG_ATTACKSWING_NOTINRANGE = 0x145, SMSG_ATTACKSWING_BADFACING = 0x146, SMSG_ATTACKSWING_DEADTARGET = 0x148,
    SMSG_ATTACKSWING_CANT_ATTACK = 0x149, SMSG_ATTACKERSTATEUPDATE = 0x14A,
    SMSG_SPELLHEALLOG = 0x150,
    SMSG_LOOT_RESPONSE = 0x160, SMSG_LOOT_RELEASE_RESPONSE = 0x161, SMSG_LOOT_REMOVED = 0x162,
    SMSG_LOOT_MONEY_NOTIFY = 0x163, SMSG_LOOT_CLEAR_MONEY = 0x165,
    CMSG_LOOT = 0x15D, CMSG_LOOT_MONEY = 0x15E, CMSG_LOOT_RELEASE = 0x15F,
    CMSG_AUTOSTORE_LOOT_ITEM = 0x108,
    CMSG_REPOP_REQUEST = 0x15A, CMSG_RECLAIM_CORPSE = 0x1D2,
    SMSG_LOG_XPGAIN = 0x1D0,
    MSG_CORPSE_QUERY = 0x216,
    CMSG_SET_ACTIVE_MOVER = 0x26A,
    CMSG_REQUEST_PARTY_MEMBER_STATS = 0x27F,
    SMSG_SPELLNONMELEEDAMAGELOG = 0x250,
    SMSG_PARTY_MEMBER_STATS_FULL = 0x2F2,
    SMSG_CORPSE_RECLAIM_DELAY = 0x269,
    CMSG_LOGOUT_REQUEST = 0x04B,
    SMSG_TRIGGER_CINEMATIC = 0x0FA, CMSG_COMPLETE_CINEMATIC = 0x0FC, CMSG_NEXT_CINEMATIC_CAMERA = 0x0FB,
    // WoWVita: vendors (layouts in net/game_vendor.cpp)
    CMSG_GOSSIP_HELLO = 0x17B, CMSG_LIST_INVENTORY = 0x19E, SMSG_LIST_INVENTORY = 0x19F, CMSG_SELL_ITEM = 0x1A0,
    SMSG_SELL_ITEM = 0x1A1, CMSG_BUY_ITEM = 0x1A2, SMSG_BUY_ITEM = 0x1A4, SMSG_BUY_FAILED = 0x1A5,
    CMSG_AUTOEQUIP_ITEM = 0x10A, CMSG_QUESTGIVER_HELLO = 0x184,
    // WoWVita: the innkeeper's companions (gossip, as on Microbot WoW)
    CMSG_GOSSIP_SELECT_OPTION = 0x17C, SMSG_GOSSIP_MESSAGE = 0x17D, SMSG_GOSSIP_COMPLETE = 0x17E,
    CMSG_NPC_TEXT_QUERY = 0x17F, SMSG_NPC_TEXT_UPDATE = 0x180,
    // WoWVita: quests (layouts: net/game_quests.cpp)
    CMSG_GAMEOBJ_USE = 0x0B1, SMSG_GAMEOBJECT_CUSTOM_ANIM = 0x0B3,
    CMSG_QUEST_QUERY = 0x05C, SMSG_QUEST_QUERY_RESPONSE = 0x05D, CMSG_QUESTGIVER_STATUS_QUERY = 0x182,
    SMSG_QUESTGIVER_STATUS = 0x183, SMSG_QUESTGIVER_QUEST_LIST = 0x185, CMSG_QUESTGIVER_QUERY_QUEST = 0x186,
    SMSG_QUESTGIVER_QUEST_DETAILS = 0x188, CMSG_QUESTGIVER_ACCEPT_QUEST = 0x189, CMSG_QUESTGIVER_COMPLETE_QUEST = 0x18A,
    SMSG_QUESTGIVER_REQUEST_ITEMS = 0x18B, CMSG_QUESTGIVER_REQUEST_REWARD = 0x18C, SMSG_QUESTGIVER_OFFER_REWARD = 0x18D,
    CMSG_QUESTGIVER_CHOOSE_REWARD = 0x18E, SMSG_QUESTGIVER_QUEST_INVALID = 0x18F, CMSG_QUESTGIVER_CANCEL = 0x190,
    SMSG_QUESTGIVER_QUEST_COMPLETE = 0x191, CMSG_QUESTLOG_REMOVE_QUEST = 0x194, SMSG_QUESTLOG_FULL = 0x195,
    SMSG_QUESTUPDATE_COMPLETE = 0x198, SMSG_QUESTUPDATE_ADD_KILL = 0x199, SMSG_QUESTUPDATE_ADD_ITEM = 0x19A,
    // WoWVita step 2: whole spells (layouts: net/game_spells.cpp, net/game_vendor.cpp)
    CMSG_SET_ACTION_BUTTON = 0x128, SMSG_LEARNED_SPELL = 0x12B, CMSG_CANCEL_AURA = 0x136, MSG_CHANNEL_START = 0x139,
    MSG_CHANNEL_UPDATE = 0x13A, SMSG_SPELLLOGMISS = 0x24B, SMSG_PERIODICAURALOG = 0x24E,
    CMSG_TRAINER_LIST = 0x1B0, SMSG_TRAINER_LIST = 0x1B1, CMSG_TRAINER_BUY_SPELL = 0x1B2, SMSG_TRAINER_BUY_SUCCEEDED = 0x1B3,
    SMSG_TRAINER_BUY_FAILED = 0x1B4, MSG_MOVE_TELEPORT_ACK = 0x0C7,
    // WoWVita step 5: travel (layouts: net/game_services.cpp, net/game_vendor.cpp, net/game.cpp)
    SMSG_NEW_WORLD = 0x03E, SMSG_TRANSFER_PENDING = 0x03F, MSG_MOVE_WORLDPORT_ACK = 0x0DC, SMSG_MONSTER_MOVE = 0x0DD,
    SMSG_SHOWTAXINODES = 0x1A9, CMSG_TAXINODE_STATUS_QUERY = 0x1AA, SMSG_TAXINODE_STATUS = 0x1AB,
    CMSG_TAXIQUERYAVAILABLENODES = 0x1AC, CMSG_ACTIVATETAXI = 0x1AD, SMSG_ACTIVATETAXIREPLY = 0x1AE,
    SMSG_NEW_TAXI_PATH = 0x1AF, CMSG_ACTIVATETAXIEXPRESS = 0x312, CMSG_BINDER_ACTIVATE = 0x1B5, CMSG_BUYBACK_ITEM = 0x290,
    SMSG_PLAYERBINDERROR = 0x1B6, SMSG_BINDER_CONFIRM = 0x2EB, SMSG_BINDPOINTUPDATE = 0x155, SMSG_PLAYERBOUND = 0x158,
};

constexpr uint8_t kUpdateValues = 0, kUpdateMovement = 1, kUpdateCreate2 = 3;
constexpr uint8_t kUfSelf = 0x01, kUfTransport = 0x02, kUfMelee = 0x04, kUfHighGuid = 0x08, kUfAll = 0x10,
                  kUfLiving = 0x20, kUfPosition = 0x40;

constexpr uint32_t kGreetingText = 0x57E000 + 20;

// ---------------------------------------------------------------- update-field builder
struct FieldSet {
    uint16_t idx[512];
    uint32_t val[512];
    uint16_t n = 0;
    void set(uint16_t i, uint32_t v) {
        for (uint16_t k = 0; k < n; ++k)
            if (idx[k] == i) { val[k] = v; return; }
        if (n < 512) { idx[n] = i; val[n] = v; ++n; }
    }
};

void writeFields(Writer& w, const FieldSet& f) {
    if (!f.n) { w.u8(0); return; }
    uint16_t top = 0;
    for (uint16_t k = 0; k < f.n; ++k) top = std::max<uint16_t>(top, f.idx[k]);
    const uint8_t blocks = (uint8_t)(top / 32 + 1);
    w.u8(blocks);
    for (uint8_t b = 0; b < blocks; ++b) {
        uint32_t mask = 0;
        for (uint16_t k = 0; k < f.n; ++k)
            if (f.idx[k] / 32 == b) mask |= 1u << (f.idx[k] % 32);
        w.u32(mask);
    }
    for (uint8_t b = 0; b < blocks; ++b)
        for (int bit = 0; bit < 32; ++bit)
            for (uint16_t k = 0; k < f.n; ++k)
                if (f.idx[k] == b * 32 + bit) w.u32(f.val[k]);
}

struct UpdateBuilder {
    Writer body;
    uint32_t blocks = 0;
    void raw(const Bytes& b) { body.raw(b); ++blocks; }
    Bytes finish() const {
        Writer w;
        w.u32(blocks);
        w.u8(0);
        w.raw(body.b);
        return w.b;
    }
};

void addCreate(UpdateBuilder& u, uint64_t guid, uint8_t objType, uint8_t uflags, float x, float y, float z, float o,
               const FieldSet& fields, uint32_t moveFlags = 0) {
    Writer b;
    b.u8(kUpdateCreate2);
    b.packedGuid(guid);
    b.u8(objType);
    b.u8((uint8_t)(uflags | kUfLiving));
    b.u32(moveFlags);  // movement flags (MOVEFLAG_FLYING for a script-flown creature)
    b.u32(0);          // time
    b.f32(x); b.f32(y); b.f32(z); b.f32(o);
    b.u32(0);          // fall time
    b.f32(2.5f); b.f32(7.0f); b.f32(4.5f); b.f32(4.722222f); b.f32(2.5f); b.f32(3.141594f);
    if (uflags & kUfHighGuid) b.u32(0);
    if (uflags & kUfAll) b.u32(1);
    writeFields(b, fields);
    u.raw(b.b);
}

void addValues(UpdateBuilder& u, uint64_t guid, const FieldSet& fields) {
    Writer b;
    b.u8(kUpdateValues);
    b.packedGuid(guid);
    writeFields(b, fields);
    u.raw(b.b);
}

// Items have no position and no LIVING block (the stock 1.12 create block for them is just
// UPDATEFLAG_ALL plus the fields).
void addCreateItem(UpdateBuilder& u, uint64_t guid, const FieldSet& fields) {
    Writer b;
    b.u8(kUpdateCreate2);
    b.packedGuid(guid);
    b.u8(1);          // object type: item
    b.u8(kUfAll);
    b.u32(1);
    writeFields(b, fields);
    u.raw(b.b);
}

// a worn bag: object type 2 (container), the slots of its contents in the fields
void addCreateContainer(UpdateBuilder& u, uint64_t guid, const FieldSet& fields) {
    Writer b;
    b.u8(kUpdateCreate2);
    b.packedGuid(guid);
    b.u8(2);          // object type: container
    b.u8(kUfAll);
    b.u32(1);
    writeFields(b, fields);
    u.raw(b.b);
}

bool caseInsensitiveEqual(const std::string& a, const std::string& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        char x = a[i], y = b[i];
        if (x >= 'A' && x <= 'Z') x = (char)(x - 'A' + 'a');
        if (y >= 'A' && y <= 'Z') y = (char)(y - 'A' + 'a');
        if (x != y) return false;
    }
    return true;
}

uint32_t wireMaxPower(const Entity& e) { return e.powerType == 1 ? e.maxPower * 10 : e.maxPower; }

uint32_t wirePower(const Entity& e) {
    // Rage is sent as tenths on the 1.12 wire (UNIT_FIELD_POWER1 / POWER2).
    return (uint32_t)std::max<int32_t>(0, e.powerType == 1 ? e.power * 10 : e.power);
}

uint32_t nativeDisplay(uint8_t race, uint8_t gender) { return nativeDisplayOf(race, gender); }   // (one table of the 1.12 player display ids: 49 human, 51 orc, 53 dwarf, 55 night elf, 57 undead, 59 tauren, 1563 gnome, 1478 troll; +1 female)

// batch C2: ITEM_FIELD_ENCHANTMENT - the permanent slot (id, duration, charges), then the temporary one
void setEnchantFields(FieldSet& it, const ItemEnchants& en, const WorldData* d) {
    // the random property's enchants fill the property slots 2..4, its id goes to ITEM_FIELD_RANDOM_PROPERTIES_ID (Item::SetItemRandomProperties)
    const std::array<uint32_t, 5> ids = d ? d->itemEnchantIds(en) : std::array<uint32_t, 5>{en.perm, en.temp, 0, 0, 0};
    for (int k = 0; k < 3; ++k) {
        const uint16_t f = (uint16_t)(UF::ITEM_FIELD_ENCHANTMENT + UF::ITEM_FIELD_ENCHANTMENT_STRIDE * (2 + k));
        it.set(f, ids[(size_t)(2 + k)]); it.set((uint16_t)(f + 1), 0); it.set((uint16_t)(f + 2), 0);
    }
    it.set(UF::ITEM_FIELD_RANDOM_PROPERTIES_ID, en.prop);
    it.set(UF::ITEM_FIELD_ENCHANTMENT, en.perm);
    it.set((uint16_t)(UF::ITEM_FIELD_ENCHANTMENT + 1), 0);
    it.set((uint16_t)(UF::ITEM_FIELD_ENCHANTMENT + 2), 0);
    it.set((uint16_t)(UF::ITEM_FIELD_ENCHANTMENT + 3), en.temp);
    it.set((uint16_t)(UF::ITEM_FIELD_ENCHANTMENT + 4), en.temp ? en.tempMs : 0);
    it.set((uint16_t)(UF::ITEM_FIELD_ENCHANTMENT + 5), en.temp ? en.charges : 0);
}
// the item shown on the model in a slot: the display-only outfit when one is on, else what is really worn
uint32_t visibleItem(const CharacterProfile& p, int slot) {
    return p.appearanceActive && p.appearanceEquipment[(size_t)slot] ? p.appearanceEquipment[(size_t)slot] : p.equipment[(size_t)slot];
}
uint64_t bagGuidFor(int j) { return 0x40000000u | (uint32_t)(0x4000 + j); }   // bags: a worn bag's container object
uint64_t bankBagGuidFor(int j) { return 0x40000000u | (uint32_t)(0x5000 + j); }   // a bank bag's container object
uint64_t bankGuidFor(int i) { return 0x40000000u | (uint32_t)(0x3000 + i); }   // batch F
constexpr uint16_t kBuybackPrice1 = 0x4CA;   // PLAYER_FIELD_BUYBACK_PRICE_1 (TIMESTAMP_1 follows 12 later)
uint64_t buybackGuidFor(int i) { return 0x40000000u | (uint32_t)(0x6000 + i); }   // parity audit S2: a buyback slot's item
uint32_t itemGuidFor(bool equipment, int slot) {
    return 0x40000000u | (uint32_t)(equipment ? (0x1000 + slot) : (0x2000 + slot));
}

// The class's starting spells, filtered by what the pack actually defines.
uint8_t fillClassSpells(const WorldData* data, uint8_t cls, std::array<uint32_t, kMaxSpellsPerUnit>& out) {
    static const uint32_t warrior[] = {6603, 78, 6673, 355};
    static const uint32_t rogue[] = {6603, 1752, 2098, 1766};
    static const uint32_t mage[] = {133, 116, 2136};
    static const uint32_t priest[] = {585, 2050, 2061, 1243};
    const uint32_t* list = warrior;
    int n = 4;
    if (cls == 4) { list = rogue; n = 4; }
    else if (cls == 8) { list = mage; n = 3; }
    else if (cls == 5) { list = priest; n = 4; }
    uint8_t count = 0;
    for (int i = 0; i < n && count < out.size(); ++i)
        if (!data || data->spell(list[i])) out[count++] = list[i];
    return count;
}


// WoWVita: one creature's create block (the login packets and a spawn that comes into range share it)
void addCreatureCreate(UpdateBuilder& u, Entity& ent) {
    if (ent.hidden) return;   // batch I: an invisible trigger - the client never sees it
    Entity* e = &ent;
    FieldSet f;
    f.set(UF::OBJECT_GUID, (uint32_t)e->guid);
    f.set((uint16_t)(UF::OBJECT_GUID + 1), (uint32_t)(e->guid >> 32));
    f.set(UF::OBJECT_TYPE, 0x9);
    f.set(UF::OBJECT_ENTRY, e->entry);
    {   // the template's scale (WoWVita: whole-world packs have giants and tiny critters)
        const float sc = e->scale > 0.05f && e->scale < 20.0f ? e->scale : 1.0f;
        uint32_t bits;
        std::memcpy(&bits, &sc, 4);
        f.set(UF::OBJECT_SCALE_X, bits);
    }
    f.set(UF::UNIT_HEALTH, (uint32_t)std::max<int32_t>(0, e->hp));
    f.set(UF::UNIT_MAXHEALTH, e->maxHp);
    f.set(UF::UNIT_LEVEL, e->level);
    f.set(UF::UNIT_FACTIONTEMPLATE, e->faction);
    f.set(UF::UNIT_BYTES_0, 0u | (1u << 8) | (0u << 16) | ((uint32_t)e->powerType << 24));
    f.set(UF::UNIT_POWER1 + e->powerType, wirePower(*e));
    f.set(UF::UNIT_MAXPOWER1 + e->powerType, wireMaxPower(*e));
    f.set(UF::UNIT_DISPLAYID, (uint32_t)e->displayId);
    f.set(UF::UNIT_NATIVEDISPLAYID, (uint32_t)e->displayId);
    f.set(UF::UNIT_NPC_FLAGS, e->npcFlags);
    f.set(UF::UNIT_BOUNDINGRADIUS, 0x3F000000u);
    f.set(UF::UNIT_COMBATREACH, 0x3FC00000u);
    if (e->dead) {   // parity audit N11: lootable sparkle only with loot left; skinnable survives re-entry
        bool any = e->lootMoney != 0;
        for (int i = 0; i < e->lootCount; ++i) any = any || !e->loot[(size_t)i].taken;
        if (any) f.set(UF::UNIT_DYNAMIC_FLAGS, 1);
    }
    // WoWVita step 6: creature_addon / template / scripts
    if (e->unitFlags || e->skinState == 1) f.set(UF::UNIT_FLAGS, e->unitFlags | (e->skinState == 1 ? 0x04000000u : 0u));
    if (e->standState) f.set(UF::UNIT_BYTES_1, e->standState);
    f.set(UF::UNIT_BYTES_2, e->sheathState);   // sheath (creature_addon / SET_SHEATH): 0 sheathed, 1 melee, 2 ranged
    if (e->emoteState) f.set(UF::UNIT_NPC_EMOTESTATE, e->emoteState);
    if (e->mountDisplay) f.set(UF::UNIT_MOUNTDISPLAYID, e->mountDisplay);
    for (int k = 0; k < 3; ++k)   // the creature's weapons (creature_equip_template)
        if (e->virtDisplay[k]) {
            f.set((uint16_t)(UF::UNIT_VIRTUAL_ITEM_SLOT_DISPLAY + k), e->virtDisplay[k]);
            f.set((uint16_t)(UF::UNIT_VIRTUAL_ITEM_INFO + 2 * k), e->virtInfo[k][0]);
            f.set((uint16_t)(UF::UNIT_VIRTUAL_ITEM_INFO + 2 * k + 1), e->virtInfo[k][1]);
        }
    if (e->petOwner) {   // parity pass: a pet / totem / guardian: whose it is (the client's pet frame, its colours)
        f.set((uint16_t)12, (uint32_t)e->petOwner); f.set((uint16_t)13, (uint32_t)(e->petOwner >> 32));   // SUMMONEDBY
        f.set((uint16_t)14, (uint32_t)e->petOwner); f.set((uint16_t)15, (uint32_t)(e->petOwner >> 32));   // CREATEDBY
        if (e->petKind == 1) {
            f.set(UF::UNIT_FIELD_PETNUMBER, e->petNumber);
            f.set((uint16_t)140, e->petNameTimestamp ? e->petNameTimestamp : 1);   // PET_NAME_TIMESTAMP (a name to ask for)
            if (e->petHunter) f.set((uint16_t)141, e->petXp);   // PETEXPERIENCE (NEXTLEVELEXP comes with the pet bar)
            // UNIT_FLAG_PLAYER_CONTROLLED; a hunter's pet can be renamed once (UNIT_FLAG_PET_RENAME)
            f.set(UF::UNIT_FLAGS, e->unitFlags | 0x8u | (e->petHunter && !e->petRenamed ? 0x10u : 0u));
        }
    } else if (e->petNumber) {   // a warlock's charmed demon: its pet number and name timestamp (HandleModCharm)
        f.set(UF::UNIT_FIELD_PETNUMBER, e->petNumber);
        f.set((uint16_t)140, e->petNameTimestamp ? e->petNameTimestamp : 1);
    }
    if (e->petOwner) {
        if (e->petHunter) {   // focus, happiness (happy), loyalty
            f.set(UF::UNIT_BYTES_0, 0u | (1u << 8) | (0u << 16) | (2u << 24));
            f.set(UF::UNIT_POWER1 + 2, (uint32_t)std::max(0, e->power)); f.set(UF::UNIT_MAXPOWER1 + 2, 100);
            f.set(UF::UNIT_POWER1 + 4, e->petHappiness); f.set(UF::UNIT_MAXPOWER1 + 4, 1050000);   // (batch E)
            f.set(UF::UNIT_BYTES_1, (uint32_t)e->standState | ((uint32_t)e->petLoyalty << 8));
        }
    }
    e->netO = e->o; e->netMoveState = 0;   // #204: the create block tells the client this facing
    e->netFlySent = e->scriptFly;
    addCreate(u, e->guid, 3, kUfHighGuid, e->x, e->y, e->z, e->o, f,
              e->scriptFly ? (uint32_t)MoveFlag::Flying : 0u);
}

// A companion's create block (at login, and when one is hired later: WoWVita)
void addBotCreate(UpdateBuilder& u, Entity& b, const CharacterProfile& pr, uint32_t mountDisplay = 0) {
    FieldSet f;
    f.set(UF::OBJECT_GUID, (uint32_t)b.guid);
    f.set((uint16_t)(UF::OBJECT_GUID + 1), (uint32_t)(b.guid >> 32));
    f.set(UF::OBJECT_TYPE, 0x19);
    f.set(UF::OBJECT_SCALE_X, 0x3F800000u);
    f.set(UF::UNIT_HEALTH, (uint32_t)std::max<int32_t>(0, b.hp));
    f.set(UF::UNIT_MAXHEALTH, b.maxHp);
    f.set(UF::UNIT_LEVEL, b.level);
    f.set(UF::UNIT_FACTIONTEMPLATE, b.faction ? b.faction : 1);
    f.set(UF::UNIT_BYTES_0, (uint32_t)pr.race | ((uint32_t)pr.cls << 8) | ((uint32_t)pr.gender << 16) |
                                  ((uint32_t)pr.powerType << 24));
    f.set(UF::UNIT_POWER1 + pr.powerType, wirePower(b));
    f.set(UF::UNIT_MAXPOWER1 + pr.powerType, wireMaxPower(b));
    f.set(UF::UNIT_DISPLAYID, b.displayId && b.displayId != 49 ? b.displayId : nativeDisplay(pr.race, pr.gender));   // (step 8: forms)
    f.set(UF::UNIT_NATIVEDISPLAYID, nativeDisplay(pr.race, pr.gender));
    f.set(UF::UNIT_BOUNDINGRADIUS, 0x3F000000u);
    f.set(UF::UNIT_COMBATREACH, 0x3FC00000u);
    f.set(UF::PLAYER_BYTES, (uint32_t)pr.skin | ((uint32_t)pr.face << 8) | ((uint32_t)pr.hairStyle << 16) |
                                ((uint32_t)pr.hairColor << 24));
    f.set(UF::PLAYER_BYTES_2, (uint32_t)pr.facialHair | ((uint32_t)pr.bankBagsBought << 16));
    for (int slot = 0; slot < 19; ++slot)
        f.set((uint16_t)(UF::PLAYER_VISIBLE_ITEM_1_0 + UF::PLAYER_VISIBLE_ITEM_STRIDE * slot), visibleItem(pr, slot));
    if (mountDisplay) f.set(UF::UNIT_MOUNTDISPLAYID, mountDisplay);   // #145: hired/transferred while riding
    b.netO = b.o; b.netMoveState = 0;   // #204: the create block tells the client this facing
    addCreate(u, b.guid, 4, kUfHighGuid, b.x, b.y, b.z, b.o, f);
}


// An elevator or tram (GAMEOBJECT_TYPE_TRANSPORT, e.g. the Deeprun Tram): vMaNGOS's ElevatorTransport sends its stationary
// position and the progress along its TransportAnimation key points (UPDATEFLAG_TRANSPORT, set for every type 11 object
// whether or not its animation rows are known); the client moves it from there. 0xFFFFFFFF: not one.
uint32_t elevatorProgress(const WorldData* d, const Entity& e) {
    if (e.goType != 11) return 0xFFFFFFFFu;
    const w3n::ElevatorAnim* a = d ? d->pathNodes.elevator(e.entry) : nullptr;
    if (!a || !a->valid()) return 0;   // no TransportAnimation rows (no transports.txt): progress 0, as a fresh ElevatorTransport
    // vMaNGOS's progress is time since the object was created, modulo the animation's total time. Ours is the wall
    // clock modulo the same total: the phase is arbitrary either way, but the wall clock keeps every carriage (and a
    // carriage re-created when it re-enters range) on one phase, matching the client's millisecond extrapolation.
    const auto now = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch()).count();
    return (uint32_t)((uint64_t)now % a->total());
}
// GAMEOBJECT_LEVEL of a type 11 object is its template's pause (data0), as GameObject::Create sets it.
uint32_t transportPause(const WorldData* d, const Entity& e) {
    if (!d || e.goType != 11) return 0;
    const GoTemplate* t = d->gameObject(e.entry);
    return t ? t->data[0] : 0;
}

// WoWVita: a world object's create block (1.12: no LIVING block, its position, its fields)
void addGoCreate(UpdateBuilder& u, const Entity& e, const GoSpawn* sp, uint32_t dyn, uint32_t elevProgress = 0xFFFFFFFFu,
                 uint32_t goLevel = 0) {
    Writer b;
    b.u8(kUpdateCreate2);
    b.packedGuid(e.guid);
    b.u8(5);                                   // object type: game object
    b.u8((uint8_t)(kUfHighGuid | kUfAll | kUfPosition | (elevProgress != 0xFFFFFFFFu ? kUfTransport : 0)));
    b.f32(e.x); b.f32(e.y); b.f32(e.z); b.f32(e.o);
    b.u32(0);                                  // high guid
    b.u32(1);                                  // all
    if (elevProgress != 0xFFFFFFFFu) b.u32(elevProgress);   // UPDATEFLAG_TRANSPORT: the progress
    FieldSet f;
    f.set(UF::OBJECT_GUID, (uint32_t)e.guid);
    f.set((uint16_t)(UF::OBJECT_GUID + 1), (uint32_t)(e.guid >> 32));
    f.set(UF::OBJECT_TYPE, 0x21);              // object | game object
    f.set(UF::OBJECT_ENTRY, e.entry);
    {
        const float sc = e.scale > 0.01f && e.scale < 50.0f ? e.scale : 1.0f;
        uint32_t bits;
        std::memcpy(&bits, &sc, 4);
        f.set(UF::OBJECT_SCALE_X, bits);
    }
    f.set(UF::GAMEOBJECT_DISPLAYID, e.displayId);
    f.set(UF::GAMEOBJECT_FLAGS, e.goFlags);   // T5: LOCKED/NO_INTERACT/IN_USE/transport as the object has them
    if (e.owner) {   // WoWVita step 4: a summoned object (the fishing bobber) names its caster
        f.set(UF::GAMEOBJECT_CREATED_BY, (uint32_t)e.owner);
        f.set((uint16_t)(UF::GAMEOBJECT_CREATED_BY + 1), (uint32_t)(e.owner >> 32));
    }
    float rot[4] = {0, 0, 0, 0};
    if (sp) for (int k = 0; k < 4; ++k) rot[k] = sp->rot[k];
    if (rot[0] == 0 && rot[1] == 0 && rot[2] == 0 && rot[3] == 0) { rot[2] = std::sin(e.o * 0.5f); rot[3] = std::cos(e.o * 0.5f); }
    for (int k = 0; k < 4; ++k) {
        uint32_t bits;
        std::memcpy(&bits, &rot[k], 4);
        f.set((uint16_t)(UF::GAMEOBJECT_ROTATION + k), bits);
    }
    f.set(UF::GAMEOBJECT_STATE, e.goState);
    const float pos[4] = {e.x, e.y, e.z, e.o};
    for (int k = 0; k < 4; ++k) {
        uint32_t bits;
        std::memcpy(&bits, &pos[k], 4);
        f.set((uint16_t)(15 + k), bits);       // GAMEOBJECT_POS_X .. FACING
    }
    f.set(UF::GAMEOBJECT_DYN_FLAGS, dyn);
    f.set(20, e.faction);                      // GAMEOBJECT_FACTION
    f.set(UF::GAMEOBJECT_TYPE_ID, e.goType);
    if (e.goType == 11) f.set(UF::GAMEOBJECT_LEVEL, goLevel);   // a transport's pause (GameObject::Create)
    f.set(UF::GAMEOBJECT_ANIMPROGRESS, 100);   // GO_ANIMPROGRESS_DEFAULT, as every GameObject::Create sends
    writeFields(b, f);
    u.raw(b.b);
}

}  // namespace

// ---------------------------------------------------------------- setup
static bool isTransmogTemplate(const CreatureTemplate* t) {
    return t && (t->subname == "Tabard Vendor" || t->subname == "Tabard Designer" ||
                 t->subname == "Guild Tabard Vendor" || t->subname == "Guild Tabard Designer");
}

void OfflineSession::setLanguage(const char* langCode) {
    const int lang = locLangFromCode(langCode);
    lang_ = lang > 0 ? lang : 0;
    langCode_ = locLangCode(lang_);
}

void OfflineSession::setup(const WorldData* data, const char* savePath, const char* langCode) {
    setLanguage(langCode);
    data_ = data;
    savePath_ = savePath ? savePath : "";
    world_.setData(data);
    // Entering the offline world again loads the tables anew, at the same address: whatever the last visit built from
    // them (the ships sail routes the tables own) points into freed memory and has to be built again.
    ships_.clear();
    shipsBuilt_ = false;
    nextShipTick_ = 0;
    onShip_ = 0;
    godHold_ = false;
    dbGossipOpts_.clear();
    opened_ = false;
    inWorld_ = false;
}

void OfflineSession::defaultPlayer() {
    CharacterProfile& p = save_.player;
    p = CharacterProfile();
    p.used = true;
    p.guid = 0x0000000000000001ull;
    p.name = "Recruit";
    p.race = 1; p.cls = 1; p.gender = 0;
    p.skin = 1; p.face = 1; p.hairStyle = 0; p.hairColor = 0; p.facialHair = 0;
    p.level = 1;
    p.xp = 0;
    p.nextXp = 400;
    p.maxHp = 120;
    p.hp = 120;
    p.powerType = 1;          // warrior: rage
    p.maxPower = 100;
    p.power = 0;
    p.money = 0;
    p.equipment[15] = 25;     // Worn Shortsword
    p.equipment[3] = 38;      // Recruit's Shirt
    p.spellCount = fillClassSpells(data_, p.cls, p.spells);
    p.mapId = data_ ? data_->mapId : 0;
    p.zoneId = data_ ? data_->zoneId : 0;
    p.x = data_ ? data_->spawnX : 0;
    p.y = data_ ? data_->spawnY : 0;
    p.z = data_ ? data_->spawnZ : 0;
    p.o = data_ ? data_->spawnO : 0;
}

bool OfflineSession::open(std::string& err) {
    openFailure_ = OfflineOpenFailure::None;
    openNotice_.clear();
    if (!data_) {
        openFailure_ = OfflineOpenFailure::NoWorldData;
        err = "no offline world data";
        return false;
    }
    { auto blank = std::make_unique<OfflineSaveData>(); save_ = *blank; }   // (a 140 KB temporary on the heap: the main thread's stack is 256 KB)
    std::string loadErr;
    if (offlineSaveExists(savePath_.c_str())) {
        OfflineLoadReport report;
        if (!loadOffline(savePath_.c_str(), save_, loadErr, &report)) {
            openFailure_ = report.failure;
            lastError_ = loadErr;
            err = "the offline save could not be read: " + loadErr;
            return false;
        }
        if (report.restored)
            openNotice_ = "The main offline save was unreadable, so an older backup copy was restored. "
                          "Progress since that backup may be missing.";
        // S4-C18: keep the state exactly as this session found it. Autosaves
        // rotate the generations every 20 s, so without this an odd load (or a
        // repair the player did not want) would seal itself in within a minute;
        // profile.w3d.session-bak stays put for a manual rollback.
        snapshotOfflineSave(savePath_.c_str(), report.source);
        if (save_.version < 35)   // an older save: what is worn and binds on equip was bound when it was put on
            for (CharacterProfile* pr : {&save_.player, &save_.roster[0], &save_.roster[1], &save_.roster[2], &save_.roster[3]})
                for (int s = 0; s < 19; ++s)
                    if (const ItemStats* is = pr->equipment[(size_t)s] ? data_->itemStat(pr->equipment[(size_t)s]) : nullptr; is && is->bonding == 2)
                        pr->equipBound |= 1u << s;
        if (!save_.rosterCount) {   // Tier0 G03: loadOffline compacted any roster holes, keeping every used character
            for (auto& box : save_.rosterMail) box.clear();   // nobody's mail: not the default character's
            clearSlotExtras(0);
            save_.rosterQuests[0].clear(); save_.rosterDone[0].clear();
            save_.rosterBook[0].clear(); save_.rosterBar[0].clear(); save_.rosterSkills[0].clear();
            defaultPlayer();
            save_.roster[0] = save_.player;
            save_.rosterCount = 1;
            save_.active = 0;
        }
    } else {
        defaultPlayer();
        save_.roster[0] = save_.player;
        save_.rosterCount = 1;
        save_.active = 0;
        save_.seed = 0x57334F46u;
    }
    for (uint8_t i = 1; i < save_.rosterCount; ++i)   // two characters with one guid (an older save): the later one gets its own
        for (uint8_t j = 0; j < i; ++j)
            if (save_.roster[i].guid == save_.roster[j].guid) { save_.roster[i].guid = freeGuid(); break; }
    prepareCompanions();
    refreshCharacters();
    opened_ = true;
    err.clear();
    return true;
}

void OfflineSession::prepareCompanions() {
    // Refresh the four companion templates (names/roles/equipment may come from a newer pack) while
    // keeping the progression the player earned.
    for (int i = 0; i < kMaxParty; ++i) {
        CharacterProfile& b = save_.bots[(size_t)i];
        const BotTemplate& t = data_->bots[(size_t)i];
        if (b.used && (b.skinLook[0] == 1 || b.skinLook[0] == 2)) {   // WoWVita: hired (its own kit) or dismissed: kept as is
            b.mapId = data_->mapId;
            b.zoneId = data_->zoneId;
            continue;
        }
        const bool fresh = !b.used;
        if (fresh) {
            b = CharacterProfile();
            b.used = true;
            b.isBot = true;
            b.guid = 0x0000000000000B01ull + (uint64_t)i;
            b.level = t.level;
            b.maxHp = t.hp;
            b.hp = (int32_t)t.hp;
            b.maxPower = t.power;
            b.power = (int32_t)t.power;
        }
        b.name = t.name;
        b.race = t.race; b.cls = t.cls; b.gender = t.gender;
        b.skin = t.skin; b.face = t.face; b.hairStyle = t.hairStyle; b.hairColor = t.hairColor; b.facialHair = t.facialHair;
        b.role = (uint8_t)t.role;
        if (!b.level) b.level = t.level;
        if (!b.maxHp) { b.maxHp = t.hp; b.hp = (int32_t)t.hp; }
        if (!b.maxPower) { b.maxPower = t.power; b.power = (int32_t)t.power; }
        b.powerType = t.powerType;
        b.equipment = t.equipment;
        b.spellCount = t.spellCount;
        for (uint8_t k = 0; k < t.spellCount; ++k) b.spells[k] = t.spells[k];
        b.mapId = data_->mapId;
        b.zoneId = data_->zoneId;
        if (!data_->spellInfos.empty()) {   // WoWVita step 8: "Start with 4" companions are whole characters too
            const int spec = companionPickSpec(b.cls, (Role)b.role, -1);
            if (spec >= 0) { b.skinLook[0] = 3; b.skinLook[1] = (uint8_t)spec; }
        }
        if (b.x == 0 && b.y == 0) {
            b.x = data_->spawnX + 2.0f + (float)i;
            b.y = data_->spawnY + 2.0f;
            b.z = data_->spawnZ;
        }
    }
}

void OfflineSession::refreshCharacters() {
    chars_.clear();
    for (uint8_t i = 0; i < save_.rosterCount && i < 4; ++i) {
        const CharacterProfile& p = save_.roster[i];
        if (!p.used) continue;
        Character c;
        c.guid = p.guid;
        c.name = p.name;
        c.race = p.race; c.cls = p.cls; c.gender = p.gender;
        c.skin = p.skin; c.face = p.face; c.hairStyle = p.hairStyle; c.hairColor = p.hairColor; c.facialHair = p.facialHair;
        c.level = (uint8_t)std::min<uint16_t>(p.level, 60);
        c.zone = p.zoneId;
        c.map = p.mapId;
        c.x = p.x; c.y = p.y; c.z = p.z;
        c.firstLogin = false;
        for (int k = 0; k < 20; ++k) {
            const uint32_t entry = k < 19 ? p.equipment[(size_t)k] : 0;
            c.equipDisplay[k] = 0;
            c.equipInv[k] = 0;
            if (!entry) continue;
            if (const ItemTemplate* it = data_ ? data_->item(entry) : nullptr) {
                c.equipDisplay[k] = it->displayId;
                c.equipInv[k] = (uint8_t)it->inventoryType;
            }
        }
        chars_.push_back(std::move(c));
    }
}

int OfflineSession::createCharacter(const CharCreateInfo& ci) {
    if (save_.rosterCount >= 4) return 0x35;   // too many characters
    if (ci.name.size() < 2) return 0x46;       // name too short
    if (ci.name.size() > 12) return 0x47;      // name too long
    for (char ch : ci.name)
        if (!((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z'))) return 0x48;
    for (uint8_t i = 0; i < save_.rosterCount; ++i)
        if (save_.roster[i].used && caseInsensitiveEqual(save_.roster[i].name, ci.name)) return 0x31;   // name in use
    CharacterProfile p;
    p.used = true;
    p.guid = freeGuid();
    p.name = ci.name;
    p.race = ci.race; p.cls = ci.cls; p.gender = ci.gender;
    p.skin = ci.skin; p.face = ci.face; p.hairStyle = ci.hairStyle; p.hairColor = ci.hairColor; p.facialHair = ci.facialHair;
    p.level = 1;
    p.nextXp = 400;
    p.maxHp = 120;
    p.hp = 120;
    p.powerType = ci.cls == 1 ? 1 : (ci.cls == 4 ? 3 : 0);
    p.maxPower = ci.cls == 1 ? 100 : (ci.cls == 4 ? 100 : 120);
    p.power = p.powerType == 1 ? 0 : (int32_t)p.maxPower;
    p.spellCount = fillClassSpells(data_, ci.cls, p.spells);
    p.mapId = data_ ? data_->mapId : 0;
    p.zoneId = data_ ? data_->zoneId : 0;
    if (data_) { p.x = data_->spawnX; p.y = data_->spawnY; p.z = data_->spawnZ; p.o = data_->spawnO; }
    save_.rosterBook[(size_t)save_.rosterCount].clear();
    save_.rosterSkills[(size_t)save_.rosterCount].clear();
    save_.rosterTalentResets[(size_t)save_.rosterCount] = 0;
    save_.rosterTalentResetDay[(size_t)save_.rosterCount] = 0;
    save_.rosterBar[(size_t)save_.rosterCount].clear();
    if (data_ && !data_->spellInfos.empty()) {   // WoWVita step 2: playercreateinfo (spells, gear, bar, start)
        startingKit(p, save_.rosterBook[(size_t)save_.rosterCount], save_.rosterBar[(size_t)save_.rosterCount]);
        p.maxHp = 0;   // the level tables decide (World::initPlayerFromTables)
        p.hp = 0;
        p.nextXp = 0;
        p.spellCount = 0;
        for (uint32_t sid : save_.rosterBook[(size_t)save_.rosterCount])
            if (p.spellCount < p.spells.size() && data_->spell(sid)) p.spells[p.spellCount++] = sid;
    }
    clearSlotExtras((size_t)save_.rosterCount);
    save_.roster[(size_t)save_.rosterCount] = p;   // append: the roster never has gaps
    save_.rosterQuests[(size_t)save_.rosterCount].clear();   // WoWVita: a new character's quests
    save_.rosterDone[(size_t)save_.rosterCount].clear();
    ++save_.rosterCount;
    refreshCharacters();
    save(nullptr);   // on disk at once, like a deletion: quitting or losing power on the character
                     // screen must not un-create the character (no autosave runs out of the world)
    return CHAR_CREATE_SUCCESS;
}

int OfflineSession::importCharacter(const std::string& text, std::string* nameOut) {
    // A recognised export only: the WCHAR header with a version this build
    // understands (1 or 2), and never an oversized/truncated file. Refusing
    // here leaves any existing character of that name untouched.
    if (text.size() > (1u << 20)) return 0x46;
    {
        size_t at = 0;
        bool headerOk = false;
        while (at < text.size()) {
            size_t e = text.find('\n', at);
            if (e == std::string::npos) e = text.size();
            std::string line = text.substr(at, e - at);
            at = e + 1;
            if (!line.empty() && line.back() == '\r') line.pop_back();
            if (line.empty()) continue;
            unsigned ver = 0;
            char extra = 0;
            headerOk = sscanf(line.c_str(), "WCHAR %u %c", &ver, &extra) == 1 && (ver == 1 || ver == 2);
            break;
        }
        if (!headerOk) return 0x46;
    }
    CharacterProfile p;
    std::vector<uint32_t> book, skills, bar(120, 0);
    std::vector<QuestLogEntry> quests;
    std::array<OfflineSaveData::Rep, 64> rep{};
    bool anyRep = false, havePos = false, haveBind = false, haveTaxi = false;
    bool overflow = false;   // a collection past the save's own caps: refuse whole, never truncate silently
    uint32_t bindMap = 0, bindZone = 0;
    float bx = 0, by = 0, bz = 0;
    std::array<uint32_t, 8> taxi{};
    uint32_t posMap = 0;
    float px = 0, py = 0, pz = 0, po = 0;
    size_t eqN = 0;
    int64_t impHp = -1, impPower = -1;   // WCHAR 2: health and power as they were
    uint32_t impPType = 0xFFu;
    std::vector<uint32_t> doneIds, petSpells;
    uint32_t petHpIn = 100;
    uint32_t petEntryIn = 0, petLvlIn = 0, petXpIn = 0, petHappIn = 0, petLoyIn = 0, demonIn = 0;
    std::string petNameIn;
    std::vector<SavedAura> auraIn;
    std::vector<SavedCooldown> cdIn;
    const int64_t unixNowIn = (int64_t)std::time(nullptr);
    p.used = true;
    p.level = 1;
    size_t slot = save_.rosterCount;
    size_t at = 0;
    while (at < text.size()) {
        size_t e = text.find('\n', at);
        if (e == std::string::npos) e = text.size();
        std::string line = text.substr(at, e - at);
        at = e + 1;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        char key[16] = {0};
        unsigned a = 0, b = 0, c = 0, d = 0, f = 0, g = 0;
        int n = sscanf(line.c_str(), "%15s", key);
        if (n != 1) continue;
        const char* rest = line.c_str() + strlen(key);
        const std::string k = key;
        if (k == "name") { char nm[64] = {0}; if (sscanf(rest, " %63s", nm) == 1) p.name = nm; }
        else if (k == "race") { if (sscanf(rest, " %u class %u gender %u", &a, &b, &c) == 3 && a <= 255 && b <= 255 && c <= 1) { p.race = (uint8_t)a; p.cls = (uint8_t)b; p.gender = (uint8_t)c; } }
        else if (k == "look") { if (sscanf(rest, " %u %u %u %u %u", &a, &b, &c, &d, &f) == 5 && a <= 255 && b <= 255 && c <= 255 && d <= 255 && f <= 255) { p.skin = (uint8_t)a; p.face = (uint8_t)b; p.hairStyle = (uint8_t)c; p.hairColor = (uint8_t)d; p.facialHair = (uint8_t)f; } }
        else if (k == "level") { if (sscanf(rest, " %u", &a) == 1) p.level = (uint16_t)std::max(1u, std::min(60u, a)); }
        else if (k == "xp") { if (sscanf(rest, " %u", &a) == 1) p.xp = a; }
        else if (k == "money") { if (sscanf(rest, " %u", &a) == 1) p.money = a; }
        else if (k == "pos") { float x, y, z, o; if (sscanf(rest, " %u %f %f %f %f", &a, &x, &y, &z, &o) == 5 && validPose(x, y, z, o)) { posMap = a; px = x; py = y; pz = z; po = o; havePos = true; } }
        else if (k == "eq") {
            unsigned tl = 0, ch = 0, rp = 0;
            if (sscanf(rest, " %u %u %u %u %u %u %u %u", &a, &b, &c, &d, &f, &tl, &ch, &rp) >= 5 && a < 19 && data_ && data_->item(b)) {
                p.equipment[a] = b; p.durLost[a] = (uint16_t)std::min(c, 65535u); p.equipEnch[a].perm = d; p.equipEnch[a].temp = f; ++eqN;
                if (rp && data_->randProps.count(rp)) p.equipEnch[a].prop = rp;
                if (f) { p.equipEnch[a].tempMs = tl; p.equipEnch[a].charges = (uint16_t)ch; }
            }
        }
        else if (k == "wbag") {   // a worn bag: only a real bag of the pack
            if (sscanf(rest, " %u %u", &a, &b) == 2 && a < 4 && data_ && data_->item(b)) {
                const ItemStats* is = data_->itemStat(b);
                if (is && is->containerSlots) p.wornBag[a] = b;
            }
        }
        else if (k == "bag" || k == "bank") {
            unsigned vs = 0xFFFFu, tl = 0, ch = 0, rp = 0;
            const int got = sscanf(rest, " %u %u %u %u %u %u %u %u %u", &a, &b, &c, &d, &f, &vs, &tl, &ch, &rp);
            if (got >= 5 && data_ && data_->item(a)) {
                BagItem bi; bi.entry = a; bi.count = (uint16_t)std::max(1u, std::min(b, 65535u)); bi.durLost = (uint16_t)std::min(c, 65535u); bi.ench.perm = d; bi.ench.temp = f;
                if (f && got >= 8) { bi.ench.tempMs = tl; bi.ench.charges = (uint16_t)ch; }
                if (got >= 9 && rp && data_->randProps.count(rp)) bi.ench.prop = rp;   // ("of the Bear": kept only when the pack knows it)
                if (k == "bag") { if (p.bagCount < kMaxBag) { bi.slot = (uint8_t)(got >= 6 && vs < 256 ? vs : 255); p.bag[p.bagCount++] = bi; } }
                else if (p.bankCount < (int)p.bank.size()) { bi.slot = (uint8_t)(got >= 6 && vs < 256 ? vs : 255); p.bank[(size_t)p.bankCount++] = bi; }
            }
        }
        else if (k == "wbank") {
            if (sscanf(rest, " %u %u", &a, &b) == 2 && a < (unsigned)kBankBags && data_ && data_->item(b)) {
                const ItemStats* is = data_->itemStat(b);
                if (is && is->containerSlots) p.bankBag[a] = b;
            }
        }
        else if (k == "bankslots") { if (sscanf(rest, " %u", &a) == 1) p.bankBagsBought = (uint8_t)std::min<unsigned>(a, (unsigned)kBankBags); }
        else if (k == "rest") { if (sscanf(rest, " %u", &a) == 1) p.restBonus = (float)std::min(a, 500000u); }   // rested XP caps far below this in game
        else if (k == "explored") { if (sscanf(rest, " %u %u", &a, &b) == 2 && a < 64) { p.explored[a] = b; } }
        else if (k == "bind") { float x, y, z; unsigned ar = 0; if (sscanf(rest, " %u %f %f %f %u", &a, &x, &y, &z, &ar) >= 4 && validPosition(x, y, z)) { haveBind = true; bindMap = a; bx = x; by = y; bz = z; bindZone = ar; } }
        else if (k == "taxi") { unsigned w[8] = {0}; if (sscanf(rest, " %u %u %u %u %u %u %u %u", &w[0], &w[1], &w[2], &w[3], &w[4], &w[5], &w[6], &w[7]) == 8) { haveTaxi = true; for (int i = 0; i < 8; ++i) taxi[(size_t)i] = w[i]; } }
        else if (k == "spell") { if (sscanf(rest, " %u", &a) == 1 && data_ && (data_->spellInfo(a) || data_->spell(a)) && std::find(book.begin(), book.end(), a) == book.end()) { if (book.size() >= 4000) overflow = true; else book.push_back(a); } }
        else if (k == "bar") { if (sscanf(rest, " %u %u %u", &a, &b, &c) == 3 && a < 120) bar[a] = b | (c << 24); }
        else if (k == "skill") { if (sscanf(rest, " %u %u %u", &a, &b, &c) == 3) { if (skills.size() >= 1000) overflow = true; else { skills.push_back(a); skills.push_back((b & 0xFFFF) | (c << 16)); } } }
        else if (k == "rep") { int sd; if (sscanf(rest, " %u %d %u %u", &a, &sd, &c, &d) == 4 && a < 64) { rep[a].standing = sd; rep[a].flags = (uint8_t)((c & 0x7F) | (d ? 0x80 : 0)); anyRep = true; } }
        else if (k == "hp") { if (sscanf(rest, " %u", &a) == 1) impHp = a; }
        else if (k == "power") { if (sscanf(rest, " %u %u", &a, &b) == 2) { impPType = a; impPower = b; } }
        else if (k == "done") {   // the quests handed in: "done id id id ..."
            const char* q = rest;
            unsigned id = 0;
            int used = 0;
            while (sscanf(q, " %u%n", &id, &used) == 1) { if (id) { if (doneIds.size() >= 16000) overflow = true; else doneIds.push_back(id); } q += used; }
        }
        else if (k == "pet") {
            char nm[64] = {0};
            if (sscanf(rest, " %u %u %u %u %u %63[^\n]", &a, &b, &c, &d, &f, nm) >= 5) { petEntryIn = a; petLvlIn = b; petXpIn = c; petHappIn = d; petLoyIn = f; petNameIn = nm; }
        }
        else if (k == "pethp") { if (sscanf(rest, " %u", &a) == 1) petHpIn = std::min(a, 100u); }
        else if (k == "petspell") { if (sscanf(rest, " %u", &a) == 1) { if (petSpells.size() >= 512) overflow = true; else petSpells.push_back(a); } }
        else if (k == "aura") {   // a buff and the time it had left: aura spell leftMs stacks charges
            if (sscanf(rest, " %u %u %u %u", &a, &b, &c, &d) >= 3 && data_ && data_->spellInfo(a) && false && auraIn.size() < 64) {
                SavedAura sa; sa.spell = a; sa.leftMs = b; sa.stacks = (uint8_t)std::max(1u, std::min(c, 255u)); sa.charges = (uint16_t)std::min(d, 65535u);
                auraIn.push_back(sa);
            }
        }
        else if (k == "cd" || k == "catcd") {   // a cooldown still running: cd spell leftMs / catcd category leftMs
            if (sscanf(rest, " %u %u", &a, &b) == 2 && b > 0 && cdIn.size() < 2000) cdIn.push_back({a, (uint8_t)(k == "catcd" ? 1 : 0), (uint32_t)(unixNowIn + (b + 999) / 1000)});
        }
        else if (k == "demon") { if (sscanf(rest, " %u", &a) == 1) demonIn = a; }
        else if (k == "quest") {
            if (sscanf(rest, " %u %u %u %u %u %u", &a, &b, &c, &d, &f, &g) == 6) {
                QuestLogEntry q; q.id = a; q.kills[0] = (uint16_t)b; q.kills[1] = (uint16_t)c; q.kills[2] = (uint16_t)d; q.kills[3] = (uint16_t)f; q.complete = g != 0;
                if (quests.size() >= 64) overflow = true; else quests.push_back(q);
            }
        }
    }
    if (overflow) return 0x46;   // past a save cap: refuse whole rather than silently losing the tail on save
    if (p.name.size() < 2 || p.name.size() > 12) return 0x46;
    for (char ch : p.name) if (!((ch >= 'A' && ch <= 'Z') || (ch >= 'a' && ch <= 'z'))) return 0x48;
    bool replacing = false;   // WoWVita: a character of that name is replaced by the export (a broken one gets fixed this way)
    for (uint8_t i = 0; i < save_.rosterCount; ++i)
        if (save_.roster[i].used && caseInsensitiveEqual(save_.roster[i].name, p.name)) { slot = i; replacing = true; break; }
    if (!replacing && save_.rosterCount >= 4) return 0x35;
    if (!p.race || !p.cls) return 0x46;
    (void)eqN;
    p.guid = replacing ? save_.roster[slot].guid : freeGuid();
    // Tier0 G03 (S3-B13): re-import replaces the same character (the documented fix path),
    // so what the export does not carry - mail, companions, raid locks, wardrobe, outfits -
    // is kept, not wiped. A fresh slot starts clean; a stale flight never survives either.
    if (!replacing) clearSlotExtras(slot);
    else save_.rosterFlight[slot].clear();
    p.powerType = p.cls == 1 ? 1 : (p.cls == 4 ? 3 : 0);
    p.maxPower = 100; p.power = p.powerType == 1 ? 0 : 100; p.maxHp = 0; p.hp = 0; p.nextXp = 0;
    if (impHp > 0) p.hp = (int32_t)impHp;   // (a character that is not fresh keeps its health; the tables cap it at the maximum)
    if (impPower >= 0 && impPType == (uint32_t)p.powerType && p.powerType == 0) p.power = (int32_t)impPower;   // (mana: rage and energy start over)
    p.mapId = data_ ? data_->mapId : 0; p.zoneId = data_ ? data_->zoneId : 0;
    if (data_) { p.x = data_->spawnX; p.y = data_->spawnY; p.z = data_->spawnZ; p.o = data_->spawnO; }
    if (havePos && data_ && data_->hasMap(posMap)) { p.mapId = posMap; p.x = px; p.y = py; p.z = pz; p.o = po; }   // where it stood, on any continent the pack has
    p.spellCount = 0;
    for (uint32_t sid : book)
        if (p.spellCount < p.spells.size() && data_ && data_->spell(sid)) p.spells[p.spellCount++] = sid;   // (the older short list)
    save_.roster[slot] = p;
    save_.rosterBook[slot] = book;
    save_.rosterBar[slot] = bar;
    save_.rosterSkills[slot] = skills;
    save_.rosterTalentResets[slot] = 0;
    save_.rosterTalentResetDay[slot] = 0;
    save_.rosterQuests[slot] = quests;
    save_.rosterAuras[slot] = auraIn;   // (save 23: its buffs and the cooldowns running)
    save_.rosterCooldowns[slot] = cdIn;
    {   // the quests handed in: what the client saw plus what they imply (the earlier part of every chain that was started)
        std::vector<uint32_t> done = doneIds;
        std::vector<uint32_t> work = doneIds;
        for (const QuestLogEntry& q : quests) work.push_back(q.id);
        std::unordered_set<uint32_t> seen(work.begin(), work.end());
        while (!work.empty()) {
            const uint32_t id = work.back();
            work.pop_back();
            const QuestDef* qd = data_ ? data_->quest(id) : nullptr;
            if (!qd) continue;
            uint32_t only = 0;
            int positive = 0;
            for (int32_t pq : qd->prev) if (pq > 0) { only = (uint32_t)pq; ++positive; }
            if (positive != 1) continue;   // (none: no earlier quest; several: any one of them, which is unknown)
            if (seen.insert(only).second) { done.push_back(only); work.push_back(only); }
        }
        std::sort(done.begin(), done.end());
        done.erase(std::unique(done.begin(), done.end()), done.end());
        save_.rosterDone[slot] = done;
    }
    {   // the worn bags' contents: each stored item to the slot it had, else the first free one the bags have
        auto bagSlotsOf = [&](int j) -> int { const ItemStats* is = p.wornBag[j] && data_ ? data_->itemStat(p.wornBag[j]) : nullptr; return is ? (int)std::min<uint32_t>(is->containerSlots, (uint32_t)kBagStride) : 0; };
        const int keyN = p.level > 60 ? 16 : p.level >= 50 ? 12 : p.level >= 40 ? 8 : 4;   // (Player::GetMaxKeyringSize)
        auto valid = [&](int v) { if (v < 0) return false; if (v >= kKeyringV) return v < kKeyringV + keyN; if (v < kBackpackSlots) return true; const int j = (v - kBackpackSlots) / kBagStride; return j < 4 && (v - kBackpackSlots) % kBagStride < bagSlotsOf(j); };
        auto taken = [&](int v, int except) { for (int i = 0; i < p.bagCount; ++i) if (i != except && p.bag[i].slot == v) return true; return false; };
        auto fits = [&](int v, uint32_t entry) {   // a key only in the keyring, a quiver takes arrows ...
            const bool key = itemBagFamily(data_, entry) == kBagFamilyKeys;
            if (v >= kKeyringV) return key;
            if (key) return false;
            return itemFitsBag(data_, v < kBackpackSlots ? 0u : p.wornBag[(v - kBackpackSlots) / kBagStride], entry);
        };
        for (int i = 0; i < p.bagCount; ++i) {
            if (valid(p.bag[i].slot) && fits(p.bag[i].slot, p.bag[i].entry) && !taken(p.bag[i].slot, i)) continue;
            p.bag[i].slot = 255;
            for (int v = 0; v < kMaxBag; ++v) if (valid(v) && fits(v, p.bag[i].entry) && !taken(v, i)) { p.bag[i].slot = (uint8_t)v; break; }
        }
        for (int i = p.bagCount - 1; i >= 0; --i)   // (no room for it in these bags: it is left out)
            if (p.bag[i].slot == 255) { for (int k = i; k + 1 < p.bagCount; ++k) p.bag[k] = p.bag[k + 1]; p.bag[--p.bagCount] = BagItem(); }
    }
    {   // the bank the same way
        for (int j = 0; j < kBankBags; ++j) if (j >= p.bankBagsBought && p.bankBag[j]) p.bankBagsBought = (uint8_t)(j + 1);
        auto bsl = [&](int j) -> int { const ItemStats* is = p.bankBag[j] && data_ ? data_->itemStat(p.bankBag[j]) : nullptr; return is ? (int)std::min<uint32_t>(is->containerSlots, (uint32_t)kBagStride) : 0; };
        auto valid = [&](int v) { if (v < 0) return false; if (v < kBankMain) return true; const int j = (v - kBankMain) / kBagStride; return j < kBankBags && (v - kBankMain) % kBagStride < bsl(j); };
        auto taken = [&](int v, int except) { for (int i = 0; i < p.bankCount; ++i) if (i != except && p.bank[(size_t)i].slot == v) return true; return false; };
        for (int i = 0; i < p.bankCount; ++i) {
            if (valid(p.bank[(size_t)i].slot) && !taken(p.bank[(size_t)i].slot, i)) continue;
            p.bank[(size_t)i].slot = 255;
            for (int v = 0; v < kMaxBank; ++v) if (valid(v) && !taken(v, i)) { p.bank[(size_t)i].slot = (uint8_t)v; break; }
        }
        for (int i = p.bankCount - 1; i >= 0; --i)
            if (p.bank[(size_t)i].slot == 255) { for (int k2 = i; k2 + 1 < p.bankCount; ++k2) p.bank[(size_t)k2] = p.bank[(size_t)k2 + 1]; p.bank[(size_t)(--p.bankCount)] = BagItem(); }
    }
    save_.roster[slot] = p;   // (the bags and the bank were put in order above, after the first copy: take it again)
    if (petEntryIn && data_ && data_->creature(petEntryIn) && p.cls == 3) {   // the hunter's pet
        CharacterProfile& rp = save_.roster[slot];
        rp.petEntry = petEntryIn; rp.petLevel = std::max<uint32_t>(1, std::min<uint32_t>(petLvlIn, p.level));
        rp.petXp = petXpIn; rp.petName = petNameIn == "?" ? data_->petDefaultName(petEntryIn) : petNameIn;   // pack8: family name
        rp.petHappiness = petHappIn; rp.petLoyalty = (uint8_t)std::max<uint32_t>(1, std::min<uint32_t>(petLoyIn, 6));
        rp.petLoyaltyPts = (int32_t)petLoyaltyStartPoints(rp.petLoyalty);
        rp.petHpPct = (uint8_t)std::max<uint32_t>(1, petHpIn); rp.petDead = false;
        rp.petTrained = true; rp.petTaught.clear(); rp.petTpUsed = 0;   // what it was taught (the trainable abilities), the points they took
        // The exported spellbook is authoritative; training metadata is only needed for point costs.
        auto first = [&](uint32_t sp) { auto c = data_->spellChain.find(sp); return c != data_->spellChain.end() && c->second.first ? c->second.first : sp; };
        auto rank = [&](uint32_t sp) { auto c = data_->spellChain.find(sp); return c != data_->spellChain.end() ? c->second.rank : 1; };
        for (uint32_t sp : petSpells) {
            if (!sp || !data_->spellInfo(sp)) continue;
            auto it = std::find_if(rp.petTaught.begin(), rp.petTaught.end(), [&](uint32_t old) { return first(old) == first(sp); });
            if (it == rp.petTaught.end()) rp.petTaught.push_back(sp);
            else if (rank(sp) > rank(*it)) *it = sp;
        }
        for (uint32_t sp : rp.petTaught)
            if (auto tp = data_->petTp.find(sp); tp != data_->petTp.end()) rp.petTpUsed += (int32_t)tp->second.tp;
    }
    if (demonIn && data_ && data_->creature(demonIn) && p.cls == 9) save_.roster[slot].petDemon = demonIn;   // the warlock's demon that was out
    save_.rosterBind[slot] = OfflineSaveData::Bind();
    save_.rosterMark[slot] = OfflineSaveData::Bind();
    if (haveBind && data_ && data_->hasMap(bindMap)) { auto& bd = save_.rosterBind[slot]; bd.map = bindMap; bd.zone = bindZone; bd.x = bx; bd.y = by; bd.z = bz; }
    save_.rosterTaxi[slot] = haveTaxi ? taxi : std::array<uint32_t, 8>{};
    save_.rosterRepSet[slot] = anyRep;
    if (anyRep)
        for (size_t i = 0; i < 64; ++i) save_.rosterRep[slot][i] = {rep[i].standing, rep[i].flags};
    // An export represents an existing character, not a fresh racial introduction.
    save_.rosterCinematicSeen[slot] = true;
    if (!replacing) ++save_.rosterCount;
    refreshCharacters();
    if (nameOut) *nameOut = p.name;
    return CHAR_CREATE_SUCCESS;
}

int OfflineSession::importExports(std::vector<std::string>* names) {
    savepaths::migrateKnownSaveFiles();   // adopt pre-saves/ exports (index + listed .wchar files)
    const std::string dir = savepaths::versionExportDir() + "/";   // per-version exports (classic offline)
    savepaths::recoverAtomicWrite(dir + "index.txt");
    std::string idx;
    if (savepaths::fileExists(dir + "index.txt") && !savepaths::readWholeFile(dir + "index.txt", idx))
        return 0;   // unreadable index: import nothing rather than a truncated subset
    if (idx.empty()) {
        // An empty/missing index strands any .wchar beside it (no directory listing to
        // rediscover them). The legacy indexes may still name them: merge those in.
        savepaths::migrateExportFolder(dir.substr(0, dir.size() - 1), savepaths::exportDir());
        savepaths::migrateExportFolder(dir.substr(0, dir.size() - 1), "sdmc:/3ds/w3dproto/export");
        if (!savepaths::readWholeFile(dir + "index.txt", idx) || idx.empty()) return 0;
    }
    int done = 0;
    std::string left;
    size_t dropped = 0;
    for (const std::string& file : savepaths::exportIndexEntries(idx, &dropped)) {
        std::string text;
        struct stat st {};
        const bool oversized = stat((dir + file).c_str(), &st) == 0 && st.st_size > (long)(1u << 20);
        if (!oversized && !savepaths::readWholeFile(dir + file, text)) {
            if (savepaths::fileExists(dir + file)) left += file + "\n";   // unreadable: keep listed, retry
            continue;   // gone: drop it from the index
        }
        std::string nm;
        const int rc = oversized ? 0x46 : importCharacter(text, &nm);   // oversized: refused whole, never truncated into a partial import
        // Retire the export under a name that overwrites nothing: an earlier .done/.bad
        // copy is the player's only record of that export.
        auto retire = [&](const char* suffix) {
            std::string to = dir + file + suffix;
            for (int n = 1; savepaths::fileExists(to); ++n)
                to = dir + file + suffix + "." + std::to_string(n);
            if (rename((dir + file).c_str(), to.c_str()) != 0) left += file + "\n";
        };
        if (rc == CHAR_CREATE_SUCCESS) {
            ++done;
            if (names) names->push_back(nm);
            retire(".done");
        } else if (rc == 0x35) {
            left += file + "\n";   // the roster is full: wait for a free slot
        } else {
            retire(".bad");
        }
    }
    if (dropped) {
        // Lines that are not plain file names stay in the index rather than being
        // silently dropped with the rewrite.
        for (size_t at = 0; at < idx.size();) {
            size_t e = idx.find('\n', at);
            if (e == std::string::npos) e = idx.size();
            std::string line = idx.substr(at, e - at);
            at = e + 1;
            while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
            if (!line.empty() && !savepaths::exportIndexEntrySafe(line))
                left += line + "\n";
        }
    }
    savepaths::writeFileAtomic(dir + "index.txt", left);
    if (done) save(nullptr);
    return done;
}

// WoWVita: the per-slot data a new character must not inherit from whoever was in the slot before (a deleted one), and a guid
// no other roster character has (two characters with one guid load as the same one)
void OfflineSession::clearSlotExtras(size_t slot) {
    save_.rosterTaxi[slot] = {};
    save_.rosterBind[slot] = OfflineSaveData::Bind();
    save_.rosterMark[slot] = OfflineSaveData::Bind();
    save_.rosterRep[slot] = {};
    save_.rosterRepSet[slot] = false;
    save_.rosterMail[slot].clear();
    save_.rosterLocks[slot].clear();
    save_.rosterInst[slot].clear();
    save_.rosterFlight[slot].clear();
    save_.rosterAuras[slot].clear();
    save_.rosterCooldowns[slot].clear();
    save_.rosterBots[slot] = {};
    save_.rosterBotGiven[slot] = {};
    save_.rosterWardrobe[slot].clear();   // Tier0 G03: no inheriting the previous occupant's appearances
    save_.rosterOutfits[slot] = {};
    save_.rosterOutfitUsed[slot] = 0;
    save_.rosterCinematicSeen[slot] = false;   // a (re)created character has not seen their race's intro yet
}

uint64_t OfflineSession::freeGuid() const {
    for (uint64_t g = 0x100;; ++g) {
        bool used = false;
        for (uint8_t i = 0; i < save_.rosterCount; ++i)
            if (save_.roster[i].used && save_.roster[i].guid == g) used = true;
        if (!used) return g;
    }
}

int OfflineSession::deleteCharacter(uint64_t guid) {
    for (uint8_t i = 0; i < save_.rosterCount; ++i) {
        if (!save_.roster[i].used || save_.roster[i].guid != guid) continue;
        for (uint8_t k = i; k + 1 < save_.rosterCount; ++k) {
            save_.roster[(size_t)k] = save_.roster[(size_t)k + 1];
            save_.rosterQuests[(size_t)k] = save_.rosterQuests[(size_t)k + 1];
            save_.rosterDone[(size_t)k] = save_.rosterDone[(size_t)k + 1];
            save_.rosterAuras[(size_t)k] = save_.rosterAuras[(size_t)k + 1];
            save_.rosterCooldowns[(size_t)k] = save_.rosterCooldowns[(size_t)k + 1];
            save_.rosterBook[(size_t)k] = save_.rosterBook[(size_t)k + 1];
            save_.rosterSkills[(size_t)k] = save_.rosterSkills[(size_t)k + 1];
            save_.rosterTalentResets[(size_t)k] = save_.rosterTalentResets[(size_t)k + 1];
            save_.rosterTalentResetDay[(size_t)k] = save_.rosterTalentResetDay[(size_t)k + 1];
            save_.rosterBar[(size_t)k] = save_.rosterBar[(size_t)k + 1];
            save_.rosterFlight[(size_t)k] = save_.rosterFlight[(size_t)k + 1];
            save_.rosterTaxi[(size_t)k] = save_.rosterTaxi[(size_t)k + 1];
            save_.rosterBind[(size_t)k] = save_.rosterBind[(size_t)k + 1];
            save_.rosterMark[(size_t)k] = save_.rosterMark[(size_t)k + 1];
            save_.rosterRep[(size_t)k] = save_.rosterRep[(size_t)k + 1];
            save_.rosterRepSet[(size_t)k] = save_.rosterRepSet[(size_t)k + 1];
            save_.rosterMail[(size_t)k] = save_.rosterMail[(size_t)k + 1];
            save_.rosterLocks[(size_t)k] = save_.rosterLocks[(size_t)k + 1];
            save_.rosterInst[(size_t)k] = save_.rosterInst[(size_t)k + 1];
            save_.rosterCinematicSeen[(size_t)k] = save_.rosterCinematicSeen[(size_t)k + 1];
            save_.rosterBots[(size_t)k] = save_.rosterBots[(size_t)k + 1];
            save_.rosterBotGiven[(size_t)k] = save_.rosterBotGiven[(size_t)k + 1];
            save_.rosterWardrobe[(size_t)k] = save_.rosterWardrobe[(size_t)k + 1];
            save_.rosterOutfits[(size_t)k] = save_.rosterOutfits[(size_t)k + 1];
            save_.rosterOutfitUsed[(size_t)k] = save_.rosterOutfitUsed[(size_t)k + 1];
        }
        // Tier0 G03 (S2-O01): slot references follow their character down the roster.
        // Mail from the deleted character becomes a creature letter (no COD payment or
        // expired return to whoever takes the slot); their auctions/bids pass to the
        // bot / nobody rather than to the character who shifts into the slot.
        for (auto& box : save_.rosterMail) for (auto& m : box) {
            if (m.type != 0) continue;
            if (m.senderSlot == i) { m.type = 3; m.senderSlot = 0; m.senderEntry = 0; }
            else if (m.senderSlot > i && m.senderSlot < 4) --m.senderSlot;
        }
        for (auto& a : save_.auctions) {
            if (a.owner == i + 1) a.owner = 0;
            else if (a.owner > i + 1 && a.owner <= 4) --a.owner;
            if (a.bidder == i + 1) a.bidder = 0;
            else if (a.bidder > i + 1 && a.bidder <= 4) --a.bidder;
        }
        clearSlotExtras((size_t)(save_.rosterCount - 1));
        save_.rosterFlight[(size_t)(save_.rosterCount - 1)].clear();
        save_.roster[(size_t)(save_.rosterCount - 1)] = CharacterProfile();
        save_.rosterQuests[(size_t)(save_.rosterCount - 1)].clear();
        save_.rosterDone[(size_t)(save_.rosterCount - 1)].clear();
        save_.rosterBook[(size_t)(save_.rosterCount - 1)].clear();
        save_.rosterSkills[(size_t)(save_.rosterCount - 1)].clear();
        save_.rosterTalentResets[(size_t)(save_.rosterCount - 1)] = 0;
        save_.rosterTalentResetDay[(size_t)(save_.rosterCount - 1)] = 0;
        save_.rosterBar[(size_t)(save_.rosterCount - 1)].clear();
        --save_.rosterCount;
        if (i < save_.active) --save_.active;
        if (save_.active >= save_.rosterCount) save_.active = 0;
        refreshCharacters();
        save(nullptr);   // (it stays deleted)
        return CHAR_DELETE_SUCCESS;
    }
    return 0x3A;
}

static uint32_t raceCinematicSequence(uint8_t race);   // ChrRaces.dbc field 16; defined near sendCinematicStart below

bool OfflineSession::enterWorld(uint64_t guid, uint32_t nowMs, float pos[3], float* orient) {
    if (!opened_ || !data_) return false;
    int active = -1;
    for (uint8_t i = 0; i < save_.rosterCount; ++i)
        if (save_.roster[i].used && save_.roster[i].guid == guid) active = i;
    if (active < 0) return false;
    save_.active = (uint8_t)active;
    buyback_ = {}; buybackCurrent_ = 0;   // (vMaNGOS: the buyback slots do not outlive the session)
    save_.bots = save_.rosterBots[(size_t)active];   // save 27: this character's own companions
    save_.botGiven = save_.rosterBotGiven[(size_t)active];
    prepareCompanions();
    save_.player = save_.roster[(size_t)active];
    if (save_.player.x == 0 && save_.player.y == 0 && data_) {
        save_.player.x = data_->spawnX; save_.player.y = data_->spawnY; save_.player.z = data_->spawnZ;
        save_.player.o = data_->spawnO;
    }
    const bool engineChar = data_ && !data_->spellInfos.empty();
    if (save_.player.maxHp == 0 && !engineChar) { save_.player.maxHp = 120; save_.player.hp = 120; }
    if (save_.player.hp <= 0 && !engineChar) save_.player.hp = (int32_t)save_.player.maxHp;
    playerGuid_ = guid;
    playerName_ = save_.player.name;
    onShip_ = 0;
    if (save_.player.transportEntry && !save_.player.ghost) {   // T2: back aboard where the ship is now
        // the saved deck offset is bounded like a movement claim (VerifyMovementInfo): a corrupt or
        // hand-edited save must not place the character arbitrarily far from its ship, and a ship the
        // pack no longer carries leaves it at the pack start, not saved coordinates in the sea
        const float* off = save_.player.transportOffset;
        const bool offsetOk = std::isfinite(off[0]) && std::isfinite(off[1]) && std::isfinite(off[2]) &&
                              std::isfinite(off[3]) && std::fabs(off[0]) <= 250.0f && std::fabs(off[1]) <= 250.0f &&
                              std::fabs(off[2]) <= 100.0f;
        if (offsetOk) {
            if (!shipsBuilt_) buildShips();
            for (Ship& sh : ships_) if (sh.entry == save_.player.transportEntry) {
                const TransportPose pose = sh.path->at(shipProgress(sh, nowMs), sh.period);
                if (pose.valid && data_->hasMap(pose.map)) {
                    float wpos[3], wo = 0;
                    transportToWorld(pose, off[0], off[1], off[2], off[3], wpos, &wo);
                    save_.player.mapId = pose.map;
                    save_.player.x = wpos[0]; save_.player.y = wpos[1]; save_.player.z = wpos[2];
                    save_.player.o = normalizeAngle(wo);
                    onShip_ = sh.guid;
                    for (int i = 0; i < 4; ++i) shipOffset_[i] = off[i];
                }
                break;
            }
        }
        if (!onShip_) {
            save_.player.transportEntry = 0;
            save_.player.mapId = data_->mapId;
            save_.player.x = data_->spawnX; save_.player.y = data_->spawnY; save_.player.z = data_->spawnZ;
            save_.player.o = data_->spawnO;
        }
    }
    mapId_ = data_->hasMap(save_.player.mapId) ? save_.player.mapId : data_->mapId;   // WoWVita: a continent the pack has
    if (save_.player.mapId != mapId_) {   // (a character saved on a continent this pack lacks: back to the pack's start)
        save_.player.mapId = mapId_;
        save_.player.x = data_->spawnX; save_.player.y = data_->spawnY; save_.player.z = data_->spawnZ; save_.player.o = data_->spawnO;
    }
    target_ = 0;
    lootGuid_ = 0;
    ghost_ = false;
    inWorld_ = true;
    incoming_.clear();
    outgoing_.clear();
    for (int i = 0; i < kMaxParty; ++i) world_.setCompanionGivenMask(i, save_.botGiven[(size_t)i]);   // (step 8: items it was given)
    world_.presetGameEvents(currentGameEvents());   // WoWVita: the holidays running now, so the first pass brings their spawns
    gameEventsNextMs_ = nowMs + 30000;
    world_.resumeInstances = &save_.rosterInst[(size_t)std::min<int>(3, (int)save_.active)]; world_.resumeUnix = (int64_t)std::time(nullptr);   // parity item 9: the dungeons as they were left
    world_.reset(nowMs, save_.seed, save_.player, save_.bots, partyEnabled_);
    world_.resumeInstances = nullptr;
    world_.setQuestState(save_.rosterQuests[(size_t)active], save_.rosterDone[(size_t)active]);   // WoWVita
    setupEngineCharacter(active);   // WoWVita step 2
    corpse_ = Corpse();
    envLastMs_ = 0; falling_ = false; fallPrevFlags_ = 0; fallTransportGuid_ = 0; lavaPulseMs_ = 0; breath_ = Mirror(); fatigue_ = Mirror();
    feignMirrorSpell_ = 0; feignMirrorEndMs_ = 0;
    if (world_.useSpellEngine() && save_.player.logoutTime > 0) {   // (parity sweep 4: the rest gathered while logged out)
        const int64_t away = (int64_t)std::time(nullptr) - save_.player.logoutTime;
        if (away > 0) world_.restOffline(away);
    }
    if (save_.player.ghost) if (Entity* p = world_.player()) {   // parity pass: logged out as a ghost: a ghost again, the body waits
        ghost_ = true;
        p->dead = true; p->hp = 1; p->victim = 0;
        corpse_.set = true; corpse_.map = save_.player.corpseMap;
        corpse_.x = save_.player.corpseX; corpse_.y = save_.player.corpseY; corpse_.z = save_.player.corpseZ;
        corpse_.reclaimAtMs = nowMs;
        world_.playerGhost = true;
        world_.playerCorpseSet = true;
        world_.playerCorpse[0] = corpse_.x; world_.playerCorpse[1] = corpse_.y; world_.playerCorpse[2] = corpse_.z;
        world_.playerCorpseMap = corpse_.map;
    }
    if (world_.useSpellEngine() && !ghost_) world_.restorePets(nowMs);   // parity pass: the pet that was out at logout
    applyRaidLocks(mapId_);
    openLockedDoors();
    if (mapId_ == 409 || mapId_ == 249 || mapId_ == 469 || mapId_ == 230 || mapId_ == 329 || mapId_ == 531 || mapId_ == 533 || World::scriptedMap(mapId_)) world_.instanceEnter(mapId_, nowMs);
    if (!ghost_) raidAlliesForMap(mapId_, nowMs);   // batch H: logged in inside a raid - a fresh raid
    lastPartyStats_ = 0;
    lastMoveSend_ = 0;
    lastSave_ = nowMs;
    partyHash_ = 0;
    lastPartyFull_ = 0;
    if (Entity* p = world_.player()) {
        pos[0] = p->x; pos[1] = p->y; pos[2] = p->z;
        if (orient) *orient = p->o;
    }
    loginPackets(nowMs);
    return true;
}

void OfflineSession::syncProfiles() {
    if (!inWorld_) return;
    for (int i = 0; i < kMaxParty + 1; ++i) world_.syncProfileFromEntity(i);
    save_.player = world_.playerProfile();
    save_.player.logoutTime = (int64_t)std::time(nullptr);   // (parity sweep 4: rest builds up while away)
    save_.player.transportEntry = 0;   // T2: logged out aboard - back on its deck at login, not in the sea
    if (onShip_ && !ghost_) {
        if (!shipsBuilt_) buildShips();
        for (const Ship& sh : ships_) if (sh.guid == onShip_) {
            save_.player.transportEntry = sh.entry;
            for (int i = 0; i < 4; ++i) save_.player.transportOffset[i] = shipOffset_[i];
        }
    }
    save_.player.ghost = ghost_ && corpse_.set;   // (parity pass: a ghost stays one over a logout)
    save_.player.corpseMap = corpse_.map; save_.player.corpseX = corpse_.x; save_.player.corpseY = corpse_.y; save_.player.corpseZ = corpse_.z;
    for (int i = 0; i < kMaxParty; ++i) save_.bots[(size_t)i] = world_.botProfile(i);
    for (int i = 0; i < kMaxParty; ++i) save_.botGiven[(size_t)i] = world_.companionGivenMask(i);
    if (save_.active < 4) {   // save 27: they belong to this character
        save_.rosterBots[save_.active] = save_.bots;
        save_.rosterBotGiven[save_.active] = save_.botGiven;
    }
    save_.quests = world_.questLog();
    if (save_.active < 4) {   // WoWVita: the character's own quests
        save_.rosterQuests[save_.active] = world_.questLog();
        save_.rosterDone[save_.active] = world_.questsDone();
        if (world_.useSpellEngine()) {   // WoWVita step 2
            save_.rosterBook[save_.active] = world_.spellBook();
            save_.rosterSkills[save_.active] = world_.skillsBlob();
            save_.rosterTalentResets[save_.active] = world_.talentResets;
            save_.rosterTalentResetDay[save_.active] = world_.talentResetDay;
            save_.rosterTaxi[save_.active] = world_.taxiMask;   // WoWVita step 5
            save_.rosterFlight[save_.active] = world_.flightRoute();   // batch K (empty: on the ground)
            save_.rosterInst[save_.active] = exportInstances();   // parity item 9
            if (!data_->factionEntries.empty()) {   // WoWVita step 7
                save_.rosterRepSet[save_.active] = true;
                for (int i = 0; i < kRepListMax; ++i) {
                    const World::RepState& r = world_.rep[(size_t)i];
                    save_.rosterRep[save_.active][(size_t)i] = {r.standing, (uint8_t)(r.flags | (r.known ? 0x80 : 0))};
                }
            }
            if (world_.mark.set) {
                auto& m = save_.rosterMark[save_.active];
                m.map = world_.mark.map; m.zone = world_.mark.zone; m.x = world_.mark.x; m.y = world_.mark.y; m.z = world_.mark.z;
            } else save_.rosterMark[save_.active] = OfflineSaveData::Bind();
            if (world_.bind.set) {
                auto& b = save_.rosterBind[save_.active];
                b.map = world_.bind.map; b.zone = world_.bind.zone; b.x = world_.bind.x; b.y = world_.bind.y; b.z = world_.bind.z;
            }
            if (actionBar_.size() == 120) save_.rosterBar[save_.active] = actionBar_;
            if (const Entity* pe = world_.player()) {   // save 23: buffs and cooldowns
                save_.rosterAuras[save_.active] = world_.savedAuras(*pe);
                save_.rosterCooldowns[save_.active] = world_.savedCooldowns(*pe, (int64_t)std::time(nullptr));
            }
        }
    }
    save_.commands.tank = world_.bot(0) ? world_.bot(0)->tacticalMode : 1;
    save_.commands.healer = world_.bot(1) ? world_.bot(1)->tacticalMode : 1;
    save_.commands.dps1 = world_.bot(2) ? world_.bot(2)->tacticalMode : 1;
    save_.commands.dps2 = world_.bot(3) ? world_.bot(3)->tacticalMode : 1;
    // save 42: the scripts' saved variables, server-wide like vMaNGOS's database table
    save_.savedVariables.clear();
    for (const auto& [index, value] : world_.savedVariables_) save_.savedVariables[index] = value;
    save_.goState = world_.savedGoState((int64_t)std::time(nullptr));   // save 47: used objects
    if (save_.active < 4) save_.roster[save_.active] = save_.player;
}

bool OfflineSession::save(std::string* errOut) {
    std::string err;
    syncProfiles();
    if (save_.playTimeSec == 0) save_.playTimeSec = 1;
    if (!saveOffline(savePath_.c_str(), save_, err)) {
        lastError_ = err;
        if (errOut) *errOut = err;
        return false;
    }
    if (errOut) errOut->clear();
    return true;
}

bool OfflineSession::saveAsync(std::string* errOut) {
    std::string err;
    syncProfiles();
    if (save_.playTimeSec == 0) save_.playTimeSec = 1;
    if (!saveOfflineAsync(savePath_.c_str(), save_, err)) {
        lastError_ = err;
        if (errOut) *errOut = err;
        return false;
    }
    if (errOut) errOut->clear();
    return true;
}

bool OfflineSession::leaveWorld(std::string* errOut) {
    if (!inWorld_) { if (errOut) errOut->clear(); return true; }
    std::string err;
    const bool ok = save(&err);   // S6-D08: a full/removed card at logout is reported, not swallowed
    if (!ok && trace) trace("save FAILED at logout: " + err);
    if (errOut) *errOut = err;
    inWorld_ = false;
    world_.clearEvents();
    return ok;
}

// ---------------------------------------------------------------- packet plumbing
void OfflineSession::send(uint16_t op, Bytes data) {
    outgoing_.emplace_back(op, std::move(data));
    stats.maxOutQueue = std::max<uint32_t>(stats.maxOutQueue, (uint32_t)outgoing_.size());
}

void OfflineSession::flush() {
    if (outgoing_.empty()) return;
    std::vector<std::pair<uint16_t, Bytes>> out;
    out.swap(outgoing_);
    if (!sink_) return;
    for (auto& p : out) {
        ++stats.packetsOut;
        sink_(p.first, p.second);
    }
}

void OfflineSession::sendUpdateObject(const Bytes& body) { send(SMSG_UPDATE_OBJECT, body); }

void OfflineSession::sendChat(uint8_t type, uint64_t sender, const std::string& text, const std::string& name) {
    Writer w;
    w.u8(type);
    w.u32(7);   // LANG_COMMON
    if (type == 0x0D || type == 0x1A || type == 0xE0) {
        // pack2: monster emote / whisper carry the sender's name first, then the target guid -
        // no sender guid. Writing the guid first (as monster say/yell do) made every such line
        // unparseable: the client read the guid as the name length and dropped the packet, so
        // no creature whisper or emote line ever showed.
        w.u32((uint32_t)name.size() + 1);
        w.raw(name.c_str(), name.size() + 1);
        w.u64(0);
    } else if (type == 0x0B || type == 0x0C) {
        w.u64(sender);
        w.u32((uint32_t)name.size() + 1);
        w.raw(name.c_str(), name.size() + 1);
        w.u64(0);
    } else if (type == 0x00 || type == 0x01 || type == 0x05) {
        w.u64(sender);
        w.u64(sender);
    } else {
        w.u64(sender);
    }
    w.u32((uint32_t)text.size() + 1);
    w.raw(text.c_str(), text.size() + 1);
    w.u8(0);
    send(SMSG_MESSAGECHAT, w.b);
}

void OfflineSession::speakCompanion(int slot, CompanionDialogue event, uint32_t nowMs) {
    if (slot < 0 || slot >= kMaxGroup) return;
    const Entity* bot = world_.bot(slot);
    if (!bot || !bot->alive()) return;
    const auto& profile = world_.botProfile(slot);
    if (profile.skinLook[0] != 1) return;
    const unsigned count = companionDialogueVariantCount(event, profile.race);
    if (!count) return;
    if (dialogueVariantGuid_[slot] != bot->guid) {
        dialogueVariantGuid_[slot] = bot->guid;
        dialogueLastVariant_[slot].fill(0);
        dialogueFrequency_[slot] = DialogueFrequency{};
    }
    auto frequency = dialogueFrequency_[slot];
    if (!frequency.allow(dialogueFrequencyCategory(event), nowMs)) return;
    if (!dialoguePartyGate_.allow(dialoguePartyPriority(event), nowMs)) return;
    dialogueFrequency_[slot] = frequency;
    auto& last = dialogueLastVariant_[slot][static_cast<unsigned>(event)];
    static std::mt19937 dialogueRng(std::random_device{}());
    const unsigned draw = std::uniform_int_distribution<unsigned>(0, dialogueChoiceCount(count, last) - 1)(dialogueRng);
    const unsigned variant = dialogueChoice(count, last, draw);
    const char* line = companionDialogue(event, profile.race, variant);
    if (!line) return;
    last = static_cast<uint8_t>(variant + 1);
    (void)nowMs;
    sendChat(0x0B, bot->guid, line, profile.name);
}

void OfflineSession::speakParty(CompanionDialogue event, uint32_t nowMs) {
    for (int i = 0; i < kMaxGroup; ++i) {
        const Entity* bot = world_.bot(i);
        if (bot && bot->alive() && world_.botProfile(i).skinLook[0] == 1) {
            speakCompanion(i, event, nowMs);
            return;
        }
    }
}

void OfflineSession::errorLine(const std::string& text, uint32_t nowMs) { (void)nowMs; sendChat(0x0A, 0, text); }

// batch K: Player::SendEquipError - SMSG_INVENTORY_CHANGE_FAILURE: u8 InventoryResult (CANT_EQUIP_LEVEL_I: u32 the level
// first), u64 item, u64 item2, u8 0; the client shows it as the red error line
void OfflineSession::equipError(uint8_t code, uint32_t level, uint64_t item, const std::string& why) {
    Writer w;
    w.u8(code);
    if (code == 1) w.u32(level);
    w.u64(item);
    w.u64(0);
    w.u8(0);
    if (!why.empty()) { for (char c : why) w.u8((uint8_t)c); w.u8(0); }   // (ours only: the reason in words, a C string after the standard fields)
    send(0x112, w.b);
}

void OfflineSession::sendSelfFields() {
    Entity* p = world_.player();
    if (!p) return;
    FieldSet f;
    f.set(UF::UNIT_HEALTH, (uint32_t)std::max<int32_t>(0, p->hp));
    f.set(UF::UNIT_MAXHEALTH, p->maxHp);
    f.set(UF::UNIT_POWER1 + p->powerType, wirePower(*p));
    f.set(UF::UNIT_MAXPOWER1 + p->powerType, wireMaxPower(*p));
    f.set(UF::UNIT_LEVEL, p->level);
    f.set(UF::PLAYER_XP, p->levelXp);
    f.set(UF::PLAYER_NEXT_LEVEL_XP, p->nextLevelXp);
    f.set(UF::PLAYER_FIELD_COINAGE, p->money);
    f.set(UF::PLAYER_AMMO_ID, world_.playerProfile().selectedAmmo);
    f.set(UF::PLAYER_FLAGS, playerFlags());
    f.set(UF::PLAYER_BYTES_2, playerBytes2());
    f.set(UF::PLAYER_BYTES_3, playerBytes3());   // remainders 22 (F11)
    f.set(UF::PLAYER_REST_STATE_EXPERIENCE, (uint32_t)world_.playerProfile().restBonus);
    UpdateBuilder u;
    addValues(u, p->guid, f);
    sendUpdateObject(u.finish());
}

void OfflineSession::sendInventory() {
    Entity* p = world_.player();
    if (!p) return;
    const CharacterProfile& pr = world_.playerProfile();
    UpdateBuilder u;
    FieldSet self;
    // Worn items are visible on the model: PLAYER_VISIBLE_ITEM_1_0 + 12 * slot.
    for (int slot = 0; slot < 19; ++slot) {
        const uint32_t entry = pr.equipment[(size_t)slot];
        self.set((uint16_t)(UF::PLAYER_VISIBLE_ITEM_1_0 + UF::PLAYER_VISIBLE_ITEM_STRIDE * slot), visibleItem(pr, slot));
        if (!entry) {   // WoWVita: an emptied slot (an off hand moved to the backpack)
            const uint16_t f = (uint16_t)(UF::PLAYER_FIELD_INV_SLOT_HEAD + slot * 2);
            self.set(f, 0);
            self.set((uint16_t)(f + 1), 0);
            continue;
        }
        const uint64_t g = itemGuidFor(true, slot);
        const uint16_t f = (uint16_t)(UF::PLAYER_FIELD_INV_SLOT_HEAD + slot * 2);
        self.set(f, (uint32_t)g);
        self.set((uint16_t)(f + 1), (uint32_t)(g >> 32));
        FieldSet it;
        it.set(UF::OBJECT_GUID, (uint32_t)g);
        it.set((uint16_t)(UF::OBJECT_GUID + 1), (uint32_t)(g >> 32));
        it.set(UF::OBJECT_TYPE, 0x3);
        it.set(UF::OBJECT_ENTRY, entry);
        it.set(UF::OBJECT_SCALE_X, 0x3F800000u);
        it.set(UF::ITEM_FIELD_STACK_COUNT, pr.equipCount[(size_t)slot]);
        it.set((uint16_t)(UF::ITEM_FIELD_SPELL_CHARGES + world_.itemChargeSlot(entry)), (uint32_t)world_.itemChargesLeft(entry, pr.equipCharges[(size_t)slot]));
        if (pr.equipBound & (1u << slot) || world_.itemBound(entry, 0)) it.set(UF::ITEM_FIELD_FLAGS, 0x1);   // ITEM_FLAG_BINDED
        setEnchantFields(it, pr.equipEnch[(size_t)slot], data_);   // batch C2
        if (const uint32_t md = world_.maxDurability(entry)) {   // WoWVita: durability
            it.set(UF::ITEM_FIELD_DURABILITY, world_.slotDurability(slot));
            it.set(UF::ITEM_FIELD_MAXDURABILITY, md);
        }
        addCreateItem(u, g, it);
    }
    // Backpack slots 23..38 and the four worn bags (slots 19..22, container objects holding the rest).
    {
        FieldSet bagF[4];
        int bagSlots[4];
        bool bagUsed[4];
        for (int j = 0; j < 4; ++j) {
            bagSlots[j] = world_.bagSlotsOf(j);
            bagUsed[j] = pr.wornBag[j] && bagSlots[j] > 0;
            if (!bagUsed[j]) continue;
            const uint64_t g = bagGuidFor(j);
            bagF[j].set(UF::OBJECT_GUID, (uint32_t)g);
            bagF[j].set((uint16_t)(UF::OBJECT_GUID + 1), (uint32_t)(g >> 32));
            bagF[j].set(UF::OBJECT_TYPE, 0x7);
            bagF[j].set(UF::OBJECT_ENTRY, pr.wornBag[j]);
            bagF[j].set(UF::OBJECT_SCALE_X, 0x3F800000u);
            bagF[j].set(UF::ITEM_FIELD_STACK_COUNT, 1);
            bagF[j].set(UF::CONTAINER_FIELD_NUM_SLOTS, (uint32_t)bagSlots[j]);
            for (int k = 0; k < bagSlots[j]; ++k) {
                bagF[j].set((uint16_t)(UF::CONTAINER_FIELD_SLOT_1 + 2 * k), 0);
                bagF[j].set((uint16_t)(UF::CONTAINER_FIELD_SLOT_1 + 2 * k + 1), 0);
            }
        }
        bool filled[kBackpackSlots] = {}, keyFilled[kKeyringMax] = {};
        for (int i = 0; i < pr.bagCount && i < kMaxBag; ++i) {
            if (!pr.bag[i].entry) continue;
            const int v = pr.bag[i].slot;
            const bool inKeyring = v >= kKeyringV;
            const int bj = (v < kBackpackSlots || inKeyring) ? -1 : (v - kBackpackSlots) / kBagStride;
            const int bs = (v < kBackpackSlots || inKeyring) ? 0 : (v - kBackpackSlots) % kBagStride;
            if (inKeyring && v >= kKeyringV + world_.keyringSize()) continue;
            if (!inKeyring && v >= kBackpackSlots && (bj > 3 || !bagUsed[bj] || bs >= bagSlots[bj])) continue;   // (a slot that does not exist any more)
            const uint64_t g = itemGuidFor(false, i);
            if (inKeyring) {   // PLAYER_FIELD_KEYRING_SLOT_1 (slot 81 + i on the wire)
                keyFilled[v - kKeyringV] = true;
                const uint16_t f = (uint16_t)(UF::PLAYER_FIELD_KEYRING_SLOT_1 + (v - kKeyringV) * 2);
                self.set(f, (uint32_t)g);
                self.set((uint16_t)(f + 1), (uint32_t)(g >> 32));
            } else if (bj < 0) {
                filled[v] = true;
                const uint16_t f = (uint16_t)(UF::PLAYER_FIELD_INV_SLOT_HEAD + (23 + v) * 2);
                self.set(f, (uint32_t)g);
                self.set((uint16_t)(f + 1), (uint32_t)(g >> 32));
            } else {
                bagF[bj].set((uint16_t)(UF::CONTAINER_FIELD_SLOT_1 + 2 * bs), (uint32_t)g);
                bagF[bj].set((uint16_t)(UF::CONTAINER_FIELD_SLOT_1 + 2 * bs + 1), (uint32_t)(g >> 32));
            }
            FieldSet it;
            it.set(UF::OBJECT_GUID, (uint32_t)g);
            it.set((uint16_t)(UF::OBJECT_GUID + 1), (uint32_t)(g >> 32));
            it.set(UF::OBJECT_TYPE, 0x3);
            it.set(UF::OBJECT_ENTRY, pr.bag[i].entry);
            it.set(UF::OBJECT_SCALE_X, 0x3F800000u);
            if (bj >= 0) {   // ITEM_FIELD_CONTAINED: the bag it is in
                it.set(UF::ITEM_FIELD_CONTAINED, (uint32_t)bagGuidFor(bj));
                it.set((uint16_t)(UF::ITEM_FIELD_CONTAINED + 1), (uint32_t)(bagGuidFor(bj) >> 32));
            }
            it.set(UF::ITEM_FIELD_STACK_COUNT, pr.bag[i].count ? pr.bag[i].count : 1);
            it.set((uint16_t)(UF::ITEM_FIELD_SPELL_CHARGES + world_.itemChargeSlot(pr.bag[i].entry)), (uint32_t)world_.itemChargesLeft(pr.bag[i].entry, pr.bag[i].spellCharges));
            it.set(UF::ITEM_FIELD_FLAGS, ((pr.bag[i].flags & kBagUnlocked) ? 0x4u : 0u) |   // (batch C: ITEM_FLAG_UNLOCKED)
                   (world_.itemBound(pr.bag[i].entry, pr.bag[i].flags) ? 0x1u : 0u));   // ITEM_FLAG_BINDED ("Soulbound")
            setEnchantFields(it, pr.bag[i].ench, data_);
            if (const uint32_t md = world_.maxDurability(pr.bag[i].entry)) {
                it.set(UF::ITEM_FIELD_DURABILITY, world_.bagDurability(i));
                it.set(UF::ITEM_FIELD_MAXDURABILITY, md);
            }
            addCreateItem(u, g, it);
        }
        for (int k = 0; k < kKeyringMax; ++k) {   // the keyring's empty slots too
            if (keyFilled[k]) continue;
            const uint16_t f = (uint16_t)(UF::PLAYER_FIELD_KEYRING_SLOT_1 + k * 2);
            self.set(f, 0);
            self.set((uint16_t)(f + 1), 0);
        }
        for (int v = 0; v < kBackpackSlots; ++v) {   // an empty slot is empty again
            if (filled[v]) continue;
            const uint16_t f = (uint16_t)(UF::PLAYER_FIELD_INV_SLOT_HEAD + (23 + v) * 2);
            self.set(f, 0);
            self.set((uint16_t)(f + 1), 0);
        }
        for (int j = 0; j < 4; ++j) {
            const uint16_t f = (uint16_t)(UF::PLAYER_FIELD_INV_SLOT_HEAD + (19 + j) * 2);
            if (!bagUsed[j]) { self.set(f, 0); self.set((uint16_t)(f + 1), 0); continue; }
            const uint64_t g = bagGuidFor(j);
            self.set(f, (uint32_t)g);
            self.set((uint16_t)(f + 1), (uint32_t)(g >> 32));
            addCreateContainer(u, g, bagF[j]);
        }
    }
    // the bank: slots 39..62 and the six bank bags (63..68, containers holding the rest)
    {
        FieldSet bf[kBankBags];
        int bs[kBankBags];
        bool bu[kBankBags];
        for (int j = 0; j < kBankBags; ++j) {
            bs[j] = world_.bankBagSlotsOf(j);
            bu[j] = pr.bankBag[j] && bs[j] > 0;
            if (!bu[j]) continue;
            const uint64_t g = bankBagGuidFor(j);
            bf[j].set(UF::OBJECT_GUID, (uint32_t)g);
            bf[j].set((uint16_t)(UF::OBJECT_GUID + 1), (uint32_t)(g >> 32));
            bf[j].set(UF::OBJECT_TYPE, 0x7);
            bf[j].set(UF::OBJECT_ENTRY, pr.bankBag[j]);
            bf[j].set(UF::OBJECT_SCALE_X, 0x3F800000u);
            bf[j].set(UF::ITEM_FIELD_STACK_COUNT, 1);
            bf[j].set(UF::ITEM_FIELD_FLAGS, world_.itemBound(pr.bankBag[j], world_.slottedBagFlags(pr.bankBag[j])) ? 0x1u : 0u);   // (bound once in its slot)
            bf[j].set(UF::CONTAINER_FIELD_NUM_SLOTS, (uint32_t)bs[j]);
            for (int k = 0; k < bs[j]; ++k) {
                bf[j].set((uint16_t)(UF::CONTAINER_FIELD_SLOT_1 + 2 * k), 0);
                bf[j].set((uint16_t)(UF::CONTAINER_FIELD_SLOT_1 + 2 * k + 1), 0);
            }
        }
        bool filled[kBankMain] = {};
        for (int i = 0; i < pr.bankCount && i < kMaxBank; ++i) {
            const BagItem& bi = pr.bank[(size_t)i];
            if (!bi.entry) continue;
            const int v = bi.slot;
            const int bj = v < kBankMain ? -1 : (v - kBankMain) / kBagStride;
            const int sl = v < kBankMain ? 0 : (v - kBankMain) % kBagStride;
            if (v >= kBankMain && (bj >= kBankBags || !bu[bj] || sl >= bs[bj])) continue;
            const uint64_t g = bankGuidFor(i);
            if (bj < 0) {
                filled[v] = true;
                const uint16_t f = (uint16_t)(UF::PLAYER_FIELD_INV_SLOT_HEAD + (39 + v) * 2);
                self.set(f, (uint32_t)g);
                self.set((uint16_t)(f + 1), (uint32_t)(g >> 32));
            } else {
                bf[bj].set((uint16_t)(UF::CONTAINER_FIELD_SLOT_1 + 2 * sl), (uint32_t)g);
                bf[bj].set((uint16_t)(UF::CONTAINER_FIELD_SLOT_1 + 2 * sl + 1), (uint32_t)(g >> 32));
            }
            FieldSet it;
            it.set(UF::OBJECT_GUID, (uint32_t)g);
            it.set((uint16_t)(UF::OBJECT_GUID + 1), (uint32_t)(g >> 32));
            it.set(UF::OBJECT_TYPE, 0x3);
            it.set(UF::OBJECT_ENTRY, bi.entry);
            it.set(UF::OBJECT_SCALE_X, 0x3F800000u);
            if (bj >= 0) {
                it.set(UF::ITEM_FIELD_CONTAINED, (uint32_t)bankBagGuidFor(bj));
                it.set((uint16_t)(UF::ITEM_FIELD_CONTAINED + 1), (uint32_t)(bankBagGuidFor(bj) >> 32));
            }
            it.set(UF::ITEM_FIELD_STACK_COUNT, bi.count ? bi.count : 1);
            it.set((uint16_t)(UF::ITEM_FIELD_SPELL_CHARGES + world_.itemChargeSlot(bi.entry)), (uint32_t)world_.itemChargesLeft(bi.entry, bi.spellCharges));
            it.set(UF::ITEM_FIELD_FLAGS, ((bi.flags & kBagUnlocked) ? 0x4u : 0u) | (world_.itemBound(bi.entry, bi.flags) ? 0x1u : 0u));
            setEnchantFields(it, bi.ench, data_);
            if (const uint32_t md = world_.maxDurability(bi.entry)) {
                it.set(UF::ITEM_FIELD_DURABILITY, md > bi.durLost ? md - bi.durLost : 0);
                it.set(UF::ITEM_FIELD_MAXDURABILITY, md);
            }
            addCreateItem(u, g, it);
        }
        for (int v = 0; v < kBankMain; ++v) {
            if (filled[v]) continue;
            const uint16_t f = (uint16_t)(UF::PLAYER_FIELD_INV_SLOT_HEAD + (39 + v) * 2);
            self.set(f, 0);
            self.set((uint16_t)(f + 1), 0);
        }
        for (int j = 0; j < kBankBags; ++j) {
            const uint16_t f = (uint16_t)(UF::PLAYER_FIELD_INV_SLOT_HEAD + (63 + j) * 2);
            if (!bu[j]) { self.set(f, 0); self.set((uint16_t)(f + 1), 0); continue; }
            const uint64_t g = bankBagGuidFor(j);
            self.set(f, (uint32_t)g);
            self.set((uint16_t)(f + 1), (uint32_t)(g >> 32));
            addCreateContainer(u, g, bf[j]);
        }
    }
    // the buyback slots: PLAYER_FIELD_VENDORBUYBACK_SLOT_1 (inventory slots 69..80), BUYBACK_PRICE_1, BUYBACK_TIMESTAMP_1
    for (int i = 0; i < (int)buyback_.size(); ++i) {
        const BuybackSlot& b = buyback_[(size_t)i];
        const uint16_t f = (uint16_t)(UF::PLAYER_FIELD_INV_SLOT_HEAD + (69 + i) * 2);
        const uint64_t g = b.item.entry ? buybackGuidFor(i) : 0;
        self.set(f, (uint32_t)g);
        self.set((uint16_t)(f + 1), (uint32_t)(g >> 32));
        self.set((uint16_t)(kBuybackPrice1 + i), b.item.entry ? b.price : 0);
        self.set((uint16_t)(kBuybackPrice1 + 12 + i), b.item.entry ? b.stamp : 0);
        if (!b.item.entry) continue;
        FieldSet it;
        it.set(UF::OBJECT_GUID, (uint32_t)g);
        it.set((uint16_t)(UF::OBJECT_GUID + 1), (uint32_t)(g >> 32));
        it.set(UF::OBJECT_TYPE, 0x3);
        it.set(UF::OBJECT_ENTRY, b.item.entry);
        it.set(UF::OBJECT_SCALE_X, 0x3F800000u);
        it.set(UF::ITEM_FIELD_STACK_COUNT, b.item.count ? b.item.count : 1);
        setEnchantFields(it, b.item.ench, data_);
        if (const uint32_t md = world_.maxDurability(b.item.entry)) {
            it.set(UF::ITEM_FIELD_DURABILITY, md > b.item.durLost ? md - b.item.durLost : 0);
            it.set(UF::ITEM_FIELD_MAXDURABILITY, md);
        }
        addCreateItem(u, g, it);
    }
    addValues(u, p->guid, self);
    sendUpdateObject(u.finish());
    // SMSG_ITEM_ENCHANT_TIME_UPDATE for every temporary enchant (apply / login / equip resends):
    // the client's countdown and tooltip then carry the server's remaining time, not a stale snapshot
    auto enchantTime = [&](uint64_t g, const ItemEnchants& en) {
        if (!en.temp || !en.tempMs) return;
        Writer w; w.u64(g); w.u32(1); w.u32(en.tempMs / 1000); w.u64(p->guid);
        send(0x1EB, w.b);
    };
    for (int slot = 0; slot < 19; ++slot) if (pr.equipment[(size_t)slot]) enchantTime(itemGuidFor(true, slot), pr.equipEnch[(size_t)slot]);
    for (int i = 0; i < pr.bagCount && i < kMaxBag; ++i) if (pr.bag[i].entry) enchantTime(itemGuidFor(false, i), pr.bag[i].ench);
}

// Player::AddItemToBuyBackSlot: the next slot, or once it is taken the first free one, else the oldest; 30 hours on the clock
void OfflineSession::addBuyback(const BagItem& item, uint32_t price, uint32_t nowMs) {
    int slot = buybackCurrent_;
    if (buyback_[(size_t)slot].item.entry) {
        uint32_t oldest = buyback_[0].stamp;
        int oldestSlot = 0;
        for (int i = 1; i < (int)buyback_.size(); ++i) {
            if (!buyback_[(size_t)i].item.entry) { oldestSlot = i; break; }
            if (oldest > buyback_[(size_t)i].stamp) { oldest = buyback_[(size_t)i].stamp; oldestSlot = i; }
        }
        slot = oldestSlot;
    }
    if (buyback_[(size_t)slot].item.entry) {   // RemoveItemFromBuyBackSlot(del): the old one is gone
        Writer w;
        w.u64(buybackGuidFor(slot));
        send(0x0AA, w.b);   // SMSG_DESTROY_OBJECT
    }
    buyback_[(size_t)slot] = {item, price, nowMs / 1000u + 30u * 3600u};
    if (buybackCurrent_ < (int)buyback_.size() - 1) ++buybackCurrent_;
}

// ---------------------------------------------------------------- WoWVita: vendors
uint32_t OfflineSession::vendorClock() const { return (uint32_t)((int64_t)std::time(nullptr) + vendorClockSkewForTest); }

// Creature::GetVendorItemCurrentCount: what is left of a limited item, restocked by its buy count every incrtime
uint32_t OfflineSession::vendorCurrentCount(uint64_t npc, const VendorGoods& g) {
    if (!g.maxCount) return 0xFFFFFFFFu;
    auto vit = vendorStock_.find(npc);
    if (vit == vendorStock_.end()) return g.maxCount;
    auto sit = vit->second.find(g.item);
    if (sit == vit->second.end()) return g.maxCount;
    VendorStock& c = sit->second;
    const uint32_t now = vendorClock();
    if (c.delay && c.lastIncr + c.delay <= now) {
        const uint32_t diff = (now - c.lastIncr) / c.delay;
        if (c.count + diff * g.buyCount >= g.maxCount) { vit->second.erase(sit); return g.maxCount; }
        c.count += diff * g.buyCount;
        c.lastIncr = now;
    }
    return c.count;
}

// Creature::UpdateVendorItemCurrentCount: take what was bought (VENDOR_ITEM_FLAG_RANDOM_RESTOCK: 80..120 % of the delay)
uint32_t OfflineSession::vendorUseStock(uint64_t npc, const VendorGoods& g, uint32_t used) {
    if (!g.maxCount) return 0;
    uint32_t delay = g.incrTime;
    if (g.flags & 0x1) delay = (uint32_t)((float)delay * (float)(80 + std::rand() % 41) / 100.0f);
    auto& m = vendorStock_[npc];
    const uint32_t now = vendorClock();
    auto sit = m.find(g.item);
    if (sit == m.end()) {
        VendorStock c;
        c.count = g.maxCount > used ? g.maxCount - used : 0;
        c.lastIncr = now; c.delay = delay;
        m[g.item] = c;
        return c.count;
    }
    VendorStock& c = sit->second;
    if (c.delay && c.lastIncr + c.delay <= now) {
        const uint32_t diff = (now - c.lastIncr) / c.delay;
        c.count = c.count + diff * g.buyCount < g.maxCount ? c.count + diff * g.buyCount : g.maxCount;
    }
    c.count = c.count > used ? c.count - used : 0;
    c.lastIncr = now; c.delay = delay;
    return c.count;
}

// Player::IsVendorItemVisible: bind-on-pickup items for other classes and items for other races are not shown, nor items
// whose reputation rank (no faction: the vendor's) or vendor condition the player does not meet
bool OfflineSession::vendorItemVisible(const Entity& npc, const VendorGoods& g) const {
    const CharacterProfile& pr = world_.playerProfile();
    if (const ItemStats* is = data_->itemStat(g.item)) {
        const uint32_t cm = is->allowableClass, rm = is->allowableRace;
        if (pr.cls && is->bonding == 1 && cm && !(cm & (1u << (pr.cls - 1)))) return false;
        if (pr.race && rm && !(rm & (1u << (pr.race - 1)))) return false;
    }
    if (auto ir = data_->itemRep.find(g.item); ir != data_->itemRep.end() && !ir->second.faction && ir->second.rank) {
        const FactionTpl* t = data_->factionTpl(npc.faction);
        if (t && t->faction && world_.repRank(t->faction) < ir->second.rank) return false;
    }
    return !g.condition || world_.conditionMet(g.condition, world_.player(), &npc);
}

void OfflineSession::sendListInventory(uint64_t npc, uint32_t menuType) {
    const Entity* e = world_.entity(npc);
    if (!e || !data_) return;
    Writer w;
    w.u64(npc);
    auto it = data_->vendors.find(e->entry);
    if (it == data_->vendors.end()) { w.u8(0); w.u8(0); send(SMSG_LIST_INVENTORY, w.b); return; }
    const auto& goods = it->second;
    // OnGossipSelect's vendor menu type: the option's action_menu picks the npc_vendor list (1),
    // the npc_vendor_template list (2) or both (3, the default) - "seasonal fare" beside "goods".
    // A pack without VNDK does not say which list a good is on, so everything shows, as before.
    const auto kinds = data_->vendorKind.find(e->entry);
    // upstream lists the npc_vendor goods first, then the template ones (the pack merges by slot)
    std::vector<size_t> order(goods.size());
    for (size_t i = 0; i < goods.size(); ++i) order[i] = i;
    if (kinds != data_->vendorKind.end())
        std::stable_partition(order.begin(), order.end(), [&](size_t i) {
            const auto k = kinds->second.find(goods[i].item);
            return k == kinds->second.end() || (k->second & 1);
        });
    Writer rows;
    uint8_t n = 0;
    for (size_t oi = 0; oi < order.size() && n < 255; ++oi) {
        const size_t i = order[oi];
        const ItemTemplate* t = data_->item(goods[i].item);
        if (!t || !vendorItemVisible(*e, goods[i])) continue;
        if (menuType != 3 && kinds != data_->vendorKind.end()) {
            const auto k = kinds->second.find(goods[i].item);
            if (k != kinds->second.end() && !(k->second & menuType)) continue;
        }
        ++n;
        rows.u32(n);                             // slot (visible row, from 1)
        rows.u32(goods[i].item);
        rows.u32(t->displayId);
        rows.u32(vendorCurrentCount(npc, goods[i]));   // left in stock (0xFFFFFFFF: unlimited)
        rows.u32((uint32_t)((float)t->buyPrice * world_.repPriceMod(*e) + 0.5f));   // (step 7: honored -10 %)
        rows.u32(world_.maxDurability(goods[i].item));   // max durability
        rows.u32(goods[i].buyCount);
    }
    w.u8(n);
    if (!n) w.u8(0);                             // "Vendor has no inventory"
    w.b.insert(w.b.end(), rows.b.begin(), rows.b.end());
    send(SMSG_LIST_INVENTORY, w.b);
}

void OfflineSession::handleVendor(uint16_t op, const Bytes& data, uint32_t nowMs) {
    Entity* p = world_.player();
    if (!p || !data_) return;
    if (op != CMSG_NPC_TEXT_QUERY && world_.useSpellEngine()) world_.removeAurasByInterrupt(*p, 0x400u);   // NPC interaction: INTERACTING_CANCELS
    if (op == CMSG_NPC_TEXT_QUERY) {   // WoWVita: the innkeeper's greeting (the only NPC text single player has)
        Reader q(data);
        const uint32_t id = q.u32();
        if (q.bad) return;
        std::string quest;
        if (id == kInnText + 20) quest = "Greetings, $N.";   // a quest giver's (the packs have no NPC texts)
        if (auto nt = data_->npcTexts.find(id); nt != data_->npcTexts.end() && id < kInnText) {   // batch B: npc_text
            // the Scourge Invasion's world-state counts ($2219W battles won, $2279W-$2284W remaining):
            // upstream sends SMSG_UPDATE_WORLD_STATE and the client substitutes; this client has no
            // world-state layer, so the counts are substituted here (World::scourgeWorldState)
            auto worldStates = [&](std::string s) {
                for (uint32_t ws : {2219u, 2279u, 2280u, 2281u, 2282u, 2283u, 2284u}) {
                    const std::string token = "$" + std::to_string(ws) + "W";
                    for (size_t at = s.find(token); at != std::string::npos; at = s.find(token, at))
                        s.replace(at, token.size(), std::to_string(world_.scourgeWorldState(ws)));
                }
                return s;
            };
            Writer w;
            w.u32(id);
            for (int i = 0; i < 8; ++i) {
                const auto bt = data_->texts.find(nt->second.broadcast[i]);
                const uint32_t bid = nt->second.broadcast[i];
                const std::string m = bt != data_->texts.end()
                                          ? worldStates(loc(LocSurface::BroadcastText, bid, LocField::Male, bt->second.male))
                                          : std::string();
                // the female line: its translation, else the English female line, else the male line
                const std::string f = bt != data_->texts.end()
                                          ? worldStates(loc(LocSurface::BroadcastText, bid, LocField::Female,
                                                bt->second.female.empty() ? m : bt->second.female))
                                          : std::string();
                w.f32(nt->second.broadcast[i] ? std::max(nt->second.prob[i], i == 0 ? 1.0f : 0.0f) : 0.0f);
                w.cstr(m.empty() && i == 0 ? "Greetings, $N." : m); w.cstr(f.empty() && i == 0 ? "Greetings, $N." : f);
                w.u32(bt != data_->texts.end() ? bt->second.language : 0);
                w.u32(0); w.u32(bt != data_->texts.end() ? bt->second.emote : 0);
                for (int k = 0; k < 4; ++k) w.u32(0);
            }
            send(SMSG_NPC_TEXT_UPDATE, w.b);
            return;
        }
        Writer w;
        w.u32(id);
        for (int i = 0; i < 8; ++i) {
            w.f32(i == 0 ? 1.0f : 0.0f);
            const char* t = i ? "" : !quest.empty() ? quest.c_str() : id == kInnText + 1 ? "Who would you like to take with you?"
                                   : id == kInnText + 2 ? "Fine. Which of them goes?"
                                   : "Looking for company on the road, $N? There are always adventurers here looking for work. "
                                     "Hire up to four; they follow you, fight at your side and answer to .z commands.";
            w.cstr(t); w.cstr(t);
            w.u32(0);
            for (int k = 0; k < 6; ++k) w.u32(0);
        }
        send(SMSG_NPC_TEXT_UPDATE, w.b);
        return;
    }
    Reader r(data);
    const uint64_t npc = r.u64();
    if (r.bad) return;
    const Entity* v = world_.entity(npc);
    const bool innkeeper = v && v->alive() && isInnkeeper(*v);
    const bool vendorFlag = v && v->alive() && (v->npcFlags & 0x4u);
    const bool isVendor = vendorFlag && data_->vendors.count(v->entry);
    const bool near = v && std::hypot(v->x - p->x, v->y - p->y) < 15.0f;
    if (trace) {
        char b[256];
        const CreatureTemplate* t = v ? data_->creature(v->entry) : nullptr;
        snprintf(b, sizeof b, "npc op 0x%03X guid %llx: %s entry %u flags 0x%X goods %d dist %.1f (me %.1f %.1f %.1f, it %.1f %.1f %.1f)",
                 (unsigned)op, (unsigned long long)npc, t ? t->name.c_str() : (v ? "?" : "NOT IN THE WORLD"), v ? v->entry : 0,
                 v ? v->npcFlags : 0, v && data_->vendors.count(v->entry) ? (int)data_->vendors.at(v->entry).size() : -1,
                 v ? std::hypot(v->x - p->x, v->y - p->y) : -1.0f, p->x, p->y, p->z, v ? v->x : 0.0f, v ? v->y : 0.0f, v ? v->z : 0.0f);
        trace(b);
    }
    if (v && near && v->objType == 3 && (op == CMSG_GOSSIP_HELLO || op == CMSG_QUESTGIVER_HELLO || op == CMSG_LIST_INVENTORY || op == CMSG_GOSSIP_SELECT_OPTION))
        if (Entity* pv = world_.entity(npc)) world_.pauseOutOfCombatMovement(*pv, nowMs);   // 13a
    switch (op) {
        case CMSG_GOSSIP_SELECT_OPTION: {   // WoWVita: the innkeeper's menu (see sendInnkeeperMenu), a quest giver's
            const uint32_t opt = r.u32();
            if (r.bad) return;
            const std::string code = r.left() ? r.cstr() : std::string();   // a coded option's entry (GossipSelectOption)
            if (r.bad) return;
            if (opt >= 32000 && opt < 32016 && npc == windStoneGuid_) {   // Kalimdor audit: a wind stone's summon
                Writer w; send(SMSG_GOSSIP_COMPLETE, w.b);
                Entity* st = world_.gameObject(npc);
                if (!st || std::hypot(st->x - p->x, st->y - p->y) > 10.0f) return;
                const std::vector<World::StoneChoice> opts = world_.windStoneOptions(*st);
                if (opt - 32000 >= opts.size()) return;
                const uint8_t why = world_.windStoneSelect(*st, opts[opt - 32000].spell, nowMs);
                sendInventory();
                if (why) { Writer f; f.u32(opts[opt - 32000].spell); f.u8(2); f.u8(why); send(0x130, f.b); }   // SMSG_CAST_RESULT: failed
                windStoneGuid_ = 0;
                return;
            }
            if (opt == 31000 && v && near && world_.instanceGossipText(*v)) {   // batch H: Majordomo summons Ragnaros, Vaelastrasz ...
                Entity* mv = world_.entity(npc);
                const bool reopen = mv && world_.gossipSelectReopens(*mv);   // Krug Skullsplit: "Continue." shows the next page
                if (mv) world_.instanceGossipSelect(*mv, nowMs);
                if (reopen && mv && world_.instanceGossipText(*mv)) {
                    Writer w;
                    w.u64(npc);
                    w.u32(kGreetingText);
                    w.u32(1);
                    w.u32(31000u); w.u8(0); w.u8(0); w.cstr(world_.instanceGossipText(*mv));
                    w.u32(0);   // (no quests on the second page, as upstream)
                    send(SMSG_GOSSIP_MESSAGE, w.b);
                } else {
                    Writer w; send(SMSG_GOSSIP_COMPLETE, w.b);
                }
                return;
            }
            if (opt == 31001 && v && near && world_.instanceGossipText2(*v)) {   // remainders 52: Knot's teach option
                Writer w; send(SMSG_GOSSIP_COMPLETE, w.b);
                if (Entity* mv = world_.entity(npc)) world_.instanceGossipSelect2(*mv, nowMs);
                return;
            }
            if (opt >= 33000 && opt < 33200 && v && near && v->entry == 16365) {   // Omarion's tree
                omarionSelect(npc, opt, nowMs);
                return;
            }
            if (opt >= 34001 && opt <= 34011 && v && near && (v->entry == 16285 || v->entry == 16359)) {
                argentSelect(npc, opt, nowMs);   // npc_argent_emissary's tree
                return;
            }
            if (opt >= 30000 && opt < 30000 + data_->cppQuestHooks.size() && v && near) {   // batch G: the C++ script's option
                const WorldData::QuestHook& hk = data_->cppQuestHooks[opt - 30000];
                Writer w; send(SMSG_GOSSIP_COMPLETE, w.b);
                if (hk.kind == 2 && hk.id == v->entry) { world_.cppQuestHook(2, v->entry); sendQuestLog(); }
                return;
            }
            if (opt >= 10000 && opt < 30000 && !v && npc == dbGossipNpc_) {   // 13b: an object's gossip option
                Entity* g = world_.gameObject(npc);
                if (g && std::hypot(g->x - p->x, g->y - p->y) < 15.0f) goGossipSelect(npc, *g, opt - 10000, nowMs, code);
                return;
            }
            if (opt >= 10000 && opt < 30000 && v && near && npc == dbGossipNpc_) {   // batch B: a database gossip option
                if (Entity* mv = world_.entity(npc)) dbGossipSelect(npc, *mv, opt - 10000, nowMs, code);
                return;
            }
            if (!innkeeper) {
                if (opt == 1 && vendorFlag && near) { Writer w; send(SMSG_GOSSIP_COMPLETE, w.b); sendListInventory(npc); }
                if (opt == 4 && v && near && v->alive() && isFlightMaster(*v) && world_.useSpellEngine()) {   // "Show me where I can fly"
                    Writer w; send(SMSG_GOSSIP_COMPLETE, w.b);
                    learnTaxiAt(*v, nowMs);
                    sendTaxiMenu(npc, *v, nowMs);
                }
                if (opt == 5 && v && near && trainerFor(*v)) { Writer w; send(SMSG_GOSSIP_COMPLETE, w.b); sendTrainerList(npc, *v); }
                if (opt == 6 && v && near && trainerFor(*v)) sendTalentResetMenu(npc);   // WoWVita step 3: unlearn talents
                if (opt == 7 && v && near && trainerFor(*v)) {
                    Writer w;
                    send(SMSG_GOSSIP_COMPLETE, w.b);
                    Entity* pl = world_.player();
                    const uint32_t cost = world_.resetTalentsCost();
                    if (!pl || !world_.talentPointsSpent()) errorLine("You have no talents to unlearn.", nowMs);
                    else if (pl->money < cost) errorLine("You don't have enough money.", nowMs);
                    else if (world_.resetTalents(false)) {
                        pl->money -= cost;
                        sendSelfFields();
                        sendChat(0x0A, 0, "Your talents have been reset.");
                        saveSoon_ = true;
                    }
                }
                if (opt == 8) { Writer w; send(SMSG_GOSSIP_COMPLETE, w.b); }
                if (opt == 11 && v && near && v->alive() && (v->npcFlags & 0x100u)) { Writer w; send(SMSG_GOSSIP_COMPLETE, w.b); showBank(npc); }   // a banker's
                if (opt == 9 && v && near && ghost_ && (v->npcFlags & 0x20u)) {   // WoWVita step 7: spell 17251 -> confirm
                    Writer c;
                    send(SMSG_GOSSIP_COMPLETE, c.b);
                    Writer w;
                    w.u64(npc);
                    send(0x222, w.b);   // SMSG_SPIRIT_HEALER_CONFIRM
                }
                return;
            }
            if (!near) { errorLine("You are too far away.", nowMs); return; }
            auto close = [&] { Writer w; send(SMSG_GOSSIP_COMPLETE, w.b); };
            if (opt == 1) { close(); sendListInventory(npc); return; }
            if (opt == 5) {   // WoWVita step 5: Player::SetBindPoint -> SMSG_BINDER_CONFIRM (the client asks, then CMSG_BINDER_ACTIVATE)
                close();
                Writer w;
                w.u64(npc);
                send(SMSG_BINDER_CONFIRM, w.b);
                return;
            }
            if (opt == 0 || opt == 2 || opt == 3) { sendInnkeeperMenu(npc, opt); return; }
            if (opt == 4) { close(); companionCommand("who", nowMs); return; }
            if (opt >= 100 && opt < 200) { sendInnkeeperMenu(npc, opt); return; }   // a class: its roles
            if (opt >= 1000 && opt < 1200) {
                close();
                hireCompanion((uint8_t)((opt - 1000) / 10), (int)((opt - 1000) % 10), 0, -1, nowMs, -1, npc);
                return;
            }
            if (opt >= 2000 && opt < 2000 + (uint32_t)kMaxParty) { close(); dismissCompanion((int)(opt - 2000), nowMs); return; }
            return;
        }
        case CMSG_GOSSIP_HELLO:
        case CMSG_QUESTGIVER_HELLO:
        case CMSG_LIST_INVENTORY:
            if (!v) return;
            if (innkeeper && op != CMSG_LIST_INVENTORY) {   // WoWVita: hire companions here, as on Microbot WoW
                if (!near) { errorLine("You are too far away.", nowMs); return; }
                sendInnkeeperMenu(npc, 0);
                return;
            }
            if (v->alive() && isTransmogTemplate(data_->creature(v->entry))) {   // only tabard specialists
                if (!near) { errorLine("You are too far away.", nowMs); return; }
                unlockAppearances();
                sendTransmogState(0);
                Writer w; w.u64(npc); send(0x7FF2, w.b);   // open the wardrobe
                return;
            }
            if (op != CMSG_LIST_INVENTORY && v->alive() && near && v->entry == 10936)   // (EK audit: Joseph Redpath - GossipHello's credit)
                if (Entity* jv = world_.entity(npc)) world_.josephHello(*jv, nowMs);
            if (op != CMSG_LIST_INVENTORY && v->alive() && near && v->entry == 8612)   // Feralas Screecher Spirit: credit on hello (parity scripts)
                if (Entity* sv = world_.entity(npc)) world_.mobsTalked(*sv, nowMs);
            if (op != CMSG_LIST_INVENTORY && v->alive() && near && v->entry == 14337)   // Field Repair Bot 74A: teaches a 300-engineer on hello
                if (Entity* bv = world_.entity(npc)) world_.repairBotHello(*bv, nowMs);
            if (op != CMSG_LIST_INVENTORY && v->alive() && near) world_.gossipHello(*v);
            if (op != CMSG_LIST_INVENTORY && v->alive() && near && world_.instanceGossipText(*v)) {   // batch H: a raid encounter's start
                Writer w;
                w.u64(npc);
                w.u32(kGreetingText);
                const char* second = world_.instanceGossipText2(*v);
                w.u32(second ? 2 : 1);
                w.u32(31000u); w.u8(0); w.u8(0); w.cstr(world_.instanceGossipText(*v));
                if (second) { w.u32(31001u); w.u8(0); w.u8(0); w.cstr(second); }
                writeGossipQuests(w, *v, false);   // (remainders 52: PrepareQuestMenu rides along - Knot Thimblejack is a quest giver too)
                send(SMSG_GOSSIP_MESSAGE, w.b);
                return;
            }
            if (op != CMSG_LIST_INVENTORY && v->alive() && near) {   // batch G: a C++ script's gossip option that completes a quest
                for (size_t k = 0; k < data_->cppQuestHooks.size(); ++k) {
                    const WorldData::QuestHook& hk = data_->cppQuestHooks[k];
                    if (hk.kind != 2 || hk.id != v->entry || !world_.questInLog(hk.quest) || world_.questComplete(hk.quest)) continue;
                    Writer w;
                    w.u64(npc);
                    w.u32(kGreetingText);
                    w.u32(1);
                    w.u32(30000u + (uint32_t)k); w.u8(0); w.u8(0); w.cstr(hk.text.empty() ? std::string("Tell me more.") : hk.text);
                    writeGossipQuests(w, *v, false);
                    send(SMSG_GOSSIP_MESSAGE, w.b);
                    return;
                }
            }
            if (op != CMSG_LIST_INVENTORY && v->alive() && near && v->entry == 16365) {   // Master Craftsman Omarion (Naxxramas)
                omarionHello(npc);
                return;
            }
            if (op != CMSG_LIST_INVENTORY && v->alive() && near && (v->entry == 16285 || v->entry == 16359)) {
                argentHello(npc);   // npc_argent_emissary (the Scourge Invasion, stage 4)
                return;
            }
            if (op != CMSG_LIST_INVENTORY && v->alive() && near) {   // batch B: a gossip menu with scripted options
                if (Entity* mv = world_.entity(npc); mv && dbGossipHello(npc, *mv, nowMs)) return;
            }
            if (op != CMSG_LIST_INVENTORY && v->alive() && (v->npcFlags & 0x2u)) {   // WoWVita: a quest giver
                if (!near) { errorLine("You are too far away.", nowMs); return; }
                if (questHello(npc, *v, vendorFlag, nowMs)) return;
            }
            if (op != CMSG_LIST_INVENTORY && v->alive() && (v->npcFlags & 0x100u)) {   // batch F: a banker
                if (!near) { errorLine("You are too far away.", nowMs); return; }
                showBank(npc);   // (one banker option and no quests: the 1.12 GossipFrame selects it at once)
                return;
            }
            if (op != CMSG_LIST_INVENTORY && v->alive() && (v->npcFlags & 0x1000u)) {   // batch F: an auctioneer
                if (!near) { errorLine("You are too far away.", nowMs); return; }
                Writer w; w.u64(npc); w.u32(auctionHouseOf(*v)); send(0x255, w.b);   // MSG_AUCTION_HELLO
                return;
            }
            if (op != CMSG_LIST_INVENTORY && v->alive() && (v->npcFlags & 0x2000u) && world_.playerProfile().cls == 3) {   // batch E: a stable master
                if (!near) { errorLine("You are too far away.", nowMs); return; }
                sendStableList(npc);
                return;
            }
            if (op != CMSG_LIST_INVENTORY && ghost_ && (v->npcFlags & 0x20u)) {   // WoWVita step 7: a spirit healer
                if (!near) { errorLine("You are too far away.", nowMs); return; }
                Writer w;
                w.u64(npc);
                w.u32(kGreetingText);
                w.u32(1);
                w.u32(9); w.u8(4); w.u8(0); w.cstr("Return me to life.");
                w.u32(0);
                send(SMSG_GOSSIP_MESSAGE, w.b);
                return;
            }
            if (op != CMSG_LIST_INVENTORY && v->alive() && isFlightMaster(*v) && world_.useSpellEngine()) {   // WoWVita step 5
                if (!near) { errorLine("You are too far away.", nowMs); return; }
                learnTaxiAt(*v, nowMs);
                sendTaxiMenu(npc, *v, nowMs);
                return;
            }
            if (op != CMSG_LIST_INVENTORY && v->alive() && trainerEligible(*v)) {   // WoWVita step 2: a trainer of yours
                if (!near) { errorLine("You are too far away.", nowMs); return; }
                if (vendorFlag) {   // a trainer that also sells (profession trainers' supplies): both in one menu
                    Writer w;
                    w.u64(npc);
                    w.u32(kGreetingText);
                    w.u32(2);
                    w.u32(1); w.u8(1); w.u8(0); w.cstr("Let me browse your goods.");
                    w.u32(5); w.u8(3); w.u8(0); w.cstr("Train me.");
                    w.u32(0);
                    send(SMSG_GOSSIP_MESSAGE, w.b);
                    return;
                }
                // a class trainer of the player's class: training, and unlearning talents (from level 10)
                const TrainerInfo* ti = trainerFor(*v);
                Entity* pl = world_.player();
                if (ti && ti->type == 0 && ti->cls == world_.playerProfile().cls && pl && pl->level >= 10) {
                    Writer w;
                    w.u64(npc);
                    w.u32(kGreetingText);
                    w.u32(2);
                    w.u32(5); w.u8(3); w.u8(0); w.cstr("I seek training.");
                    w.u32(6); w.u8(3); w.u8(0); w.cstr("I wish to unlearn my talents.");
                    w.u32(0);
                    send(SMSG_GOSSIP_MESSAGE, w.b);
                    return;
                }
                sendTrainerList(npc, *v);
                return;
            }
            if (!vendorFlag && op != CMSG_LIST_INVENTORY && v->alive() && (v->npcFlags & 0x200u)) {   // Q6: a petitioner with no menu of its own
                if (!near) { errorLine("You are too far away.", nowMs); return; }
                Writer w;
                w.u64(npc); w.u8(1);
                w.u32(1); w.u32(5863); w.u32(16161); w.u32(1000); w.u32(1);
                send(0x1BC, w.b);   // SMSG_PETITION_SHOWLIST
                return;
            }
            if (!vendorFlag && op != CMSG_LIST_INVENTORY && v->alive() && (v->npcFlags & 0x400u)) {   // Q6: a tabard designer
                if (!near) { errorLine("You are too far away.", nowMs); return; }
                Writer w; w.u64(npc); send(0x1F2, w.b);   // MSG_TABARDVENDOR_ACTIVATE
                return;
            }
            if (!vendorFlag && op != CMSG_LIST_INVENTORY && v->alive() && (near || true)) {   // a plain gossip NPC (zeppelin masters, ...): its menu's text, or the greeting
                if (!near) { errorLine("You are too far away.", nowMs); return; }
                if (Entity* mv = world_.entity(npc)) {
                    if (const uint32_t menu = world_.gossipMenuOf(*mv); menu && data_ && dbGossipSend(npc, *mv, menu, true, nowMs)) return;
                }
                if (v->npcFlags & 0x1u) {
                    // a zeppelin master / harbor master: the routes whose path stops by here (the transports table's names)
                    std::vector<std::string> routes;
                    {
                        const CreatureTemplate* ct = data_ ? data_->creature(v->entry) : nullptr;
                        const bool dock = ct && (ct->subname.find("Zeppelin") != std::string::npos || ct->subname.find("Harbor") != std::string::npos ||
                                                 ct->subname.find("Dock") != std::string::npos);
                        if (dock) {
                            if (!shipsBuilt_) buildShips();
                            for (const Ship& sh : ships_) {
                                const std::vector<TaxiPathNode>* pn = data_->pathNodes.nodes(sh.pathId);
                                if (!pn) continue;
                                bool here = false;
                                for (const TaxiPathNode& n : *pn)
                                    if ((n.flags & 2) && n.map == mapId_ && std::hypot(n.x - v->x, n.y - v->y) < 250.0f) here = true;
                                if (!here) continue;
                                for (const TransportInfo& t : data_->transports)
                                    if (t.entry == sh.entry && routes.size() < 8) routes.push_back(t.name);
                            }
                        }
                    }
                    Writer w;
                    w.u64(npc);
                    w.u32(kGreetingText);
                    w.u32((uint32_t)routes.size());
                    for (size_t i = 0; i < routes.size(); ++i) { w.u32(33000u + (uint32_t)i); w.u8(0); w.u8(0); w.cstr("Route: " + routes[i]); }
                    writeGossipQuests(w, *v, false);
                    send(SMSG_GOSSIP_MESSAGE, w.b);
                    return;
                }
            }
            if (!vendorFlag) {   // nothing else offline yet (bankers, auctioneers ...): say so instead of silence
                if (op != CMSG_LIST_INVENTORY && (v->npcFlags & ~0x2u)) errorLine("This NPC has nothing to say offline yet.", nowMs);
                else if (op != CMSG_LIST_INVENTORY && v->alive() && near) {   // a quest giver with no quest for you now (the grey mark): its greeting, not silence
                    Writer w;
                    w.u64(npc);
                    w.u32(kGreetingText);
                    w.u32(0);   // no options
                    w.u32(0);   // no quests
                    send(SMSG_GOSSIP_MESSAGE, w.b);
                }
                return;
            }
            if (!near) { errorLine("You are too far away.", nowMs); return; }
            sendListInventory(npc);   // (a vendor without goods in the pack gets an empty list: "nothing to sell")
            return;
        case CMSG_BUY_ITEM: {
            const uint32_t item = r.u32();
            const uint8_t bundles = r.u8();
            if (r.bad) return;
            if (!isVendor) { errorLine("This NPC does not sell items.", nowMs); return; }
            if (!near) { errorLine("You are too far away.", nowMs); return; }
            const auto& goods = data_->vendors.at(v->entry);
            uint32_t slot = 0;
            const VendorGoods* g = nullptr;
            for (size_t i = 0; i < goods.size() && slot < 255; ++i) {
                if (!data_->item(goods[i].item) || !vendorItemVisible(*v, goods[i])) continue;
                ++slot;
                if (goods[i].item == item) { g = &goods[i]; break; }
            }
            const ItemTemplate* t = data_->item(item);
            auto fail = [&](uint8_t why) {
                Writer w;
                w.u64(npc); w.u32(item); w.u8(why);
                send(SMSG_BUY_FAILED, w.b);
            };
            if (!g || !t) { fail(0); errorLine("This vendor does not sell that item.", nowMs); return; }   // BUY_ERR_CANT_FIND_ITEM
            const uint32_t n = std::max<uint32_t>(1, bundles);
            // BuyItemFromVendor: a limited item must have the whole purchase left (BUY_ERR_ITEM_ALREADY_SOLD)
            if (g->maxCount && vendorCurrentCount(npc, *g) < n * g->buyCount) { fail(1); errorLine("That item is currently sold out.", nowMs); return; }
            if (!world_.repAllowsItem(item)) { fail(12); errorLine("Your reputation is too low to purchase this item.", nowMs); return; }   // WoWVita step 7: BUY_ERR_REPUTATION_REQUIRE
            // BuyItemFromVendor: a rank item also needs its level, whatever the bundle
            if (!world_.honorAllowsItem(item)) { fail(11); errorLine("You don't have the required rank for that item.", nowMs); return; }   // BUY_ERR_RANK_REQUIRE
            const Entity* ve = world_.entity(npc);
            // Player::BuyItemFromVendor: the price of all the bundles, then the reputation discount, rounded once
            const uint32_t price = (uint32_t)((float)(t->buyPrice * n) * (ve ? world_.repPriceMod(*ve) : 1.0f) + 0.5f);
            int why = 0;
            if (!world_.buyItem(item, n * g->buyCount, price, nowMs, &why)) {
                if (why == 1) { fail(2); errorLine("You do not have enough money.", nowMs); }           // BUY_ERR_NOT_ENOUGHT_MONEY
                else { equipError(50); errorLine("Your inventory is full.", nowMs); }             // EQUIP_ERR_INVENTORY_FULL (batch K)
                return;
            }
            const uint32_t left = g->maxCount ? vendorUseStock(npc, *g, n * g->buyCount) : 0xFFFFFFFFu;
            Writer w;
            w.u64(npc); w.u32(slot); w.u32(left); w.u32(n * g->buyCount);
            send(SMSG_BUY_ITEM, w.b);
            if (g->maxCount) sendListInventory(npc);   // (HandleBuyItemOpcode: a limited item refreshes the window)
            sendSelfFields();   // the money
            saveSoon_ = true;
            return;
        }
        case CMSG_BUYBACK_ITEM: {   // vMaNGOS HandleBuybackItem
            const uint32_t slot = r.u32();
            if (r.bad) return;
            auto fail = [&](uint32_t item, uint8_t why) {
                Writer w;
                w.u64(npc); w.u32(item); w.u8(why);
                send(SMSG_BUY_FAILED, w.b);
            };
            if (!vendorFlag || !near) { Writer w; w.u64(npc); w.u64(0); w.u8(3); send(SMSG_SELL_ITEM, w.b); return; }   // SELL_ERR_CANT_FIND_VENDOR
            if (slot < 69 || slot >= 69 + buyback_.size() || !buyback_[slot - 69].item.entry) { fail(0, 0); return; }   // BUY_ERR_CANT_FIND_ITEM
            BuybackSlot& b = buyback_[slot - 69];
            if (p->money < b.price) { fail(b.item.entry, 2); errorLine("You do not have enough money.", nowMs); return; }   // BUY_ERR_NOT_ENOUGHT_MONEY
            if (!world_.addItemToPlayer(b.item, nowMs)) { equipError(50); errorLine("Your inventory is full.", nowMs); return; }   // CanStoreItem
            p->money -= b.price;
            world_.playerProfileMutable().money = p->money;
            {   // RemoveItemFromBuyBackSlot(false): the slot empties, the item object goes to the bags
                Writer w;
                w.u64(buybackGuidFor((int)slot - 69));
                send(0x0AA, w.b);
            }
            b = BuybackSlot();
            sendInventory();
            sendSelfFields();
            saveSoon_ = true;
            return;
        }
        case CMSG_SELL_ITEM: {
            const uint64_t itemGuid = r.u64();
            const uint8_t count = r.u8();
            if (r.bad) return;
            const uint32_t low = (uint32_t)itemGuid;
            const int index = (low & 0xFFFFF000u) == (0x40000000u | 0x2000u) ? (int)(low & 0xFFFu) : -1;
            const uint8_t before = world_.playerProfile().bagCount;
            const BagItem sold = index >= 0 && index < before ? world_.playerProfile().bag[(size_t)index] : BagItem();
            const uint32_t paid = (isVendor && near && index >= 0) ? world_.sellBagItem(index, count, nowMs) : 0;
            if (!paid) {
                Writer w;
                w.u64(npc); w.u64(itemGuid); w.u8(2);   // SELL_ERR_CANT_SELL_ITEM
                send(SMSG_SELL_ITEM, w.b);
                return;
            }
            {   // HandleSellItemOpcode: what was sold goes to a buyback slot at the price paid
                BagItem back = sold;
                const ItemTemplate* st = data_->item(sold.entry);
                back.count = (uint16_t)(st && st->sellPrice ? paid / st->sellPrice : (sold.count ? sold.count : 1));
                addBuyback(back, paid, nowMs);
            }
            // The slots after the sold one moved up: their objects go and come back with the new contents.
            for (int i = index; i < before; ++i) {
                Writer w;
                w.u64((uint64_t)itemGuidFor(false, i));
                send(0x0AA, w.b);   // SMSG_DESTROY_OBJECT
            }
            sendInventory();
            sendSelfFields();
            saveSoon_ = true;
            return;
        }
        default:
            return;
    }
}

void OfflineSession::sendLootWindow(Entity& corpse) {
    lootGuid_ = corpse.guid;
    ++stats.loots;
    Writer w;
    w.u64(corpse.guid);
    w.u8(corpse.objType == 3 && corpse.alive() ? 2 : 1);   // LOOT_PICKPOCKETING for the living (batch K), else LOOT_CORPSE
    w.u32(corpse.lootMoney);
    uint8_t n = 0;
    for (uint8_t i = 0; i < corpse.lootCount; ++i)
        if (!corpse.loot[i].taken) ++n;
    w.u8(n);
    for (uint8_t i = 0; i < corpse.lootCount; ++i) {
        if (corpse.loot[i].taken) continue;
        const ItemTemplate* it = data_ ? data_->item(corpse.loot[i].item) : nullptr;
        w.u8(i);
        w.u32(corpse.loot[i].item);
        w.u32(corpse.loot[i].count);
        w.u32(it ? it->displayId : 0);
        w.u32(0);   // random suffix factor (none in 1.12)
        w.u32(corpse.loot[i].prop);   // parity audit I4: the property rolled when the loot was made
        w.u8(0);
    }
    send(SMSG_LOOT_RESPONSE, w.b);
}

// ---------------------------------------------------------------- WoWVita: world objects
void OfflineSession::sendObjectsAround() {
    UpdateBuilder u;
    int n = 0;
    for (int i = 0; i < kMaxGameObjects; ++i) {
        const Entity* e = world_.gameObjectAt(i);
        if (!e || e->hidden) continue;
        const uint32_t dyn = world_.goDynFlags(*e);
        goDyn_[e->guid] = dyn | ((uint32_t)e->goState << 8) | (e->goFlags << 16);
        addGoCreate(u, *e, data_ && e->goSpawn >= 0 ? &data_->goSpawns[(size_t)e->goSpawn] : nullptr, dyn, elevatorProgress(data_, *e), transportPause(data_, *e));
        if (++n % 48 == 0) { sendUpdateObject(u.finish()); u = UpdateBuilder(); }
    }
    if (n % 48) sendUpdateObject(u.finish());
}

void OfflineSession::refreshObjectFlags() {
    UpdateBuilder u;
    int n = 0;
    for (int i = 0; i < kMaxGameObjects; ++i) {
        Entity* e = world_.gameObjectAt(i);
        if (!e) continue;
        if (World::fortuneChestQuest(e->entry) && e->hidden != world_.fortuneChestHidden(e->entry)) {   // issue #28: a fortune chest comes or goes
            e->hidden = !e->hidden;
            if (e->hidden) { Writer w; w.u64(e->guid); send(0x0AA, w.b); goDyn_.erase(e->guid); continue; }   // SMSG_DESTROY_OBJECT
            const uint32_t dyn = world_.goDynFlags(*e);
            goDyn_[e->guid] = dyn | ((uint32_t)e->goState << 8) | (e->goFlags << 16);
            addGoCreate(u, *e, data_ && e->goSpawn >= 0 ? &data_->goSpawns[(size_t)e->goSpawn] : nullptr, dyn, elevatorProgress(data_, *e), transportPause(data_, *e));
            ++n;
            continue;
        }
        if (e->hidden) continue;
        const uint32_t dyn = world_.goDynFlags(*e);
        const uint32_t packed = dyn | ((uint32_t)e->goState << 8) | (e->goFlags << 16);
        auto it = goDyn_.find(e->guid);
        if (it != goDyn_.end() && it->second == packed) continue;
        goDyn_[e->guid] = packed;
        FieldSet f;
        f.set(UF::GAMEOBJECT_DYN_FLAGS, dyn);
        f.set(UF::GAMEOBJECT_STATE, e->goState);
        f.set(UF::GAMEOBJECT_FLAGS, e->goFlags);
        addValues(u, e->guid, f);
        ++n;
    }
    if (n) sendUpdateObject(u.finish());
}

void OfflineSession::useObject(uint64_t guid, uint32_t nowMs) {
    Entity* go = world_.gameObject(guid);
    if (!go) return;
    if (guid == world_.bobber()) {   // WoWVita step 4: our fishing bobber
        const uint8_t r = world_.useBobber(*go, nowMs);
        if (r == 0) send(0x1C8);   // SMSG_FISH_NOT_HOOKED
        else if (r == 1) send(0x1C9);   // SMSG_FISH_ESCAPED
        else if (r == 2) sendLootWindow(*go);
        if (trace) trace("fishing: bobber used -> " + std::to_string(r));
        return;
    }
    if (world_.windStoneTier(go->entry) >= 0) {   // Kalimdor audit: a Silithus wind stone - its menu, or the punishment
        if (world_.windStonePunish(*go, nowMs)) return;
        const std::vector<World::StoneChoice> opts = world_.windStoneOptions(*go);
        windStoneGuid_ = guid;
        Writer w;
        w.u64(guid);
        w.u32(kGreetingText);
        w.u32((uint32_t)opts.size());
        for (size_t i = 0; i < opts.size(); ++i) { w.u32(32000u + (uint32_t)i); w.u8(0); w.u8(0); w.cstr(opts[i].text); }
        w.u32(0);   // (no quests)
        send(SMSG_GOSSIP_MESSAGE, w.b);
        return;
    }
    if (const GoTemplate* tx = data_ ? data_->gameObject(go->entry) : nullptr; tx && (tx->type == 9 || (tx->type == 10 && tx->data[7]))) {   // a book, a sign: its pages
        Writer w;
        w.u64(guid);
        send(0x1DF, w.b);   // SMSG_GAMEOBJECT_PAGETEXT (a goober also does what it does: below)
        if (tx->type == 9) return;
    }
    world_.kalimdorObjectUse(*go);   // (Kalimdor audit: the Un'Goro pylons ...)
    const GoTemplate* t = data_ ? data_->gameObject(go->entry) : nullptr;
    const World::GoUse what = world_.useGameObject(*go, nowMs);
    if (trace) {
        char b[160];
        snprintf(b, sizeof b, "object use: %s (entry %u type %u) -> %d", t ? t->name.c_str() : "?", go->entry, (unsigned)go->goType, (int)what);
        trace(b);
    }
    // batch B: gameobject_scripts and the object's event (event_scripts) when it was used
    if (what == World::GoLoot || what == World::GoQuestCredit || what == World::GoToggled || what == World::GoNothing) world_.objectScripts(*go, nowMs);
    go = world_.gameObject(guid);
    if (!go) return;
    if (t && t->type == 10 && !t->data[7] && t->data[19]) goGossipSend(guid, *go, t->data[19], nowMs);   // 13b: GameObject::Use goober gossipID
    switch (what) {
        case World::GoLoot:
            sendLootWindow(*go);
            break;
        case World::GoQuestGiver: {
            if (!questObjectHello(guid, *go)) {
                // nothing to give or take (Holly Preserver without The Hero of the Day ...): the object's own gossip text when its
                // menu has one (a window), else a line - never the default NPC greeting, which reads as a person talking
                uint32_t text = 0;
                if (t && t->data[3] && goGossipSend(guid, *go, t->data[3], nowMs)) break;   // 13b: its options (a menu with only text: below)
                if (t && t->data[3])
                    if (auto it = data_->gossipMenus.find(t->data[3]); it != data_->gossipMenus.end()) {
                        int32_t bestCond = -1;   // GetGossipTextId: highest fitting condition id
                        for (const GossipMenuRow& m : it->second)
                            if ((!m.condition || world_.conditionMet(m.condition, world_.player(), go)) &&
                                (int32_t)m.condition >= bestCond) { bestCond = (int32_t)m.condition; text = m.text; }
                    }
                if (text && data_->npcTexts.count(text)) {
                    Writer w;
                    w.u64(guid);
                    w.u32(text);
                    w.u32(0);   // (no options)
                    w.u32(0);   // (no quests)
                    send(SMSG_GOSSIP_MESSAGE, w.b);
                } else {
                    errorLine("There is nothing here for you now.", nowMs);
                }
            }
            break;
        }
        case World::GoQuestCredit:
        case World::GoToggled: {
            FieldSet f;
            f.set(UF::GAMEOBJECT_STATE, go->goState);
            UpdateBuilder u;
            addValues(u, go->guid, f);
            sendUpdateObject(u.finish());
            Writer w;   // the object's animation (a lever pulled, a door opening)
            w.u64(go->guid);
            w.u32(0);
            send(SMSG_GAMEOBJECT_CUSTOM_ANIM, w.b);
            break;
        }
        case World::GoNeedsHerbalism: errorLine("Requires Herbalism", nowMs); break;
        case World::GoNeedsMining: errorLine("Requires Mining", nowMs); break;
        case World::GoNeedsQuest: errorLine("You can't use that yet.", nowMs); break;
        case World::GoTooFar: errorLine("You are too far away.", nowMs); break;
        default: break;
    }
}

bool OfflineSession::questObjectHello(uint64_t guid, const Entity& go) {
    const std::vector<uint32_t> ended = world_.questsEndedByObject(go.entry);
    const std::vector<uint32_t> offered = world_.questsOfferedByObject(go.entry);
    if (ended.empty() && offered.empty()) return false;
    if (ended.size() + offered.size() == 1) {
        const QuestDef* q = data_->quest(ended.empty() ? offered[0] : ended[0]);
        if (!q) return false;
        if (!ended.empty()) {
            if (world_.questComplete(q->id) && !q->reqItem[0] && !q->reqItem[1] && q->money >= 0) sendQuestOfferReward(guid, *q);
            else sendQuestRequestItems(guid, *q, world_.questComplete(q->id));
        } else {
            sendQuestDetails(guid, *q);
        }
        return true;
    }
    Writer w;
    w.u64(guid);
    const WorldData::QuestGreeting* gr = data_ ? data_->questGreeting(go.entry, 1) : nullptr;   // pack7 QGRT (type 1: object)
    w.cstr(gr ? loc(LocSurface::QuestGreeting, (uint64_t)go.entry | (1ull << 32), LocField::Greeting, gr->text) : std::string());
    w.u32(gr ? gr->emoteDelay : 0);
    w.u32(gr ? gr->emote : 0);
    std::vector<std::pair<uint32_t, uint32_t>> list;
    for (uint32_t id : ended) list.push_back({id, world_.questComplete(id) ? 4u : 3u});
    for (uint32_t id : offered) list.push_back({id, 5u});
    if (list.size() > 20) list.resize(20);
    w.u8((uint8_t)list.size());
    for (const auto& q : list) {
        const QuestDef* d = data_->quest(q.first);
        w.u32(q.first);
        w.u32(q.second);
        w.u32(d ? d->level : 1);
        w.cstr(d ? questTitle(*d) : std::string("Quest"));
    }
    send(SMSG_QUESTGIVER_QUEST_LIST, w.b);
    return true;
}

// ---------------------------------------------------------------- WoWVita: quests (packets: net/game_quests.cpp)
namespace {
constexpr uint16_t kQuestLogField = 198;   // PLAYER_QUEST_LOG_1_1 (+3 per slot: id, counters / state, timer)
}  // namespace

const Entity* OfflineSession::questNpc(uint64_t npc, bool* innkeeper) const {
    const Entity* v = world_.entity(npc);
    const Entity* p = world_.player();
    if (innkeeper) *innkeeper = false;
    if (!v || !p) return nullptr;
    if (v->objType == 5) return std::hypot(v->x - p->x, v->y - p->y) > 15.0f ? nullptr : v;   // WoWVita: a quest object
    if (!v->alive() || v->objType != 3) return nullptr;
    if (std::hypot(v->x - p->x, v->y - p->y) > 15.0f) return nullptr;
    if (innkeeper) *innkeeper = isInnkeeper(*v);
    return v;
}

void OfflineSession::sendQuestLog() {
    Entity* p = world_.player();
    if (!p) return;
    FieldSet f;
    const std::vector<QuestLogEntry>& log = world_.questLog();
    for (int s = 0; s < 20; ++s) {
        const uint16_t base = (uint16_t)(kQuestLogField + 3 * s);
        const QuestLogEntry* at = nullptr;   // remainders 23 (Q4): sparse slots, holes sent empty
        for (const QuestLogEntry& le : log) if (le.slot == s) at = &le;
        if (at) {
            const QuestLogEntry& e = *at;
            uint32_t v = 0;
            for (int k = 0; k < 4; ++k) v |= (uint32_t)std::min<uint16_t>(e.kills[k], 63) << (6 * k);
            if (world_.questComplete(e.id)) v |= 1u << 24;   // live: a money/rep objective may have flipped since the cache
            else if (e.failed) v |= 2u << 24;   // (batch B: QUEST_STATE_FAIL)
            f.set(base, e.id);
            f.set((uint16_t)(base + 1), v);
            f.set((uint16_t)(base + 2), 0);
        } else {
            f.set(base, 0);
            f.set((uint16_t)(base + 1), 0);
            f.set((uint16_t)(base + 2), 0);
        }
    }
    UpdateBuilder u;
    addValues(u, p->guid, f);
    sendUpdateObject(u.finish());
}

int OfflineSession::storedIndex(uint8_t bag, uint8_t slot) const {
    int v = 0;
    return world_.addrToVSlot(bag, slot, &v) ? world_.indexAtVSlot(v) : -1;
}

void OfflineSession::resendBag(uint8_t before) {
    const uint8_t now = world_.playerProfile().bagCount;
    for (int i = 0; i < before; ++i) {   // the slots from the first changed one move: their objects come back
        Writer w;
        w.u64((uint64_t)itemGuidFor(false, i));
        send(0x0AA, w.b);   // SMSG_DESTROY_OBJECT
    }
    (void)now;
    sendInventory();
    sendSelfFields();
}

void OfflineSession::writeGossipQuests(Writer& w, const Entity& v, bool innkeeper) {
    std::vector<std::pair<uint32_t, uint32_t>> list;   // quest, mark
    // PrepareQuestMenu: quests only from a quest giver (the innkeeper menu is the in-house exception)
    if (innkeeper || (v.npcFlags & 0x2u)) {
        for (uint32_t id : world_.questsEndedBy(v.entry, innkeeper)) list.push_back({id, world_.questComplete(id) ? 4u : 3u});
        for (uint32_t id : world_.questsOfferedBy(v.entry, innkeeper)) list.push_back({id, 5u});
    }
    if (list.size() > 32) list.resize(32);   // GOSSIP_MAX_MENU_QUESTS
    w.u32((uint32_t)list.size());
    for (const auto& q : list) {
        const QuestDef* d = data_->quest(q.first);
        w.u32(q.first);
        w.u32(q.second);
        w.u32(d ? d->level : 1);
        w.cstr(d ? questTitle(*d) : std::string("Quest"));
    }
}

// a quest giver was talked to: false = it has no quest for us now (the vendor / "nothing to say" path goes on)
// ---------------------------------------------------------------- batch B: database gossip menus (Player::PrepareGossipMenu)
namespace {
constexpr uint32_t kGossipOptGossip = 1, kGossipOptQuest = 2, kGossipOptVendor = 3, kGossipOptTrainer = 5, kGossipOptBanker = 9, kGossipOptUnlearn = 16;
}  // namespace

uint32_t OfflineSession::npcGossipTextOf(const Entity& v) const {
    if (!data_ || v.summoned || v.objType != 3) return 0;
    const uint32_t idx = (uint32_t)(v.guid & 0xFFFFFF);
    if (idx < 1 || idx > data_->spawnExtra.size()) return 0;
    const auto it = data_->npcGossipText.find(data_->spawnExtra[idx - 1].guid);
    return it == data_->npcGossipText.end() ? 0 : it->second;
}

bool OfflineSession::dbGossipHello(uint64_t npc, Entity& v, uint32_t nowMs) {
    const uint32_t menu = world_.gossipMenuOf(v);
    if (!data_ || !v.alive() || world_.escortActive(v.guid)) return false;
    // No menu of its own: upstream prepares menu 0 (the default options) with the npc_gossip
    // greeting. Only take that over when the pack carries menu 0 / an npc_gossip row and the
    // creature can gossip at all - otherwise the built-in service paths below handle it.
    if (!menu && !(v.npcFlags & 0x1u)) return false;
    if (!menu && !data_->gossipOptions.count(0) && !npcGossipTextOf(v)) return false;
    return dbGossipSend(npc, v, menu, false, nowMs);
}

// the menu's text (the last row whose condition holds), its options whose condition holds; force: a sub-menu (sent
// whatever it holds); otherwise only a menu with a scripted / sub-menu option takes over from the built-in ones
bool OfflineSession::dbGossipSend(uint64_t npc, Entity& v, uint32_t menu, bool force, uint32_t nowMs) {
    Entity* p = world_.player();
    if (!p) return false;
    // Player::PrepareGossipMenu: every option type the NPC's flags/eligibility allow, in menu/id order;
    // a questgiver option (id 2) is not shown - its condition gates the quest entries instead
    std::vector<const GossipOptionDef*> opts;
    bool questGate = true, hasChat = false;
    auto eligible = [&](const GossipOptionDef& o) {
        switch (o.optionId) {
            case kGossipOptGossip: return true;
            case 15: return false;   // armorer: PrepareGossipMenu never shows it (added in special mode);
                                     // the vendor option beside it is the service
            case kGossipOptVendor: {
                auto it = data_->vendors.find(v.entry);
                return it != data_->vendors.end() && !it->second.empty();
            }
            case 4: return isFlightMaster(v);                                   // taxi
            case kGossipOptTrainer: return trainerEligible(v);   // IsTrainerOf, not just a trainer flag
            case kGossipOptUnlearn: {                                           // CanTrainAndResetTalentsOf
                const TrainerInfo* ti = trainerFor(v);
                return ti && ti->type == 0 && ti->cls == world_.playerProfile().cls && p->level >= 10;
            }
            case 6: return ghost_ && (v.npcFlags & 0x20u);                      // spirit healer
            case 8: return (v.npcFlags & 0x80u) != 0;                           // innkeeper (bind)
            case kGossipOptBanker: return (v.npcFlags & 0x100u) != 0;
            case 13: return (v.npcFlags & 0x1000u) != 0;                        // auctioneer
            case 14: return (v.npcFlags & 0x2000u) && world_.playerProfile().cls == 3;   // stable master (hunter)
            case 11: return (v.npcFlags & 0x400u) != 0;                         // tabard designer
            case 10: return (v.npcFlags & 0x200u) != 0;                         // petitioner
            case 12: return (v.npcFlags & 0x800u) != 0;                         // battlemaster
            case 7: return (v.npcFlags & 0x40u) != 0;                           // spirit guide
            case 17: {   // unlearn pet skills: a hunter pet trainer, and a pet with skills to unlearn
                const TrainerInfo* ti = trainerFor(v);
                Entity* pet = world_.petOf(*p);
                int petSpells = 0;
                if (pet) for (uint32_t s : pet->petSpells) petSpells += s != 0;
                return ti && ti->type == 3 && ti->cls == 3 && pet && pet->petHunter && petSpells > 1;
            }
            default: return false;
        }
    };
    // PrepareGossipMenu: the default menu with no option rows of its own falls back to menu 0's
    // options; a menu with rows never gains menu-0 services it does not list
    const bool ownMenu = !force || menu == world_.gossipMenuOf(v);
    const auto menuOpts = data_->gossipOptions.find(menu);
    const bool menu0Fallback = ownMenu && (menuOpts == data_->gossipOptions.end() || menuOpts->second.empty());
    const uint32_t optMenu = menu0Fallback && data_->gossipOptions.count(0) ? 0 : menu;
    if (auto it = data_->gossipOptions.find(optMenu); it != data_->gossipOptions.end())
        for (const GossipOptionDef& o : it->second) {
            if (!(v.npcFlags & o.npcFlag)) continue;   // PrepareGossipMenu: a 0-flag option never shows
            if (o.optionId == 2) {   // questgiver: condition gates the quest entries, option itself unshown
                if (o.condition && !world_.conditionMet(o.condition, p, &v)) questGate = false;
                continue;
            }
            if (o.condition && !world_.conditionMet(o.condition, p, &v)) continue;
            if (!eligible(o)) continue;
            opts.push_back(&o);
            hasChat = hasChat || o.optionId == kGossipOptGossip;
        }
    // A pack without menu 0: the flag services stand in for it, but only where menu 0 would
    // have been used (the menu has no rows) - generic text, as the hardcoded menus used
    dbGossipSynthetic_.clear();
    if (menu0Fallback && !data_->gossipOptions.count(0)) {
        auto have = [&](uint32_t id) { for (const GossipOptionDef* o : opts) if (o->optionId == id) return true; return false; };
        auto addSynthetic = [&](uint32_t id, uint8_t icon, const char* text) {
            GossipOptionDef o; o.optionId = id; o.icon = icon; o.text = text; o.actionMenu = -1;
            if (eligible(o) && !have(id)) dbGossipSynthetic_.push_back(o);
        };
        addSynthetic(kGossipOptVendor, 1, "Let me browse your goods.");
        addSynthetic(kGossipOptTrainer, 3, "Train me.");
        addSynthetic(4, 2, "Show me where I can fly");   // the default menu's taxi option text
        addSynthetic(kGossipOptBanker, 6, "I would like to check my deposit box.");
        addSynthetic(13, 1, "Let me check the auction house.");
        addSynthetic(14, 3, "I would like to stable my pet here.");
        addSynthetic(8, 5, "Make this inn my home.");
        addSynthetic(10, 1, "I would like to buy a guild charter.");   // Q6: petitioner
        addSynthetic(11, 1, "I would like to design a guild tabard.");   // Q6: tabard designer
        addSynthetic(7, 1, "I seek guidance.");   // Q6: spirit guide
        addSynthetic(12, 1, "I would like to join the battle.");   // Q6: battlemaster
        for (const GossipOptionDef& o : dbGossipSynthetic_) opts.push_back(&o);
    }
    // Q6: PrepareGossipMenu learns the flight node when the menu is prepared, not when the
    // taxi option is picked (SendLearnNewTaxiNode in the TAXIVENDOR case)
    for (const GossipOptionDef* o : opts)
        if (o->optionId == 4) { learnTaxiAt(v, nowMs); break; }
    // the 1.12 GossipFrame auto-selects a sole service option when no quests are listed; this client
    // does not, so let the direct service path (flight map, bank, vendor...) handle that case instead
    // of showing a one-option menu
    if (!force && opts.size() == 1 && !opts[0]->script) {
        const uint32_t id = opts[0]->optionId;
        const bool direct = id == kGossipOptVendor || id == 15 || id == 4 || id == kGossipOptTrainer ||
                            id == kGossipOptBanker || id == 13 || id == 14;
        const bool questsListed = questGate && (v.npcFlags & 0x2u) &&
            (!world_.questsEndedBy(v.entry, false).empty() || !world_.questsOfferedBy(v.entry, false).empty());
        if (direct && !questsListed) return false;
    }
    // GetGossipTextId: a menu's fitting row with the highest condition id (an unconditional row
    // only wins when no conditional row matched); menu 0 has no rows of its own, so its greeting
    // is the spawn's npc_gossip text, and with neither the default greeting stands
    uint32_t text = 0, script = 0;
    int32_t bestCond = -1;
    if (menu) {
        if (auto it = data_->gossipMenus.find(menu); it != data_->gossipMenus.end())
            for (const GossipMenuRow& m : it->second) {
                if (m.condition && !world_.conditionMet(m.condition, p, &v)) continue;
                if ((int32_t)m.condition >= bestCond) { bestCond = (int32_t)m.condition; text = m.text; script = m.script; }
            }
    } else {
        text = npcGossipTextOf(v);
    }
    if (!force && opts.empty()) {
        // SendPreparedGossip still shows a menu that only greets (its text, and its quests);
        // with no text of its own the built-in paths below do better. A quest giver that cannot
        // gossip goes straight to its quest window upstream, vendor flag aside.
        if (!text || !data_->npcTexts.count(text)) return false;
        const bool questsListed = questGate && (v.npcFlags & 0x2u) &&
            (!world_.questsEndedBy(v.entry, false).empty() || !world_.questsOfferedBy(v.entry, false).empty());
        if (!(v.npcFlags & 0x1u) && questsListed && !(v.npcFlags & 0x4u)) return false;
    }
    if (opts.size() > 15) opts.resize(15);
    dbGossipNpc_ = npc;
    dbGossipMenu_ = menu;
    dbGossipOpts_ = opts;
    Writer w;
    w.u64(npc);
    w.u32(text && data_->npcTexts.count(text) ? text : kGreetingText);
    w.u32((uint32_t)opts.size());
    for (size_t i = 0; i < opts.size(); ++i) {
        w.u32(10000u + (uint32_t)i); w.u8(opts[i]->icon); w.u8(opts[i]->boxCoded);
        const std::string& text = loc(LocSurface::GossipOption, locGossipOptionId(opts[i]->menu, opts[i]->id),
                                      LocField::Text, opts[i]->text);
        w.cstr(text.empty() ? std::string("...") : text);
    }
    // quests only on the default menu (not submenus), gated by the questgiver option's condition
    if (ownMenu && questGate) writeGossipQuests(w, v, false);
    else w.u32(0);
    send(SMSG_GOSSIP_MESSAGE, w.b);
    if (script) world_.runDbScript(kScriptGossip, script, &v, p, nowMs);
    (void)hasChat;
    return true;
}

// ---------------------------------------------------------------- Master Craftsman Omarion (mob_craftsman_omarion)
// instance_naxxramas.cpp: GossipHello offers the craft trees a skill of 225 opens (and "I am not a craftsman"); a tree lists
// the Argent Dawn crafts the player's standing allows (Revered: gloves and wrists, Exalted: the chests and the cloak); picking one
// casts its learn spell when the craft skill is 300 and it is not known. Every menu ends with the close line.
namespace {
enum : uint32_t { kOmTailor = 33001, kOmSmith = 33002, kOmLeather = 33003, kOmNoCraft = 33004, kOmClose = 33100, kOmCraft = 33110 };
struct OmarionCraft { const char* name; uint16_t skill; uint32_t learn, know; uint8_t rank; };
constexpr OmarionCraft kOmarionCrafts[] = {   // (action - kOmCraft - 1)
    {"Glacial Gloves", 197, 28212, 28205, 6}, {"Glacial Wrists", 197, 28215, 28209, 6}, {"Glacial Vest", 197, 28213, 28207, 7},
    {"Glacial Cloak", 197, 28214, 28208, 7}, {"Polar Gloves", 165, 28229, 28220, 6}, {"Polar Bracers", 165, 28230, 28221, 6},
    {"Polar Tunic", 165, 28228, 28219, 7}, {"Icy Scale Gauntlets", 165, 28232, 28223, 6}, {"Icy Scale Bracers", 165, 28233, 28224, 6},
    {"Icy Scale Breastplate", 165, 28231, 28222, 7}, {"Icebane Gauntlets", 164, 28248, 28243, 6}, {"Icebane Bracers", 164, 28249, 28244, 6},
    {"Icebane Breastplate", 164, 28245, 28242, 7}};
constexpr uint32_t kOmarionTree[3][6] = {{1, 2, 3, 4, 0, 0}, {11, 12, 13, 0, 0, 0}, {5, 8, 6, 9, 7, 10}};   // tailor, blacksmith, leatherworker (1-based crafts)
}

void OfflineSession::omarionMenu(uint64_t npc, uint32_t menu, const std::vector<std::pair<uint32_t, uint32_t>>& opts) {
    // (action, broadcast text 0 = a craft's own name given by action) - the texts are the script's broadcast lines
    auto bc = [&](uint32_t id) -> std::string {
        static const std::unordered_map<uint32_t, const char*> fallback = {
            {12251, "I am a master tailor, Omarion."}, {12269, "I am a master blacksmith, Omarion."}, {12257, "I am a master leatherworker, Omarion."},
            {12279, "Omarion, I am not a craftsman. Can you still help me?"},
            {12281, "Thank you, Omarion. You have taken a fatal blow for the team on this day."}, {12270, "I need to go. Evil stirs. Die well, Omarion."}};
        const auto it = data_->texts.find(id);
        const std::string m = it != data_->texts.end() ? it->second.male : std::string();
        const std::string t = loc(LocSurface::BroadcastText, id, LocField::Male, m);
        if (!t.empty()) return t;
        const auto f = fallback.find(id);
        return f != fallback.end() ? f->second : "...";
    };
    uint32_t text = 0;   // GetGossipTextId of the menu (8507 the greeting, 8508 the crafter's, 8516 the not-a-craftsman's)
    if (auto it = data_->gossipMenus.find(menu); it != data_->gossipMenus.end())
        for (const GossipMenuRow& m : it->second) text = m.text;
    Writer w;
    w.u64(npc);
    w.u32(text && data_->npcTexts.count(text) ? text : kGreetingText);
    w.u32((uint32_t)opts.size());
    for (const auto& o : opts) {
        const uint32_t act = o.first;
        std::string label;
        if (act >= kOmCraft + 1 && act < kOmCraft + 1 + std::size(kOmarionCrafts)) label = kOmarionCrafts[act - kOmCraft - 1].name;
        else label = bc(o.second);
        w.u32(act); w.u8(0); w.u8(0); w.cstr(label);
    }
    w.u32(0);   // (no quests)
    send(SMSG_GOSSIP_MESSAGE, w.b);
}

void OfflineSession::omarionHello(uint64_t npc) {
    std::vector<std::pair<uint32_t, uint32_t>> opts;
    if (world_.skillValue(197) >= 225) opts.push_back({kOmTailor, 12251});
    if (world_.skillValue(164) >= 225) opts.push_back({kOmSmith, 12269});
    if (world_.skillValue(165) >= 225) opts.push_back({kOmLeather, 12257});
    opts.push_back({kOmNoCraft, 12279});
    omarionMenu(npc, 8507, opts);
    if (Entity* om = world_.entity(npc)) world_.creatureEmote(*om, 11);   // GossipHello: HandleEmote(EMOTE_ONESHOT_LAUGH)
}

bool OfflineSession::omarionSelect(uint64_t npc, uint32_t opt, uint32_t nowMs) {
    Entity* p = world_.player();
    if (!p) return false;
    auto close = [&] { Writer w; send(SMSG_GOSSIP_COMPLETE, w.b); };
    if (opt == kOmClose) { close(); return true; }
    const uint8_t rank = world_.repRank(529);   // the Argent Dawn
    if (rank < 6) { close(); return true; }   // below Revered: GossipSelect just closes the menu (BOOK_REQ_RANK)
    switch (opt) {
        case kOmTailor: case kOmSmith: case kOmLeather: {
            std::vector<std::pair<uint32_t, uint32_t>> opts;
            for (uint32_t c : kOmarionTree[opt - kOmTailor])
                if (c && rank >= kOmarionCrafts[c - 1].rank) opts.push_back({kOmCraft + c, 0});
            opts.push_back({kOmClose, 12270});
            omarionMenu(npc, 8508, opts);
            return true;
        }
        case kOmNoCraft: {
            omarionMenu(npc, 8516, {{kOmClose, 12281}});
            if (world_.omarionBook(nowMs)) sendInventory();
            return true;
        }
        default: break;
    }
    if (opt > kOmCraft && opt < kOmCraft + 1 + std::size(kOmarionCrafts)) {
        const OmarionCraft& c = kOmarionCrafts[opt - kOmCraft - 1];
        if (world_.omarionCraftOption(c.skill, c.learn, c.know, c.rank, nowMs)) sendQuestLog();
        omarionMenu(npc, 8508, {{kOmClose, 12270}});   // (then just the close line, as the script)
        return true;
    }
    return false;
}

// ---------------------------------------------------------------- Argent Emissary (npc_argent_emissary)
// scourge_invasion.cpp's GossipHello/GossipSelect, action for action (options 34000 + upstream's
// GOSSIP_ACTION_INFO_DEF + n, n = 1..11). The hello also re-sends the world-state counts upstream; here
// they ride in the npc text itself (handleVendor's $2219W substitution). Option labels are the script's
// broadcast texts; the menu body is its npc_text id.
namespace {
enum : uint32_t { kArgentBase = 34000 };
struct ArgentOption { uint32_t action, label; };   // label: broadcast text id
constexpr ArgentOption kArgentMain[] = {{1, 12176}, {2, 12207}, {3, 12434}, {4, 12398}};   // what's happening / what can I do / where / how many won
constexpr ArgentOption kArgentZones[] = {   // upstream's order in the "where" menu
    {10, 12476},   // Azshara
    {8, 12203},    // Blasted Lands
    {9, 12205},    // Burning Steppes
    {7, 12201},    // Tanaris
    {11, 12477},   // Eastern Plaguelands
    {6, 12198},    // Winterspring
};
}  // namespace

void OfflineSession::argentMenu(uint64_t npc, uint32_t textId,
                                const std::vector<std::pair<uint32_t, uint32_t>>& opts) {
    auto bc = [&](uint32_t id) -> std::string {
        static const std::unordered_map<uint32_t, const char*> fallback = {
            {12176, "What's happening?"}, {12207, "What can I do?"}, {12434, "Where are we battling the Scourge?"},
            {12398, "How many battles have we won?"}, {12478, "I have another question."},
            {12198, "Is Winterspring currently under attack?"}, {12201, "Is Tanaris currently under attack?"},
            {12203, "Are the Blasted Lands currently under attack?"},
            {12205, "Are the Burning Steppes currently under attack?"},
            {12476, "Is Azshara currently under attack?"},
            {12477, "Are the Eastern Plaguelands currently under attack?"}};
        const auto it = data_ ? data_->texts.find(id) : std::unordered_map<uint32_t, BroadcastText>::iterator{};
        const std::string m = data_ && it != data_->texts.end() ? it->second.male : std::string();
        const std::string t = loc(LocSurface::BroadcastText, id, LocField::Male, m);
        if (!t.empty()) return t;
        const auto f = fallback.find(id);
        return f != fallback.end() ? f->second : "...";
    };
    Writer w;
    w.u64(npc);
    w.u32(textId && data_ && data_->npcTexts.count(textId) ? textId : kGreetingText);
    w.u32((uint32_t)opts.size());
    for (const auto& o : opts) {
        w.u32(kArgentBase + o.first); w.u8(0); w.u8(0); w.cstr(bc(o.second));   // GOSSIP_ICON_CHAT
    }
    w.u32(0);   // (no quests, as upstream's script menu)
    send(SMSG_GOSSIP_MESSAGE, w.b);
}

void OfflineSession::argentHello(uint64_t npc) {
    std::vector<std::pair<uint32_t, uint32_t>> opts;
    for (const ArgentOption& o : kArgentMain) opts.push_back({o.action, o.label});
    argentMenu(npc, 8434, opts);   // BCT_ARGENT_EMISSARY_GOSSIP
}

bool OfflineSession::argentSelect(uint64_t npc, uint32_t opt, uint32_t nowMs) {
    (void)nowMs;
    const uint32_t action = opt - kArgentBase;
    auto mainMenu = [&] {
        std::vector<std::pair<uint32_t, uint32_t>> opts;
        for (const ArgentOption& o : kArgentMain) opts.push_back({o.action, o.label});
        argentMenu(npc, 8434, opts);
    };
    auto backToMain = [&](uint32_t textId) { argentMenu(npc, textId, {{5, 12478}}); };   // "I have another question."
    switch (action) {
        case 1: backToMain(8471); return true;    // what's happening
        case 2: backToMain(8486); return true;    // what can I do
        case 3: {                                  // where are we battling
            std::vector<std::pair<uint32_t, uint32_t>> opts;
            for (const ArgentOption& o : kArgentZones) opts.push_back({o.action, o.label});
            opts.push_back({5, 12478});
            argentMenu(npc, 8573, opts);
            return true;
        }
        case 4: backToMain(world_.scourgeBattlesWonText()); return true;   // how many battles won (random line)
        case 5: mainMenu(); return true;
        case 6: case 7: case 8: case 9: case 10: case 11: {
            // a zone's answer, or free of Scourge (8481); back to the "where" menu (action 3)
            const int zone = action == 6 ? 0 : action == 7 ? 1 : action == 10 ? 2
                             : action == 8 ? 3 : action == 11 ? 4 : 5;   // kZones order
            const uint32_t answer = action == 6 ? 8480 : action == 7 ? 8482 : action == 8 ? 8483
                                    : action == 9 ? 8484 : action == 10 ? 8593 : 8594;
            argentMenu(npc, world_.scourgeRemaining(zone) > 0 ? answer : 8481, {{3, 12478}});
            return true;
        }
        default: return false;
    }
}

bool OfflineSession::dbGossipSelect(uint64_t npc, Entity& v, uint32_t opt, uint32_t nowMs, const std::string& code) {
    if (opt >= dbGossipOpts_.size() || !v.alive()) return false;
    const GossipOptionDef o = *dbGossipOpts_[opt];   // copy: a submenu send rebuilds the snapshot
    Entity* p = world_.player();
    if (!p) return false;
    auto close = [&] { Writer w; send(SMSG_GOSSIP_COMPLETE, w.b); };
    // HandleGossipSelectOptionOpcode: a coded option picked without its code is refused in
    // silence (the menu stays up); with a code it proceeds - a C++ script would be handed the
    // code upstream, a database option just runs. box_money is not charged: the loader ignores
    // it and 1.12 has no confirmation field.
    if (o.boxCoded && code.empty()) return true;
    const uint32_t script = o.script;
    auto runScript = [&] { if (script) world_.runDbScript(kScriptGossip, script, &v, p, nowMs); };
    switch (o.optionId) {
        case kGossipOptVendor: case 15:   // the action menu is the vendor menu type (1/2, else both)
            close(); runScript(); sendListInventory(npc, o.actionMenu > 0 ? (uint32_t)o.actionMenu : 3); return true;
        case kGossipOptTrainer: close(); runScript(); sendTrainerList(npc, v); return true;
        case kGossipOptUnlearn: runScript(); sendTalentResetMenu(npc); return true;
        case kGossipOptBanker: close(); runScript(); showBank(npc); return true;
        case 4: close(); runScript(); learnTaxiAt(v, nowMs); sendTaxiMenu(npc, v, nowMs); return true;
        case 13: {   // auctioneer
            close(); runScript();
            Writer w; w.u64(npc); w.u32(auctionHouseOf(v)); send(0x255, w.b);   // MSG_AUCTION_HELLO
            return true;
        }
        case 14: close(); runScript(); sendStableList(npc); return true;
        case 8: {   // innkeeper: bind here (SMSG_BINDER_CONFIRM, as the hardcoded menu)
            close(); runScript();
            Writer w; w.u64(npc); send(SMSG_BINDER_CONFIRM, w.b);
            return true;
        }
        case 6: {   // spirit healer
            close(); runScript();
            Writer w; w.u64(npc); send(0x222, w.b);   // SMSG_SPIRIT_HEALER_CONFIRM
            return true;
        }
        case 17: {   // unlearn pet skills: SMSG_PET_UNLEARN_CONFIRM (pet guid + cost), client answers CMSG_PET_UNLEARN
            close(); runScript();
            if (Entity* pet = world_.petOf(*world_.player()); pet && pet->petHunter) {
                Writer w; w.u64(pet->guid); w.u32(world_.petResetTalentsCost()); send(0x2F1, w.b);
            } else errorLine("You do not have a pet.", nowMs);
            return true;
        }
        case 10: {   // Q6: petitioner - SMSG_PETITION_SHOWLIST, the guild charter (5863, 10 silver)
            close(); runScript();
            Writer w;
            w.u64(npc); w.u8(1);
            w.u32(1); w.u32(5863); w.u32(16161); w.u32(1000); w.u32(1);
            send(0x1BC, w.b);
            return true;
        }
        case 11: {   // Q6: tabard designer - MSG_TABARDVENDOR_ACTIVATE
            close(); runScript();
            Writer w; w.u64(npc); send(0x1F2, w.b);
            return true;
        }
        case 7: {   // Q6: spirit guide - OnGossipSelect just prepares the menu again
            runScript();
            const uint32_t own = world_.gossipMenuOf(v);
            if (!own || !dbGossipSend(npc, v, own, false, nowMs)) close();
            return true;
        }
        case 12:   // battlemaster: no battlegrounds offline (and battlemaster_entry is not packed)
            close(); runScript();
            errorLine("This service is not available offline yet.", nowMs);
            return true;
        default: break;
    }
    // a plain gossip option: actionMenu > 0 submenu, == 0 stay at this menu (no packet), < 0 close
    // and TalkedToCreature quest credit
    if (auto pi = data_->gossipPoi.find(((uint64_t)o.menu << 32) | o.id); pi != data_->gossipPoi.end()) sendGossipPoi(pi->second);   // 13c
    if (o.actionMenu > 0) dbGossipSend(npc, v, (uint32_t)o.actionMenu, true, nowMs);
    else if (o.actionMenu < 0) { close(); world_.questCredit(v.entry, v.guid); }
    runScript();
    sendQuestLog();
    return true;
}

// 13c: PlayerMenu::SendPointOfInterest(poi_id): SMSG_GOSSIP_POI = flags, x, y, icon, data, name
void OfflineSession::sendGossipPoi(uint32_t poi) {
    auto it = data_ ? data_->pois.find(poi) : decltype(data_->pois.end())();
    if (!data_ || it == data_->pois.end()) return;   // (upstream: a nonexistent POI is logged and ignored)
    Writer w;
    w.u32(it->second.flags); w.f32(it->second.x); w.f32(it->second.y); w.u32(it->second.icon); w.u32(it->second.data);
    w.cstr(it->second.name);
    send(0x224, w.b);
}

// 13b: Player::PrepareGossipMenu(GameObject) - only GOSSIP options show (the creature flag test does not apply); a
// gameobject does not greet: no options and no text of its own, nothing is sent
bool OfflineSession::goGossipSend(uint64_t guid, Entity& go, uint32_t menu, uint32_t nowMs) {
    Entity* p = world_.player();
    if (!p || !data_ || !menu) return false;
    std::vector<const GossipOptionDef*> opts;
    if (auto it = data_->gossipOptions.find(menu); it != data_->gossipOptions.end())
        for (const GossipOptionDef& o : it->second) {
            if (o.condition && !world_.conditionMet(o.condition, p, &go)) continue;
            if (o.optionId != 1) continue;
            opts.push_back(&o);
        }
    uint32_t text = 0, script = 0;
    int32_t bestCond = -1;
    if (auto it = data_->gossipMenus.find(menu); it != data_->gossipMenus.end())
        for (const GossipMenuRow& m : it->second) {
            if (m.condition && !world_.conditionMet(m.condition, p, &go)) continue;
            if ((int32_t)m.condition >= bestCond) { bestCond = (int32_t)m.condition; text = m.text; script = m.script; }
        }
    if (opts.empty() && !(text && data_->npcTexts.count(text))) return false;
    if (opts.size() > 15) opts.resize(15);
    dbGossipNpc_ = guid; dbGossipMenu_ = menu; dbGossipOpts_ = opts;
    Writer w;
    w.u64(guid);
    w.u32(text && data_->npcTexts.count(text) ? text : kGreetingText);
    w.u32((uint32_t)opts.size());
    for (size_t i = 0; i < opts.size(); ++i) {
        w.u32(10000u + (uint32_t)i); w.u8(opts[i]->icon); w.u8(opts[i]->boxCoded);
        const std::string& t = loc(LocSurface::GossipOption, locGossipOptionId(opts[i]->menu, opts[i]->id), LocField::Text, opts[i]->text);
        w.cstr(t.empty() ? std::string("...") : t);
    }
    w.u32(0);   // (no quests)
    send(SMSG_GOSSIP_MESSAGE, w.b);
    if (script) world_.runDbScript(kScriptGossip, script, &go, p, nowMs);
    return true;
}

bool OfflineSession::goGossipSelect(uint64_t guid, Entity& go, uint32_t opt, uint32_t nowMs, const std::string& code) {
    if (opt >= dbGossipOpts_.size()) return false;
    const GossipOptionDef o = *dbGossipOpts_[opt];
    Entity* p = world_.player();
    if (!p) return false;
    if (o.boxCoded && code.empty()) return true;   // refused in silence, as the creature path
    if (auto pi = data_->gossipPoi.find(((uint64_t)o.menu << 32) | o.id); pi != data_->gossipPoi.end()) sendGossipPoi(pi->second);
    if (o.actionMenu > 0) goGossipSend(guid, go, (uint32_t)o.actionMenu, nowMs);
    else if (o.actionMenu < 0) { Writer w; send(SMSG_GOSSIP_COMPLETE, w.b); world_.questCredit(go.entry, go.guid); }
    if (o.script) world_.runDbScript(kScriptGossip, o.script, &go, p, nowMs);
    sendQuestLog();
    return true;
}

// batch E: MSG_LIST_STABLED_PETS - the current pet (slot 1), then the stabled ones (2, 3)
void OfflineSession::sendStableList(uint64_t npc) {
    const CharacterProfile& pr = world_.playerProfile();
    Entity* p = world_.player();
    if (p) world_.recordPet(*p);
    Writer w;
    w.u64(npc);
    std::vector<std::tuple<uint32_t, uint32_t, uint32_t, std::string, uint32_t, uint8_t>> rows;
    if (pr.petEntry) rows.emplace_back(1u, pr.petEntry, pr.petLevel, pr.petName, pr.petLoyalty ? pr.petLoyalty : 6u, (uint8_t)1);
    for (int i = 0; i < 2; ++i)
        if (pr.stabled[(size_t)i].entry)
            rows.emplace_back((uint32_t)(2 + i), pr.stabled[(size_t)i].entry, pr.stabled[(size_t)i].level, pr.stabled[(size_t)i].name,
                              pr.stabled[(size_t)i].loyalty ? pr.stabled[(size_t)i].loyalty : 6u, (uint8_t)(2 + i));
    w.u8((uint8_t)rows.size());
    w.u8(pr.stableSlots);
    for (const auto& r : rows) {
        w.u32(std::get<0>(r)); w.u32(std::get<1>(r)); w.u32(std::get<2>(r)); w.cstr(std::get<3>(r)); w.u32(std::get<4>(r)); w.u8(std::get<5>(r));
    }
    send(0x26F, w.b);
    stableNpc_ = npc;
}

bool OfflineSession::questHello(uint64_t npc, const Entity& v, bool vendor, uint32_t nowMs) {
    (void)nowMs;
    const std::vector<uint32_t> ended = world_.questsEndedBy(v.entry, false);
    const std::vector<uint32_t> offered = world_.questsOfferedBy(v.entry, false);
    if (ended.empty() && offered.empty()) return false;
    const bool trainer = trainerEligible(v);   // WoWVita step 2 (IsTrainerOf: no Train-me for another class)
    const bool banker = (v.npcFlags & 0x100u) != 0;   // (Karus, Idriana: bankers that end a quest - GOSSIP_OPTION_BANKER beside it)
    const bool taxi = isFlightMaster(v) && world_.useSpellEngine();   // GOSSIP_OPTION_TAXIVENDOR beside its quests (PrepareGossipMenu)
    if (taxi) learnTaxiAt(v, nowMs);   // Q6: the node is learned when the menu is prepared
    if (vendor || trainer || banker || taxi) {   // its wares / training / the bank / flights and its quests in one menu (the original's gossip)
        Writer w;
        w.u64(npc);
        w.u32(kGreetingText);
        w.u32((vendor ? 1u : 0u) + (trainer ? 1u : 0u) + (banker ? 1u : 0u) + (taxi ? 1u : 0u));
        if (vendor) { w.u32(1); w.u8(1); w.u8(0); w.cstr("Let me browse your goods."); }
        if (taxi) { w.u32(4); w.u8(2); w.u8(0); w.cstr("Show me where I can fly"); }
        if (trainer) { w.u32(5); w.u8(3); w.u8(0); w.cstr("Train me."); }
        if (banker) { w.u32(11); w.u8(6); w.u8(0); w.cstr("I would like to check my deposit box."); }
        writeGossipQuests(w, v, false);
        send(SMSG_GOSSIP_MESSAGE, w.b);
        return true;
    }
    if (ended.size() + offered.size() == 1) {   // one quest: its window straight away (the original does the same)
        const QuestDef* q = data_->quest(ended.empty() ? offered[0] : ended[0]);
        if (!q) return false;
        if (!ended.empty()) {
            if (world_.questComplete(q->id) && q->reqItem[0] == 0 && q->reqItem[1] == 0 && q->money >= 0) sendQuestOfferReward(npc, *q);
            else sendQuestRequestItems(npc, *q, world_.questComplete(q->id));
        } else {
            sendQuestDetails(npc, *q);
        }
        return true;
    }
    Writer w;
    w.u64(npc);
    const WorldData::QuestGreeting* gr = data_ ? data_->questGreeting(v.entry, 0) : nullptr;   // pack7 QGRT: quest_greeting
    w.cstr(gr ? loc(LocSurface::QuestGreeting, v.entry, LocField::Greeting, gr->text) : std::string("Greetings, $N."));
    w.u32(gr ? gr->emoteDelay : 0);   // emote delay
    w.u32(gr ? gr->emote : 0);        // emote
    std::vector<std::pair<uint32_t, uint32_t>> list;
    for (uint32_t id : ended) list.push_back({id, world_.questComplete(id) ? 4u : 3u});
    for (uint32_t id : offered) list.push_back({id, 5u});
    if (list.size() > 20) list.resize(20);
    w.u8((uint8_t)list.size());
    for (const auto& q : list) {
        const QuestDef* d = data_->quest(q.first);
        w.u32(q.first);
        w.u32(q.second);
        w.u32(d ? d->level : 1);
        w.cstr(d ? questTitle(*d) : std::string("Quest"));
    }
    send(SMSG_QUESTGIVER_QUEST_LIST, w.b);
    return true;
}

namespace {
void writeQuestItems(Writer& w, const WorldData& d, const uint32_t* items, const uint16_t* counts, int n) {
    uint32_t k = 0;
    for (int i = 0; i < n; ++i) k += items[i] ? 1u : 0u;
    w.u32(k);
    for (int i = 0; i < n; ++i) {
        if (!items[i]) continue;
        const ItemTemplate* t = d.item(items[i]);
        w.u32(items[i]);
        w.u32(counts[i] ? counts[i] : 1);
        w.u32(t ? t->displayId : 0);
    }
}
}  // namespace

void OfflineSession::sendQuestDetails(uint64_t npc, const QuestDef& q) {
    Writer w;
    w.u64(npc);
    w.u32(q.id);
    w.cstr(questTitle(q));
    w.cstr(loc(LocSurface::Quest, q.id, LocField::Details, q.details));
    w.cstr(loc(LocSurface::Quest, q.id, LocField::Objectives, q.objectivesText));
    w.u32(0);   // auto finish
    writeQuestItems(w, *data_, q.choiceItem.data(), q.choiceCount.data(), 6);
    writeQuestItems(w, *data_, q.rewItem.data(), q.rewCount.data(), 4);
    w.u32(q.money > 0 ? (uint32_t)q.money : 0);
    w.u32(0);   // reward spell
    w.u32(0);   // emotes
    send(SMSG_QUESTGIVER_QUEST_DETAILS, w.b);
}

void OfflineSession::sendQuestRequestItems(uint64_t npc, const QuestDef& q, bool completable) {
    Writer w;
    w.u64(npc);
    w.u32(q.id);
    w.cstr(questTitle(q));
    {   // request, else reward/objectives; each in the chosen language when translated
        const std::string& request = loc(LocSurface::Quest, q.id, LocField::Request,
                                         loc(LocSurface::Quest, q.id, LocField::Completion, q.requestText));
        w.cstr(!request.empty() ? request
                                 : completable ? loc(LocSurface::Quest, q.id, LocField::Reward, q.rewardText)
                                               : loc(LocSurface::Quest, q.id, LocField::Objectives, q.objectivesText));
    }
    w.u32(0);   // emote delay
    w.u32(0);   // emote
    w.u32(0);   // close on cancel
    w.u32(q.money < 0 ? (uint32_t)(-q.money) : 0);
    writeQuestItems(w, *data_, q.reqItem.data(), q.reqItemCount.data(), 4);
    w.u32(completable ? 3u : 0u);   // all four set: "Continue" may be pressed
    w.u32(4);
    w.u32(8);
    w.u32(16);
    send(SMSG_QUESTGIVER_REQUEST_ITEMS, w.b);
}

void OfflineSession::sendQuestOfferReward(uint64_t npc, const QuestDef& q) {
    Writer w;
    w.u64(npc);
    w.u32(q.id);
    w.cstr(questTitle(q));
    {   const std::string& reward = loc(LocSurface::Quest, q.id, LocField::Reward,
                                        loc(LocSurface::Quest, q.id, LocField::Completion, q.rewardText));
        w.cstr(!reward.empty() ? reward : std::string("Well done, $N.")); }
    w.u32(0);   // auto finish
    w.u32(0);   // emotes
    writeQuestItems(w, *data_, q.choiceItem.data(), q.choiceCount.data(), 6);
    writeQuestItems(w, *data_, q.rewItem.data(), q.rewCount.data(), 4);
    w.u32(q.money > 0 ? (uint32_t)q.money : 0);
    w.u32(0);   // flags
    w.u32(0);   // reward spell
    send(SMSG_QUESTGIVER_OFFER_REWARD, w.b);
}

void OfflineSession::sendQuestQuery(uint32_t id) {
    const QuestDef* q = data_ ? data_->quest(id) : nullptr;
    if (!q) return;
    Writer w;
    w.u32(q->id);
    w.u32(2);            // method
    w.u32(q->level);
    w.u32(0);            // zone or sort
    w.u32(0);            // type
    w.u32(0); w.u32(0); w.u32(0); w.u32(0);   // reputation objective, opposite reputation
    w.u32(q->nextInChain);
    w.u32((uint32_t)q->money);
    w.u32(q->moneyMaxLevel);
    w.u32(0);            // reward spell
    w.u32(q->srcItem);
    w.u32(0);            // flags
    for (int i = 0; i < 4; ++i) { w.u32(q->rewItem[(size_t)i]); w.u32(q->rewItem[(size_t)i] ? std::max<uint16_t>(1, q->rewCount[(size_t)i]) : 0); }
    for (int i = 0; i < 6; ++i) { w.u32(q->choiceItem[(size_t)i]); w.u32(q->choiceItem[(size_t)i] ? std::max<uint16_t>(1, q->choiceCount[(size_t)i]) : 0); }
    w.u32(0); w.f32(0); w.f32(0); w.u32(0);   // point of interest
    w.cstr(questTitle(*q));
    w.cstr(loc(LocSurface::Quest, q->id, LocField::Objectives, q->objectivesText));
    w.cstr(loc(LocSurface::Quest, q->id, LocField::Details, q->details));
    w.cstr(loc(LocSurface::Quest, q->id, LocField::End, q->endText));
    for (int i = 0; i < 4; ++i) {
        w.u32(q->killEntry[(size_t)i]);
        w.u32(q->killCount[(size_t)i]);
        w.u32(q->reqItem[(size_t)i]);
        w.u32(q->reqItemCount[(size_t)i]);
    }
    for (int i = 0; i < 4; ++i)
        w.cstr(loc(LocSurface::Quest, q->id, (LocField)((uint8_t)LocField::Objective0 + i), q->objText[(size_t)i]));
    send(SMSG_QUEST_QUERY_RESPONSE, w.b);
}

void OfflineSession::handleQuestGiver(uint16_t op, const Bytes& data, uint32_t nowMs) {
    Reader r(data);
    if (!data_) return;
    auto invalid = [&](uint32_t why) {
        if (why == 255) { Writer w; send(SMSG_QUESTLOG_FULL, w.b); return; }
        Writer w;
        w.u32(why);
        send(SMSG_QUESTGIVER_QUEST_INVALID, w.b);
    };
    switch (op) {
        case CMSG_QUEST_QUERY: {
            const uint32_t id = r.u32();
            if (!r.bad) sendQuestQuery(id);
            return;
        }
        case CMSG_QUESTGIVER_STATUS_QUERY: {
            const uint64_t npc = r.u64();
            if (r.bad) return;
            const Entity* v = world_.entity(npc);
            uint32_t mark = 0;
            if (v && v->objType == 5) {   // WoWVita: a quest giver object (wanted posters ...)
                mark = world_.questMarkForObject(v->entry);   // parity audit Q1: grey ! / blue ? / low-level hiding, as for creatures
            } else if (v && v->alive()) {
                mark = world_.questMarkFor(v->entry, isInnkeeper(*v));
            }
            Writer w;
            w.u64(npc);
            w.u32(mark);
            send(SMSG_QUESTGIVER_STATUS, w.b);
            return;
        }
        case CMSG_QUESTGIVER_CANCEL:
            return;
        case CMSG_QUESTLOG_REMOVE_QUEST: {
            const uint8_t slot = r.u8();
            if (r.bad) return;
            const uint8_t before = world_.playerProfile().bagCount;
            uint32_t id = 0;
            for (const QuestLogEntry& le : world_.questLog()) if (le.slot == slot) id = le.id;
            if (world_.abandonQuest(slot)) {
                resendBag(std::max(before, world_.playerProfile().bagCount));   // parity audit Q4: a partial-stack cleanup changes no count
                sendQuestLog();
                saveSoon_ = true;
                if (trace) trace("quest abandoned: " + std::to_string(id));
            }
            return;
        }
        default:
            break;
    }
    const uint64_t npc = r.u64();
    const uint32_t id = r.u32();
    if (r.bad) return;
    // batch I: "This Item Begins a Quest" - the client asks the item in the bags (its guid) for its quest
    if ((npc & 0xFFFFFFFFFFFFF000ull) == 0x40002000ull && (op == CMSG_QUESTGIVER_QUERY_QUEST || op == CMSG_QUESTGIVER_ACCEPT_QUEST)) {
        const QuestDef* q = data_->quest(id);
        const int idx = (int)(npc & 0xFFF);
        const CharacterProfile& pr = world_.playerProfile();
        const ItemStats* is = idx < pr.bagCount ? data_->itemStat(pr.bag[(size_t)idx].entry) : nullptr;
        if (!q || !is || is->startQuest != id) return;
        if (op == CMSG_QUESTGIVER_QUERY_QUEST) {
            // parity audit Q4: a repeatable item-started quest can be read and re-taken after a turn-in
            if ((!world_.questInLog(id) || world_.questFailed(id)) &&
                (!world_.questDone(id) || (q->flags & kQuestRepeatable))) sendQuestDetails(npc, *q);
            return;
        }
        uint8_t why = 0;
        if (!world_.acceptQuest(id, nowMs, &why)) { invalid(why); return; }
        Writer w;
        send(SMSG_GOSSIP_COMPLETE, w.b);
        world_.questAccepted(id, 0, nowMs);
        sendQuestLog();
        saveSoon_ = true;
        if (trace) trace("quest accepted from an item: " + std::to_string(id) + " " + q->title);
        return;
    }
    bool inn = false;
    const Entity* v = questNpc(npc, &inn);
    const QuestDef* q = data_->quest(id);
    if (!v || !q) return;
    const bool isGo = v->objType == 5;
    const std::vector<uint32_t>& gl = isGo ? q->goGivers : q->givers;
    const std::vector<uint32_t>& el = isGo ? q->goEnders : q->enders;
    const bool gives = q->basics ? inn : std::find(gl.begin(), gl.end(), v->entry) != gl.end();
    const bool ends = q->basics ? inn : std::find(el.begin(), el.end(), v->entry) != el.end();
    switch (op) {
        case CMSG_QUESTGIVER_QUERY_QUEST:   // the details (or, for one in the log, how it stands)
            if (world_.questInLog(id) && ends) sendQuestRequestItems(npc, *q, world_.questComplete(id));
            else if (gives) sendQuestDetails(npc, *q);
            return;
        case CMSG_QUESTGIVER_ACCEPT_QUEST: {
            if (!gives) return;
            uint8_t why = 0;
            if (!world_.acceptQuest(id, nowMs, &why)) { invalid(why); return; }
            Writer w;
            send(SMSG_GOSSIP_COMPLETE, w.b);
            world_.questAccepted(id, npc, nowMs);   // batch B: quest_start_scripts, an escort sets out
            sendQuestLog();
            saveSoon_ = true;
            if (q->basics == 1 && world_.botCount()) basicsEvent(1, nowMs);   // already has one
            if (trace) trace("quest accepted: " + std::to_string(id) + " " + q->title);
            return;
        }
        case CMSG_QUESTGIVER_COMPLETE_QUEST:   // "Complete" in the giver's list: what it wants, or the reward
            if (!ends || !world_.questInLog(id)) return;
            world_.refreshQuestItems();
            if (world_.questComplete(id) && !q->reqItem[0] && !q->reqItem[1] && !q->reqItem[2] && !q->reqItem[3] && q->money >= 0)
                sendQuestOfferReward(npc, *q);
            else
                sendQuestRequestItems(npc, *q, world_.questComplete(id));
            return;
        case CMSG_QUESTGIVER_REQUEST_REWARD:
            if (!ends || !world_.questInLog(id)) return;
            world_.refreshQuestItems();
            if (world_.questComplete(id)) sendQuestOfferReward(npc, *q);
            else sendQuestRequestItems(npc, *q, false);
            return;
        case CMSG_QUESTGIVER_CHOOSE_REWARD: {
            const uint32_t choice = r.u32();
            if (r.bad || !ends) return;
            const uint8_t before = world_.playerProfile().bagCount;
            uint32_t xp = 0, money = 0;
            const int why = world_.turnInQuest(id, choice, nowMs, &xp, &money);
            if (why) { invalid((uint32_t)why); return; }
            world_.questRewarded(id, npc, nowMs);   // batch B: quest_end_scripts
            Writer w;
            w.u32(id);
            w.u32(0x03);
            w.u32(xp);
            w.u32(money);
            w.u32(0);
            send(SMSG_QUESTGIVER_QUEST_COMPLETE, w.b);
            resendBag(std::max(before, world_.playerProfile().bagCount));
            sendQuestLog();
            saveSoon_ = true;
            if (trace) trace("quest done: " + std::to_string(id) + " " + q->title + " xp " + std::to_string(xp));
            // the next in its chain from the same NPC: its window right away (the original does the same)
            if (const QuestDef* next = q->nextInChain ? data_->quest(q->nextInChain) : nullptr) {
                const std::vector<uint32_t>& ng = isGo ? next->goGivers : next->givers;
                const bool nextHere = next->basics ? inn : std::find(ng.begin(), ng.end(), v->entry) != ng.end();
                if (nextHere && world_.questBlock(*next) == World::QuestOk) sendQuestDetails(npc, *next);
            }
            return;
        }
        default:
            return;
    }
}

// ---------------------------------------------------------------- WoWVita: The Basics (Microbot's companion quests)
// Microbot: "The Basics I-IV" from the companion NPCs in city inns; you lead up to four companions at level 14 once they
// are done. Single player: real quests (kBasicsQuest + 1..4, offline_data.cpp) that any innkeeper gives and takes; their
// objectives are markers this file counts (basicsEvent).
std::string OfflineSession::money(uint32_t c) {
    std::string out;
    if (c >= 10000) out += std::to_string(c / 10000) + "g";
    if (c % 10000 >= 100) out += (out.empty() ? "" : " ") + std::to_string(c % 10000 / 100) + "s";
    if (c % 100 || out.empty()) out += (out.empty() ? "" : " ") + std::to_string(c % 100) + "c";
    return out;
}

bool OfflineSession::playerHorde() const {
    const uint8_t r = world_.playerProfile().race;
    return r == 2 || r == 5 || r == 6 || r == 8;
}

bool OfflineSession::nearInnkeeper() const {
    const Entity* p = world_.player();
    if (!p) return false;
    for (int i = 0; i < kMaxEntities; ++i) {
        const Entity* e = world_.byIndex(i);
        if (e && e->used && e->alive() && isInnkeeper(*e) && std::hypot(e->x - p->x, e->y - p->y) < 15.0f) return true;
    }
    return false;
}

int OfflineSession::basicsDone() const {
    int n = 0;
    for (uint32_t id = kBasicsQuest + 1; id <= kBasicsQuest + 4; ++id) n += world_.questDone(id) ? 1 : 0;
    return n;
}

int OfflineSession::companionCap() const {
    if (partyEnabled_) return kMaxParty;   // "Start with 4" on: the old single-player party, no Basics limit
    return std::max(1, std::min(kMaxParty, basicsDone()));
}

std::string OfflineSession::companionStatus() const {
    const Entity* p = world_.player();
    std::string out = "Party: " + std::to_string(world_.botCount()) + " of " + std::to_string(companionCap());
    if (world_.botCount() < kMaxParty)
        out += "; next hire " + money(companionHireCost(world_.botCount(), p ? p->level : 1));
    for (const QuestLogEntry& e : world_.questLog()) {
        const QuestDef* q = data_ ? data_->quest(e.id) : nullptr;
        if (!q || !q->basics) continue;
        out += ". " + questTitle(*q) + ": ";
        if (e.complete) return out + "done - return to an innkeeper.";
        bool first = true;
        for (int k = 0; k < 4; ++k)
            if (q->killCount[(size_t)k]) {
                out += (first ? "" : ", ") +
                       loc(LocSurface::Quest, q->id, (LocField)((uint8_t)LocField::Objective0 + k), q->objText[(size_t)k]) + " " + std::to_string(std::min<int>(e.kills[k], q->killCount[(size_t)k])) +
                       "/" + std::to_string(q->killCount[(size_t)k]);
                first = false;
            }
        return out;
    }
    const int done = basicsDone();
    if (done >= 4) return out + ". The Basics: all done.";
    const QuestDef* next = data_ ? data_->quest(kBasicsQuest + 1 + (uint32_t)done) : nullptr;
    if (!next) return out + ".";
    out += ". Next: " + questTitle(*next);
    out += p && p->level < next->minLevel ? " at level " + std::to_string(next->minLevel) : " from an innkeeper";
    return out + ".";
}

// what: 1 hired, 2 an order, 3 a focus mark, 4 a kill by the party
void OfflineSession::basicsEvent(int what, uint32_t nowMs) {
    (void)nowMs;
    for (const QuestLogEntry& e : world_.questLog()) {
        const QuestDef* q = data_ ? data_->quest(e.id) : nullptr;
        if (!q || !q->basics || e.complete) continue;
        const int n = q->basics;
        const int party = world_.botCount();
        if (n == 1 && what == 1) world_.setQuestCounter(e.id, 0, 1);
        else if ((n == 2 && what == 2) || (n == 3 && what == 3)) world_.setQuestCounter(e.id, 0, 1);
        else if (what == 4 && (n == 2 || n == 3) && e.kills[0] >= 1 && party >= n - 1)
            world_.setQuestCounter(e.id, 1, (uint16_t)(e.kills[1] + 1));
        else if (what == 4 && n == 4 && party >= 3) world_.setQuestCounter(e.id, 0, (uint16_t)(e.kills[0] + 1));
        else return;
        saveSoon_ = true;
        if (trace) trace("companion basics: " + companionStatus());
        return;
    }
}

bool OfflineSession::isInnkeeper(const Entity& e) const {
    if (e.objType != 3) return false;
    if (e.npcFlags & 0x80u) return true;   // UNIT_NPC_FLAG_INNKEEPER (1.12)
    const CreatureTemplate* t = data_ ? data_->creature(e.entry) : nullptr;
    return t && (t->subname == "Innkeeper" || t->name.rfind("Innkeeper ", 0) == 0);
}

// WoWVita: an innkeeper hires out companions (as on Microbot WoW). Pages: 0 the greeting, 2 the classes,
// 100 + class that class's roles, 3 dismiss. Options: 1 goods, 2 hire, 3 dismiss, 4 who, 100 + class, 1000 + class * 10 + role,
// 2000 + slot; 0 = back to the greeting.

// Settlement recruitment uses local service NPCs' racial factions, not the player's race.
static uint8_t recruitmentRace(const WorldData& data, uint32_t faction, uint64_t display) {
    if (const auto* t = data.factionTpl(faction)) {
        switch (t->faction) {
            case 72: return 1; case 76: return 2; case 47: return 3; case 69: return 4;
            case 68: return 5; case 81: return 6; case 54: return 7; case 530: return 8;
        }
    }
    for (uint8_t r = 1; r <= 8; ++r)
        if (display == nativeDisplayOf(r, 0) || display == nativeDisplayOf(r, 1)) return r;
    return 0;
}

static uint16_t recruitmentPool(const WorldData* data, const Entity* inn, uint32_t map, bool horde) {
    if (!data || !inn) return 0;
    uint16_t pool = 0;
    auto add = [&](uint8_t race) {
        if (race && companionRaceFits(race, 1, horde)) pool |= uint16_t(1u << race);
    };
    // Verified world-pack innkeeper entries. Settlement population takes
    // precedence over the innkeeper's personal or reputation faction.
    if (map == 0) {
        switch (inn->entry) {
            case 5111: add(3); add(7); return pool; // Ironforge
            case 14731: add(8); return pool; // Revantusk
            case 7744: add(3); return pool; // Aerie Peak
            case 6807: case 16256: add(1); return pool; // Booty Bay, Light's Hope
        }
    } else if (map == 1) {
        switch (inn->entry) {
            case 3934: add(2); add(6); add(8); return pool; // Crossroads
            case 11106: add(8); return pool; // Shadowprey
            case 6747: case 7737: add(6); return pool; // Taurajo, Mojache
            case 6272: case 7733: add(1); return pool; // Theramore, Gadgetzan
            case 6791: add(2); return pool; // Ratchet
            case 11118: add(3); return pool; // Everlook
            case 15174: add(4); return pool; // Cenarion Hold
        }
    }
    add(recruitmentRace(*data, inn->faction, inn->displayId));
    return pool;
}

static uint16_t recruitmentClassPool(uint16_t pool, uint8_t cls, bool horde) {
    if (!cls || cls > 11) return 0;
    uint16_t result = 0;
    for (uint8_t r = 1; r <= 8; ++r)
        if ((pool & (1u << r)) && companionRaceFits(r, cls, horde)) result |= uint16_t(1u << r);
    return result;
}

// Shared selection implementation; tests supply a deterministic generator.
static uint8_t selectRecruitmentRace(uint16_t eligible, std::mt19937& rng) {
    uint8_t choices[8]; unsigned n = 0;
    for (uint8_t r = 1; r <= 8; ++r) if (eligible & (1u << r)) choices[n++] = r;
    return n ? choices[std::uniform_int_distribution<unsigned>(0, n - 1)(rng)] : 0;
}

uint16_t recruitmentPoolForTest(const WorldData& data, const Entity& inn, uint32_t map, bool horde, uint8_t cls) {
    return recruitmentClassPool(recruitmentPool(&data, &inn, map, horde), cls, horde);
}
uint8_t recruitmentDrawForTest(uint16_t pool, std::mt19937& rng) {
    return selectRecruitmentRace(pool, rng);
}

void OfflineSession::sendInnkeeperMenu(uint64_t npc, uint32_t page) {
    struct Opt { uint32_t index; uint8_t icon; std::string text; };
    std::vector<Opt> opts;
    uint32_t text = kInnText;
    const Entity* v = world_.entity(npc);
    const uint16_t pool = recruitmentPool(data_, v, world_.currentMap(), playerHorde());
    if (page == 0) {
        if (world_.useSpellEngine()) opts.push_back({5, 5, "Make this inn your home."});   // WoWVita step 5 (GOSSIP_OPTION_INNKEEPER)
        if (v && (v->npcFlags & 0x4u)) opts.push_back({1, 1, "Let me browse your goods."});
        if (pool && world_.botCount() < kMaxParty) opts.push_back({2, 0, "I'd like to hire a companion."});
        if (world_.botCount()) {
            opts.push_back({3, 0, "I want to dismiss a companion."});
            opts.push_back({4, 0, "Who travels with me?"});
        }
    } else if (page == 2) {
        text = kInnText + 1;
        static const uint8_t kOrder[9] = {1, 2, 3, 4, 5, 7, 8, 9, 11};
        for (uint8_t c : kOrder) {
            if (!recruitmentClassPool(pool, c, playerHorde())) continue;
            std::string n = companionClassName(c);
            n[0] = (char)(n[0] - 'a' + 'A');
            opts.push_back({100u + c, 0, "A " + n + "."});
        }
        opts.push_back({0, 0, "< Back"});
    } else if (page >= 100 && page < 200) {
        text = kInnText + 1;
        const uint8_t c = (uint8_t)(page - 100);
        static const struct { Role r; const char* t; } kRoles[4] = {{Role::Tank, "To protect us (tank)."},
            {Role::Healer, "To heal us (healer)."}, {Role::Dps, "To fight up close (melee damage)."},
            {Role::Caster, "To fight from range (ranged damage)."}};
        const Entity* me = world_.player();
        const std::string fee = " - " + money(companionHireCost(world_.botCount(), me ? me->level : 1));
        for (const auto& r : kRoles)
            if (recruitmentClassPool(pool, c, playerHorde()) && companionCanFill(c, r.r)) opts.push_back({1000u + c * 10u + (uint32_t)r.r, 0, r.t + fee});
        opts.push_back({2, 0, "< Back"});
    } else if (page == 3) {
        text = kInnText + 2;
        for (int i = 0; i < kMaxParty; ++i)
            if (world_.bot(i)) opts.push_back({2000u + (uint32_t)i, 0, companionLine(i)});
        opts.push_back({0, 0, "< Back"});
    }
    Writer w;
    w.u64(npc);
    w.u32(text);
    w.u32((uint32_t)opts.size());
    for (const Opt& o : opts) { w.u32(o.index); w.u8(o.icon); w.u8(0); w.cstr(o.text); }
    if (page == 0 && v) writeGossipQuests(w, *v, true);   // The Basics (and the innkeeper's own quests)
    else w.u32(0);
    send(SMSG_GOSSIP_MESSAGE, w.b);
    if (trace) trace("innkeeper menu page " + std::to_string(page) + ": " + std::to_string(opts.size()) + " options");
}

void OfflineSession::sendPartyList() {
    Writer w;
    const bool raid = world_.groupCount() > world_.botCount();   // batch H: raid allies with us - a raid group
    w.u8(raid ? 1 : 0);
    w.u8(0);       // our subgroup / assistant
    w.u32((uint32_t)world_.groupCount());   // WoWVita: the companions in the world (hired / dismissed ones come and go)
    for (int i = 0; i < kMaxGroup; ++i) {
        const Entity* e = world_.bot(i);
        if (!e) continue;
        const CharacterProfile& b = world_.botProfile(i);
        w.cstr(b.name);
        w.u64(b.guid);
        w.u8(1);   // online
        w.u8((uint8_t)world_.subgroupOf(*e));
    }
    w.u64(playerGuid_);   // we are the leader
    w.u8(0);               // loot method: free for all
    w.u64(0);
    w.u8(0);
    w.u8(0);               // difficulty (1.11+)
    send(SMSG_GROUP_LIST, w.b);
}

void OfflineSession::sendPartyStats() {
    for (int i = 0; i < kMaxGroup; ++i) {
        const Entity* b = world_.bot(i);
        if (!b) continue;
        Writer w;
        w.packedGuid(b->guid);
        w.u32(0xFF);   // status, hp, max hp, power type, power, max power, level, zone
        w.u8(b->alive() ? 1 : (b->dead ? 4 : 1));
        w.u16((uint16_t)std::max<int32_t>(0, b->hp));
        w.u16((uint16_t)b->maxHp);
        w.u8(b->powerType);
        w.u16((uint16_t)std::max<int32_t>(0, b->power));
        w.u16((uint16_t)b->maxPower);
        w.u16(b->level);
        w.u16((uint16_t)(data_ ? data_->zoneId : 0));
        send(SMSG_PARTY_MEMBER_STATS_FULL, w.b);
    }
}

void OfflineSession::sendCreatureQuery(uint32_t entry) {
    const CreatureTemplate* t = data_ ? data_->creature(entry) : nullptr;
    Writer w;
    if (!t) { w.u32(entry | 0x80000000u); send(SMSG_CREATURE_QUERY_RESPONSE, w.b); return; }
    w.u32(entry);
    w.cstr(loc(LocSurface::Creature, entry, LocField::Name, t->name));
    w.cstr(""); w.cstr(""); w.cstr("");
    w.cstr(isTransmogTemplate(t) ? std::string("Transmogrifier")
                                  : loc(LocSurface::Creature, entry, LocField::Subname, t->subname));
    {   // type flags (parity pass: herb / mine / tameable for the client's verbs), the beast family
        uint32_t tf = 0;
        if (auto it = data_->skinning.find(entry); it != data_->skinning.end()) tf = it->second.typeFlags;
        const CreatureExtra* x = data_->extraOf(entry);
        // P1: the client's tameable verb matches the server's rule (Beast + family + static tameable flag)
        if (x && x->family && t->creatureType == 1 &&
            (data_->staticFlags.empty() || (data_->staticFlags1(entry) & 0x10u))) tf |= 0x1;
        w.u32(tf);
        w.u32(t->creatureType);
        w.u32(x ? x->family : 0);
    }
    w.u32(t->rank);
    w.u32(0);                    // pet display
    w.u32(0);                    // pet level
    w.u32(t->displayId);
    w.u8(0); w.u8(0);
    send(SMSG_CREATURE_QUERY_RESPONSE, w.b);
}

void OfflineSession::sendPlayerName(uint64_t guid) {
    std::string name;
    uint32_t race = 1, gender = 0, cls = 1;
    if (guid == playerGuid_) {
        name = world_.playerProfile().name;
        race = world_.playerProfile().race;
        gender = world_.playerProfile().gender;
        cls = world_.playerProfile().cls;
    } else if (guid >= kRosterGuid && guid < kRosterGuid + 4 && save_.roster[(size_t)(guid - kRosterGuid)].used) {   // WoWVita step 7: a letter's sender
        const CharacterProfile& rp = save_.roster[(size_t)(guid - kRosterGuid)];
        name = rp.name; race = rp.race; gender = rp.gender; cls = rp.cls;
    } else {
        for (int i = 0; i < kMaxGroup; ++i)
            if (world_.botProfile(i).guid == guid) {
                name = world_.botProfile(i).name;
                race = world_.botProfile(i).race;
                gender = world_.botProfile(i).gender;
                cls = world_.botProfile(i).cls;
            }
    }
    if (name.empty()) return;
    Writer w;
    w.u64(guid);
    w.cstr(name);
    w.cstr("");       // realm
    w.u32(race);
    w.u32(gender);
    w.u32(cls);
    send(SMSG_NAME_QUERY_RESPONSE, w.b);
}

void OfflineSession::sendItemQuery(uint32_t entry) {
    Writer w;
    const ItemTemplate* t = data_ ? data_->item(entry) : nullptr;
    if (!t) { w.u32(entry | 0x80000000u); send(SMSG_ITEM_QUERY_SINGLE_RESPONSE, w.b); return; }
    static const ItemStats kNone;
    const ItemStats* st = data_ ? data_->itemStat(entry) : nullptr;   // the pack's stats, spells, bonding, flags ...
    const ItemStats& s = st ? *st : kNone;
    w.u32(entry);
    w.u32(t->cls);
    w.u32(t->subclass);
    w.cstr(loc(LocSurface::Item, entry, LocField::Name, t->name));
    w.cstr(""); w.cstr(""); w.cstr("");
    w.u32(t->displayId);
    w.u32(t->quality);
    w.u32(s.flags);
    w.u32(t->buyPrice);
    w.u32(t->sellPrice);
    w.u32(t->inventoryType);
    w.u32(s.allowableClass ? s.allowableClass : 0xFFFFFFFFu);   // allowable class / race
    w.u32(s.allowableRace ? s.allowableRace : 0xFFFFFFFFu);
    w.u32(t->itemLevel);
    w.u32(t->requiredLevel);
    w.u32(s.requiredSkill); w.u32(s.requiredSkillRank);
    {   // required spell, honor rank, city rank, rep faction, rep rank (the tooltip's red lines)
        uint32_t reqSpell = 0, honor = 0, city = 0, repFaction = 0, repRank = 0;
        if (data_) {
            if (auto it = data_->itemReqSpell.find(entry); it != data_->itemReqSpell.end()) reqSpell = it->second;
            if (auto it = data_->itemRank.find(entry); it != data_->itemRank.end()) { honor = it->second.honor; city = it->second.city; }
            if (auto it = data_->itemRep.find(entry); it != data_->itemRep.end()) { repFaction = it->second.faction; repRank = it->second.rank; }
        }
        w.u32(reqSpell); w.u32(honor); w.u32(city); w.u32(repFaction); w.u32(repRank);
    }
    w.u32(0);                 // max count
    w.u32(t->maxStack);
    w.u32(s.containerSlots);
    for (int i = 0; i < 10; ++i) { w.u32(s.statType[i]); w.u32((uint32_t)s.statValue[i]); }
    for (int i = 0; i < 5; ++i) {
        const bool have = st != nullptr;
        w.f32(have ? s.dmgMin[i] : (i == 0 ? t->dmgMin : 0.0f));
        w.f32(have ? s.dmgMax[i] : (i == 0 ? t->dmgMax : 0.0f));
        w.u32(have ? s.dmgType[i] : 0);   // damage school
    }
    w.u32(t->armor);
    for (int i = 0; i < 6; ++i) w.u32((uint32_t)s.resist[i]);   // holy, fire, nature, frost, shadow, arcane
    w.u32(t->delayMs);
    w.u32(s.ammoType);
    w.f32(s.rangeMod);
    for (int i = 0; i < 5; ++i) {
        const ItemSpell& sp = s.spells[i];
        w.u32(sp.spell); w.u32(sp.trigger); w.u32((uint32_t)sp.charges);
        w.u32((uint32_t)sp.cooldown); w.u32(sp.category); w.u32((uint32_t)sp.categoryCooldown);
    }
    w.u32(s.bonding);
    w.cstr(loc(LocSurface::Item, entry, LocField::Description, t->description));
    w.u32(s.pageText); w.u32(0); w.u32(0);   // page text, language, page material
    w.u32(s.startQuest);
    w.u32(s.lockId);
    w.u32(0); w.u32(s.sheath); w.u32(0); w.u32(s.block); w.u32(s.setId);   // material, sheath, random property, block, item set
    w.u32(world_.maxDurability(t->entry));  // max durability
    send(SMSG_ITEM_QUERY_SINGLE_RESPONSE, w.b);
}

void OfflineSession::sendSpellStart(const Entity& caster, uint32_t spell, uint64_t target, uint32_t castMs, uint8_t school) {
    (void)school;
    Writer w;
    w.packedGuid(0);
    w.packedGuid(caster.guid);
    w.u32(spell);
    w.u16(0);            // cast flags
    w.u32(castMs);
    if (target && target != caster.guid) {
        w.u16(0x0002);   // TARGET_FLAG_UNIT
        w.packedGuid(target);
    } else {
        w.u16(0);
    }
    send(SMSG_SPELL_START, w.b);
}

void OfflineSession::sendSpellGo(const Entity& caster, uint32_t spell, uint64_t target, uint8_t school, bool triggered) {
    (void)school;
    Writer w;
    w.packedGuid(0);
    w.packedGuid(caster.guid);
    w.u32(spell);
    w.u16(triggered ? 0x0001 : 0);   // cast flags: CAST_FLAG_TRIGGERED
    if (target && target != caster.guid) {
        w.u8(1);
        w.u64(target);
        w.u8(0);         // misses
        w.u16(0x0002);
        w.packedGuid(target);
    } else {
        w.u8(0);
        w.u8(0);
        w.u16(0);
    }
    send(SMSG_SPELL_GO, w.b);
}

void OfflineSession::sendCastFailed(const Entity& caster, uint32_t spell, uint8_t reason) {
    // Translate the simulation's internal reason into 1.12 SpellCastResult codes the client knows.
    uint8_t out = 0;
    switch (reason) {
        case 1: out = 31; break;   // busy / another spell in progress
        case 2: out = 26; break;   // global cooldown: not ready
        case 3: out = 26; break;   // cooldown: not ready
        case 4: out = 77; break;   // not enough power
        case 5: case 6: case 8: case 10: out = 10; break;   // bad targets
        case 7: out = 4; break;    // out of range
        default: out = 0; break;   // generic failure
    }
    if (reason == 35) {   // interrupted
        Writer f;
        f.u64(caster.guid);
        f.u32(spell);
        f.u8(35);
        send(SMSG_SPELL_FAILURE, f.b);
        return;
    }
    Writer w;
    w.u32(spell);
    w.u8(2);        // failed
    w.u8(out);
    send(SMSG_CAST_FAILED, w.b);
}

// ---------------------------------------------------------------- WoWVita step 2: the spell engine on the wire
namespace {
// equipment slot of an inventory type (vMaNGOS Player::FindEquipSlot, first free slot)
int kitSlotFor(uint32_t inv) {
    switch (inv) {
        case 1: return 0; case 2: return 1; case 3: return 2; case 4: return 3; case 5: case 20: return 4;
        case 6: return 5; case 7: return 6; case 8: return 7; case 9: return 8; case 10: return 9; case 11: return 10;
        case 12: return 12; case 13: case 17: case 21: return 15; case 14: case 22: case 23: return 16;
        case 15: case 25: case 26: case 28: return 17; case 16: return 14; case 19: return 18;
        default: return -1;
    }
}
uint32_t fbits(float v) { uint32_t b; std::memcpy(&b, &v, 4); return b; }
}  // namespace

// The new character's spells, gear and action bar from playercreateinfo (the pack's PCRE section).
void OfflineSession::startingKit(CharacterProfile& p, std::vector<uint32_t>& book, std::vector<uint32_t>& bar) const {
    book.clear();
    bar.assign(120, 0);
    if (!data_) return;
    const uint32_t key = ((uint32_t)p.race << 8) | p.cls;
    if (auto it = data_->createSpells.find(key); it != data_->createSpells.end())
        for (uint32_t s : it->second)
            if (data_->spellInfo(s) && std::find(book.begin(), book.end(), s) == book.end()) book.push_back(s);
    if (auto it = data_->createActions.find(key); it != data_->createActions.end())
        for (const CreateAction& a : it->second)
            if (a.button < 120) bar[a.button] = a.action | ((uint32_t)a.type << 24);
    if (auto it = data_->createItems.find(key); it != data_->createItems.end()) {
        for (uint32_t& e : p.equipment) e = 0;
        p.bagCount = 0;
        for (const CreateItem& ci : it->second) {
            const ItemTemplate* t = data_->item(ci.item);
            if (!t) continue;
            int slot = kitSlotFor(t->inventoryType);
            if (slot == 10 && p.equipment[10]) slot = 11;   // the second ring / trinket slot
            if (slot == 12 && p.equipment[12]) slot = 13;
            if (slot >= 0 && !p.equipment[(size_t)slot]) { p.equipment[(size_t)slot] = ci.item; continue; }
            if (p.bagCount < 16) {
                p.bag[p.bagCount].entry = ci.item;
                p.bag[p.bagCount].count = std::max<uint8_t>(1, ci.amount);
                p.bag[p.bagCount].slot = p.bagCount;
                ++p.bagCount;
            }
        }
    }
    {   // every new character starts with a hearthstone (vanilla playercreateinfo gives it to all races)
        constexpr uint32_t kHearthstone = 6948;
        bool have = false;
        for (uint32_t e : p.equipment) have = have || e == kHearthstone;
        for (uint8_t i = 0; i < p.bagCount && i < 20; ++i) have = have || p.bag[i].entry == kHearthstone;
        if (!have && p.bagCount < 20 && data_->item(kHearthstone)) {
            p.bag[p.bagCount].entry = kHearthstone;
            p.bag[p.bagCount].count = 1;
            p.bag[p.bagCount].slot = p.bagCount;
            ++p.bagCount;
        }
    }
    if (auto it = data_->createInfo.find(key); it != data_->createInfo.end() && it->second.known && data_->hasMap(it->second.map)) {
        p.x = it->second.x; p.y = it->second.y; p.z = it->second.z; p.o = it->second.o;
        p.zoneId = it->second.zone;
        p.mapId = it->second.map;   // WoWVita: Kalimdor's races start in Kalimdor when the pack has it
    }
}

void OfflineSession::setupEngineCharacter(int active) {
    if (!world_.useSpellEngine() || active < 0 || active >= 4) return;
    std::vector<uint32_t>& book = save_.rosterBook[(size_t)active];
    std::vector<uint32_t>& bar = save_.rosterBar[(size_t)active];
    if (book.empty()) {   // a character from before the engine: its class's starting spells (gear and place stay)
        CharacterProfile tmp = save_.player;
        std::vector<uint32_t> b2;
        startingKit(tmp, book, b2);
        if (bar.empty()) bar = b2;
        for (uint8_t i = 0; i < save_.player.spellCount; ++i)   // keep what the old book had, when the pack knows it
            if (data_->spellInfo(save_.player.spells[i]) && std::find(book.begin(), book.end(), save_.player.spells[i]) == book.end())
                book.push_back(save_.player.spells[i]);
    }
    if (bar.size() != 120) bar.resize(120, 0);
    actionBar_ = bar;
    world_.setSpellBook(book);
    world_.setSkills(save_.rosterSkills[(size_t)active]);   // WoWVita step 3 (the book adds what is missing)
    world_.talentResets = save_.rosterTalentResets[(size_t)active];
    world_.talentResetDay = save_.rosterTalentResetDay[(size_t)active];
    world_.today = (uint32_t)std::max<int64_t>(0, ((int64_t)std::time(nullptr) - 1577836800) / 86400);   // days since 2020
    // WoWVita step 5: flight paths known (a new or older character: its race's first one) and the hearthstone's bind point
    world_.taxiMask = save_.rosterTaxi[(size_t)active];
    pendingFlight_ = save_.rosterFlight[(size_t)active];   // batch K: taken up again once in the world
    pendingFlightAt_ = 0;   // (set at the first update)
    {
        bool any = false;
        for (uint32_t m : world_.taxiMask) any = any || m;
        if (!any) world_.initTaxiNodes();
        const auto& b = save_.rosterBind[(size_t)active];
        world_.mark = World::BindPoint();
        if (const auto& m = save_.rosterMark[(size_t)active]; m.map != 0xFFFFFFFFu && data_ && data_->hasMap(m.map)) {
            world_.mark.map = m.map; world_.mark.zone = m.zone; world_.mark.x = m.x; world_.mark.y = m.y; world_.mark.z = m.z; world_.mark.set = true;
        }
        world_.bind = World::BindPoint();
        if (b.map != 0xFFFFFFFFu) {
            world_.bind.map = b.map; world_.bind.zone = b.zone; world_.bind.x = b.x; world_.bind.y = b.y; world_.bind.z = b.z;
            world_.bind.set = true;
        } else {   // vMaNGOS: the first home is where the race starts (playercreateinfo)
            const uint32_t key = ((uint32_t)save_.player.race << 8) | save_.player.cls;
            auto it = data_->createInfo.find(key);
            if (it != data_->createInfo.end() && it->second.known) {
                world_.bind.map = it->second.map; world_.bind.zone = it->second.zone;
                world_.bind.x = it->second.x; world_.bind.y = it->second.y; world_.bind.z = it->second.z;
                world_.bind.set = true;
            }
        }
    }
    // save 42: the scripts' saved variables back into the world (an older save: none, all zero)
    world_.savedVariables_.clear();
    for (const auto& [index, value] : save_.savedVariables) world_.savedVariables_[index] = value;
    world_.pendingGoState_ = save_.goState;   // save 47: used objects, applied as their map's objects are built
    if (!world_.pendingGoState_.empty() && world_.goCellsFor_) {   // (the objects were built before the load: build them again with the saved state)
        for (Entity& e : world_.goPool_) e = Entity();
        world_.goCellsFor_ = nullptr;
    }
    // WoWVita step 7: reputation (a new or older character: ReputationMgr::Initialize; then the saved standings)
    world_.initReputation();
    if (save_.rosterRepSet[(size_t)active])
        for (int i = 0; i < kRepListMax; ++i) {
            const auto& r = save_.rosterRep[(size_t)active][(size_t)i];
            World::RepState& s = world_.rep[(size_t)i];
            if (!(r.flags & 0x80) || !s.known) continue;
            s.standing = r.standing;
            s.flags = r.flags & 0x7F;
        }
    {   // save 23: its buffs and cooldowns (initPlayerFromTables puts them on once the gear and passives are in)
        const int64_t unixNow = (int64_t)std::time(nullptr);
        const int64_t away = save_.player.logoutTime > 0 ? std::max<int64_t>(0, unixNow - save_.player.logoutTime) : 0;
        world_.setPendingRestore(save_.rosterAuras[(size_t)active], save_.rosterCooldowns[(size_t)active], away, unixNow);
    }
    if (Entity* p = world_.player()) world_.initPlayerFromTables(*p);
    rootSent_ = false;
    speedSent_ = 7.0f; swimSent_ = 4.722222f; backSent_ = 4.5f;
    displaySent_ = 0;
    formSent_ = 0;
    powerTypeSent_ = 0xFF;
    talentPointsSent_ = 0xFFFFFFFF;
    skillSlotsSent_ = 0;
    nextTalentCheck_ = 0;
}

void OfflineSession::sendSpellBook() {
    Writer w;
    w.u8(0);
    if (world_.useSpellEngine()) {
        const std::vector<uint32_t>& book = world_.spellBook();
        const uint16_t n = (uint16_t)std::min<size_t>(book.size(), 1000);
        w.u16(n);
        for (uint16_t i = 0; i < n; ++i) { w.u16((uint16_t)book[i]); w.u16(0); }
        // the cooldowns still running (a relog keeps them)
        const Entity* p = world_.player();
        const UnitSpellState* st = p ? world_.spellStateIf(*p) : nullptr;
        std::vector<std::pair<uint32_t, uint32_t>> cds;
        if (st)
            for (const auto& c : st->cooldownEnd)
                if (c.second > world_.nowMs() && c.second != 0xFFFFFFFFu) cds.push_back({c.first, c.second - world_.nowMs()});   // (an "on event" hold is not sent)
        w.u16((uint16_t)std::min<size_t>(cds.size(), 200));
        for (size_t i = 0; i < cds.size() && i < 200; ++i) {
            w.u16((uint16_t)cds[i].first);
            w.u16(0);          // item
            w.u16(0);          // category
            w.u32(cds[i].second);
            w.u32(0);
        }
    } else {
        const CharacterProfile& pr = world_.playerProfile();
        w.u16(pr.spellCount);
        for (uint8_t i = 0; i < pr.spellCount; ++i) { w.u16((uint16_t)pr.spells[i]); w.u16(i); }
        w.u16(0);
    }
    send(SMSG_INITIAL_SPELLS, w.b);
}

void OfflineSession::sendActionBar() {
    Writer w;
    if (world_.useSpellEngine() && actionBar_.size() == 120) {
        for (uint32_t b : actionBar_) w.u32(b);
    } else {
        uint32_t bar[120] = {0};
        bar[0] = 6603;
        const CharacterProfile& pr = world_.playerProfile();
        for (uint8_t i = 0; i < pr.spellCount && i + 1 < 120; ++i)
            if (pr.spells[i] != 6603) bar[i + 1] = pr.spells[i];
        for (int i = 0; i < 120; ++i) w.u32(bar[i]);
    }
    send(SMSG_ACTION_BUTTONS, w.b);
}

void OfflineSession::sendEngineCastResult(uint32_t spell, uint8_t code) {
    if (code == 23 && data_)   // DONT_REPORT from a full pack: vMaNGOS sends the equip error itself ("Inventory is full")
        if (const SpellInfo* s = data_->spellInfo(spell))
            for (int k = 0; k < 3; ++k)
                if (s->effect[k] == 24 && s->itemType[k]) { equipError(50); break; }
    if (code == 35) {   // interrupted
        Writer f;
        f.u64(playerGuid_);
        f.u32(spell);
        f.u8(35);
        send(SMSG_SPELL_FAILURE, f.b);
    }
    Writer w;
    w.u32(spell);
    w.u8(2);
    w.u8(code == 255 ? 0 : code);   // (255: SPELL_FAILED_AFFECTING_COMBAT, which is 0)
    send(SMSG_CAST_FAILED, w.b);
}

// Every tick: the fields of units whose auras changed (UNIT_FIELD_AURA*, the time left of the player's own), the
// player's stats (STAT0.., resistances, attack power, damage, crit / dodge / parry), its form, display and power type,
// and roots / speed changes.
void OfflineSession::engineFields(uint32_t nowMs) {
    (void)nowMs;
    if (!world_.useSpellEngine()) return;
    Entity* p = world_.player();
    for (auto& kv : world_.spellStates()) {
        UnitSpellState& st = kv.second;
        if (!st.auraFieldsDirty) continue;
        st.auraFieldsDirty = false;
        Entity* e = world_.entity(kv.first);
        if (!e || !e->used) continue;
        // slots: buffs 0..31, debuffs 32..47 (the passives and hidden ones take none)
        uint32_t spellAt[48] = {}, flagsW[6] = {}, levelsW[12] = {}, appsW[12] = {};
        bool used[48] = {};
        for (int i = 0; i < st.auraCount; ++i) {
            EAura& a = st.auras[i];
            const SpellInfo* s = data_->spellInfo(a.spell);
            const bool hidden = a.passive || !s || (s->attributes & 0x80);
            if (hidden) { a.slot = 0xFF; continue; }
            const int lo = a.positive ? 0 : 32, hi = a.positive ? 32 : 48;
            if (a.slot >= lo && a.slot < hi && !used[a.slot]) { used[a.slot] = true; continue; }   // keeps its slot
            a.slot = 0xFF;
        }
        for (int i = 0; i < st.auraCount; ++i) {
            EAura& a = st.auras[i];
            const SpellInfo* s = data_->spellInfo(a.spell);
            if (a.passive || !s || (s->attributes & 0x80)) continue;
            if (a.slot == 0xFF) {
                const int lo = a.positive ? 0 : 32, hi = a.positive ? 32 : 48;
                for (int k = lo; k < hi; ++k)
                    if (!used[k]) { used[k] = true; a.slot = (uint8_t)k; break; }
            }
            if (a.slot == 0xFF) continue;
            const int k = a.slot;
            spellAt[k] = a.spell;
            flagsW[k >> 3] |= (a.positive ? 0x9u : 0x0u) << ((k & 7) * 4);   // 1 cancelable, 8 = effects shown
            levelsW[k / 4] |= (uint32_t)std::min<uint8_t>(a.casterLevel, 60) << ((k % 4) * 8);
            appsW[k / 4] |= (uint32_t)(std::max<uint8_t>(1, a.stacks) - 1) << ((k % 4) * 8);
        }
        FieldSet f;
        for (int k = 0; k < 48; ++k) f.set((uint16_t)(UF::UNIT_FIELD_AURA + k), spellAt[k]);
        for (int k = 0; k < 6; ++k) f.set((uint16_t)(UF::UNIT_FIELD_AURAFLAGS + k), flagsW[k]);
        for (int k = 0; k < 12; ++k) f.set((uint16_t)(UF::UNIT_FIELD_AURALEVELS + k), levelsW[k]);
        for (int k = 0; k < 12; ++k) f.set((uint16_t)(UF::UNIT_FIELD_AURAAPPLICATIONS + k), appsW[k]);
        {   // stealth / invisibility: UNIT_FIELD_BYTES_1 byte 3 (creep / untrackable), drawn translucent
            const uint32_t loyalty = e->petHunter ? (uint32_t)e->petLoyalty : 0u;
            f.set(UF::UNIT_BYTES_1, (uint32_t)e->standState | (loyalty << 8) | ((uint32_t)st.form << 16) | (world_.veilByte(*e) << 24));
        }
        UpdateBuilder u;
        addValues(u, e->guid, f);
        sendUpdateObject(u.finish());
        if (e->self)
            for (int i = 0; i < st.auraCount; ++i) {
                const EAura& a = st.auras[i];
                if (a.slot == 0xFF) continue;
                Writer w;
                w.u8(a.slot);
                w.u32(a.endMs > world_.nowMs() ? a.endMs - world_.nowMs() : 0);
                send(SMSG_UPDATE_AURA_DURATION, w.b);
            }
    }
    if (!p) return;
    UnitSpellState& st = world_.spellState(*p);
    const CharacterProfile& pr = world_.playerProfile();
    if (st.statsDirty) {
        st.statsDirty = false;
        FieldSet f;
        for (int i = 0; i < 5; ++i) {
            f.set((uint16_t)(SF::STAT0 + i), (uint32_t)st.stat[i]);
            f.set((uint16_t)(SF::POSSTAT0 + i), (uint32_t)st.posStat[i]);
            f.set((uint16_t)(SF::NEGSTAT0 + i), (uint32_t)st.negStat[i]);
        }
        for (int i = 0; i < 7; ++i) f.set((uint16_t)(SF::RESISTANCE0 + i), (uint32_t)std::max(0, st.resist[i]));
        f.set(SF::ATTACK_POWER, (uint32_t)st.attackPower);
        f.set(SF::ATTACK_POWER_MODS, (uint32_t)(uint16_t)std::max(0, st.apMods) | ((uint32_t)(uint16_t)std::max(0, -st.apMods) << 16));
        f.set(SF::RANGED_ATTACK_POWER, (uint32_t)st.rangedAttackPower);
        f.set(SF::RANGED_ATTACK_POWER_MODS, (uint32_t)(uint16_t)std::max(0, st.rapMods) | ((uint32_t)(uint16_t)std::max(0, -st.rapMods) << 16));
        f.set(SF::MINDAMAGE, fbits((float)p->dmgMin));
        f.set(SF::MAXDAMAGE, fbits((float)p->dmgMax));
        // parity audit F2: the off hand's damage (with Dual Wield Specialization, as UpdateDamagePhysical folds
        // it into UNIT_MOD_DAMAGE_OFFHAND's total percent) and both other swing times were never sent, so the
        // character sheet had no off-hand or ranged numbers offline
        const float offSpec = 1.0f + world_.auraTypeSum(*p, 122) / 100.0f;
        f.set(SF::MINOFFHANDDAMAGE, fbits(st.offDmgMin * offSpec));
        f.set(SF::MAXOFFHANDDAMAGE, fbits(st.offDmgMax * offSpec));
        f.set(SF::MINRANGEDDAMAGE, fbits(st.rangedDmgMin));
        f.set(SF::MAXRANGEDDAMAGE, fbits(st.rangedDmgMax));
        f.set(126, p->attackMs);   // UNIT_FIELD_BASEATTACKTIME (main hand, then off hand, then ranged)
        f.set(127, st.offAttackMs);
        f.set(128, st.rangedAttackMs);
        f.set(SF::CRIT, fbits(std::max(0.0f, st.crit)));
        f.set(SF::RANGED_CRIT, fbits(std::max(0.0f, st.rangedCrit)));
        f.set(SF::DODGE, fbits(std::max(0.0f, st.dodge)));
        f.set(SF::PARRY, fbits(std::max(0.0f, st.parry)));
        f.set(SF::BLOCK, fbits(std::max(0.0f, st.block)));
        for (int i = 0; i < 7; ++i) f.set((uint16_t)(SF::MOD_DAMAGE_DONE_POS + i), (uint32_t)std::max(0, st.dmgDone[i]));
        f.set(162, st.baseMana);   // UNIT_FIELD_BASE_MANA
        f.set(163, st.baseHp);     // UNIT_FIELD_BASE_HEALTH
        f.set(UF::UNIT_MAXHEALTH, p->maxHp);
        f.set(UF::UNIT_HEALTH, (uint32_t)std::max(0, p->hp));
        f.set(UF::UNIT_LEVEL, p->level);
        f.set(UF::PLAYER_FIELD_COINAGE, p->money);
        if (p->powerType != powerTypeSent_) {
            f.set(UF::UNIT_BYTES_0, (uint32_t)pr.race | ((uint32_t)pr.cls << 8) | ((uint32_t)pr.gender << 16) | ((uint32_t)p->powerType << 24));
            powerTypeSent_ = p->powerType;
        }
        f.set((uint16_t)(UF::UNIT_POWER1 + p->powerType), wirePower(*p));
        f.set((uint16_t)(UF::UNIT_MAXPOWER1 + p->powerType), wireMaxPower(*p));
        const uint32_t disp = st.transformDisplay ? st.transformDisplay
                            : p->displayId == nativeDisplayOf(pr.race, pr.gender) || !st.form ? nativeDisplay(pr.race, pr.gender) : p->displayId;
        if (disp != displaySent_) { f.set(UF::UNIT_DISPLAYID, disp); displaySent_ = disp; }
        if (st.form != formSent_) { f.set(UF::UNIT_BYTES_1, ((uint32_t)st.form << 16) | p->standState | (world_.veilByte(*p) << 24)); formSent_ = st.form; }
        UpdateBuilder u;
        addValues(u, p->guid, f);
        sendUpdateObject(u.finish());
    }
    // WoWVita step 3: free talent points and the skills (PLAYER_SKILL_INFO_1_1: 128 x [id | step] [value | max] [bonus])
    {
        const uint32_t pts = nowMs >= nextTalentCheck_ || world_.skillsDirty ? world_.talentPointsFree() : talentPointsSent_;
        if (nowMs >= nextTalentCheck_) nextTalentCheck_ = nowMs + 500;
        if (pts != talentPointsSent_ || world_.skillsDirty) {
            FieldSet f;
            f.set(UF::PLAYER_CHARACTER_POINTS1, pts);
            f.set((uint16_t)(UF::PLAYER_CHARACTER_POINTS1 + 1), world_.professionPointsFree());   // PLAYER_CHARACTER_POINTS2
            UpdateBuilder u;
            addValues(u, p->guid, f);
            sendUpdateObject(u.finish());
            talentPointsSent_ = pts;
        }
    }
    if (world_.skillsDirty) {
        world_.skillsDirty = false;
        std::vector<std::pair<uint16_t, World::SkillValue>> sk(world_.skills().begin(), world_.skills().end());
        std::sort(sk.begin(), sk.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
        const size_t slots = std::max(sk.size(), skillSlotsSent_);
        for (size_t base = 0; base < slots; base += 40) {   // 40 slots (120 fields) per update
            FieldSet f;
            for (size_t i = base; i < slots && i < base + 40 && i < 128; ++i) {
                const uint16_t fi = (uint16_t)(UF::PLAYER_SKILL_INFO_1_1 + i * 3);
                if (i < sk.size()) {
                    const uint16_t pure = sk[i].second.value;
                    const uint16_t total = world_.skillValue(sk[i].first);
                    f.set(fi, sk[i].first);
                    f.set((uint16_t)(fi + 1), pure | (uint32_t)sk[i].second.max << 16);
                    f.set((uint16_t)(fi + 2), (uint32_t)(uint16_t)(int16_t)(total - pure));
                } else {
                    f.set(fi, 0); f.set((uint16_t)(fi + 1), 0); f.set((uint16_t)(fi + 2), 0);
                }
            }
            UpdateBuilder u;
            addValues(u, p->guid, f);
            sendUpdateObject(u.finish());
        }
        skillSlotsSent_ = sk.size();
    }
    // roots / stuns hold the player in place; speed auras change the run speed
    const bool root = st.rooted || st.stunned;
    if (root != rootSent_) {
        Writer w;
        w.packedGuid(p->guid);
        w.u32(moveCounter_++);
        send(root ? 0x0E8 : 0x0EA, w.b);   // SMSG_FORCE_MOVE_ROOT / _UNROOT
        rootSent_ = root;
    }
    const float run = 7.0f * st.speedMult * dbgSpeed_;
    if (std::fabs(run - speedSent_) > 0.01f) {
        Writer w;
        w.packedGuid(p->guid);
        w.u32(moveCounter_++);
        w.f32(run);
        send(0x0E2, w.b);   // SMSG_FORCE_RUN_SPEED_CHANGE
        speedSent_ = run;
    }
    const float swim = 4.722222f * st.swimMult * dbgSpeed_, back = 4.5f * st.backMult * dbgSpeed_;
    if (std::fabs(swim - swimSent_) > 0.01f) {
        Writer w;
        w.packedGuid(p->guid);
        w.u32(moveCounter_++);
        w.f32(swim);
        send(0x0E6, w.b);   // SMSG_FORCE_SWIM_SPEED_CHANGE
        swimSent_ = swim;
    }
    if (std::fabs(back - backSent_) > 0.01f) {
        Writer w;
        w.packedGuid(p->guid);
        w.u32(moveCounter_++);
        w.f32(back);
        send(0x0E4, w.b);   // SMSG_FORCE_RUN_BACK_SPEED_CHANGE
        backSent_ = back;
    }
}

// ---- trainers (vMaNGOS WorldSession::SendTrainerList / HandleTrainerBuySpellOpcode)
const TrainerInfo* OfflineSession::trainerFor(const Entity& v) const {
    if (!data_ || !world_.useSpellEngine() || !(v.npcFlags & 0x10u)) return nullptr;
    auto it = data_->trainers.find(v.entry);
    return it == data_->trainers.end() || it->second.lines.empty() ? nullptr : &it->second;
}

bool OfflineSession::trainerEligible(const Entity& v) const {
    const TrainerInfo* t = trainerFor(v);
    return t && trainerRequirement(*t, v).empty();
}

std::string OfflineSession::trainerRequirement(const TrainerInfo& t, const Entity& v) const {
    const CharacterProfile& pr = world_.playerProfile();
    if (t.type == 0 && t.cls && t.cls != pr.cls) return "This trainer teaches a different class.";
    if (t.type == 1 && t.race && t.race != pr.race) {
        const FactionTpl* faction = data_ ? data_->factionTpl(v.faction) : nullptr;
        if (!faction || !faction->faction) return "This Riding trainer cannot train your race.";
        if (world_.repRank(faction->faction) != 7) {
            const auto* f = data_->factionEntry(faction->faction);
            return "Requires Exalted reputation with " +
                (f && !f->name.empty() ? f->name : "faction " + std::to_string(faction->faction)) + ".";
        }
    }
    if (t.type == 3 && pr.cls != 3) return "Only hunters can use this pet trainer.";
    if (t.type == 2 && t.spell) {   // TRAINER_TYPE_TRADESKILLS: the trainer_spell must be known
        const Entity* p = world_.player();
        if (!p || !world_.knowsSpell(*p, t.spell)) return "You do not know the required profession.";
    }
    return {};
}

// 0 can learn, 1 not yet (level / previous rank / skill), 2 known
// Shared dependency planner for trainer eligibility and purchase execution.
static bool orderTrainerGrants(const WorldData& data, const World& world,
                               std::vector<uint32_t> pending, std::vector<uint32_t>& ordered) {
    ordered.clear();
    while (!pending.empty()) {
        auto ready = std::find_if(pending.begin(), pending.end(), [&](uint32_t id) {
            if (world.knowsWholeSpell(id)) return true;
            auto ch = data.spellChain.find(id);
            if (ch == data.spellChain.end()) return true;
            auto available = [&](uint32_t req) {
                return !req || world.knowsWholeSpell(req) ||
                    std::find(ordered.begin(), ordered.end(), req) != ordered.end();
            };
            return available(ch->second.prev) && available(ch->second.req);
        });
        if (ready == pending.end()) return false;
        ordered.push_back(*ready);
        pending.erase(ready);
    }
    return true;
}

// Profession rank spells (skill step N) are not in spell_chain; rank N needs a known rank N-1 (or higher) of the same skill.
static uint32_t skillStepOf(const SpellInfo& s, int k) {
    const uint32_t extra = s.dieSides[k] > 1 ? 1u : std::max<uint32_t>(s.baseDice[k], s.dieSides[k] ? 1u : s.baseDice[k]);
    return (uint32_t)std::max<int32_t>(1, s.basePoints[k] + (int32_t)extra);
}

static bool professionRankPrereqMet(const WorldData& data, const World& world, const SpellInfo& ls) {
    for (int k = 0; k < 3; ++k) {
        if ((ls.effect[k] != 44 && ls.effect[k] != 118) || !world.isPrimaryProfession((uint16_t)ls.miscValue[k])) continue;
        const uint32_t step = skillStepOf(ls, k);
        if (step < 2) continue;
        bool found = false;
        for (uint32_t id : world.spellBook()) {
            const SpellInfo* known = data.spellInfo(id);
            if (!known) continue;
            for (int j = 0; j < 3 && !found; ++j)
                found = (known->effect[j] == 44 || known->effect[j] == 118) && known->miscValue[j] == ls.miscValue[k] && skillStepOf(*known, j) >= step - 1;
            if (found) break;
        }
        if (!found) return false;
    }
    return true;
}

// vMaNGOS Player::IsSpellFitByClassAndRace: a spell with SkillLineAbility rows needs one for this race and class, and that skill
// needs a SkillRaceClassInfo row that is not NONTRAINABLE (0x100) and whose minimum level the player has (the level only at train).
// Without the SkillRaceClassInfo rows (a pack without the client's skills.txt) only the ability masks are checked.
static bool spellFitsClassRace(const WorldData& data, const World& world, uint32_t spell, bool checkLevel) {
    auto range = data.skillBySpell.equal_range(spell);
    if (range.first == range.second) return true;
    const Entity* p = world.player();
    if (!p) return true;
    const CharacterProfile& pr = world.profileOf(*p);
    const uint32_t raceMask = pr.race ? 1u << (pr.race - 1) : 0, classMask = pr.cls ? 1u << (pr.cls - 1) : 0;
    for (auto it = range.first; it != range.second; ++it) {
        const SkillAbility& a = it->second;
        if (a.raceMask && !(a.raceMask & raceMask)) continue;
        if (a.classMask && !(a.classMask & classMask)) continue;
        if (!data.skillLines.hasRaceClass()) return true;
        const SkillTable::RaceClass* rc = data.skillLines.raceClass(a.skill, raceMask, classMask);
        if (!rc || (rc->flags & 0x100u)) return false;
        return !checkLevel || !rc->reqLevel || p->level >= rc->reqLevel;
    }
    return false;
}

// the spell a trainer line teaches (vMaNGOS: EffectTriggerSpell[0] of the trainer spell)
static uint32_t trainerTaught(const WorldData& data, uint32_t spell) {
    const SpellInfo* s = data.spellInfo(spell);
    if (s) for (int k = 0; k < 3; ++k)
        if (s->effect[k] == 36 && s->triggerSpell[k]) return s->triggerSpell[k];
    return spell;
}

// vMaNGOS SendTrainerSpellHelper / GetTrainerSpellState: the level shown and required is the line's, else the taught spell's spellLevel
static uint32_t trainerLineLevel(const WorldData& data, const TrainerLine& l) {
    if (l.reqLevel) return l.reqLevel;
    const SpellInfo* ls = data.spellInfo(trainerTaught(data, l.spell));
    return ls ? ls->spellLevel : 0;
}

// vMaNGOS IsPrimaryProfessionFirstRankSpell: the taught spell is the first rank of a primary profession
static bool primaryProfessionFirstRank(const WorldData& data, const World& world, uint32_t spell) {
    const SpellInfo* ls = data.spellInfo(spell);
    if (!ls) return false;
    for (int k = 0; k < 3; ++k)
        if (ls->effect[k] == 118 && world.isPrimaryProfession((uint16_t)ls->miscValue[k]) && skillStepOf(*ls, k) == 1) return true;
    return false;
}

uint8_t OfflineSession::trainerState(const TrainerLine& l, uint32_t* learnedOut) const {
    const SpellInfo* s = data_->spellInfo(l.spell);
    std::vector<uint32_t> grants;
    if (s) for (int k = 0; k < 3; ++k)
        if (s->effect[k] == 36 && s->triggerSpell[k]) grants.push_back(s->triggerSpell[k]);
    if (grants.empty()) grants.push_back(l.spell);
    if (learnedOut) *learnedOut = grants.back();
    bool missing = false;
    for (uint32_t id : grants) if (!world_.knowsWholeSpell(id)) {
        missing = true;
        if (learnedOut) *learnedOut = id;
    }
    if (!missing) return 2;
    if (!spellFitsClassRace(*data_, world_, trainerTaught(*data_, l.spell), true)) return 1;
    std::vector<uint32_t> resolved;
    if (!orderTrainerGrants(*data_, world_, grants, resolved)) return 1;
    if (!s || (l.reqSkill && world_.skillValue(l.reqSkill) < l.reqSkillValue)) return 1;
    const Entity* p = world_.player();
    std::vector<uint16_t> newProfessions;
    for (uint32_t id : grants) {
        if (world_.knowsWholeSpell(id)) continue;
        const SpellInfo* ls = data_->spellInfo(id);
        if (!ls) return 1;
        if (!professionRankPrereqMet(*data_, world_, *ls)) return 1;
        if (learnedOut) *learnedOut = id;
        const uint32_t level = l.reqLevel ? l.reqLevel : ls->spellLevel;
        if (p && p->level < level) return 1;
        for (int k = 0; k < 3; ++k) {
            const uint16_t skill = (uint16_t)ls->miscValue[k];
            if ((ls->effect[k] == 118 || ls->effect[k] == 44) && world_.isPrimaryProfession(skill) &&
                !world_.skills().count(skill) &&
                std::find(newProfessions.begin(), newProfessions.end(), skill) == newProfessions.end()) {
                newProfessions.push_back(skill);
                if (newProfessions.size() > world_.professionPointsFree()) return 1;
            }
        }
    }
    return 0;
}

// The original asks with MSG_TALENT_WIPE_CONFIRM; this client has no box for it, so a second menu asks instead.
void OfflineSession::sendTalentResetMenu(uint64_t npc) {
    const uint32_t cost = world_.resetTalentsCost();
    char line[96];
    if (cost % 10000 == 0) snprintf(line, sizeof line, "Yes, unlearn all my talents for %u gold.", cost / 10000);
    else snprintf(line, sizeof line, "Yes, unlearn all my talents for %u silver.", cost / 100);
    Writer w;
    w.u64(npc);
    w.u32(kGreetingText);
    w.u32(2);
    w.u32(7); w.u8(0); w.u8(0); w.cstr(line);
    w.u32(8); w.u8(0); w.u8(0); w.cstr("Never mind.");
    w.u32(0);
    send(SMSG_GOSSIP_MESSAGE, w.b);
}

void OfflineSession::sendTrainerList(uint64_t npc, const Entity& v) {
    const TrainerInfo* t = trainerFor(v);
    if (!t) return;
    if (const std::string why = trainerRequirement(*t, v); !why.empty()) {
        sendChat(0x0B, npc, why, creatureName(v));
        return;
    }
    Writer w;
    w.u64(npc);
    w.u32(t->type);
    std::vector<const TrainerLine*> lines;
    // vMaNGOS SendTrainerList: lines whose taught spell does not fit the race and class are left out
    for (const TrainerLine& l : t->lines)
        if (data_->spellInfo(l.spell) && spellFitsClassRace(*data_, world_, trainerTaught(*data_, l.spell), false) && lines.size() < 400)
            lines.push_back(&l);
    const bool canLearnPrimary = world_.professionPointsFree() > 0;
    w.u32((uint32_t)lines.size());
    for (const TrainerLine* l : lines) {
        uint32_t learned = 0;
        const uint8_t state = trainerState(*l, &learned);
        const uint32_t taught = trainerTaught(*data_, l->spell);
        auto ch = data_->spellChain.find(taught);
        const bool firstRank = primaryProfessionFirstRank(*data_, world_, taught);
        w.u32(l->spell);
        w.u8(state);
        w.u32((uint32_t)std::lround((float)l->cost * world_.repPriceMod(v)));
        w.u32(firstRank && canLearnPrimary ? 1 : 0);   // the primary profession confirmation box
        w.u32(firstRank ? 1 : 0);
        w.u8((uint8_t)trainerLineLevel(*data_, *l));
        w.u32(l->reqSkill);
        w.u32(l->reqSkillValue);
        // the client wants the second requirement only after a first one
        const uint32_t prev = ch != data_->spellChain.end() ? ch->second.prev : 0, req = ch != data_->spellChain.end() ? ch->second.req : 0;
        w.u32(req ? req : prev);
        w.u32(req ? prev : 0);
        w.u32(0);
    }
    // pack8 (Q6): SendTrainerList's greeting is the npc_trainer_greeting row for this entry
    // when the pack carries one (TGRT; an empty row sends empty, as upstream), else the
    // generic hello stand-in (LANG_NPC_TAINER_HELLO's place)
    const auto git = data_->trainerGreetings.find(v.entry);
    if (git != data_->trainerGreetings.end())
        w.cstr(git->second);
    else
        w.cstr(t->type == 0 ? "Hello! Ready for some training?" : "What would you like to learn?");
    send(SMSG_TRAINER_LIST, w.b);
}

// batch H: Beast Training - the trainer window, the pet as the trainer (type 3): the teaching spells the hunter knows,
// what each costs in the pet's training points (cost), greyed when it knows it, red when it can't yet
void OfflineSession::sendBeastTraining() {
    Entity* p = world_.player();
    Entity* pet = p ? world_.petOf(*p) : nullptr;
    if (!pet || !pet->petHunter) { errorLine("You do not have a pet.", 0); return; }
    if (!data_) return;
    Writer w;
    w.u64(pet->guid);
    w.u32(3);   // TRAINER_TYPE_PETS
    std::vector<uint32_t> teach;
    for (uint32_t id : world_.bookOf(*p)) {
        auto it = data_->petTeach.find(id);
        if (it != data_->petTeach.end() && world_.petCanLearn(*pet, it->second)) teach.push_back(id);
    }
    std::sort(teach.begin(), teach.end(), [&](uint32_t a, uint32_t b) {
        const SpellInfo* x = data_->spellInfo(data_->petTeach.at(a));
        const SpellInfo* y = data_->spellInfo(data_->petTeach.at(b));
        return x && y ? (x->name != y->name ? x->name < y->name : x->spellLevel < y->spellLevel) : a < b;
    });
    const int32_t tp = world_.petTrainingPoints(*pet);
    w.u32((uint32_t)teach.size());
    for (uint32_t id : teach) {
        const uint32_t learned = data_->petTeach.at(id);
        const SpellInfo* ls = data_->spellInfo(learned);
        const int32_t cost = std::max<int32_t>(0, world_.petTpCost(*pet, learned));
        const uint8_t state = world_.petKnows(*pet, learned) ? 2
                            : (ls && ls->spellLevel > pet->level) || cost > tp ? 1 : 0;
        w.u32(id);
        w.u8(state);
        w.u32((uint32_t)cost);   // (training points, not money: the window shows "TP" for a pet)
        w.u32(0); w.u32(0);
        w.u8((uint8_t)(ls ? ls->spellLevel : 0));
        w.u32(0); w.u32(0); w.u32(0); w.u32(0); w.u32(0);
    }
    w.cstr("Training points: " + std::to_string(std::max<int32_t>(0, tp)));
    send(SMSG_TRAINER_LIST, w.b);
}

void OfflineSession::trainerBuy(uint64_t npc, uint32_t spell, uint32_t nowMs) {
    Entity* p = world_.player();
    if (Entity* pet = p ? world_.petOf(*p) : nullptr; pet && pet->guid == npc) {   // batch H: Beast Training
        const uint8_t why = world_.petTeach(*pet, spell, nowMs);
        Writer w;
        w.u64(npc); w.u32(spell);
        if (why) { w.u32(why == 121 ? 2u : 0u); send(SMSG_TRAINER_BUY_FAILED, w.b); }
        else send(SMSG_TRAINER_BUY_SUCCEEDED, w.b);
        if (!why) { saveSoon_ = true; const SpellInfo* li = data_->spellInfo(data_->petTeach.count(spell) ? data_->petTeach.at(spell) : spell);
                     sendChat(0x0A, 0, "Your pet has learned " + (li ? li->name + (li->rank.empty() ? "" : " (" + li->rank + ")") : std::string("a new ability")) + "."); }
        sendBeastTraining();
        return;
    }
    const Entity* v = world_.entity(npc);
    auto fail = [&](uint32_t why) {
        Writer w;
        w.u64(npc); w.u32(spell); w.u32(why);
        send(SMSG_TRAINER_BUY_FAILED, w.b);
    };
    if (!p || !p->alive() || !v || !v->alive() ||
        std::hypot(v->x - p->x, v->y - p->y) > 15.0f ||
        std::fabs(v->z - p->z) > 15.0f) {
        errorLine("You must be alive and near the trainer.", nowMs);
        fail(0); return;
    }
    const TrainerInfo* t = trainerFor(*v);
    if (!t) { errorLine("This NPC does not offer training.", nowMs); fail(0); return; }
    if (const std::string why = trainerRequirement(*t, *v); !why.empty()) { errorLine(why, nowMs); fail(0); return; }
    const TrainerLine* line = nullptr;
    for (const TrainerLine& l : t->lines)
        if (l.spell == spell) line = &l;
    if (!line) { errorLine("This trainer does not offer that ability.", nowMs); fail(0); return; }
    uint32_t learned = 0;
    const uint8_t state = trainerState(*line, &learned);
    if (state != 0) {
        const SpellInfo* ls = data_->spellInfo(learned);
        const uint32_t level = trainerLineLevel(*data_, *line);
        if (state == 2) errorLine("You already know this ability.", nowMs);
        else {
            std::string why;
            if (p->level < level) why += "Requires character level " + std::to_string(level) + ". ";
            if (line->reqSkill && world_.skillValue(line->reqSkill) < line->reqSkillValue)
                why += "Requires profession skill " + std::to_string(line->reqSkillValue) + ". ";
            auto ch = data_->spellChain.find(learned);
            if (ch != data_->spellChain.end())
                for (uint32_t need : {ch->second.prev, ch->second.req}) {
                    if (!need || world_.knowsWholeSpell(need)) continue;
                    // name the missing rank (Journeyman Riding without Apprentice: "Requires Riding (Apprentice).")
                    const SpellInfo* ns = data_->spellInfo(need);
                    why += ns && !ns->name.empty() ? "Requires " + ns->name + (ns->rank.empty() ? "" : " (" + ns->rank + ")") + ". "
                                                   : std::string("Requires a prerequisite ability or rank. ");
                }
            if (ls && !professionRankPrereqMet(*data_, world_, *ls)) why += "Requires the previous profession rank. ";
            if (ls) for (int k = 0; k < 3; ++k)
                if ((ls->effect[k] == 118 || ls->effect[k] == 44) && world_.isPrimaryProfession((uint16_t)ls->miscValue[k]) &&
                    !world_.skills().count((uint16_t)ls->miscValue[k]) && !world_.professionPointsFree())
                    why += "You already have two primary professions. ";
            errorLine(why.empty() ? "Training requirements not met." : why, nowMs);
        }
        fail(0); return;
    }
    const uint32_t cost = (uint32_t)std::lround((float)line->cost * world_.repPriceMod(*v));
    if (p->money < cost) { errorLine("Not enough money.", nowMs); fail(1); return; }
    std::vector<uint32_t> grants;
    if (const SpellInfo* teaching = data_->spellInfo(spell))
        for (int k = 0; k < 3; ++k)
            if (teaching->effect[k] == 36 && teaching->triggerSpell[k]) grants.push_back(teaching->triggerSpell[k]);
    if (grants.empty()) grants.push_back(learned);
    for (uint32_t id : grants) if (!data_->spellInfo(id)) {
        if (trace) trace("trainer: missing learned spell " + std::to_string(id));
        errorLine("Training data is incomplete.", nowMs); fail(0); return;
    }
    std::vector<uint32_t> ordered;
    if (!orderTrainerGrants(*data_, world_, grants, ordered)) {
        errorLine("Requires a prerequisite ability or rank.", nowMs); fail(0); return;
    }
    p->money -= cost;
    for (uint32_t id : ordered) if (world_.learnSpell(id, false)) {
        Writer w; w.u32(id); send(SMSG_LEARNED_SPELL, w.b);
    }
    {
        Writer w;
        w.u64(npc); w.u32(spell);
        send(SMSG_TRAINER_BUY_SUCCEEDED, w.b);
    }
    sendTrainerList(npc, *v);
    sendSelfFields();
    saveSoon_ = true;
    if (trace) trace("trainer: learned " + std::to_string(learned) + " for " + std::to_string(cost) + " copper");
    (void)nowMs;
}

// ---------------------------------------------------------------- login
// WoWVita: the time of day. A day of 'dayLength' real hours runs from the console's clock, so it goes on between sessions;
// 24 h is the local wall clock (what vMaNGOS sends). Packed like the server's: minute bits 0-5, hour 6-10 (the date is not used).
void OfflineSession::sendClock(uint16_t op) {
    const float len = std::clamp(g_realm.dayLength, 0.25f, 24.0f);
    const std::time_t now = std::time(nullptr);
    uint32_t minuteOfDay;
    if (len >= 23.99f) {
        const std::tm* lt = std::localtime(&now);
        minuteOfDay = lt ? (uint32_t)(lt->tm_hour * 60 + lt->tm_min) : 720u;
    } else {
        const double perSec = 1440.0 / ((double)len * 3600.0);
        minuteOfDay = (uint32_t)std::fmod((double)now * perSec, 1440.0);
    }
    Writer w;
    w.u32(((minuteOfDay / 60) << 6) | (minuteOfDay % 60));
    w.f32(1440.0f / (len * 3600.0f));   // game minutes a second (1/60 at 24 h)
    send(op, w.b);
    clockDayLength_ = g_realm.dayLength;
}

// WoWVita: the holidays running now by the console's own date and time (offline_events.cpp); none with Holidays off
std::vector<uint16_t> OfflineSession::currentGameEvents() const {
    if (!g_realm.holidays || !data_ || data_->gameEvents.empty()) return {};
    return activeGameEvents(data_->gameEvents, deviceLocalTime());
}

// ---------------------------------------------------------------- weather (WoWVita: vMaNGOS Weather.cpp)
// The season from the console's date as vMaNGOS takes it from the server's: ((day of year - 78 + 365) / 91) % 4, spring first.
bool OfflineSession::weatherRegenerate(uint32_t zone, WeatherState& w) {
    if (!data_) { w.type = 0; w.grade = 0; return false; }
    const auto it = data_->weather.find(zone);
    if (it == data_->weather.end()) { w.type = 0; w.grade = 0; return false; }
    const ZoneWeather& z = it->second;
    auto urand = [&](uint32_t lo, uint32_t hi) { return lo + weatherRng_.below(hi - lo + 1); };
    auto randNorm = [&]() { return (float)weatherRng_.below(1000000) / 1000000.0f; };
    // 30% no change; 30% better (or a new type when fine); 30% worse; 10% a radical change
    const uint32_t u = urand(0, 99);
    if (u < 30) return false;
    const uint32_t oldType = w.type;
    const float oldGrade = w.grade;
    const std::time_t now = std::time(nullptr);
    const std::tm* lt = std::localtime(&now);
    const uint32_t season = (uint32_t)((((lt ? lt->tm_yday : 0) - 78 + 365) / 91) % 4);
    if (u < 60 && w.grade < 0.33333334f) { w.type = 0; w.grade = 0.0f; }     // get fair
    if (u < 60 && w.type != 0) { w.grade -= 0.33333334f; return true; }        // get better
    if (u < 90 && w.type != 0) { w.grade += 0.33333334f; return true; }        // get worse
    if (w.type != 0) {
        // radical change: light -> heavy; medium -> another type; heavy -> 50% light, 50% another type
        if (w.grade < 0.33333334f) { w.grade = 0.9999f; return true; }
        if (w.grade > 0.6666667f && urand(0, 99) < 50) { w.grade -= 0.6666667f; return true; }
        w.type = 0;
        w.grade = 0;
    }
    // only a fine zone with weather data is left: roll the type
    const uint32_t c1 = z.chance[season][0], c2 = c1 + z.chance[season][1], c3 = c2 + z.chance[season][2];
    const uint32_t rnd = urand(0, 99);
    if (rnd <= c1) w.type = 1;
    else if (rnd <= c2) w.type = 2;
    else if (rnd <= c3) w.type = 3;
    else w.type = 0;
    if (w.type == 0) w.grade = 0.0f;
    else if (u < 90) w.grade = randNorm() * 0.3333f;   // light
    else w.grade = urand(0, 99) < 50 ? randNorm() * 0.3333f + 0.3334f : randNorm() * 0.3333f + 0.6667f;   // severe: medium or heavy
    return w.type != oldType || w.grade != oldGrade;
}

// SMSG_WEATHER (1.12): u32 type (0 fine, 1 rain, 2 snow, 3 storm), f32 grade, u32 sound, u8 change (0 smooth, 1 instant)
void OfflineSession::sendWeather(const WeatherState& w, bool instant) {
    uint32_t sound = 0;   // vMaNGOS WeatherSounds
    const int lvl = w.grade < 0.40f ? 0 : w.grade < 0.70f ? 1 : 2;
    if (w.type == 1) sound = 8533 + lvl;
    else if (w.type == 2) sound = 8536 + lvl;
    else if (w.type == 3) sound = 8556 + lvl;
    Writer o;
    o.u32(w.type);
    o.f32(w.type ? std::clamp(w.grade, 0.0f, 1.0f) : 0.0f);
    o.u32(sound);
    o.u8(instant ? 1 : 0);
    send(SMSG_WEATHER, o.b);
    if (trace) {
        char b[96];
        std::snprintf(b, sizeof b, "weather: zone %u type %u grade %.2f", (unsigned)world_.zoneId, (unsigned)w.type, (double)w.grade);
        trace(b);
    }
}

void OfflineSession::weatherUpdate(uint32_t nowMs) {
    if (!data_ || !world_.zoneId) return;
    static constexpr uint32_t kInterval = 10 * 60 * 1000;   // vMaNGOS ChangeWeatherInterval
    const uint32_t zone = world_.zoneId;
    WeatherState& w = weather_[zone];
    bool changed = false;
    if (!w.made) {   // a zone's weather is made when a player first comes (vMaNGOS WeatherMgr::AddWeather -> ReGenerate)
        w.made = true;
        if (weatherRng_.s == 0x9E3779B9u) weatherRng_.seed((uint32_t)std::time(nullptr) ^ 0xA5A5u);
        weatherRegenerate(zone, w);
        w.nextMs = nowMs + kInterval;
        changed = true;
    } else if ((int32_t)(nowMs - w.nextMs) >= 0) {
        w.nextMs = nowMs + kInterval;
        changed = weatherRegenerate(zone, w);
    }
    if (zone != weatherZoneSent_) { weatherZoneSent_ = zone; sendWeather(w, true); }   // entering: as it is there
    else if (changed) sendWeather(w, false);
}

void OfflineSession::loginPackets(uint32_t nowMs, bool afterTransfer) {
    (void)nowMs;
    Entity* p = world_.player();
    if (!p || !data_) return;

    // Server clock (the sky follows it): the realm's day length (Time.DayLength; 24 h = the console's own clock, like a realm)
    if (!afterTransfer) sendClock(SMSG_LOGIN_SETTIMESPEED);
    weatherZoneSent_ = 0xFFFFFFFFu;   // WoWVita: the weather again once the client says its zone

    UpdateBuilder u;
    // ---- self: full player fields
    {
        const CharacterProfile& pr = world_.playerProfile();
        FieldSet f;
        f.set(UF::OBJECT_GUID, (uint32_t)p->guid);
        f.set((uint16_t)(UF::OBJECT_GUID + 1), (uint32_t)(p->guid >> 32));
        f.set(UF::OBJECT_TYPE, 0x19);
        f.set(UF::OBJECT_ENTRY, 0);
        f.set(UF::OBJECT_SCALE_X, 0x3F800000u);
        f.set(UF::UNIT_HEALTH, (uint32_t)std::max<int32_t>(0, p->hp));
        f.set(UF::UNIT_MAXHEALTH, p->maxHp);
        f.set(UF::UNIT_LEVEL, p->level);
        f.set(UF::UNIT_FACTIONTEMPLATE, p->faction ? p->faction : 1);
        f.set(UF::UNIT_BYTES_0, (uint32_t)pr.race | ((uint32_t)pr.cls << 8) | ((uint32_t)pr.gender << 16) |
                                      ((uint32_t)pr.powerType << 24));
        f.set(UF::UNIT_POWER1 + p->powerType, wirePower(*p));
        f.set(UF::UNIT_MAXPOWER1 + p->powerType, wireMaxPower(*p));
        f.set(UF::UNIT_DISPLAYID, nativeDisplay(pr.race, pr.gender));
        f.set(UF::UNIT_NATIVEDISPLAYID, nativeDisplay(pr.race, pr.gender));
        f.set(UF::UNIT_BOUNDINGRADIUS, 0x3F000000u);
        f.set(UF::UNIT_COMBATREACH, 0x3FC00000u);
        f.set(UF::PLAYER_FLAGS, playerFlags());   // (parity pass: a ghost logs in as one; resting)
        f.set(UF::PLAYER_BYTES, (uint32_t)pr.skin | ((uint32_t)pr.face << 8) | ((uint32_t)pr.hairStyle << 16) |
                                    ((uint32_t)pr.hairColor << 24));
        f.set(UF::PLAYER_BYTES_2, playerBytes2());
        f.set(UF::PLAYER_BYTES_3, playerBytes3());   // remainders 22 (F11): logged in drunk
        f.set(UF::PLAYER_REST_STATE_EXPERIENCE, (uint32_t)pr.restBonus);
        for (int k = 0; k < 64; ++k) if (pr.explored[(size_t)k]) f.set((uint16_t)(kExploredZones1 + k), pr.explored[(size_t)k]);   // (parity sweep 4)
        f.set(UF::PLAYER_XP, p->levelXp);
        f.set(UF::PLAYER_NEXT_LEVEL_XP, p->nextLevelXp);
        f.set(UF::PLAYER_FIELD_COINAGE, p->money);
        f.set(UF::PLAYER_AMMO_ID, pr.selectedAmmo);
        addCreate(u, p->guid, 4, kUfSelf | kUfAll, p->x, p->y, p->z, p->o, f);
    }
    // ---- the companions
    for (int i = 0; i < kMaxGroup; ++i)
        if (Entity* b = world_.bot(i)) addBotCreate(u, *b, world_.botProfile(i), world_.mountDisplayOf(*b));
    // ---- nearby creatures
    float px = p->x, py = p->y;
    for (int i = 0; i < kMaxEntities; ++i) {
        Entity* e = world_.byIndex(i);
        if (!e || !e->used || e->objType != 3) continue;
        const float dx = e->x - px, dy = e->y - py;
        if (dx * dx + dy * dy > 150.0f * 150.0f) continue;
        addCreatureCreate(u, *e);
    }
    sendUpdateObject(u.finish());
    sendObjectsAround();   // WoWVita: world objects

    // ---- spell book and action bar
    sendSpellBook();
    sendActionBar();
    engineFields(nowMs);   // WoWVita step 2: stats, auras

    sendInventory();
    sendQuestLog();   // WoWVita
    if (world_.botCount()) {
        sendPartyList();
        sendPartyStats();
    }
    mountSent_ = unitFlagsSent_ = 0xFFFFFFFFu;   // WoWVita step 5
    for (uint32_t& m : botMountSent_) m = 0xFFFFFFFFu;   // #145
    trackSent_[0] = trackSent_[1] = 0;
    for (Ship& sh : ships_) sh.sent = false;
    corpseSent_ = false;
    sendCorpse();   // parity pass: the body, if it lies on this map
    if (ghost_ && !afterTransfer) {
        sendGhostState(true);
        Writer w; w.u32(0); send(SMSG_CORPSE_RECLAIM_DELAY, w.b);
    }
    if (afterTransfer) return;
    sendBindPoint();
    if (!save_.rosterCinematicSeen[save_.active]) {   // vMaNGOS CharacterHandler.cpp: shown once, the first time this character logs in
        save_.rosterCinematicSeen[save_.active] = true;
        sendCinematicStart(raceCinematicSequence(world_.playerProfile().race));
        saveSoon_ = true;
    }
    sendInitialReputations();   // WoWVita step 7
    sendForcedReactions();      // (logging in under a forced-reaction aura / wearing the Corrupted Ashbringer)
    mailArrivals(true);
    sendChat(0x0A, 0, "Offline world: " + (data_ ? data_->name : std::string("unnamed")) +
                            (world_.botCount() ? ". Companions: Social > Allies, or .z commands (.z help)."
                                               : ". Hire companions at an innkeeper, or with .z add <class> <role>."));
    if (ghost_) errorLine("You are a ghost: reclaim your corpse to return to life.", 0);
}

// ---------------------------------------------------------------- client packets
void OfflineSession::onClientPacket(uint16_t op, const Bytes& data, uint32_t nowMs) {
    if (!inWorld_) return;
    ++stats.packetsIn;
    if (incoming_.size() > 256) return;   // a runaway client must not grow the queue without bound
    incoming_.emplace_back(op, data);
    (void)nowMs;
}

void OfflineSession::handleMovement(const Bytes& data, uint32_t nowMs, uint16_t op) {
    Entity* p = world_.player();
    if (!p) return;
    Reader r(data);
    MovementInfo m;
    if (!readMovementInfo(r, m)) return;
    if (!(m.x > -1e6f && m.x < 1e6f && m.y > -1e6f && m.y < 1e6f && m.z > -1e6f && m.z < 1e6f)) return;
    if (controlSent_) {   // the client is moving the unit it holds (Mind Control, Eyes of the Beast, the Eye of Kilrogg), not itself
        if (Entity* c = world_.entity(controlSent_); c && c->alive()) world_.setPosition(*c, m.x, m.y, m.z, normalizeAngle(m.o >= 0.0f ? m.o : 0.0f));
        return;
    }
    // The client is the authority for its own position in offline mode; the simulation consumes it.
    float o = m.o;
    if (!(o >= 0.0f)) o = 0.0f;
    if (world_.inFlight()) return;   // WoWVita step 5: on a flight path the server moves us
    // WoWVita step 5: standing on a ship / zeppelin (its guid and our place on it): it carries us to the other continent
    // VerifyMovementInfo: the transport must exist here and the deck offset be sane, else it is not a ride
    bool rideValid = false;
    if ((m.flags & (uint32_t)MoveFlag::OnTransport) && m.transportGuid &&
        std::fabs(m.tx) <= 250.0f && std::fabs(m.ty) <= 250.0f && std::fabs(m.tz) <= 100.0f) {
        if (!shipsBuilt_) buildShips();
        for (const Ship& sh : ships_) if (sh.guid == m.transportGuid) rideValid = true;
        if (!rideValid) {   // a tram carriage or any elevator/lift (GAMEOBJECT_TYPE_TRANSPORT, GO_FLAG_TRANSPORT)
            const Entity* go = world_.gameObject(m.transportGuid);
            rideValid = go && go->goType == 11 && (go->goFlags & 0x08u);
        }
    }
    const bool riding = rideValid;
    if (riding) {   // HandleMoverRelocation: aboard, the server's position is the transport's pose + the deck offset (CalculatePassengerPosition), not the client's idea of the world
        for (size_t si = 0; si < ships_.size(); ++si) if (ships_[si].guid == m.transportGuid) {
            TransportPose pose;
            if (shipPose(si, nowMs, &pose) && pose.valid && pose.map == mapId_) {
                float wpos[3], wo = 0;
                transportToWorld(pose, m.tx, m.ty, m.tz, m.to, wpos, &wo);
                m.x = wpos[0]; m.y = wpos[1]; m.z = wpos[2]; o = normalizeAngle(wo);
            }
            break;
        }
    }
    const bool sameRide = riding && onShip_ == m.transportGuid;
    const bool localMoved = sameRide && (std::fabs(m.tx - shipOffset_[0]) > 0.05f ||
        std::fabs(m.ty - shipOffset_[1]) > 0.05f || std::fabs(m.tz - shipOffset_[2]) > 0.5f);
    if (riding) {
        onShip_ = m.transportGuid;
        shipOffset_[0] = m.tx; shipOffset_[1] = m.ty; shipOffset_[2] = m.tz; shipOffset_[3] = m.to;
    } else if (onShip_) {
        // off the ship/tram: any companion left behind (stay/retreat, fighting) catches up; stepping off a lift is ordinary ground
        bool catchUp = mapId_ == 369;
        if (!catchUp) for (const Ship& sh : ships_) if (sh.guid == onShip_) catchUp = true;
        onShip_ = 0;
        for (int i = 0; catchUp && i < kMaxGroup; ++i)
            if (Entity* b = world_.bot(i)) {
                const float d = std::hypot(b->x - m.x, b->y - m.y);
                if (d > 30.0f) world_.setPosition(*b, m.x + std::cos((float)i * 1.57f) * 2.0f, m.y + std::sin((float)i * 1.57f) * 2.0f, m.z, o);
            }
    }
    // (parity sweep 4, vMaNGOS HandleFall: the height a fall began at - the packet that first had the falling flag - and
    // the damage at MSG_MOVE_FALL_LAND; landing in water (START_SWIM) or a teleport hurts nothing)
    const bool fallingNow = (m.flags & ((uint32_t)MoveFlag::Jumping | (uint32_t)MoveFlag::FallingFar)) != 0;
    const float fallZ = m.transportGuid ? m.tz : m.z;   // T3: transport-local height (UpdateFallInformationIfNeed)
    const bool wasFalling = falling_;
    // Player::UpdateFallInformationIfNeed: the start is the highest height seen, and a change of transport (boarding or
    // leaving a deck mid-fall, jumping off the edge of a moving ship) starts it afresh at this packet's height
    if (op == MoveOp::FallLand || op == MoveOp::StartSwim ||
        (m.flags & ((uint32_t)MoveFlag::SafeFall | (uint32_t)MoveFlag::Hover)) || !fallingNow) {
        if (op != MoveOp::FallLand) falling_ = false;
    } else if (!falling_ || fallStartZ_ < fallZ || m.transportGuid != fallTransportGuid_) {
        falling_ = true; fallStartZ_ = fallZ; fallTransportGuid_ = m.transportGuid;
    }
    if (op == MoveOp::FallLand) {
        // Player::HandleFall: the previous packet had FALLINGFAR, the same transport (and the same on/off flag), fallTime >= 1229 ms
        const bool prevOn = (fallPrevFlags_ & (uint32_t)MoveFlag::OnTransport) != 0;
        const bool nowOn = (m.flags & (uint32_t)MoveFlag::OnTransport) != 0;
        if (wasFalling && !ghost_ && (fallPrevFlags_ & (uint32_t)MoveFlag::FallingFar) && prevOn == nowOn &&
            m.transportGuid == fallTransportGuid_ && m.fallTime >= 1229 && fallStartZ_ >= fallZ)
            world_.fallDamage(fallStartZ_ - fallZ, nowMs);
        falling_ = false;
    }
    fallPrevFlags_ = m.flags;
    const bool moved = std::fabs(m.x - p->x) > 0.05f || std::fabs(m.y - p->y) > 0.05f || std::fabs(m.z - p->z) > 0.5f;
    const float turned = std::fabs(normalizeAngle(o) - p->o);
    // Attach followers as passengers and retain their position relative to the player: nearby
    // companions on a tram carriage, and - T2 - follow-mode companions and the player's pet on a
    // ship/zeppelin (vMaNGOS adds pet/summon as passenger; companions are this game's party).
    // A ship passenger who is not beside the player at boarding (login aboard, left at the dock)
    // is placed on deck beside them - follow-mode companions already catch up by design; a
    // stay/retreat companion is left where it was ordered.
    const Entity* tram = riding && mapId_ == 369 ? world_.gameObject(m.transportGuid) : nullptr;
    const bool tramRide = tram && tram->goType == 11 && tram->entry >= 176080 && tram->entry <= 176085;
    bool shipRide = false;
    if (riding && !tramRide) for (const Ship& sh : ships_) shipRide = shipRide || sh.guid == m.transportGuid;
    auto carryPassenger = [&](Entity& b, int slot) {
        if (b.tramRide != m.transportGuid) {
            b.tramRide = 0;
            if (tramRide && (std::hypot(b.x - p->x, b.y - p->y) > 5.0f || std::fabs(b.z - p->z) > 2.0f)) return;
            b.tramRide = m.transportGuid;
            if (shipRide && std::hypot(b.x - m.x, b.y - m.y) > 10.0f) {
                world_.setPosition(b, m.x + std::cos((float)slot * 1.57f) * 2.0f,
                                   m.y + std::sin((float)slot * 1.57f) * 2.0f, m.z, b.o);
                b.moving = false;
                b.netMoveState = 1;
                return;   // placed on deck at the player's new pose: no further delta
            }
        }
        world_.setPosition(b, b.x + m.x - p->x, b.y + m.y - p->y, b.z + m.z - p->z, b.o);
        b.moving = false;
        b.netMoveState = 1;
    };
    for (int i = 0; i < kMaxGroup; ++i) {
        Entity* b = world_.bot(i);
        if (!b) continue;
        if (!(tramRide || shipRide) || !b->alive() || b->victim || b->tacticalMode == 2 ||
            (shipRide && b->tacticalMode == 3) || b->pausedUntilMs) {
            b->tramRide = 0;
            continue;
        }
        carryPassenger(*b, i);
    }
    if (Entity* pet = world_.petOf(*p)) {
        if (!(tramRide || shipRide) || !pet->alive() || pet->victim) pet->tramRide = 0;
        else carryPassenger(*pet, kMaxGroup);
    }
    world_.setPosition(*p, m.x, m.y, m.z, normalizeAngle(o));
    p->playerTranslating = (m.flags & MoveFlag::MaskMoving) != 0;
    p->playerAirborne = (m.flags & ((uint32_t)MoveFlag::Jumping | (uint32_t)MoveFlag::FallingFar)) != 0;   // #203
    if (world_.useSpellEngine()) {   // Unit::HandleInterruptsOnMovement: turning (0x10); entering water (0x80) and leaving it (0x100), Player::SetInWater
        if (turned > 0.001f && turned < 6.28f) world_.removeAurasByInterrupt(*p, 0x10u);
        if (op == MoveOp::StartSwim) world_.removeAurasByInterrupt(*p, 0x80u);
        else if (op == MoveOp::StopSwim) world_.removeAurasByInterrupt(*p, 0x100u);
    }
    // WoWVita step 4: moving interrupts casts and channels that cannot be done on the move, and breaks movement auras
    if ((sameRide ? localMoved : moved) && world_.useSpellEngine()) world_.playerMoved(*p, nowMs);
    // T3: fallen through the world (z < -500): half current health, then RepopAtGraveyard - alive
    // players arrive alive at the nearest graveyard, a ghost as a ghost (HandleMovementOpcodes)
    if (!riding && world_.voidFall(m.z, nowMs)) {
        falling_ = false;
        if (const SafeLoc* g = world_.closestGraveyard(mapId_, p->x, p->y, world_.zoneId)) {
            if (g->map == mapId_) ghostTeleport(g->x, g->y, g->z, nowMs);
            else if (data_->hasMap(g->map)) transferTo(g->map, g->x, g->y, g->z, p->o, nowMs);
        }
        sendSelfFields();
    }
}

void OfflineSession::handleAttack(const Bytes& data, uint32_t nowMs) {
    Entity* p = world_.player();
    if (!p) return;
    Reader r(data);
    const uint64_t g = r.u64();
    if (r.bad) return;
    Entity* t = world_.entity(g);
    if (!t || !t->alive()) { send(SMSG_ATTACKSWING_DEADTARGET); return; }
    if (!world_.canAttack(*p, *t)) { send(SMSG_ATTACKSWING_CANT_ATTACK); return; }
    if (!world_.inMeleeRange(*p, *t)) { send(SMSG_ATTACKSWING_NOTINRANGE); return; }
    const float want = std::atan2(t->y - p->y, t->x - p->x);
    float diff = p->o - want;
    while (diff > 3.14159265f) diff -= 6.2831853f;
    while (diff < -3.14159265f) diff += 6.2831853f;
    if (std::fabs(diff) > 1.5707963f) { send(SMSG_ATTACKSWING_BADFACING); return; }
    if (!world_.startAttack(*p, g, nowMs)) send(SMSG_ATTACKSWING_CANT_ATTACK);
}

void OfflineSession::handleCast(const Bytes& data, uint32_t nowMs) {
    Entity* p = world_.player();
    if (!p) return;
    Reader r(data);
    const uint32_t spell = r.u32();
    const uint16_t mask = r.u16();
    uint64_t target = 0;
    if (!r.bad && (mask & 0x0002)) target = r.packedGuid();
    if (r.bad) return;
    if (spell == 6603) return;   // Attack is a toggle, never a cast (the client enforces this too)
    if (spell == 5149 && world_.knows(*p, 5149)) { sendBeastTraining(); return; }   // batch H: Beast Training's window
    if (data_ && data_->petTeach.count(spell) && world_.knows(*p, spell)) {   // a teaching spell cast straight: on the pet
        Entity* pet = world_.petOf(*p);
        const uint8_t why = pet ? world_.petTeach(*pet, spell, nowMs) : 12;
        if (why) sendCastFailed(*p, spell, why); else saveSoon_ = true;
        return;
    }
    if (spell == 7266) {   // batch C2: Duel - on a companion it accepts; a countdown, then the fight
        const uint64_t who = target ? target : target_;
        const Entity* b = world_.entity(who);
        if (!b || !b->bot) { errorLine("You can only duel your companions here.", nowMs); return; }
        static const char* kWhy[] = {"", "You can't duel that.", "You are already in a duel.", "You can't duel while in combat.", "You are too far away."};
        const uint8_t why = world_.requestDuel(who, nowMs);
        if (why) { errorLine(kWhy[std::min<uint8_t>(why, 4)], nowMs); return; }
        Writer w;
        w.u32(3000);
        send(0x2B7, w.b);   // SMSG_DUEL_COUNTDOWN
        return;
    }
    if (world_.useSpellEngine() && data_->spellInfo(spell)) {   // WoWVita step 2: the whole spell
        // the rest of SpellCastTargets (vMaNGOS SpellCastTargets::read): object, item, source, destination
        uint64_t objectGuid = 0;
        if (mask & 0x0800) objectGuid = r.packedGuid();   // TARGET_FLAG_OBJECT: herbs, ore veins, locked chests, quest bushes (the client does not select objects)
        uint64_t itemGuid = 0;
        if (mask & 0x1010) itemGuid = r.packedGuid();
        float src[3] = {}, dst[3] = {};
        if (mask & 0x0020) { src[0] = r.f32(); src[1] = r.f32(); src[2] = r.f32(); }
        (void)src;
        if (mask & 0x0040) { dst[0] = r.f32(); dst[1] = r.f32(); dst[2] = r.f32(); }
        if (r.bad) return;
        if ((mask & 0x0010) && itemGuid) {   // batch C: on a bag item (Disenchant, Pick Lock on a lockbox)
            const uint32_t low = (uint32_t)itemGuid;
            const int index = (low & 0xFFFFF000u) == (0x40000000u | 0x2000u) ? (int)(low & 0xFFFu)
                            : (low & 0xFFFFF000u) == (0x40000000u | 0x1000u) ? 100 + (int)(low & 0xFFFu) : -1;   // (a worn item: 100 + slot)
            if (index >= 0) { world_.setSpellItemTarget(index, itemGuid); if (!target) target = p->guid; }
        }
        if (objectGuid) target = objectGuid;   // (the object, not the selection: a bush is never selected)
        if (!target && !(mask & 0x0040)) target = target_ ? target_ : 0;   // the client leaves the selection out of self casts
        const uint8_t code = world_.castSpell(*p, spell, target, (mask & 0x0040) ? dst : nullptr, nowMs, false, 0);
        if (code) sendEngineCastResult(spell, code);
        if (trace && (code || objectGuid)) {   // (the run log: what a cast at an object came to; failures of any cast)
            char gb[40];
            snprintf(gb, sizeof gb, "%llx", (unsigned long long)objectGuid);
            trace("cast " + std::to_string(spell) + (objectGuid ? std::string(" at object ") + gb : std::string()) + (code ? " failed: " + std::to_string(code) : std::string(" started")));
        }
        return;
    }
    // No unit target in the packet means: self / no explicit target. Ground-target spells are not
    // supported yet, so resolving to self is the correct, safe default.
    if (!target) target = p->guid;
    world_.tryCast(*p, spell, target, nowMs);
}

void OfflineSession::handleLoot(uint16_t op, const Bytes& data, uint32_t nowMs) {
    Entity* p = world_.player();
    if (!p) return;
    Reader r(data);
    if (op == CMSG_LOOT) {
        const uint64_t g = r.u64();
        Entity* corpse = world_.entity(g);
        std::string why;
        if (!corpse || !world_.openLoot(*corpse, nowMs, &why)) {
            Writer w;
            w.u64(g);
            w.u8(0);
            w.u8(why.find("far") != std::string::npos ? 4 : 0);
            send(SMSG_LOOT_RESPONSE, w.b);
            if (!why.empty()) errorLine(why, nowMs);
            return;
        }
        if (world_.useSpellEngine()) world_.removeAurasByInterrupt(*p, 0x800u);   // Player::SendLoot: LOOTING_CANCELS
        sendLootWindow(*corpse);
        return;
    }
    if (op == CMSG_GAMEOBJ_USE) {   // WoWVita: a world object
        const uint64_t g = r.u64();
        if (world_.useSpellEngine()) world_.removeAurasByInterrupt(*p, 0x800u);   // LOOTING_CANCELS (objects)
        if (trace) { char b[120]; snprintf(b, sizeof b, "object use: request %llx %s", (unsigned long long)g, world_.gameObject(g) ? "found" : "NOT FOUND"); trace(b); }
        if (!r.bad) useObject(g, nowMs);
        return;
    }
    if (op == CMSG_LOOT_MONEY) {
        Entity* corpse = world_.entity(lootGuid_);
        if (!corpse) return;
        const uint32_t m = world_.takeLootMoney(*corpse, nowMs);
        if (m) {
            send(SMSG_LOOT_CLEAR_MONEY);
            sendSelfFields();
            char line[64];
            std::snprintf(line, sizeof line, "You loot %u copper.", (unsigned)m);
            sendChat(0x0A, 0, line);
        }
        return;
    }
    if (op == CMSG_AUTOSTORE_LOOT_ITEM) {
        const uint8_t slot = r.u8();
        Entity* corpse = world_.entity(lootGuid_);
        if (!corpse) return;
        if (world_.takeLoot(*corpse, slot, nowMs)) {
            Writer w;
            w.u8(slot);
            send(SMSG_LOOT_REMOVED, w.b);
            sendInventory();
        } else if (world_.lootFull_) {
            equipError(50);   // batch K: "Inventory is full"
        }
        return;
    }
    if (op == CMSG_LOOT_RELEASE) {
        Writer w;
        w.u64(lootGuid_);
        w.u8(1);
        send(SMSG_LOOT_RELEASE_RESPONSE, w.b);
        if (world_.itemLootHolder(lootGuid_)) {   // batch C: an item's loot (opened, disenchanted): emptied, it goes
            const uint8_t before = world_.playerProfile().bagCount;
            if (world_.itemLootReleased()) { resendBag(before); saveSoon_ = true; }
            lootGuid_ = 0;
            return;
        }
        if (Entity* go = (lootGuid_ >> 48) == 0xF110 ? world_.gameObject(lootGuid_) : nullptr) {
            world_.gameObjectLooted(*go, nowMs);
            if (go->used && go->despawnMs && go->goType != 3) go->despawnMs = nowMs;   // WoWVita step 4: the bobber goes once looted
        }
        // WoWVita step 4: an emptied corpse is no longer lootable (UNIT_DYNAMIC_FLAGS), as on the original
        if (Entity* c = (lootGuid_ >> 48) != 0xF110 ? world_.entity(lootGuid_) : nullptr)
            if (c->objType == 3 && c->dead && (c->looted || (!c->lootMoney && std::all_of(c->loot, c->loot + c->lootCount, [](const LootSlotState& s) { return s.taken; })))) {   // (or it had nothing)
                FieldSet f;
                f.set(UF::UNIT_DYNAMIC_FLAGS, 0);
                UpdateBuilder u;
                addValues(u, c->guid, f);
                sendUpdateObject(u.finish());
            }
        lootGuid_ = 0;
        return;
    }
}

void OfflineSession::handleChat(const Bytes& data, uint32_t nowMs) {
    Reader r(data);
    const uint32_t type = r.u32();
    r.u32();   // language
    std::string to, text;
    if (type == 6 || type == 14) { to = r.cstr(); text = r.cstr(); }
    else text = r.cstr();
    if (r.bad) return;
    {   // a developer command (offline only; the client never sends it to a remote world)
        std::string dev;
        for (char c : text) if (c != ' ' && c != '\t') dev += (char)std::tolower((unsigned char)c);
        if (dev == ".devtreatbunny") {
            if (Entity* pl = world_.player()) world_.toggleCosmeticCompanion(*pl, 721, 0, nowMs);
            return;
        }
    }
    // WoWVita: Microbot WoW's ".z" commands (the game's Allies page sends them on a server too)
    if (text.rfind(".z", 0) == 0 && (text.size() == 2 || text[2] == ' ')) {
        companionCommand(text.size() > 3 ? text.substr(3) : "", nowMs);
        return;
    }
    if (text.rfind(".dbg", 0) == 0 && (text.size() == 4 || text[4] == ' ')) {   // the test mode
        debugCommand(text.size() > 5 ? text.substr(5) : "", nowMs);
        return;
    }
    // WoWVita: ".rep" - what the offline rules see of this character (race, faction template, level, the reputations that matter)
    if (text == ".rep" || text == "/rep") {
        if (Entity* pl = world_.player()) {
            char b[200];
            snprintf(b, sizeof b, ".rep: race %u class %u level %u faction template %u hp %d/%d", world_.profileOf(*pl).race, world_.profileOf(*pl).cls,
                     (unsigned)pl->level, (unsigned)pl->faction, (int)pl->hp, (int)pl->maxHp);
            sendChat(0x0A, 0, b);
            int shown = 0;
            for (const auto& [id, f] : data_->factionEntries) {
                if (f.repListId < 0 || f.repListId >= kRepListMax || shown >= 14) continue;
                const World::RepState& r = world_.rep[(size_t)f.repListId];
                const int32_t total = world_.baseReputation(f) + (r.known ? r.standing : 0);
                const uint8_t rank = World::repRankOf(total);
                if (r.standing == 0 && !(r.flags & 2) && rank >= 4) continue;
                snprintf(b, sizeof b, "faction %u: total %d (rank %u) flags %u", id, (int)total, (unsigned)rank, (unsigned)r.flags);
                sendChat(0x0A, 0, b);
                ++shown;
            }
        }
        return;
    }
    if (type == 1) {   // party
        world_.handlePartyChat(text, nowMs);
        sendChat(0x01, playerGuid_, text);
    } else if (type == 0) {   // say (local echo: there are no other players)
        sendChat(0x00, playerGuid_, text);
    }
}

// ---------------------------------------------------------------- WoWVita: companions as on Microbot WoW (".z ...")
namespace {
std::vector<std::string> words(const std::string& t) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : t) {
        if (c == ' ' || c == '\t') { if (!cur.empty()) out.push_back(cur); cur.clear(); continue; }
        cur += (char)((c >= 'A' && c <= 'Z') ? c - 'A' + 'a' : c);
    }
    if (!cur.empty()) out.push_back(cur);
    return out;
}
uint8_t classByName(const std::string& w) {
    static const struct { const char* n; uint8_t c; } k[] = {{"warrior", 1}, {"paladin", 2}, {"hunter", 3}, {"rogue", 4},
        {"priest", 5}, {"shaman", 7}, {"mage", 8}, {"warlock", 9}, {"druid", 11}};
    for (const auto& x : k) if (w == x.n) return x.c;
    return 0;
}
int roleByName(const std::string& w) {   // Microbot's roles -> the offline core's
    if (w == "tank") return (int)Role::Tank;
    if (w == "healer" || w == "heal" || w == "heals") return (int)Role::Healer;
    if (w == "mdps" || w == "melee") return (int)Role::Dps;
    if (w == "rdps" || w == "ranged") return (int)Role::Caster;
    return -1;
}
uint8_t raceByName(const std::string& w) {
    static const struct { const char* n; uint8_t r; } k[] = {{"human", 1}, {"orc", 2}, {"dwarf", 3}, {"nightelf", 4},
        {"undead", 5}, {"tauren", 6}, {"gnome", 7}, {"troll", 8}};
    for (const auto& x : k) if (w == x.n) return x.r;
    return 0;
}
const char* roleWord(uint8_t r) {
    switch ((Role)r) {
        case Role::Tank: return "tank";
        case Role::Healer: return "healer";
        case Role::Dps: return "mdps";
        case Role::Caster: return "rdps";
    }
    return "?";
}
const char* modeWord(const Entity& b) {
    if (b.pausedUntilMs) return "paused";
    if (b.comeStay) return "coming, then staying";
    switch (b.tacticalMode) {
        case 0: return "following, not fighting";
        case 1: return "following and fighting";
        case 2: return "staying";
        default: return "falling back";
    }
}
// "[not] <role|dps|class>" at words[from..]: which companions an order is for
struct Who {
    bool any = true, invert = false;
    int role = -1;            // Role, or 10 = any dps
    uint8_t cls = 0;
    bool match(const Entity& b, uint8_t bcls) const {
        if (any) return true;
        bool m = cls ? bcls == cls
                     : role == 10 ? (b.botRole == (uint8_t)Role::Dps || b.botRole == (uint8_t)Role::Caster)
                                  : b.botRole == (uint8_t)role;
        return invert ? !m : m;
    }
};
Who whoOf(const std::vector<std::string>& w, size_t from, std::string* bad) {
    Who o;
    for (size_t i = from; i < w.size(); ++i) {
        if (w[i] == "not") { o.invert = true; continue; }
        if (w[i] == "dps") { o.any = false; o.role = 10; continue; }
        const int r = roleByName(w[i]);
        if (r >= 0) { o.any = false; o.role = r; continue; }
        const uint8_t c = classByName(w[i]);
        if (c) { o.any = false; o.cls = c; continue; }
        if (bad) *bad = w[i];
    }
    return o;
}
}  // namespace

std::string OfflineSession::creatureName(const Entity& e) const {
    const CreatureTemplate* t = data_ ? data_->creature(e.entry) : nullptr;
    return t && !t->name.empty() ? loc(LocSurface::Creature, e.entry, LocField::Name, t->name)
                                  : std::string("your target");
}

std::string OfflineSession::companionLine(int i) const {
    const Entity* b = world_.bot(i);
    if (!b) return std::string();
    const CharacterProfile& p = world_.botProfile(i);
    char line[160];
    const char* spec = p.skinLook[0] == 1 || p.skinLook[0] == 3 ? companionSpecName(p.cls, p.skinLook[1]) : "";
    snprintf(line, sizeof line, "%s - level %u %s%s%s, %s: %s, %d%% health", p.name.c_str(), (unsigned)b->level, spec,
             *spec ? " " : "", companionClassName(p.cls), roleWord(b->botRole), modeWord(*b),
             b->maxHp ? (int)(100 * std::max<int32_t>(0, b->hp) / (int32_t)b->maxHp) : 0);
    return line;
}

bool OfflineSession::hireCompanion(uint8_t cls, int role, uint8_t race, int gender, uint32_t nowMs, int spec, uint64_t innkeeper) {
    auto say = [&](const std::string& t) { sendChat(0x0A, 0, t); };
    if (!cls || !std::strcmp(companionClassName(cls), "?")) { say("Companions: no such class."); return false; }
    const bool horde = playerHorde();
    if (!companionClassForFaction(cls, horde)) {
        say(std::string("Companions: ") + (cls == 2 ? "paladins are Alliance only." : "shamans are Horde only."));
        return false;
    }
    const Entity* inn = innkeeper ? world_.entity(innkeeper) : nullptr;
    const Entity* player = world_.player();
    if (!innkeeper && player) {
        float nearest = 15.0f;
        for (int i = 0; i < kMaxEntities; ++i) {
            const Entity* e = world_.byIndex(i);
            if (!e || !e->used || !e->alive() || !isInnkeeper(*e)) continue;
            const float d = std::hypot(e->x - player->x, e->y - player->y);
            if (d < nearest) { nearest = d; inn = e; }
        }
    }
    if (!player || !inn || !inn->alive() || !isInnkeeper(*inn) ||
        std::hypot(inn->x - player->x, inn->y - player->y) >= 15.0f) {
        say("Companions: hire them at an innkeeper (stand next to one)."); return false;
    }
    const uint16_t eligible = recruitmentClassPool(recruitmentPool(data_, inn, world_.currentMap(), horde), cls, horde);
    if (!eligible || (race && (race > 8 || !(eligible & (1u << race))))) {
        say("Companions: that contract is not available here."); return false;
    }
    if (!race) {
        static std::mt19937 recruitmentRng(std::random_device{}());
        race = selectRecruitmentRace(eligible, recruitmentRng);
    }
    int slot = -1;
    for (int i = 0; i < kMaxParty && slot < 0; ++i)
        if (!world_.bot(i)) slot = i;
    if (slot < 0) { say("Companions: your party is full (four companions). Dismiss one first: target it, .z remove."); return false; }
    const int cap = companionCap();
    if (world_.botCount() >= cap) {
        say("Companions: you can lead " + std::to_string(cap) + " for now. The Basics quests (innkeepers) let you lead more.");
        return false;
    }
    Role r = role >= 0 ? (Role)role : spec >= 0 ? companionSpecRole(cls, spec) : companionDefaultRole(cls);
    if (!companionCanFill(cls, r)) {
        say(std::string("Companions: a ") + companionClassName(cls) + " cannot be a " + roleWord((uint8_t)r) + ".");
        return false;
    }
    if (spec >= 0 && companionPickSpec(cls, r, spec) != spec) {
        say(std::string("Companions: a ") + companionSpecName(cls, spec) + " " + companionClassName(cls) + " is not a " +
            roleWord((uint8_t)r) + ".");
        return false;
    }
    const Entity* me = world_.player();
    const uint32_t cost = companionHireCost(world_.botCount(), me ? me->level : 1);
    if (!me || me->money < cost) { say("Companions: the hiring fee is " + money(cost) + "; you do not have enough."); return false; }
    // a name nobody in the party has
    static const char* kMale[] = {"Brom", "Rik", "Taldor", "Garen", "Hask", "Dorn", "Varric", "Osric", "Tobin", "Kael"};
    static const char* kFemale[] = {"Elara", "Mira", "Lyss", "Sena", "Kira", "Tavi", "Wren", "Isolde", "Nessa", "Brina"};
    const uint8_t g = gender < 0 ? (uint8_t)((slot + cls) & 1) : (uint8_t)gender;
    std::string name;
    for (int k = 0; k < 10 && name.empty(); ++k) {
        const unsigned at = ((unsigned)cls * 3u + (unsigned)slot + (unsigned)k) % 10u;
        const char* n = g ? kFemale[at] : kMale[at];
        bool taken = world_.playerProfile().name == n;
        for (int i = 0; i < kMaxGroup; ++i) taken = taken || (world_.bot(i) && world_.botProfile(i).name == n);
        if (!taken) name = n;
    }
    if (name.empty()) name = "Companion";
    CharacterProfile p;
    if (!data_ || !companionProfile(*data_, cls, r, race, g, me->level, name, p, spec, horde)) {
        say("Companions: cannot make that companion.");
        return false;
    }
    if (!world_.hireBot(slot, p, nowMs)) { say("Companions: no room in the world for another one."); return false; }
    world_.player()->money -= cost;
    sendSelfFields();
    Entity* b = world_.bot(slot);
    UpdateBuilder u;
    addBotCreate(u, *b, world_.botProfile(slot), world_.mountDisplayOf(*b));
    sendUpdateObject(u.finish());
    sendPartyList();
    sendPartyStats();
    sendTransmogState(0);
    say("Companions: " + name + " the " + companionSpecName(cls, p.skinLook[1]) + " " + companionClassName(cls) + " (" +
        roleWord((uint8_t)r) + ") joins you for " + money(cost) + ".");
    speakCompanion(slot, CompanionDialogue::HireAccepted, nowMs);
    basicsEvent(1, nowMs);   // The Basics I: hire a companion
    saveSoon_ = true;
    if (trace) trace(("companion hired: slot " + std::to_string(slot) + " " + companionLine(slot)).c_str());
    return true;
}

bool OfflineSession::dismissCompanion(int slot, uint32_t nowMs) {
    (void)nowMs;
    const Entity* b = world_.bot(slot);
    if (!b) return false;
    const uint64_t guid = b->guid;
    const std::string name = world_.botProfile(slot).name;
    if (!world_.dismissBot(slot)) return false;
    if (target_ == guid) target_ = 0;
    Writer w;
    w.u64(guid);
    send(0x0AA, w.b);   // SMSG_DESTROY_OBJECT
    sendPartyList();
    sendTransmogState(0);
    sendChat(0x0A, 0, "Companions: " + name + " leaves your party.");
    saveSoon_ = true;
    if (trace) trace(("companion dismissed: slot " + std::to_string(slot) + " " + name).c_str());
    return true;
}

void OfflineSession::companionCommand(const std::string& args, uint32_t nowMs) {
    const std::vector<std::string> w = words(args);
    auto say = [&](const std::string& t) { sendChat(0x0A, 0, t); };
    const std::string c = w.empty() ? "help" : w[0];
    if (trace) trace((".z " + args).c_str());
    const int targetSlot = world_.botSlotOf(target_);
    Entity* tgt = world_.entity(target_);
    // ---- hiring
    if (c == "add" || c == "hire") {
        uint8_t cls = 0;
        int role = -1, gender = -1, spec = -1;
        std::string specWord;
        for (size_t i = 1; i < w.size(); ++i) {
            if (!cls && classByName(w[i])) cls = classByName(w[i]);
            else if (roleByName(w[i]) >= 0) role = roleByName(w[i]);
            else if (w[i] == "dps") role = -3;
            else if (raceByName(w[i])) { say("Companions: race is determined by the settlement."); return; }
            else if (w[i] == "male") gender = 0;
            else if (w[i] == "female") gender = 1;
            else specWord = w[i];
        }
        if (cls && !specWord.empty()) {
            spec = companionSpecByName(cls, specWord);
            if (spec < 0) { say("Companions: '" + specWord + "' is not a " + companionClassName(cls) + " spec."); return; }
        }
        if (cls && role == -3) role = companionCanFill(cls, Role::Caster) && !companionCanFill(cls, Role::Dps) ? (int)Role::Caster
                                    : (int)Role::Dps;
        if (!cls && role >= 0) {   // ".z add <role>": a class that does it (Microbot picks one too)
            const bool horde = playerHorde();
            static const uint8_t kFor[4] = {1, 5, 4, 8};
            cls = kFor[role & 3];
            if (role == (int)Role::Healer && !horde) cls = 5;
        }
        if (!cls) { say("Companions: .z add <class> [tank|healer|mdps|rdps] [spec] [male|female]"); return; }
        hireCompanion(cls, role < 0 ? -1 : role, 0, gender, nowMs, spec);
        return;
    }
    if (c == "remove" || c == "dismiss") {
        if (targetSlot < 0) { say("Companions: target the companion to dismiss first."); return; }
        dismissCompanion(targetSlot, nowMs);
        return;
    }
    if (c == "who") {
        if (!world_.botCount()) { say("Companions: none. Hire one at an innkeeper or with .z add <class> <role>."); say(companionStatus()); return; }
        for (int i = 0; i < kMaxGroup; ++i)
            if (world_.bot(i)) say(companionLine(i));
        if (const Entity* f = world_.entity(world_.focusGuid)) say("Focus: " + std::string(f->alive() ? "" : "(dead) ") + creatureName(*f));
        if (const Entity* x = world_.entity(world_.ccGuid)) say("Crowd control: " + creatureName(*x));
        say(companionStatus());
        return;
    }
    if (c == "help") {
        say("Companions (.z): start, stop, pull, aoe, come, stay, comestay, move, follow, unfollow, pause [sec], unpause, "
            "set <role>, focusmark, ccmark, clear, toggle aoe, add <class> <role>, remove, who. "
            "Orders take a role or class: .z stay healer, .z come not tank. In a raid they reach the raid's allies too; "
            ".z lockouts lists your raid lockouts.");
        return;
    }
    if (c == "lockouts" || c == "lockout") { say(g_realm.raidLockouts ? raidLockText() : "Raid lockouts are off (Settings > Realm)."); return; }
    if (c == "transfer" || c == "untransfer") { say("Companions: single player has no other players to give them to."); return; }
    if (c == "toggle" && w.size() > 1 && (w[1] == "helm" || w[1] == "cloak")) { say("Companions: done."); return; }
    if (!world_.groupCount()) { say("Companions: you have none. Hire one at an innkeeper or with .z add <class> <role>."); return; }
    // ---- behaviour
    if (c == "set") {
        const int r = w.size() > 1 ? (w[1] == "dps" ? -2 : roleByName(w[1])) : -1;
        if (targetSlot < 0) { say("Companions: target the companion first, then .z set <tank|healer|mdps|rdps>."); return; }
        Entity* b = world_.bot(targetSlot);
        CharacterProfile& p = world_.botProfile(targetSlot);
        Role want = r >= 0 ? (Role)r : companionDefaultRole(p.cls);
        if (r == -2) want = companionCanFill(p.cls, Role::Dps) ? Role::Dps : Role::Caster;
        if (r == -1 && w.size() > 1) { say("Companions: roles are tank, healer, dps, mdps, rdps."); return; }
        if (!companionCanFill(p.cls, want)) {
            say(p.name + " cannot be a " + roleWord((uint8_t)want) + " (" + companionClassName(p.cls) + ").");
            return;
        }
        CharacterProfile np;
        if (p.skinLook[0] == 1 && data_ &&
            companionProfile(*data_, p.cls, want, p.race, p.gender, p.level, p.name, np, p.skinLook[1], playerHorde())) {
            p.skinLook[1] = np.skinLook[1];
            // a hired one changes its kit with the role (a healer's heals first, a tank's taunt)
            p.spellCount = np.spellCount;
            p.spells = np.spells;
            b->spellCount = std::min<uint8_t>(np.spellCount, (uint8_t)b->spells.size());
            for (uint8_t k = 0; k < b->spellCount; ++k) b->spells[k] = np.spells[k];
        }
        p.role = (uint8_t)want;
        b->botRole = (uint8_t)want;
        say(p.name + " is now your " + roleWord((uint8_t)want) + ".");
        speakCompanion(targetSlot, CompanionDialogue::CommandAffirmative, nowMs);
        saveSoon_ = true;
        return;
    }
    if (c == "focusmark" || c == "ccmark") {
        if (!tgt || !tgt->alive() || tgt->objType != 3) { say("Companions: target an enemy first (single player marks your target)."); return; }
        if (c == "focusmark") { world_.focusGuid = tgt->guid; if (world_.ccGuid == tgt->guid) world_.ccGuid = 0; }
        else { world_.ccGuid = tgt->guid; if (world_.focusGuid == tgt->guid) world_.focusGuid = 0; }
        say(std::string(c == "focusmark" ? "Companions: focusing " : "Companions: leaving alone ") + creatureName(*tgt) + ".");
        if (c == "focusmark") basicsEvent(3, nowMs);   // The Basics III: a mark
        return;
    }
    if (c == "clear") {
        const bool f = w.size() < 2 || w[1] == "focusmark" || w[1] == "focus";
        const bool x = w.size() < 2 || w[1] == "ccmark" || w[1] == "cc";
        if (f) world_.focusGuid = 0;
        if (x) world_.ccGuid = 0;
        say(f && x ? "Companions: marks cleared." : f ? "Companions: focus cleared." : "Companions: crowd control cleared.");
        return;
    }
    if (c == "toggle" && w.size() > 1 && w[1] == "aoe") {
        world_.companionAoe = !world_.companionAoe;
        say(world_.companionAoe ? "Companions: area spells on." : "Companions: area spells off.");
        return;
    }
    if (c == "aoe") {
        world_.aoeNowUntilMs = nowMs + 6000;
        say(world_.companionAoe ? "Companions: area spells now." : "Companions: area spells are off (.z toggle aoe).");
        return;
    }
    if (c == "use") { say("Companions: there is nothing for them to use here."); return; }
    // ---- orders, with an optional role / class (and "not")
    size_t from = 1;
    uint32_t seconds = 0;
    if ((c == "pause" || c == "pull") && w.size() > 1 && std::isdigit((unsigned char)w[1][0])) {
        seconds = (uint32_t)std::strtoul(w[1].c_str(), nullptr, 10);
        from = 2;
    }
    std::string bad;
    const Who who = whoOf(w, from, &bad);
    if (!bad.empty()) { say("Companions: '" + bad + "' is not a role or a class."); return; }
    const Entity* pl = world_.player();
    int n = 0;
    auto each = [&](auto fn) {
        for (int i = 0; i < kMaxGroup; ++i)
            if (Entity* b = world_.bot(i))
                if (who.match(*b, world_.botProfile(i).cls)) { fn(i, *b); if (!n) speakCompanion(i, CompanionDialogue::CommandAffirmative, nowMs); ++n; }
    };
    const bool hostileTarget = tgt && tgt->alive() && tgt->objType == 3 && pl && world_.canAttack(*pl, *tgt);
    if (c == "start" || c == "attack") {
        each([&](int i, Entity& b) {
            b.pausedUntilMs = 0; b.comeStay = false;
            world_.setPartyCommand(i, 1, nowMs);
            if (hostileTarget && b.botRole != (uint8_t)Role::Healer && tgt->guid != world_.ccGuid) world_.startAttack(b, tgt->guid, nowMs);
        });
        say(hostileTarget ? "Companions: attacking " + creatureName(*tgt) + "." : "Companions: fighting with you.");
    } else if (c == "stop") {
        each([&](int i, Entity& b) { b.comeStay = false; world_.setPartyCommand(i, 0, nowMs); if (b.victim) world_.stopAttack(b, nowMs); });
        say("Companions: stopping (they follow and only defend themselves; .z start to fight again).");
    } else if (c == "pull") {
        const Entity* tank = nullptr;
        for (int i = 0; i < kMaxGroup && !tank; ++i)
            if (world_.bot(i) && world_.bot(i)->botRole == (uint8_t)Role::Tank) tank = world_.bot(i);
        if (!hostileTarget) { say("Companions: target what to pull first."); return; }
        if (!tank) { say("Companions: you have no tank to pull."); return; }
        const uint32_t hold = (seconds ? seconds : 3) * 1000u;
        for (int i = 0; i < kMaxGroup; ++i)
            if (Entity* b = world_.bot(i)) {
                if (b == tank) { b->pausedUntilMs = 0; world_.setPartyCommand(i, 1, nowMs); world_.startAttack(*b, tgt->guid, nowMs); }
                else b->pausedUntilMs = nowMs + hold;
            }
        say(world_.botProfile(world_.botSlotOf(tank->guid)).name + " pulls " + creatureName(*tgt) + "; the others wait " +
            std::to_string(hold / 1000) + " s.");
        speakCompanion(world_.botSlotOf(tank->guid), CompanionDialogue::CommandAffirmative, nowMs);
        return;
    } else if (c == "come") {
        each([&](int i, Entity& b) { b.pausedUntilMs = 0; b.comeStay = false; if (b.victim) world_.stopAttack(b, nowMs); world_.setPartyCommand(i, 0, nowMs); });
        say("Companions: coming to you (.z move or .z start lets them fight again).");
    } else if (c == "comestay") {
        each([&](int i, Entity& b) {
            b.pausedUntilMs = 0;
            if (b.victim) world_.stopAttack(b, nowMs);
            world_.setPartyCommand(i, 2, nowMs);
            if (pl) { b.comeStay = true; b.stayX = pl->x + (float)(i - 1) * 1.2f; b.stayY = pl->y - 1.0f; }
        });
        say("Companions: coming here, then staying.");
    } else if (c == "stay" || c == "unfollow" || c == "hold") {
        each([&](int i, Entity& b) { b.comeStay = false; world_.setPartyCommand(i, 2, nowMs); });
        say("Companions: staying here.");
    } else if (c == "move" || c == "follow") {
        each([&](int i, Entity& b) { b.pausedUntilMs = 0; b.comeStay = false; world_.setPartyCommand(i, 1, nowMs); });
        say("Companions: following you again (and fighting with you).");
    } else if (c == "pause") {
        each([&](int, Entity& b) { b.pausedUntilMs = seconds ? nowMs + seconds * 1000u : 0xFFFFFFFFu; b.moving = false; if (b.victim) world_.stopAttack(b, nowMs); });
        say(seconds ? "Companions: paused for " + std::to_string(seconds) + " s." : "Companions: paused (.z unpause).");
    } else if (c == "unpause") {
        each([&](int, Entity& b) { b.pausedUntilMs = 0; });
        say("Companions: unpaused.");
    } else {
        say("Companions: unknown command '" + c + "'. .z help lists them.");
        return;
    }
    if (!n) say("Companions: none of them is that role / class.");
    else basicsEvent(2, nowMs);   // The Basics II: an order
}

void OfflineSession::handleDeath(uint16_t op, const Bytes& data, uint32_t nowMs) {
    (void)data;
    Entity* p = world_.player();
    if (!p) return;
    if (op == CMSG_REPOP_REQUEST) {   // vMaNGOS Player::BuildPlayerRepop + RepopAtGraveyard
        if (!p->dead) { errorLine("You are not dead.", nowMs); return; }
        if (ghost_) return;
        bool transportRelease = mapId_ == 369 && onShip_;   // the tram: no corpse on the track either
        if (onShip_ && !transportRelease) {
            if (!shipsBuilt_) buildShips();
            for (const Ship& sh : ships_) if (sh.guid == onShip_) transportRelease = true;
        }
        if (transportRelease) {   // release from a ship/tram: alive at the nearest graveyard, no corpse at sea
            onShip_ = 0;
            const SafeLoc* g = world_.closestGraveyard(mapId_, p->x, p->y, world_.zoneId);
            resurrect(100, false, nowMs);
            if (g && g->map == mapId_) ghostTeleport(g->x, g->y, g->z, nowMs);
            else if (g && data_->hasMap(g->map)) transferTo(g->map, g->x, g->y, g->z, p->o, nowMs);
            return;
        }
        ghost_ = true;
        p->hp = 1;
        p->victim = 0;
        corpse_.set = true;
        corpse_.map = mapId_; corpse_.x = p->x; corpse_.y = p->y; corpse_.z = p->z;
        world_.playerGhost = true;   // (step 8: a companion healer finds the body)
        world_.playerCorpseSet = true;
        world_.playerCorpse[0] = p->x; world_.playerCorpse[1] = p->y; world_.playerCorpse[2] = p->z;
        world_.playerCorpseMap = mapId_;
        corpse_.reclaimAtMs = nowMs + kCorpseReclaimDelay;
        sendSelfFields();
        sendGhostState(true);
        corpseSent_ = false;
        sendCorpse();   // (parity pass: the body is left behind)
        Writer w;
        w.u32(kCorpseReclaimDelay);
        send(SMSG_CORPSE_RECLAIM_DELAY, w.b);
        const SafeLoc* g = world_.closestGraveyard(mapId_, p->x, p->y, world_.zoneId);
        if (!g) {   // (no safelocs.txt from the converter: the ghost stays where it died)
            sendChat(0x0A, 0, "You are a ghost. Reclaim your corpse to return to life.");
            return;
        }
        if (g->map == mapId_) ghostTeleport(g->x, g->y, g->z, nowMs);
        else if (data_->hasMap(g->map)) transferTo(g->map, g->x, g->y, g->z, p->o, nowMs);
        if (trace) {
            char b[128];
            snprintf(b, sizeof b, "death: ghost to the graveyard on map %u at %.0f %.0f", (unsigned)g->map, g->x, g->y);
            trace(b);
        }
        return;
    }
    if (op == CMSG_RECLAIM_CORPSE) {   // within 39 yd of the body, once the delay is over
        if (!ghost_ || !corpse_.set) return;
        const float d = std::hypot(p->x - corpse_.x, p->y - corpse_.y);
        if (corpse_.map != mapId_ || d > 39.0f || nowMs < corpse_.reclaimAtMs) return;
        resurrect(50, false, nowMs);
        return;
    }
    if (op == 0x21C) {   // CMSG_SPIRIT_HEALER_ACTIVATE: alive at the graveyard, with resurrection sickness
        Reader r(data);
        const uint64_t npc = r.u64();
        const Entity* v = world_.entity(npc);
        if (!ghost_ || !v || !(v->npcFlags & 0x20u) || std::hypot(v->x - p->x, v->y - p->y) > 15.0f) return;
        resurrect(50, true, nowMs);
    }
}

void OfflineSession::sendGhostState(bool ghost) {   // the ghost aura's run speed and water walking
    Entity* p = world_.player();
    if (!p) return;
    Writer w;
    w.packedGuid(p->guid);
    w.u32(moveCounter_++);
    send(ghost ? 0x0DE : 0x0DF, w.b);   // SMSG_MOVE_WATER_WALK / LAND_WALK
    if (const SpellInfo* gs = data_ ? data_->spellInfo(8326) : nullptr) {   // Ghost (and the night elf's Wisp Spirit)
        (void)gs;
        if (ghost) {
            p->dead = false;   // (castSpell needs a living caster: the aura goes on, the ghost stays dead)
            world_.castSpell(*p, 8326, p->guid, nullptr, 0, true, 0);
            if (world_.playerProfile().race == 4) world_.castSpell(*p, 20584, p->guid, nullptr, 0, true, 0);
            p->dead = true;
        } else {
            world_.removeSpellAura(*p, 8326, 0);
            world_.removeSpellAura(*p, 20584, 0);
        }
    }
}

void OfflineSession::ghostTeleport(float x, float y, float z, uint32_t nowMs) {
    Entity* p = world_.player();
    if (!p) return;
    world_.teleportPlayer(x, y, z, p->o);
    Writer w;
    w.packedGuid(p->guid);
    w.u32(moveCounter_++);
    w.u32(0);
    w.u32(nowMs);
    w.f32(x); w.f32(y); w.f32(z); w.f32(p->o);
    w.u32(0);
    send(MSG_MOVE_TELEPORT_ACK, w.b);
}

// Player::ResurrectPlayer: health and mana at the percent; at a spirit healer resurrection sickness from level 11
// (Death.SicknessLevel), lasting a minute a level under 20
// parity pass: the player's body as a corpse object (vMaNGOS Player::CreateCorpse; CORPSE_FIELD_*), until it rises
void OfflineSession::sendCorpse() {
    Entity* p = world_.player();
    if (!p || !corpse_.set || corpse_.map != mapId_ || corpseSent_) return;
    const CharacterProfile& pr = world_.playerProfile();
    const uint64_t g = kCorpseGuid;
    Writer b;
    b.u8(kUpdateCreate2);
    b.packedGuid(g);
    b.u8(7);                                   // object type: corpse
    b.u8((uint8_t)(kUfHighGuid | kUfAll | kUfPosition));
    b.f32(corpse_.x); b.f32(corpse_.y); b.f32(corpse_.z); b.f32(p->o);
    b.u32(0); b.u32(1);
    FieldSet f;
    f.set(UF::OBJECT_GUID, (uint32_t)g); f.set((uint16_t)(UF::OBJECT_GUID + 1), (uint32_t)(g >> 32));
    f.set(UF::OBJECT_TYPE, 0x81);              // object | corpse
    f.set(UF::OBJECT_SCALE_X, 0x3F800000u);
    f.set(6, (uint32_t)p->guid); f.set(7, (uint32_t)(p->guid >> 32));   // CORPSE_FIELD_OWNER
    uint32_t bits;
    std::memcpy(&bits, &p->o, 4); f.set(8, bits);
    std::memcpy(&bits, &corpse_.x, 4); f.set(9, bits);
    std::memcpy(&bits, &corpse_.y, 4); f.set(10, bits);
    std::memcpy(&bits, &corpse_.z, 4); f.set(11, bits);
    f.set(12, nativeDisplay(pr.race, pr.gender));                         // DISPLAY_ID
    for (int s = 0; s < 19; ++s) {                                         // ITEM: display | inventory type << 24
        const ItemTemplate* it = pr.equipment[(size_t)s] ? data_->item(pr.equipment[(size_t)s]) : nullptr;
        if (it && s != 3 && s != 18) f.set((uint16_t)(13 + s), it->displayId | (it->inventoryType << 24));
    }
    f.set(32, ((uint32_t)pr.race << 8) | ((uint32_t)pr.gender << 16) | ((uint32_t)pr.skin << 24));   // BYTES_1
    f.set(33, (uint32_t)pr.face | ((uint32_t)pr.hairStyle << 8) | ((uint32_t)pr.hairColor << 16) | ((uint32_t)pr.facialHair << 24));
    f.set(35, 0x04);                                                       // FLAGS: CORPSE_FLAG_UNK2 (a player's body)
    writeFields(b, f);
    UpdateBuilder u;
    u.raw(b.b);
    sendUpdateObject(u.finish());
    corpseSent_ = true;
}

void OfflineSession::removeCorpse() {
    if (!corpseSent_) return;
    Writer w; w.u64(kCorpseGuid);
    send(0x0AA, w.b);   // SMSG_DESTROY_OBJECT
    corpseSent_ = false;
}

void OfflineSession::resurrect(int percent, bool sickness, uint32_t nowMs) {
    Entity* p = world_.player();
    if (!p) return;
    sendGhostState(false);
    ghost_ = false;
    removeCorpse();
    corpse_.set = false;
    world_.playerGhost = false;
    world_.playerCorpseSet = false;
    world_.playerResOffer = World::ResOffer();
    world_.revive(*p, percent, nowMs);
    if (world_.useSpellEngine()) world_.restorePets(nowMs);   // (bug pass: ResummonPetTemporaryUnSummonedIfAny)
    // Player::ResurrectPlayer: mana and energy come back by the same percent, rage is empty
    p->power = (p->powerType == 0 || p->powerType == 3) ? (int32_t)(p->maxPower * (uint32_t)percent / 100) : p->powerType == 1 ? 0 : p->power;
    if (sickness) world_.durabilityLossAll(0.25, true);   // vMaNGOS HandleSpiritHealerActivateOpcode: 25 %, the bags too
    if (sickness && g_realm.deathSickness && p->level >= 11 && data_ && data_->spellInfo(15007)) {   // (realm rule)
        world_.castSpell(*p, 15007, p->guid, nullptr, nowMs, true, 0);
        if (p->level < 20)
            if (UnitSpellState* st = world_.spellStateIfMutable(*p))
                for (int i = 0; i < st->auraCount; ++i)
                    if (st->auras[i].spell == 15007) st->auras[i].endMs = nowMs + (uint32_t)(p->level - 10) * 60000u;
    }
    sendSelfFields();
}

// ---- parity sweep 4: the world's own effects on the player (vMaNGOS Player::Update: mirror timers, CheckAreaExploreAndOutdoor,
// UpdateZone's rest, RestTickUpdate)
uint32_t OfflineSession::playerFlags() const {
    return (ghost_ ? 0x10u : 0u) | (world_.playerProfile().restType ? 0x20u : 0u);   // PLAYER_FLAGS_GHOST, PLAYER_FLAGS_RESTING
}
uint32_t OfflineSession::playerBytes2() const {
    const CharacterProfile& pr = world_.playerProfile();
    const uint32_t restState = pr.restBonus > 10.0f ? 1u : 2u;   // REST_STATE_RESTED / NORMAL (the XP bar's colour)
    return (uint32_t)pr.facialHair | ((uint32_t)pr.bankBagsBought << 16) | (restState << 24);   // byte 2: the bank bag slots bought
}
uint32_t OfflineSession::playerBytes3() const {   // remainders 22 (F11): SetDrunkValue's field (the client sways from it)
    const CharacterProfile& pr = world_.playerProfile();
    return (uint32_t)pr.gender | ((uint32_t)pr.drunk & 0xFFFEu);
}

void OfflineSession::sendMirror(uint32_t type, uint32_t value, uint32_t max, int32_t scale, uint32_t spell) {   // SMSG_START_MIRROR_TIMER
    Writer w; w.u32(type); w.u32(value); w.u32(max); w.u32((uint32_t)scale); w.u8(0); w.u32(spell);
    send(0x1D9, w.b);
}
void OfflineSession::stopMirror(uint32_t type) { Writer w; w.u32(type); send(0x1DB, w.b); }

void OfflineSession::environmentTick(uint32_t nowMs) {
    Entity* p = world_.player();
    if (!p || !data_ || !world_.useSpellEngine()) return;
    const uint32_t dt = envLastMs_ ? std::min<uint32_t>(nowMs - envLastMs_, 1000) : 0;
    envLastMs_ = nowMs;
    CharacterProfile& pr = world_.playerProfileMutable();
    // T4: exploration re-checked every tick (the bit makes repeats free) - crossing a subarea as a
    // ghost or on a taxi no longer consumes the discovery; the first alive/on-ground tick grants it
    if (!ghost_ && world_.areaId) world_.exploreArea(world_.areaId, nowMs);
    // rest: an inn while inside its trigger, a capital of our side (AREA_FLAG_CAPITAL, the zone's team ours)
    if ((envRestCheckMs_ += dt) >= 1000) {
        envRestCheckMs_ = 0;
        uint8_t type = 0;
        if (!ghost_ && p->alive()) {
            // T4: scan the taverns instead of trusting the entry packet - login/hearth/teleport into
            // an inn is resting at once, and city rest is never downgraded by an inn inside it
            const WorldData::AreaInfo* z = data_->areaInfo(world_.zoneId);
            const bool horde = pr.race == 2 || pr.race == 5 || pr.race == 6 || pr.race == 8;
            const bool ownCapital = world_.zoneId == (horde ? 1637u : 1519u) || world_.zoneId == (horde ? 1638u : 1537u) ||
                                    world_.zoneId == (horde ? 1497u : 1657u);
            if (z && (z->flags & 0x100u) && ownCapital) type = 2;
            else {
                for (const auto& [id, t] : data_->taverns)
                    if (world_.inTavern(id)) { type = 1; world_.restTrigger = id; break; }
                if (!type) world_.restTrigger = 0;
            }
        }
        if (type != pr.restType) { pr.restType = type; world_.restDirty_ = true; sendSelfFields(); }
        world_.restTick(1000);
    }
    if (world_.drunkDirty_) {   // remainders 22 (F11): drank, or sobered a step
        world_.drunkDirty_ = false;
        FieldSet f;
        f.set(UF::PLAYER_BYTES_3, playerBytes3());
        UpdateBuilder u;
        addValues(u, p->guid, f);
        sendUpdateObject(u.finish());
    }
    if (world_.restDirty_) {
        world_.restDirty_ = false;
        FieldSet f;
        f.set(UF::PLAYER_REST_STATE_EXPERIENCE, (uint32_t)pr.restBonus);
        f.set(UF::PLAYER_BYTES_2, playerBytes2());
        f.set(UF::PLAYER_FLAGS, playerFlags());
        UpdateBuilder u;
        addValues(u, p->guid, f);
        sendUpdateObject(u.finish());
    }
    // the mirror timers: breath (60 s with the head under liquid), fatigue (60 s in deep water, surface
    // included; a ghost's expiry sends it to the graveyard), lava (first pulse 1 s, then every 2 s)
    const bool alive = p->alive() && !p->flying && g_realm.drowning;
    float lvl = 0.0f;
    uint8_t lf = 0xFF;
    const bool liquid = (alive || ghost_) && world_.liquidInfo && world_.liquidInfo(p->x, p->y, p->z + 2.0f, &lvl, &lf) && lf != 0xFF;
    const uint8_t kind = liquid ? (lf & 0x03) : 0xFF;
    const bool water = liquid && (kind == 0 || kind == 1);
    const uint32_t breathMax = world_.breathIntervalMs();
    const bool under = alive && !ghost_ && liquid && world_.underwaterForBreath(*p, lvl) && breathMax > 0;   // T3: any liquid drowns
    const bool deep = liquid && water && (lf & 0x04) && !onShip_ && !p->flying && g_realm.drowning && (p->alive() || ghost_);
    // (Player::UpdateMirrorTimers: the ENVIRONMENTAL timer runs for magma and for slime alike and hurts as DAMAGE_LAVA; only a
    // liquid entry with a SpellId - Naxxramas's, map 533 here - is exempt, its spell does the damage instead)
    const bool lava = alive && !ghost_ && liquid && (kind == 2 || (kind == 3 && world_.currentMap() != 533)) && lvl > p->z - 0.1f;
    auto timer = [&](Mirror& m, uint32_t type, bool on, uint32_t maxMs, bool stopWhenOff, auto pulse) {
        // MirrorTimer::SetDuration keeps the elapsed time, not the remaining: an interval
        // change mid-drain moves the remaining by the whole change in duration, and the bar
        // is resent at the new duration (a MOD_WATER_BREATHING aura gained under Water
        // Breathing restarts it full, its elapsed having refilled to nothing)
        if (m.maxMs && m.maxMs != maxMs) {
            const uint32_t elapsed = m.maxMs > m.ms ? m.maxMs - m.ms : 0;
            m.ms = maxMs > elapsed ? maxMs - elapsed : 0;
            if (!m.ms) m.pulseMs = 2000;   // elapsed past the new duration: the pulse is due
            if (!stopWhenOff && (m.active || (!on && elapsed > 0))) sendMirror(type, m.ms, maxMs, on ? -1 : 10);
        }
        m.maxMs = maxMs;
        if (on) {
            if (!m.active) { m.active = true; if (m.ms > maxMs) m.ms = maxMs; sendMirror(type, m.ms, maxMs, -1); }
            if (m.ms > dt) m.ms -= dt;
            else {
                const bool first = m.ms > 0;   // T3: the expiration pulse is immediate, then every 2 s
                m.ms = 0;
                if (first) { m.pulseMs = 0; pulse(); }
                else if ((m.pulseMs += dt) >= 2000) { m.pulseMs = 0; pulse(); }
            }
        } else if (stopWhenOff) {   // T3: out of the liquid (or dead): the bar stops, it does not refill on land
            if (m.active) { m.active = false; stopMirror(type); }
            m.ms = maxMs; m.pulseMs = 0;
        } else if (m.active || m.ms < maxMs) {
            if (m.active) { m.active = false; m.pulseMs = 0; sendMirror(type, m.ms, maxMs, 10); }
            m.ms = std::min(maxMs, m.ms + dt * 10);
            if (m.ms >= maxMs) { m.ms = maxMs; stopMirror(type); }
        }
    };
    const uint32_t lvlRand = (uint32_t)std::max(1, (int)p->level - 1);
    // with no interval (Water Breathing) the old duration stands and the bar refills toward it
    timer(breath_, 1, under, breathMax ? breathMax : (breath_.maxMs ? breath_.maxMs : 60000), !liquid || !p->alive(),
          [&] { world_.environmentalDamage(1, p->maxHp / 5 + world_.rng().below(lvlRand + 1), nowMs); });
    timer(fatigue_, 0, deep, 60000, !liquid || (!p->alive() && !ghost_), [&] {
        if (ghost_) {   // T3: fatigue expiry teleports the ghost to the graveyard (RepopAtGraveyard)
            if (const SafeLoc* g = world_.closestGraveyard(mapId_, p->x, p->y, world_.zoneId)) {
                if (g->map == mapId_) ghostTeleport(g->x, g->y, g->z, nowMs);
                else if (data_->hasMap(g->map)) transferTo(g->map, g->x, g->y, g->z, p->o, nowMs);
            }
            fatigue_.ms = 60000;
        } else world_.environmentalDamage(0, p->maxHp / 5 + world_.rng().below(lvlRand + 1), nowMs);
    });
    if (lava) {   // T3: environmental timer max 1 s - first tick at 1 s, then every 2 s
        lavaPulseMs_ += (int32_t)dt;
        if (lavaPulseMs_ >= 1000) { lavaPulseMs_ -= 2000; world_.environmentalDamage(3, 605 + world_.rng().below(6), nowMs); }
    } else lavaPulseMs_ = std::max<int32_t>(0, lavaPulseMs_ - (int32_t)dt * 10);   // regenerates 10x out of the hazard
    {   // remainders 11 (T3): Naxxramas slime (LiquidType 21, SpellId 28801) - its own query,
        // because upstream casts it whether or not drowning is on and even flying low through
        // it; surface above the feet is in/under, on the surface (water-walking) is not
        float slvl = 0.0f;
        uint8_t slf = 0xFF;
        const bool slime = !ghost_ && p->alive() && world_.currentMap() == 533 && world_.liquidInfo &&
                           world_.liquidInfo(p->x, p->y, p->z + 2.0f, &slvl, &slf) && slf != 0xFF &&
                           (slf & 0x03) == 3 && slvl > p->z;
        world_.naxxSlimeTick(*p, slime, nowMs);
    }
    // T3: the Feign Death bar (mirror type 2) mirrors the aura: sent when feigning starts (or the
    // aura is refreshed), stopped when it ends for any reason; running out kills (offline_spells.cpp)
    uint32_t feignSpell = 0, feignLeft = 0, feignMax = 0;
    if (!ghost_ && world_.feignMirror(nowMs, &feignSpell, &feignLeft, &feignMax)) {
        const uint32_t endMs = nowMs + feignLeft;
        if (feignSpell != feignMirrorSpell_ || endMs != feignMirrorEndMs_) {
            feignMirrorSpell_ = feignSpell;
            feignMirrorEndMs_ = endMs;
            sendMirror(2, feignLeft, feignMax, -1, feignSpell);
        }
    } else if (feignMirrorSpell_) {
        feignMirrorSpell_ = 0;
        feignMirrorEndMs_ = 0;
        stopMirror(2);
    }
}

// ---- parity pass: the player's pet (vMaNGOS Player::PetSpellInitialize, WorldSession::HandlePetAction ...)
void OfflineSession::sendPetSpells(uint32_t nowMs) {
    Entity* p = world_.player();
    Entity* pet = p ? world_.petOf(*p) : nullptr;
    Writer w;
    if (Entity* ch = (!pet && p) ? world_.charmOf(*p) : nullptr) {   // a creature held (vMaNGOS Player::CharmSpellInitialize / PossessSpellInitialize)
        // remainders 21: the bar is the creature's stored spells with their autocast state
        // (0xC1 on, 0x81 off, as a pet's), and the time limit is the charm aura's remaining
        // duration (CharmSpellInitialize sends it; it was always 0)
        uint32_t timeLimit = 0;
        if (const UnitSpellState* st = world_.spellStateIf(*ch))
            for (int i = 0; i < st->auraCount; ++i) {
                const EAura& a = st->auras[i];
                if (a.caster != p->guid || !a.endMs) continue;
                for (int k = 0; k < 3; ++k)
                    if ((a.effMask & (1 << k)) && (a.type[k] == 6 || a.type[k] == 2))
                        timeLimit = a.endMs > nowMs ? a.endMs - nowMs : 0;
            }
        int n = 0;
        for (int i = 0; i < 4; ++i) n += ch->petSpells[i] != 0;
        w.u64(ch->guid);
        w.u32(timeLimit);
        w.u8(ch->petReact); w.u8(ch->petCommand); w.u8(0); w.u8(ch->petDisabled ? 0x8 : 0);   // remainders 19: its real orders; disabled while the holder is mounted
        w.u32(2u | (7u << 24)); w.u32(1u | (7u << 24)); w.u32(0u | (7u << 24));
        for (int i = 0; i < 4; ++i)
            w.u32(ch->petSpells[i] ? ch->petSpells[i] | ((uint32_t)((ch->petAutocast & (1u << i)) ? 0xC1 : 0x81) << 24) : 0);
        w.u32(2u | (6u << 24)); w.u32(1u | (6u << 24)); w.u32(0u | (6u << 24));
        w.u8((uint8_t)n);
        for (int i = 0; i < 4; ++i)
            if (ch->petSpells[i])
                w.u32(ch->petSpells[i] | ((uint32_t)((ch->petAutocast & (1u << i)) ? 0xC1 : 0x81) << 24));
        w.u8(0);
        send(0x179, w.b);
        return;
    }
    if (!pet || pet->petKind != 1) { w.u64(0); send(0x179, w.b); return; }
    w.u64(pet->guid);
    w.u32(0);
    w.u8(pet->petReact); w.u8(pet->petCommand); w.u8(0); w.u8(pet->alive() && !pet->petDisabled ? 0 : 0x8);   // enabledFlags: disabled while the owner is mounted (CharmInfo::SetEnabled)
    // the bar: Attack, Follow, Stay, four spells, Aggressive, Defensive, Passive (CharmInfo::InitPetActionBar)
    w.u32(2u | (7u << 24)); w.u32(1u | (7u << 24)); w.u32(0u | (7u << 24));
    for (int i = 0; i < 4; ++i)
        w.u32(pet->petSpells[i] ? pet->petSpells[i] | ((uint32_t)((pet->petAutocast & (1u << i)) ? 0xC1 : 0x81) << 24) : 0);
    w.u32(2u | (6u << 24)); w.u32(1u | (6u << 24)); w.u32(0u | (6u << 24));
    // The action bar has four slots, but the spellbook also includes passive and unbound abilities.
    std::vector<uint32_t> book;
    for (int i = 0; i < 4; ++i)
        if (pet->petSpells[i]) book.push_back(pet->petSpells[i] | ((uint32_t)((pet->petAutocast & (1u << i)) ? 0xC1 : 0x81) << 24));
    const auto& pr = world_.playerProfile();
    if (pet->petHunter && pr.petTrained && data_) {
        for (uint32_t sp : pr.petTaught) {
            const auto* si = data_->spellInfo(sp);
            if (!si || std::any_of(book.begin(), book.end(), [&](uint32_t v) { return (v & 0x00FFFFFFu) == sp; })) continue;
            book.push_back(sp | ((si->attributes & 0x40u ? 0x01u : 0x81u) << 24));
        }
    }
    w.u8((uint8_t)std::min<size_t>(book.size(), 255));
    for (size_t i = 0; i < book.size() && i < 255; ++i) w.u32(book[i]);
    w.u8(0);
    send(0x179, w.b);
}

void OfflineSession::petTick(uint32_t nowMs) {
    (void)nowMs;
    Entity* p = world_.player();
    if (!p) return;
    Entity* pet = world_.petOf(*p);
    Entity* held = pet ? nullptr : world_.charmOf(*p);
    const uint64_t g = pet ? pet->guid : held ? held->guid : 0;
    if (g != petSent_ || world_.petDirty_) {
        world_.petDirty_ = false;
        petSent_ = g;
        FieldSet f;
        const uint64_t sg = held ? 0 : g, cg = held ? g : 0;   // a pet: UNIT_FIELD_SUMMON; a creature held: UNIT_FIELD_CHARM (6)
        f.set(UF::UNIT_FIELD_SUMMON, (uint32_t)sg);
        f.set((uint16_t)(UF::UNIT_FIELD_SUMMON + 1), (uint32_t)(sg >> 32));
        f.set((uint16_t)6, (uint32_t)cg);
        f.set((uint16_t)7, (uint32_t)(cg >> 32));
        UpdateBuilder u;
        addValues(u, p->guid, f);
        if (pet) {   // its level / health after a level-up
            FieldSet pf;
            pf.set(UF::UNIT_LEVEL, pet->level);
            pf.set(UF::UNIT_MAXHEALTH, pet->maxHp);
            pf.set(UF::UNIT_HEALTH, (uint32_t)std::max(0, pet->hp));
            if (pet->petHunter) { pf.set((uint16_t)141, pet->petXp); pf.set((uint16_t)142, world_.petNextXp(pet->level));
                                  pf.set(UF::UNIT_TRAINING_POINTS, world_.petTrainingPointsField(*pet)); }
            addValues(u, pet->guid, pf);
        }
        sendUpdateObject(u.finish());
        sendPetSpells(nowMs);
    }
}

void OfflineSession::handlePet(uint16_t op, const Bytes& data, uint32_t nowMs) {
    Reader r(data);
    Entity* p = world_.player();
    if (!p) return;
    if (op == 0x052) {   // CMSG_PET_NAME_QUERY: u32 number, u64 pet
        const uint32_t number = r.u32();
        const uint64_t g = r.u64();
        const Entity* pet = world_.entity(g);
        std::string name = "Pet";
        if (pet) {
            const Entity& owner = world_.sideOf(*pet);
            const CharacterProfile& pr = world_.profileOf(owner);
            if (pet->petHunter && !pr.petName.empty()) name = pr.petName;
            else if (!pet->petDisplayName.empty()) name = pet->petDisplayName;   // pack6: the demon's generated name
            else if (const CreatureTemplate* t = data_->creature(pet->entry))
                name = loc(LocSurface::Creature, pet->entry, LocField::Name, t->name);
        }
        Writer w;
        w.u32(number); w.cstr(name); w.u32(pet && pet->petNameTimestamp ? pet->petNameTimestamp : 1);
        send(0x053, w.b);
        return;
    }
    const uint64_t g = r.u64();
    Entity* pet = world_.petOf(*p);
    if (!pet) pet = world_.charmOf(*p);   // (a creature held: its bar)
    if (!pet || pet->guid != g) return;
    if (pet->petDisabled && op == 0x175) return;   // HandlePetAction: a disabled pet (owner mounted) takes no orders
    switch (op) {
        case 0x175: {   // CMSG_PET_ACTION: u32 action | type << 24, u64 target
            const uint32_t a = r.u32();
            const uint64_t tg = r.u64();
            const uint8_t type = (uint8_t)(a >> 24);
            const uint32_t v = a & 0xFFFFFF;
            if (type == 7) {   // a command (Unit::HandlePetCommand)
                if (v == 2) {   // COMMAND_ATTACK: the stay/follow state stands, the attack is commanded
                    Entity* t = world_.entity(tg);
                    if (!t || !t->alive() || !world_.canAttack(*pet, *t) || !world_.canAttack(*p, *t) ||
                        world_.hasAuraTypeRaw(*p, 25)) {   // (the holder's own valid target, and not pacified)
                        Writer w; w.u8(3); send(0x2C6, w.b); return;
                    }
                    pet->petCommandAttack = true;
                    pet->petReturning = pet->petCommandFollow = false;
                    world_.startAttack(*pet, tg, nowMs);
                } else if (v == 0) {   // COMMAND_STAY: hold this spot; a fight already joined is
                    pet->petCommand = 0;   // fought where it stands, not dropped (no AttackStop upstream)
                    pet->petStaySet = true; pet->petStayX = pet->x; pet->petStayY = pet->y; pet->petStayZ = pet->z;
                    pet->petCommandAttack = pet->petReturning = pet->petCommandFollow = false;
                    pet->moving = false;
                } else if (v == 1) {   // COMMAND_FOLLOW: drop the fight and come back; it picks
                    pet->petCommand = 1;   // no new one on the way (returning + command-follow)
                    pet->petStaySet = false;
                    pet->petCommandAttack = false;
                    pet->petReturning = pet->petCommandFollow = true;
                    // HandlePetCommand while possessed (Eyes of the Beast): only the command
                    // state changes - no AttackStop, no cast interrupt; the owner is steering
                    // it and its victim/cast stand until release, when it returns per Follow
                    if (world_.steered() != pet->guid) {
                        world_.cancelSpellCast(*pet, 35, nowMs);
                        world_.stopAttack(*pet, nowMs);
                    }
                } else if (v == 3 && pet->charmedBy) {   // COMMAND_DISMISS on a held creature: Uncharm
                    world_.charmBreak(*pet, nowMs);
                } else if (v == 3) {   // dismiss: a demon goes, a hunter's pet is put away
                    if (!pet->petHunter) world_.profileOfMutable(*p).petDemon = 0;
                    world_.unsummonPet(*p, true, nowMs);
                }
            } else if (type == 6) {
                pet->petReact = (uint8_t)std::min<uint32_t>(v, 2);
                // remainders 19 (HandlePetAction): going passive interrupts its cast and stops its attack at once
                if (pet->petReact == 0) { world_.cancelSpellCast(*pet, 35, nowMs); world_.stopAttack(*pet, nowMs); pet->petCommandAttack = false; }
                Writer w; w.u64(pet->guid); w.u8(pet->petReact); w.u8(pet->petCommand); w.u8(0); w.u8(0);
                send(0x17A, w.b);
            } else {   // a spell of its: cast at the target (or the owner for helpful ones)
                const SpellInfo* s = data_->spellInfo(v);
                if (!s) return;
                // HandlePetAction: no casting a spell it does not know, and no passive
                // spell - a held creature knows its bar spells (creature_template
                // spell_id1-4) and nothing else, so it cannot be ordered to cast any
                // spell in the book by a crafted packet
                if (pet->charmedBy) {
                    bool known = false;
                    for (int i = 0; i < 4; ++i) known = known || pet->petSpells[i] == v;
                    if (!known || (s->attributes & 0x40u)) { Writer w; w.u32(v); w.u8(2); w.u8(56); send(0x138, w.b); return; }   // SPELL_FAILED_NOT_KNOWN
                }
                if (v == 19873 && pet->entry == 12435) {   // Razorgore's Destroy Egg: the nearest egg (walked to)
                    const uint8_t why = world_.razorgoreDestroyEgg(*pet, nowMs);
                    if (why) { Writer w; w.u32(v); w.u8(2); w.u8(why); send(0x138, w.b); }
                    return;
                }
                const uint64_t t = tg ? tg : (pet->victim ? pet->victim : pet->guid);
                const uint8_t why = world_.castSpell(*pet, v, t, nullptr, nowMs, false, 0);
                if (why) { Writer w; w.u32(v); w.u8(2); w.u8(why); send(0x138, w.b); }
            }
            return;
        }
        case 0x2F0:   // CMSG_PET_UNLEARN (P1): the trainer confirm's yes
            if (world_.petUnlearn(nowMs)) saveSoon_ = true;
            return;
        case 0x2EA: world_.stopAttack(*pet, nowMs); pet->petCommandAttack = false; return;   // CMSG_PET_STOP_ATTACK
        case 0x2F3: {   // CMSG_PET_SPELL_AUTOCAST: u32 spell, u8 on (HandlePetSpellAutocastOpcode:
            const uint32_t sp = r.u32();   // only a known, autocastable spell toggles)
            const uint8_t on = r.u8();
            const SpellInfo* s = data_->spellInfo(sp);
            if (!s || (s->attrEx & 0x00020000u) || (s->attributes & 0x40u)) return;   // IsAutocastable
            for (int i = 0; i < 4; ++i)
                if (pet->petSpells[i] == sp) { if (on) pet->petAutocast |= (uint8_t)(1u << i); else pet->petAutocast &= (uint8_t)~(1u << i); }
            return;
        }
        case 0x176:   // CMSG_PET_ABANDON: a demon is dismissed, a hunter's pet released for good,
            if (pet->charmedBy) { world_.charmBreak(*pet, nowMs); return; }   // a held creature is uncharmed (HandlePetAbandon)
            if (!pet->petHunter) world_.profileOfMutable(*p).petDemon = 0;
            world_.unsummonPet(*p, !pet->petHunter, nowMs);
            saveSoon_ = true;
            return;
        case 0x177: {   // CMSG_PET_RENAME
            const std::string name = r.cstr();
            const uint8_t nameWhy = World::petNameInvalid(name, data_ ? &data_->profaneNamePatterns : nullptr,
                                                          data_ ? &data_->reservedNamePatterns : nullptr,
                                                          data_ ? &data_->reservedNames : nullptr);
            if (pet->petHunter && !pet->petRenamed && nameWhy) { send(376); return; }   // SMSG_PET_NAME_INVALID (empty: the vanilla client reads no reason)
            if (pet->petHunter && !pet->petRenamed && !nameWhy) {
                world_.profileOfMutable(*p).petName = name;
                world_.profileOfMutable(*p).petRenamed = true;   // P1 save 41: once, even renamed to the template name
                pet->petRenamed = true;
                saveSoon_ = true;
                FieldSet f;
                f.set(UF::UNIT_FLAGS, pet->unitFlags | 0x8u);
                f.set((uint16_t)140, 2);   // a new name to ask for
                UpdateBuilder u;
                addValues(u, pet->guid, f);
                sendUpdateObject(u.finish());
            }
            return;
        }
        default: return;
    }
}

// ---- WoWVita step 8: companions
void OfflineSession::companionTick(uint32_t nowMs) {
    for (int i = 0; i < kMaxGroup; ++i) {
        const Entity* bot = world_.bot(i);
        const uint64_t guid = bot ? bot->guid : 0;
        if (dialogueManaGuid_[i] != guid) {
            dialogueManaGuid_[i] = guid;
            dialogueLowMana_[i] = false;
        }
        const bool low = bot && bot->alive() && bot->powerType == 0 && bot->maxPower &&
            bot->power >= 0 && static_cast<uint64_t>(bot->power) * 5 <= bot->maxPower;
        if (low && !dialogueLowMana_[i]) speakCompanion(i, CompanionDialogue::AbilityLowMana, nowMs);
        dialogueLowMana_[i] = low;
    }
    bool fighting = false;
    for (int i = 0; i < kMaxGroup; ++i) {
        Entity* bot = world_.bot(i);
        if (!bot || !bot->alive() || world_.botProfile(i).skinLook[0] != 1) {
            dialoguePetGuid_[i] = 0;
            dialoguePetAlive_[i] = false;
            continue;
        }
        fighting = fighting || bot->inCombat();
        const Entity* pet = world_.petOf(*bot);
        if (!pet && dialoguePetGuid_[i] && dialoguePetAlive_[i])
            speakCompanion(i, CompanionDialogue::AbilityPetDismiss, nowMs);
        dialoguePetGuid_[i] = pet ? pet->guid : 0;
        dialoguePetAlive_[i] = pet && pet->alive();
    }
    if (const Entity* player = world_.player()) fighting = fighting || player->inCombat();
    if (dialogueCombat_ && !fighting) speakParty(CompanionDialogue::CombatEnd, nowMs);
    dialogueCombat_ = fighting;
    const bool nearInn = nearInnkeeper();
    if (nearInn && !dialogueNearInn_) {
        const auto* zone = data_ ? data_->areaInfo(world_.zoneId) : nullptr;
        if (dialogueSettlement(nearInn, zone ? zone->flags : 0))
            speakParty(CompanionDialogue::WorldSettlement, nowMs);
    }
    dialogueNearInn_ = nearInn;

    // Racial remarks are independent of recruitment and creature AI.
    dialogueEncounters_.visit(mapId_, world_.zoneId);
    dialogueCreatureEncounters_.visit(mapId_, world_.zoneId);
    const Entity* observer = world_.player();
    int speaker = -1;
    bool partyFighting = fighting;
    for (int i = 0; i < kMaxGroup; ++i) {
        const Entity* member = world_.bot(i);
        if (!member || !member->alive()) continue;
        partyFighting = partyFighting || member->inCombat();
        if (speaker < 0 && world_.botProfile(i).skinLook[0] == 1) speaker = i;
    }
    if (observer && observer->alive() && speaker >= 0 && racialEncounterEligible(partyFighting, false)) {
        static std::mt19937 encounterRng(std::random_device{}());
        static const CompanionDialogue raceEvents[] = {
            CompanionDialogue::RaceHuman, CompanionDialogue::RaceOrc,
            CompanionDialogue::RaceDwarf, CompanionDialogue::RaceNightElf,
            CompanionDialogue::RaceUndead, CompanionDialogue::RaceTauren,
            CompanionDialogue::RaceGnome, CompanionDialogue::RaceTroll
        };
        for (int i = 0; i < kMaxEntities; ++i) {
            const Entity* npc = world_.byIndex(i);
            if (!npc || !npc->used || !npc->alive() || npc->objType != 3 ||
                npc->bot || npc->self || npc->playerLike || npc->petOwner) continue;
            const float dx = npc->x - observer->x, dy = npc->y - observer->y, dz = npc->z - observer->z;
            if (dx*dx + dy*dy + dz*dz > 225.0f) continue;
            const bool hostile = world_.hostileTowards(*observer, *npc) || world_.hostileTowards(*npc, *observer);
            const auto* ct = data_ ? data_->creature(npc->entry) : nullptr;
            const bool rare = ct && (ct->rank == 2 || ct->rank == 4);
            const auto* playerFaction = data_ ? data_->factionTpl(observer->faction) : nullptr;
            const auto* npcFaction = data_ ? data_->factionTpl(npc->faction) : nullptr;
            const bool opposing = playerFaction && npcFaction &&
                dialogueOpposingFaction(playerFaction->ourMask, npcFaction->ourMask);
            if ((rare || hostile || opposing) && dialogueCreatureEncounters_.encounter(npc->guid, partyFighting) &&
                dialogueCreatureEncounters_.speak(std::uniform_int_distribution<unsigned>(0, 9)(encounterRng), nowMs))
                speakCompanion(speaker, rare ? CompanionDialogue::WorldRareCreature : opposing ? CompanionDialogue::WorldEnemyFaction : CompanionDialogue::WorldHostileCreature, nowMs);
            if (opposing || hostile || world_.canAttack(*observer, *npc) || world_.canAttack(*npc, *observer)) continue;
            // Only unambiguous native racial models; do not infer race from reputation faction.
            uint8_t race = racialEncounterDisplayRace(npc->displayId);
            if (!race && dialogueDisplayRace) race = dialogueDisplayRace(npc->displayId);
            if (!dialogueEncounters_.encounter(npc->guid, partyFighting, race)) continue;
            const unsigned roll = std::uniform_int_distribution<unsigned>(0, 9)(encounterRng);
            if (!dialogueEncounters_.speak(roll, nowMs)) continue;
            speakCompanion(speaker, raceEvents[race - 1], nowMs);
        }
    }

    // a companion resurrected the player: SMSG_RESURRECT_REQUEST (u64, u32 name length, name, u8 sickness)
    if (world_.playerResOffer.from && !resOfferSent_) {
        const Entity* b = world_.entity(world_.playerResOffer.from);
        const int slot = b ? world_.botSlotOf(b->guid) : -1;
        const std::string name = slot >= 0 ? world_.botProfile(slot).name : std::string("A companion");
        Writer w;
        w.u64(world_.playerResOffer.from);
        w.u32((uint32_t)name.size() + 1);
        w.cstr(name);
        w.u8(0);
        send(0x15B, w.b);
        resOfferSent_ = true;
    }
    if (!world_.playerResOffer.from) resOfferSent_ = false;
    // given items an upgrade replaced: back in the bags (a letter when they are full)
    for (const auto& [slot, item] : world_.companionReturns) {
        const std::string who = world_.botProfile(slot).name;
        if (world_.addItemToPlayer(item, nowMs)) {
            sendInventory();
            sendChat(0x0A, 0, "Companions: " + who + " found something better and gives you back your item.");
            continue;
        }
        OfflineSaveData::Letter m;
        m.id = save_.nextMailId++;
        m.type = 0;
        m.senderSlot = (uint8_t)save_.active;
        m.subject = who + " returns your item";
        m.item = item.entry;
        m.itemCount = item.count;
        m.itemDurLost = item.durLost; m.itemFlags = item.flags; m.itemEnch = item.ench; m.itemCrafted = craftedOf(item);
        m.deliverAt = (uint32_t)std::time(nullptr);
        m.expireAt = m.deliverAt + 30u * 86400u;
        save_.rosterMail[(size_t)save_.active].push_back(m);
        sendChat(0x0A, 0, "Companions: " + who + " mailed you back an item it replaced (your bags are full).");
    }
    if (!world_.companionReturns.empty()) saveSoon_ = true;
    world_.companionReturns.clear();
    // batch F: quests' reward letters; the auction houses (once a few seconds)
    for (const World::PendingMail& pm : world_.pendingMail) {
        size_t k = 0;
        do {
            OfflineSaveData::Letter m;
            m.id = save_.nextMailId++;
            m.type = 3;
            m.senderEntry = pm.sender;
            m.mailTemplate = pm.mailTemplate;
            if (k < pm.items.size()) { m.item = pm.items[k].first; m.itemCount = pm.items[k].second; }
            if (k == 0) m.money = pm.money;
            m.deliverAt = (uint32_t)std::time(nullptr) + pm.delaySecs;
            m.expireAt = m.deliverAt + 30u * 86400u;
            save_.rosterMail[(size_t)save_.active].push_back(m);
            ++k;
        } while (k < pm.items.size());
        saveSoon_ = true;
    }
    world_.pendingMail.clear();
    if (nowMs - lastAuctionTick_ >= 5000) {   // (active play only; a long stall - a suspended console - counts as a few seconds)
        auctionTick(std::min<uint32_t>(nowMs - lastAuctionTick_, 10000));
        lastAuctionTick_ = nowMs;
    }
    if (nowMs - lastCompanionFields_ < 250) return;
    lastCompanionFields_ = nowMs;
    for (int i = 0; i < kMaxGroup; ++i) {
        const Entity* b = world_.bot(i);
        if (!b) { compSent_[(size_t)i] = CompSent(); continue; }
        const CharacterProfile& pr = world_.botProfile(i);
        CompSent now;
        now.guid = b->guid;
        now.display = b->displayId && b->displayId != 49 ? b->displayId : nativeDisplay(pr.race, pr.gender);
        now.powerType = b->powerType;
        now.maxHp = b->maxHp;
        now.maxPower = b->maxPower;
        now.level = b->level;
        for (int s = 0; s < 19; ++s) now.items[(size_t)s] = visibleItem(pr, s);
        CompSent& was = compSent_[(size_t)i];
        if (was.guid != now.guid) { was = now; continue; }   // (its create block had these)
        if (!(now == was) || world_.companionGearDirty[(size_t)i]) {
            FieldSet f;
            if (now.display != was.display) f.set(UF::UNIT_DISPLAYID, now.display);
            if (now.powerType != was.powerType)
                f.set(UF::UNIT_BYTES_0, (uint32_t)pr.race | ((uint32_t)pr.cls << 8) | ((uint32_t)pr.gender << 16) | ((uint32_t)b->powerType << 24));
            f.set(UF::UNIT_MAXHEALTH, b->maxHp);
            f.set(UF::UNIT_HEALTH, (uint32_t)std::max<int32_t>(0, b->hp));
            f.set(UF::UNIT_MAXPOWER1 + b->powerType, wireMaxPower(*b));
            f.set(UF::UNIT_POWER1 + b->powerType, wirePower(*b));
            f.set(UF::UNIT_LEVEL, b->level);
            for (int s = 0; s < 19; ++s)
                if (now.items[(size_t)s] != was.items[(size_t)s])
                    f.set((uint16_t)(UF::PLAYER_VISIBLE_ITEM_1_0 + UF::PLAYER_VISIBLE_ITEM_STRIDE * s), now.items[(size_t)s]);
            UpdateBuilder u;
            addValues(u, b->guid, f);
            sendUpdateObject(u.finish());
            was = now;
            world_.companionGearDirty[(size_t)i] = false;
            saveSoon_ = true;
            compVitals_[(size_t)i] = {b->guid, std::max<int32_t>(0, b->hp), wirePower(*b)};
        }
        CompVitals& vit = compVitals_[(size_t)i];   // regeneration (and anything else that moved them without an event)
        const int32_t hpNow = std::max<int32_t>(0, b->hp);
        const uint32_t powNow = wirePower(*b);
        if (vit.guid != b->guid || vit.hp != hpNow || vit.power != powNow) {
            FieldSet f;
            f.set(UF::UNIT_HEALTH, (uint32_t)hpNow);
            f.set(UF::UNIT_POWER1 + b->powerType, powNow);
            UpdateBuilder u;
            addValues(u, b->guid, f);
            sendUpdateObject(u.finish());
            vit = {b->guid, hpNow, powNow};
        }
    }
}


// ---------------------------------------------------------------- transmog (appearance only)
// The wardrobe belongs to the character: a visible piece of gear unlocks the first time the character holds it (worn, bags,
// bank, mail) and stays unlocked. Ten saved outfits (slot -> item entry); single-player save/apply costs are derived from the
// outfit's item values and capped at 1 gold. An
// outfit is shown on the player or any companion in the party (hired ones too) and changes no gear and no stats. The
// Transmogrifier is a tabard specialist, not every guild NPC.
namespace {
uint32_t transmogOutfitCost(const WorldData* data, const std::array<uint32_t, 19>& items, bool save) {
    uint64_t total = 0;
    if (data) for (uint32_t entry : items)
        if (const ItemTemplate* t = data->item(entry)) total += t->buyPrice;
    const uint64_t adjusted = save ? total * 75 / 100 : total + total / 10;
    return (uint32_t)std::min<uint64_t>(10000, adjusted);
}
// InventoryType -> the equipment slot an appearance goes in (-1: not a visible slot we transmog)
int transmogSlotFor(uint32_t inv) {
    switch (inv) {
        case 1: return 0;  case 3: return 2;  case 4: return 3;  case 5: case 20: return 4;  case 6: return 5;
        case 7: return 6;  case 8: return 7;  case 9: return 8;  case 10: return 9;  case 16: return 14;
        case 19: return 18;
        case 13: case 17: case 21: return 15;
        case 14: case 22: case 23: return 16;
        case 15: case 25: case 26: return 17;
        default: return -1;
    }
}
bool slotTakes(int slot, uint32_t inv) {   // does an item of this inventory type go in this slot of an outfit?
    const int s = transmogSlotFor(inv);
    if (s == slot) return true;
    if (slot == 16 && (inv == 13 || inv == 17 || inv == 21)) return inv == 13;   // one-handers may sit in either hand
    if (slot == 15 && inv == 13) return true;
    if (slot == 16 && inv == 14) return true;
    return false;
}
}  // namespace

bool OfflineSession::nearTransmogrifier() const {
    const Entity* p = world_.player();
    if (!p) return false;
    for (int i = 0; i < kMaxEntities; ++i) {
        const Entity* e = world_.byIndex(i);
        if (!e || !e->used || !e->alive() || !isTransmogTemplate(data_->creature(e->entry))) continue;
        if (std::hypot(e->x - p->x, e->y - p->y) <= 12.0f) return true;
    }
    return false;
}

void OfflineSession::unlockAppearances() {
    if (!data_ || save_.active >= 4 || !world_.player()) return;
    std::vector<uint32_t>& wd = save_.rosterWardrobe[save_.active];
    bool changed = false;
    auto add = [&](uint32_t entry) {
        if (!entry) return;
        const ItemTemplate* t = data_->item(entry);
        if (!t || (t->cls != 2 && t->cls != 4) || transmogSlotFor(t->inventoryType) < 0) return;
        const auto at = std::lower_bound(wd.begin(), wd.end(), entry);
        if (at != wd.end() && *at == entry) return;
        wd.insert(at, entry);
        changed = true;
    };
    const CharacterProfile& pr = world_.playerProfile();
    for (uint32_t e : pr.equipment) add(e);
    for (int i = 0; i < pr.bagCount; ++i) add(pr.bag[i].entry);
    for (int i = 0; i < pr.bankCount; ++i) add(pr.bank[(size_t)i].entry);
    for (const auto& m : save_.rosterMail[save_.active]) add(m.item);
    if (changed) saveSoon_ = true;
}

void OfflineSession::sendTransmogState(uint8_t status) {
    if (save_.active >= 4) return;
    Writer w;
    w.u8(status);
    w.u8(nearTransmogrifier() ? 1 : 0);
    w.u16(save_.rosterOutfitUsed[save_.active]);
    for (const auto& o : save_.rosterOutfits[save_.active]) for (uint32_t e : o) w.u32(e);
    const std::vector<uint32_t>& wd = save_.rosterWardrobe[save_.active];
    w.u32((uint32_t)wd.size());
    for (uint32_t e : wd) w.u32(e);
    // who can be dressed: the player, then each companion in the party
    std::vector<std::pair<uint64_t, const CharacterProfile*>> who;
    if (const Entity* p = world_.player()) who.push_back({p->guid, &world_.playerProfile()});
    for (int i = 0; i < kMaxGroup; ++i)
        if (const Entity* b = world_.bot(i); b && i < kMaxParty) who.push_back({b->guid, &world_.botProfile(i)});
    w.u8((uint8_t)who.size());
    for (const auto& [guid, pr] : who) {
        w.u64(guid); w.u8(pr->appearanceActive ? 1 : 0); w.cstr(pr->name);
        for (uint32_t e : pr->appearanceEquipment) w.u32(pr->appearanceActive ? e : 0);
        for (uint32_t e : pr->equipment) w.u32(e);
    }
    send(0x7FF3, w.b);
}

void OfflineSession::handleTransmog(const Bytes& data, uint32_t nowMs) {
    (void)nowMs;
    if (!data_ || save_.active >= 4 || !world_.player()) return;
    Reader r(data);
    const uint8_t op = r.u8();
    if (r.bad) return;
    const uint8_t a = save_.active;
    uint8_t status = 0;
    unlockAppearances();
    auto charge = [&](const std::array<uint32_t, 19>& items, bool save) {
        Entity* p = world_.player();
        const uint32_t cost = transmogOutfitCost(data_, items, save);
        if (p->money < cost) return false;
        p->money -= cost;
        world_.syncMoney();
        return true;
    };
    auto targetProfile = [&](uint64_t guid, int* botSlot) -> CharacterProfile* {
        *botSlot = -1;
        if (!guid || guid == world_.player()->guid) return &world_.playerProfile();
        const int slot = world_.botSlotOf(guid);
        if (slot < 0 || slot >= kMaxParty || !world_.bot(slot)) return nullptr;
        *botSlot = slot;
        return &world_.botProfile(slot);
    };
    if (op == 1 || op == 2 || op == 3) {
        if (!nearTransmogrifier()) status = 2;
    }
    if (status == 0 && op == 1) {   // apply outfit: u8 preset, u64 target
        const uint8_t preset = r.u8();
        const uint64_t guid = r.u64();
        int bs = -1;
        CharacterProfile* t = targetProfile(guid, &bs);
        if (r.bad || preset >= 10 || !(save_.rosterOutfitUsed[a] & (1u << preset)) || !t) status = 4;
        else if (!charge(save_.rosterOutfits[a][preset], false)) status = 1;
        else {
            t->appearanceActive = true;
            t->appearanceEquipment = save_.rosterOutfits[a][preset];
            if (bs >= 0) world_.companionGearDirty[(size_t)bs] = true; else sendInventory();
            saveSoon_ = true;
        }
    } else if (status == 0 && op == 2) {   // save outfit: u8 preset, 19 x u32
        const uint8_t preset = r.u8();
        std::array<uint32_t, 19> items{};
        for (uint32_t& e : items) e = r.u32();
        const std::vector<uint32_t>& wd = save_.rosterWardrobe[a];
        bool ok = !r.bad && preset < 10;
        for (int s = 0; ok && s < 19; ++s) {
            if (!items[(size_t)s]) continue;
            const ItemTemplate* t = data_->item(items[(size_t)s]);
            if (!t || !std::binary_search(wd.begin(), wd.end(), items[(size_t)s]) || !slotTakes(s, t->inventoryType)) ok = false;
        }
        if (!ok) status = 3;
        else if (!charge(items, true)) status = 1;
        else {
            save_.rosterOutfits[a][preset] = items;
            save_.rosterOutfitUsed[a] |= (uint16_t)(1u << preset);
            saveSoon_ = true;
        }
    } else if (status == 0 && op == 3) {   // back to the real gear: u64 target
        const uint64_t guid = r.u64();
        int bs = -1;
        CharacterProfile* t = r.bad ? nullptr : targetProfile(guid, &bs);
        if (!t) status = 4;
        else {
            t->appearanceActive = false;
            t->appearanceEquipment = {};
            if (bs >= 0) world_.companionGearDirty[(size_t)bs] = true; else sendInventory();
            saveSoon_ = true;
        }
    }
    if (status == 0 || status == 1) sendSelfFields();   // the gold
    sendTransmogState(status);
}

namespace {
constexpr uint16_t CMSG_VITA_COMPANION_GEAR = 0x7FF0;
constexpr uint16_t SMSG_VITA_COMPANION_GEAR = 0x7FF1;
}

void OfflineSession::handleCompanionGear(const Bytes& data, uint32_t nowMs) {
    Reader r(data);
    const uint8_t action = r.u8();
    const uint64_t guid = r.u64();
    if (action == 9) {
        const bool open = r.u8() != 0;
        if (!r.bad) { companionMenuOpen_ = open; companionResumeAt_ = open ? 0 : nowMs + 60000u; }
        return;
    }
    const bool lootAction = action == 7;   // 7: a loot slot straight to the companion (u8 loot slot, u8 wear)
    const bool bagAction = (action >= 4 && action <= 6) || action == 10 || action == 11;   // 4: give a backpack item (bag, slot, count, wear); 5: wear a companion-bag item; 6: take it back (index)
    uint16_t bagIdx = 0, giveCount = 1;
    bool force = false;
    uint8_t lootSlot = 0;
    if (action == 4 || action == 10) {
        const uint8_t bg = r.u8(), sl = r.u8();
        const int ix = r.bad ? -1 : storedIndex(bg, sl);
        bagIdx = ix < 0 ? 0xFFFF : (uint16_t)ix;
        giveCount = r.u16(); force = r.u8() != 0;
    }
    else if (bagAction) bagIdx = r.u16();
    else if (lootAction) { lootSlot = r.u8(); force = r.u8() != 0; }
    const uint8_t equipSlot = action && !bagAction && !lootAction ? r.u8() : 0;
    if (r.bad || action > 11 || equipSlot >= 19) return;
    const int slot = world_.botSlotOf(guid);
    Entity* bot = slot >= 0 ? world_.bot(slot) : nullptr;
    if (!bot || !world_.player()) return;
    CharacterProfile& profile = world_.botProfile(slot);
    uint8_t status = 0;
    const std::string who = profile.name;
    if (!profile.bagEntry) { profile.bagEntry = 4496; saveSoon_ = true; }
    auto bagCap = [&]() -> uint8_t {
        const ItemStats* bt = profile.bagEntry ? data_->itemStat(profile.bagEntry) : nullptr;
        return (uint8_t)std::min<uint32_t>(20, std::max<uint32_t>(profile.bagCount, bt && bt->containerSlots ? bt->containerSlots : 6));
    };
    auto bagAdd = [&](const BagItem& it) {
        const ItemTemplate* tt = data_->item(it.entry);
        const uint32_t stackMax = tt ? std::max<uint32_t>(1u, tt->maxStack) : 1u;
        if (stackMax > 1)
            for (uint8_t k = 0; k < profile.bagCount; ++k)
                if (profile.bag[k].entry == it.entry && profile.bag[k].durLost == it.durLost &&
                    profile.bag[k].flags == it.flags && profile.bag[k].ench.perm == it.ench.perm &&
                    profile.bag[k].ench.temp == it.ench.temp && profile.bag[k].ench.tempMs == it.ench.tempMs &&
                    profile.bag[k].ench.charges == it.ench.charges && profile.bag[k].ench.prop == it.ench.prop &&
                    profile.bag[k].count + it.count <= stackMax) { profile.bag[k].crafted = (uint16_t)(craftedOf(profile.bag[k]) + craftedOf(it)); profile.bag[k].count = (uint16_t)(profile.bag[k].count + it.count); return true; }
        if (profile.bagCount >= bagCap() || profile.bagCount >= 20) return false;
        BagItem b = it; b.slot = profile.bagCount;
        profile.bag[profile.bagCount++] = b;
        return true;
    };
    auto bagRemove = [&](int i) {
        for (int k = i; k + 1 < profile.bagCount; ++k) { profile.bag[k] = profile.bag[k + 1]; profile.bag[k].slot = (uint8_t)k; }
        if (profile.bagCount) --profile.bagCount;
    };
    auto itemName = [&](uint32_t e) {
        const ItemTemplate* t = data_->item(e);
        return t ? loc(LocSurface::Item, e, LocField::Name, t->name) : std::string("that");
    };
    auto whyNot = [&](int why, uint32_t e) {
        const std::string nm = itemName(e);
        sendChat(0x0A, 0, "Companions: " + who + (why == 2 ? " is too low a level for " + nm + "." :
                          why == 3 ? " has that slot locked, so " + nm + " stays in the bag." :
                          why == 4 ? " has AutoGear on and " + nm + " is no real upgrade." : " can't use " + nm + "."));
    };
    if (bagAction) {
        if (action == 10) {
            auto& player = world_.playerProfile();
            if (bagIdx >= player.bagCount) status = 1;
            else {
                const BagItem incoming = player.bag[bagIdx];
                const ItemTemplate* t = data_->item(incoming.entry);
                const ItemStats* st = data_->itemStat(incoming.entry);
                if (!t || t->cls != 1 || t->subclass != 0 || !st || !st->containerSlots || incoming.count != 1) {
                    status = 1; sendChat(0x0A, 0, "Companions: Select a general-purpose bag.");
                } else if (profile.bagCount > std::min<uint32_t>(20, st->containerSlots)) {
                    status = 4; sendChat(0x0A, 0, "Companions: Remove items before equipping a smaller bag.");
                } else {
                    // Swap in place: the old bag occupies the incoming bag's player inventory slot.
                    BagItem old; old.entry = profile.bagEntry; old.count = 1; old.slot = incoming.slot;
                    player.bag[bagIdx] = old;
                    profile.bagEntry = incoming.entry;
                    sendInventory(); saveSoon_ = true;
                }
            }
        } else if (action == 4) {   // give: wear it when it is wanted, else it goes into the companion's bag
            const CharacterProfile& pr = world_.playerProfile();
            if (bagIdx >= pr.bagCount) status = 1;
            else {
                const BagItem bi = pr.bag[bagIdx];
                const ItemTemplate* t = data_->item(bi.entry);
                const bool wearable = t && (t->cls == 2 || t->cls == 4) && t->inventoryType;
                const uint16_t have = bi.count ? bi.count : 1;
                const uint16_t cnt = (uint16_t)std::max<int>(1, std::min<int>(giveCount, have));
                BagItem returned;
                BagItem offered = bi; offered.count = cnt;   // (a stack of thrown weapons: the part given is what is worn)
                const int why = wearable ? world_.companionGive(slot, offered, &returned, force) : 1;
                const bool worn = why == 0;
                BagItem moved = bi; moved.count = cnt;
                { BagItem src = bi; moved.crafted = takeCrafted(src, cnt); }   // (ordinary units first, as in a split)
                if (!worn && !bagAdd(moved)) { status = 4; if (wearable) whyNot(why, bi.entry); }
                else {
                    const uint8_t before = world_.playerProfile().bagCount;
                    if (cnt >= have) world_.takeBagItem(bagIdx);
                    else { BagItem& src = world_.playerProfile().bag[bagIdx]; takeCrafted(src, cnt); src.count = (uint16_t)(have - cnt); }
                    if (returned.entry && !world_.addItemToPlayer(returned, nowMs)) world_.companionReturns.push_back({slot, returned});
                    sendChat(0x0A, 0, "Companions: " + who + (worn ? " now wears " : " keeps ") + itemName(bi.entry) + (worn ? "." : " in its bag."));
                    resendBag(std::max(before, world_.playerProfile().bagCount));
                    saveSoon_ = true;
                }
            }
        } else if (action == 11) {
            const size_t idx = bagIdx & 0xFFu;
            const int target = bagIdx >> 8;
            if (idx >= profile.heirloomReserve.size() || target >= 19) status = 1;
            else {
                profile.heirloomReserveDetails.resize(profile.heirloomReserve.size());
                BagItem item = profile.heirloomReserveDetails[idx];
                item.entry = profile.heirloomReserve[idx]; item.count = 1;
                // Remove first so a displaced heirloom has room in the reserve.
                profile.heirloomReserve.erase(profile.heirloomReserve.begin() + idx);
                profile.heirloomReserveDetails.erase(profile.heirloomReserveDetails.begin() + idx);
                BagItem returned;
                const int why = world_.companionGive(slot, item, &returned, true, target);
                if (why) {
                    profile.heirloomReserve.insert(profile.heirloomReserve.begin() + idx, item.entry);
                    profile.heirloomReserveDetails.insert(profile.heirloomReserveDetails.begin() + idx, item);
                    whyNot(why, item.entry);
                } else {
                    const uint32_t bit = 1u << target;
                    profile.heirloomEquipMask |= bit;
                    world_.setCompanionGivenMask(slot, world_.companionGivenMask(slot) & ~bit);
                    if (returned.entry && !bagAdd(returned) && !world_.addItemToPlayer(returned, nowMs)) world_.companionReturns.push_back({slot, returned});
                    sendInventory(); saveSoon_ = true;
                }
            }
        } else if (bagIdx >= profile.bagCount) {
            status = 1;
        } else if (action == 5) {   // wear what is in its bag (your choice: AutoGear does not refuse it)
            const BagItem bi = profile.bag[bagIdx];
            BagItem returned;
            const int why = world_.companionGive(slot, bi, &returned, true);
            if (why != 0) whyNot(why, bi.entry);
            else {
                bagRemove(bagIdx);
                if (returned.entry && !bagAdd(returned) && !world_.addItemToPlayer(returned, nowMs)) world_.companionReturns.push_back({slot, returned});
                saveSoon_ = true;
            }
        } else {   // 6: back to your bags
            if (!world_.addItemToPlayer(profile.bag[bagIdx], nowMs)) status = 2;
            else { bagRemove(bagIdx); sendInventory(); saveSoon_ = true; }
        }
    } else if (lootAction) {   // straight from the loot window to the companion: worn when wanted, else into its bag
        Entity* corpse = world_.entity(lootGuid_);
        const LootSlotState* ls = corpse && lootSlot < corpse->lootCount ? &corpse->loot[lootSlot] : nullptr;
        const ItemTemplate* t = ls && !ls->taken ? data_->item(ls->item) : nullptr;
        if (!t) status = 1;
        else {
            const bool wearable = (t->cls == 2 || t->cls == 4) && t->inventoryType && ls->count == 1;
            BagItem got;
            if (!world_.claimLoot(*corpse, lootSlot, got)) status = 1;
            else {
                BagItem returned;
                const int why = wearable ? world_.companionGive(slot, got, &returned, force) : 1;
                const bool worn = why == 0;
                if (!worn && !bagAdd(got) && !world_.addItemToPlayer(got, nowMs)) { status = 4; corpse->loot[lootSlot].taken = false; }
                else {
                    if (returned.entry && !bagAdd(returned) && !world_.addItemToPlayer(returned, nowMs)) world_.companionReturns.push_back({slot, returned});
                    Writer lw; lw.u8(lootSlot); send(SMSG_LOOT_REMOVED, lw.b);
                    sendChat(0x0A, 0, "Companions: " + who + (worn ? " now wears " : " keeps ") + itemName(got.entry) + (worn ? "." : " in its bag."));
                    sendInventory();
                    saveSoon_ = true;
                }
            }
        }
    } else if (action == 1) {
        profile.autoGear = !profile.autoGear;
        if (profile.autoGear) world_.companionAutoGear(slot);
        saveSoon_ = true;
    } else if (action == 2) {
        profile.equipmentLockMask ^= 1u << equipSlot;
        saveSoon_ = true;
    } else if (action == 8) {
        const uint32_t bit = 1u << equipSlot;
        const uint32_t entry = profile.equipment[equipSlot];
        if (!entry) status = 1;
        else {
            BagItem item; item.entry = entry; item.count = profile.equipCount[equipSlot];
            item.durLost = profile.durLost[equipSlot]; item.ench = profile.equipEnch[equipSlot];
            const bool heirloom = (profile.heirloomEquipMask & bit) != 0;
            if (heirloom ? profile.heirloomReserve.size() >= 19 : !bagAdd(item)) {
                status = 4; sendChat(0x0A, 0, "Companions: No room to unequip that item.");
            } else {
                if (heirloom) {
                    profile.heirloomReserveDetails.resize(profile.heirloomReserve.size());
                    profile.heirloomReserve.push_back(entry); profile.heirloomReserveDetails.push_back(item);
                }
                world_.companionTempLocks[(size_t)slot] |= bit;
                if (!companionMenuOpen_) companionResumeAt_ = nowMs + 60000u;
                profile.equipment[equipSlot] = 0;
                profile.equipCount[equipSlot] = 1;
                profile.durLost[equipSlot] = 0;
                profile.equipEnch[equipSlot] = ItemEnchants();
                profile.heirloomEquipMask &= ~bit;
                profile.recruitEquipMask &= ~bit;
                world_.setCompanionGivenMask(slot, world_.companionGivenMask(slot) & ~bit);
                world_.applyPassives(*bot);
                world_.companionGearDirty[(size_t)slot] = true;
                saveSoon_ = true;
            }
        }
    } else if (action == 3) {
        const uint32_t entry = profile.equipment[equipSlot];
        if (!entry) status = 1;
        else if (profile.heirloomEquipMask & (1u << equipSlot)) status = 3;   // "That isn't yours."
        else {
            BagItem item;
            item.entry = entry; item.count = profile.equipCount[equipSlot]; item.durLost = profile.durLost[equipSlot];
            item.ench = profile.equipEnch[equipSlot];
            if (!world_.addItemToPlayer(item, nowMs)) status = 2;
            else {
                profile.equipment[equipSlot] = 0;
                profile.equipCount[equipSlot] = 1;
                profile.durLost[equipSlot] = 0;
                profile.equipEnch[equipSlot] = ItemEnchants();
                profile.recruitEquipMask &= ~(1u << equipSlot);
                world_.setCompanionGivenMask(slot, world_.companionGivenMask(slot) & ~(1u << equipSlot));
                world_.applyPassives(*bot);
                world_.companionGearDirty[(size_t)slot] = true;
                sendInventory();
                saveSoon_ = true;
            }
        }
    }
    Writer w;
    w.u8(status); w.u64(guid); w.u16(profile.level); w.u8(profile.cls); w.u8(profile.role);
    w.u32(profile.equipmentLockMask); w.cstr(profile.name);
    for (size_t i = 0; i < profile.equipment.size(); ++i) {
        w.u32(profile.equipment[i]); w.u16(profile.durLost[i]);
    }
    w.u8(profile.autoGear ? 1 : 0); w.u32(profile.heirloomEquipMask); w.u32(profile.recruitEquipMask);
    w.u8(bagCap()); w.u8(profile.bagCount);
    for (uint8_t i = 0; i < profile.bagCount; ++i) { w.u32(profile.bag[i].entry); w.u16(profile.bag[i].count); }
    for (uint8_t i = 0; i < profile.bagCount; ++i) {
        const BagItem& b = profile.bag[i];
        const ItemStats* st = data_->itemStat(b.entry);
        const uint32_t maxDur = st ? st->maxDurability : 0;
        w.u32(maxDur > b.durLost ? maxDur - b.durLost : 0); w.u32(maxDur);
        w.u32(b.ench.prop);
        for (uint32_t id : data_->itemEnchantIds(b.ench)) w.u32(id);
        w.u32(b.ench.tempMs); w.u16(b.ench.charges);
    }
    w.u8((uint8_t)profile.heirloomReserve.size());
    for (uint32_t entry : profile.heirloomReserve) w.u32(entry);
    send(SMSG_VITA_COMPANION_GEAR, w.b);
}

// ---- WoWVita: durability
void OfflineSession::durabilityTick() {
    if (world_.durabilityDeathMsg_) {
        world_.durabilityDeathMsg_ = false;
        Writer w;
        send(0x2BD, w.b);   // SMSG_DURABILITY_DAMAGE_DEATH: "Your equipment has lost durability"
    }
    if (g_realm.itemSets != itemSetsSeen_) {   // (realm rule flipped: set bonuses on / off at once)
        itemSetsSeen_ = g_realm.itemSets;
        if (Entity* p = world_.player()) world_.applyPassives(*p);
    }
    if (g_durability != durabilitySwitchSeen_) {   // the switch flipped (Settings > Realm): shown full / as worn, stats
        durabilitySwitchSeen_ = g_durability;
        world_.recomputeGear();
        world_.durabilityDirty_ = true;
    }
    if (!world_.durabilityDirty_) return;
    world_.durabilityDirty_ = false;
    const CharacterProfile& pr = world_.playerProfile();
    UpdateBuilder u;
    bool any = false;
    for (int slot = 0; slot < 19; ++slot) {
        if (!world_.maxDurability(pr.equipment[(size_t)slot])) continue;
        FieldSet f;
        f.set(UF::ITEM_FIELD_DURABILITY, world_.slotDurability(slot));
        addValues(u, itemGuidFor(true, slot), f);
        any = true;
    }
    for (int i = 0; i < pr.bagCount && i < 16; ++i) {
        if (!world_.maxDurability(pr.bag[i].entry)) continue;
        FieldSet f;
        f.set(UF::ITEM_FIELD_DURABILITY, world_.bagDurability(i));
        addValues(u, itemGuidFor(false, i), f);
        any = true;
    }
    if (any) sendUpdateObject(u.finish());
    sendSelfFields();   // (stats: a broken item's are off, a repaired one's back)
    saveSoon_ = true;
}

// CMSG_REPAIR_ITEM: u64 npc, u64 item (0 = everything). vMaNGOS WorldSession::HandleRepairItemOpcode
void OfflineSession::handleRepair(const Bytes& data, uint32_t nowMs) {
    Reader r(data);
    const uint64_t npc = r.u64(), item = r.u64();
    Entity* p = world_.player();
    const Entity* v = world_.entity(npc);
    if (r.bad || !p || !v || !v->alive() || !(v->npcFlags & 0x4000u)) return;   // UNIT_NPC_FLAG_REPAIR
    if (std::hypot(v->x - p->x, v->y - p->y) > 10.0f) { errorLine("You are too far away.", nowMs); return; }
    if (!g_durability) return;
    const float discount = world_.repPriceMod(*v);
    // Offline-only extension: trailing mode and companion GUID; zero GUID means the active party.
    if (r.left()) {
        const uint8_t mode = r.u8();
        const uint64_t target = r.u64();
        const int slot = target ? world_.botSlotOf(target) : -1;
        if (r.bad || (mode != 1 && mode != 2) || (target && (slot < 0 || !world_.bot(slot)))) {
            errorLine("Invalid companion repair target.", nowMs); return;
        }
        uint32_t quote = world_.companionRepairCost(slot, discount);
        if (mode == 2) {
            if (!quote) { errorLine("No equipped companion items need repair.", nowMs); return; }
            if (!world_.repairCompanions(slot, discount, quote)) {
                errorLine("You do not have enough money to repair companion equipment.", nowMs); return;
            }
            saveSoon_ = true;
            durabilityTick();
            sendInventory();
        }
        // Reuse the offline companion gear channel with a distinct reply status.
        Writer reply; reply.u8(0xFE); reply.u64(target); reply.u8(mode); reply.u32(quote);
        send(SMSG_VITA_COMPANION_GEAR, reply.b);
        return;
    }
    uint32_t cost = 0;
    if (!item) cost = world_.repairAll(discount);
    else {
        const uint32_t low = (uint32_t)item;
        if ((low & 0xFFFFF000u) == (0x40000000u | 0x1000u)) cost = world_.repairItem(true, (int)(low & 0xFFFu), discount, true);
        else if ((low & 0xFFFFF000u) == (0x40000000u | 0x2000u)) cost = world_.repairItem(false, (int)(low & 0xFFFu), discount, true);
    }
    if (trace) trace("repair: " + std::to_string(cost) + "c");
    durabilityTick();
}

// CMSG_AREATRIGGER: an exploration objective, or a door to a dungeon (vMaNGOS WorldSession::HandleAreaTriggerOpcode)
void OfflineSession::handleAreaTrigger(const Bytes& data, uint32_t nowMs) {
    Reader r(data);
    const uint32_t id = r.u32();
    Entity* p = world_.player();
    if (r.bad || !p || !data_ || p->flying) return;   // T4: no triggers on a taxi (HandleAreaTriggerOpcode)
    if (!ghost_ && p->alive()) { world_.exploreTrigger(id); world_.cppQuestHook(1, id); world_.questEventAreaTrigger(id, nowMs); }   // (batch G / I: a C++ script's trigger)
    if (id != 2187)   // pack7 ATRG: 2187's DB script is hand-run on Aurius above (ekAreaTrigger), not on the player
        if (auto at = data_->areaTriggerScripts.find(id); at != data_->areaTriggerScripts.end() && p->alive() && !ghost_) {
            const WorldData::AreaTriggerScript& t = at->second;
            const bool cooled = !t.cooldown || nowMs >= world_.areaTriggerCooldownUntil[id];
            if (cooled && (!t.condition || world_.conditionMet(t.condition, p, p))) {
                if (t.cooldown) world_.areaTriggerCooldownUntil[id] = nowMs + t.cooldown * 1000u;
                world_.runDbScript(1, t.script, p, p, nowMs);   // ScriptsStart(sAreaTriggerScripts, script_id, player, player)
            }
        }
    if (data_->taverns.count(id) && !ghost_ && world_.inTavern(id)) {   // T4: the inn must actually contain us
        if (p->alive() && world_.restTrigger != id)
            speakParty(CompanionDialogue::WorldInn, nowMs);
        world_.restTrigger = id;
        if (world_.playerProfileMutable().restType != 1) { world_.playerProfileMutable().restType = 1; world_.restDirty_ = true; }
    }
    auto it = data_->areaTeleports.find(id);
    if (it == data_->areaTeleports.end()) return;
    const AreaTeleport& t = it->second;
    if (!ghost_ && p->alive() && dialogueDungeonFound(data_->isInstance(mapId_), data_->isInstance(t.map), data_->hasMap(t.map)))
        speakParty(CompanionDialogue::WorldDungeonFound, nowMs);
    auto message = [&](const std::string& text) {
        Writer w;
        w.u32((uint32_t)text.size() + 1);
        w.cstr(text);
        send(0x2B8, w.b);   // SMSG_AREA_TRIGGER_MESSAGE
    };
    if (trace) trace("area trigger " + std::to_string(id) + " -> map " + std::to_string(t.map) + " (" + t.name + ")");
    // T6: vMaNGOS HandleAreaTriggerOpcode's ghost rules. A ghost may zone into a dungeon
    // only when its corpse is in that dungeon or in one nested inside it: the parent chain
    // is walked from the corpse's map (the pack's parent column is all zero, so the two
    // nested pairs are named - Molten Core in Blackrock Depths, Blackwing Lair in Upper
    // Blackrock Spire). When the door leads to the parent, the landing is swapped for the
    // corpse map's own entrance trigger (ObjectMgr::GetMapEntranceTrigger), so the ghost
    // lands at the inner entrance, not at the parent door.
    const AreaTeleport* tp = &t;
    bool ghostToCorpse = false;
    if (ghost_ && data_->isInstance(t.map)) {
        bool found = false;
        if (corpse_.set && data_->hasMap(corpse_.map)) {
            uint32_t m = corpse_.map;
            for (int hop = 0; hop < 4 && m; ++hop) {
                if (m == t.map) { found = true; break; }
                auto mi = data_->mapInfo.find(m);
                uint32_t parent = mi != data_->mapInfo.end() ? mi->second.parent : 0;
                if (!parent) parent = m == 409 ? 230 : m == 469 ? 229 : 0;   // MC in BRD, BWL in UBRS
                if (!parent) break;
                m = parent;
            }
        }
        if (!found) {
            const auto mi = data_->mapInfo.find(t.map);
            message("You cannot enter " + (mi != data_->mapInfo.end() && !mi->second.name.empty() ? mi->second.name : t.name) +
                    " while in ghost form.");
            return;
        }
        if (t.map != corpse_.map) {
            // the inner entrance: upstream takes the first trigger into the corpse's map;
            // here the choice is made steady - no required condition first, then lowest id
            // (Molten Core's three entrances share one landing; the Blackrock Depths portal
            // is the one without an attunement condition)
            const AreaTeleport* inner = nullptr;
            uint32_t innerId = 0;
            for (const auto& [tid, tt] : data_->areaTeleports) {
                if (tt.map != corpse_.map) continue;
                if (!inner || (inner->condition && !tt.condition) ||
                    ((inner->condition != 0) == (tt.condition != 0) && tid < innerId)) {
                    inner = &tt;
                    innerId = tid;
                }
            }
            if (inner) tp = inner;
        }
        ghostToCorpse = tp->map == corpse_.map;
    }
    if (!p->alive() && !ghost_) return;
    // vMaNGOS HandleAreaTriggerOpcode: the (possibly swapped) trigger's level and
    // required_condition both gate, ghosts included
    if (tp->reqLevel && p->level < tp->reqLevel) {
        message(tp->message.empty() ? "You must be at least level " + std::to_string(tp->reqLevel) + " to enter." : tp->message);
        return;
    }
    if (tp->condition && !world_.conditionMet(tp->condition, p, p)) {
        if (!tp->message.empty()) message(tp->message);
        return;
    }
    if (tp->map != mapId_ && !data_->hasMap(tp->map)) { message("That place is not in this world pack."); return; }
    // Player::TeleportTo revives a ghost zoning into its corpse's map at half health,
    // before the entry checks - so a blocked ghost is left alive at the outside entrance
    if (ghostToCorpse) resurrect(50, false, nowMs);
    if (tp->map != mapId_ && world_.instanceEntryTooMany(tp->map, nowMs)) {
        Writer w; w.u8(3); send(0x40, w.b);   // SMSG_TRANSFER_ABORTED: TRANSFER_ABORT_TOO_MANY_INSTANCES
        return;
    }
    // DungeonMap::CanEnter: no zoning into a raid while an encounter is in progress and
    // the group is in combat inside (the player is alive here - a ghost was just revived)
    if (tp->map != mapId_ && world_.encounterBlocksEntry(tp->map)) {
        Writer w; w.u8(5); send(0x40, w.b);   // SMSG_TRANSFER_ABORTED: TRANSFER_ABORT_ZONE_IN_COMBAT
        return;
    }
    if (tp->map == mapId_) ghostTeleport(tp->x, tp->y, tp->z, nowMs);
    else transferTo(tp->map, tp->x, tp->y, tp->z, tp->o, nowMs);
}

void OfflineSession::handleQuery(uint16_t op, const Bytes& data, uint32_t nowMs) {
    (void)nowMs;
    Reader r(data);
    switch (op) {
        case CMSG_NAME_QUERY: sendPlayerName(r.u64()); break;
        case CMSG_CREATURE_QUERY: { uint32_t entry = r.u32(); r.u64(); sendCreatureQuery(entry); break; }
        case CMSG_GAMEOBJECT_QUERY: {
            uint32_t entry = r.u32();
            Writer w;
            const GoTemplate* t = data_ ? data_->gameObject(entry) : nullptr;
            if (!t) {
                w.u32(entry | 0x80000000u);
            } else {   // WoWVita: the pack's world objects
                w.u32(entry);
                w.u32(t->type);
                w.u32(t->displayId);
                w.cstr(loc(LocSurface::GameObject, entry, LocField::Name, t->name));
                w.u8(0); w.u8(0); w.u8(0);   // name2..4
                for (uint32_t v : t->data) w.u32(v);
            }
            send(SMSG_GAMEOBJECT_QUERY_RESPONSE, w.b);
            break;
        }
        case CMSG_ITEM_QUERY_SINGLE: { uint32_t entry = r.u32(); sendItemQuery(entry); break; }
        case CMSG_REQUEST_PARTY_MEMBER_STATS: {
            const uint64_t g = r.u64();
            for (int i = 0; i < kMaxGroup; ++i) {
                const Entity* b = world_.bot(i);
                if (!b || b->guid != g) continue;
                Writer w;
                w.packedGuid(b->guid);
                w.u32(0xFF);
                w.u8(b->alive() ? 1 : 4);
                w.u16((uint16_t)std::max<int32_t>(0, b->hp));
                w.u16((uint16_t)b->maxHp);
                w.u8(b->powerType);
                w.u16((uint16_t)std::max<int32_t>(0, b->power));
                w.u16((uint16_t)b->maxPower);
                w.u16(b->level);
                w.u16((uint16_t)(data_ ? data_->zoneId : 0));
                send(SMSG_PARTY_MEMBER_STATS_FULL, w.b);
                break;
            }
            break;
        }
        case CMSG_SET_SELECTION: target_ = r.u64(); break;
        default: break;
    }
}

// ---------------------------------------------------------------- events -> packets
void OfflineSession::dispatchEvents(uint32_t nowMs) {
    const SimEvent* ev = world_.events();
    const int n = world_.eventCount();
    bool inventoryDirty = false, questLogDirty = false;
    unsigned consumedBagBefore = 0;
    bool consumedRanged = false, structuralConsumption = false, otherInventory = false;
    std::vector<uint32_t> consumedEntries;
    for (int i = 0; i < n; ++i) {
        const SimEvent& e = ev[i];
        Entity* a = world_.entity(e.a);
        Entity* b = world_.entity(e.b);
        switch (e.type) {
            case SimEvent::Damage: {
                if (!a || !b) break;
                if (e.spell == 0) {
                    Writer w;
                    if (e.value <= 0) {
                        if (e.flags & 0x28) {   // WoWVita step 2: dodged / parried / absorbed (victim state 2 / 3)
                            w.u32(0);
                            w.packedGuid(a->guid);
                            w.packedGuid(b->guid);
                            w.u32(0);
                            w.u8(1);
                            w.u32(0); w.f32(0); w.u32(0); w.u32(0); w.u32(0);
                            w.u32((e.flags & 0x20) ? 1u : 2u);
                            w.u32(0); w.u32(0); w.u32(0);
                            send(SMSG_ATTACKERSTATEUPDATE, w.b);
                            break;
                        }
                        w.u32(0x10);   // miss
                        w.packedGuid(a->guid);
                        w.packedGuid(b->guid);
                        w.u32(0);
                        w.u8(0);
                        w.u32(0);
                        w.u32(0); w.u32(0);
                        send(SMSG_ATTACKERSTATEUPDATE, w.b);
                        break;
                    }
                    w.u32((e.flags & 2) ? 0x80u : 0u);
                    w.packedGuid(a->guid);
                    w.packedGuid(b->guid);
                    w.u32((uint32_t)e.value);
                    w.u8(1);
                    w.u32(0);                       // school: physical
                    w.f32((float)e.value);
                    w.u32((uint32_t)e.value);
                    w.u32(0); w.u32(0);
                    w.u32(1);                       // victim state: hit
                    w.u32(0);                       // attacker state
                    w.u32(0);                       // melee spell id
                    send(SMSG_ATTACKERSTATEUPDATE, w.b);
                } else if (e.value <= 0 && (e.flags & 0x78)) {   // WoWVita step 2: a spell that missed / was dodged / resisted
                    Writer w;
                    w.u32(e.spell);
                    w.u64(a->guid);
                    w.u8(0);
                    w.u32(1);
                    w.u64(b->guid);
                    w.u8((e.flags & 0x10) ? 1 : (e.flags & 0x08) ? 3 : (e.flags & 0x20) ? 8 : 2);   // miss / dodge / absorb / resist
                    send(SMSG_SPELLLOGMISS, w.b);
                    break;
                } else if (e.flags & 4) {   // WoWVita step 2: a damage-over-time tick
                    Writer w;
                    w.packedGuid(b->guid);
                    w.packedGuid(a->guid);
                    w.u32(e.spell);
                    w.u32(1);
                    w.u32(3);
                    w.u32((uint32_t)std::max<int32_t>(0, e.value));
                    w.u32(e.school);
                    w.u32(0); w.u32(0);
                    send(SMSG_PERIODICAURALOG, w.b);
                } else {
                    Writer w;
                    w.packedGuid(b->guid);
                    w.packedGuid(a->guid);
                    w.u32(e.spell);
                    w.u32((uint32_t)e.value);
                    w.u8(e.school);
                    w.u32(0); w.u32(0);
                    w.u8(0); w.u8(0);
                    w.u32(0);
                    w.u32((e.flags & 2) ? 2u : 0u);
                    send(SMSG_SPELLNONMELEEDAMAGELOG, w.b);
                }
                FieldSet f;
                f.set(UF::UNIT_HEALTH, (uint32_t)std::max<int32_t>(0, b->hp));
                UpdateBuilder u;
                addValues(u, b->guid, f);
                sendUpdateObject(u.finish());
                break;
            }
            case SimEvent::Heal: {
                if (!a || !b) break;
                if (a->bot && !(e.flags & 4) && e.value > 0) speakCompanion(world_.botSlotOf(a->guid), CompanionDialogue::AbilityHeal, nowMs);
                Writer w;
                w.packedGuid(b->guid);
                w.packedGuid(a->guid);
                w.u32(e.spell);
                if (e.flags & 4) {   // WoWVita step 2: a heal-over-time tick
                    w.u32(1); w.u32(8);
                    w.u32((uint32_t)std::max<int32_t>(0, e.value));
                    send(SMSG_PERIODICAURALOG, w.b);
                } else {
                    w.u32((uint32_t)std::max<int32_t>(0, e.value));
                    w.u8((e.flags & 2) ? 1 : 0);
                    send(SMSG_SPELLHEALLOG, w.b);
                }
                FieldSet f;
                f.set(UF::UNIT_HEALTH, (uint32_t)std::max<int32_t>(0, b->hp));
                UpdateBuilder u;
                addValues(u, b->guid, f);
                sendUpdateObject(u.finish());
                break;
            }
            case SimEvent::Death: {
                if (!a) break;
                FieldSet f;
                f.set(UF::UNIT_HEALTH, 0);
                if (a->objType == 3) f.set(UF::UNIT_DYNAMIC_FLAGS, 1);
                UpdateBuilder u;
                addValues(u, a->guid, f);
                sendUpdateObject(u.finish());
                if (a->self) {
                    ++stats.deaths;
                    sendChat(0x0A, 0, "You have died. Release your spirit, then reclaim your corpse.");
                }
                if (a->objType == 3) ++stats.kills;
                if (a->objType == 3 && data_ && raidSizeFor(mapId_) && (a->guid >> 52) == 0xF13) {   // batch H: a raid boss's lockout
                    const CreatureTemplate* ct = data_->creature(a->entry);
                    const uint32_t idx = (uint32_t)(a->guid & 0xFFFFFF);
                    // vMaNGOS binds the raid on any LOCK_TAPPERS_TO_RAID_ON_DEATH creature, not only rank 3
                    if (ct && (ct->rank == 3 || (data_->staticFlags2(a->entry) & 0x4u)) && idx && idx <= data_->spawns.size()) raidBossDied(mapId_, idx - 1);
                }
                if (a->objType == 3 && b && (b->self || b->bot)) basicsEvent(4, nowMs);   // WoWVita: The Basics' fights
                if (a->petOwner) speakCompanion(world_.botSlotOf(a->petOwner), CompanionDialogue::AbilityPetDeath, nowMs);
                // One kill remark per enemy death; never celebrate the player's death.
                if (a->objType == 3 && !a->petOwner && b) {
                    if (b->bot) speakCompanion(world_.botSlotOf(b->guid), CompanionDialogue::CombatSelfKill, nowMs);
                    else if (b->self) speakParty(CompanionDialogue::CombatPlayerKill, nowMs);
                    else if (b->petOwner && ((world_.player() && b->petOwner == world_.player()->guid) || world_.botSlotOf(b->petOwner) >= 0))
                        speakParty(CompanionDialogue::CombatDefeat, nowMs);
                }
                // The attacker's auto-attack stops when the victim dies.
                if (b && b->self) {
                    Writer w;
                    w.packedGuid(b->guid);
                    w.packedGuid(a->guid);
                    w.u32(0);
                    send(SMSG_ATTACKSTOP, w.b);
                }
                break;
            }
            case SimEvent::Appear: {   // WoWVita: the spawn grid brought a creature into range
                if (!a || a->hidden) break;
                UpdateBuilder u;
                if (a->objType == 5) {   // WoWVita: a world object
                    const uint32_t dyn = world_.goDynFlags(*a);
                    goDyn_[a->guid] = dyn | ((uint32_t)a->goState << 8) | (a->goFlags << 16);
                    addGoCreate(u, *a, data_ && a->goSpawn >= 0 ? &data_->goSpawns[(size_t)a->goSpawn] : nullptr, dyn, elevatorProgress(data_, *a), transportPause(data_, *a));
                } else {
                    addCreatureCreate(u, *a);
                }
                sendUpdateObject(u.finish());
                break;
            }
            case SimEvent::MonsterChat: {   // WoWVita step 6: a creature says / yells / emotes / whispers a broadcast text
                if (!a || !data_) break;
                auto it = data_->texts.find(e.spell);
                if (it == data_->texts.end()) break;
                // batch M: BroadcastText::GetText by the speaker's gender - a female creature says the female text
                const bool femaleSpeaker = a->objType == 3 && data_->femaleCreatures.count(a->entry);
                const bool femaleLine = (femaleSpeaker && !it->second.female.empty()) || it->second.male.empty();
                std::string text = loc(LocSurface::BroadcastText, e.spell,
                                       femaleLine ? LocField::Female : LocField::Male,
                                       femaleLine ? it->second.female : it->second.male);
                const std::string name = creatureName(*a);
                const Entity* tgt = e.b ? world_.entity(e.b) : nullptr;
                const CharacterProfile& pr = tgt && (tgt->self || tgt->bot) ? world_.profileOf(*tgt) : world_.playerProfile();
                {   // batch M: "$gmale:female;" by the target's gender (player, companion or female creature)
                    const bool fem = tgt && ((tgt->self || tgt->bot) ? world_.profileOf(*tgt).gender == 1
                                             : tgt->objType == 3 && data_->femaleCreatures.count(tgt->entry));
                    for (size_t p0 = text.find('$'); p0 != std::string::npos && p0 + 1 < text.size(); p0 = text.find('$', p0 + 1)) {
                        if (text[p0 + 1] != 'g' && text[p0 + 1] != 'G') continue;
                        const size_t colon = text.find(':', p0 + 2), semi = colon == std::string::npos ? colon : text.find(';', colon + 1);
                        if (semi == std::string::npos) break;
                        const std::string pick = fem ? text.substr(colon + 1, semi - colon - 1) : text.substr(p0 + 2, colon - p0 - 2);
                        text.replace(p0, semi - p0 + 1, pick);
                    }
                }
                static const char* kClass[12] = {"", "Warrior", "Paladin", "Hunter", "Rogue", "Priest", "", "Shaman", "Mage", "Warlock", "", "Druid"};
                static const char* kRace[9] = {"", "Human", "Orc", "Dwarf", "Night Elf", "Undead", "Tauren", "Gnome", "Troll"};
                auto subst = [&](const std::string& key, const std::string& val) {
                    for (size_t p = text.find(key); p != std::string::npos; p = text.find(key, p + val.size())) text.replace(p, key.size(), val);
                };
                const std::string tname = tgt ? (tgt->self ? playerName_ : tgt->bot ? world_.profileOf(*tgt).name
                                                 : (tgt->objType == 3 ? creatureName(*tgt) : std::string(""))) : std::string("");
                subst("$n", tname); subst("$N", tname);
                subst("$c", pr.cls < 12 ? kClass[pr.cls] : ""); subst("$C", pr.cls < 12 ? kClass[pr.cls] : "");
                subst("$r", pr.race < 9 ? kRace[pr.race] : ""); subst("$R", pr.race < 9 ? kRace[pr.race] : "");
                uint8_t type = 0x0B;   // say
                switch (e.value) {
                    case 1: case 6: type = 0x0C; break;            // yell, zone yell
                    case 2: case 3: case 7: type = 0x0D; break;    // (boss / zone) emote: "<name> <text>"
                    case 4: case 5: type = 0x1A; break;            // (boss) whisper
                    default: break;
                }
                if (type == 0x0D) {   // the client puts the name first
                    if (text.rfind("%s ", 0) == 0) text = text.substr(3);
                    subst("%s", name);
                } else {
                    subst("%s", name);
                }
                if (type == 0x1A && !(tgt && tgt->self)) break;   // (a whisper to someone else)
                sendChat(type, a->guid, text, name);
                break;
            }
            case SimEvent::Emote: {   // SMSG_EMOTE: u32 emote, u64 guid
                if (!a) break;
                Writer w;
                w.u32(e.spell);
                w.u64(a->guid);
                send(0x103, w.b);
                break;
            }
            case SimEvent::TextEmote: {   // SMSG_TEXT_EMOTE: u64 who, u32 text emote, u32 emote num, u32 name len, name
                if (!a) break;
                const Entity* tgt = e.b ? world_.entity(e.b) : nullptr;
                const std::string nm = tgt ? (tgt->self ? playerName_ : tgt->bot ? world_.profileOf(*tgt).name
                                                           : tgt->objType == 3 ? creatureName(*tgt) : std::string())
                                           : std::string();
                Writer w;
                w.u64(a->guid); w.u32(e.spell); w.u32(0xFFFFFFFFu);
                w.u32((uint32_t)nm.size() + 1);
                w.raw(Bytes(nm.begin(), nm.end())); w.u8(0);
                send(0x105, w.b);
                break;
            }
            case SimEvent::CenterText: {   // offline only: the client shows it as centre-screen text (Chat::CenterText)
                if (e.spell >= 8) break;
                sendChat(0xE0, 0, kCthunWhispers[e.spell].text, "C'Thun");
                break;
            }
            case SimEvent::PlaySound: {   // SMSG_PLAY_SOUND u32 / SMSG_PLAY_OBJECT_SOUND u32 + u64 source (distance)
                if (!e.spell) break;
                Writer w;
                w.u32(e.spell);
                if (e.value == 1) { w.u64(a ? a->guid : 0); send(632, w.b); }
                else send(722, w.b);
                break;
            }
            case SimEvent::AiReaction: {   // SMSG_AI_REACTION: u64 guid, u32 reaction (0: alert - a stealthed player was noticed)
                if (!a) break;
                Writer w;
                w.u64(a->guid);
                w.u32(e.spell);
                send(0x13C, w.b);
                break;
            }
            case SimEvent::GameObjectCustomAnim: {   // SMSG_GAMEOBJECT_CUSTOM_ANIM: guid, animation id
                if (!a || a->objType != 5) break;
                Writer w;
                w.u64(a->guid);
                w.u32(e.spell);
                send(SMSG_GAMEOBJECT_CUSTOM_ANIM, w.b);
                break;
            }
            case SimEvent::UnitField: {   // a script changed a field the client shows
                if (!a) break;
                FieldSet f;
                uint32_t v = (uint32_t)e.value;
                if (e.spell == UF::UNIT_BYTES_1&& world_.useSpellEngine()) v = (v & 0xFFu) | ((uint32_t)world_.spellState(*a).form << 16) | (world_.veilByte(*a) << 24);   // (the form and the veil keep)
                f.set((uint16_t)e.spell, v);
                UpdateBuilder u;
                addValues(u, a->guid, f);
                sendUpdateObject(u.finish());
                if (e.flags == 0x29 && a->self) { Writer w; w.u8((uint8_t)e.value); send(0x29D, w.b); }   // SMSG_STANDSTATE_UPDATE
                break;
            }
            case SimEvent::Vanish: {   // ... and took one out of it (the entity is gone: only the guid is left)
                Writer w;
                w.u64(e.a);
                send(0x0AA, w.b);   // SMSG_DESTROY_OBJECT
                goDyn_.erase(e.a);
                break;
            }
            case SimEvent::Respawn: {
                if (!a) break;
                FieldSet f;
                f.set(UF::UNIT_HEALTH, (uint32_t)std::max<int32_t>(0, a->hp));
                f.set(UF::UNIT_DYNAMIC_FLAGS, 0);
                UpdateBuilder u;
                addValues(u, a->guid, f);
                sendUpdateObject(u.finish());
                break;
            }
            case SimEvent::XpGain: {   // (parity sweep 4: the victim, rested XP, kill or not - Player::SendLogXPGain)
                if (!a) break;
                Writer w;
                w.u64(e.b);
                w.u32((uint32_t)std::max<int32_t>(0, e.value));
                w.u8(e.school);      // 0 a kill, 1 anything else
                if (e.school == 0) {
                    w.u32((uint32_t)std::max<int32_t>(0, e.value - (int32_t)e.spell));   // without the rested part
                    w.f32(1.0f);
                }
                send(SMSG_LOG_XPGAIN, w.b);
                sendSelfFields();
                break;
            }
            case SimEvent::LevelUp: {
                saveSoon_ = true;
                if (a && a->bot) {   // WoWVita: a companion levelled with you: its frame and nameplate get the new numbers
                    FieldSet f;
                    f.set(UF::UNIT_LEVEL, a->level);
                    f.set(UF::UNIT_HEALTH, (uint32_t)std::max<int32_t>(0, a->hp));
                    f.set(UF::UNIT_MAXHEALTH, a->maxHp);
                    f.set(UF::UNIT_MAXPOWER1 + a->powerType, wireMaxPower(*a));
                    UpdateBuilder u;
                    addValues(u, a->guid, f);
                    sendUpdateObject(u.finish());
                    break;
                }
                if (a) sendChat(0x0A, 0, "You have reached level " + std::to_string((int)e.value) + "!");
                sendSelfFields();
                break;
            }
            case SimEvent::AttackStarted: {
                if (!a || !b) break;
                Writer w;
                w.u64(a->guid);
                w.u64(b->guid);
                send(SMSG_ATTACKSTART, w.b);
                if (a->petOwner && b->objType == 3) speakCompanion(world_.botSlotOf(a->petOwner), CompanionDialogue::AbilityPetEngage, nowMs);
                if (a->bot && b->objType == 3) {
                    const auto* ct = data_ ? data_->creature(b->entry) : nullptr;
                    CompanionDialogue line = CompanionDialogue::CombatEnter;
                    if (ct) {
                        if (ct->rank == 3) line = CompanionDialogue::CombatBoss;
                        else if (ct->rank == 1 || ct->rank == 2) line = CompanionDialogue::CombatElite;
                        else if (ct->creatureType == 6) line = CompanionDialogue::EnemyUndead;
                        else if (ct->creatureType == 4) line = CompanionDialogue::EnemyElemental;
                        else if (ct->name.find("Murloc") != std::string::npos) line = CompanionDialogue::EnemyMurloc;
                        else if (ct->name.find("Gnoll") != std::string::npos) line = CompanionDialogue::EnemyGnoll;
                    }
                    speakCompanion(world_.botSlotOf(a->guid), line, nowMs);
                }
                break;
            }
            case SimEvent::AttackStopped: {
                if (!a) break;
                Writer w;
                w.packedGuid(a->guid);
                w.packedGuid(e.b);
                w.u32(0);
                send(SMSG_ATTACKSTOP, w.b);
                break;
            }
            case SimEvent::AttackError: {   // #204: value is the SMSG_ATTACKSWING_* opcode (BADFACING: the client turns to the target)
                if (a && a->self && e.value == SMSG_ATTACKSWING_BADFACING) send(SMSG_ATTACKSWING_BADFACING);
                break;
            }
            case SimEvent::CastStarted: {
                if (!a) break;
                if (e.flags & 1) {   // WoWVita step 2: a channel (after its SPELL_GO)
                    FieldSet f;
                    f.set(UF::UNIT_CHANNEL_SPELL, e.spell);
                    f.set(UF::UNIT_FIELD_CHANNEL_OBJECT, (uint32_t)e.b);
                    f.set((uint16_t)(UF::UNIT_FIELD_CHANNEL_OBJECT + 1), (uint32_t)(e.b >> 32));
                    UpdateBuilder u;
                    addValues(u, a->guid, f);
                    sendUpdateObject(u.finish());
                    if (a->self) {
                        Writer w;
                        w.u32(e.spell);
                        w.u32((uint32_t)std::max<int32_t>(0, e.value));
                        send(MSG_CHANNEL_START, w.b);
                    }
                    break;
                }
                sendSpellStart(*a, e.spell, e.b, (uint32_t)std::max<int32_t>(0, e.value), e.school);
                break;
            }
            case SimEvent::CastFinished: {
                if (!a) break;
                if (trace && (e.spell == 75 || e.spell == 2764 || e.spell == 5019 || e.spell == 3018))   // (the bow animation: did the shot's SPELL_GO go out?)
                    trace("ranged go: " + std::string(a->self ? "player" : a->bot ? "companion" : "unit") + " spell " + std::to_string(e.spell) + " ranged item " +
                          std::to_string(world_.profileOf(*a).equipment[17]));
                sendSpellGo(*a, e.spell, e.b, e.school, (e.flags & 1) != 0);
                break;
            }
            case SimEvent::CastFailed: {
                if (!a) break;
                if (e.flags) {   // WoWVita step 2: the engine's (a SpellCastResult code; 0xFF: a channel ended)
                    const bool channelEnd = e.flags == 0xFF;
                    if (channelEnd || e.flags == 35) {
                        FieldSet f;
                        f.set(UF::UNIT_CHANNEL_SPELL, 0);
                        f.set(UF::UNIT_FIELD_CHANNEL_OBJECT, 0);
                        f.set((uint16_t)(UF::UNIT_FIELD_CHANNEL_OBJECT + 1), 0);
                        UpdateBuilder u;
                        addValues(u, a->guid, f);
                        sendUpdateObject(u.finish());
                        if (a->self) { Writer w; w.u32(0); send(MSG_CHANNEL_UPDATE, w.b); }
                    }
                    if (!channelEnd && a->self && e.spell) sendEngineCastResult(e.spell, e.flags);
                    if (trace && a->self && !channelEnd) trace("cast " + std::to_string(e.spell) + " ended with result " + std::to_string((unsigned)e.flags));
                    break;
                }
                sendCastFailed(*a, e.spell, (uint8_t)e.value);
                break;
            }
            case SimEvent::AuraApplied: {
                if (!a) break;
                const int slot = e.flags;   // the slot assigned by World::addAura
                if (slot < 0 || slot >= kAuraSlots) break;
                FieldSet f;
                f.set((uint16_t)(UF::UNIT_FIELD_AURA + slot), e.spell);
                UpdateBuilder u;
                addValues(u, a->guid, f);
                sendUpdateObject(u.finish());
                if (a->self) {
                    Writer w;
                    w.u8((uint8_t)slot);
                    w.u32((uint32_t)std::max<int32_t>(0, e.value));
                    send(SMSG_UPDATE_AURA_DURATION, w.b);
                }
                break;
            }
            case SimEvent::AuraRemoved: {
                if (!a) break;
                const int slot = e.value;   // the slot the aura had before it was removed
                if (slot < 0 || slot >= kAuraSlots) break;
                FieldSet f;
                f.set((uint16_t)(UF::UNIT_FIELD_AURA + slot), 0);
                UpdateBuilder u;
                addValues(u, a->guid, f);
                sendUpdateObject(u.finish());
                break;
            }
            case SimEvent::LootReady:
                if (a) {   // parity audit N11: an untapped/empty corpse gets no lootable sparkle
                    bool any = a->lootMoney != 0;
                    for (int i = 0; i < a->lootCount; ++i) any = any || !a->loot[(size_t)i].taken;
                    FieldSet f;
                    f.set(UF::UNIT_DYNAMIC_FLAGS, any ? 1u : 0u);
                    UpdateBuilder u;
                    addValues(u, a->guid, f);
                    sendUpdateObject(u.finish());
                }
                break;
            case SimEvent::ItemConsumed:
                inventoryDirty = true;
                saveSoon_ = true;
                if (e.flags == 1) consumedRanged = true;
                else {
                    consumedBagBefore = std::max(consumedBagBefore, e.spell);
                    structuralConsumption |= e.flags == 2;
                    consumedEntries.push_back((uint32_t)e.b);
                    questLogDirty = true;
                }
                break;
            case SimEvent::ItemGained:
                otherInventory = true;
                inventoryDirty = true;
                saveSoon_ = true;
                if (world_.questLog().size() && data_) {   // WoWVita: an item a quest wants: its "x/y" line
                    bool wanted = false;
                    for (const QuestLogEntry& ql : world_.questLog())
                        if (const QuestDef* q = data_->quest(ql.id))
                            for (uint32_t it : q->reqItem) wanted = wanted || (it && it == (uint32_t)e.b);
                    if (wanted) {
                        Writer w;
                        w.u32((uint32_t)e.b);
                        w.u32((uint32_t)e.value);
                        send(SMSG_QUESTUPDATE_ADD_ITEM, w.b);
                        questLogDirty = true;
                    }
                }
                if (data_) {
                    const ItemTemplate* it = data_->item((uint32_t)e.b);
                    if (it) {   // SMSG_ITEM_PUSH_RESULT as vMaNGOS Player::SendNewItem: the client prints the line and plays the pick-up sound ("lootitem")
                        Writer w;
                        w.u64(world_.player() ? world_.player()->guid : 0);
                        w.u32(0); w.u32(0); w.u32(1);   // received (0: loot), created, show in chat
                        w.u8(0xFF); w.u32(0xFFFFFFFFu);   // bag, slot
                        w.u32((uint32_t)e.b); w.u32(0); w.u32(0);   // item, suffix factor, random property
                        w.u32((uint32_t)e.value);
                        send(0x166, w.b);   // SMSG_ITEM_PUSH_RESULT
                    }
                }
                break;
            case SimEvent::Looted:
                saveSoon_ = true;
                sendSelfFields();
                break;
            case SimEvent::PowerChanged:
                if (a && a->self) sendSelfFields();
                break;
            case SimEvent::QuestProgress: {   // WoWVita: spell = quest, value = count, flags = objective (0xFF accepted)
                questLogDirty = true;
                saveSoon_ = true;
                const QuestDef* q = data_ ? data_->quest(e.spell) : nullptr;
                if (!q || e.flags >= 4) break;
                Writer w;
                w.u32(q->id);
                w.u32(q->killEntry[e.flags]);
                w.u32((uint32_t)e.value);
                w.u32(q->killCount[e.flags]);
                w.u64(e.b);
                send(SMSG_QUESTUPDATE_ADD_KILL, w.b);
                break;
            }
            case SimEvent::QuestComplete:
                questLogDirty = true;
                if (e.value == 1 && e.spell) {
                    Writer w;
                    w.u32(e.spell);
                    send(SMSG_QUESTUPDATE_COMPLETE, w.b);
                    speakParty(CompanionDialogue::QuestComplete, nowMs);
                } else if (e.value == 2 && e.spell) {   // batch B: failed (an escort)
                    Writer w;
                    w.u32(e.spell);
                    send(0x196, w.b);   // SMSG_QUESTUPDATE_FAILED
                }
                break;
            case SimEvent::Message:
                if (e.flags == 0xFE && e.spell) {   // WoWVita step 2: a spell learned (a spell's effect, a level)
                    Writer w;
                    w.u32(e.spell);
                    send(SMSG_LEARNED_SPELL, w.b);
                    saveSoon_ = true;
                    break;
                }
                if (e.flags == 0xFA) {   // WoWVita step 4: a gathered node / skinned corpse / caught fish: its loot
                    if (trace) { char lb[80]; snprintf(lb, sizeof lb, "cast %u opened the loot of %llx: %s", (unsigned)e.spell, (unsigned long long)e.b, world_.entity(e.b) ? "found" : "NOT FOUND"); trace(lb); }
                    if (Entity* t = world_.entity(e.b)) sendLootWindow(*t);
                    break;
                }
                if (e.flags == 0xE7) {   // batch E: the pet's happiness (POWER5) and loyalty (UNIT_FIELD_BYTES_1 byte 1)
                    if (const Entity* pet = world_.entity(e.b)) {
                        FieldSet f;
                        f.set(UF::UNIT_POWER1 + 4, pet->petHappiness);
                        f.set(UF::UNIT_BYTES_1, (uint32_t)pet->standState | ((uint32_t)pet->petLoyalty << 8));
                        if (pet->petHunter) f.set(UF::UNIT_TRAINING_POINTS, world_.petTrainingPointsField(*pet));
                        UpdateBuilder u;
                        addValues(u, pet->guid, f);
                        sendUpdateObject(u.finish());
                    }
                    break;
                }
                if (e.flags == 0xE4) {   // Ritual of Summoning: the place is marked (SMSG_AREA_TRIGGER_MESSAGE)
                    const std::string text = "Recall point marked";
                    Writer w; w.u32((uint32_t)text.size() + 1); w.cstr(text); send(0x2B8, w.b);
                    break;
                }
                if (e.flags == 0xE5) {   // batch J: an object needs an item (SMSG_AREA_TRIGGER_MESSAGE "Requires ...")
                    const ItemTemplate* it = data_ ? data_->item((uint32_t)e.value) : nullptr;
                    const std::string text = "Requires " + (it ? loc(LocSurface::Item, (uint32_t)e.value, LocField::Name, it->name)
                                                                : std::string("an item"));
                    Writer w; w.u32((uint32_t)text.size() + 1); w.cstr(text); send(0x2B8, w.b);
                    break;
                }
                if (e.flags == 0xE6) {   // batch E: the pet ran away (SMSG_PET_BROKEN)
                    send(0x2AF);
                    saveSoon_ = true;
                    break;
                }
                if (e.flags == 0xE1) { send(0x168); break; }   // remainders 19: SMSG_DUEL_OUTOFBOUNDS
                if (e.flags == 0xE2) { send(0x169); break; }   // remainders 19: SMSG_DUEL_INBOUNDS
                if (e.flags == 0xE9) {   // batch C2: a duel's end - SMSG_DUEL_WINNER (u8 0 won / 1 fled, winner, loser), SMSG_DUEL_COMPLETE
                    auto nameOf = [&](uint64_t g) -> std::string {
                        const Entity* x = world_.entity(g);
                        if (!x) return std::string();
                        return world_.profileOf(*x).name;
                    };
                    if (e.a && e.b) {
                        Writer w;
                        w.u8(e.school ? 1 : 0);
                        w.cstr(nameOf(e.a));
                        w.cstr(nameOf(e.b));
                        send(0x16B, w.b);
                    }
                    Writer c;
                    c.u8(e.value ? 1 : 0);
                    send(0x16A, c.b);
                    break;
                }
                if (e.flags == 0xEA) {   // batch C: a bag item's fields changed (a lockbox picked open, an enchantment)
                    const CharacterProfile& pr = world_.playerProfile();
                    UpdateBuilder u;   // (the worn items' enchantments: their values)
                    for (int slot = 0; slot < 19; ++slot) {
                        if (!pr.equipment[(size_t)slot]) continue;
                        FieldSet f;
                        setEnchantFields(f, pr.equipEnch[(size_t)slot], data_);
                        addValues(u, itemGuidFor(true, slot), f);
                    }
                    sendUpdateObject(u.finish());
                    resendBag(world_.playerProfile().bagCount);
                    break;
                }
                if (e.flags == 0xEB && a && a->self) {   // a place explored: its bit, SMSG_EXPLORATION_EXPERIENCE (u32 area, u32 xp)
                    const auto* discovered = data_ ? data_->areaInfo(e.spell) : nullptr;
                    if (discovered && dialogueLandmark(e.spell, world_.zoneId, discovered->zone, discovered->flags, data_->isInstance(mapId_)))
                        speakParty(CompanionDialogue::WorldLandmark, nowMs);
                    const auto& ex = world_.playerProfile().explored;
                    FieldSet f;
                    for (int k = 0; k < 64; ++k) f.set((uint16_t)(kExploredZones1 + k), ex[(size_t)k]);
                    UpdateBuilder u;
                    addValues(u, a->guid, f);
                    sendUpdateObject(u.finish());
                    Writer w; w.u32(e.spell); w.u32((uint32_t)std::max<int32_t>(0, e.value));
                    send(0x1F8, w.b);
                    saveSoon_ = true;
                    break;
                }
                if (e.flags == 0xEC && a && a->self) {   // SMSG_ENVIRONMENTALDAMAGELOG: u64, u8 type, u32 damage, u32 absorb, u32 resist
                    Writer w; w.u64(a->guid); w.u8((uint8_t)e.spell); w.u32((uint32_t)std::max<int32_t>(0, e.value)); w.u32((uint32_t)(e.b & 0xFFFFFFFFu)); w.u32((uint32_t)(e.b >> 32));   // T3: absorb, resist
                    send(0x1FC, w.b);
                    sendSelfFields();
                    break;
                }
                if (e.flags == 0xEE && a) {   // a pet couldn't be called / tamed: SMSG_PET_TAME_FAILURE (u8 reason), the player's
                    if (a->self) { Writer w; w.u8((uint8_t)e.value); send(0x173, w.b); }
                    break;
                }
                if (e.flags == 0xF4 && a) {   // parity pass: pushback: SMSG_SPELL_DELAYED (to see the bar grow back, theirs too)
                    Writer w; w.packedGuid(a->guid); w.u32((uint32_t)std::max<int32_t>(0, e.value));
                    send(0x1E2, w.b);
                    break;
                }
                if (e.flags == 0xED && a) {   // a channel lost time: MSG_CHANNEL_UPDATE (the caster's own)
                    if (a->self) { Writer w; w.u32((uint32_t)std::max<int32_t>(0, e.value)); send(0x13A, w.b); }
                    break;
                }
                if (e.flags == 0xF9) {   // the fish bites
                    Writer w;
                    w.u64(e.b);
                    w.u32(0);
                    send(0x0B3, w.b);   // SMSG_GAMEOBJECT_CUSTOM_ANIM
                    break;
                }
                if (e.flags == 0xE3) {   // parity audit F7: an "on event" cooldown starts now (SMSG_COOLDOWN_EVENT: u32 spell, u64 caster)
                    Writer w;
                    w.u32(e.spell);
                    w.u64(e.a);
                    send(0x135, w.b);
                    break;
                }
                if (e.flags == 0xF6 || e.flags == 0xF7) {   // skinnable on (0xF6) / off after skinning (0xF7, parity audit N11)
                    FieldSet f;
                    const uint32_t base = a ? a->unitFlags : 0;
                    f.set(UF::UNIT_FLAGS, e.flags == 0xF6 ? base | 0x04000000u : base);
                    bool any = false;
                    if (a) { any = a->lootMoney != 0; for (int i = 0; i < a->lootCount; ++i) any = any || !a->loot[(size_t)i].taken; }
                    f.set(UF::UNIT_DYNAMIC_FLAGS, e.flags == 0xF6 ? 0u : (any ? 1u : 0u));
                    UpdateBuilder u;
                    addValues(u, e.b, f);
                    sendUpdateObject(u.finish());
                    break;
                }
                if ((e.flags == 0xFB || e.flags == 0xFC) && e.spell) {   // WoWVita step 3: a spell left the book (a talent's old rank, a reset)
                    Writer w;
                    w.u16((uint16_t)e.spell);
                    send(0x203, w.b);   // SMSG_REMOVED_SPELL
                    if (e.flags == 0xFB && actionBar_.size() == 120) {   // (gone for good, not superseded: its buttons go too)
                        bool cleared = false;
                        for (uint32_t& b : actionBar_) if (b == e.spell) { b = 0; cleared = true; }   // (type 0: a spell)
                        if (cleared) sendActionBar();
                    }
                    saveSoon_ = true;
                    break;
                }
                if (e.flags == 0xF8) {   // a spell/script flight's answer (ActivateTaxiPathTo's reply: ok, busy, too far, no money)
                    Writer w;
                    w.u32((uint32_t)e.value);
                    send(SMSG_ACTIVATETAXIREPLY, w.b);
                    if (e.value == 0) sendSelfFields();   // the fare left the purse
                    break;
                }
                if (e.flags == 0xF3) { travelTick(nowMs); sendFlightSpline(nowMs); break; }   // WoWVita step 5: a flight began
                if (e.flags == 0xF2) { travelTick(nowMs); sendSelfFields(); saveSoon_ = true; break; }   // landed
                if (e.flags == 0xF1) { sendSelfFields(); break; }   // a flight leg paid
                if (e.flags == 0xF0) { sendReputationChanges(); break; }   // WoWVita step 7
                if (e.flags == 0xEF) { sendForcedReactions(); break; }   // forced reactions on/off
                if (e.flags == 0xFE && a && a->self) {   // a Charge: the client runs there (SMSG_MONSTER_MOVE, running, facing the target)
                    const float* f = world_.chargeFrom();
                    Writer w;
                    w.packedGuid(a->guid);
                    w.f32(f[0]); w.f32(f[1]); w.f32(f[2]);
                    w.u32(moveCounter_++);
                    w.u8(3);                 // facing a unit
                    w.u64(e.b);
                    w.u32(0x00000100u);      // SPLINE_RUNMODE
                    w.u32((uint32_t)std::max(1, e.value));
                    w.u32(1);
                    w.f32(a->x); w.f32(a->y); w.f32(a->z);
                    send(SMSG_MONSTER_MOVE, w.b);
                    break;
                }
                if ((e.flags == 0xFD || e.flags == 0xFE) && a) {   // WoWVita step 2: moved by a spell (Charge): the client is put there
                    Writer w;
                    w.packedGuid(a->guid);
                    w.u32(moveCounter_++);
                    w.u32(0);              // movement flags
                    w.u32(nowMs);
                    w.f32(a->x); w.f32(a->y); w.f32(a->z); w.f32(a->o);
                    w.u32(0);              // fall time
                    if (a->self) send(MSG_MOVE_TELEPORT_ACK, w.b);
                    break;
                }
                if (e.text[0]) sendChat(0x0A, 0, std::string((const char*)e.text));
                break;
            default:
                break;
        }
    }
    if (world_.eventsDropped && trace) { trace("events: " + std::to_string(world_.eventsDropped) + " dropped (buffer full)"); world_.eventsDropped = 0; }
    world_.clearEvents();
    if (consumedRanged && !world_.playerProfile().equipment[17]) {
        Writer w; w.u64(itemGuidFor(true, 17)); send(0x0AA, w.b);
    }
    const auto& pr = world_.playerProfile();
    if (consumedBagBefore && (structuralConsumption || otherInventory || consumedBagBefore != pr.bagCount))
        resendBag((uint8_t)std::max(consumedBagBefore, (unsigned)pr.bagCount));
    else if (otherInventory || (consumedRanged && !pr.equipment[17])) {
        sendInventory();
        if (consumedRanged) sendSelfFields();
    } else if (inventoryDirty) {
        UpdateBuilder u;
        for (int i = 0; i < pr.bagCount; ++i) {
            if (std::find(consumedEntries.begin(), consumedEntries.end(), pr.bag[i].entry) == consumedEntries.end()) continue;
            FieldSet f;
            f.set(UF::ITEM_FIELD_STACK_COUNT, pr.bag[i].count);
            addValues(u, itemGuidFor(false, i), f);
        }
        if (consumedRanged) {
            FieldSet f;
            f.set(UF::ITEM_FIELD_STACK_COUNT, pr.equipCount[17]);
            if (world_.maxDurability(pr.equipment[17]))
                f.set(UF::ITEM_FIELD_DURABILITY, world_.slotDurability(17));
            addValues(u, itemGuidFor(true, 17), f);
        }
        sendUpdateObject(u.finish());
        if (consumedRanged) sendSelfFields();
    }
    if (questLogDirty) {
        sendQuestLog();
        refreshObjectFlags();   // WoWVita: quest objects light up / go dark
    }
    (void)nowMs;
}

void OfflineSession::sendMovementToClient(uint32_t nowMs) {
    if (nowMs - lastMoveSend_ < 400) return;
    lastMoveSend_ = nowMs;
    for (int i = 0; i < kMaxEntities; ++i) {
        Entity* e = world_.byIndex(i);
        if (!e || !e->used || e->self || e->hidden || e->guid == controlSent_) continue;
        if (!e->dead && e->moving) {
            // Companions and creatures use the same server spline: the client interpolates it and blends
            // from where the model was drawn. Player dead-reckoning from a 500 ms heartbeat made the
            // companions snap around corners, so it is not used any more.
            // A spline every 400 ms starting at the server's position made the unit jump back to it whenever the server ran a
            // little behind (stutter): the next spline now starts where the client has drawn the last one got to, and ends where
            // the unit will be, so a unit that keeps going is never pulled back (it only speeds up a hair to catch up).
            float durationMs = 450.0f;
            // AI may temporarily override Entity::speed for a walk waypoint and restore it after
            // moveToward. Use the speed that actually advanced the authoritative position, or
            // the client gets a longer run spline and is corrected back on the next packet.
            const float moveSpeed = e->netMoveSpeed > 0.1f ? e->netMoveSpeed : e->speed;
            const bool moveRun = e->netMoveSpeed > 0.1f ? e->netMoveRun : true;
            const float ahead = std::max(0.5f, moveSpeed * durationMs / 1000.0f);
            float sx = e->x, sy = e->y, sz = e->z;
            if (e->netMoveState == 1 && e->netSplDur && nowMs - e->netSplMs < e->netSplDur + 250) {
                const float t = std::min(1.0f, (float)(nowMs - e->netSplMs) / (float)e->netSplDur);
                const float px = e->netSpl[0] + (e->netSpl[3] - e->netSpl[0]) * t, py = e->netSpl[1] + (e->netSpl[4] - e->netSpl[1]) * t,
                            pz = e->netSpl[2] + (e->netSpl[5] - e->netSpl[2]) * t;
                if (std::hypot(px - e->x, py - e->y) < 3.0f && std::fabs(pz - e->z) < 4.0f) { sx = px; sy = py; sz = pz; }
            }
            float ex = e->x + std::cos(e->o) * ahead, ey = e->y + std::sin(e->o) * ahead, ez = e->z;
            if (e->vertMove) {   // a straight climb / sink: the spline ends at the height it is going to, taking the time it needs
                ex = e->x; ey = e->y; ez = e->vertDestZ;
                durationMs = std::max(100.0f, std::fabs(ez - sz) / std::max(0.1f, moveSpeed) * 1000.0f);
            }
            Writer w;
            w.packedGuid(e->guid);
            w.f32(sx); w.f32(sy); w.f32(sz);
            w.u32(nowMs);
            w.u8(0);                 // normal move
            w.u32((moveRun ? 0x100u : 0u) | (e->scriptFly ? 0x200u : 0u));   // SPLINE_RUNMODE | SPLINE_FLYING (SET_FLY)
            w.u32((uint32_t)durationMs);
            w.u32(1);
            w.f32(ex);
            w.f32(ey);
            w.f32(ez);
            e->netSpl[0] = sx; e->netSpl[1] = sy; e->netSpl[2] = sz; e->netSpl[3] = ex; e->netSpl[4] = ey; e->netSpl[5] = ez;
            e->netSplMs = nowMs; e->netSplDur = (uint32_t)durationMs;
            send(0x0DD, w.b);
            e->netMoveState = 1;
            e->netO = e->o;
        } else {
            if (e->netMoveState == 1) {
                // One packet when it stops: no more spline resets while a unit stands still. The client keeps
                // the spline's last facing (netO, from the last spline sent), so the standing check below
                // still sees a turn made since.
                Writer w;
                w.packedGuid(e->guid);
                w.f32(e->x); w.f32(e->y); w.f32(e->z);
                w.u32(nowMs);
                w.u8(1);                 // stop: the client's parser stops here
                send(0x0DD, w.b);
                e->netMoveState = 2;
            }
            // #204: a standing unit that turns where it stands - a creature facing its target, a caster
            // tracking the fight, a companion - is told to the client, for every unit type. Only companions
            // got this before, and only past 0.40 rad, so creatures fought facing wherever they had stopped.
            // Creatures far from the player were never created on the client; their turn is not sent (it
            // would be a burst for every idle spawn at login, and the client would drop it anyway).
            const Entity* pl = world_.player();
            const bool known = e->bot || e->petOwner || (pl && std::hypot(e->x - pl->x, e->y - pl->y) <= 160.0f);
            if ((e->objType == 3 || e->objType == 4) && known) {
                float diff = e->o - e->netO;
                while (diff > 3.14159265f) diff -= 6.2831853f;
                while (diff < -3.14159265f) diff += 6.2831853f;
                // (a SET_FLY toggle while standing rides the same packet: its movement flags are the news)
                if (std::fabs(diff) > 0.08f || e->scriptFly != e->netFlySent) {
                    Writer w;
                    w.packedGuid(e->guid);
                    w.u32(e->scriptFly ? (uint32_t)MoveFlag::Flying : 0u);   // movement flags: standing (+ flying)
                    w.u32(nowMs);
                    w.f32(e->x); w.f32(e->y); w.f32(e->z); w.f32(e->o);
                    w.u32(0);
                    send(MoveOp::SetFacing, w.b);
                    e->netO = e->o;
                    e->netFlySent = e->scriptFly;
                }
            }
        }
    }
}

// ---------------------------------------------------------------- update
void OfflineSession::update(uint32_t nowMs) {
    if (!inWorld_) return;
    ++stats.updates;
    if (!companionMenuOpen_ && companionResumeAt_ && (int32_t)(nowMs - companionResumeAt_) >= 0) {
        companionResumeAt_ = 0;
        for (int slot = 0; slot < kMaxGroup; ++slot) {
            const uint32_t mask = world_.companionTempLocks[(size_t)slot];
            world_.companionTempLocks[(size_t)slot] = 0;
            Entity* bot = world_.bot(slot);
            if (!mask || !bot) continue;
            CharacterProfile& pr = world_.botProfile(slot);
            if (!pr.autoGear) continue;
            for (int i = 0; i < pr.bagCount; ++i) {
                const BagItem item = pr.bag[i];
                const ItemTemplate* t = data_->item(item.entry);
                if (!t || !t->inventoryType || item.count != 1) continue;
                bool equipped = false;
                for (int target = 0; target < 19; ++target) {
                    if (!(mask & (1u << target)) || pr.equipment[target]) continue;
                    BagItem returned;
                    if (world_.companionGive(slot, item, &returned, false, target) == 0) { equipped = true; break; }
                }
                if (!equipped) continue;
                for (int k = i; k + 1 < pr.bagCount; ++k) { pr.bag[k] = pr.bag[k+1]; pr.bag[k].slot = (uint8_t)k; }
                --pr.bagCount; --i; saveSoon_ = true;
            }
            for (size_t i = 0; i < pr.heirloomReserve.size();) {
                BagItem item = i < pr.heirloomReserveDetails.size() ? pr.heirloomReserveDetails[i] : BagItem();
                item.entry = pr.heirloomReserve[i]; item.count = 1;
                bool equipped = false;
                for (int target = 0; target < 19; ++target) {
                    const uint32_t bit = 1u << target;
                    if (!(mask & bit) || pr.equipment[target]) continue;
                    BagItem returned;
                    if (world_.companionGive(slot, item, &returned, false, target) != 0) continue;
                    pr.heirloomEquipMask |= bit;
                    world_.setCompanionGivenMask(slot, world_.companionGivenMask(slot) & ~bit);
                    equipped = true; break;
                }
                if (equipped) { pr.heirloomReserve.erase(pr.heirloomReserve.begin() + i); if (i < pr.heirloomReserveDetails.size()) pr.heirloomReserveDetails.erase(pr.heirloomReserveDetails.begin() + i); saveSoon_ = true; }
                else ++i;
            }
        }
    }
    if (g_realm.dayLength != clockDayLength_) sendClock(SMSG_GAMESPEED_SET);   // (the Realm page changed the day length)
    weatherUpdate(nowMs);
    if ((int32_t)(nowMs - gameEventsNextMs_) >= 0) {   // WoWVita: a holiday begins or ends (the console's clock, every 30 s)
        gameEventsNextMs_ = nowMs + 30000;
        const std::vector<uint16_t> before = world_.activeGameEventIds();
        world_.setActiveGameEvents(currentGameEvents(), nowMs);
        if (trace && before != world_.activeGameEventIds()) {
            std::string m = "game events now:";
            for (uint16_t id : world_.activeGameEventIds()) m += " " + std::to_string(id);
            trace(m);
        }
    }
    if (!pendingFlight_.empty() && !pendingFlightAt_) pendingFlightAt_ = nowMs + 1500;
    if (!pendingFlight_.empty() && (int32_t)(nowMs - pendingFlightAt_) >= 0) {   // batch K: logged out in the air
        std::vector<uint32_t> route;
        route.swap(pendingFlight_);
        const bool resumed = world_.resumeFlight(route, nowMs);
        if (trace) {
            char b[200]; const Entity* fp = world_.player();
            snprintf(b, sizeof b, "flight resume: route %u/%u (%zu entries) -> %s, inFlight %d, mount %u, at %.1f %.1f %.1f", route.empty() ? 0u : route[0], route.size() > 1 ? route[1] : 0u,
                     route.size(), resumed ? "taken up" : "FAILED", world_.inFlight() ? 1 : 0, world_.mountDisplay(), fp ? fp->x : 0.f, fp ? fp->y : 0.f, fp ? fp->z : 0.f);
            trace(b);
        }
        if (!resumed) { sendSelfFields(); saveSoon_ = true; }
    }
    for (uint32_t b : world_.scriptedBossDied_)   // batch H: scripted bosses beaten - their lockout
        raidBossDied(mapId_, 0x80000000u | b);
    world_.scriptedBossDied_.clear();
    std::vector<std::pair<uint16_t, Bytes>> in;
    in.swap(incoming_);
    for (auto& p : in) {
        const uint16_t op = p.first;
        switch (op) {
            case MoveOp::StartForward: case MoveOp::StartBackward: case MoveOp::Stop:
            case MoveOp::StartStrafeLeft: case MoveOp::StartStrafeRight: case MoveOp::StopStrafe:
            case MoveOp::Jump: case MoveOp::FallLand: case MoveOp::SetFacing:
            case MoveOp::Heartbeat: case MoveOp::SetRunMode: case MoveOp::SetWalkMode:
            case MoveOp::StartSwim: case MoveOp::StopSwim: case MoveOp::SetPitch:
                handleMovement(p.second, nowMs, op);
                break;
            case CMSG_SET_ACTIVE_MOVER: break;
            case CMSG_ATTACKSWING:
                if (Entity* pl = world_.player()) world_.stopAutoRepeat(*pl);   // (melee ends the shooting)
                handleAttack(p.second, nowMs);
                break;
            case 0x175: case 0x176: case 0x177: case 0x052: case 0x2EA: case 0x2F3: case 0x2F0:   // the pet (parity pass; 0x2F0 pet unlearn P1)
                handlePet(op, p.second, nowMs);
                break;
            case 0x075: {   // CMSG_GROUP_UNINVITE name: kicks a companion (the party list's "Kick", /uninvite Name)
                Reader gr(p.second);
                std::string nm = gr.cstr();
                std::string ln = nm;
                for (char& c : ln) c = (char)std::tolower((unsigned char)c);
                for (int i = 0; i < kMaxGroup; ++i) {
                    if (!world_.bot(i)) continue;
                    std::string bn = world_.botProfile(i).name;
                    for (char& c : bn) c = (char)std::tolower((unsigned char)c);
                    if (bn == ln) { dismissCompanion(i, nowMs); break; }
                }
                break;
            }
            case 0x07B:   // CMSG_GROUP_DISBAND ("Leave party"): the companions all go
                for (int i = 0; i < kMaxGroup; ++i) if (world_.bot(i)) dismissCompanion(i, nowMs);
                break;
            case 0x26D:   // CMSG_CANCEL_AUTO_REPEAT_SPELL (parity pass)
                if (Entity* pl = world_.player()) world_.stopAutoRepeat(*pl);
                break;
            case CMSG_ATTACKSTOP:
                if (Entity* pl = world_.player()) world_.stopAttack(*pl, nowMs);
                break;
            case CMSG_CAST_SPELL: handleCast(p.second, nowMs); break;
            case CMSG_CANCEL_CAST:
                if (Entity* pl = world_.player()) {
                    world_.stopCast(*pl, 35, nowMs);
                    if (world_.useSpellEngine()) world_.cancelSpellCast(*pl, 35, nowMs);
                }
                break;
            case CMSG_CANCEL_AURA: {   // WoWVita step 2: right-click a buff off
                Reader r(p.second);
                const uint32_t sid = r.u32();
                Entity* pl = world_.player();
                const SpellInfo* si = data_ ? data_->spellInfo(sid) : nullptr;
                if (!r.bad && pl && world_.useSpellEngine() && si && !(si->attributes & 0x80000000u)) {
                    // HandleCancelAura: cancelling a channeled spell's buff interrupts the
                    // channel (Eyes of the Beast / Mind Control end this way, aura and all)
                    if (const UnitSpellState* st = world_.spellStateIf(*pl); st && st->channelSpell == sid)
                        world_.cancelSpellCast(*pl, 35, nowMs);
                    else
                        world_.removeSpellAura(*pl, sid, 0);
                }
                break;
            }
            case 0x202: {   // CMSG_UNLEARN_SKILL: u32 skill (the profession's unlearn button)
                Reader r(p.second);
                const uint32_t skill = r.u32();
                if (!r.bad && world_.unlearnSkill((uint16_t)skill)) {
                    sendSelfFields();
                    saveSoon_ = true;
                }
                break;
            }
            case CMSG_SET_ACTION_BUTTON: {   // u8 button, u32 action | type << 24 (0 clears)
                Reader r(p.second);
                const uint8_t b = r.u8();
                const uint32_t act = r.u32();
                if (!r.bad && b < 120) {
                    if (actionBar_.size() != 120) actionBar_.assign(120, 0);
                    actionBar_[b] = act;
                    saveSoon_ = true;
                }
                break;
            }
            case CMSG_TRAINER_LIST: {
                Reader r(p.second);
                const uint64_t npc = r.u64();
                const Entity* v = world_.entity(npc);
                Entity* pl = world_.player();
                if (!r.bad && v && pl && v->alive() && std::hypot(v->x - pl->x, v->y - pl->y) < 15.0f) sendTrainerList(npc, *v);
                break;
            }
            case 0x05A: {   // CMSG_PAGE_TEXT_QUERY: u32 page -> SMSG_PAGE_TEXT_QUERY_RESPONSE: u32 page, text, u32 next page (books, signs)
                Reader r(p.second);
                const uint32_t page = r.u32();
                if (r.bad) break;
                Writer w;
                w.u32(page);
                auto it = data_ ? data_->pageTexts.find(page) : decltype(data_->pageTexts.end())();
                if (data_ && it != data_->pageTexts.end()) {
                    w.cstr(loc(LocSurface::PageText, page, LocField::Text, it->second.first));
                    w.u32(it->second.second);
                }
                else { w.cstr("Missing Text"); w.u32(0); }
                send(0x05B, w.b);
                break;
            }
            case 0x0AD: {   // CMSG_READ_ITEM: u8 bag, u8 slot -> SMSG_READ_ITEM_OK (u64 item; the client knows the entry it asked for)
                Reader r(p.second);
                const uint8_t bag = r.u8(), slot = r.u8();
                const bool worn = bag == 255 && slot <= 18;
                const int ix = r.bad ? -1 : (worn ? 0 : storedIndex(bag, slot));
                if (r.bad || ix < 0) break;
                const uint32_t entry = worn ? world_.playerProfile().equipment[slot] : world_.playerProfile().bag[ix].entry;
                const ItemStats* it = data_ ? data_->itemStat(entry) : nullptr;
                Writer w;
                if (it && it->pageText) { w.u64(0); send(0x0AE, w.b); }
                else send(0x0AF, w.b);   // SMSG_READ_ITEM_FAILED
                break;
            }
            case 0x0AB: {   // CMSG_USE_ITEM: u8 bag, u8 slot, u8 spell index, SpellCastTargets (WoWVita step 4)
                Reader r(p.second);
                const uint8_t bag = r.u8(), slot = r.u8();
                r.u8();
                const uint16_t mask = r.u16();
                // SpellCastTargets (vMaNGOS SpellCastTargets::read): unit, object, item, source, destination, string, corpse
                uint64_t tg = 0;
                if (mask & 0x0002) tg = r.packedGuid();
                if (mask & 0x0800) { const uint64_t og = r.packedGuid(); if (!tg) tg = og; }
                uint64_t itemGuid = 0;
                if (mask & 0x0010) itemGuid = r.packedGuid();   // (the weapon a poison/stone/oil is put on)
                float usrc[3] = {}, udst[3] = {};
                if (mask & 0x0020) { usrc[0] = r.f32(); usrc[1] = r.f32(); usrc[2] = r.f32(); }
                if (mask & 0x0040) { udst[0] = r.f32(); udst[1] = r.f32(); udst[2] = r.f32(); }
                if (mask & 0x8200) { const uint64_t cg = r.packedGuid(); if (!tg) tg = cg; }
                const bool worn = bag == 255 && slot <= 18;
                const int uix = r.bad ? -1 : (worn ? 0 : storedIndex(bag, slot));
                if (r.bad || uix < 0 || !world_.useSpellEngine()) break;
                if ((mask & 0x0010) && itemGuid) {   // on a bag/worn item, as handleCast decodes it
                    const uint32_t low = (uint32_t)itemGuid;
                    const int index = (low & 0xFFFFF000u) == (0x40000000u | 0x2000u) ? (int)(low & 0xFFFu)
                                    : (low & 0xFFFFF000u) == (0x40000000u | 0x1000u) ? 100 + (int)(low & 0xFFFu) : -1;
                    if (index >= 0) world_.setSpellItemTarget(index, itemGuid);
                }
                const uint8_t before = world_.playerProfile().bagCount;
                const uint32_t entry = worn ? world_.playerProfile().equipment[slot] : world_.playerProfile().bag[uix].entry;
                const std::string requirement = world_.itemUseRequirement(entry);
                if (!requirement.empty()) { errorLine(requirement, nowMs); break; }
                const uint8_t why = world_.useItem(worn ? -1 : uix, tg, nowMs, (mask & 0x0040) ? udst : nullptr, worn ? (int)slot : -1);
                if (why) {
                    uint32_t sp = 0;
                    if (const ItemStats* is = data_->itemStat(entry))
                        for (const ItemSpell& x : is->spells) if (x.spell && !sp) sp = x.spell;
                    sendEngineCastResult(sp, why);
                } else {
                    resendBag(before);
                    saveSoon_ = true;
                }
                if (trace) trace("use item " + std::to_string(entry) + " -> " + std::to_string(why));
                break;
            }
            case 0x1B7: case 0x1B9: case 0x282: case 0x283: case 0x10C: case 0x10D:   // batch F: the bank, item moves
                handleBank(op, p.second, nowMs);
                break;
            case 0x255: case 0x256: case 0x257: case 0x258: case 0x259: case 0x25A: case 0x264:   // batch F: the auction house
                handleAuction(op, p.second, nowMs);
                break;
            case 0x26F: case 0x270: case 0x271: case 0x272: case 0x275: {   // batch E: the stable
                Reader r(p.second);
                const uint64_t npc = r.u64();
                if (r.bad) break;
                const Entity* sm = world_.entity(npc);
                const Entity* me = world_.player();
                if (!sm || !me || !(sm->npcFlags & 0x2000u) || std::hypot(sm->x - me->x, sm->y - me->y) > 15.0f) { Writer w; w.u8(6); send(0x273, w.b); break; }
                uint8_t why = 0, ok = 0;
                if (op == 0x26F) { sendStableList(npc); break; }
                if (op == 0x270) { why = world_.stablePet(nowMs); ok = 0x08; }
                else if (op == 0x271) { const uint32_t num = r.u32(); why = r.bad ? 6 : world_.unstablePet(num, nowMs); ok = 0x09; }
                else if (op == 0x272) { why = world_.buyStableSlot(); ok = 0x0A; if (!why) sendSelfFields(); }
                else { const uint32_t num = r.u32(); why = r.bad ? 6 : world_.unstablePet(num, nowMs, true); ok = 0x09; }   // CMSG_STABLE_SWAP_PET
                Writer w;
                w.u8(why ? why : ok);
                send(0x273, w.b);   // SMSG_STABLE_RESULT
                if (!why) { saveSoon_ = true; sendStableList(npc); }
                break;
            }
            case 0x16D: {   // CMSG_DUEL_CANCELLED: the player yields (or calls it off before it began)
                if (world_.duelOpponent()) world_.endDuel(world_.entity(world_.duelOpponent()), world_.player(), 1, nowMs);
                break;
            }
            case 0x0AC: {   // CMSG_OPEN_ITEM: u8 bag, u8 slot (batch C: clams, sacks, opened lockboxes)
                Reader r(p.second);
                const uint8_t bag = r.u8(), slot = r.u8();
                const int oix = r.bad ? -1 : storedIndex(bag, slot);
                if (oix < 0) break;
                std::string why;
                const uint64_t g = (uint64_t)itemGuidFor(false, oix);
                if (world_.openItem(oix, g, &why) == 0) {
                    if (Entity* h = world_.itemLootHolder(g)) sendLootWindow(*h);
                } else if (!why.empty()) errorLine(why, nowMs);
                break;
            }
            case 0x1F4: {   // CMSG_ZONEUPDATE: u32 zone
                Reader r(p.second);
                const uint32_t z = r.u32();
                if (!r.bad) {
                    const uint32_t previous = world_.zoneId;
                    world_.zoneId = z;
                    if (previous && z && previous != z) {
                        CompanionDialogue line = CompanionDialogue::WorldNewZone;
                        switch (z) {
                            case 1: line = CompanionDialogue::RegionDunMorogh; break;
                            case 14: line = CompanionDialogue::RegionDurotar; break;
                            case 85: line = CompanionDialogue::RegionTirisfal; break;
                            case 331: line = CompanionDialogue::RegionAshenvale; break;
                            case 12: line = CompanionDialogue::RegionElwynn; break;
                            case 40: line = CompanionDialogue::RegionWestfall; break;
                            case 10: line = CompanionDialogue::RegionDuskwood; break;
                            case 38: line = CompanionDialogue::RegionLochModan; break;
                            case 17: line = CompanionDialogue::RegionBarrens; break;
                            case 215: line = CompanionDialogue::RegionMulgore; break;
                            case 130: line = CompanionDialogue::RegionSilverpine; break;
                            case 33: line = CompanionDialogue::RegionStranglethorn; break;
                            case 1537: case 1519: case 1657: case 1637: case 1638: case 1497:
                                line = CompanionDialogue::WorldMajorCity; break;
                            default: break;
                        }
                        int capitalSpeaker = -1;
                        if (line == CompanionDialogue::WorldMajorCity) {
                            for (int i = 0; i < kMaxGroup; ++i) {
                                const Entity* member = world_.bot(i);
                                if (member && member->alive() && world_.botProfile(i).skinLook[0] == 1 &&
                                    dialogueRacialCapital(z, world_.botProfile(i).race)) { capitalSpeaker = i; break; }
                            }
                        }
                        if (capitalSpeaker >= 0) speakCompanion(capitalSpeaker, CompanionDialogue::WorldRacialCapital, nowMs);
                        else speakParty(line, nowMs);
                    }
                }
                break;
            }
            case 0x1E0: {   // CMSG_SETSHEATHED: u32 state (vMaNGOS HandleSetSheathedOpcode: SHEATHING_CANCELS)
                Reader r(p.second);
                r.u32();
                if (!r.bad && world_.useSpellEngine()) if (Entity* pl = world_.player()) world_.removeAurasByInterrupt(*pl, 0x200u);
                break;
            }
            case 0x104: {   // batch L: CMSG_TEXT_EMOTE - SMSG_TEXT_EMOTE back, the target creature's AI hears it (ReceiveEmote)
                Reader r(p.second);
                const uint32_t te = r.u32(), num = r.u32();
                const uint64_t tg = r.u64();
                Entity* pl = world_.player();
                if (r.bad || !pl) break;
                const Entity* t = tg ? world_.entity(tg) : nullptr;
                const std::string nm = t ? (t->self ? playerName_ : t->objType == 3 ? creatureName(*t) : std::string()) : std::string();
                Writer w;
                w.u64(pl->guid); w.u32(te); w.u32(num);
                w.u32((uint32_t)nm.size() + 1);
                w.raw(Bytes(nm.begin(), nm.end())); w.u8(0);
                send(0x105, w.b);
                world_.removeAurasByInterrupt(*pl, 0x20u);   // ANIM_CANCELS (HandleTextEmoteOpcode)
                world_.receiveEmote(*pl, te, tg, nowMs);
                world_.companionPlayerTextEmote(te, nowMs);   // companions mirror wave/bow/salute/kneel/dance
                break;
            }
            case 0x101: {   // CMSG_STANDSTATECHANGE: standing up ends what needs sitting (food, drink)
                Reader r(p.second);
                const uint32_t st = r.u32();
                if (r.bad) break;
                if (Entity* pl = world_.player()) {   // (parity pass: the server keeps the stand state: /sit, /sleep, /kneel)
                    world_.removeAurasByInterrupt(*pl, 0x20u);   // ANIM_CANCELS (Feign Death ends when you change the stand state)
                    if (st == 0) world_.removeAurasByInterrupt(*pl, 0x40000u);
                    if (st <= 8 && pl->alive()) world_.setStandState(*pl, (uint8_t)st);
                    if (st <= 8 && pl->alive()) world_.companionPlayerStandState((uint8_t)st, nowMs);   // companions sit/sleep/stand with you
                }
                break;
            }
            case 0x251: {   // CMSG_LEARN_TALENT: u32 talent, u32 rank (0-based)
                Reader r(p.second);
                const uint32_t tid = r.u32(), rank = r.u32();
                if (r.bad || !world_.useSpellEngine()) break;
                const uint8_t why = world_.learnTalent(tid, rank);
                static const char* kWhy[] = {"", "Unknown talent.", "You have no talent points.",
                                             "You must spend more points in this tree first.",
                                             "You need the talent it builds on first.", "You already have that rank.",
                                             "That is not one of your talents."};
                if (why) errorLine(kWhy[std::min<uint8_t>(why, 6)], nowMs);
                else saveSoon_ = true;
                if (trace) trace("talent " + std::to_string(tid) + " rank " + std::to_string(rank) + (why ? " refused " + std::to_string(why) : " learned"));
                break;
            }
            case CMSG_TRAINER_BUY_SPELL: {
                Reader r(p.second);
                const uint64_t npc = r.u64();
                const uint32_t sid = r.u32();
                if (!r.bad) trainerBuy(npc, sid, nowMs);
                break;
            }
            case CMSG_LOOT: case CMSG_LOOT_MONEY: case CMSG_AUTOSTORE_LOOT_ITEM: case CMSG_LOOT_RELEASE: case CMSG_GAMEOBJ_USE:
                handleLoot(op, p.second, nowMs);
                break;
            case CMSG_MESSAGECHAT: handleChat(p.second, nowMs); break;
            case CMSG_GOSSIP_HELLO: case CMSG_LIST_INVENTORY: case CMSG_BUY_ITEM: case CMSG_SELL_ITEM: case CMSG_BUYBACK_ITEM:
            case CMSG_QUESTGIVER_HELLO:   // (a vendor that also gives quests is opened with this one)
            case CMSG_GOSSIP_SELECT_OPTION: case CMSG_NPC_TEXT_QUERY:
                handleVendor(op, p.second, nowMs);
                break;
            case 0x238: case 0x23A: case 0x243: case 0x245: case 0x246: case 0x247: case 0x249: case 0x284:   // WoWVita step 7: mail
                handleMail(op, p.second, nowMs);
                break;
            case CMSG_TAXINODE_STATUS_QUERY: case CMSG_TAXIQUERYAVAILABLENODES: case CMSG_ACTIVATETAXI:
            case CMSG_ACTIVATETAXIEXPRESS: case CMSG_BINDER_ACTIVATE:
                handleTravel(op, p.second, nowMs);
                break;
            case MSG_MOVE_WORLDPORT_ACK: case MoveOp::TeleportAck: break;   // (the world was sent with SMSG_NEW_WORLD)
            case CMSG_QUEST_QUERY: case CMSG_QUESTGIVER_STATUS_QUERY: case CMSG_QUESTGIVER_QUERY_QUEST:
            case CMSG_QUESTGIVER_ACCEPT_QUEST: case CMSG_QUESTGIVER_COMPLETE_QUEST: case CMSG_QUESTGIVER_REQUEST_REWARD:
            case CMSG_QUESTGIVER_CHOOSE_REWARD: case CMSG_QUESTGIVER_CANCEL: case CMSG_QUESTLOG_REMOVE_QUEST:
                handleQuestGiver(op, p.second, nowMs);
                break;
            case CMSG_SET_AMMO: {   // u32 projectile item entry (zero clears)
                if (p.second.size() != 4) break;
                Reader r(p.second);
                const uint32_t entry = r.u32();
                const uint8_t error = world_.selectAmmo(entry);
                if (error) {
                    const ItemTemplate* ammo = data_ ? data_->item(entry) : nullptr;
                    equipError(error, error == 1 && ammo ? ammo->requiredLevel : 0);
                    break;
                }
                sendSelfFields();
                saveSoon_ = true;
                break;
            }
            case CMSG_AUTOEQUIP_ITEM: {   // u8 bag (255 = the character; 19..22 a worn bag), u8 slot
                Reader r(p.second);
                const uint8_t bag = r.u8(), slot = r.u8();
                if (r.bad) break;
                const int index = storedIndex(bag, slot);
                if (index < 0) {   // remainders 23 (I6): auto-equip out of the bank / a bag slot
                    int fk = -1, fn = -1, v = 0;
                    if (bag == 255 && slot >= 19 && slot <= 22) { fk = 1; fn = slot - 19; }
                    else if (bag == 255 && slot >= 63 && slot <= 68) { fk = 4; fn = slot - 63; }
                    else if (world_.bankAddrToV(bag, slot, &v)) { fk = 3; fn = v; }
                    if (fk < 0) break;
                    if (fk >= 3 && !bankUsable()) { equipError(35); break; }
                    const uint8_t before = world_.playerProfile().bagCount, bankBefore = world_.playerProfile().bankCount;
                    const int why = world_.autoEquipPlace(fk, fn);
                    if (why) { if (why != 23) equipError((uint8_t)why); break; }
                    for (int sl = 0; sl < 19; ++sl) { Writer w; w.u64(itemGuidFor(true, sl)); send(0x0AA, w.b); }
                    for (int j = 0; j < 4; ++j) { Writer w; w.u64(bagGuidFor(j)); send(0x0AA, w.b); }
                    for (int j = 0; j < kBankBags; ++j) { Writer w; w.u64(bankBagGuidFor(j)); send(0x0AA, w.b); }
                    sendSelfFields();
                    resendBankAndBag(before, bankBefore);
                    saveSoon_ = true;
                    break;
                }
                const uint8_t before = world_.playerProfile().bagCount;
                auto destroy = [&](uint64_t g) { Writer w; w.u64(g); send(0x0AA, w.b); };
                const ItemTemplate* bt = data_ ? data_->item(world_.playerProfile().bag[index].entry) : nullptr;
                if (bt && bt->inventoryType == 18) {   // a bag: onto the first free bag slot
                    const int why = world_.bagEquip(index, -1);
                    if (why) { equipError(why, 0, itemGuidFor(false, index)); break; }
                    resendBag(before);
                    saveSoon_ = true;
                    break;
                }
                int changed[2];
                const int why = world_.equipFromBag(index, changed);
                if (why) {   // (batch K: vMaNGOS' InventoryResult codes)
                    equipError(why == 2 ? 1 : why == 3 ? 50 : why == 4 ? 10 : why == 5 ? 8 : why == 6 ? 2 : why == 7 ? 37 : why == 8 ? 60 : why == 9 ? 64 : why == 11 ? 63 : 20,
                               bt ? bt->requiredLevel : 0, itemGuidFor(false, index),
                               why >= 2 && why != 3 && (why < 7 || why == 9 || why == 10 || why == 11) && bt ? world_.equipWhy(world_.playerProfile().bag[index].entry) : std::string());
                    break;
                }
                // the objects of the touched slots go and come back with their new contents
                for (int i = index; i < std::max<int>(before, world_.playerProfile().bagCount); ++i) destroy(itemGuidFor(false, i));
                for (int c : changed) if (c >= 0) destroy(itemGuidFor(true, c));
                sendInventory();
                saveSoon_ = true;
                break;
            }
            case 0x10E: {   // CMSG_SPLIT_ITEM: u8 srcbag, u8 srcslot, u8 dstbag, u8 dstslot, u8 count
                Reader r(p.second);
                const uint8_t sb = r.u8(), ss = r.u8(), db = r.u8(), ds = r.u8(), cnt = r.u8();
                if (r.bad || !cnt || (sb == db && ss == ds)) break;
                int sv = 0, dv = 0;
                bool sBank = false, dBank = false;   // (vMaNGOS SplitItem: between any two slots of the bags and the bank)
                if (!world_.addrToVSlot(sb, ss, &sv)) { if (!world_.bankAddrToV(sb, ss, &sv)) { equipError(23); break; } sBank = true; }
                if (!world_.addrToVSlot(db, ds, &dv)) { if (!world_.bankAddrToV(db, ds, &dv)) { equipError(3); break; } dBank = true; }
                if ((sBank || dBank) && !bankUsable()) { equipError(35); break; }   // TOO_FAR_AWAY_FROM_BANK
                const uint8_t before = world_.playerProfile().bagCount, bankBefore = world_.playerProfile().bankCount;
                const int why = world_.splitAny(sBank, sv, dBank, dv, cnt);
                if (why) { equipError((uint8_t)why); break; }
                resendBankAndBag(before, bankBefore);
                saveSoon_ = true;
                break;
            }
            case 0x10B: {   // CMSG_AUTOSTORE_BAG_ITEM: u8 srcbag, u8 srcslot, u8 dstbag (remainders 23, I6:
                            // the destination byte was not read and only worn sources worked; upstream
                            // dstbag 0 = anywhere, 255 = backpack, 19..22 a worn bag, 63..68 a bank bag)
                Reader r(p.second);
                const uint8_t bag = r.u8(), slot = r.u8();
                const uint8_t dstBag = p.second.size() > 2 ? r.u8() : 0;
                if (r.bad) break;
                int fk = -1, fn = -1, v = 0;
                if (bag == 255 && slot <= 18) { fk = 0; fn = slot; }
                else if (bag == 255 && slot >= 19 && slot <= 22) { fk = 1; fn = slot - 19; }
                else if (world_.addrToVSlot(bag, slot, &v)) { fk = 2; fn = v; }
                else if (bag == 255 && slot >= 63 && slot <= 68) { fk = 4; fn = slot - 63; }
                else if (world_.bankAddrToV(bag, slot, &v)) { fk = 3; fn = v; }
                if (fk < 0) break;
                if ((fk >= 3 || (dstBag >= 63 && dstBag <= 68)) && !bankUsable()) { equipError(35); break; }
                const uint8_t before = world_.playerProfile().bagCount, bankBefore = world_.playerProfile().bankCount;
                const int why = world_.autoStoreBagItem(fk, fn, dstBag);
                if (trace) trace("autostore bag " + std::to_string((int)bag) + "/" + std::to_string((int)slot) +
                                 " -> " + std::to_string((int)dstBag) + " = " + std::to_string(why));
                if (why) { if (why != 23) equipError((uint8_t)why); break; }   // no item there: upstream is silent
                for (int sl = 0; sl < 19; ++sl) { Writer w; w.u64(itemGuidFor(true, sl)); send(0x0AA, w.b); }
                for (int j = 0; j < 4; ++j) { Writer w; w.u64(bagGuidFor(j)); send(0x0AA, w.b); }
                for (int j = 0; j < kBankBags; ++j) { Writer w; w.u64(bankBagGuidFor(j)); send(0x0AA, w.b); }
                sendSelfFields();
                resendBankAndBag(before, bankBefore);
                saveSoon_ = true;
                break;
            }
            case 0x111: {   // CMSG_DESTROYITEM: u8 bag, u8 slot, u8 count
                Reader r(p.second);
                const uint8_t bag = r.u8(), slot = r.u8(), count = r.u8();
                if (r.bad) break;
                const uint8_t before = world_.playerProfile().bagCount;
                if (bag == 255 && slot <= 18) {
                    if (!world_.destroyItem(true, slot, count)) break;
                    if (!world_.playerProfile().equipment[slot]) {
                        Writer w; w.u64(itemGuidFor(true, slot)); send(0x0AA, w.b);
                        sendInventory();
                        sendSelfFields();
                    } else {
                        UpdateBuilder u;
                        FieldSet f;
                        f.set(UF::ITEM_FIELD_STACK_COUNT, world_.playerProfile().equipCount[slot]);
                        addValues(u, itemGuidFor(true, slot), f);
                        sendUpdateObject(u.finish());
                    }
                } else if (int bv = 0; storedIndex(bag, slot) < 0 && (world_.bankAddrToV(bag, slot, &bv) || (bag == 255 && slot >= 63 && slot <= 68))) {
                    // the bank: an item in it, or an empty bank bag (vMaNGOS DestroyItem; the bag must be empty)
                    const uint8_t bankBefore = world_.playerProfile().bankCount;
                    if (bag == 255 && slot >= 63) {
                        const int why = world_.destroyBankBag(slot - 63);
                        if (why) { equipError((uint8_t)why); break; }
                        Writer w; w.u64(bankBagGuidFor(slot - 63)); send(0x0AA, w.b);
                    } else if (!world_.destroyBankItem(bv, count)) break;
                    resendBankAndBag(before, bankBefore);
                } else {
                    const int ix = storedIndex(bag, slot);
                    if (ix < 0 || !world_.destroyItem(false, ix, count)) break;
                    resendBag(before);
                }
                saveSoon_ = true;
                break;
            }
            case CMSG_REPOP_REQUEST: case CMSG_RECLAIM_CORPSE: case 0x21C: handleDeath(op, p.second, nowMs); break;
            case 0x15C: {   // CMSG_RESURRECT_RESPONSE: u64 who, u8 accept (WoWVita step 8: a companion's resurrection)
                Reader rr(p.second);
                const uint64_t from = rr.u64();
                const uint8_t yes = rr.u8();
                World::ResOffer o = world_.playerResOffer;
                world_.playerResOffer = World::ResOffer();
                if (rr.bad || !yes || !o.from || o.from != from) break;
                Entity* pl = world_.player();
                if (!pl || pl->alive()) break;
                if (ghost_) ghostTeleport(o.x, o.y, o.z, nowMs);
                resurrect(o.pct, false, nowMs);
                break;
            }
            case 0x7FF0: handleCompanionGear(p.second, nowMs); break;
            case 0x7FF4: {
                const bool wasIndoor = world_.indoorState() == 1;
                if (!p.second.empty()) world_.setIndoorState(p.second[0] != 0);
                if (!p.second.empty() && !p.second[0]) {
                    // T4: back outdoors, the outdoor-only passives stripped indoors return
                    // (CheckAreaExploreAndOutdoor reapplies IsNeedCastSpellAtOutdoor spells);
                    // only on the transition - the client reports this repeatedly
                    if (wasIndoor && world_.useSpellEngine())
                        if (Entity* pl = world_.player()) world_.applyPassives(*pl);
                    break;
                }
                world_.stripOutdoorAuras(nowMs);   // T4: Travel Form/Ghost Wolf/Cheetah end indoors
                if (Entity* pl = world_.player()) {
                    // The client reports indoor geometry. Only notify on an actual
                    // mounted-to-unmounted transition, not repeated queued reports.
                    if (world_.mountDisplay() && !world_.inFlight() && world_.useSpellEngine()) {
                        world_.dismount(*pl, nowMs);
                        if (!world_.mountDisplay())
                            errorLine("You cannot ride a mount indoors.", nowMs);
                    }
                }
                break;
            }
            case 0x7FF2: handleTransmog(p.second, nowMs); break;   // the wardrobe window  // Social > Allies: active companion gear manager
            case 0x116: { // obsolete offline trade request: decline instead of leaving the client waiting
                Writer w; w.u32(6); send(0x120, w.b); break;
            }
            case 0x0B4: handleAreaTrigger(p.second, nowMs); break;   // WoWVita step 7: CMSG_AREATRIGGER
            case 0x31D: {   // CMSG_RESET_INSTANCES: vMaNGOS silently skips the current map and bound raids,
                // SMSG_INSTANCE_RESET (u32 map) per reset map (the client prints the line itself)
                const auto maps = world_.resetInstances(!g_realm.raidLockouts, nowMs);
                for (uint32_t m : maps) {   // T6: a raid reset by hand (lockouts off) clears its recorded lock too
                    locks().erase(std::remove_if(locks().begin(), locks().end(),
                                                 [&](const OfflineSaveData::RaidLock& l) { return l.map == m; }),
                                  locks().end());
                    Writer w; w.u32(m); send(0x31E, w.b);
                }
                if (maps.empty()) sendChat(0x0A, 0, "There are no instances to reset.");
                break;
            }
            case 0x2A8: handleRepair(p.second, nowMs); break;        // WoWVita: CMSG_REPAIR_ITEM
            case CMSG_NAME_QUERY: case CMSG_CREATURE_QUERY: case CMSG_GAMEOBJECT_QUERY:
            case CMSG_ITEM_QUERY_SINGLE: case CMSG_REQUEST_PARTY_MEMBER_STATS: case CMSG_SET_SELECTION:
                handleQuery(op, p.second, nowMs);
                break;
            case MSG_CORPSE_QUERY: {
                Entity* pl = world_.player();
                Writer w;
                if (corpse_.set) {   // WoWVita step 7: in a dungeon the client is shown its entrance
                    uint32_t shownMap = corpse_.map;
                    float sx = corpse_.x, sy = corpse_.y, sz = corpse_.z;
                    if (data_ && data_->isInstance(corpse_.map)) {
                        const MapInfo& mi = data_->mapInfo.at(corpse_.map);
                        if (mi.ghostMap >= 0) { shownMap = (uint32_t)mi.ghostMap; sx = mi.ghostX; sy = mi.ghostY; sz = 0; }
                    }
                    w.u8(1);
                    w.u32(shownMap);
                    w.f32(sx); w.f32(sy); w.f32(sz);
                    w.u32(corpse_.map);
                } else {
                    w.u8(1);
                    w.u32(mapId_);
                    w.f32(pl ? pl->homeX : 0); w.f32(pl ? pl->homeY : 0); w.f32(pl ? pl->homeZ : 0);
                    w.u32(mapId_);
                }
                send(MSG_CORPSE_QUERY, w.b);
                break;
            }
            case CMSG_LOGOUT_REQUEST:
                send(0x04D);   // SMSG_LOGOUT_COMPLETE
                break;
            case CMSG_COMPLETE_CINEMATIC: case CMSG_NEXT_CINEMATIC_CAMERA:
                break;   // vMaNGOS: no server-side effect (the client ends its own camera)
            default:
                if (trace && std::find(unhandledSeen_.begin(), unhandledSeen_.end(), op) == unhandledSeen_.end() &&
                    unhandledSeen_.size() < 64) {
                    unhandledSeen_.push_back(op);
                    char b[64];
                    snprintf(b, sizeof b, "unhandled client opcode 0x%03X (%zu bytes)", (unsigned)op, p.second.size());
                    trace(b);
                }
                break;
        }
    }

    world_.setData(data_);
    // Regen changes the authoritative values without necessarily emitting combat events.
    const Entity* beforeRegen = world_.player();
    const int32_t hpBefore = beforeRegen ? beforeRegen->hp : 0;
    const int32_t powerBefore = beforeRegen ? beforeRegen->power : 0;
    const uint32_t maxHpBefore = beforeRegen ? beforeRegen->maxHp : 0;
    const uint32_t maxPowerBefore = beforeRegen ? beforeRegen->maxPower : 0;
    world_.setPlayerInvulnerable(godMode_ || godHold_);
    { const SimCost::Timer timed(world_.cost, SimCost::Step); world_.step(nowMs); }
    ++stats.steps;
    if (!world_.diag.empty()) { if (trace) for (const std::string& d : world_.diag) trace(d); world_.diag.clear(); }
    if (world_.steered() != controlSent_) {   // SMSG_CLIENT_CONTROL_UPDATE (vMaNGOS Player::SetClientControl): whose movement the client sends
        const uint64_t was = controlSent_, now = world_.steered();
        controlSent_ = now;
        if (Entity* pl = world_.player()) {
            if (was) { Writer w; w.packedGuid(was); w.u8(0); send(0x159, w.b); }
            if (now) { Writer w; w.packedGuid(pl->guid); w.u8(0); send(0x159, w.b); }
            if (now) { Writer w; w.packedGuid(now); w.u8(1); send(0x159, w.b); }
            else { Writer w; w.packedGuid(pl->guid); w.u8(1); send(0x159, w.b); }
        }
    }
    dispatchEvents(nowMs);
    travelTick(nowMs);     // WoWVita step 5: teleports, the mount, ships and zeppelins
    durabilityTick();      // WoWVita: worn-down and repaired items
    if (nowMs - lastWardrobeScan_ >= 2000) { lastWardrobeScan_ = nowMs; unlockAppearances(); }   // transmog: what the character holds is unlocked
    { const SimCost::Timer timed(world_.cost, SimCost::Companions); companionTick(nowMs); }
    // WoWVita step 8: companions' gear, forms, resurrections, returned items
    petTick(nowMs);        // parity pass: the player's pet bar and UNIT_FIELD_SUMMON
    raidResetTick();       // remainders 21: raid reset warnings at 3600/900/300/60 s left
    environmentTick(nowMs);   // parity sweep 4: exploration, rest, breath / fatigue / lava
    engineFields(nowMs);   // WoWVita step 2: auras, stats, roots of what the engine changed
    if (const Entity* p = world_.player(); p &&
        (p->hp != hpBefore || p->power != powerBefore ||
         p->maxHp != maxHpBefore || p->maxPower != maxPowerBefore)) sendSelfFields();
    sendMovementToClient(nowMs);
    if (nowMs - lastPartyStats_ >= 1000) {
        lastPartyStats_ = nowMs;
        uint32_t h = 2166136261u;
        for (int i = 0; i < kMaxGroup; ++i) {
            const Entity* b = world_.bot(i);
            if (!b) continue;
            h = (h ^ (uint32_t)b->hp) * 16777619u;
            h = (h ^ (uint32_t)b->power) * 16777619u;
            h = (h ^ (uint32_t)b->alive()) * 16777619u;
        }
        // Send on any change, and at least every 3 s so the party frame cannot go stale.
        if (h != partyHash_ || nowMs - lastPartyFull_ >= 3000) {
            partyHash_ = h;
            lastPartyFull_ = nowMs;
            sendPartyStats();
        }
    }
    // WoWVita: every 20 s, and 2 s after anything worth keeping (a purchase, loot, a level) - the Vita is often
    // closed with the PS button, which never reaches leaveWorld()
    const bool saveDue = saveRetryAtMs_ ? nowMs >= saveRetryAtMs_
                                        : (nowMs - lastSave_ >= 20000 || (saveSoon_ && nowMs - lastSave_ >= 2000));
    if (saveDue) {
        std::string serr;
        const bool ok = saveAsync(&serr);   // (the SD card's 50-200 ms are a background thread's, not a frame's)
        if (trace && (!ok || !saveTraced_)) {
            saveTraced_ = ok;
            trace(ok ? std::string("save ok: ") + savePath_ : "save FAILED: " + serr);
        }
        if (!ok) {
            // S6-D08: do not reset the cadence and latch silent while progress
            // keeps not landing — retry in 5 s and keep saying so (once a
            // minute at most, so a full card is not a chat flood).
            saveRetryAtMs_ = nowMs + 5000;
            saveSoon_ = true;
            if (!saveFailing_ || nowMs - saveWarnedAtMs_ >= 60000) {
                saveWarnedAtMs_ = nowMs;
                sendChat(0x0A, 0, saveFailing_
                                      ? "Offline save is still failing (" + serr +
                                            "). Progress is not being saved; check the SD card."
                                      : "Offline save failed (" + serr + "). The SD card may be full or removed.");
            }
            saveFailing_ = true;
        } else {
            lastSave_ = nowMs;
            saveSoon_ = false;
            saveRetryAtMs_ = 0;
            if (saveFailing_) sendChat(0x0A, 0, "Offline save is working again.");
            saveFailing_ = false;
        }
    }
    flush();
}

// ================================================================ WoWVita step 5: travel
// vMaNGOS WorldSession::SendLearnNewTaxiNode: talking to a flight master learns its node
bool OfflineSession::learnTaxiAt(const Entity& npc, uint32_t nowMs) {
    (void)nowMs;
    const uint32_t node = world_.nearestTaxiNode(npc);
    if (!node || world_.knowsTaxiNode(node)) return false;
    world_.learnTaxiNode(node);
    {
        Writer w;
        send(SMSG_NEW_TAXI_PATH, w.b);
    }
    Writer w;
    w.u64(npc.guid);
    w.u8(1);
    send(SMSG_TAXINODE_STATUS, w.b);
    saveSoon_ = true;
    if (trace) trace("taxi: learned node " + std::to_string(node));
    return true;
}

// vMaNGOS WorldSession::SendTaxiMenu: u32 1, u64 npc, u32 current node, the taximask
void OfflineSession::sendTaxiMenu(uint64_t npc, const Entity& v, uint32_t nowMs) {
    const uint32_t node = world_.nearestTaxiNode(v);
    if (!node) { errorLine("There is no flight path here.", nowMs); return; }
    Writer w;
    w.u32(1);
    w.u64(npc);
    w.u32(node);
    std::array<uint32_t, 8> mask{};   // T7: only nodes the pack still carries (a stray bit from an old save shows nothing)
    if (data_) for (const auto& [id, n] : data_->taxiNodes)
        if (world_.knowsTaxiNode(id) && id >= 1 && id <= 256) mask[(id - 1) / 32] |= 1u << ((id - 1) % 32);
    for (uint32_t m : mask) w.u32(m);
    send(SMSG_SHOWTAXINODES, w.b);
    if (trace) trace("taxi: menu at node " + std::to_string(node));
}

// SMSG_BINDPOINTUPDATE: f32 x, y, z, u32 map, u32 area (vMaNGOS Player::SendInitialPacketsBeforeAddToMap / EffectBind)
void OfflineSession::sendBindPoint() {
    if (!world_.bind.set) return;
    Writer w;
    w.f32(world_.bind.x); w.f32(world_.bind.y); w.f32(world_.bind.z);
    w.u32(world_.bind.map);
    w.u32(world_.bind.zone);
    send(SMSG_BINDPOINTUPDATE, w.b);
}

// SMSG_TRIGGER_CINEMATIC: u32 cinematic id (ChrRacesEntry::CinematicSequence; vMaNGOS Player::SendCinematicStart)
void OfflineSession::sendCinematicStart(uint32_t cinematicId) {
    if (!cinematicId) return;
    Writer w;
    w.u32(cinematicId);
    send(SMSG_TRIGGER_CINEMATIC, w.b);
}

// ChrRaces.dbc (1.12.1), field 16: m_cinematicSequenceId, read from the retail client's dbc.MPQ - a race with no entry
// here (or not in that DBC, such as a creature-only race) has no intro and returns 0.
static uint32_t raceCinematicSequence(uint8_t race) {
    switch (race) {
        case 1: return 81;    // Human
        case 2: return 21;    // Orc
        case 3: return 41;    // Dwarf
        case 4: return 61;    // Night Elf
        case 5: return 2;     // Undead
        case 6: return 141;   // Tauren
        case 7: return 101;   // Gnome
        case 8: return 121;   // Troll
        default: return 0;
    }
}

void OfflineSession::handleTravel(uint16_t op, const Bytes& data, uint32_t nowMs) {
    Reader r(data);
    const uint64_t npc = r.u64();
    if (r.bad) return;
    Entity* p = world_.player();
    const Entity* v = world_.entity(npc);
    const bool near = p && v && v->alive() && std::hypot(v->x - p->x, v->y - p->y) < 15.0f;
    auto reply = [&](uint8_t code) {
        Writer w;
        w.u32(code);
        send(SMSG_ACTIVATETAXIREPLY, w.b);
        if (trace) trace("taxi: reply " + std::to_string(code));
    };
    switch (op) {
        case CMSG_TAXINODE_STATUS_QUERY: {
            if (!v || !isFlightMaster(*v)) return;
            const uint32_t node = world_.nearestTaxiNode(*v);
            Writer w;
            w.u64(npc);
            w.u8(node && world_.knowsTaxiNode(node) ? 1 : 0);
            send(SMSG_TAXINODE_STATUS, w.b);
            return;
        }
        case CMSG_TAXIQUERYAVAILABLENODES:
            if (!v || !isFlightMaster(*v) || !near) return;
            learnTaxiAt(*v, nowMs);
            sendTaxiMenu(npc, *v, nowMs);
            return;
        case CMSG_ACTIVATETAXI: case CMSG_ACTIVATETAXIEXPRESS: {
            std::vector<uint32_t> nodes;
            if (op == CMSG_ACTIVATETAXI) {
                const uint32_t from = r.u32(), to = r.u32();
                nodes = {from, to};
            } else {
                r.u32();   // the client's total (the server works it out)
                const uint32_t n = r.u32();
                if (n > 64) return;
                for (uint32_t i = 0; i < n && !r.bad; ++i) nodes.push_back(r.u32());
            }
            if (r.bad) return;
            if (!v || !isFlightMaster(*v) || !near) { reply(5); return; }   // ERR_TAXINOVENDORNEARBY
            const uint8_t code = world_.activateTaxi(nodes, v, nowMs);
            reply(code);
            if (code == 0) {
                Writer w;
                send(SMSG_GOSSIP_COMPLETE, w.b);
            }
            return;
        }
        case CMSG_BINDER_ACTIVATE: {   // vMaNGOS HandleBinderActivateOpcode -> SendBindPoint (spell 3286: EffectBind)
            // vMaNGOS HandleBinderActivateOpcode / SendBindPoint: alive, never inside an instance; EffectBind keeps the area
            if (!v || !isInnkeeper(*v) || !near || !p->alive() || data_->isInstance(mapId_)) return;
            world_.bind.map = mapId_;
            world_.bind.zone = world_.areaId ? world_.areaId : world_.zoneId;
            world_.bind.x = p->x; world_.bind.y = p->y; world_.bind.z = p->z;
            world_.bind.set = true;
            sendBindPoint();
            Writer w;
            w.u64(npc);
            w.u32(world_.areaId ? world_.areaId : world_.zoneId);
            send(SMSG_PLAYERBOUND, w.b);
            { Writer c; send(SMSG_GOSSIP_COMPLETE, c.b); }   // (SendBindPoint: CloseGossip)
            saveSoon_ = true;
            if (trace) trace("bind: map " + std::to_string(mapId_) + " zone " + std::to_string(world_.zoneId));
            return;
        }
        default:
            return;
    }
}

// The flight on the wire: the player's own SMSG_MONSTER_MOVE, flying (uncompressed points), at 32 yd/s
void OfflineSession::sendFlightSpline(uint32_t nowMs) {
    (void)nowMs;
    Entity* p = world_.player();
    if (!p || !world_.inFlight()) return;
    const std::vector<Vec3f>& pts = world_.flightPath();
    if (pts.size() < 2) return;
    std::vector<Vec3f> send_;
    // (the client takes at most 1000 points: a long route is thinned, its ends kept)
    const size_t n = pts.size() - 1;
    const size_t step = n > 900 ? (n + 899) / 900 : 1;
    for (size_t i = 1; i < pts.size(); i += step) send_.push_back(pts[i]);
    if (send_.empty() || send_.back().x != pts.back().x || send_.back().y != pts.back().y) send_.push_back(pts.back());
    Writer w;
    w.packedGuid(p->guid);
    w.f32(pts[0].x); w.f32(pts[0].y); w.f32(pts[0].z);
    w.u32(moveCounter_++);       // spline id
    w.u8(0);                     // normal
    w.u32(0x00000200u | 0x00000100u);   // SPLINE_FLYING | SPLINE_RUNMODE
    w.u32(world_.flightDurationMs());
    w.u32((uint32_t)send_.size());
    for (const Vec3f& v : send_) { w.f32(v.x); w.f32(v.y); w.f32(v.z); }
    send(SMSG_MONSTER_MOVE, w.b);
    if (trace) {
        char b[160];
        snprintf(b, sizeof b, "taxi: flight of %zu points, %u ms", send_.size(), (unsigned)world_.flightDurationMs());
        trace(b);
    }
}

uint32_t OfflineSession::shipProgress(const Ship& s, uint32_t nowMs) const {
    if (!s.period) return 0;
    return (uint32_t)((shipEpochMs_ + nowMs) % s.period);
}

bool OfflineSession::shipPose(size_t i, uint32_t nowMs, TransportPose* out) const {
    if (i >= ships_.size() || !ships_[i].path) return false;
    *out = ships_[i].path->at(shipProgress(ships_[i], nowMs), ships_[i].period);
    return out->valid;
}

// The ships and zeppelins of the transports table: GAMEOBJECT_TYPE_MO_TRANSPORT templates (data0 TaxiPath, data1 speed,
// data2 acceleration) along their TaxiPathNode path (transports.txt), the same simulation the client runs
void OfflineSession::buildShips() {
    shipsBuilt_ = true;
    ships_.clear();
    if (!data_) return;
    shipEpochMs_ = shipEpochOverride ? shipEpochOverride : (uint64_t)std::time(nullptr) * 1000ull;
    for (const TransportInfo& t : data_->transports) {
        bool duplicate = false;   // T2: one entry, one ship - a duplicate would share its GUID
        for (const Ship& sh : ships_) duplicate = duplicate || sh.entry == t.entry;
        if (duplicate) continue;
        const GoTemplate* gt = data_->gameObject(t.entry);
        if (!gt || gt->type != 15) continue;
        Ship s;
        s.entry = t.entry;
        s.display = gt->displayId;
        s.pathId = gt->data[0];
        s.speed = (float)gt->data[1];
        s.accel = (float)gt->data[2];
        s.guid = (0x1FC0ull << 48) | t.entry;   // HIGHGUID_MO_TRANSPORT, low = entry (vMaNGOS)
        s.path = data_->pathNodes.path(s.pathId, s.speed, s.accel);
        s.period = t.periodMs ? t.periodMs : (s.path ? s.path->period() : 0);
        if (!s.path || !s.period) {
            if (trace) trace("ship " + std::to_string(t.entry) + " (" + t.name + "): no path " + std::to_string(s.pathId));
            continue;
        }
        ships_.push_back(s);
    }
    if (trace) trace("ships: " + std::to_string(ships_.size()) + " of " + std::to_string(data_->transports.size()));
}

void OfflineSession::sendShipCreate(Ship& s, uint32_t nowMs) {
    TransportPose pose = s.path->at(shipProgress(s, nowMs), s.period);
    const GoTemplate* gt = data_->gameObject(s.entry);
    Writer b;
    b.u8(kUpdateCreate2);
    b.packedGuid(s.guid);
    b.u8(5);
    b.u8((uint8_t)(kUfHighGuid | kUfAll | kUfPosition | kUfTransport));
    b.f32(pose.x); b.f32(pose.y); b.f32(pose.z); b.f32(pose.o);
    b.u32(0);
    b.u32(1);
    b.u32(shipProgress(s, nowMs));   // UPDATEFLAG_TRANSPORT: the path progress (the client animates it from here)
    FieldSet f;
    f.set(UF::OBJECT_GUID, (uint32_t)s.guid);
    f.set((uint16_t)(UF::OBJECT_GUID + 1), (uint32_t)(s.guid >> 32));
    f.set(UF::OBJECT_TYPE, 0x21);
    f.set(UF::OBJECT_ENTRY, s.entry);
    { const float sc = gt && gt->size > 0 ? gt->size : 1.0f; uint32_t bits; std::memcpy(&bits, &sc, 4);
      f.set(UF::OBJECT_SCALE_X, bits); }   // ShipTransport::Create: SetObjectScale(goinfo->size)
    f.set(UF::GAMEOBJECT_DISPLAYID, s.display);
    f.set(UF::GAMEOBJECT_FLAGS, (gt ? gt->flags : 0) | 0x8u | 0x20u);   // GO_FLAG_TRANSPORT | GO_FLAG_NODESPAWN
    f.set((uint16_t)(UF::GAMEOBJECT_ROTATION + 3), 0x3F800000u);
    f.set(UF::GAMEOBJECT_STATE, 1);
    const float pos[4] = {pose.x, pose.y, pose.z, pose.o};
    for (int k = 0; k < 4; ++k) {
        uint32_t bits;
        std::memcpy(&bits, &pos[k], 4);
        f.set((uint16_t)(15 + k), bits);
    }
    f.set(20, gt ? gt->faction : 0);
    f.set(UF::GAMEOBJECT_TYPE_ID, 15);
    writeFields(b, f);
    UpdateBuilder u;
    u.raw(b.b);
    sendUpdateObject(u.finish());
    s.sent = true;
    if (trace) {
        char t[160];
        snprintf(t, sizeof t, "ship %u: create on map %u at %.0f %.0f %.0f (progress %u / %u)", (unsigned)s.entry, (unsigned)pose.map,
                 pose.x, pose.y, pose.z, (unsigned)shipProgress(s, nowMs), (unsigned)s.period);
        trace(t);
    }
}

void OfflineSession::sendWorldAfterTransfer(uint32_t nowMs) {
    for (auto& kv : world_.spellStates()) kv.second.auraFieldsDirty = true;
    goDyn_.clear();
    rootSent_ = false;
    speedSent_ = 7.0f; swimSent_ = 4.722222f; backSent_ = 4.5f;
    displaySent_ = 0;
    formSent_ = 0;
    powerTypeSent_ = 0xFF;
    talentPointsSent_ = 0xFFFFFFFF;
    skillSlotsSent_ = 0;
    loginPackets(nowMs, true);
}

// SMSG_TRANSFER_PENDING (u32 map [, u32 transport entry, u32 old map]) -> SMSG_NEW_WORLD (u32 map, f32 x y z o; on a ship:
// the place on it) -> the client clears its world and acks; the server sends the new continent (vMaNGOS Player::TeleportTo)
void OfflineSession::transferTo(uint32_t map, float x, float y, float z, float o, uint32_t nowMs, uint32_t shipEntry,
                                const float* shipOffset) {
    const uint32_t oldMap = mapId_;
    if (!shipEntry) onShip_ = 0;   // T2: a teleport/hearthstone/death transfer ends any ride claim
    dialogueCombat_ = false;
    dialoguePetGuid_.fill(0);
    dialoguePetAlive_.fill(false);
    {
        Writer w;
        w.u32(map);
        if (shipEntry) { w.u32(shipEntry); w.u32(oldMap); }
        send(SMSG_TRANSFER_PENDING, w.b);
    }
    {
        Writer w;
        w.u32(map);
        if (shipOffset) { w.f32(shipOffset[0]); w.f32(shipOffset[1]); w.f32(shipOffset[2]); w.f32(shipOffset[3]); }
        else { w.f32(x); w.f32(y); w.f32(z); w.f32(o); }
        send(SMSG_NEW_WORLD, w.b);
    }
    applyRaidLocks(map);
    for (int i = 0; i < kMaxGroup; ++i) if (Entity* b = world_.bot(i)) b->tramRide = 0;
    if (Entity* pp = world_.player()) if (Entity* pet = world_.petOf(*pp)) pet->tramRide = 0;   // T2: re-attaches aboard after the crossing
    world_.changeMap(map, x, y, z, o, nowMs);   // (changeMap runs instanceEnter once; locks applied above)
    mapId_ = map;
    openLockedDoors();
    raidAlliesForMap(map, nowMs);   // batch H: a raid's allies (gone elsewhere)
    sendWorldAfterTransfer(nowMs);
    if (data_ && oldMap != map && data_->isInstance(map)) speakParty(CompanionDialogue::WorldDungeonEnter, nowMs);
    saveSoon_ = true;
    if (trace) {
        char b[192];
        snprintf(b, sizeof b, "transfer: map %u -> %u at %.1f %.1f %.1f%s", (unsigned)oldMap, (unsigned)map, x, y, z,
                 shipEntry ? " (on a ship)" : "");
        trace(b);
    }
}

void OfflineSession::travelTick(uint32_t nowMs) {
    Entity* p = world_.player();
    if (!p || !data_) return;
    // the player's UNIT_FLAGS (UNIT_FLAG_TAXI_FLIGHT) and mount (a flight master's, or a riding spell's)
    {
        // parity audit F10: UNIT_FLAG_IN_COMBAT was never sent, so the client thought the player out
        // of combat whenever auto-attack was off, even with a creature beating on them
        const uint32_t flags = (world_.inFlight() ? 0x00100000u : 0u) |
                               (world_.inCombatWith(*p) ? 0x00080000u : 0u);
        const uint32_t mount = world_.mountDisplay();
        if (flags != unitFlagsSent_ || mount != mountSent_) {
            FieldSet f;
            f.set(UF::UNIT_FLAGS, flags);
            f.set(UF::UNIT_MOUNTDISPLAYID, mount);
            UpdateBuilder u;
            addValues(u, p->guid, f);
            sendUpdateObject(u.finish());
            unitFlagsSent_ = flags;
            mountSent_ = mount;
        }
    }
    {   // #145: the companions' mounts (UNIT_MOUNTDISPLAYID, as the player's above)
        for (int i = 0; i < kMaxGroup; ++i) {
            const Entity* b = world_.bot(i);
            const uint32_t mount = b ? world_.mountDisplayOf(*b) : 0;
            if (mount == botMountSent_[i]) continue;
            botMountSent_[i] = mount;
            if (!b) continue;
            FieldSet f;
            f.set(UF::UNIT_MOUNTDISPLAYID, mount);
            UpdateBuilder u;
            addValues(u, b->guid, f);
            sendUpdateObject(u.finish());
        }
    }
    {   // batch L: tracking (Find Herbs / Minerals / Treasure, Track Beasts ...): the client marks them on the minimap
        uint32_t tc = 0, tr = 0;
        world_.trackMasks(&tc, &tr);
        if (tc != trackSent_[0] || tr != trackSent_[1]) {
            FieldSet f;
            f.set(UF::PLAYER_TRACK_CREATURES, tc);
            f.set(UF::PLAYER_TRACK_RESOURCES, tr);
            UpdateBuilder u;
            addValues(u, p->guid, f);
            sendUpdateObject(u.finish());
            trackSent_[0] = tc; trackSent_[1] = tr;
        }
    }
    // a spell's teleport (the hearthstone, a mage's teleport)
    World::Teleport t;
    if (world_.takeTeleport(&t)) {
        if (t.map == mapId_) {
            onShip_ = 0;
            world_.teleportPlayer(t.x, t.y, t.z, t.o);
            Writer w;
            w.packedGuid(p->guid);
            w.u32(moveCounter_++);
            w.u32(0);
            w.u32(nowMs);
            w.f32(t.x); w.f32(t.y); w.f32(t.z); w.f32(t.o);
            w.u32(0);
            send(MSG_MOVE_TELEPORT_ACK, w.b);
            if (trace) trace("teleport within the map");
        } else if (data_->hasMap(t.map) && world_.encounterBlocksEntry(t.map)) {
            Writer w; w.u8(5); send(0x40, w.b);   // T6: DungeonMap::CanEnter, as at the door
        } else if (data_->hasMap(t.map)) {
            transferTo(t.map, t.x, t.y, t.z, t.o, nowMs);
        } else {
            errorLine("That place is not in this world pack.", nowMs);
        }
    }
    // ships and zeppelins
    if (!shipsBuilt_) buildShips();
    if (ships_.empty() || nowMs < nextShipTick_) return;
    nextShipTick_ = nowMs + 250;
    for (Ship& s : ships_) {
        const TransportPose pose = s.path->at(shipProgress(s, nowMs), s.period);
        if (!pose.valid) continue;
        if (onShip_ == s.guid && pose.map != mapId_ && data_->hasMap(pose.map)) {
            // the ship has crossed to the other continent with us on it: we go with it, at our place on the deck.
            // A dead passenger is resurrected by the crossing (Transport::TeleportTransport), not carried as a corpse
            if (p->dead || ghost_) resurrect(100, false, nowMs);
            float wpos[3], wo = 0;
            transportToWorld(pose, shipOffset_[0], shipOffset_[1], shipOffset_[2], shipOffset_[3], wpos, &wo);
            float off[4] = {shipOffset_[0], shipOffset_[1], shipOffset_[2], shipOffset_[3]};
            transferTo(pose.map, wpos[0], wpos[1], wpos[2], normalizeAngle(wo), nowMs, s.entry, off);
            sendShipCreate(s, nowMs);   // the client waits for it to put us on its deck
            s.lastMap = pose.map;
            continue;
        }
        if (onShip_ == s.guid && pose.map == mapId_) {
            // T2: between the client's movement heartbeats the server position is the ship's pose
            // plus the deck offset (Transport::UpdatePassengerPosition), not the last claimed
            // world coordinates - a fast ship otherwise leaves the sim up to a heartbeat behind.
            // Attached companions/pet move by the same delta.
            float wpos[3], wo = 0;
            transportToWorld(pose, shipOffset_[0], shipOffset_[1], shipOffset_[2], shipOffset_[3], wpos, &wo);
            const float dx = wpos[0] - p->x, dy = wpos[1] - p->y, dz = wpos[2] - p->z;
            if (dx || dy || dz) {
                for (int i = 0; i < kMaxGroup; ++i)
                    if (Entity* b = world_.bot(i); b && b->tramRide == s.guid) {
                        world_.setPosition(*b, b->x + dx, b->y + dy, b->z + dz, b->o);
                        b->moving = false;
                        b->netMoveState = 1;
                    }
                if (Entity* pet = world_.petOf(*p); pet && pet->tramRide == s.guid) {
                    world_.setPosition(*pet, pet->x + dx, pet->y + dy, pet->z + dz, pet->o);
                    pet->moving = false;
                    pet->netMoveState = 1;
                }
                world_.setPosition(*p, wpos[0], wpos[1], wpos[2], normalizeAngle(wo));
            }
        }
        if (pose.map == mapId_ && !s.sent) sendShipCreate(s, nowMs);
        else if (pose.map != mapId_ && s.sent) {
            Writer w;
            w.u64(s.guid);
            send(0x0AA, w.b);   // SMSG_DESTROY_OBJECT: it sailed off to the other continent
            s.sent = false;
            if (onShip_ == s.guid) onShip_ = 0;
        }
        s.lastMap = pose.map;
    }
}

// ================================================================ WoWVita step 7: reputation
// SMSG_INITIALIZE_FACTIONS: u32 64, then each reputation list id: u8 flags, i32 standing (on top of the base)
void OfflineSession::sendInitialReputations() {
    if (!data_ || data_->factionEntries.empty()) return;
    Writer w;
    w.u32(kRepListMax);
    for (int i = 0; i < kRepListMax; ++i) {
        const World::RepState& r = world_.rep[(size_t)i];
        w.u8(r.known ? r.flags : 0);
        w.u32((uint32_t)(r.known ? r.standing : 0));
    }
    send(0x122, w.b);
    world_.repChanged.clear();
    world_.repNowVisible.clear();
}

// SMSG_SET_FACTION_VISIBLE (u32 id) for newly seen factions, SMSG_SET_FACTION_STANDING (u32 n, {u32 id, i32 standing})
void OfflineSession::sendReputationChanges() {
    for (uint8_t id : world_.repNowVisible) {
        Writer w;
        w.u32(id);
        send(0x123, w.b);
    }
    world_.repNowVisible.clear();
    if (world_.repChanged.empty()) return;
    Writer w;
    w.u32((uint32_t)world_.repChanged.size());
    for (uint8_t id : world_.repChanged) {
        w.u32(id);
        w.u32((uint32_t)world_.rep[id].standing);
        if (trace) {
            const uint32_t fid = data_->factionByRepList[id];
            const FactionEntryInfo* f = data_->factionEntry(fid);
            char b[160];
            snprintf(b, sizeof b, "reputation: %s %d (rank %u)", f ? f->name.c_str() : "?", world_.reputationOf(fid), world_.repRank(fid));
            trace(b);
        }
    }
    send(0x124, w.b);
    world_.repChanged.clear();
    saveSoon_ = true;
}

// SMSG_SET_FORCED_REACTIONS (u32 count, {u32 faction, u32 rank}; the list replaces the client's whole one):
// aura 139's forced ranks (Scarlet Illusion, Gordok ogre suit, Furbolg form, the Ashbringer's Argent
// Dawn) plus the Ashbringer script's Scarlet Crusade (56) at rank 7 - ReputationMgr::SendForceReactions.
void OfflineSession::sendForcedReactions() {
    const auto forced = world_.forcedReactions();
    Writer w;
    w.u32((uint32_t)forced.size());
    for (const auto& [faction, rank] : forced) { w.u32(faction); w.u32(rank); }
    send(0x2A5, w.b);
}

// ================================================================ WoWVita step 7: mail (vMaNGOS MailHandler)
// Letters between the save's characters (the same account: no delivery delay), 30 copper postage, 30 days to expire
// (3 with cash on delivery), expired letters with something in them go back to the sender.
namespace {
constexpr uint32_t kPostage = 30, kMailDays = 30, kCodDays = 3, kMaxMails = 100, kMailDelay = 3600;
bool hordeRaceM(uint8_t r) { return r == 2 || r == 5 || r == 6 || r == 8; }
uint32_t unixNow() { return (uint32_t)std::time(nullptr); }
}  // namespace

void OfflineSession::mailArrivals(bool login) {
    const size_t me = save_.active;
    const uint32_t now = unixNow();
    bool unread = false;
    auto& box = save_.rosterMail[me];
    for (size_t i = 0; i < box.size();) {
        OfflineSaveData::Letter& m = box[i];
        if (m.expireAt && now >= m.expireAt) {
            // expired: something in it goes back to the sender (once), the rest is gone
            if (m.type == 0 && !(m.flags & 2) && (m.item || m.money) && m.senderSlot < 4 && save_.roster[m.senderSlot].used) {
                OfflineSaveData::Letter back = m;
                back.id = save_.nextMailId++;
                back.senderSlot = (uint8_t)me;
                back.flags = 2;
                back.cod = 0;
                back.deliverAt = now;
                back.expireAt = now + kMailDays * 86400;
                save_.rosterMail[m.senderSlot].push_back(back);
            }
            box.erase(box.begin() + (long)i);
            saveSoon_ = true;
            continue;
        }
        if (m.deliverAt <= now && !(m.flags & 1)) unread = true;
        ++i;
    }
    if (unread && login) {
        Writer w;
        w.u32(0);
        send(0x285, w.b);   // SMSG_RECEIVED_MAIL
    }
}

void OfflineSession::sendMailList(uint64_t box) {
    const uint32_t now = unixNow();
    const auto& mails = save_.rosterMail[save_.active];
    Writer w;
    uint8_t n = 0;
    Writer body;
    for (const auto& m : mails) {
        if (m.deliverAt > now || n >= 50) continue;
        ++n;
        body.u32(m.id);
        body.u8(m.type);
        if (m.type == 0) body.u64(kRosterGuid + m.senderSlot);
        else body.u32(m.senderEntry);
        body.cstr(m.subject);
        body.u32(m.body.empty() ? 0 : m.id);   // the text's id (CMSG_ITEM_TEXT_QUERY)
        body.u32(0);                           // package
        body.u32(m.type == 0 ? 41 : m.type == 2 ? 62 : 61);   // stationery: default / auction / creature
        body.u32(m.item);
        body.u32(m.itemEnch.perm); body.u32(m.itemEnch.prop); body.u32(0);  // enchant, random property, suffix (I4: a COD suffix is visible before paying)
        body.u8((uint8_t)std::min<uint32_t>(255, m.item ? std::max<uint32_t>(1, m.itemCount) : 0));
        body.u32(0); body.u32(0); body.u32(0);  // charges, durability
        body.u32(m.money);
        body.u32(m.cod);
        body.u32(m.flags | (m.body.empty() ? 0 : 0x10));
        body.f32(m.expireAt > now ? (float)(m.expireAt - now) / 86400.0f : 0.0f);
        body.u32(m.mailTemplate);              // mail template (batch F: a quest's letter - the client has its text)
    }
    (void)box;
    w.u8(n);
    w.b.insert(w.b.end(), body.b.begin(), body.b.end());
    send(0x23B, w.b);
}

void OfflineSession::handleMail(uint16_t op, const Bytes& data, uint32_t nowMs) {
    Reader r(data);
    Entity* p = world_.player();
    if (!p) return;
    auto result = [&](uint32_t id, uint32_t action, uint32_t err) {
        Writer w;
        w.u32(id); w.u32(action); w.u32(err);
        send(0x239, w.b);   // SMSG_SEND_MAIL_RESULT
    };
    auto& mine = save_.rosterMail[save_.active];
    auto find = [&](uint32_t id) -> OfflineSaveData::Letter* {
        for (auto& m : mine) if (m.id == id) return &m;
        return nullptr;
    };
    switch (op) {
        case 0x284: {   // MSG_QUERY_NEXT_MAIL_TIME: 0 = unread mail waiting, else -1 day
            bool unread = false;
            const uint32_t now = unixNow();
            for (const auto& m : mine) if (m.deliverAt <= now && !(m.flags & 1)) unread = true;
            Writer w;
            w.f32(unread ? 0.0f : -86400.0f);
            send(0x284, w.b);
            return;
        }
        case 0x23A: {   // CMSG_GET_MAIL_LIST
            const uint64_t box = r.u64();
            mailArrivals(false);
            sendMailList(box);
            return;
        }
        case 0x243: {   // CMSG_ITEM_TEXT_QUERY: u32 text, u32 mail, u32 0
            const uint32_t text = r.u32();
            const OfflineSaveData::Letter* m = find(text);
            Writer w;
            w.u32(text);
            w.cstr(m ? m->body : std::string());
            send(0x244, w.b);
            return;
        }
        case 0x238: {   // CMSG_SEND_MAIL
            r.u64();
            const std::string to = r.cstr(), subject = r.cstr(), body = r.cstr();
            r.u32(); r.u32();
            const uint64_t itemGuid = r.u64();
            const uint32_t money = r.u32(), cod = r.u32();
            if (r.bad) return;
            int dest = -1;
            for (int i = 0; i < 4; ++i)
                if (save_.roster[(size_t)i].used && caseInsensitiveEqual(save_.roster[(size_t)i].name, to)) dest = i;
            if (dest < 0) { result(0, 0, 4); return; }                          // MAIL_ERR_RECIPIENT_NOT_FOUND
            if (dest == (int)save_.active) { result(0, 0, 2); return; }         // MAIL_ERR_CANNOT_SEND_TO_SELF
            if (hordeRaceM(save_.roster[(size_t)dest].race) != hordeRaceM(world_.playerProfile().race)) { result(0, 0, 5); return; }   // NOT_YOUR_TEAM
            if (save_.rosterMail[(size_t)dest].size() >= kMaxMails) { result(0, 0, 15); return; }   // RECIPIENT_CAP_REACHED
            if ((uint64_t)money + kPostage > p->money) { result(0, 0, 3); return; }   // MAIL_ERR_NOT_ENOUGH_MONEY
            OfflineSaveData::Letter m;
            if (itemGuid) {
                const uint32_t low = (uint32_t)itemGuid;
                const int index = (low & 0xFFFFF000u) == (0x40000000u | 0x2000u) ? (int)(low & 0xFFFu) : -1;
                const CharacterProfile& pr = world_.playerProfile();
                if (index < 0 || index >= pr.bagCount || !pr.bag[index].entry) { result(0, 0, 1); return; }   // MAIL_ERR_EQUIP_ERROR
                // HandleSendMail: Item::CanBeTraded (soulbound: bind on pickup / quest items here), conjured or timed items
                if (const ItemStats* is = data_ ? data_->itemStat(pr.bag[index].entry) : nullptr;
                    world_.itemBound(pr.bag[index].entry, pr.bag[index].flags) || (is && (is->flags & 0x2u))) { result(0, 0, 6); return; }   // MAIL_ERR_INTERNAL_ERROR
                m.item = pr.bag[index].entry;
                m.itemCount = std::max<uint32_t>(1, pr.bag[index].count);
                const uint8_t before = pr.bagCount;
                { const BagItem taken = world_.takeBagItem(index); m.itemDurLost = taken.durLost; m.itemEnch = taken.ench; m.itemCrafted = craftedOf(taken); }
                for (int i = index; i < before; ++i) {   // the slots after it moved up
                    Writer w;
                    w.u64((uint64_t)itemGuidFor(false, i));
                    send(0x0AA, w.b);
                }
                sendInventory();
            }
            p->money -= money + kPostage;
            world_.syncMoney();
            const uint32_t now = unixNow();
            m.id = save_.nextMailId++;
            m.type = 0;
            m.senderSlot = (uint8_t)save_.active;
            m.subject = subject; m.body = body;
            m.money = money; m.cod = m.item ? cod : 0;
            // HandleSendMail: a letter with an item or money arrives an hour later (MailDeliveryDelay, for every
            // character - account-wide instant mail is a later expansion's), plain text at once; it expires 3 days
            // (cash on delivery) or 30 days after it arrives (MailDraft::SendMailTo)
            m.deliverAt = now + ((m.item || m.money) ? kMailDelay : 0);
            m.expireAt = m.deliverAt + (m.cod ? kCodDays : kMailDays) * 86400;
            save_.rosterMail[(size_t)dest].push_back(m);
            sendSelfFields();
            result(0, 0, 0);
            saveSoon_ = true;
            if (trace) trace("mail: to " + save_.roster[(size_t)dest].name + " \"" + subject + "\"");
            return;
        }
        case 0x245: case 0x246: case 0x247: case 0x249: {
            r.u64();
            const uint32_t id = r.u32();
            OfflineSaveData::Letter* m = find(id);
            if (!m) { result(id, op == 0x249 ? 4 : op == 0x245 ? 1 : 2, 6); return; }   // MAIL_ERR_INTERNAL_ERROR
            if (op == 0x247) {                                            // MARK_AS_READ
                // HandleMailMarkAsRead: a letter once read has at most 3 days left
                if (!(m->flags & 1)) {
                    const uint32_t t = unixNow();
                    if (m->expireAt > t + kCodDays * 86400) m->expireAt = t + kCodDays * 86400;
                }
                m->flags |= 1; saveSoon_ = true; return;
            }
            if (op == 0x249) {                                            // DELETE
                mine.erase(std::remove_if(mine.begin(), mine.end(), [&](const auto& x) { return x.id == id; }), mine.end());
                result(id, 4, 0);
                saveSoon_ = true;
                return;
            }
            if (op == 0x245) {                                            // TAKE_MONEY
                world_.addMoneyToPlayer(m->money, nowMs);
                m->money = 0;
                result(id, 1, 0);
                sendSelfFields();
                saveSoon_ = true;
                return;
            }
            // TAKE_ITEM (cash on delivery: paid now, the money goes to the sender in a letter)
            if (!m->item) { result(id, 2, 6); return; }
            if (world_.roomFor(m->item) < std::max<uint32_t>(1, m->itemCount)) { result(id, 2, 1); return; }    // MAIL_ERR_EQUIP_ERROR (no room, stacking counted)
            if (m->cod && p->money < m->cod) { result(id, 2, 3); return; }
            BagItem attachment; attachment.entry = m->item;
            attachment.count = (uint16_t)std::max<uint32_t>(1, m->itemCount);
            attachment.durLost = m->itemDurLost; attachment.flags = m->itemFlags; attachment.ench = m->itemEnch;
            attachment.crafted = std::min<uint16_t>(m->itemCrafted, attachment.count);
            if (!world_.addItemToPlayer(attachment, nowMs)) { result(id, 2, 1); return; }
            if (m->cod) {
                if (p->money < m->cod) { result(id, 2, 3); return; }
                p->money -= m->cod;
                world_.syncMoney();
                if (m->type == 0 && m->senderSlot < 4 && save_.roster[m->senderSlot].used) {
                    OfflineSaveData::Letter pay;
                    pay.id = save_.nextMailId++;
                    pay.type = 0; pay.senderSlot = (uint8_t)save_.active;
                    pay.subject = m->subject + " (COD Payment)";
                    pay.money = m->cod;
                    pay.flags = 8;   // MAIL_CHECK_MASK_COD_PAYMENT
                    pay.deliverAt = unixNow();
                    pay.expireAt = pay.deliverAt + kMailDays * 86400;
                    save_.rosterMail[m->senderSlot].push_back(pay);
                }
                m->cod = 0;
            }
            m->item = 0;
            m->itemDurLost = 0; m->itemFlags = 0; m->itemEnch = ItemEnchants(); m->itemCrafted = 0;
            m->itemCount = 0;
            sendInventory();
            sendSelfFields();
            result(id, 2, 0);
            saveSoon_ = true;
            return;
        }
        default:
            return;
    }
}

}  // namespace offline
}  // namespace w3n

// ================================================================= batch F: the bank, the auction house
namespace w3n {
namespace offline {

void OfflineSession::resendBankAndBag(uint8_t bagBefore, uint8_t bankBefore) {
    for (int i = 0; i < bankBefore; ++i) { Writer w; w.u64(bankGuidFor(i)); send(0x0AA, w.b); }
    resendBag(bagBefore);
}

void OfflineSession::showBank(uint64_t npc) {
    bankNpc_ = npc;
    Writer w; w.u64(npc); send(0x1B8, w.b);   // SMSG_SHOW_BANK
}

bool OfflineSession::bankUsable() const {
    const Entity* v = bankNpc_ ? world_.entity(bankNpc_) : nullptr;
    const Entity* pl = world_.player();
    return v && pl && v->alive() && (v->npcFlags & 0x100u) && std::hypot(v->x - pl->x, v->y - pl->y) <= 15.0f;
}

void OfflineSession::handleBank(uint16_t op, const Bytes& data, uint32_t nowMs) {
    Reader r(data);
    const uint8_t bagBefore = world_.playerProfile().bagCount, bankBefore = world_.playerProfile().bankCount;
    if (op == 0x1B7) {   // CMSG_BANKER_ACTIVATE
        const uint64_t npc = r.u64();
        const Entity* v = world_.entity(npc);
        if (r.bad || !v || !(v->npcFlags & 0x100u) || !v->alive()) return;
        showBank(npc);
        return;
    }
    if (op == 0x1B9) {   // CMSG_BUY_BANK_SLOT: u64 banker
        const uint64_t npc = r.u64();
        const Entity* v = world_.entity(npc);
        Entity* pl = world_.player();
        uint32_t res = 2;   // NOTBANKER
        if (!r.bad && v && pl && v->alive() && (v->npcFlags & 0x100u) && std::hypot(v->x - pl->x, v->y - pl->y) <= 15.0f) {
            uint32_t cost = 0;
            res = world_.buyBankSlot(&cost);
            if (res == 4) { errorLine("The bank slot prices are missing: run the converter's text export again (safelocs.txt).", nowMs); res = 2; }
            if (res == 3) { saveSoon_ = true; sendSelfFields(); sendInventory(); }
        }
        Writer w; w.u32(res); send(0x1BA, w.b);
        return;
    }
    // an address is (bag, slot): bag 255 = the character itself (0..18 worn, 19..22 the worn bags, 23..38 the backpack,
    // 39..62 the bank), 19..22 = the contents of a worn bag
    struct Addr { uint8_t bag = 255, slot = 0; };
    Addr from, to;
    bool autoTo = false;   // CMSG_AUTOBANK_ITEM / CMSG_AUTOSTORE_BANK_ITEM: the first free slot of the other side
    if (op == 0x282 || op == 0x283) {   // CMSG_AUTOSTORE_BANK_ITEM / CMSG_AUTOBANK_ITEM: u8 bag, u8 slot
        from.bag = r.u8(); from.slot = r.u8();
        autoTo = true;
        to.bag = 255; to.slot = op == 0x283 ? 39 : 23;
    } else if (op == 0x10D) {   // CMSG_SWAP_INV_ITEM: u8 src, u8 dst
        from.slot = r.u8(); to.slot = r.u8();
    } else {                    // CMSG_SWAP_ITEM: u8 dstbag, u8 dstslot, u8 srcbag, u8 srcslot
        to.bag = r.u8(); to.slot = r.u8(); from.bag = r.u8(); from.slot = r.u8();
    }
    if (r.bad) return;
    enum Kind { kStored, kWornBag, kEquip, kBank, kBankBag, kBad };
    auto kindOf = [&](const Addr& a, int* n) {
        *n = -1;
        if (a.bag == 255) {
            if (a.slot <= 18) { *n = a.slot; return kEquip; }
            if (a.slot <= 22) { *n = a.slot - 19; return kWornBag; }
            if (a.slot <= 38) { int v; if (world_.addrToVSlot(255, a.slot, &v)) { *n = v; return kStored; } return kBad; }
            if (a.slot <= 62) { int v; if (world_.bankAddrToV(255, a.slot, &v)) { *n = v; return kBank; } return kBad; }
            if (a.slot <= 68) { *n = a.slot - 63; return kBankBag; }
            return kBad;
        }
        int v;
        if (world_.addrToVSlot(a.bag, a.slot, &v)) { *n = v; return kStored; }
        if (world_.bankAddrToV(a.bag, a.slot, &v)) { *n = v; return kBank; }
        return kBad;
    };
    int fn = -1, tn = -1;
    const Kind fk = kindOf(from, &fn);
    Kind tk = autoTo ? kBad : kindOf(to, &tn);
    const bool bankSide = autoTo || fk == kBank || fk == kBankBag || tk == kBank || tk == kBankBag ||
                          (from.bag == 255 && from.slot >= 39 && from.slot <= 68) || (to.bag == 255 && to.slot >= 39 && to.slot <= 68 && !autoTo);
    if (bankSide && !bankUsable()) { equipError(35); resendBankAndBag(bagBefore, bankBefore); return; }   // TOO_FAR_AWAY_FROM_BANK
    int rc = 0;   // an InventoryResult when something refused
    const CharacterProfile& pr = world_.playerProfile();
    bool changed = false;
    auto stored = [&](Kind k) { return k == kStored; };
    if (autoTo) {   // CMSG_AUTOBANK_ITEM (0x283): into the bank; CMSG_AUTOSTORE_BANK_ITEM: bank -> bags,
                    // anything else -> bank (HandleAutoStoreBankItemOpcode's else branch)
        if (op == 0x283 && stored(fk)) {
            rc = world_.autoBankItem(fn);   // (51 BANK_FULL)
            changed = rc == 0;
        } else if (op == 0x282 && fk == kBank) {
            rc = world_.autoStoreBankItem(fn);   // (50 INVENTORY_FULL)
            changed = rc == 0;
        } else if (op == 0x282 && fk == kBankBag) {   // an empty bank bag out of its slot into the bags
            rc = world_.bankBagUnequip(fn);
            if (rc == 5) rc = 31;   // CAN_ONLY_DO_WITH_EMPTY_BAGS
            changed = rc == 0;
        } else if (fk != kBad) {   // remainders 23 (I6): worn items/bags, bank items re-banked, stored -> bank
            const int pk = fk == kEquip ? 0 : fk == kWornBag ? 1 : fk == kStored ? 2 : fk == kBank ? 3 : 4;
            rc = world_.autoMovePlace(pk, fn, op == 0x283 || fk != kBank);
            changed = rc == 0;
        }
    } else if (fk == kBad || tk == kBad) rc = 0;
    else if ((fk == kStored || fk == kBank) && (tk == kStored || tk == kBank)) { rc = world_.moveAny(fk == kBank, fn, tk == kBank, tn); changed = rc == 0; }
    else if (fk == kStored && tk == kWornBag) {
        const int ix = world_.indexAtVSlot(fn);
        rc = ix < 0 ? 1 : world_.bagEquip(ix, tn);
        changed = rc == 0;
    } else if (fk == kStored && tk == kBankBag) {
        const int ix = world_.indexAtVSlot(fn);
        rc = ix < 0 ? 1 : world_.bankBagEquip(ix, tn);
        changed = rc == 0;
    } else if (fk == kWornBag && (tk == kStored || tk == kBank)) {
        if (tk == kStored) {
            rc = world_.bagUnequip(fn);
            if (rc == 0) { changed = true; const int v = pr.bagCount ? (int)pr.bag[pr.bagCount - 1].slot : -1; if (v >= 0 && v != tn) world_.moveAny(false, v, false, tn); }
        }
    } else if (fk == kBankBag && tk == kStored) {
        rc = world_.bankBagUnequip(fn);
        if (rc == 0) { changed = true; const int v = pr.bagCount ? (int)pr.bag[pr.bagCount - 1].slot : -1; if (v >= 0 && v != tn) world_.moveAny(false, v, false, tn); }
    } else if (fk == kStored && tk == kEquip) {
        const int ix = world_.indexAtVSlot(fn);
        int ch[2];
        rc = ix < 0 ? 1 : world_.equipFromBag(ix, ch, tn);
        const int why = rc;
        if (rc) rc = rc == 2 ? 1 : rc == 3 ? 50 : rc == 4 ? 10 : rc == 5 ? 8 : rc == 6 ? 2 : rc == 7 ? 37 : rc == 8 ? 60 : rc == 9 ? 64 : rc == 11 ? 63 : 20;
        changed = rc == 0;
        if (rc && why >= 2 && why != 3 && (why < 7 || why == 9 || why == 10 || why == 11) && ix >= 0) {   // the refusal with its reason in words
            const ItemTemplate* bt = data_ ? data_->item(pr.bag[ix].entry) : nullptr;
            equipError((uint8_t)rc, bt ? bt->requiredLevel : 0, 0, world_.equipWhy(pr.bag[ix].entry));
            rc = 0;
        }
    } else if (fk == kEquip && tk == kEquip) {   // dragged from one worn slot onto another: the pairs trade places
        rc = world_.swapWorn(fn, tn) ? 8 : 0;   // (EQUIP_ERR_ITEM_CANT_BE_EQUIPPED)
        changed = rc == 0;
    } else if (fk == kEquip && tk == kStored) {
        rc = world_.unequipToBag(fn);
        if (rc == 3) rc = 50;
        if (rc == 0) { changed = true; const int v = pr.bagCount ? (int)pr.bag[pr.bagCount - 1].slot : -1; if (v >= 0 && v != tn) world_.moveAny(false, v, false, tn); }
    } else {   // remainders 23 (I6): every other drag route - worn <-> bank, bank -> equipment,
               // bag slot <-> bag slot (contents travel), bank -> worn/bank bag slot, ...
        const int pf = fk == kEquip ? 0 : fk == kWornBag ? 1 : fk == kStored ? 2 : fk == kBank ? 3 : 4;
        const int pt = tk == kEquip ? 0 : tk == kWornBag ? 1 : tk == kStored ? 2 : tk == kBank ? 3 : 4;
        rc = world_.swapPlaces(pf, fn, pt, tn);
        if (rc == 23) rc = 0;   // nothing there: upstream SwapItem returns silently
        changed = rc == 0;
    }
    if (rc) equipError((uint8_t)rc);
    if (changed) {   // every object of the touched places goes and comes back
        saveSoon_ = true;
        for (int sl = 0; sl < 19; ++sl) { Writer w; w.u64(itemGuidFor(true, sl)); send(0x0AA, w.b); }
        for (int j = 0; j < 4; ++j) { Writer w; w.u64(bagGuidFor(j)); send(0x0AA, w.b); }
        for (int j = 0; j < kBankBags; ++j) { Writer w; w.u64(bankBagGuidFor(j)); send(0x0AA, w.b); }
        sendSelfFields();
    }
    resendBankAndBag(bagBefore, bankBefore);   // (anything else: the client's view goes back to ours)
}

// AuctionHouse.dbc by the auctioneer's faction (vMaNGOS GetAuctionHouseId): 1-3 Alliance, 4-6 Horde, 7 the goblins'
uint32_t OfflineSession::auctionHouseOf(const Entity& npc) const {
    switch (npc.faction) {
        case 11: case 12: return 1;
        case 29: case 85: return 6;
        case 55: case 57: case 534: return 2;
        case 68: case 71: return 4;
        case 79: case 80: return 3;
        case 104: case 105: return 5;
        case 120: case 474: case 855: return 7;
        default: break;
    }
    const uint8_t race = world_.playerProfile().race;
    return (race == 1 || race == 3 || race == 4 || race == 7) ? 1 : 6;
}

namespace {
bool neutralHouse(uint32_t h) { return h == 7; }
}  // namespace
float auctionDepositPercent(uint32_t house) { return neutralHouse(house) ? 25.0f : 5.0f; }
namespace {
uint32_t outBidOf(uint32_t bid) {   // AuctionEntry::GetAuctionOutBid
    if (!bid) return 0;
    uint32_t o = bid / 20;
    if (o < 100) o -= o % 5;
    else { uint32_t u = 1; while (o / u >= 100) u *= 10; o -= o % u; }
    return o ? o : 1;
}
}  // namespace

void OfflineSession::writeAuction(Writer& w, const OfflineSaveData::Auction& a) {
    w.u32(a.id);
    w.u32(a.item);
    w.u32(a.ench.perm); w.u32(a.ench.prop); w.u32(0);   // enchant, random property, suffix (parity audit I4)
    w.u32(a.count);
    w.u32(0);                       // charges
    w.u64(a.owner ? kRosterGuid + (a.owner - 1) : 0);
    w.u32(a.startBid);
    w.u32(a.bid ? outBidOf(a.bid) : 0);
    w.u32(a.buyout);
    w.u32(a.leftMs);
    w.u64(a.bidder && a.bidder != 0xFF ? kRosterGuid + (a.bidder - 1) : 0);
    w.u32(a.bid);
}

void OfflineSession::auctionMail(uint8_t toSlot, uint32_t house, uint32_t item, uint32_t count, uint32_t money, uint32_t result, uint16_t durLost, uint16_t crafted, const ItemEnchants& ench) {
    ahMarket_.mail(save_, toSlot, house, item, count, money, result, durLost, crafted, ench);
    saveSoon_ = true;
}

uint32_t OfflineSession::auctionRefreshIntervalMs() const {
    return (uint32_t)(std::clamp(g_realm.auctionRefresh, 0.5f, 12.0f) * 3600000.0f);
}

void OfflineSession::handleAuction(uint16_t op, const Bytes& data, uint32_t nowMs) {
    Reader r(data);
    Entity* p = world_.player();
    if (!p || !data_) return;
    const uint64_t npc = r.u64();
    if (r.bad) return;
    const Entity* v = world_.entity(npc);
    if (!v || !(v->npcFlags & 0x1000u) || std::hypot(v->x - p->x, v->y - p->y) > 15.0f) return;
    const uint32_t house = auctionHouseOf(*v), market = ahMarketOf(house);
    const uint8_t me = (uint8_t)(1 + save_.active);
    auto result = [&](uint32_t id, uint32_t action, uint32_t err, uint32_t outbid = 0) {
        Writer w;
        w.u32(id); w.u32(action); w.u32(err);
        if (err == 0 && action == 2) w.u32(outbid);
        if (err == 1) w.u32(0);
        send(0x25B, w.b);   // SMSG_AUCTION_COMMAND_RESULT
    };
    const bool marketOn = g_realm.auctionBot && !data_->ahCatalog.empty();
    if (marketOn && !save_.ahSeed) {   // (the first visit sets the market up; a visit never refreshes it)
        ahMarket_.init(save_, (uint64_t)std::time(nullptr), auctionRefreshIntervalMs());
        saveSoon_ = true;
    }
    static const std::vector<AhGenListing> kNoStock;
    const std::vector<AhGenListing>& stock = marketOn ? ahMarket_.stock(*data_, save_, market) : kNoStock;
    const uint32_t generation = save_.ahMarkets[market].generation;
    auto generated = [&](uint32_t i) { return ahMarket_.listing(save_, market, i, stock[i]); };
    switch (op) {
        case 0x255: {   // MSG_AUCTION_HELLO
            Writer w; w.u64(npc); w.u32(house); send(0x255, w.b);
            return;
        }
        case 0x258: {   // CMSG_AUCTION_LIST_ITEMS
            const uint32_t listFrom = r.u32();
            std::string name = r.cstr();
            const uint8_t lmin = r.u8(), lmax = r.u8();
            const uint32_t invType = r.u32(), cls = r.u32(), sub = r.u32(), quality = r.u32();
            const uint8_t usable = r.u8();   // remainders 18 (S7): the usable-only filter was read and dropped
            if (r.bad) return;
            // WoWVita: an optional order byte (the client's Sort button): 0 as listed, 1 cheapest, 2 dearest (per unit), 3 rarest,
            // 4 lowest required level, 5 ending soonest
            const uint8_t order = r.left() ? r.u8() : 0;
            for (char& c : name) c = (char)std::tolower((unsigned char)c);
            Writer body;
            uint32_t count = 0, total = 0;
            std::vector<OfflineSaveData::Auction> found;
            auto consider = [&](const OfflineSaveData::Auction& a) {
                const ItemTemplate* t = data_->item(a.item);
                if (!t) return;
                // BuildListAuctionItems: a chest search also finds robes (INVTYPE_CHEST 5, INVTYPE_ROBE 20)
                if (invType != 0xFFFFFFFFu && t->inventoryType != invType &&
                    !(invType == 5 && t->inventoryType == 20)) return;
                if (cls != 0xFFFFFFFFu && t->cls != cls) return;
                if (sub != 0xFFFFFFFFu && t->subclass != sub) return;
                if (quality != 0xFFFFFFFFu && t->quality < quality) return;
                if (lmin && t->requiredLevel < lmin) return;
                if (lmax && t->requiredLevel > lmax) return;
                if (usable) {
                    if (world_.canEquip(a.item)) return;   // CanUseItem: level, class, race, skill, proficiency, reputation
                    // a recipe teaching a spell already known is not usable either
                    if (t->cls == 9)
                        if (const ItemStats* is = data_->itemStat(a.item))
                            for (const ItemSpell& sp : is->spells)
                                if (sp.spell)
                                    if (const SpellInfo* si = data_->spellInfo(sp.spell))
                                        for (int j = 0; j < 3; ++j)
                                            if (si->triggerSpell[j] && p && world_.knows(*p, si->triggerSpell[j])) return;
                }
                if (!name.empty()) {
                    // remainders 22 (I4): BuildListAuctionItems searches the name with its random
                    // property's suffix (GetLocalizedNameWithSuffix) - "of the Bear" finds the cloak
                    std::string n = t->name;
                    if (a.ench.prop)
                        if (auto rp = data_->randPropNames.find(a.ench.prop); rp != data_->randPropNames.end())
                            n += " " + rp->second;
                    for (char& c : n) c = (char)std::tolower((unsigned char)c);
                    if (n.find(name) == std::string::npos) return;
                }
                found.push_back(a);
            };
            for (const auto& a : save_.auctions) if (ahMarketOf(a.house) == market && a.leftMs) consider(a);
            for (uint32_t i = 0; i < stock.size(); ++i) if (!AhMarket::taken(save_, market, i)) consider(generated(i));
            if (order >= 1 && order <= 5) {
                auto unit = [](const OfflineSaveData::Auction& a) { return (double)(a.buyout ? a.buyout : std::max(a.bid, a.startBid)) / std::max<uint32_t>(1, a.count); };
                auto tpl = [&](const OfflineSaveData::Auction& a) { return data_->item(a.item); };
                std::stable_sort(found.begin(), found.end(), [&](const OfflineSaveData::Auction& x, const OfflineSaveData::Auction& y) {
                    switch (order) {
                        case 1: return unit(x) < unit(y);
                        case 2: return unit(x) > unit(y);
                        case 3: { const uint32_t qx = tpl(x) ? tpl(x)->quality : 0, qy = tpl(y) ? tpl(y)->quality : 0; return qx != qy ? qx > qy : unit(x) < unit(y); }
                        case 4: { const uint32_t lx = tpl(x) ? tpl(x)->requiredLevel : 0, ly = tpl(y) ? tpl(y)->requiredLevel : 0; return lx != ly ? lx < ly : unit(x) < unit(y); }
                        default: return x.leftMs < y.leftMs;
                    }
                });
            }
            total = (uint32_t)found.size();
            for (uint32_t i = listFrom; i < total && count < 50; ++i) { writeAuction(body, found[i]); ++count; }
            Writer w;
            w.u32(count);
            w.b.insert(w.b.end(), body.b.begin(), body.b.end());
            w.u32(total);
            send(0x25C, w.b);
            return;
        }
        case 0x259: case 0x264: {   // CMSG_AUCTION_LIST_OWNER_ITEMS / _BIDDER_ITEMS
            Writer body;
            uint32_t count = 0;
            for (const auto& a : save_.auctions) {
                if (ahMarketOf(a.house) != market) continue;
                if (op == 0x259 ? a.owner != me : a.bidder != me) continue;
                if (count < 50) { writeAuction(body, a); ++count; }
            }
            Writer w;
            w.u32(count);
            w.b.insert(w.b.end(), body.b.begin(), body.b.end());
            w.u32(count);
            send(op == 0x259 ? 0x25D : 0x265, w.b);
            return;
        }
        case 0x256: {   // CMSG_AUCTION_SELL_ITEM: u64 item, u32 bid, u32 buyout, u32 minutes
            const uint64_t itemGuid = r.u64();
            const uint32_t bid = r.u32(), buyout = r.u32(), minutes = r.u32();
            if (r.bad) return;
            const uint32_t low = (uint32_t)itemGuid;
            const int index = (low & 0xFFFFF000u) == (0x40000000u | 0x2000u) ? (int)(low & 0xFFFu) : -1;
            const CharacterProfile& pr = world_.playerProfile();
            if (index < 0 || index >= pr.bagCount || !bid || bid > kAhMaxPrice || buyout > kAhMaxPrice || (buyout && buyout < bid)
                || (minutes != 120 && minutes != 480 && minutes != 1440)) { result(0, 0, 4); return; }
            const BagItem bi = pr.bag[index];
            const ItemTemplate* t = data_->item(bi.entry);
            const ItemStats* is = data_->itemStat(bi.entry);
            // (soulbound / quest items; conjured items, ITEM_FLAG_CONJURED)
            if (!t || world_.itemBound(bi.entry, bi.flags) || (is && (is->flags & 0x2u))) { result(0, 0, 4); return; }
            // AuctionHouseMgr::GetAuctionDeposit: the vendor price x count x (time / 2 h) x the house's depositPercent
            // (AuctionHouse.dbc: 5 at the faction houses, 25 at the goblins'; 5 / 20 / 60 % of the vendor price for
            // 2 / 8 / 24 h), no minimum (Auction.Deposit.Min = 0)
            const float pct = auctionDepositPercent(house);
            const uint32_t deposit = (uint32_t)std::min<double>((double)t->sellPrice * (bi.count ? bi.count : 1) * (minutes / 120) * pct / 100.0, kAhMaxPrice);
            if (p->money < deposit) { result(0, 0, 3); return; }
            const uint8_t before = pr.bagCount;
            world_.takeBagItem(index);
            p->money -= deposit;
            world_.playerProfileMutable().money = p->money;
            OfflineSaveData::Auction a;
            a.id = save_.nextAuctionId++;
            a.house = (uint8_t)house; a.item = bi.entry; a.count = bi.count ? bi.count : 1; a.startBid = bid; a.buyout = buyout;
            a.deposit = deposit; a.leftMs = minutes * 60000u; a.owner = me; a.durLost = bi.durLost;
            a.crafted = craftedOf(bi);   // (section 5: the listed units' provenance goes with them, and back on a return)
            a.ench = bi.ench;   // parity audit I4/I9: listing strips nothing - suffix and temporary
                                // enchant alike ride with the item (upstream the item row keeps its
                                // enchantments; the temp duration only ticks in a player's bags, so
                                // it is frozen while listed and returns on cancel/expiry/sale)
            save_.auctions.push_back(a);   // (no sale is evaluated now: only at the market's scheduled refreshes)
            resendBag(before);
            sendSelfFields();
            result(a.id, 0, 0);
            saveSoon_ = true;
            return;
        }
        case 0x25A: {   // CMSG_AUCTION_PLACE_BID: u32 id, u32 price
            const uint32_t id = r.u32(), price = r.u32();
            if (r.bad) return;
            OfflineSaveData::Auction* a = nullptr;
            for (auto& x : save_.auctions) if (x.id == id) a = &x;
            if (!a && ahIsGeneratedId(id)) {   // a generated listing: bought out now, or bid on (it settles at the refresh)
                const uint32_t mk = (id >> 24) & 0x7u, gen = (id >> 12) & 0xFFFu, i = id & 0xFFFu;
                if (mk != market || gen != (generation & 0xFFFu) || i >= stock.size() || AhMarket::taken(save_, market, i)) { result(id, 2, 4); return; }
                OfflineSaveData::Auction g = generated(i);
                const bool buyoutNow = g.buyout && price >= g.buyout;
                const uint32_t pay = buyoutNow ? g.buyout : price;
                if (pay < g.startBid) { result(id, 2, 7); return; }
                if (p->money < pay) { result(id, 2, 3); return; }
                p->money -= pay;
                world_.playerProfileMutable().money = p->money;
                save_.ahMarkets[market].taken.push_back((uint16_t)i);
                if (buyoutNow) auctionMail(me - 1, g.house, g.item, g.count, 0, 1, 0, 0, g.ench);   // AUCTION_WON (bought from the market: never crafted, its property kept)
                else { g.bid = pay; g.bidder = me; save_.auctions.push_back(g); }
                sendSelfFields();
                result(id, 2, 0, 0);
                saveSoon_ = true;
                return;
            }
            if (!a || !a->leftMs) { result(id, 2, 4); return; }
            if (a->owner == me) { result(id, 2, 10); return; }
            if (a->bid && price < a->bid + outBidOf(a->bid)) { result(id, 2, 7); return; }
            if (!a->bid && price < a->startBid) { result(id, 2, 7); return; }
            const uint32_t pay = a->bidder == me ? price - a->bid : price;   // (raising one's own bid)
            if (p->money < pay) { result(id, 2, 3); return; }
            p->money -= pay;
            world_.playerProfileMutable().money = p->money;
            if (a->bidder && a->bidder != me && a->bidder != 0xFF) auctionMail((uint8_t)(a->bidder - 1), a->house, 0, 0, a->bid, 0);   // (outbid: the money back)
            a->bid = price;
            a->bidder = me;
            if (a->buyout && price >= a->buyout) {   // a buyout: won now
                ahMarket_.finish(save_, *a);
                save_.auctions.erase(std::remove_if(save_.auctions.begin(), save_.auctions.end(), [&](const OfflineSaveData::Auction& x) { return x.id == id; }), save_.auctions.end());
            }
            sendSelfFields();
            result(id, 2, 0, 0);
            saveSoon_ = true;
            return;
        }
        case 0x257: {   // CMSG_AUCTION_REMOVE_ITEM: u32 id - one's own auction, its item back (a bid on it: refunded, a cut kept)
            const uint32_t id = r.u32();
            if (r.bad) return;
            for (size_t i = 0; i < save_.auctions.size(); ++i) {
                OfflineSaveData::Auction& a = save_.auctions[i];
                if (a.id != id || a.owner != me) continue;
                if (a.bid) {
                    const uint32_t cut = ahAuctionCut(a.house, a.bid);
                    if (p->money < cut) { result(id, 1, 3); return; }
                    p->money -= cut;
                    world_.playerProfileMutable().money = p->money;
                    if (a.bidder && a.bidder != 0xFF) auctionMail((uint8_t)(a.bidder - 1), a.house, 0, 0, a.bid, 4);
                }
                auctionMail(me - 1, a.house, a.item, a.count, 0, 4, a.durLost, a.crafted, a.ench);   // AUCTION_CANCELED (the deposit is kept, the suffix returns)
                save_.auctions.erase(save_.auctions.begin() + (long)i);
                sendSelfFields();
                result(id, 1, 0);
                saveSoon_ = true;
                return;
            }
            result(id, 1, 4);
            return;
        }
        default: break;
    }
    (void)nowMs;
}

// every few seconds of play: the auctions' time runs (active play only), then the market's refresh timer
void OfflineSession::auctionTick(uint32_t elapsedMs) {
    ahMarket_.tick(data_, save_, elapsedMs, g_realm.auctionBot, auctionRefreshIntervalMs());
    if (ahMarket_.changed) { saveSoon_ = true; ahMarket_.changed = false; }
}

}  // namespace offline
}  // namespace w3n
