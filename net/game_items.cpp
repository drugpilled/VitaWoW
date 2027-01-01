// game_items.cpp — items of GameSession (stage 5.10): item queries, the character's inventory from its
// update fields, the loot window, use / equip / unequip / destroy, item push results and inventory errors.
//
// Layouts from vMaNGOS (1.12.1): WorldSession::HandleItemQuerySingleOpcode (static item data, 10 stats,
// 5 damages, 5 spells), WorldPackets::Item (AutoEquipItem, AutoStoreBagItem, DestroyItem,
// InventoryChangeFailure, ItemPushResult), WorldPackets::Spell::UseItem, WorldPackets::Loot (LootResponse,
// LootRemoved, LootMoneyNotify). Field indices from UpdateFields_1_12_1.h (see objects.hpp).
#include <algorithm>
#include <cstdio>
#include <cstring>

#include "game.hpp"
#include "text.hpp"

namespace w3n {

namespace {
enum : uint16_t {
    CMSG_ITEM_QUERY_SINGLE = 0x056, SMSG_ITEM_QUERY_SINGLE_RESPONSE = 0x058, CMSG_USE_ITEM = 0x0AB, CMSG_OPEN_ITEM = 0x0AC,
    SMSG_ITEM_ENCHANT_TIME_UPDATE = 0x1EB,
    CMSG_AUTOSTORE_LOOT_ITEM = 0x108, CMSG_AUTOEQUIP_ITEM = 0x10A, CMSG_AUTOSTORE_BAG_ITEM = 0x10B,
    CMSG_DESTROYITEM = 0x111, SMSG_INVENTORY_CHANGE_FAILURE = 0x112,
    CMSG_LOOT = 0x15D, CMSG_LOOT_MONEY = 0x15E, CMSG_LOOT_RELEASE = 0x15F, SMSG_LOOT_RESPONSE = 0x160,
    SMSG_LOOT_RELEASE_RESPONSE = 0x161, SMSG_LOOT_REMOVED = 0x162, SMSG_LOOT_MONEY_NOTIFY = 0x163,
    SMSG_LOOT_CLEAR_MONEY = 0x165, SMSG_ITEM_PUSH_RESULT = 0x166,
    // 6.88: group loot rolls
    SMSG_LOOT_ALL_PASSED = 0x29E, SMSG_LOOT_ROLL_WON = 0x29F, CMSG_LOOT_ROLL = 0x2A0, SMSG_LOOT_START_ROLL = 0x2A1, SMSG_LOOT_ROLL = 0x2A2,
};
constexpr uint16_t kCmsgQuestgiverQueryQuest = 0x186;   // 7.07: a quest-starting item (game_quests.cpp has the rest of the quest opcodes)
constexpr uint16_t TARGET_FLAG_UNIT_ = 0x0002, TARGET_FLAG_OBJECT_ = 0x0800;   // SpellCastTargets masks
constexpr uint32_t kQueryBatch = 8;   // item queries per update(): the answers are ~250 bytes each

const char* lootErrorText(uint8_t e) {
    switch (e) {
        case 0: return "You don't have permission to loot that corpse.";
        case 4: return "You are too far away to loot that corpse.";
        case 5: return "You must be facing the corpse to loot it.";
        case 6: return "Someone is already looting that corpse.";
        case 8: return "You need to be standing up to loot something!";
        case 9: return "You can't loot anything while stunned!";
        case 15: return "Your target has already had its pockets picked.";
        case 16: return "You can't do that while shapeshifted.";
        default: return "You cannot loot that.";
    }
}
}  // namespace

static std::string enchantTimeText(int32_t ms) {   // 7.16: "9m 59s", "1h 2m", "45s"
    if (ms < 0) ms = 0;
    const int32_t s = (ms + 999) / 1000;
    if (s >= 3600) return std::to_string(s / 3600) + "h " + std::to_string(s / 60 % 60) + "m";
    if (s >= 60) return std::to_string(s / 60) + "m " + std::to_string(s % 60) + "s";
    return std::to_string(s) + "s";
}

std::string moneyText(uint32_t copper) {
    char b[48];
    const unsigned c = (unsigned)copper;   // uint32_t is unsigned long on devkitARM
    if (c >= 10000) snprintf(b, sizeof b, "%ug %us %uc", c / 10000, c / 100 % 100, c % 100);
    else if (c >= 100) snprintf(b, sizeof b, "%us %uc", c / 100, c % 100);
    else snprintf(b, sizeof b, "%uc", c);
    return b;
}

const char* itemQualityName(uint32_t q) {
    static const char* n[] = {"Poor", "Common", "Uncommon", "Rare", "Epic", "Legendary", "Artifact"};
    return q < 7 ? n[q] : "?";
}

const char* inventoryTypeName(uint32_t t) {
    static const char* n[] = {"", "Head", "Neck", "Shoulder", "Shirt", "Chest", "Waist", "Legs", "Feet", "Wrist",
                              "Hands", "Finger", "Trinket", "One-Hand", "Off Hand", "Ranged", "Back", "Two-Hand",
                              "Bag", "Tabard", "Chest", "Main Hand", "Off Hand", "Held In Off-hand", "Ammo",
                              "Thrown", "Ranged", "Quiver", "Relic"};
    return t < sizeof n / sizeof *n ? n[t] : "?";
}

const char* equipSlotName(uint8_t s) {
    static const char* n[] = {"Head", "Neck", "Shoulder", "Shirt", "Chest", "Waist", "Legs", "Feet", "Wrist", "Hands",
                              "Finger", "Finger", "Trinket", "Trinket", "Back", "Main Hand", "Off Hand", "Ranged",
                              "Tabard"};
    return s < 19 ? n[s] : s < kSlotBackpackFirst ? "Bag" : "Backpack";
}

const char* itemSubclassName(uint32_t cls, uint32_t sub) {
    if (cls == 2) {   // weapons
        static const char* n[] = {"Axe", "Axe", "Bow", "Gun", "Mace", "Mace", "Polearm", "Sword", "Sword", "", "Staff", "",
                                  "", "Fist Weapon", "", "Dagger", "Thrown", "Spear", "Crossbow", "Wand", "Fishing Pole"};
        return sub < sizeof n / sizeof *n ? n[sub] : "";
    }
    if (cls == 4) {   // armor
        static const char* n[] = {"", "Cloth", "Leather", "Mail", "Plate", "Buckler", "Shield", "Libram", "Idol", "Totem"};
        return sub < sizeof n / sizeof *n ? n[sub] : "";
    }
    return "";
}

bool GameSession::loadTooltipItemSets(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    tooltipItemSets.clear();
    bankSlotPrices.clear(); stableSlotPrices.clear(); durCosts.clear(); durQuality.clear();
    char line[4096];
    while (fgets(line, sizeof line, f)) {
        if (line[1] != '\t') continue;
        if (line[0] == 'K' || line[0] == 'D' || line[0] == 'Q' ||
            (line[0] == 'T' && std::count(line, line + std::strlen(line), '\t') == 2)) {
            // Prices: K/T slot cost (bank/stable; a set's T line has many more
            // fields), D level m0..m28 and Q id mod (repair costs).
            char* p = line + 2;
            auto num = [&p]() -> uint32_t {
                char* end = p;
                unsigned long v = std::strtoul(p, &end, 10);
                p = end;
                if (*p == '\t') ++p;
                return (uint32_t)v;
            };
            const uint32_t id = num();
            if (!id) continue;
            if (line[0] == 'K') bankSlotPrices[id] = num();
            else if (line[0] == 'T') stableSlotPrices[id] = num();
            else if (line[0] == 'Q') durQuality[id] = std::strtof(p, nullptr);
            else {
                auto& m = durCosts[id];
                for (auto& v : m) v = num();
            }
            continue;
        }
        if (line[0] != 'S' && line[0] != 'T') continue;
        char* p = line + 2;
        auto number = [&p]() -> uint32_t {
            char* end = p;
            unsigned long v = std::strtoul(p, &end, 10);
            p = end;
            if (*p == '\t') ++p;
            return (uint32_t)v;
        };
        uint32_t id = number();
        if (!id) continue;
        auto& set = tooltipItemSets[id];
        if (line[0] == 'S') {
            for (auto& v : set.spells) v = number();
            for (auto& v : set.thresholds) v = number();
            set.skill = number(); set.skillRank = number();
        } else {
            for (auto& v : set.members) v = number();
            set.name = p;
            while (!set.name.empty() && (set.name.back() == '\n' || set.name.back() == '\r')) set.name.pop_back();
        }
    }
    fclose(f);
    return true;
}

uint32_t GameSession::bankBagSlotPrice() const {
    const auto it = bankSlotPrices.find((uint32_t)bankBagSlots() + 1);
    return it == bankSlotPrices.end() ? 0 : it->second;
}

uint32_t GameSession::stableSlotPrice() const {
    // No table row, no price shown (like the bank's): a made-up fallback could
    // name less than this server charges.
    const auto it = stableSlotPrices.find((uint32_t)stable.slots + 1);
    return it == stableSlotPrices.end() ? 0 : it->second;
}

// What Repair (worn + bags) will charge, by the same tables and rounding the
// offline world uses (repairItem: each item separately, at least a copper).
// A reputation discount can only lower it, so the label says "up to".
int64_t GameSession::repairAllCost() const {
    int64_t total = 0;
    for (const InvItem& it : inventory()) {
        if (!it.entry || it.isBagSlot()) continue;
        const ItemInfo* info = itemInfoIfKnown(it.entry);
        const uint32_t maximum = it.maxDurability ? it.maxDurability : info ? info->maxDurability : 0;
        if (!maximum || it.durability >= maximum) continue;
        if (!info || info->missing) return -1;
        const auto dc = durCosts.find(info->itemLevel);
        const auto dq = durQuality.find((info->quality + 1) * 2);
        if (dc == durCosts.end() || dq == durQuality.end()) return -1;
        uint32_t id = 0;
        if (info->cls == 2) id = info->subclass;
        else if (info->cls == 4) id = info->subclass + 21;
        if (id >= 29) return -1;
        const uint32_t cost = (uint32_t)((maximum - it.durability) * dc->second[id] * (double)dq->second);
        total += std::max<uint32_t>(1, cost);
    }
    return total;
}

std::vector<std::string> GameSession::itemSetTooltip(const ItemInfo& info) {
    std::vector<std::string> out;
    if (!info.itemSet) return out;
    auto found = tooltipItemSets.find(info.itemSet);
    if (found == tooltipItemSets.end()) return out;
    const auto& set = found->second;
    const auto gear = inventory();
    unsigned worn = 0, total = 0;
    for (uint32_t member : set.members) if (member) ++total;
    for (const auto& item : gear) {
        if (!item.equipped() || !item.entry) continue;
        const auto* known = itemInfo(item.entry);
        if ((known && known->itemSet == info.itemSet) ||
            std::find(set.members.begin(), set.members.end(), item.entry) != set.members.end()) ++worn;
    }
    out.push_back("Set: " + (set.name.empty() ? std::to_string(info.itemSet) : set.name) +
                  " (" + std::to_string(worn) + (total ? "/" + std::to_string(total) : "") + ")");
    for (uint32_t member : set.members) {
        if (!member) continue;
        bool equipped = false;
        for (const auto& item : gear) if (item.equipped() && item.entry == member) equipped = true;
        out.push_back(std::string(equipped ? "[+] " : "[-] ") + itemName(member));
    }
    bool skillOk = !set.skill;
    if (set.skill) for (const auto& skill : playerSkills())
        if (skill.id == set.skill) skillOk = (int)skill.value + skill.tempBonus + skill.permBonus >= (int)set.skillRank;
    for (size_t k = 0; k < set.spells.size(); ++k) {
        if (!set.spells[k] || !set.thresholds[k]) continue;
        auto what = spellDesc.text(set.spells[k]);
        if (what.empty()) what = spellNames.name(set.spells[k]);
        out.push_back(std::string(worn >= set.thresholds[k] && skillOk ? "[+] " : "[-] ") +
                      "(" + std::to_string(set.thresholds[k]) + ") Set: " + what);
    }
    return out;
}

std::vector<std::string> itemTooltip(const ItemInfo& i, const InvItem* it, const SpellNames& spells, const SpellDescTable* desc) {
    std::vector<std::string> out;
    char b[96];
    out.push_back(i.name.empty() ? "Item " + std::to_string(i.entry) : i.name);
    if (it && it->randomProp) {   // "Cloak of the Eagle"
        const std::string suffix = spells.randPropName(it->randomProp);
        if (!suffix.empty()) out.back() += " " + suffix;
    }
    if (i.missing) { out.push_back("(the server does not know this item)"); return out; }
    static const char* bind[] = {"", "Binds when picked up", "Binds when equipped", "Binds when used", "Quest Item"};
    if (i.bonding >= 1 && i.bonding <= 4) out.push_back(bind[i.bonding]);
    if (i.maxCount == 1) out.push_back("Unique");
    if (i.startQuest) out.push_back("This Item Begins a Quest");
    if (i.openable()) out.push_back(i.lockId ? "Locked" : "Right Click to Open");
    if (i.readable() && !i.openable()) out.push_back("<Right Click to Read>");
    std::string slot = i.inventoryType ? inventoryTypeName(i.inventoryType) : "";
    std::string type = itemSubclassName(i.cls, i.subclass);
    if (i.containerSlots && i.inventoryType == 18) { slot = std::to_string(i.containerSlots) + " Slot Bag"; type.clear(); }
    if (!slot.empty() || !type.empty()) out.push_back(slot + (slot.empty() || type.empty() ? "" : "  ") + type);
    if (i.dmgMax > 0) {
        snprintf(b, sizeof b, "%d - %d Damage  Speed %.2f", (int)i.dmgMin, (int)i.dmgMax, i.delayMs / 1000.0);
        out.push_back(b);
        if (i.delayMs) {
            snprintf(b, sizeof b, "(%.1f damage per second)", (i.dmgMin + i.dmgMax) / 2.0 / (i.delayMs / 1000.0));
            out.push_back(b);
        }
    }
    if (i.armor) out.push_back(std::to_string(i.armor) + " Armor");
    static const char* stat[] = {"Mana", "Health", "", "Agility", "Strength", "Intellect", "Spirit", "Stamina"};
    for (int k = 0; k < 10; ++k) {
        if (!i.statValue[k] || i.statType[k] < 0 || i.statType[k] > 7 || !stat[i.statType[k]][0]) continue;
        snprintf(b, sizeof b, "%+d %s", (int)i.statValue[k], stat[i.statType[k]]);
        out.push_back(b);
    }
    static const char* res[] = {"Holy", "Fire", "Nature", "Frost", "Shadow", "Arcane"};
    for (int k = 0; k < 6; ++k)
        if (i.resist[k]) {
            snprintf(b, sizeof b, "%+d %s Resistance", (int)i.resist[k], res[k]);
            out.push_back(b);
        }
    if (i.maxDurability) {
        unsigned cur = it && it->maxDurability ? (unsigned)it->durability : (unsigned)i.maxDurability;
        snprintf(b, sizeof b, "Durability %u / %u", cur, (unsigned)i.maxDurability);
        out.push_back(b);
    }
    // 7.16: applied enchantments and their time left (a lure on the fishing pole, an oil on a weapon)
    if (it)
        for (int k = 0; k < (int)UF::ITEM_FIELD_ENCHANTMENT_COUNT; ++k) {
            const ItemEnchantView& e = it->enchant[k];
            if (!e.id) continue;
            std::string nm = spells.enchantName(e.id);
            if (k >= 2 && k <= 4) {   // a random property's enchants: just their text ("+4 Strength")
                if (!nm.empty()) out.push_back(nm);
                continue;
            }
            if (nm.empty()) nm = "Enchant " + std::to_string(e.id);
            std::string line = "Enchant: " + nm;
            std::string extra;
            if (e.charges) extra = std::to_string(e.charges) + (e.charges == 1 ? " charge" : " charges");
            if (e.leftMs > 0) extra += (extra.empty() ? "" : ", ") + enchantTimeText(e.leftMs) + " left";
            if (!extra.empty()) line += " (" + extra + ")";
            out.push_back(line);
        }
    if (i.requiredLevel > 1) out.push_back("Requires Level " + std::to_string(i.requiredLevel));
    for (int k = 0; k < 5; ++k) {
        if (!i.spellId[k]) continue;
        const char* how = i.spellTrigger[k] == 0 ? "Use: " : i.spellTrigger[k] == 1 ? "Equip: " : i.spellTrigger[k] == 2 ? "Chance on hit: " : "";
        if (!how[0]) continue;
        std::string what = desc ? desc->text(i.spellId[k]) : std::string();
        out.push_back(how + (what.empty() ? spells.name(i.spellId[k]) : what));
    }
    if (it && it->spellCharges > 0)   // ITEM_FIELD_SPELL_CHARGES: the charges this one has left
        out.push_back(std::to_string(it->spellCharges) + (it->spellCharges == 1 ? " Charge" : " Charges"));
    if (!i.description.empty()) out.push_back("\"" + i.description + "\"");
    if (i.sellPrice) out.push_back("Sell price: " + moneyText(i.sellPrice * (it && it->count > 1 ? it->count : 1)));
    else out.push_back("No sell price");
    return out;
}

bool ItemInfo::usable() const {
    if (startQuest) return true;           // "This item begins a quest": using it shows the quest (stage 5.15)
    for (int i = 0; i < 5; ++i)
        if (spellId[i] && spellTrigger[i] == 0) return true;   // ITEM_SPELLTRIGGER_ON_USE
    return false;
}

// ------------------------------------------------------------------ item cache
const ItemInfo* GameSession::itemInfoIfKnown(uint32_t entry) const {
    auto it = items_.find(entry);
    return it == items_.end() ? nullptr : &it->second;
}

const ItemInfo* GameSession::itemInfo(uint32_t entry) {
    if (!entry) return nullptr;
    if (const ItemInfo* i = itemInfoIfKnown(entry)) return i;
    if (!itemAsked_.count(entry)) itemWanted_.insert(entry);
    return nullptr;
}

std::string GameSession::itemName(const InvItem& it) { return itemNameProp(it.entry, it.randomProp); }

std::string GameSession::itemNameProp(uint32_t entry, uint32_t prop) {
    std::string n = itemName(entry);
    if (prop) { const std::string suf = spellNames.randPropName(prop); if (!suf.empty()) n += " " + suf; }
    return n;
}

std::string GameSession::itemName(uint32_t entry) {
    const ItemInfo* i = itemInfo(entry);
    if (i && !i->name.empty()) return i->name;
    return "Item " + std::to_string(entry);
}

void GameSession::sendItemQueries(uint32_t nowMs) {
    // Items that appeared in the object table (our bags) are asked for too, so the bag page has names at once.
    uint32_t sent = 0;
    for (auto it = itemWanted_.begin(); it != itemWanted_.end() && sent < kQueryBatch;) {
        uint32_t e = *it;
        it = itemWanted_.erase(it);
        if (items_.count(e) || !itemAsked_.insert(e).second) continue;
        Writer w;
        w.u32(e);
        w.u64(0);
        send(CMSG_ITEM_QUERY_SINGLE, w.b, nowMs);
        ++itemQueries;
        ++sent;
    }
}

// ------------------------------------------------------------------ inventory
uint32_t GameSession::money() const {
    const WorldObject* me = selfObject();
    return me ? me->field(UF::PLAYER_FIELD_COINAGE) : 0;
}

std::vector<InvItem> GameSession::inventory() const {
    std::vector<InvItem> out;
    const WorldObject* me = selfObject();
    if (!me) return out;
    auto guidAt = [](const WorldObject& o, uint32_t field) {
        return (uint64_t)o.field((uint16_t)field) | ((uint64_t)o.field((uint16_t)(field + 1)) << 32);
    };
    auto add = [&](uint8_t bag, uint8_t slot, uint64_t g) {
        if (!g) return;
        InvItem it;
        it.bag = bag;
        it.slot = slot;
        it.guid = g;
        if (const WorldObject* o = objects.find(g)) {
            it.entry = o->entry();
            it.count = o->field(UF::ITEM_FIELD_STACK_COUNT);
            if (!it.count) it.count = 1;
            it.durability = o->field(UF::ITEM_FIELD_DURABILITY);
            it.maxDurability = o->field(UF::ITEM_FIELD_MAXDURABILITY);
            it.randomProp = o->field(UF::ITEM_FIELD_RANDOM_PROPERTIES_ID);
            it.spellCharges = 0;   // ITEM_FIELD_SPELL_CHARGES + slot: the charged slot's own counter (r14)
            for (int k = 0; k < 5 && !it.spellCharges; ++k)
                it.spellCharges = (int32_t)o->field((uint16_t)(UF::ITEM_FIELD_SPELL_CHARGES + k));
            // 7.16: item enchantments (a lure on the pole, an oil on a weapon): id, time left, charges
            for (int k = 0; k < (int)UF::ITEM_FIELD_ENCHANTMENT_COUNT; ++k) {
                const uint16_t base = (uint16_t)(UF::ITEM_FIELD_ENCHANTMENT + UF::ITEM_FIELD_ENCHANTMENT_STRIDE * k);
                const uint32_t id = o->field(base);
                if (!id) continue;
                const uint32_t fieldMs = o->field((uint16_t)(base + 1));
                bool liveTimer = false;
                const int32_t left = enchantLeftMs(o->guid, (uint8_t)k, id, fieldMs, &liveTimer);
                if (fieldMs && left <= 0) continue;   // the timer has run out (the server clears it soon)
                it.enchant[k].id = id;
                it.enchant[k].leftMs = left;
                it.enchant[k].charges = o->field((uint16_t)(base + 2));
                it.enchant[k].liveTimer = liveTimer;
            }
        }
        out.push_back(it);
    };
    for (uint8_t s = 0; s < kSlotBackpackEnd; ++s) add(kBagSelf, s, guidAt(*me, UF::PLAYER_FIELD_INV_SLOT_HEAD + 2u * s));
    for (uint8_t b = kSlotBagFirst; b < kSlotBackpackFirst; ++b) {
        const WorldObject* bag = objects.find(guidAt(*me, UF::PLAYER_FIELD_INV_SLOT_HEAD + 2u * b));
        if (!bag || bag->type != ObjType::Container) continue;
        uint32_t n = std::min<uint32_t>(bag->field(UF::CONTAINER_FIELD_NUM_SLOTS), 36);
        for (uint32_t i = 0; i < n; ++i) add(b, (uint8_t)i, guidAt(*bag, UF::CONTAINER_FIELD_SLOT_1 + 2u * i));
    }
    return out;
}

// 7.16: time left on an enchantment. The item field is the value at apply / login time; SMSG_ITEM_ENCHANT_TIME_UPDATE
// carries what the server has left, and from then on the card counts down by itself.
int32_t GameSession::enchantLeftMs(uint64_t item, uint8_t slot, uint32_t id, uint32_t fieldMs, bool* liveTimer) const {
    for (const ItemEnchantTimer& t : itemEnchantTimers_)
        if (t.item == item && t.slot == slot && (!t.id || t.id == id)) {
            if (liveTimer) *liveTimer = true;
            return t.endMs > now_ ? (int32_t)(t.endMs - now_) : 0;
        }
    return fieldMs <= 0x7FFFFFFFu ? (int32_t)fieldMs : 0;
}

// WoWVita (#152 follow-up): the applying spell for a temporary enchant's HUD icon, by enchant name family
// (SpellItemEnchantment names: "Rockbiter Weapon", "Instant Poison", ...). 0 = no spell icon known.
static uint32_t tempEnchantIconSpell(const std::string& name) {
    static const struct { const char* family; uint32_t spell; } kFamilies[] = {
        {"Rockbiter", 8017}, {"Flametongue", 8024}, {"Frostbrand", 8033}, {"Windfury", 8232},
        {"Instant Poison", 8680}, {"Deadly Poison", 2823}, {"Crippling Poison", 3408},
        {"Mind-numbing Poison", 5761}, {"Wound Poison", 13218},
    };
    for (const auto& f : kFamilies)
        if (name.rfind(f.family, 0) == 0) return f.spell;
    return 0;
}

std::vector<GameSession::TempEnchantView> GameSession::tempEnchants(uint32_t nowMs) const {
    std::vector<TempEnchantView> out;
    for (const InvItem& it : inventory()) {
        if (!it.equipped() || it.slot < 15 || it.slot > 17) continue;   // main hand, off hand, ranged
        // The temporary slot is 1; some servers put a timed lure in slot 0, so a timed slot 0 counts too.
        const ItemEnchantView* e = it.enchant[1].id ? &it.enchant[1]
                                 : (it.enchant[0].id && it.enchant[0].leftMs > 0) ? &it.enchant[0] : nullptr;
        if (!e) continue;
        TempEnchantView v;
        v.equipSlot = it.slot;
        v.enchantId = e->id;
        v.itemEntry = it.entry;
        v.charges = e->charges;
        v.name = spellNames.enchantName(e->id);
        if (v.name.empty()) v.name = "Enchant " + std::to_string(e->id);
        v.iconSpell = tempEnchantIconSpell(v.name);
        // Count down locally: anchor the end time at first sight (or when a snapshot jumps, e.g. re-applied),
        // since the item field is the value at apply/login and offline resends only on change. Online, the
        // SMSG_ITEM_ENCHANT_TIME_UPDATE timer already makes leftMs true; the anchor then just agrees with it.
        const uint64_t key = it.guid ^ ((uint64_t)e->id << 1) ^ it.slot;
        int32_t left = e->leftMs;
        if (left > 0) {
            TempEnchantAnchor& a = tempEnchantEnd_[key];
            const int32_t anchored = a.endMs > nowMs ? (int32_t)(a.endMs - nowMs) : 0;
            if (!e->liveTimer && a.snapshotMs == left && anchored > 0) {
                left = anchored;   // unchanged snapshot (offline): count down from the anchor
            } else {
                // First sight, a re-apply, or a live server timer (online): trust the snapshot.
                a.endMs = nowMs + (uint32_t)left;
                a.snapshotMs = left;
            }
            if (left > a.totalMs) a.totalMs = left;
            v.totalMs = a.totalMs;
            if (left <= 0) continue;   // ran out; the field clears soon
        }
        v.leftMs = left;
        out.push_back(v);
    }
    std::sort(out.begin(), out.end(), [](const TempEnchantView& a, const TempEnchantView& b) { return a.equipSlot < b.equipSlot; });
    return out;
}

// WoWVita (#193): a shaman imbue's stats ride on a hidden passive aura ("Rockbiter Weapon (Passive)"), which
// some servers put in the aura slots and some do not - rank 1 showed in the windows only through that leak,
// rank 2 not at all. The enchantment itself is the thing to list; its passive aura is not a second effect.
bool GameSession::weaponEnchantAura(uint32_t spell, const std::vector<TempEnchantView>& enchants) const {
    if (!spell || enchants.empty()) return false;
    for (const TempEnchantView& e : enchants)
        if (e.iconSpell && spell == e.iconSpell) return true;   // the applying spell itself, sent as an aura
    // By spell ID where the IDs are known (every rank of the four shaman imbues, plus the passive
    // counterpart the test data names): a localised spells.txt renames these, so the name check
    // below cannot be the only route. The converted data carries no enchant -> passive-spell link
    // and not every passive rank's ID is known here, so an unknown ID still falls back to the
    // English "(Passive)" suffix further down.
    static const uint32_t kImbueSpells[] = {
        8017, 8018, 8019, 10399, 16314, 16315, 16316,   // Rockbiter Weapon, ranks 1-7
        8024, 8027, 8030, 16339, 16340, 16341,          // Flametongue Weapon, ranks 1-6
        8033, 8038, 10456, 16355, 16356,                // Frostbrand Weapon, ranks 1-5
        8232, 8235, 10486,                              // Windfury Weapon, ranks 1-3
        10400,                                          // Rockbiter Weapon (Passive)
    };
    for (uint32_t id : kImbueSpells)
        if (spell == id) return true;   // an imbue aura while a weapon enchantment is worn: the tile already shows it
    const std::string name = spellNames.name(spell);
    static const std::string kPassive = " (Passive)";
    if (name.size() <= kPassive.size() || name.compare(name.size() - kPassive.size(), kPassive.size(), kPassive) != 0)
        return false;
    std::string family = name.substr(0, name.size() - kPassive.size());
    static const std::string kWeapon = " Weapon";
    if (family.size() > kWeapon.size() && family.compare(family.size() - kWeapon.size(), kWeapon.size(), kWeapon) == 0)
        family.resize(family.size() - kWeapon.size());          // "Rockbiter Weapon" -> "Rockbiter"
    for (const TempEnchantView& e : enchants)
        if (e.name == family || e.name.rfind(family + " ", 0) == 0) return true;   // "Rockbiter 2", "Rockbiter Weapon"
    return false;
}

std::vector<GameSession::EffectView> GameSession::selfEffects(uint32_t nowMs) const {
    std::vector<EffectView> out;
    const std::vector<TempEnchantView> enchants = tempEnchants(nowMs);
    for (const TempEnchantView& e : enchants) {
        EffectView v;
        v.weaponEnchant = true;
        v.spell = e.iconSpell;
        v.name = e.name;
        v.leftMs = e.leftMs > 0 ? (uint32_t)e.leftMs : 0;
        v.equipSlot = e.equipSlot;
        v.charges = e.charges;
        out.push_back(v);
    }
    if (const WorldObject* me = selfObject())
        for (const AuraView& a : auras(*me, nowMs)) {
            if (weaponEnchantAura(a.spell, enchants)) continue;
            EffectView v;
            v.spell = a.spell;
            v.name = spellNames.name(a.spell);
            v.leftMs = a.leftMs;
            v.debuff = a.debuff;
            v.cancelable = a.cancelable;
            v.stacks = a.stacks;
            out.push_back(v);
        }
    return out;
}

bool GameSession::refreshItem(InvItem& it) const {
    if (!it.guid) return false;
    for (const InvItem& cur : inventory())
        if (cur.guid == it.guid) { it = cur; return true; }
    return false;
}

uint32_t GameSession::freeBagSlots() const {
    const WorldObject* me = selfObject();
    if (!me) return 0;
    uint32_t used = 0, total = kSlotBackpackEnd - kSlotBackpackFirst;
    for (const InvItem& it : inventory()) {
        if (it.bag == kBagSelf && it.slot >= kSlotBackpackFirst) ++used;
        else if (it.bag != kBagSelf) ++used;
        else if (it.isBagSlot())
            if (const WorldObject* b = objects.find(it.guid)) total += std::min<uint32_t>(b->field(UF::CONTAINER_FIELD_NUM_SLOTS), 36);
    }
    return total > used ? total - used : 0;
}

// The item's first on-use spell (trigger 0) and its index among the item's five spells; 0 when unknown.
static uint32_t itemUseSpell(const ItemInfo* i, uint8_t* index) {
    *index = 0;
    if (!i) return 0;
    for (int k = 0; k < 5; ++k)
        if (i->spellId[k] && i->spellTrigger[k] == 0) { *index = (uint8_t)k; return i->spellId[k]; }
    return 0;
}

// An item whose on-use spell wants a target (quest items used on a creature or an object: Foreman's Blackjack on a peon,
// a vial at a corpse ...): the spell, else 0 (food, potions, the hearthstone, ground spells use no explicit target).
uint32_t GameSession::itemTargetSpell(uint32_t entry) const {
    uint8_t idx;
    const uint32_t sp = itemUseSpell(itemInfoIfKnown(entry), &idx);
    // 7.16: an item-on-item spell (a lure, a weapon oil) names an item, not a unit / object
    if (!sp || spellNames.itemTarget(sp) || !spellNames.selfCastCount() || spellNames.selfCast(sp) || spellNames.ground(sp)) return 0;
    return sp;
}

// 7.16: the first on-use spell of an item that the game casts on another item (Spell.dbc Targets 0x10; spells.txt "@item").
uint32_t GameSession::itemOnItemSpell(uint32_t entry) const {
    const ItemInfo* i = itemInfoIfKnown(entry);
    if (!i) return 0;
    for (int k = 0; k < 5; ++k)
        if (i->spellId[k] && i->spellTrigger[k] == 0 && spellNames.itemTarget(i->spellId[k])) return i->spellId[k];
    return 0;
}

// Which inventory items an item-on-item spell may go on. Unknown item data is not a reason to hide a worn item: the
// server checks the requirements itself (and answers with its own message). Bag items need their data - without it there
// is no class / subclass / slot to test. Bags and ammunition are never targets (they are not what a lure / oil goes on).
static bool fitsOnItem(const SpellNames::ItemTarget& fit, const ItemInfo* info, const InvItem& it) {
    if (fit.mainHand && !(it.equipped() && it.slot == 15)) return false;   // the server takes only the main hand
    if (!info) return it.equipped();
    if (!info->equippable() || info->inventoryType == 18 || info->inventoryType == 24) return false;
    return fit.fits(info->cls, info->subclass, info->inventoryType);
}

std::vector<InvItem> GameSession::itemOnItemTargets(const InvItem& source) const {
    std::vector<InvItem> out;
    const uint32_t sp = itemOnItemSpell(source.entry);
    const SpellNames::ItemTarget* fit = sp ? spellNames.itemTarget(sp) : nullptr;
    if (!fit) return out;
    for (const InvItem& it : inventory()) {
        if (!it.guid || it.guid == source.guid) continue;
        if (fitsOnItem(*fit, itemInfoIfKnown(it.entry), it)) out.push_back(it);
    }
    return out;
}

// The items a spell from the spell book may go on. Disenchant: worn-out-able weapons and armour of green quality up (not worn);
// Pick Lock: the locked boxes in the bags; the rest (an imbue, a poison) by the spell's own class / slot mask.
std::vector<InvItem> GameSession::spellItemTargets(uint32_t spell) const {
    std::vector<InvItem> out;
    const SpellNames::ItemTarget* fit = spellNames.itemTarget(spell);
    if (!fit) return out;
    // By spell ID, not by name: spells.txt carries the conversion's language, so a ptBR conversion
    // names these "Abrir Fechadura" / "Desencantar" and an English name check would silently miss.
    const bool lock = spell == 1804 /* Pick Lock */, dis = spell == 13262 /* Disenchant */;
    for (const InvItem& it : inventory()) {
        if (!it.guid) continue;
        const ItemInfo* info = itemInfoIfKnown(it.entry);
        if (lock) { if (info && info->lockId && !it.equipped()) out.push_back(it); continue; }
        if (dis) {
            if (info && !it.equipped() && info->equippable() && (info->cls == 2 || info->cls == 4) && info->quality >= 2 && info->quality <= 4 &&
                info->inventoryType != 18 && info->inventoryType != 24)
                out.push_back(it);
            continue;
        }
        if (fitsOnItem(*fit, info, it)) out.push_back(it);
    }
    return out;
}

bool GameSession::itemOnItemTarget(const InvItem& source, InvItem* out) const {
    const uint32_t sp = itemOnItemSpell(source.entry);
    const SpellNames::ItemTarget* fit = sp ? spellNames.itemTarget(sp) : nullptr;
    if (!fit || !out) return false;
    const std::vector<InvItem> inv = inventory();
    if (fit->mainHand) {   // SPELL_ATTR_HELD_ITEM_ONLY: the original client picks the item from the main hand
        for (const InvItem& it : inv)
            if (it.equipped() && it.slot == 15 && it.guid && it.guid != source.guid) { *out = it; return true; }
        return false;   // no main-hand item: a bag item would be refused by the server's held-item check
    }
    // The main hand is the usual place for a lure / oil; prefer it when its data is known to fit, and also when its data
    // has not arrived yet (otherwise the first unknown worn item, a shirt, could be picked).
    const InvItem* mainHand = nullptr;
    for (const InvItem& it : inv)
        if (it.equipped() && it.slot == 15 && it.guid && it.guid != source.guid) { mainHand = &it; break; }
    auto knownFits = [&](const InvItem& it) {
        const ItemInfo* info = itemInfoIfKnown(it.entry);
        return info && fitsOnItem(*fit, info, it);
    };
    if (mainHand && knownFits(*mainHand)) { *out = *mainHand; return true; }
    for (const InvItem& it : inv)   // another worn item whose data fits
        if (it.equipped() && it.guid && it.guid != source.guid && knownFits(it)) { *out = it; return true; }
    if (mainHand && !itemInfoIfKnown(mainHand->entry)) { *out = *mainHand; return true; }   // data still on its way
    for (const InvItem& it : inv)
        if (it.equipped() && it.guid && it.guid != source.guid && !itemInfoIfKnown(it.entry)) { *out = it; return true; }
    for (const InvItem& it : inv)   // then a bag item, when nothing worn fits
        if (it.guid && it.guid != source.guid && !it.equipped() && knownFits(it)) { *out = it; return true; }
    return false;
}

void GameSession::useItem(const InvItem& it, uint32_t nowMs, const WorldObject* forced) {
    uint8_t index = 0;
    const uint32_t useSpell = itemUseSpell(itemInfoIfKnown(it.entry), &index);
    // 7.07: "This Item Begins a Quest" without a spell of its own (A Mysterious Message, Kodo Hide Bag ...): the original client asks
    // the item itself for its quest - CMSG_QUESTGIVER_QUERY_QUEST u64 item, u32 quest (vMaNGOS HandleQuestgiverQueryQuestOpcode
    // takes an item guid; Item::HasQuest = StartQuest) and the server answers with the quest's details. CMSG_USE_ITEM on such an
    // item has no spell slot to cast, and the server answers EQUIP_ERR_ITEM_NOT_FOUND ("Item not found").
    if (const ItemInfo* qi = itemInfoIfKnown(it.entry); qi && qi->startQuest && !useSpell && it.guid) {
        Writer q;
        q.u64(it.guid);
        q.u32(qi->startQuest);
        send(kCmsgQuestgiverQueryQuest, q.b, nowMs);
        return;
    }
    // 7.16: the spell goes on another item (a lure on the fishing pole, a weapon oil / sharpening stone on a weapon):
    // name that item as the target. A "held item" spell always takes the main hand, as the original client does.
    if (itemOnItemSpell(it.entry)) {
        InvItem tgt;
        if (itemOnItemTarget(it, &tgt)) { useItemOnItem(it, tgt.guid, nowMs); return; }
    }
    Writer w;
    w.u8(it.bag);
    w.u8(it.slot);
    w.u8(index);  // spell slot of the item (its first on-use spell)
    // Targets (SpellCastTargets): food, drink, potions, the hearthstone act on the caster (mask 0). An item whose spell
    // needs a target (quest items "use on ...") must name it - the selected creature / player (UNIT 0x2) or object
    // (GAMEOBJECT 0x800); without it the server casts at the caster and nothing happens (Lazy Peons).
    const bool needsTarget = itemTargetSpell(it.entry) != 0;
    const WorldObject* t = target_ && needsTarget ? objects.find(target_) : nullptr;
    // 6.59b: no target selected - the nearest object that can be used within 10 yd (the original client asks for a click on it:
    // Samuel's Remains on Marla's Grave, quest 6395; using the grave itself only plays its animation)
    const ItemInfo* info = itemInfoIfKnown(it.entry);
    if (forced && needsTarget) t = forced;   // 6.75: a click on the object itself (interact)
    else if (needsTarget && (!t || t->self) && info && (info->cls == 12 || info->cls == 15)) t = objectForItem();   // (quest / misc items only)
    if (t && !t->self && (t->type == ObjType::Unit || t->type == ObjType::Player)) {
        w.u16(TARGET_FLAG_UNIT_);
        w.packedGuid(t->guid);
    } else if (t && t->type == ObjType::GameObject) {
        w.u16(TARGET_FLAG_OBJECT_);
        w.packedGuid(t->guid);
    } else {
        w.u16(0);
    }
    send(CMSG_USE_ITEM, w.b, nowMs);
}

// 7.16: use an item on another one. CMSG_USE_ITEM: bag, slot, the spell's slot among the item's spells, then the
// SpellCastTargets mask TARGET_FLAG_ITEM 0x10 and the packed GUID of the item it goes on (vMaNGOS
// SpellCastTargets::read / Spell::CheckCast; the same fields castSpellOnItem sends for an enchant).
void GameSession::useItemOnItem(const InvItem& it, uint64_t itemGuid, uint32_t nowMs) {
    const ItemInfo* info = itemInfoIfKnown(it.entry);
    uint8_t index = 0;
    uint32_t spell = 0;
    if (info)
        for (int k = 0; k < 5; ++k)
            if (info->spellId[k] && info->spellTrigger[k] == 0 && spellNames.itemTarget(info->spellId[k])) {
                index = (uint8_t)k;
                spell = info->spellId[k];
                break;
            }
    if (!spell || !itemGuid) { useItem(it, nowMs); return; }   // not a use-on-item spell / nothing to put it on
    Writer w;
    w.u8(it.bag);
    w.u8(it.slot);
    w.u8(index);
    w.u16(0x10);   // TARGET_FLAG_ITEM: the packed GUID of the item
    w.packedGuid(itemGuid);
    send(CMSG_USE_ITEM, w.b, nowMs);
}

const WorldObject* GameSession::objectForItem() const {
    const MovementInfo& me = mover.info();
    const WorldObject* best = nullptr;
    float bestD2 = 10.0f * 10.0f;
    int bestRank = 0;
    for (const auto& [guid, o] : objects.all()) {
        if (o.type != ObjType::GameObject || !o.hasPos) continue;
        const uint32_t type = o.field(UF::GAMEOBJECT_TYPE_ID);
        // goobers (quest objects), chests, quest givers, spell focuses (an altar, a brazier); the server's "usable for your quest"
        // flag first
        if (type != 10 && type != 3 && type != 2 && type != 8 && type != 1 && type != 22) continue;
        float p[3];
        o.positionAt(now_, p);
        const float dx = p[0] - me.x, dy = p[1] - me.y, dz = p[2] - me.z, d2 = dx * dx + dy * dy + dz * dz;
        const int rank = (o.field(UF::GAMEOBJECT_DYN_FLAGS) & 1) ? 2 : 1;
        if (d2 > 10.0f * 10.0f || rank < bestRank || (rank == bestRank && d2 >= bestD2)) continue;
        best = &o;
        bestD2 = d2;
        bestRank = rank;
    }
    return best;
}

uint32_t GameSession::itemGroundSpell(uint32_t entry) const {
    const ItemInfo* i = itemInfoIfKnown(entry);
    if (!i) return 0;
    for (int k = 0; k < 5; ++k)
        if (i->spellId[k] && i->spellTrigger[k] == 0 && spellNames.ground(i->spellId[k])) return i->spellId[k];
    return 0;
}

void GameSession::useItemAt(const InvItem& it, const float pos[3], uint32_t nowMs) {
    const ItemInfo* i = itemInfoIfKnown(it.entry);
    uint8_t index = 0;   // which of the item's spells: the ground one
    if (i)
        for (int k = 0; k < 5; ++k)
            if (i->spellId[k] && i->spellTrigger[k] == 0 && spellNames.ground(i->spellId[k])) { index = (uint8_t)k; break; }
    Writer w;
    w.u8(it.bag);
    w.u8(it.slot);
    w.u8(index);
    w.u16(0x40);   // TARGET_FLAG_DEST_LOCATION
    w.f32(pos[0]); w.f32(pos[1]); w.f32(pos[2]);
    send(CMSG_USE_ITEM, w.b, nowMs);
}

void GameSession::openItem(const InvItem& it, uint32_t nowMs) {   // u8 bag, u8 slot (WorldPackets::Spell::OpenItem)
    Writer w;
    w.u8(it.bag);
    w.u8(it.slot);
    send(CMSG_OPEN_ITEM, w.b, nowMs);
}

uint32_t GameSession::selectedAmmo() const {
    const WorldObject* me = selfObject();
    return me ? me->field(UF::PLAYER_AMMO_ID) : 0;
}

void GameSession::setAmmo(uint32_t entry, uint32_t nowMs) {
    Writer w;
    w.u32(entry);
    send(CMSG_SET_AMMO, w.b, nowMs);
}

void GameSession::equipItem(const InvItem& it, uint32_t nowMs) {
    // Projectiles are selected by item entry, not moved into a paper-doll inventory slot.
    const ItemInfo* info = itemInfoIfKnown(it.entry);
    if (info && info->inventoryType == 24) {
        if (!it.equipped() && !it.isBagSlot() && it.count && info->cls == 6 &&
            (info->subclass == 2 || info->subclass == 3))
            setAmmo(it.entry, nowMs);
        return;
    }
    Writer w;
    w.u8(it.bag);
    w.u8(it.slot);
    send(CMSG_AUTOEQUIP_ITEM, w.b, nowMs);
    sound("equip");
}

std::vector<GameSession::BagSpace> GameSession::bagSpaces() const {
    std::vector<BagSpace> out;
    const WorldObject* me = selfObject();
    if (!me) return out;
    const std::vector<InvItem> inv = inventory();
    BagSpace pack;
    pack.bag = kBagSelf;
    pack.capacity = kSlotBackpackEnd - kSlotBackpackFirst;
    uint32_t used = 0;
    for (const InvItem& it : inv) if (it.bag == kBagSelf && it.slot >= kSlotBackpackFirst) ++used;
    pack.freeSlots = pack.capacity > used ? pack.capacity - used : 0;
    out.push_back(pack);
    for (uint8_t b = kSlotBagFirst; b < kSlotBackpackFirst; ++b) {
        uint64_t g = (uint64_t)me->field((uint16_t)(UF::PLAYER_FIELD_INV_SLOT_HEAD + 2u * b)) |
                     ((uint64_t)me->field((uint16_t)(UF::PLAYER_FIELD_INV_SLOT_HEAD + 2u * b + 1)) << 32);
        const WorldObject* bag = g ? objects.find(g) : nullptr;
        if (!bag || bag->type != ObjType::Container) continue;
        BagSpace s;
        s.bag = b;
        s.capacity = std::min<uint32_t>(bag->field(UF::CONTAINER_FIELD_NUM_SLOTS), 36);
        uint32_t u = 0;
        for (const InvItem& it : inv) if (it.bag == b) ++u;
        s.freeSlots = s.capacity > u ? s.capacity - u : 0;
        out.push_back(s);
    }
    return out;
}

bool GameSession::moveItemToBag(const InvItem& it, uint8_t dstBag, uint32_t nowMs) {
    if (it.equipped() || it.isBagSlot() || it.bag == dstBag) return false;
    uint32_t first = 0, n = 0;
    if (dstBag == kBagSelf) { first = kSlotBackpackFirst; n = kSlotBackpackEnd - kSlotBackpackFirst; }
    else for (const BagSpace& s : bagSpaces()) if (s.bag == dstBag) n = s.capacity;
    const std::vector<InvItem> inv = inventory();
    int slot = -1;
    for (uint32_t i = 0; i < n && slot < 0; ++i) {
        const uint32_t sl = first + i;
        bool taken = false;
        for (const InvItem& o : inv) if (o.bag == dstBag && o.slot == sl) taken = true;
        if (!taken) slot = (int)sl;
    }
    if (slot < 0) { fail(inventoryResultText(50 /* INVENTORY_FULL */), nowMs); return false; }
    Writer w;
    if (dstBag == kBagSelf && it.bag == kBagSelf) {   // CMSG_SWAP_INV_ITEM: u8 src, u8 dst
        w.u8(it.slot);
        w.u8((uint8_t)slot);
        send(0x10D, w.b, nowMs);
    } else {                                          // CMSG_SWAP_ITEM: u8 dstbag, u8 dstslot, u8 srcbag, u8 srcslot
        w.u8(dstBag);
        w.u8((uint8_t)slot);
        w.u8(it.bag);
        w.u8(it.slot);
        send(0x10C, w.b, nowMs);
    }
    return true;
}

bool GameSession::splitItem(const InvItem& it, uint32_t count, uint32_t nowMs) {
    if (it.equipped() || it.isBagSlot() || count == 0 || count >= it.count) return false;
    const std::vector<InvItem> inv = inventory();
    auto taken = [&](uint8_t bag, uint8_t slot) { for (const InvItem& o : inv) if (o.bag == bag && o.slot == slot) return true; return false; };
    for (const BagSpace& s : bagSpaces()) {
        const uint8_t first = s.bag == kBagSelf ? kSlotBackpackFirst : 0;
        for (uint32_t i = 0; i < s.capacity; ++i) {
            const uint8_t sl = (uint8_t)(first + i);
            if (taken(s.bag, sl)) continue;
            Writer w;
            w.u8(it.bag); w.u8(it.slot); w.u8(s.bag); w.u8(sl); w.u8((uint8_t)std::min<uint32_t>(count, 255));
            send(0x10E, w.b, nowMs);
            return true;
        }
    }
    fail(inventoryResultText(50 /* INVENTORY_FULL */), nowMs);
    return false;
}

void GameSession::unequipItem(const InvItem& it, uint32_t nowMs) {
    if (freeBagSlots() == 0) { fail(inventoryResultText(50 /* INVENTORY_FULL */), nowMs); return; }
    Writer w;
    w.u8(it.bag);
    w.u8(it.slot);
    w.u8(0);   // destination bag: 0 = anywhere (NULL_BAG); 255 would mean the backpack only
    send(CMSG_AUTOSTORE_BAG_ITEM, w.b, nowMs);
}

void GameSession::destroyItem(const InvItem& it, uint32_t nowMs) {
    Writer w;
    w.u8(it.bag);
    w.u8(it.slot);
    w.u8((uint8_t)std::min<uint32_t>(it.count, 255));
    w.u8(0); w.u8(0); w.u8(0);   // unused
    send(CMSG_DESTROYITEM, w.b, nowMs);
}

// ------------------------------------------------------------------ loot window
void GameSession::loot(uint64_t corpse, uint32_t nowMs) {
    if (!corpse) return;
    Writer w;
    w.u64(corpse);
    send(CMSG_LOOT, w.b, nowMs);
}

void GameSession::takeLootMoney(uint32_t nowMs) {
    if (!lootWindow.open || !lootWindow.money) return;
    send(CMSG_LOOT_MONEY, {}, nowMs);
}

void GameSession::takeLoot(size_t index, uint32_t nowMs) {
    if (!lootWindow.open || index >= lootWindow.items.size()) return;
    Writer w;
    w.u8(lootWindow.items[index].slot);
    send(CMSG_AUTOSTORE_LOOT_ITEM, w.b, nowMs);
}

void GameSession::closeLoot(uint32_t nowMs) {
    if (!lootGuid_) { lootWindow = LootWindow(); return; }
    Writer w;
    w.u64(lootGuid_);
    send(CMSG_LOOT_RELEASE, w.b, nowMs);
    lootWindow.open = false;   // the release answer clears lootGuid_
}

void GameSession::takeAllLoot(uint32_t nowMs) {
    if (!lootWindow.open) return;
    takeLootMoney(nowMs);
    for (size_t i = 0; i < lootWindow.items.size(); ++i) takeLoot(i, nowMs);
    closeLoot(nowMs);
}

// ------------------------------------------------------------------ server packets
// ------------------------------------------------------------------ group loot rolls (6.88)
void GameSession::rollLoot(size_t index, uint8_t vote, uint32_t nowMs) {
    if (index >= lootRolls.size()) return;
    const LootRoll lr = lootRolls[index];
    lootRolls.erase(lootRolls.begin() + (long)index);
    if (vote > kRollGreed) vote = kRollPass;
    Writer w;
    w.u64(lr.looted);
    w.u32(lr.slot);
    w.u8(vote);
    send(CMSG_LOOT_ROLL, w.b, nowMs);
}

void GameSession::dropRoll(uint64_t looted, uint32_t slot) {
    for (size_t i = 0; i < lootRolls.size(); ++i)
        if (lootRolls[i].looted == looted && lootRolls[i].slot == slot) { lootRolls.erase(lootRolls.begin() + (long)i); return; }
}

void GameSession::expireRolls(uint32_t nowMs) {   // the server has passed for us: the window goes
    for (size_t i = 0; i < lootRolls.size();)
        if (!lootRolls[i].leftMs(nowMs)) lootRolls.erase(lootRolls.begin() + (long)i); else ++i;
}

void GameSession::lootLine(const std::string& text, uint32_t entry, uint32_t nowMs) {
    ChatLine l;
    l.ms = nowMs;
    l.type = Chat::Loot;
    l.text = text;
    l.channel = std::to_string(entry);   // the item's name is put in once its query answers ("[Item N]" until then)
    addLine(std::move(l));
}

bool GameSession::handleItems(uint16_t op, const Bytes& data, uint32_t nowMs) {
    Reader r(data);
    switch (op) {
        case SMSG_ITEM_QUERY_SINGLE_RESPONSE: {
            uint32_t entry = r.u32();
            if (r.bad) return true;
            if (entry & 0x80000000u) {   // unknown to the server
                const uint32_t e = entry & 0x7FFFFFFFu;
                if (!itemAsked_.erase(e)) return true;   // unsolicited
                ++itemAnswers;
                ItemInfo i;
                i.entry = e;
                i.missing = true;
                items_.putIfAbsent(e, i);
                return true;
            }
            if (!itemAsked_.count(entry)) return true;   // unsolicited: cannot mint or overwrite an item
            ++itemAnswers;
            ItemInfo i;
            i.entry = entry;
            i.cls = r.u32();
            i.subclass = r.u32();
            i.name = capUtf8(r.cstr(), kMaxTitleBytes);
            r.cstr(); r.cstr(); r.cstr();   // names 2..4: always empty
            i.displayId = r.u32();
            i.quality = r.u32();
            i.flags = r.u32();
            i.buyPrice = r.u32();
            i.sellPrice = r.u32();
            i.inventoryType = r.u32();
            r.u32(); r.u32();               // allowable class / race masks
            i.itemLevel = r.u32();
            i.requiredLevel = r.u32();
            i.requiredSkill = r.u32();
            i.requiredSkillRank = r.u32();
            for (int k = 0; k < 5; ++k) r.u32();   // spell, honor rank, city rank, rep faction, rep rank
            i.maxCount = r.u32();
            i.maxStack = r.u32();
            i.containerSlots = r.u32();
            if (r.bad) return true;         // the name and the basics are what the UI needs: keep going only if complete
            for (int k = 0; k < 10; ++k) { i.statType[k] = (int32_t)r.u32(); i.statValue[k] = (int32_t)r.u32(); }
            for (int k = 0; k < 5; ++k) {
                float mn = r.f32(), mx = r.f32();
                r.u32();                    // damage school
                if (k == 0) { i.dmgMin = mn; i.dmgMax = mx; }
            }
            i.armor = r.u32();
            for (int k = 0; k < 6; ++k) i.resist[k] = (int32_t)r.u32();
            i.delayMs = r.u32();
            r.u32();                        // ammo type
            r.f32();                        // ranged range modifier
            for (int k = 0; k < 5; ++k) {
                i.spellId[k] = r.u32();
                i.spellTrigger[k] = r.u32();
                r.u32();                    // charges
                i.spellCooldown[k] = (int32_t)r.u32();
                i.spellCategory[k] = r.u32();
                i.spellCatCooldown[k] = (int32_t)r.u32();
            }
            i.bonding = r.u32();
            i.description = capUtf8(r.cstr(), kMaxTitleBytes);
            i.pageText = r.u32();           // WoWVita: the book's first page
            r.u32(); r.u32();               // language, page material
            i.startQuest = r.u32();
            i.lockId = r.u32();
            for (int k = 0; k < 4; ++k) r.u32();    // material, sheath, random property, block
            i.itemSet = r.u32();
            // (stage 5.15 fix: 10 fields, not 11 - the max durability used to be read from the Area field)
            i.maxDurability = r.u32();
            if (r.bad) {   // shorter than vMaNGOS writes it: keep the head, drop what came after the stats
                ItemInfo head;
                head.entry = i.entry; head.cls = i.cls; head.subclass = i.subclass; head.name = i.name;
                head.displayId = i.displayId; head.quality = i.quality; head.flags = i.flags; head.buyPrice = i.buyPrice;
                head.sellPrice = i.sellPrice; head.inventoryType = i.inventoryType; head.itemLevel = i.itemLevel;
                head.requiredLevel = i.requiredLevel; head.maxStack = i.maxStack; head.containerSlots = i.containerSlots;
                i = head;
            }
            if (i.maxStack == 0) i.maxStack = 1;
            itemAsked_.erase(entry);
            items_.putIfAbsent(entry, std::move(i));   // first answer stands
            return true;
        }
        case SMSG_INVENTORY_CHANGE_FAILURE: {
            uint8_t res = r.u8();
            if (r.bad || res == 0) return true;
            lastInventoryError = res;
            std::string t = inventoryResultText(res);
            if (res == 1) {   // CANT_EQUIP_LEVEL_I: u32 required level first
                uint32_t lvl = r.u32();
                if (!r.bad) t = "You must reach level " + std::to_string(lvl) + " to use that item.";
            }
            if (r.left() >= 17) {   // our server: the reason in words after u64 item, u64, u8
                r.u64(); r.u64(); r.u8();
                std::string why = capUtf8(r.cstr(), kMaxTitleBytes);
                if (!r.bad && !why.empty()) t = why;
            }
            error(t, vocalForInventoryResult(res), nowMs);
            return true;
        }
        case SMSG_ITEM_ENCHANT_TIME_UPDATE: {   // u64 item, u32 slot, u32 seconds left, u64 player (1.12)
            const uint64_t item = r.u64();
            const uint32_t slot = r.u32();
            const uint32_t secs = r.u32();
            if (r.bad || !item || slot >= UF::ITEM_FIELD_ENCHANTMENT_COUNT) return true;
            if (r.left() >= 8) r.u64();
            uint32_t id = 0;
            if (const WorldObject* o = objects.find(item))
                id = o->field((uint16_t)(UF::ITEM_FIELD_ENCHANTMENT + UF::ITEM_FIELD_ENCHANTMENT_STRIDE * slot));
            const uint32_t endMs = secs && secs < 86400 ? nowMs + secs * 1000u : nowMs;
            for (ItemEnchantTimer& t : itemEnchantTimers_)
                if (t.item == item && t.slot == slot) { t.id = id; t.endMs = endMs; return true; }
            if (itemEnchantTimers_.size() < 256) itemEnchantTimers_.push_back(ItemEnchantTimer{item, (uint8_t)slot, id, endMs});
            return true;
        }
        case SMSG_ITEM_PUSH_RESULT: {
            uint64_t who = r.u64();
            uint32_t received = r.u32(), created = r.u32();
            r.u32();   // show in chat
            r.u8();    // bag
            r.u32();   // slot (0xFFFFFFFF: added to a stack)
            uint32_t entry = r.u32();
            r.u32(); r.u32();   // suffix factor, random property
            uint32_t count = r.u32();
            if (r.bad || who != self_) return true;
            sound("lootitem");   // 6.39: the item lands in the bags
            std::string nm = itemName(entry);
            std::string t = std::string(created ? "You create: " : received ? "You receive item: " : "You receive loot: ") +
                            "[" + nm + "]" + (count > 1 ? "x" + std::to_string(count) : std::string()) + ".";
            ChatLine l;
            l.ms = nowMs;
            l.type = Chat::Loot;
            l.text = t;
            l.channel = std::to_string(entry);   // the entry, so the name can be filled in once the query answers
            addLine(std::move(l));
            return true;
        }
        case SMSG_LOOT_RESPONSE: {
            uint64_t g = r.u64();
            uint8_t lootType = r.u8();
            if (r.bad) return true;
            // G10 (S6-A14/A15): loot opens only for what the player just
            // looted, used (chest/bobber) or cast at (skinning, pickpocket,
            // disenchant...), while alive and -- when the looted object is
            // known and positioned -- in reach of it (a fishing bobber is
            // cast out, hence the generous range). Unsolicited loot never
            // opens a window and never triggers auto-loot's take/release.
            {
                const bool asked = hasRequest(RequestKind::Loot, g, 0, nowMs, 15000) ||
                                   hasRequest(RequestKind::Interact, g, 0, nowMs, 15000) ||
                                   hasRequest(RequestKind::CastOrItem, g, 0, nowMs, 15000);
                const WorldObject* o = objects.find(g);
                const bool inReach = !o || !o->hasPos || nearObject(g, 30.0f, nowMs);
                if (!asked || !inReach || life() != Life::Alive) return dropUnsolicited();
                takeRequest(RequestKind::Loot, g, 0, nowMs, 15000);
            }
            if (lootType == 0) {
                uint8_t err = r.u8();
                error(lootErrorText(r.bad ? 255 : err), vocalForLootError(r.bad ? 255 : err), nowMs);
                return true;
            }
            uint32_t gold = r.u32();
            uint8_t n = r.u8();
            lastLoot.clear();
            for (uint8_t i = 0; i < n && !r.bad; ++i) {
                LootSlot s;
                s.slot = r.u8();
                s.itemId = r.u32();
                s.count = r.u32();
                r.u32();   // display id
                r.u32();   // random suffix factor
                s.randomProp = r.u32();   // random property (parity audit I4)
                uint8_t slotType = r.u8();
                if (!r.bad && slotType == 0) lastLoot.push_back(s);   // 0 = allowed to loot
            }
            if (r.bad) return true;
            lootGuid_ = g;
            lootWindow.open = true;
            lootWindow.guid = g;
            lootWindow.money = gold;
            lootWindow.items = lastLoot;
            for (const LootSlot& s : lastLoot) itemInfo(s.itemId);   // names for the window
            if (autoLoot || (!gold && lastLoot.empty())) {   // the window shows it otherwise
                std::string t = "Loot:";
                if (gold) t += " " + moneyText(gold);
                for (const LootSlot& s : lastLoot) t += " item " + std::to_string(s.itemId) + " x" + std::to_string(s.count);
                if (!gold && lastLoot.empty()) t += " nothing";
                addLocal(t, nowMs);
            }
            if (autoLoot || (!gold && lastLoot.empty())) takeAllLoot(nowMs);
            return true;
        }
        case SMSG_LOOT_REMOVED: {
            uint8_t slot = r.u8();
            if (r.bad) return true;
            ++lootedItems;
            for (size_t i = 0; i < lootWindow.items.size(); ++i)
                if (lootWindow.items[i].slot == slot) { lootWindow.items.erase(lootWindow.items.begin() + (long)i); break; }
            return true;
        }
        case SMSG_LOOT_MONEY_NOTIFY: {   // our share of the money when in a group
            uint32_t c = r.u32();
            if (!r.bad) addLocal("Your share of the loot is " + moneyText(c) + ".", nowMs);
            return true;
        }
        case SMSG_LOOT_CLEAR_MONEY:
            if (lootWindow.money) {
                lootedCopper += lootWindow.money;
                addLocal("You loot " + moneyText(lootWindow.money) + ".", nowMs);
                sound("coin");
            }
            lootWindow.money = 0;
            return true;
        // ---- 6.88: group loot rolls (vMaNGOS Group::SendLootStartRoll / SendLootRoll / SendLootRollWon / SendLootAllPassed;
        // cMaNGOS adds a vote mask byte to START_ROLL and an auto-pass byte to ROLL: read when there)
        case SMSG_LOOT_START_ROLL: {
            LootRoll lr;
            lr.looted = r.u64(); lr.slot = r.u32(); lr.itemId = r.u32();
            r.u32();   // random suffix
            lr.randomProp = r.u32();
            const uint32_t cd = r.u32();
            if (r.bad) return true;
            if (r.left() >= 1) { const uint8_t m = r.u8(); if (m & 0x6) lr.voteMask = m | 1; }
            lr.startMs = nowMs;
            lr.countdownMs = cd >= 5000 && cd <= 600000 ? cd : 60000;
            for (const LootRoll& o : lootRolls) if (o.looted == lr.looted && o.slot == lr.slot) return true;   // sent again (relog)
            if (lootRolls.size() >= 32) return dropUnsolicited();   // G10: group rolls are unsolicited, but bounded
            lootRolls.push_back(lr);
            itemInfo(lr.itemId);   // its name / icon / quality for the window
            sound("lootroll");
            return true;
        }
        case SMSG_LOOT_ROLL: {   // someone's choice (roll number 0) or, when all have chosen, their throw (1-100); 128 = passed
            const uint64_t looted = r.u64();
            const uint32_t slot = r.u32();
            const uint64_t who = r.u64();
            const uint32_t entry = r.u32();
            r.u32(); r.u32();
            const uint8_t number = r.u8(), type = r.u8();
            if (r.bad) return true;
            (void)looted; (void)slot;
            std::string nm = who == self_ ? std::string("You") : playerName(who, nowMs);
            if (nm.empty()) nm = "Someone";
            const std::string item = "[" + itemName(entry) + "]";
            std::string t;
            if (type == kRollPass || number >= 128 || type >= 128) t = who == self_ ? "You passed on: " + item : nm + " passed on: " + item;
            else if (number == 0) t = (who == self_ ? std::string("You have selected ") : nm + " has selected ") + (type == kRollNeed ? "Need" : "Greed") + " for: " + item;
            else t = std::string(type == kRollNeed ? "Need" : "Greed") + " Roll - " + std::to_string(number) + " for " + item + " by " + nm;
            lootLine(t, entry, nowMs);
            return true;
        }
        case SMSG_LOOT_ROLL_WON: {
            const uint64_t looted = r.u64();
            const uint32_t slot = r.u32(), entry = r.u32();
            r.u32(); r.u32();
            const uint64_t who = r.u64();
            const uint8_t number = r.u8(), type = r.u8();
            if (r.bad) return true;
            std::string nm = who == self_ ? std::string("You") : playerName(who, nowMs);
            if (nm.empty()) nm = "Someone";
            lootLine((who == self_ ? std::string("You won: ") : nm + " won: ") + "[" + itemName(entry) + "]" +
                         (number && number <= 100 ? std::string(" (") + (type == kRollNeed ? "Need" : "Greed") + " " + std::to_string(number) + ")" : std::string()),
                     entry, nowMs);
            dropRoll(looted, slot);
            return true;
        }
        case SMSG_LOOT_ALL_PASSED: {
            const uint64_t looted = r.u64();
            const uint32_t slot = r.u32(), entry = r.u32();
            if (r.bad) return true;
            lootLine("Everyone passed on: [" + itemName(entry) + "]", entry, nowMs);
            dropRoll(looted, slot);
            return true;
        }
        case SMSG_LOOT_RELEASE_RESPONSE:
            lootGuid_ = 0;
            lootWindow = LootWindow();
            return true;
        default:
            return false;
    }
}

}  // namespace w3n
