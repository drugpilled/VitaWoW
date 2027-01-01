// offline_data.cpp — .w3do pack loader, referential-integrity validation and the built-in sample world.
#include "offline_data.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <unordered_map>

#include "../inflate.hpp"

namespace w3n {
namespace offline {

namespace {

constexpr uint32_t kMaxCreatures = 16384;   // WoWVita: whole-continent packs
constexpr uint32_t kMaxSpawns = 131072;
constexpr uint32_t kMaxLootTables = 32768;
constexpr uint32_t kMaxItems = 32768;
constexpr uint32_t kMaxSpells = 2048;
constexpr uint32_t kMaxQuests = 8192;
constexpr uint32_t kMaxString = 512;
constexpr uint16_t kMaxSections = 128;   // (batch B: past 64)

// Bounds-checked little-endian reader. Any overrun latches 'bad' and returns zeros.
struct Bin {
    const uint8_t* p = nullptr;
    size_t n = 0, pos = 0;
    bool bad = false;
    Bin() = default;
    Bin(const uint8_t* d, size_t s) : p(d), n(s) {}
    bool need(size_t k) {
        if (bad || pos + k > n) { bad = true; pos = n; return false; }
        return true;
    }
    uint8_t u8() { return need(1) ? p[pos++] : 0; }
    uint16_t u16() { uint16_t a = u8(); return (uint16_t)(a | (u8() << 8)); }
    uint32_t u32() { uint32_t a = u16(); return a | ((uint32_t)u16() << 16); }
    int32_t i32() { return (int32_t)u32(); }
    float f32() { uint32_t v = u32(); float f; std::memcpy(&f, &v, 4); return f; }
    std::string lstr() {   // WoWVita: quest texts (up to 4000 bytes)
        uint16_t len = u16();
        if (bad || len > 4000 || pos + len > n) { bad = true; return std::string(); }
        std::string s((const char*)p + pos, len);
        pos += len;
        return s;
    }
    std::string str() {
        uint16_t len = u16();
        if (bad || len > kMaxString || pos + len > n) { bad = true; return std::string(); }
        std::string s((const char*)p + pos, len);
        pos += len;
        return s;
    }
    size_t remaining() const { return bad ? 0 : n - pos; }
    // True when 'count' records of at least 'rowBytes' each could still fit: the check a
    // reader makes before reserve()/resize() on a count the section merely claims.
    bool plausible(uint32_t count, size_t rowBytes) const {
        return !bad && (uint64_t)count * rowBytes <= (uint64_t)remaining();
    }
    const uint8_t* take(size_t k) {
        if (!need(k)) return nullptr;
        const uint8_t* q = p + pos;
        pos += k;
        return q;
    }
};

struct Section { uint32_t tag = 0, offset = 0, size = 0, codec = 0; };

constexpr uint32_t fourcc(const char* s) { return (uint32_t)(uint8_t)s[0] | ((uint32_t)(uint8_t)s[1] << 8) | ((uint32_t)(uint8_t)s[2] << 16) | ((uint32_t)(uint8_t)s[3] << 24); }

// Every tag the dispatch below reads. An unknown tag is skipped without unpacking it at
// all: forward compatibility must not mean inflating whatever a damaged pack claims.
bool knownSection(uint32_t tag) {
    switch (tag) {
        case fourcc("INFO"): case fourcc("CREA"): case fourcc("SPWN"): case fourcc("LOOT"): case fourcc("ITEM"): case fourcc("SPEL"): case fourcc("QUES"): case fourcc("QST2"):
        case fourcc("QST3"): case fourcc("GOBJ"): case fourcc("SPL2"): case fourcc("SCHN"): case fourcc("TRNR"): case fourcc("PSTA"): case fourcc("PCRE"): case fourcc("AGIR"):
        case fourcc("SAFF"): case fourcc("SPRC"): case fourcc("SKLA"): case fourcc("SKL2"): case fourcc("STOT"): case fourcc("SKIN"): case fourcc("PICK"): case fourcc("FISH"):
        case fourcc("TAXI"): case fourcc("STPS"): case fourcc("PGTX"): case fourcc("TRAN"): case fourcc("MNTD"): case fourcc("TPTR"): case fourcc("CAI1"): case fourcc("SPWX"):
        case fourcc("CSPL"): case fourcc("EVAI"): case fourcc("EVSC"): case fourcc("BTXT"): case fourcc("LTXT"): case fourcc("WAYP"): case fourcc("CGRP"): case fourcc("CLNK"):
        case fourcc("CADD"): case fourcc("CADI"): case fourcc("FTPL"): case fourcc("FACT"): case fourcc("OKRP"): case fourcc("RSPL"): case fourcc("QREP"): case fourcc("IRSP"):
        case fourcc("AHC1"): case fourcc("QRXP"): case fourcc("QSKL"): case fourcc("IREP"): case fourcc("ATTP"): case fourcc("MAPT"): case fourcc("GYZN"): case fourcc("WTHR"):
        case fourcc("ATQR"): case fourcc("SCR2"): case fourcc("COND"): case fourcc("WPS2"): case fourcc("GOSP"): case fourcc("GPOI"): case fourcc("BTX2"): case fourcc("BTSN"): case fourcc("QGRT"):
        case fourcc("RSVN"): case fourcc("ATRG"): case fourcc("SPGR"): case fourcc("SHOK"): case fourcc("ESCT"): case fourcc("ITM3"): case fourcc("ENCH"): case fourcc("QMAL"):
        case fourcc("ESC2"): case fourcc("HOOK"): case fourcc("CRLV"): case fourcc("PETX"): case fourcc("PETL"): case fourcc("PETC"): case fourcc("CSPR"): case fourcc("MAPS"):
        case fourcc("MAP2"): case fourcc("SPWH"): case fourcc("SPDS"): case fourcc("VND2"): case fourcc("GEVT"): case fourcc("WPWD"): case fourcc("FGEN"): case fourcc("CEQP"):
        case fourcc("CEQI"): case fourcc("CSTF"): case fourcc("SSTG"): case fourcc("CHSP"): case fourcc("PTRN"): case fourcc("DOOR"): case fourcc("LGRP"): case fourcc("LCND"):
        case fourcc("IRTG"): case fourcc("PNGN"): case fourcc("TGRT"): case fourcc("QRSP"): case fourcc("EXBX"): case fourcc("TAVN"): case fourcc("RPRP"): case fourcc("PAUR"):
        case fourcc("CLST"): case fourcc("CMUL"): case fourcc("THRT"): case fourcc("ISET"): case fourcc("ITM2"): case fourcc("QLOT"): case fourcc("BOTS"): case fourcc("HOST"):
        case fourcc("VEND"): case fourcc("INHB"): case fourcc("COLH"): case fourcc("VNDK"):
        case fourcc("IRNK"): case fourcc("GORQ"): case fourcc("GPL2"): case fourcc("GOSN"): case fourcc("SCIN"):
            return true;
        default: return false;
    }
}

// 'budget' is what is left of the pack-wide unpacked cap: one section may use at most
// kWorldDataMaxBytes, and all of them together at most kWorldDataMaxUnpackedBytes, so
// many sections (or the same bytes aliased under many tags) cannot multiply the work.
bool sectionBytes(const uint8_t* file, size_t size, const Section& s, size_t budget, Bytes& out) {
    if (s.offset > size || s.size > size - s.offset) return false;
    if (s.codec == 0) {
        if (s.size > std::min<size_t>(kWorldDataMaxBytes, budget)) return false;
        out.assign(file + s.offset, file + s.offset + s.size);
        return true;
    }
    if (s.codec == 1)
        return zlibInflate(file + s.offset, s.size, out, 0, std::min<size_t>(kWorldDataMaxBytes, budget));
    return false;
}

bool readInfo(Bin& b, WorldData& w) {
    w.mapId = b.u32();
    w.zoneId = b.u32();
    w.spawnX = b.f32(); w.spawnY = b.f32(); w.spawnZ = b.f32(); w.spawnO = b.f32();
    w.name = b.str();
    return !b.bad;
}

bool readCreatures(Bin& b, WorldData& w) {
    uint32_t n = b.u32();
    if (b.bad || n > kMaxCreatures || !b.plausible(n, 76)) return false;
    w.creatures.clear();
    w.creatures.reserve(n);
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        CreatureTemplate c;
        c.entry = b.u32();
        c.name = b.str();
        c.subname = b.str();
        c.displayId = b.u32();
        c.minLevel = b.u16();
        c.maxLevel = b.u16();
        c.faction = b.u32();
        c.hp = b.u32();
        c.armor = b.u32();
        c.xp = b.u32();
        c.dmgMin = b.u16();
        c.dmgMax = b.u16();
        c.attackMs = b.u32();
        c.powerType = b.u8();
        c.power = b.u32();
        c.rank = b.u8();
        c.creatureType = b.u8();
        c.npcFlags = b.u32();
        c.scale = b.f32();
        c.speed = b.f32();
        c.aggroRange = b.f32();
        c.combatReach = b.f32();
        c.boundingRadius = b.f32();
        c.lootId = b.u32();
        c.abilityCount = b.u8();
        if (c.abilityCount > c.abilities.size()) return false;
        for (uint8_t k = 0; k < c.abilityCount; ++k) c.abilities[k] = b.u32();
        if (!b.bad) w.creatures.push_back(std::move(c));
    }
    return !b.bad;
}

bool readSpawns(Bin& b, WorldData& w) {
    uint32_t n = b.u32();
    if (b.bad || n > kMaxSpawns || !b.plausible(n, 25)) return false;
    w.spawns.clear();
    w.spawns.reserve(n);
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        Spawn s;
        s.entry = b.u32();
        s.x = b.f32(); s.y = b.f32(); s.z = b.f32(); s.o = b.f32();
        s.respawnMs = b.u32();
        s.elite = b.u8();
        if (!b.bad) w.spawns.push_back(s);
    }
    return !b.bad;
}

bool readLoot(Bin& b, WorldData& w) {
    uint32_t n = b.u32();
    if (b.bad || n > kMaxLootTables) return false;
    w.loot.clear();
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        LootTable t;
        t.id = b.u32();
        t.moneyMin = b.u32();
        t.moneyMax = b.u32();
        uint16_t m = b.u16();
        if (m > 128) return false;   // parity audit N10: exporter can write up to 96; rejecting failed the whole pack load
        for (uint16_t k = 0; k < m && !b.bad; ++k) {
            LootItem it;
            it.item = b.u32();
            it.chance = b.u16();
            it.minCount = b.u16();
            it.maxCount = b.u16();
            t.items.push_back(it);
        }
        if (!b.bad) w.loot.push_back(std::move(t));
    }
    return !b.bad;
}

bool readItems(Bin& b, WorldData& w) {
    uint32_t n = b.u32();
    if (b.bad || n > kMaxItems || !b.plausible(n, 64)) return false;
    w.items.clear();
    w.items.reserve(n);
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        ItemTemplate t;
        t.entry = b.u32();
        t.name = b.str();
        t.description = b.str();
        t.displayId = b.u32();
        t.quality = b.u32();
        t.inventoryType = b.u32();
        t.itemLevel = b.u32();
        t.requiredLevel = b.u32();
        t.maxStack = b.u32();
        t.buyPrice = b.u32();
        t.sellPrice = b.u32();
        t.armor = b.u32();
        t.delayMs = b.u32();
        t.dmgMin = b.f32();
        t.dmgMax = b.f32();
        t.cls = b.u32();
        t.subclass = b.u32();
        if (!b.bad) w.items.push_back(std::move(t));
    }
    return !b.bad;
}

bool readSpells(Bin& b, WorldData& w) {
    uint32_t n = b.u32();
    if (b.bad || n > kMaxSpells || !b.plausible(n, 67)) return false;
    w.spells.clear();
    w.spells.reserve(n);
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        SpellDef s;
        s.id = b.u32();
        s.name = b.str();
        s.kind = (SpellKind)b.u8();
        s.school = b.u8();
        s.castMs = b.u32();
        s.cooldownMs = b.u32();
        s.category = b.u32();
        s.categoryCooldownMs = b.u32();
        s.minRange = b.f32();
        s.maxRange = b.f32();
        s.powerType = b.u8();
        s.powerCost = b.u32();
        s.amountMin = b.i32();
        s.amountMax = b.i32();
        s.durationMs = b.u32();
        s.tickMs = b.u32();
        s.threatBonus = b.i32();
        s.radius = b.f32();
        s.friendly = b.u8() != 0;
        s.startsAutoAttack = b.u8() != 0;
        if (!b.bad) w.spells.push_back(std::move(s));
    }
    return !b.bad;
}

bool readQuests(Bin& b, WorldData& w) {
    uint32_t n = b.u32();
    if (b.bad || n > kMaxQuests) return false;
    w.quests.clear();
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        QuestDef q;
        q.id = b.u32();
        q.title = b.str();
        q.details = b.str();
        q.completion = b.str();
        q.level = b.u16();
        q.giverCreature = b.u32();
        q.objective.kind = b.u8();
        q.objective.target = b.u32();
        q.objective.count = b.u16();
        q.objective.text = b.str();
        q.rewardXp = b.u32();
        q.rewardMoney = b.u32();
        for (int k = 0; k < 3; ++k) q.rewardItems[k] = b.u32();
        for (int k = 0; k < 3; ++k) q.rewardCounts[k] = b.u16();
        normalizeQuest(q);
        if (!b.bad) w.quests.push_back(std::move(q));
    }
    return !b.bad;
}

// WoWVita: whole quests (export_world_sql.py's QST2)
bool readQuests2(Bin& b, WorldData& w, bool v3 = false) {
    uint32_t n = b.u32();
    if (b.bad || n > kMaxQuests || !b.plausible(n, 60)) return false;
    w.quests.clear();
    w.quests.reserve(n);
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        QuestDef q;
        q.id = b.u32();
        q.level = b.u16();
        q.minLevel = b.u16();
        q.races = b.u32();
        q.classes = b.u32();
        q.flags = b.u8();
        q.title = b.lstr();
        q.details = b.lstr();
        q.objectivesText = b.lstr();
        q.requestText = b.lstr();
        q.rewardText = b.lstr();
        q.endText = b.lstr();
        uint8_t np = b.u8();
        for (uint8_t k = 0; k < np && !b.bad; ++k) q.prev.push_back((int32_t)b.u32());
        q.nextInChain = b.u32();
        uint8_t ng = b.u8();
        for (uint8_t k = 0; k < ng && !b.bad; ++k) q.givers.push_back(b.u32());
        uint8_t ne = b.u8();
        for (uint8_t k = 0; k < ne && !b.bad; ++k) q.enders.push_back(b.u32());
        for (int k = 0; k < 4; ++k) {
            q.killEntry[(size_t)k] = b.u32();
            q.killCount[(size_t)k] = b.u16();
            q.reqItem[(size_t)k] = b.u32();
            q.reqItemCount[(size_t)k] = b.u16();
            q.objText[(size_t)k] = b.str();
        }
        q.srcItem = b.u32();
        q.srcCount = b.u16();
        for (int k = 0; k < 6; ++k) { q.choiceItem[(size_t)k] = b.u32(); q.choiceCount[(size_t)k] = b.u16(); }
        for (int k = 0; k < 4; ++k) { q.rewItem[(size_t)k] = b.u32(); q.rewCount[(size_t)k] = b.u16(); }
        q.money = (int32_t)b.u32();
        q.moneyMaxLevel = b.u32();
        if (v3) {
            uint8_t gg = b.u8();
            for (uint8_t k = 0; k < gg && !b.bad; ++k) q.goGivers.push_back(b.u32());
            uint8_t ge = b.u8();
            for (uint8_t k = 0; k < ge && !b.bad; ++k) q.goEnders.push_back(b.u32());
        }
        q.completion = q.requestText;
        q.giverCreature = q.givers.empty() ? 0 : q.givers[0];
        if (!b.bad) w.quests.push_back(std::move(q));
    }
    return !b.bad;
}

// MAPS: the continent of each creature spawn and object spawn, in SPWN / GOBJ order
bool readSpawnMaps(Bin& b, WorldData& w, bool wide) {   // (batch H: MAP2 - u16 map ids)
    uint32_t n = b.u32();
    if (b.bad || n > 2000000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint16_t m = wide ? b.u16() : b.u8();
        if (i < w.spawns.size()) w.spawns[i].map = m;
        if (!w.hasMap(m)) w.maps.push_back(m);
    }
    n = b.u32();
    if (b.bad || n > 2000000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint16_t m = wide ? b.u16() : b.u8();
        if (i < w.goSpawns.size()) w.goSpawns[i].map = m;
        if (!w.hasMap(m)) w.maps.push_back(m);
    }
    return !b.bad;
}

bool readGameObjects(Bin& b, WorldData& w) {
    uint32_t n = b.u32();
    if (b.bad || n > 65536 || !b.plausible(n, 131)) return false;
    w.goTemplates.clear();
    w.goTemplates.reserve(n);
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        GoTemplate t;
        t.entry = b.u32(); t.type = b.u32(); t.displayId = b.u32(); t.faction = b.u32(); t.flags = b.u32();
        t.size = b.f32();
        t.name = b.str();
        for (uint32_t& v : t.data) v = b.u32();
        t.gather = b.u8();
        t.moneyMin = b.u32(); t.moneyMax = b.u32();
        if (!b.bad) w.goTemplates.push_back(std::move(t));
    }
    n = b.u32();
    if (b.bad || n > 262144 || !b.plausible(n, 45)) return false;
    w.goSpawns.clear();
    w.goSpawns.reserve(n);
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        GoSpawn s;
        s.entry = b.u32(); s.x = b.f32(); s.y = b.f32(); s.z = b.f32(); s.o = b.f32();
        for (float& v : s.rot) v = b.f32();
        s.respawnMs = b.u32(); s.pool = b.u32(); s.state = b.u8();
        if (!b.bad) w.goSpawns.push_back(s);
    }
    n = b.u32();
    if (b.bad || n > 262144) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t id = b.u32();
        w.goPools[id] = b.u16();
    }
    n = b.u32();
    if (b.bad || n > 65536) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        LootTable t;
        t.id = b.u32();
        const uint16_t m = b.u16();
        if (m > 128) return false;
        for (uint16_t k = 0; k < m && !b.bad; ++k) {
            LootItem it;
            it.item = b.u32(); it.chance = b.u16(); it.minCount = b.u16(); it.maxCount = b.u16();
            t.items.push_back(it);
        }
        if (!b.bad) w.goLoot[t.id] = std::move(t);
    }
    n = b.u32();
    if (b.bad || n > 65536) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t lid = b.u32();
        LootItem it;
        it.item = b.u32(); it.chance = b.u16(); it.minCount = b.u16(); it.maxCount = b.u16();
        if (!b.bad) w.goQuestLoot[lid].push_back(it);
    }
    w.goIndex.clear();
    for (size_t i = 0; i < w.goTemplates.size(); ++i) w.goIndex[w.goTemplates[i].entry] = (uint32_t)i;
    return !b.bad;
}


// ---------------------------------------------------------------- WoWVita step 2 sections
bool readSpells2(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    const uint32_t nu = b.u32(), ne = b.u32(), nf = b.u32();
    if (b.bad || n > 65536 || nu != 49 || ne != 14 || nf != 6 || !b.plausible(n, 520)) return false;   // the layout of export_world_sql.py
    w.spellInfos.clear();
    w.spellInfos.reserve(n);
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        SpellInfo s;
        s.id = b.u32();
        uint32_t u[49];
        for (uint32_t& v : u) v = b.u32();
        s.school = u[0]; s.category = u[1]; s.dispel = u[2]; s.mechanic = u[3]; s.attributes = u[4]; s.attrEx = u[5];
        s.attrEx2 = u[6]; s.attrEx3 = u[7]; s.attrEx4 = u[8]; s.stances = u[9]; s.stancesNot = u[10]; s.targets = u[11];
        s.targetCreatureType = u[12]; s.requiresSpellFocus = u[13]; s.casterAuraState = u[14]; s.targetAuraState = u[15];
        s.castingTimeIndex = u[16]; s.recoveryTime = u[17]; s.categoryRecoveryTime = u[18]; s.interruptFlags = u[19];
        s.auraInterruptFlags = u[20]; s.channelInterruptFlags = u[21]; s.procFlags = u[22]; s.procChance = u[23];
        s.procCharges = u[24]; s.maxLevel = u[25]; s.baseLevel = u[26]; s.spellLevel = u[27]; s.durationIndex = u[28];
        s.powerType = u[29]; s.manaCost = u[30]; s.manaCostPerLevel = u[31]; s.manaPerSecond = u[32]; s.rangeIndex = u[33];
        s.stackAmount = u[34]; s.equippedItemClass = (int32_t)u[35]; s.equippedItemSubClassMask = u[36];
        s.equippedItemInvTypeMask = u[37]; s.visual = u[38]; s.icon = u[39]; s.manaCostPct = u[40];
        s.startRecoveryCategory = u[41]; s.startRecoveryTime = u[42]; s.maxTargetLevel = u[43]; s.family = u[44];
        s.maxAffectedTargets = u[45]; s.dmgClass = u[46]; s.preventionType = u[47]; s.customFlags = u[48];
        const uint32_t lo = b.u32(), hi = b.u32();
        s.familyFlags = ((uint64_t)hi << 32) | lo;
        s.speed = b.f32();
        for (uint32_t& v : s.reagent) v = b.u32();
        for (uint32_t& v : s.reagentCount) v = b.u32();
        uint32_t* eu[14] = {s.effect, s.dieSides, s.baseDice, (uint32_t*)s.basePoints, s.effMechanic, s.targetA, s.targetB,
                            s.radiusIndex, s.aura, s.amplitude, s.chainTarget, s.itemType, (uint32_t*)s.miscValue, s.triggerSpell};
        for (uint32_t* a : eu)
            for (int k = 0; k < 3; ++k) a[k] = b.u32();
        float* ef[6] = {s.dicePerLevel, s.realPointsPerLevel, s.bonusCoef, s.multipleValue, s.pointsPerCombo, s.dmgMultiplier};
        for (float* a : ef)
            for (int k = 0; k < 3; ++k) a[k] = b.f32();
        s.name = b.str();
        s.rank = b.str();
        if (!b.bad) w.spellInfos.push_back(std::move(s));
    }
    w.spellInfoIndex.clear();
    for (size_t i = 0; i < w.spellInfos.size(); ++i) w.spellInfoIndex[w.spellInfos[i].id] = (uint32_t)i;
    return !b.bad;
}

bool readSpellChain(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 65536) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t id = b.u32();
        SpellChainRow r;
        r.prev = b.u32(); r.first = b.u32(); r.rank = b.u8(); r.req = b.u32();
        if (!b.bad) w.spellChain[id] = r;
    }
    return !b.bad;
}

bool readTrainers(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 65536) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t entry = b.u32();
        TrainerInfo t;
        t.type = b.u8(); t.cls = b.u8(); t.race = b.u8(); t.spell = b.u32();
        const uint16_t m = b.u16();
        for (uint16_t k = 0; k < m && !b.bad; ++k) {
            TrainerLine l;
            l.spell = b.u32(); l.cost = b.u32(); l.reqSkill = b.u16(); l.reqSkillValue = b.u16(); l.reqLevel = b.u8();
            t.lines.push_back(l);
        }
        if (!b.bad) w.trainers[entry] = std::move(t);
    }
    return !b.bad;
}

bool readPlayerStats(Bin& b, WorldData& w) {
    uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint8_t race = b.u8(), cls = b.u8(), lvl = b.u8();
        LevelStats s;
        for (uint16_t& v : s.stat) v = b.u16();
        if (!b.bad) w.levelStats[((uint32_t)race << 16) | ((uint32_t)cls << 8) | lvl] = s;
    }
    n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint8_t cls = b.u8(), lvl = b.u8();
        ClassLevelStats c;
        c.hp = b.u16(); c.mana = b.u16();
        if (!b.bad) w.classStats[((uint32_t)cls << 8) | lvl] = c;
    }
    n = b.u32();
    if (b.bad || n > 1000) return false;
    w.xpForLevel.assign(256, 0);
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint8_t lvl = b.u8();
        w.xpForLevel[lvl] = b.u32();
    }
    return !b.bad;
}

// AGIR: two tables of (class, level, rate); the levels between two known ones are interpolated as vMaNGOS does
bool readAgilityRates(Bin& b, WorldData& w) {
    for (int t = 0; t < 2; ++t) {
        float (&tab)[12][61] = t == 0 ? w.critPerAgility : w.dodgePerAgility;
        const uint32_t n = b.u32();
        if (b.bad || n > 10000) return false;
        for (uint32_t i = 0; i < n && !b.bad; ++i) {
            const uint8_t cls = b.u8(), lvl = b.u8();
            const float rate = b.f32();
            if (cls < 12 && lvl >= 1 && lvl <= 60 && rate > 0) tab[cls][lvl] = rate;
        }
        for (int c = 1; c < 12; ++c) {
            int last = 0;
            for (int l = 1; l <= 60; ++l) {
                if (!tab[c][l]) continue;
                if (last && l - last > 1)
                    for (int k = last + 1; k < l; ++k)
                        tab[c][k] = tab[c][last] + (tab[c][l] - tab[c][last]) * (float)(k - last) / (float)(l - last);
                last = l;
            }
            for (int l = last + 1; last && l <= 60; ++l) tab[c][l] = tab[c][last];   // past the last known level
        }
    }
    return !b.bad;
}

// WoWVita step 3: SAFF (spell, effect, mask), SPRC (proc events), SKLA (spell -> skill)
bool readSpellAffect(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t sp = b.u32();
        const uint8_t eff = b.u8();
        const uint64_t lo = b.u32(), hi = b.u32();
        if (eff < 3) w.spellAffect[sp << 2 | eff] = lo | hi << 32;
    }
    return !b.bad;
}

bool readProcEvents(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t sp = b.u32();
        ProcEvent e;
        e.schoolMask = b.u8();
        e.family = b.u16();
        for (uint64_t& m : e.mask) { const uint64_t lo = b.u32(), hi = b.u32(); m = lo | hi << 32; }
        e.procFlags = b.u32(); e.procEx = b.u32();
        e.ppm = b.f32(); e.chance = b.f32(); e.cooldownMs = b.u32();
        if (!b.bad) w.procEvents[sp] = e;
    }
    return !b.bad;
}

bool readSkillAbilities(Bin& b, WorldData& w, bool v2) {
    const uint32_t n = b.u32();
    if (b.bad || n > 500000) return false;
    w.skillBySpell.clear();
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        SkillAbility a;
        a.spell = b.u32(); a.skill = b.u16(); a.learnOnGet = b.u8();
        a.raceMask = b.u32(); a.classMask = b.u32(); a.reqSkillValue = b.u16(); a.supersededBy = b.u32();
        if (v2) { a.minValue = b.u16(); a.maxValue = b.u16(); }
        if (!b.bad) w.skillBySpell.emplace(a.spell, a);
    }
    return !b.bad;
}

// step 4: STOT (spell, tool, tool), SKIN (creature skinning + loot), FISH (fishing loot + the zones' skill)
bool readSpellTotems(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t sp = b.u32(), t1 = b.u32(), t2 = b.u32();
        if (!b.bad) w.spellTotems[sp] = {t1, t2};
    }
    return !b.bad;
}

bool readLootTables(Bin& b, std::unordered_map<uint32_t, std::vector<LootItem>>& out) {
    const uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t id = b.u32();
        const uint8_t m = b.u8();
        std::vector<LootItem>& v = out[id];
        for (uint8_t k = 0; k < m && !b.bad; ++k) {
            LootItem li;
            li.item = b.u32(); li.chance = b.u16(); li.minCount = b.u8(); li.maxCount = b.u8();
            v.push_back(li);
        }
    }
    return !b.bad;
}

bool readSkinning(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t e = b.u32();
        SkinInfo si;
        si.lootId = b.u32(); si.typeFlags = b.u32();
        if (!b.bad) w.skinning[e] = si;
    }
    return readLootTables(b, w.skinLoot);
}

bool readFishing(Bin& b, WorldData& w) {
    if (!readLootTables(b, w.fishLoot)) return false;
    const uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t a = b.u32();
        const int16_t sv = (int16_t)b.u16();
        if (!b.bad) w.fishingSkill[a] = sv;
    }
    return !b.bad;
}

// WoWVita step 5: flight masters' nodes (with their mounts' displays), spell teleport targets, ships, mount displays
bool readTaxiNodes(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 10000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        TaxiNodeInfo t;
        t.id = b.u32(); t.map = b.u32(); t.x = b.f32(); t.y = b.f32(); t.z = b.f32();
        t.mountHorde = b.u32(); t.mountAlliance = b.u32();
        t.name = b.str();
        if (!b.bad) w.taxiNodes[t.id] = t;
    }
    return !b.bad;
}

bool readSpellTargets(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t id = b.u32();
        SpellTarget t;
        t.map = b.u32(); t.x = b.f32(); t.y = b.f32(); t.z = b.f32(); t.o = b.f32();
        if (!b.bad) w.spellTargets[id] = t;
    }
    return !b.bad;
}

bool readPageTexts(Bin& b, WorldData& w) {   // PGTX: page_text (books, signs): entry, next page, text
    const uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t id = b.u32(), next = b.u32();
        std::string t = b.str();
        if (!b.bad) w.pageTexts[id] = {std::move(t), next};
    }
    return !b.bad;
}

bool readTransports(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 1000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        TransportInfo t;
        t.entry = b.u32(); t.periodMs = b.u32(); t.name = b.str();
        if (!b.bad) w.transports.push_back(t);
    }
    return !b.bad;
}

bool readMountDisplays(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t e = b.u32(), d = b.u32();
        if (!b.bad) w.mountDisplays[e] = d;
    }
    return !b.bad;
}

bool readTaxiTransitions(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        TaxiTransition t;
        t.inPath = b.u32(); t.outPath = b.u32(); t.inNode = b.u32(); t.outNode = b.u32();
        if (!b.bad) w.taxiTransitions[((uint64_t)t.inPath << 32) | t.outPath] = t;
    }
    return !b.bad;
}

// ---- WoWVita step 7: dungeons
bool readAreaTeleports(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 10000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t id = b.u32();
        AreaTeleport t;
        t.reqLevel = b.u16(); t.condition = b.u32(); t.map = b.u32();
        t.x = b.f32(); t.y = b.f32(); t.z = b.f32(); t.o = b.f32();
        t.name = b.str(); t.message = b.str();
        if (!b.bad) w.areaTeleports[id] = std::move(t);
    }
    return !b.bad;
}

bool readMapInfo(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 10000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t id = b.u32();
        MapInfo m;
        m.parent = b.u32(); m.type = b.u8(); m.linkedZone = b.u32(); m.playerLimit = b.u16(); m.resetDelay = b.u32();
        m.ghostMap = b.i32(); m.ghostX = b.f32(); m.ghostY = b.f32(); m.name = b.str();
        if (!b.bad) w.mapInfo[id] = std::move(m);
    }
    return !b.bad;
}

bool readGraveyards(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        GraveyardLink g;
        g.safeLoc = b.u32(); g.zone = b.u32(); g.faction = b.u32();
        if (!b.bad) w.graveyards.push_back(g);
    }
    return !b.bad;
}

// WoWVita: the weather chances of each zone (game_weather)
bool readWeather(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 10000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t zone = b.u32();
        ZoneWeather z;
        for (auto& season : z.chance) for (uint8_t& c : season) c = b.u8();
        if (!b.bad) w.weather[zone] = z;
    }
    return !b.bad;
}

// parity pass: level ranges (entry, max level, health / mana at it)
bool readCreatureLevels(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 200000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        CreatureLevelRange r;
        const uint32_t e = b.u32();
        r.maxLevel = b.u16(); r.hpMax = b.u32(); r.manaMax = b.u32();
        if (!b.bad) w.creatureLevels[e] = r;
    }
    return !b.bad;
}

bool readCreatureExtra(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 200000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        CreatureExtra x;
        const uint32_t e = b.u32();
        x.family = b.u8();
        for (uint32_t& s : x.spells) s = b.u32();
        for (int16_t& r : x.resist) r = (int16_t)b.u16();
        if (!b.bad) w.creatureExtra[e] = x;
    }
    return !b.bad;
}

bool readPetLevels(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 500000) return false;
    // Rows written before the damage columns are 37 bytes; with dmg_min/dmg_max trailing, 45.
    // The section length says which (a shipped pack with no rows at all reads as either).
    const size_t rowBytes = n && b.n - b.pos >= (size_t)n * 45 ? 45 : 37;
    if (b.n - b.pos < (size_t)n * rowBytes) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t e = b.u32();
        const uint8_t l = b.u8();
        PetLevelStats s;
        s.hp = b.u32(); s.mana = b.u32(); s.armor = b.u32(); s.str = b.u32(); s.agi = b.u32(); s.sta = b.u32(); s.inte = b.u32(); s.spi = b.u32();
        if (rowBytes == 45) { s.dmgMin = b.f32(); s.dmgMax = b.f32(); }
        if (!b.bad) w.petLevelStats[(e << 8) | l] = s;
    }
    return !b.bad;
}

bool readPetCreateSpells(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t e = b.u32();
        std::array<uint32_t, 4> s{};
        for (uint32_t& v : s) v = b.u32();
        if (!b.bad) w.petCreateSpells[e] = s;
    }
    return !b.bad;
}

bool readExploreQuests(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t t = b.u32(), q = b.u32();
        if (!b.bad) w.exploreQuests[t].push_back(q);
    }
    return !b.bad;
}

// ---- WoWVita step 7: reputation
bool readFactionEntries(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 10000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        FactionEntryInfo f;
        f.id = b.u32(); f.repListId = b.i32();
        for (auto& v : f.raceMask) v = b.u32();
        for (auto& v : f.classMask) v = b.u32();
        for (auto& v : f.base) v = b.i32();
        for (auto& v : f.flags) v = b.u32();
        f.team = b.u32(); f.name = b.str();
        if (b.bad) break;
        if (f.repListId >= 0 && f.repListId < kRepListMax) w.factionByRepList[(size_t)f.repListId] = f.id;
        w.factionEntries[f.id] = std::move(f);
    }
    return !b.bad;
}

bool readOnKillRep(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t e = b.u32();
        OnKillRep r;
        for (int k = 0; k < 2; ++k) { r.faction[k] = b.u32(); r.maxRank[k] = b.u8(); r.teamAward[k] = b.u8(); r.value[k] = b.i32(); }
        r.teamDependent = b.u8();
        if (!b.bad) w.onKillRep[e] = r;
    }
    return !b.bad;
}

bool readRepSpillover(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 10000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t f = b.u32();
        RepSpillover s;
        for (int k = 0; k < 4; ++k) { s.faction[k] = b.u32(); s.rate[k] = b.f32(); s.rank[k] = b.u8(); }
        if (!b.bad) w.repSpillover[f] = s;
    }
    return !b.bad;
}

bool readQuestRep(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t q = b.u32();
        QuestRep r;
        for (int k = 0; k < 5; ++k) { r.rewFaction[k] = b.u32(); r.rewValue[k] = b.i32(); }
        r.minFaction = b.u32(); r.minValue = b.i32(); r.maxFaction = b.u32(); r.maxValue = b.i32();
        r.objFaction = b.u32(); r.objValue = b.i32();
        if (!b.bad) w.questRep[q] = r;
    }
    return !b.bad;
}

bool readItemRep(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t it = b.u32();
        ItemRep r;
        r.faction = b.u32(); r.rank = b.u8();
        if (!b.bad) w.itemRep[it] = r;
    }
    return !b.bad;
}

// ---- WoWVita step 6: creature AI
bool readCreatureAI(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 200000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t e = b.u32();
        CreatureAIInfo c;
        c.spellList = b.u32(); c.aiName = b.u8();
        c.detection = b.f32(); c.callForHelp = b.f32(); c.leash = b.f32();
        c.movementType = b.u8(); c.civilian = b.u8();
        c.flagsExtra = b.u32(); c.unitFlags = b.u32(); c.mechanicImmune = b.u32(); c.schoolImmune = b.u32();
        c.regeneration = b.u8(); c.walkSpeed = b.f32();
        const uint8_t na = b.u8();
        for (uint8_t k = 0; k < na && !b.bad; ++k) c.auras.push_back(b.u32());
        if (!b.bad) w.creatureAI[e] = std::move(c);
    }
    w.hasCreatureAI = !b.bad;
    return !b.bad;
}

bool readSpawnExtra(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 2000000 || !b.plausible(n, 9)) return false;
    w.spawnExtra.resize(n);
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        SpawnExtra& x = w.spawnExtra[i];
        x.guid = b.u32(); x.wander = b.f32(); x.moveType = b.u8();
        w.spawnByGuid[x.guid] = i;
    }
    return !b.bad;
}

bool readSpellLists(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t id = b.u32();
        const uint8_t k = b.u8();
        std::vector<AISpellEntry> v;
        for (uint8_t j = 0; j < k && !b.bad; ++j) {
            AISpellEntry a;
            a.spell = b.u32(); a.chance = b.u8(); a.target = b.u8(); a.param1 = b.u32(); a.param2 = b.u32(); a.flags = b.u32();
            a.initMin = b.u32(); a.initMax = b.u32(); a.repeatMin = b.u32(); a.repeatMax = b.u32();
            v.push_back(a);
        }
        if (!b.bad) w.spellLists[id] = std::move(v);
    }
    return !b.bad;
}

bool readEventAI(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 200000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        EventAIEvent e;
        e.id = b.u32(); e.creature = b.u32(); e.condition = b.u32(); e.type = b.u8(); e.invPhaseMask = b.u32();
        e.chance = b.u8(); e.flags = b.u8();
        for (int k = 0; k < 4; ++k) e.p[k] = b.i32();
        for (int k = 0; k < 3; ++k) e.action[k] = b.u32();
        if (!b.bad) w.eventAI[e.creature].push_back(e);
    }
    return !b.bad;
}

bool readScripts(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 500000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint8_t kind = b.u8();
        const uint32_t id = b.u32();
        ScriptStep s;
        s.delay = b.u32(); s.command = b.u16();
        for (int k = 0; k < 4; ++k) s.datalong[k] = b.u32();
        s.targetParam1 = b.u32(); s.targetParam2 = b.u32(); s.targetType = b.u8(); s.dataFlags = b.u32();
        for (int k = 0; k < 4; ++k) s.dataint[k] = b.i32();
        s.x = b.f32(); s.y = b.f32(); s.z = b.f32(); s.o = b.f32();
        s.condition = b.u32();
        if (!b.bad) (kind ? w.genericScripts : w.aiScripts)[id].push_back(s);
    }
    for (auto* m : {&w.aiScripts, &w.genericScripts})
        for (auto& kv : *m) std::stable_sort(kv.second.begin(), kv.second.end(), [](const ScriptStep& a, const ScriptStep& c) { return a.delay < c.delay; });
    return !b.bad;
}

// batch B: the other script tables (kinds 1..8: 1 the generic_scripts EVSC lacks)
bool readScripts2(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 500000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint8_t kind = b.u8();
        const uint32_t id = b.u32();
        ScriptStep s;
        s.delay = b.u32(); s.command = b.u16();
        for (int k = 0; k < 4; ++k) s.datalong[k] = b.u32();
        s.targetParam1 = b.u32(); s.targetParam2 = b.u32(); s.targetType = b.u8(); s.dataFlags = b.u32();
        for (int k = 0; k < 4; ++k) s.dataint[k] = b.i32();
        s.x = b.f32(); s.y = b.f32(); s.z = b.f32(); s.o = b.f32();
        s.condition = b.u32();
        if (b.bad) break;
        if (kind == 1) w.genericScripts[id].push_back(s);
        else if (kind >= 2 && kind < w.dbScripts.size()) w.dbScripts[kind][id].push_back(s);
    }
    auto byDelay = [](const ScriptStep& a, const ScriptStep& c) { return a.delay < c.delay; };
    for (auto& kv : w.genericScripts) std::stable_sort(kv.second.begin(), kv.second.end(), byDelay);
    for (auto& m : w.dbScripts)
        for (auto& kv : m) std::stable_sort(kv.second.begin(), kv.second.end(), byDelay);
    return !b.bad;
}

bool readConditions(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t id = b.u32();
        ConditionDef c;
        c.type = b.i32();
        for (int k = 0; k < 4; ++k) c.v[k] = b.i32();
        c.flags = b.u8();
        if (!b.bad) w.conditions[id] = c;
    }
    return !b.bad;
}

bool readWaypoints2(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 200000) return false;
    w.waypointsByGuid.clear();
    w.waypointsByEntry.clear();
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint8_t kind = b.u8();
        const uint32_t key = b.u32();
        const uint16_t k = b.u16();
        std::vector<WaypointNode> v;
        for (uint16_t j = 0; j < k && !b.bad; ++j) {
            WaypointNode p;
            p.x = b.f32(); p.y = b.f32(); p.z = b.f32(); p.o = b.f32(); p.waitMs = b.u32(); p.script = b.u32();
            v.push_back(p);
        }
        if (b.bad) break;
        (kind == 0 ? w.waypointsByGuid : kind == 1 ? w.waypointsByEntry : w.waypointsSpecial)[key] = std::move(v);
    }
    return !b.bad;
}

bool readGossip(Bin& b, WorldData& w) {
    uint32_t n = b.u32();
    if (b.bad || n > 200000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t e = b.u32(); w.gossipMenuOf[e] = b.u32(); }
    n = b.u32();
    if (b.bad || n > 200000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t m = b.u32();
        GossipMenuRow r;
        r.text = b.u32(); r.script = b.u32(); r.condition = b.u32();
        if (!b.bad) w.gossipMenus[m].push_back(r);
    }
    n = b.u32();
    if (b.bad || n > 200000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        GossipOptionDef o;
        o.menu = b.u32(); o.id = b.u32(); o.icon = b.u8(); o.text = b.str(); o.optionId = b.u32(); o.npcFlag = b.u32();
        o.actionMenu = b.i32(); o.script = b.u32(); o.boxCoded = b.u8(); o.boxMoney = b.u32(); o.boxText = b.str();
        o.condition = b.u32();
        if (!b.bad) w.gossipOptions[o.menu].push_back(std::move(o));
    }
    n = b.u32();
    if (b.bad || n > 200000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t id = b.u32();
        NpcTextDef t;
        for (int k = 0; k < 8; ++k) { t.broadcast[k] = b.u32(); t.prob[k] = b.f32(); }
        if (!b.bad) w.npcTexts[id] = t;
    }
    // parity r13: a trailing npc_gossip block (spawn guid -> npc_text id), the greeting of a
    // creature with no gossip menu of its own; older packs end here and carry none
    if (!b.bad && b.remaining() >= 4) {
        n = b.u32();
        if (b.bad || n > 200000 || !b.plausible(n, 8)) return false;
        for (uint32_t i = 0; i < n && !b.bad; ++i) {
            const uint32_t guid = b.u32(), text = b.u32();
            if (!b.bad && guid && text) w.npcGossipText[guid] = text;
        }
    }
    return !b.bad;
}

bool readHooks(Bin& b, WorldData& w) {
    uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t q = b.u32();
        QuestHooks h;
        h.start = b.u32(); h.complete = b.u32();
        for (uint32_t& s : h.spellCast) s = b.u32();
        if (!b.bad) w.questHooks[q] = h;
    }
    n = b.u32();
    if (b.bad || n > 1000000 || !b.plausible(n, 4)) return false;
    w.goSpawnGuid.resize(n);
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        w.goSpawnGuid[i] = b.u32();
        if (w.goSpawnGuid[i]) w.goSpawnByGuid[w.goSpawnGuid[i]] = i;
    }
    return !b.bad;
}

bool readEscorts(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 10000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t e = b.u32();
        EscortDef d;
        d.quest = b.u32(); d.faction = b.u32();
        const uint16_t k = b.u16();
        for (uint16_t j = 0; j < k && !b.bad; ++j) {
            WaypointNode p;
            p.x = b.f32(); p.y = b.f32(); p.z = b.f32(); p.waitMs = b.u32();
            p.o = 100.0f;   // Q5: escort waypoints carry no orientation - keep facing the way it walked, not east
            d.path.push_back(p);
        }
        if (!b.bad && !d.path.empty()) w.escorts[e].push_back(std::move(d));
    }
    return !b.bad;
}

bool readItems3(Bin& b, WorldData& w) {
    uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t e = b.u32();
        ItemExtra x;
        x.disenchant = b.u32(); x.flags = b.u32(); x.lock = b.u32();
        for (float& v : x.ppm) v = b.f32();
        if (!b.bad) w.itemExtra[e] = x;
    }
    for (auto* m : {&w.itemLoot, &w.disenchantLoot}) {
        n = b.u32();
        if (b.bad || n > 100000) return false;
        for (uint32_t i = 0; i < n && !b.bad; ++i) {
            const uint32_t id = b.u32();
            const uint8_t k = b.u8();
            std::vector<LootItem> v;
            for (uint8_t j = 0; j < k && !b.bad; ++j) {
                LootItem li;
                li.item = b.u32(); li.chance = b.u16(); li.minCount = b.u8(); li.maxCount = b.u8(); li.group = b.u8();
                v.push_back(li);
            }
            if (!b.bad) (*m)[id] = std::move(v);
        }
    }
    return !b.bad;
}

bool readEnchantData(Bin& b, WorldData& w) {
    uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t s = b.u32(); w.enchantCharges[s] = b.u16(); }
    n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t s = b.u32(); w.enchantPpm[s] = b.f32(); }
    return !b.bad;
}

bool readQuestMail(Bin& b, WorldData& w) {
    uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t q = b.u32();
        WorldData::QuestMail m;
        m.mailTemplate = b.u32(); m.delaySecs = b.u32(); m.money = b.u32();
        if (!b.bad) w.questMail[q] = m;
    }
    n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t t = b.u32();
        const uint8_t k = b.u8();
        std::vector<LootItem> v;
        for (uint8_t j = 0; j < k && !b.bad; ++j) {
            LootItem li;
            li.item = b.u32(); li.chance = b.u16(); li.minCount = b.u8(); li.maxCount = b.u8(); li.group = b.u8();
            v.push_back(li);
        }
        if (!b.bad) w.mailLoot[t] = std::move(v);
    }
    return !b.bad;
}

bool readEscortScripts(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 10000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t e = b.u32();
        EscortDef x;
        x.run = b.u8();
        const uint16_t np = b.u16();
        for (uint16_t k = 0; k < np && !b.bad; ++k) x.pointIds.push_back(b.u32());
        for (auto* l : {&x.startTexts, &x.aggroTexts}) { const uint8_t c = b.u8(); for (uint8_t k = 0; k < c && !b.bad; ++k) l->push_back(b.u32()); }
        const uint16_t na = b.u16();
        for (uint16_t k = 0; k < na && !b.bad; ++k) {
            EscortAction a;
            a.point = b.u32(); a.kind = b.u8(); a.a = b.u32(); a.x = b.f32(); a.y = b.f32(); a.z = b.f32(); a.o = b.f32();
            x.actions.push_back(a);
        }
        if (b.bad) break;
        auto it = w.escorts.find(e);   // (ESCT came first: the same actions for each of its quests)
        if (it != w.escorts.end())
            for (EscortDef& d : it->second) { d.pointIds = x.pointIds; d.run = x.run; d.startTexts = x.startTexts; d.aggroTexts = x.aggroTexts; d.actions = x.actions; }
    }
    return !b.bad;
}

bool readCppHooks(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 10000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        WorldData::QuestHook h;
        h.kind = b.u8(); h.id = b.u32(); h.quest = b.u32(); h.text = b.str();
        if (!b.bad) w.cppQuestHooks.push_back(std::move(h));
    }
    return !b.bad;
}

bool readTexts(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 200000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t id = b.u32();
        BroadcastText t;
        t.male = b.str(); t.female = b.str(); t.chatType = b.u8(); t.language = b.u32(); t.emote = b.u32();
        if (auto sn = w.textSounds.find(id); sn != w.textSounds.end()) t.sound = sn->second;   // pack2: BTSN read before this section
        if (!b.bad) w.texts[id] = std::move(t);
    }
    return !b.bad;
}

// LTXT: translations of the pack's English strings (tools/offline_data/localized_text.py):
// u32 version (1), u32 count, count x { u8 lang, u8 surface, u8 field, u8 reserved, u64 id,
// u16 length, UTF-8 bytes }. Lang/surface/field are offline_core.hpp's LocSurface/LocField and
// the ui language index (0 en, 1 ru, 2 es, 3 de, 4 fr, 5 pt). Defensive by design: a pack must
// never fail to load over its translations, so an unknown version is ignored, a truncated tail
// keeps the records read so far, and anything missing falls back to the English base text at
// serve time. Rows are still validated before they are stored: an unknown surface/field, an
// embedded NUL (which would misalign every field after it in the packet that serves the text),
// or a repeat of a key already read from this same section is dropped, so a damaged file can
// neither shadow a good row nor break the wire. A later section/file may still replace a row
// from an earlier one (the bundled per-language file merges over the pack's LTXT).
// Only the rows of 'wantLang' are kept (every row when it is < 0): the player reads one language,
// and all of them together are 56 MB of the Vita's heap. Returns how many, so a file holding only
// other languages does not count as merged and block the fallback copy.
size_t readLocalizedTexts(Bin& b, WorldData& w, int wantLang = -1) {
    const uint32_t version = b.u32(), n = b.u32();
    if (b.bad || version != 1 || n > 2000000) return 0;   // not ours to read: stay English
    // Reserve for the rows the bytes present could actually hold (14 bytes minimum each),
    // never for the claimed count alone: a tiny file claiming 2M rows allocates for ~none.
    const size_t plausible = std::min<size_t>(n, b.remaining() / 14);
    if (wantLang < 0) w.locReserve(w.locTextCount() + plausible);
    // The rows read so far, as record offsets + 1 in an open-addressed table. One block on purpose: a node per
    // row, freed at the end, left a hole in the heap beside each of the 338,000 texts (#358).
    size_t slots = 16;
    while (slots < plausible + plausible / 2) slots *= 2;
    std::vector<uint32_t> seen(slots, 0);
    auto keyAt = [&](size_t at) {
        const uint8_t* r = b.p + at;
        WorldData::LocKey k;
        k.lang = r[0]; k.surface = r[1]; k.field = r[2];
        for (int j = 0; j < 8; ++j) k.id |= (uint64_t)r[4 + j] << (8 * j);
        return k;
    };
    size_t merged = 0;
    for (uint32_t i = 0; i < n; ++i) {
        if (b.remaining() < 14) break;                      // truncated: keep the valid prefix
        const size_t record = b.pos;
        const uint8_t lang = b.u8(), surface = b.u8(), field = b.u8();
        b.u8();                                              // reserved
        const uint64_t id = (uint64_t)b.u32() | ((uint64_t)b.u32() << 32);
        const uint16_t len = b.u16();
        if (len > 4000 || b.remaining() < len) break;
        const char* bytes = (const char*)b.p + b.pos;
        b.pos += len;
        if (!len || lang == 0 || lang >= kLocLangCount || (wantLang >= 0 && lang != wantLang) ||
            surface < (uint8_t)LocSurface::Quest || surface > (uint8_t)LocSurface::QuestGreeting ||
            field < (uint8_t)LocField::Name || field > (uint8_t)LocField::Greeting ||
            std::memchr(bytes, '\0', len))
            continue;
        const WorldData::LocKey key{id, surface, field, lang};
        size_t slot = WorldData::LocKeyHash{}(key) & (slots - 1);
        while (seen[slot] && !(keyAt(seen[slot] - 1) == key)) slot = (slot + 1) & (slots - 1);
        if (seen[slot]) continue;                            // first row in the section wins
        seen[slot] = (uint32_t)record + 1;
        w.addLocText((LocSurface)surface, id, (LocField)field, (int)lang, std::string(bytes, len));
        ++merged;
    }
    return merged;
}

bool readWaypoints(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 200000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint8_t kind = b.u8();
        const uint32_t key = b.u32();
        const uint16_t k = b.u16();
        std::vector<WaypointNode> v;
        for (uint16_t j = 0; j < k && !b.bad; ++j) {
            WaypointNode p;
            p.x = b.f32(); p.y = b.f32(); p.z = b.f32(); p.o = b.f32(); p.waitMs = b.u32();
            v.push_back(p);
        }
        if (!b.bad) (kind ? w.waypointsByEntry : w.waypointsByGuid)[key] = std::move(v);
    }
    return !b.bad;
}

bool readGroups(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 200000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        GroupMember m;
        m.leader = b.u32();
        const uint32_t member = b.u32();
        m.dist = b.f32(); m.angle = b.f32(); m.flags = b.u32();
        if (!b.bad) { w.groups[member] = m; if (m.leader) { w.groupLeaders.insert(m.leader);
            if (m.flags & 0x001u) w.formationLeaders.insert(m.leader); } }   // OPTION_FORMATION_MOVE
    }
    return !b.bad;
}

bool readLinks(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 200000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t g = b.u32();
        CreatureLink l;
        l.master = b.u32(); l.flag = b.u32();
        if (!b.bad) w.links[g] = l;
    }
    return !b.bad;
}

bool readAddons(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 500000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t g = b.u32();
        CreatureAddon a;
        a.mount = b.u32(); a.stand = b.u8(); a.sheath = b.u8(); a.emote = b.u32();
        const uint8_t na = b.u8();
        for (uint8_t k = 0; k < na && !b.bad; ++k) a.auras.push_back(b.u32());
        if (!b.bad) w.addons[g] = std::move(a);
    }
    return !b.bad;
}

bool readFactionTemplates(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        FactionTpl f;
        f.id = b.u32(); f.faction = b.u32(); f.flags = b.u32(); f.ourMask = b.u32(); f.friendlyMask = b.u32(); f.hostileMask = b.u32();
        for (int k = 0; k < 4; ++k) f.enemies[k] = b.u32();
        for (int k = 0; k < 4; ++k) f.friends[k] = b.u32();
        if (!b.bad) w.factionTemplates[f.id] = f;
    }
    return !b.bad;
}

bool readCreateInfo(Bin& b, WorldData& w) {
    uint32_t n = b.u32();
    if (b.bad || n > 1000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint8_t race = b.u8(), cls = b.u8();
        CreateInfo c;
        c.map = b.u32(); c.zone = b.u32(); c.x = b.f32(); c.y = b.f32(); c.z = b.f32(); c.o = b.f32();
        c.known = true;
        if (!b.bad) w.createInfo[((uint32_t)race << 8) | cls] = c;
    }
    n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint8_t race = b.u8(), cls = b.u8();
        const uint32_t sp = b.u32();
        if (!b.bad) w.createSpells[((uint32_t)race << 8) | cls].push_back(sp);
    }
    n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint8_t race = b.u8(), cls = b.u8();
        CreateItem it;
        it.item = b.u32(); it.amount = b.u8();
        if (!b.bad) w.createItems[((uint32_t)race << 8) | cls].push_back(it);
    }
    n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint8_t race = b.u8(), cls = b.u8();
        CreateAction a;
        a.button = b.u8(); a.action = b.u32(); a.type = b.u8();
        if (!b.bad) w.createActions[((uint32_t)race << 8) | cls].push_back(a);
    }
    return !b.bad;
}

bool readItemStats(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 100000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t entry = b.u32();
        ItemStats s;
        for (int k = 0; k < 10; ++k) { s.statType[k] = b.u8(); s.statValue[k] = (int32_t)b.u32(); }
        for (int k = 0; k < 5; ++k) { s.dmgMin[k] = b.f32(); s.dmgMax[k] = b.f32(); s.dmgType[k] = b.u8(); }
        for (int32_t& v : s.resist) v = (int32_t)b.u32();
        s.block = b.u32(); s.rangeMod = b.f32(); s.ammoType = b.u8();
        for (ItemSpell& sp : s.spells) {
            sp.spell = b.u32(); sp.trigger = b.u8(); sp.charges = (int32_t)b.u32(); sp.cooldown = (int32_t)b.u32();
            sp.category = b.u32(); sp.categoryCooldown = (int32_t)b.u32();
        }
        s.allowableClass = b.u32(); s.allowableRace = b.u32();
        s.requiredSkill = b.u16(); s.requiredSkillRank = b.u16(); s.bonding = b.u8();
        s.setId = b.u32(); s.maxDurability = b.u32(); s.sheath = b.u8();
        s.startQuest = b.u32(); s.pageText = b.u32(); s.lockId = b.u32();
        s.foodType = b.u8(); s.flags = b.u32(); { const uint32_t cs = b.u32(); s.containerSlots = cs & 0xFF; s.bagFamily = cs >> 8; }
        if (!b.bad) w.itemStats[entry] = s;
    }
    return !b.bad;
}

bool readQuestLoot(Bin& b, WorldData& w) {
    uint32_t n = b.u32();
    if (b.bad || n > 65536) return false;
    w.questLoot.clear();
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t lid = b.u32();
        LootItem it;
        it.item = b.u32();
        it.chance = b.u16();
        it.minCount = b.u16();
        it.maxCount = b.u16();
        if (!b.bad) w.questLoot[lid].push_back(it);
    }
    return !b.bad;
}

bool readBots(Bin& b, WorldData& w) {
    uint8_t n = b.u8();
    if (b.bad || n == 0 || n > kMaxParty) return false;
    for (int i = 0; i < kMaxParty; ++i) w.bots[(size_t)i] = BotTemplate();
    for (uint8_t i = 0; i < n && !b.bad; ++i) {
        BotTemplate t;
        t.name = b.str();
        t.race = b.u8(); t.cls = b.u8(); t.gender = b.u8();
        t.skin = b.u8(); t.face = b.u8(); t.hairStyle = b.u8(); t.hairColor = b.u8(); t.facialHair = b.u8();
        t.role = (Role)b.u8();
        t.level = b.u16();
        t.hp = b.u32();
        t.power = b.u32();
        t.powerType = b.u8();
        t.displayId = b.u32();
        t.spellCount = b.u8();
        if (t.spellCount > t.spells.size()) return false;
        for (uint8_t k = 0; k < t.spellCount; ++k) t.spells[k] = b.u32();
        for (int k = 0; k < 19; ++k) t.equipment[(size_t)k] = b.u32();
        t.followDistance = b.f32();
        if (!b.bad) w.bots[(size_t)i] = std::move(t);
    }
    return !b.bad;
}

bool readVendors(Bin& b, WorldData& w) {   // WoWVita
    uint32_t n = b.u32();
    if (b.bad || n > 16384) return false;
    w.vendors.clear();
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t entry = b.u32();
        const uint16_t count = b.u16();
        if (b.bad || count > 255) return false;
        std::vector<VendorGoods> goods;
        for (uint16_t k = 0; k < count && !b.bad; ++k) {
            VendorGoods v;
            v.item = b.u32();
            v.buyCount = b.u16();
            if (!v.buyCount) v.buyCount = 1;
            goods.push_back(v);
        }
        if (!b.bad) w.vendors[entry] = std::move(goods);
    }
    return !b.bad;
}

bool readHostility(Bin& b, WorldData& w) {
    uint32_t n = b.u32();
    if (b.bad || n > 65536) return false;
    w.hostility.clear();
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        HostilePair p;
        p.a = b.u32();
        p.b = b.u32();
        if (!b.bad) w.hostility.push_back(p);
    }
    return !b.bad;
}

}  // namespace

// ---------------------------------------------------------------- lookups
template <typename V, typename F>
static void reindex(std::unordered_map<uint32_t, uint32_t>& idx, const V& v, F key) {
    if (idx.size() == v.size()) return;
    idx.clear();
    idx.reserve(v.size());
    for (uint32_t i = 0; i < (uint32_t)v.size(); ++i) idx.emplace(key(v[i]), i);   // (the first one wins, as before)
}
const CreatureTemplate* WorldData::creature(uint32_t entry) const {
    reindex(creatureIdx_, creatures, [](const CreatureTemplate& c) { return c.entry; });
    auto it = creatureIdx_.find(entry);
    return it == creatureIdx_.end() ? nullptr : &creatures[it->second];
}
const LootTable* WorldData::lootTable(uint32_t id) const {
    reindex(lootIdx_, loot, [](const LootTable& t) { return t.id; });
    auto it = lootIdx_.find(id);
    return it == lootIdx_.end() ? nullptr : &loot[it->second];
}
const ItemTemplate* WorldData::item(uint32_t entry) const {
    reindex(itemIdx_, items, [](const ItemTemplate& i) { return i.entry; });
    auto it = itemIdx_.find(entry);
    return it == itemIdx_.end() ? nullptr : &items[it->second];
}
const SpellDef* WorldData::spell(uint32_t id) const {
    for (const SpellDef& s : spells)
        if (s.id == id) return &s;
    return nullptr;
}
bool WorldData::hostile(uint32_t a, uint32_t b) const {
    if (!a || !b || a == b) return false;
    if (hostileIdxFor_ != hostility.size()) {
        hostileIdx_.clear();
        neutralIdx_.clear();
        for (const HostilePair& p : hostility) {
            const uint32_t a = p.a & ~kNeutralFlag;
            auto& set = (p.a & kNeutralFlag) ? neutralIdx_ : hostileIdx_;
            set.insert(((uint64_t)a << 32) | p.b);
            set.insert(((uint64_t)p.b << 32) | a);
        }
        hostileIdxFor_ = hostility.size();
    }
    return hostileIdx_.count(((uint64_t)a << 32) | b) != 0;
}
bool WorldData::attackable(uint32_t a, uint32_t b) const {
    if (!a || !b || a == b) return false;
    if (hostile(a, b)) return true;   // (also builds the indexes)
    return neutralIdx_.count(((uint64_t)a << 32) | b) != 0;
}

// ---------------------------------------------------------------- validation
std::vector<std::string> WorldData::validate() const {
    std::vector<std::string> r;
    auto err = [&](const std::string& s) { if (r.size() < 200) r.push_back(s); };
    if (name.empty()) err("INFO: the pack has no name");
    if (spawnX == 0 && spawnY == 0 && spawnZ == 0) err("INFO: the spawn point is (0,0,0)");

    std::unordered_map<uint32_t, int> creatureIds;
    for (const CreatureTemplate& c : creatures) {
        if (!c.entry) err("CREA: entry 0");
        if (!creatureIds.emplace(c.entry, 1).second) err("CREA: duplicate entry " + std::to_string(c.entry));
        if (c.name.empty()) err("CREA " + std::to_string(c.entry) + ": empty name");
        if (c.maxLevel < c.minLevel) err("CREA " + std::to_string(c.entry) + ": maxLevel < minLevel");
        if (c.dmgMax < c.dmgMin) err("CREA " + std::to_string(c.entry) + ": dmgMax < dmgMin");
        if (c.attackMs < 500) err("CREA " + std::to_string(c.entry) + ": attackMs < 500");
        if (c.lootId && !lootTable(c.lootId)) err("CREA " + std::to_string(c.entry) + ": unknown loot table " + std::to_string(c.lootId));
        for (uint8_t i = 0; i < c.abilityCount; ++i)
            if (!spell(c.abilities[i])) err("CREA " + std::to_string(c.entry) + ": unknown ability " + std::to_string(c.abilities[i]));
    }
    for (const auto& [entry, spellId] : creatureSpawnSpells) {
        if (!creature(entry)) err("CSPR: unknown creature entry " + std::to_string(entry));
        if (!spell(spellId) && !spellInfo(spellId)) err("CSPR " + std::to_string(entry) + ": unknown spell " + std::to_string(spellId));
    }
    for (const Spawn& s : spawns)
        if (!creature(s.entry)) err("SPWN: unknown creature entry " + std::to_string(s.entry));

    for (const LootTable& t : loot)
        for (const LootItem& i : t.items) {
            if (!item(i.item)) err("LOOT " + std::to_string(t.id) + ": unknown item " + std::to_string(i.item));
            if (i.chance > 10000) err("LOOT " + std::to_string(t.id) + ": chance > 10000");
            if (i.maxCount < i.minCount || i.minCount == 0) err("LOOT " + std::to_string(t.id) + ": bad count range");
        }

    std::unordered_map<uint32_t, int> spellIds;
    for (const SpellDef& s : spells) {
        if (!spellIds.emplace(s.id, 1).second) err("SPEL: duplicate id " + std::to_string(s.id));
        if (s.name.empty()) err("SPEL " + std::to_string(s.id) + ": empty name");
        if (s.maxRange < s.minRange) err("SPEL " + std::to_string(s.id) + ": maxRange < minRange");
        if (s.amountMax < s.amountMin) err("SPEL " + std::to_string(s.id) + ": amountMax < amountMin");
        if (s.kind == SpellKind::Dot && (!s.durationMs || !s.tickMs)) err("SPEL " + std::to_string(s.id) + ": DoT without duration/tick");
        if ((s.kind == SpellKind::Dot || s.kind == SpellKind::Buff) && s.durationMs > 3600000u)
            err("SPEL " + std::to_string(s.id) + ": duration over one hour");
    }

    for (const QuestDef& q : quests) {
        if (q.basics) continue;
        for (uint32_t gv : q.givers)
            if (!creature(gv)) err("QUES " + std::to_string(q.id) + ": unknown giver " + std::to_string(gv));
        for (int k = 0; k < 4; ++k) {
            if (q.killEntry[(size_t)k] && q.killCount[(size_t)k] && !(q.killEntry[(size_t)k] & 0x80000000u) &&
                !creature(q.killEntry[(size_t)k]))
                err("QUES " + std::to_string(q.id) + ": unknown kill target " + std::to_string(q.killEntry[(size_t)k]));
            if (q.reqItem[(size_t)k] && !item(q.reqItem[(size_t)k]))
                err("QUES " + std::to_string(q.id) + ": unknown item target " + std::to_string(q.reqItem[(size_t)k]));
        }
    }

    int botCount = 0;
    for (const BotTemplate& b : bots) {
        if (b.name.empty()) continue;
        ++botCount;
        if (b.race < 1 || b.race > 10) err("BOTS: bad race for " + b.name);
        if (b.cls < 1 || b.cls > 11) err("BOTS: bad class for " + b.name);
        if (b.hp == 0) err("BOTS: zero health for " + b.name);
        for (uint8_t i = 0; i < b.spellCount; ++i)
            if (!spell(b.spells[i])) err("BOTS " + b.name + ": unknown spell " + std::to_string(b.spells[i]));
        for (uint32_t e : b.equipment)
            if (e && !item(e)) err("BOTS " + b.name + ": unknown equipment item " + std::to_string(e));
    }
    if (botCount != kMaxParty) err("BOTS: expected exactly four templates, found " + std::to_string(botCount));

    for (const HostilePair& p : hostility) {
        if (!p.a || !p.b) err("HOST: faction 0");
        if ((p.a & ~kNeutralFlag) == p.b) err("HOST: faction " + std::to_string(p.b) + " hostile to itself");
    }
    return r;
}

// ---------------------------------------------------------------- loader
bool loadWorldDataBuffer(const uint8_t* data, size_t size, WorldData& out, std::string& err, int textLang) {
    out = WorldData();
    if (!data || size < 12) { err = "offline pack is empty or truncated"; return false; }
    Bin h(data, size);
    const uint32_t magic = h.u32();
    if (magic != fourcc("W3DO")) { err = "not an offline world pack (bad magic)"; return false; }
    const uint16_t version = h.u16();
    if (version != kWorldDataVersion) {
        err = "unsupported offline pack version " + std::to_string(version) + " (this build reads version 1)";
        return false;
    }
    h.u16();   // flags, reserved
    const uint32_t count = h.u32();
    if (h.bad || count == 0 || count > kMaxSections) { err = "bad section count"; return false; }
    Section sections[kMaxSections];
    const size_t tableEnd = 12 + (size_t)count * 16;
    for (uint32_t i = 0; i < count; ++i) {
        sections[i].tag = h.u32();
        sections[i].offset = h.u32();
        sections[i].size = h.u32();
        sections[i].codec = h.u32();
        if (h.bad) { err = "truncated section table"; return false; }
        // The whole range must sit past the header+table and inside the file (checked for
        // unknown sections too, even though they are never unpacked).
        if (sections[i].offset < tableEnd || sections[i].offset > size ||
            sections[i].size > size - sections[i].offset) {
            err = "section points outside the file";
            return false;
        }
    }
    // No two sections may share bytes: aliasing one compressed blob under many tags is how
    // a small file would otherwise multiply the inflate work past the per-section cap.
    for (uint32_t i = 0; i < count; ++i)
        for (uint32_t j = i + 1; j < count; ++j) {
            const uint64_t a0 = sections[i].offset, a1 = a0 + sections[i].size;
            const uint64_t b0 = sections[j].offset, b1 = b0 + sections[j].size;
            if (a0 < b1 && b0 < a1) { err = "sections overlap"; return false; }
        }
    bool haveInfo = false, haveCreatures = false, haveSpawns = false, haveBots = false, haveQuests2 = false;
    Bytes mapsBody, groupsBody, spwhBody, spdsBody, vnd2Body, gevtBody, wpwdBody, lcndBody;
    bool mapsWide = false;
    bool haveSkl2 = false;
    bool haveMaps = false, haveGroups = false, haveSpwh = false, haveSpds = false;
    bool haveVnd2 = false, haveGevt = false, haveWpwd = false, haveLcnd = false;
    size_t unpacked = 0;   // aggregate of every section unpacked, against the pack-wide cap
    for (uint32_t i = 0; i < count; ++i) {
        if (!knownSection(sections[i].tag)) continue;   // skipped, never inflated
        if (sections[i].tag == fourcc("LTXT") && textLang == 0) continue;   // English: the base texts are all it needs
        Bytes body;
        if (!sectionBytes(data, size, sections[i], kWorldDataMaxUnpackedBytes - unpacked, body)) {
            err = "cannot unpack a section (corrupt, unsupported codec, or the pack unpacks to too much)";
            return false;
        }
        unpacked += body.size();
        Bin b(body.data(), body.size());
        bool ok = true;
        switch (sections[i].tag) {
            case fourcc("INFO"): ok = readInfo(b, out); haveInfo = true; break;
            case fourcc("CREA"): ok = readCreatures(b, out); haveCreatures = true; break;
            case fourcc("SPWN"): ok = readSpawns(b, out); haveSpawns = true; break;
            case fourcc("LOOT"): ok = readLoot(b, out); break;
            case fourcc("ITEM"): ok = readItems(b, out); break;
            case fourcc("SPEL"): ok = readSpells(b, out); break;
            case fourcc("QUES"): ok = haveQuests2 || readQuests(b, out); break;
            case fourcc("QST2"): ok = haveQuests2 || readQuests2(b, out); haveQuests2 = true; break;
            case fourcc("QST3"): ok = readQuests2(b, out, true); haveQuests2 = true; break;
            case fourcc("GOBJ"): ok = readGameObjects(b, out); break;
            case fourcc("SPL2"): ok = readSpells2(b, out); break;
            case fourcc("SCHN"): ok = readSpellChain(b, out); break;
            case fourcc("TRNR"): ok = readTrainers(b, out); break;
            case fourcc("PSTA"): ok = readPlayerStats(b, out); break;
            case fourcc("PCRE"): ok = readCreateInfo(b, out); break;
            case fourcc("AGIR"): ok = readAgilityRates(b, out); break;
            case fourcc("SAFF"): ok = readSpellAffect(b, out); break;
            case fourcc("SPRC"): ok = readProcEvents(b, out); break;
            case fourcc("SKLA"): ok = haveSkl2 || readSkillAbilities(b, out, false); break;
            case fourcc("SKL2"): ok = readSkillAbilities(b, out, true); haveSkl2 = true; break;
            case fourcc("STOT"): ok = readSpellTotems(b, out); break;
            case fourcc("SKIN"): ok = readSkinning(b, out); break;
            case fourcc("PICK"): {   // batch K: pick pocketing
                const uint32_t n = b.u32();
                if (b.bad || n > 500000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t e = b.u32(); out.pickpocket[e] = b.u32(); }
                ok = !b.bad && readLootTables(b, out.pickLoot);
                break;
            }
            case fourcc("FISH"): ok = readFishing(b, out); break;
            case fourcc("TAXI"): ok = readTaxiNodes(b, out); break;
            case fourcc("STPS"): ok = readSpellTargets(b, out); break;
            case fourcc("PGTX"): ok = readPageTexts(b, out); break;
            case fourcc("TRAN"): ok = readTransports(b, out); break;
            case fourcc("MNTD"): ok = readMountDisplays(b, out); break;
            case fourcc("TPTR"): ok = readTaxiTransitions(b, out); break;
            case fourcc("CAI1"): ok = readCreatureAI(b, out); break;
            case fourcc("SPWX"): ok = readSpawnExtra(b, out); break;
            case fourcc("CSPL"): ok = readSpellLists(b, out); break;
            case fourcc("EVAI"): ok = readEventAI(b, out); break;
            case fourcc("EVSC"): ok = readScripts(b, out); break;
            case fourcc("BTXT"): ok = readTexts(b, out); break;
            case fourcc("LTXT"): readLocalizedTexts(b, out, textLang); break;   // lenient by design (see above)
            case fourcc("WAYP"): ok = readWaypoints(b, out); break;
            case fourcc("CGRP"): ok = readGroups(b, out); break;
            case fourcc("CLNK"): ok = readLinks(b, out); break;
            case fourcc("CADD"): ok = readAddons(b, out); break;
            case fourcc("CADI"): {   // creature_addon.display_id: u32 n, n x {u32 database guid, u32 display}
                const uint32_t n = b.u32();
                ok = !b.bad && n <= 500000;
                for (uint32_t i = 0; ok && i < n && !b.bad; ++i) { const uint32_t g = b.u32(); const uint32_t d = b.u32(); if (!b.bad && d) out.addonDisplay[g] = d; }
                ok = ok && !b.bad;
                break;
            }
            case fourcc("FTPL"): ok = readFactionTemplates(b, out); break;
            case fourcc("FACT"): ok = readFactionEntries(b, out); break;
            case fourcc("OKRP"): ok = readOnKillRep(b, out); break;
            case fourcc("RSPL"): ok = readRepSpillover(b, out); break;
            case fourcc("QREP"): ok = readQuestRep(b, out); break;
            case fourcc("IRSP"): {   // parity audit I1: item_template.required_spell (u32 n, n x {u32 item, u32 spell})
                const uint32_t n = b.u32();
                if (b.bad || n > 100000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t it = b.u32(); out.itemReqSpell[it] = b.u32(); }
                ok = !b.bad;
                break;
            }
            case fourcc("IRNK"): {   // r17: required_honor_rank / required_city_rank (u32 n, n x {u32 item, u8 honor, u8 city})
                const uint32_t n = b.u32();
                if (b.bad || n > 100000 || !b.plausible(n, 6)) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t it = b.u32(); WorldData::ItemRank r; r.honor = b.u8(); r.city = b.u8(); if (!b.bad) out.itemRank[it] = r; }
                ok = !b.bad;
                break;
            }
            case fourcc("GORQ"): {   // r17: gameobject_requirement (u32 n, n x {u32 go guid, u8 type, u32 req guid})
                const uint32_t n = b.u32();
                if (b.bad || n > 100000 || !b.plausible(n, 9)) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t g = b.u32(); WorldData::GoRequirement r; r.type = b.u8(); r.reqGuid = b.u32(); if (!b.bad) out.goRequirements[g] = r; }
                ok = !b.bad;
                break;
            }
            case fourcc("GPL2"): {   // r17: pool chance / respawn max (u32 n, n x {u32 go guid, f32 chance, u32 respawnMaxMs})
                const uint32_t n = b.u32();
                if (b.bad || n > 262144 || !b.plausible(n, 12)) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t g = b.u32(); WorldData::GoPoolExtra r; r.chance = b.f32(); r.respawnMaxMs = b.u32(); if (!b.bad) out.goPoolExtra[g] = r; }
                ok = !b.bad;
                break;
            }
            case fourcc("GOSN"): {   // r17: gameobject_template.script_name (u32 n, n x {u32 entry, str name})
                const uint32_t n = b.u32();
                if (b.bad || n > 65536) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t e = b.u32(); std::string s = b.str(); if (!b.bad && !s.empty()) out.goScriptName[e] = std::move(s); }
                ok = !b.bad;
                break;
            }
            case fourcc("AHC1"): {   // the auction house catalog: u32 version 1, u32 n, n x {u32 item, price, weight, u8 vol, cls, stack1, stack2, flags}
                const uint32_t ver = b.u32(), n = b.u32();
                if (b.bad || ver != 1 || n > 100000 || !b.plausible(n, 17)) { ok = false; break; }
                out.ahCatalog.clear(); out.ahWeightSum.clear(); out.ahCatalogIndex.clear();
                out.ahCatalog.reserve(n); out.ahWeightSum.reserve(n);
                uint64_t sum = 0;
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    WorldData::AhCatalogEntry e;
                    e.item = b.u32(); e.price = b.u32(); e.weight = b.u32();
                    e.volatility = b.u8(); e.cls = b.u8(); e.stack1 = b.u8(); e.stack2 = b.u8(); e.flags = b.u8();
                    if (b.bad || !e.item || !e.price || !e.weight) continue;
                    sum += e.weight;
                    out.ahCatalogIndex[e.item] = (uint32_t)out.ahCatalog.size();
                    out.ahCatalog.push_back(e);
                    out.ahWeightSum.push_back(sum);
                }
                ok = !b.bad;
                break;
            }
            case fourcc("QRXP"): {   // parity audit: quest_template.RewXP (u32 n, n x {u32 quest, u32 xp})
                const uint32_t n = b.u32();
                if (b.bad || n > kMaxQuests || !b.plausible(n, 8)) { ok = false; break; }
                out.questRewXp.reserve(n);
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t q = b.u32(); out.questRewXp[q] = b.u32(); }
                ok = !b.bad;
                break;
            }
            case fourcc("QSKL"): {   // Kalimdor audit: a quest's required skill
                const uint32_t n = b.u32();
                if (b.bad || n > 100000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t q = b.u32(); const uint16_t sk = b.u16(), sv = b.u16(); out.questSkill[q] = {sk, sv}; }
                ok = !b.bad;
                break;
            }
            case fourcc("IREP"): ok = readItemRep(b, out); break;
            case fourcc("ATTP"): ok = readAreaTeleports(b, out); break;
            case fourcc("MAPT"): ok = readMapInfo(b, out); break;
            case fourcc("GYZN"): ok = readGraveyards(b, out); break;
            case fourcc("WTHR"): ok = readWeather(b, out); break;
            case fourcc("ATQR"): ok = readExploreQuests(b, out); break;
            case fourcc("SCR2"): ok = readScripts2(b, out); break;
            case fourcc("COND"): ok = readConditions(b, out); break;
            case fourcc("WPS2"): ok = readWaypoints2(b, out); break;
            case fourcc("GOSP"): ok = readGossip(b, out); break;
            case fourcc("GPOI"): {   // 13c: u32 n, n x {entry, f32 x, f32 y, icon, flags, data, name}; u32 m, m x {menu, option id, poi}
                const uint32_t n = b.u32();
                if (b.bad || n > 100000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    const uint32_t id = b.u32();
                    PoiDef p; p.x = b.f32(); p.y = b.f32(); p.icon = b.u32(); p.flags = b.u32(); p.data = b.u32(); p.name = b.str();
                    if (!b.bad) out.pois[id] = std::move(p);
                }
                const uint32_t m = b.u32();
                if (b.bad || m > 200000) { ok = false; break; }
                for (uint32_t i = 0; i < m && !b.bad; ++i) { const uint32_t menu = b.u32(), id = b.u32(), poi = b.u32(); if (!b.bad) out.gossipPoi[((uint64_t)menu << 32) | id] = poi; }
                ok = !b.bad;
                break;
            }
            case fourcc("SCIN"): {   // the Scourge Invasion attacked zones' spawns (events 90-95, offline_scourge.cpp)
                const uint32_t n = b.u32();
                if (b.bad || n > 100000 || !b.plausible(n, 44)) { ok = false; break; }
                out.scourgeSpawns.clear();
                out.scourgeSpawns.reserve(n);
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    WorldData::ScourgeSpawn sp;
                    sp.event = b.u16(); sp.isGo = b.u8() != 0; sp.map = b.u8();
                    sp.guid = b.u32(); sp.entry = b.u32();
                    sp.x = b.f32(); sp.y = b.f32(); sp.z = b.f32(); sp.o = b.f32();
                    for (float& r : sp.rot) r = b.f32();
                    if (!b.bad) out.scourgeSpawns.push_back(sp);
                }
                ok = !b.bad;
                break;
            }
            case fourcc("BTX2"): ok = readTexts(b, out); break;
            case fourcc("BTSN"): {   // broadcast_text.sound_id: u32 n, n x {u32 text id, u32 sound id}
                const uint32_t n = b.u32();
                ok = !b.bad && n <= 500000;
                for (uint32_t i = 0; ok && i < n; ++i) {
                    const uint32_t id = b.u32(), sound = b.u32();
                    if (b.bad) { ok = false; break; }
                    out.textSounds[id] = sound;   // pack2: kept, so section order cannot drop a sound
                    if (auto it = out.texts.find(id); it != out.texts.end()) it->second.sound = sound;
                }
                break;
            }
            case fourcc("QGRT"): {   // pack7 (Q6): quest_greeting - entry, type, emote, delay, text
                const uint32_t n = b.u32();
                ok = !b.bad && n <= 500000;
                for (uint32_t i = 0; ok && i < n; ++i) {
                    const uint32_t entry = b.u32(); const uint8_t type = b.u8();
                    WorldData::QuestGreeting gr;
                    gr.emote = b.u32(); gr.emoteDelay = b.u32(); gr.text = b.lstr();
                    if (b.bad) { ok = false; break; }
                    if (entry && type <= 1) out.questGreetings[(uint64_t)entry | ((uint64_t)type << 32)] = std::move(gr);
                }
                break;
            }
            case fourcc("RSVN"): {   // pack7 (P1): reserved_name, lowercased by the exporter
                const uint32_t n = b.u32();
                ok = !b.bad && n <= 500000;
                for (uint32_t i = 0; ok && i < n; ++i) {
                    std::string name = b.str();
                    if (b.bad) { ok = false; break; }
                    if (!name.empty()) out.reservedNames.insert(std::move(name));
                }
                break;
            }
            case fourcc("ATRG"): {   // pack7 (T4): areatrigger_template script_id/condition_id/cooldown
                const uint32_t n = b.u32();
                ok = !b.bad && n <= 500000;
                for (uint32_t i = 0; ok && i < n; ++i) {
                    const uint32_t id = b.u32();
                    WorldData::AreaTriggerScript at;
                    at.script = b.u32(); at.condition = b.u32(); at.cooldown = b.u32();
                    if (b.bad) { ok = false; break; }
                    if (id && at.script) out.areaTriggerScripts[id] = at;
                }
                break;
            }
            case fourcc("SPGR"): {   // pack2 (audit F8): spell-group stack rules + elixir masks
                const uint32_t nm = b.u32();
                ok = !b.bad && nm <= 500000;
                for (uint32_t i = 0; ok && i < nm; ++i) {
                    const uint32_t spell = b.u32(), group = b.u32();
                    const uint8_t rule = b.u8();
                    const uint16_t order = b.u16();
                    if (b.bad) { ok = false; break; }
                    if (spell && group && rule) out.spellGroups[spell].push_back(SpellGroupMember{group, rule, order});
                }
                const uint32_t ne = ok ? b.u32() : 0;
                ok = ok && !b.bad && ne <= 500000;
                for (uint32_t i = 0; ok && i < ne; ++i) {
                    const uint32_t spell = b.u32();
                    const uint8_t mask = b.u8();
                    if (b.bad) { ok = false; break; }
                    if (spell) out.spellElixir[spell] = mask;
                }
                break;
            }
            case fourcc("SHOK"): ok = readHooks(b, out); break;
            case fourcc("ESCT"): ok = readEscorts(b, out); break;
            case fourcc("ITM3"): ok = readItems3(b, out); break;
            case fourcc("ENCH"): ok = readEnchantData(b, out); break;
            case fourcc("QMAL"): ok = readQuestMail(b, out); break;
            case fourcc("ESC2"): ok = readEscortScripts(b, out); break;
            case fourcc("HOOK"): ok = readCppHooks(b, out); break;
            case fourcc("CRLV"): ok = readCreatureLevels(b, out); break;
            case fourcc("PETX"): ok = readCreatureExtra(b, out); break;
            case fourcc("PETL"): ok = readPetLevels(b, out); break;
            case fourcc("PETC"): ok = readPetCreateSpells(b, out); break;
            case fourcc("CSPR"): {
                const uint32_t n = b.u32();
                if (b.bad || n > 500000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    const uint32_t entry = b.u32(), spellId = b.u32();
                    if (!b.bad) out.creatureSpawnSpells[entry] = spellId;
                }
                ok = !b.bad;
                break;
            }
            case fourcc("MAPS"): if (!mapsWide) { mapsBody = body; haveMaps = true; } break;
            case fourcc("MAP2"): mapsBody = body; mapsWide = true; haveMaps = true; break;
            case fourcc("SPWH"): spwhBody = body; haveSpwh = true; break;   // batch I: hidden trigger spawns (read after SPWN)
            case fourcc("SPDS"): spdsBody = body; haveSpds = true; break;
            case fourcc("VND2"): vnd2Body = body; haveVnd2 = true; break;   // whole vendor lists (applied after VEND)   // SPAWN_FLAG_DISABLED spawns (applied after the spawns and objects)
            case fourcc("GEVT"): gevtBody = body; haveGevt = true; break;
            case fourcc("WPWD"): wpwdBody = body; haveWpwd = true; break;   // WoWVita: waypoints' wander_distance (applied after WPS2)   // WoWVita: the holidays (applied after the spawns and objects)
            case fourcc("FGEN"): {   // batch M: female creatures (their lines' female text)
                const uint32_t n = b.u32();
                if (b.bad || n > 500000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) out.femaleCreatures.insert(b.u32());
                ok = !b.bad;
                break;
            }
            case fourcc("CEQP"): {   // creature weapons: equipment templates, by creature, by spawn
                const uint32_t n = b.u32();
                if (b.bad || n > 500000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    const uint32_t id = b.u32();
                    const uint8_t k = b.u8();
                    auto& v = out.equipTemplates[id];
                    for (uint8_t j = 0; j < k && !b.bad; ++j) {
                        WorldData::EquipChoice c;
                        c.probability = b.u16();
                        for (auto& s : c.slot) { s.display = b.u32(); s.info0 = b.u32(); s.info1 = b.u32(); }
                        v.push_back(c);
                    }
                }
                const uint32_t nc = b.u32();
                if (b.bad || nc > 500000) { ok = false; break; }
                for (uint32_t i = 0; i < nc && !b.bad; ++i) { const uint32_t e = b.u32(); out.creatureEquipment[e] = b.u32(); }
                const uint32_t ns = b.u32();
                if (b.bad || ns > 500000) { ok = false; break; }
                for (uint32_t i = 0; i < ns && !b.bad; ++i) { const uint32_t g = b.u32(); out.spawnEquipment[g] = (int32_t)b.u32(); }
                ok = !b.bad;
                break;
            }
            case fourcc("CEQI"): {   // items script command 19 puts in a creature's hands
                const uint32_t n = b.u32();
                if (b.bad || n > 500000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    const uint32_t it = b.u32();
                    WorldData::VirtualItem& v = out.equipItems[it];
                    v.display = b.u32(); v.info0 = b.u32(); v.info1 = b.u32();
                }
                ok = !b.bad;
                break;
            }
            case fourcc("CSTF"): {   // creature static flags
                const uint32_t n = b.u32();
                if (b.bad || n > 500000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t e = b.u32(), f1 = b.u32(), f2 = b.u32(); out.staticFlags[e] = {f1, f2}; }
                ok = !b.bad;
                break;
            }
            case fourcc("INHB"): {   // creature_template.inhabit_type of the creatures that are not the default 3 (u32 n, n x {u32 entry, u8 type})
                const uint32_t n = b.u32();
                if (b.bad || n > 500000 || !b.plausible(n, 5)) { ok = false; break; }
                out.inhabit.reserve(n);
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t e = b.u32(); out.inhabit[e] = b.u8(); }
                ok = !b.bad;
                break;
            }
            case fourcc("COLH"): {   // display collision heights (u32 n, n x {u32 display, f32 collisionHeight/modelScale, f32 native scale})
                const uint32_t n = b.u32();
                if (b.bad || n > 500000 || !b.plausible(n, 12)) { ok = false; break; }
                out.collisionHeights.reserve(n);
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    const uint32_t d = b.u32();
                    WorldData::CollisionHeight c;
                    c.ratio = b.f32(); c.nativeScale = b.f32();
                    if (c.ratio > 0.0f && c.ratio < 100.0f && c.nativeScale > 0.0f && c.nativeScale < 100.0f)
                        out.collisionHeights[d] = c;
                }
                ok = !b.bad;
                break;
            }
            case fourcc("SSTG"): {   // spell_script_target
                const uint32_t n = b.u32();
                if (b.bad || n > 500000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    const uint32_t sp = b.u32();
                    WorldData::ScriptTarget t;
                    t.type = b.u8(); t.entry = b.u32(); t.condition = b.u32();
                    if (!b.bad) out.scriptTargets[sp].push_back(t);
                }
                ok = !b.bad;
                break;
            }
            case fourcc("CHSP"): {   // batch I: creatures' own spells (a held creature's bar)
                const uint32_t n = b.u32();
                if (b.bad || n > 500000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    const uint32_t e = b.u32();
                    const uint8_t k = b.u8();
                    std::array<uint32_t, 4> sp{};
                    for (uint8_t j = 0; j < k && !b.bad; ++j) { const uint32_t v = b.u32(); if (j < 4) sp[j] = v; }
                    if (!b.bad) out.charmSpells[e] = sp;
                }
                ok = !b.bad;
                break;
            }
            case fourcc("PTRN"): {   // batch H: Beast Training - pet spells' training points, teaching spells
                uint32_t n = b.u32();
                if (b.bad || n > 100000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    const uint32_t sp = b.u32();
                    WorldData::PetTp e;
                    e.tp = b.u16();
                    const uint8_t k = b.u8();
                    for (uint8_t j = 0; j < k && !b.bad; ++j) e.skills.push_back(b.u16());
                    if (!b.bad) out.petTp[sp] = std::move(e);
                }
                n = b.u32();
                if (b.bad || n > 100000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    const uint32_t t = b.u32(), l = b.u32();
                    if (!b.bad) { out.petTeach[t] = l; out.petTeachOf[l] = t; }
                }
                ok = !b.bad;
                break;
            }
            case fourcc("DOOR"): {   // batch H: the doors a boss's death opens (ScriptDev's instance scripts)
                const uint32_t n = b.u32();
                if (b.bad || n > 10000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    const uint32_t e = b.u32();
                    const uint8_t k = b.u8();
                    std::vector<uint32_t> v;
                    for (uint8_t j = 0; j < k && !b.bad; ++j) v.push_back(b.u32());
                    if (!b.bad) out.bossDoors[e] = std::move(v);
                }
                ok = !b.bad;
                break;
            }
            case fourcc("LGRP"): groupsBody = body; haveGroups = true; break;
            case fourcc("LCND"): lcndBody = body; haveLcnd = true; break;   // pack6: loot condition_ids, applied after every loot table is read
            case fourcc("IRTG"): {   // pack6: item_required_target (u32 n, n x {u32 item, u8 type, u32 target entry})
                const uint32_t n = b.u32();
                if (b.bad || n > 100000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    const uint32_t it = b.u32(); const uint8_t ty = b.u8(); const uint32_t tg = b.u32();
                    if (!b.bad && it && tg && ty >= 1 && ty <= 2) out.itemReqTarget[it].push_back({ty, tg});
                }
                ok = !b.bad;
                break;
            }
            case fourcc("PNGN"): {   // pack6: pet_name_generation (u32 n, n x {u32 entry, u8 half, string word})
                const uint32_t n = b.u32();
                if (b.bad || n > 100000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    const uint32_t en = b.u32(); const uint8_t half = b.u8(); const std::string word = b.str();
                    if (!b.bad && en && half <= 1 && !word.empty()) out.petNameParts[en][half].push_back(word);
                }
                ok = !b.bad;
                break;
            }
            case fourcc("TGRT"): {   // pack8 (Q6): npc_trainer_greeting (u32 n, n x {u32 entry, string greeting})
                const uint32_t n = b.u32();
                if (b.bad || n > 100000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    const uint32_t en = b.u32(); const std::string text = b.str();
                    if (!b.bad && en) out.trainerGreetings[en] = text;   // an empty greeting is a row too (upstream sends it)
                }
                ok = !b.bad;
                break;
            }
            case fourcc("QRSP"): {   // parity sweep 4: the spells quests teach / cast
                const uint32_t n = b.u32();
                if (b.bad || n > 100000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t q = b.u32(); const uint32_t rs = b.u32(), rc = b.u32(); if (!b.bad) out.questSpells[q] = {rs, rc}; }
                ok = !b.bad;
                break;
            }
            case fourcc("EXBX"): {   // exploration_basexp
                const uint32_t n = b.u32();
                if (b.bad || n > 10000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint8_t l = b.u8(); const uint32_t x = b.u32(); if (!b.bad && l < out.exploreBaseXp.size()) out.exploreBaseXp[l] = x; }
                ok = !b.bad;
                break;
            }
            case fourcc("TAVN"): {   // the inns (areatrigger_tavern + areatrigger_template)
                const uint32_t n = b.u32();
                if (b.bad || n > 100000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    WorldData::Tavern t;
                    t.id = b.u32(); t.map = b.u16(); t.x = b.f32(); t.y = b.f32(); t.z = b.f32(); t.radius = b.f32();
                    t.bx = b.f32(); t.by = b.f32(); t.bz = b.f32(); t.bo = b.f32();
                    if (!b.bad) out.taverns[t.id] = t;
                }
                ok = !b.bad;
                break;
            }
            case fourcc("RPRP"): {   // item properties: (item, entry) pairs, then (entry, ItemRandomProperties id, chance) rows
                const uint32_t n = b.u32();
                if (b.bad || n > 500000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t e = b.u32(); out.itemRandomProp[e] = b.u32(); }
                const uint32_t m = b.u32();
                if (b.bad || m > 500000) { ok = false; break; }
                for (uint32_t i = 0; i < m && !b.bad; ++i) { const uint32_t en = b.u32(); const uint32_t pid = b.u32(); const float ch = b.f32(); if (!b.bad && ch > 0.000001f && ch <= 100.0f) out.randTemplate[en].push_back({pid, ch}); }   // I4: LoadItemEnchantments skips chance <=1e-6 or >100
                ok = !b.bad;
                break;
            }
            case fourcc("PAUR"): {   // spell_pet_auras: (talent spell, pet entry (0: any), the aura the pet gets)
                const uint32_t n = b.u32();
                if (b.bad || n > 100000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t sp = b.u32(), pe = b.u32(), au = b.u32(); if (!b.bad) out.petAuras.push_back({sp, pe, au}); }
                ok = !b.bad;
                break;
            }
            case fourcc("CLST"): {   // creature_classlevelstats
                const uint32_t n = b.u32();
                if (b.bad || n > 100000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    const uint8_t cls = b.u8(); const uint16_t lvl = b.u16();
                    WorldData::CreatureClassStats c;
                    c.health = b.f32(); c.baseHealth = b.f32(); c.mana = b.f32(); c.baseMana = b.f32(); c.armor = b.f32(); c.str = b.f32(); c.agi = b.f32();
                    c.sta = b.f32(); c.intel = b.f32(); c.spi = b.f32(); c.ap = b.f32(); c.rap = b.f32(); c.melee = b.f32(); c.ranged = b.f32();
                    // ObjectMgr::LoadCreatureClassLevelStats: the floors
                    c.melee = std::max(1.0f, c.melee); c.ranged = std::max(1.0f, c.ranged); c.ap = std::max(1.0f, c.ap); c.rap = std::max(1.0f, c.rap);
                    c.health = std::max(1.0f, c.health); c.baseHealth = std::max(1.0f, c.baseHealth); c.mana = std::fabs(c.mana); c.baseMana = std::fabs(c.baseMana);
                    c.str = std::max(1.0f, c.str); c.agi = std::max(1.0f, c.agi); c.sta = std::max(1.0f, c.sta); c.intel = std::max(1.0f, c.intel); c.spi = std::max(1.0f, c.spi);
                    if (!b.bad) { out.creatureClassStats[((uint32_t)cls << 16) | lvl] = c; out.creatureClassTop[cls] = std::max<uint16_t>(out.creatureClassTop[cls], lvl); }
                }
                ok = !b.bad;
                break;
            }
            case fourcc("CMUL"): {   // creature_template: unit_class and the multipliers
                const uint32_t n = b.u32();
                if (b.bad || n > 500000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    const uint32_t en = b.u32();
                    WorldData::CreatureStatMods m;
                    m.unitClass = b.u8(); m.health = b.f32(); m.mana = b.f32(); m.armor = b.f32(); m.damage = b.f32(); m.variance = b.f32();
                    if (!b.bad) out.creatureStatMods[en] = m;
                }
                ok = !b.bad;
                break;
            }
            case fourcc("THRT"): {   // spell_threat: (spell, flat threat, multiplier)
                const uint32_t n = b.u32();
                if (b.bad || n > 100000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t sp = b.u32(), th = b.u32(); const float mu = b.f32(); if (!b.bad) out.spellThreat[sp] = {(float)th, mu}; }
                ok = !b.bad;
                break;
            }
            case fourcc("ISET"): {   // parity pass: item_template set_id
                const uint32_t n = b.u32();
                if (b.bad || n > 500000) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t e = b.u32(); const uint16_t v = b.u16(); if (!b.bad) out.itemSetOf[e] = v; }
                ok = !b.bad;
                break;
            }   // (parity pass: loot groups, after LOOT / GOBJ / SKIN)   // read after SPWN / GOBJ, whatever their order
            case fourcc("ITM2"): ok = readItemStats(b, out); break;
            case fourcc("QLOT"): ok = readQuestLoot(b, out); break;
            case fourcc("BOTS"): ok = readBots(b, out); haveBots = true; break;
            case fourcc("HOST"): ok = readHostility(b, out); break;
            case fourcc("VEND"): ok = readVendors(b, out); break;
            case fourcc("VNDK"): {   // parity r13: which list each good is on (1 npc_vendor, 2 npc_vendor_template, 3 both)
                const uint32_t n = b.u32();
                if (b.bad || n > 16384) { ok = false; break; }
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    const uint32_t entry = b.u32();
                    const uint16_t count = b.u16();
                    if (b.bad || count > 255 || !b.plausible(count, 5)) { ok = false; break; }
                    for (uint16_t k = 0; k < count && !b.bad; ++k) {
                        const uint32_t item = b.u32();
                        const uint8_t kind = b.u8();
                        if (!b.bad && item && kind && kind <= 3) out.vendorKind[entry][item] = kind;
                    }
                }
                ok = ok && !b.bad;
                break;
            }
            default: break;   // forward compatibility: unknown sections are skipped
        }
        if (!ok) { err = "malformed section"; return false; }
    }
    if (!haveInfo || !haveCreatures || !haveSpawns || !haveBots) {
        err = "the pack is missing one of INFO / CREA / SPWN / BOTS";
        return false;
    }
    for (Spawn& sp : out.spawns) sp.map = (uint16_t)out.mapId;   // the pack's own continent, unless MAPS says
    for (GoSpawn& sp : out.goSpawns) sp.map = (uint16_t)out.mapId;
    if (haveGroups) {   // u32 n; per table u8 kind (0 creature, 1 object, 2 skinning), u32 id, u16 count, count x u8 group
        Bin gb(groupsBody.data(), groupsBody.size());
        const uint32_t n = gb.u32();
        if (gb.bad || n > 500000) { err = "malformed section"; return false; }
        std::unordered_map<uint32_t, size_t> lootAt;
        for (size_t i = 0; i < out.loot.size(); ++i) lootAt[out.loot[i].id] = i;
        for (uint32_t t = 0; t < n && !gb.bad; ++t) {
            const uint8_t kind = gb.u8();
            const uint32_t id = gb.u32();
            const uint16_t cnt = gb.u16();
            std::vector<LootItem>* v = nullptr;
            if (kind == 0) { auto it = lootAt.find(id); if (it != lootAt.end()) v = &out.loot[it->second].items; }
            else if (kind == 1) { auto it = out.goLoot.find(id); if (it != out.goLoot.end()) v = &it->second.items; }
            else if (kind == 2) { auto it = out.skinLoot.find(id); if (it != out.skinLoot.end()) v = &it->second; }
            for (uint16_t k = 0; k < cnt && !gb.bad; ++k) {
                const uint8_t g = gb.u8();
                if (v && v->size() == cnt) (*v)[k].group = g;
            }
        }
        if (gb.bad) { err = "malformed section"; return false; }
    }
    if (haveLcnd) {   // pack6 LCND: u32 n; n x {u8 kind, u32 loot id, u16 index, u32 condition}
        Bin cb(lcndBody.data(), lcndBody.size());
        const uint32_t n = cb.u32();
        if (cb.bad || n > 500000) { err = "malformed section"; return false; }
        std::unordered_map<uint32_t, size_t> lootAt;
        for (size_t i = 0; i < out.loot.size(); ++i) lootAt[out.loot[i].id] = i;
        for (uint32_t t = 0; t < n && !cb.bad; ++t) {
            const uint8_t kind = cb.u8();
            const uint32_t id = cb.u32();
            const uint16_t idx = cb.u16();
            const uint32_t cond = cb.u32();
            std::vector<LootItem>* v = nullptr;
            auto pick = [&](std::unordered_map<uint32_t, std::vector<LootItem>>& m) {
                auto it = m.find(id); if (it != m.end()) v = &it->second;
            };
            switch (kind) {   // the exporter's kinds, in its order
                case 0: { auto it = lootAt.find(id); if (it != lootAt.end()) v = &out.loot[it->second].items; break; }
                case 1: { auto it = out.goLoot.find(id); if (it != out.goLoot.end()) v = &it->second.items; break; }
                case 2: pick(out.skinLoot); break;
                case 3: pick(out.pickLoot); break;
                case 4: pick(out.fishLoot); break;
                case 5: pick(out.itemLoot); break;
                case 6: pick(out.disenchantLoot); break;
                case 7: pick(out.mailLoot); break;
                case 8: pick(out.questLoot); break;
                case 9: pick(out.goQuestLoot); break;
                default: break;
            }
            if (!cb.bad && v && idx < v->size()) (*v)[idx].condition = cond;
        }
        if (cb.bad) { err = "malformed section"; return false; }
    }
    if (haveMaps) {
        Bin mb(mapsBody.data(), mapsBody.size());
        if (!readSpawnMaps(mb, out, mapsWide)) { err = "malformed section"; return false; }
    }
    {   // T7: the shipped-map list, built once and explicitly: every map the pack actually carries
        // spawns for (hasMap answers from this, not from whatever a section happened to mention).
        // Maps with geometry/triggers but no spawns stay out: the battlegrounds (30/489/529, no
        // offline game, the exporter never carries their spawns) and, until a pack rebuild, the
        // PvP halls 449/450 (the exporter now rides them along with their continent).
        out.maps.clear();
        for (const Spawn& sp : out.spawns) if (sp.map != out.mapId) out.maps.push_back(sp.map);
        for (const GoSpawn& sp : out.goSpawns) if (sp.map != out.mapId) out.maps.push_back(sp.map);
        std::sort(out.maps.begin(), out.maps.end());
        out.maps.erase(std::unique(out.maps.begin(), out.maps.end()), out.maps.end());
    }
    if (!out.mapInfo.empty()) {   // T7: stray taxi nodes (Alterac Valley's, a garbage map id) are not
        // flight points: only continent nodes survive, so they can never be learned or shown.
        for (auto it = out.taxiNodes.begin(); it != out.taxiNodes.end();) {
            const auto mi = out.mapInfo.find(it->second.map);
            if (mi == out.mapInfo.end() || mi->second.type != 0) it = out.taxiNodes.erase(it);
            else ++it;
        }
    }
    if (haveSpwh) {
        Bin hb(spwhBody.data(), spwhBody.size());
        const uint32_t n = hb.u32();
        if (hb.bad || n > 2000000) { err = "malformed section"; return false; }
        for (uint32_t i = 0; i < n && !hb.bad; ++i) {
            const uint32_t k = hb.u32();
            if (!hb.bad && k < out.spawns.size()) out.spawns[k].hidden = 1;
        }
        if (hb.bad) { err = "malformed section"; return false; }
    }
    if (haveVnd2) {   // VND2: u32 n, n x {u32 creature, u16 count, count x {u32 item, u16 buy count, u16 maxcount, u32 incrtime, u8 flags, u32 condition}}
        Bin vb(vnd2Body.data(), vnd2Body.size());
        const uint32_t n = vb.u32();
        if (vb.bad || n > 16384) { err = "malformed section"; return false; }
        std::unordered_map<uint32_t, std::vector<VendorGoods>> lists;
        for (uint32_t i = 0; i < n && !vb.bad; ++i) {
            const uint32_t entry = vb.u32();
            const uint16_t count = vb.u16();
            std::vector<VendorGoods> goods;
            for (uint16_t k = 0; k < count && !vb.bad; ++k) {
                VendorGoods v;
                v.item = vb.u32(); v.buyCount = vb.u16(); v.maxCount = vb.u16(); v.incrTime = vb.u32(); v.flags = vb.u8(); v.condition = vb.u32();
                if (!v.buyCount) v.buyCount = 1;
                if (out.item(v.item) && goods.size() < 255) goods.push_back(v);
            }
            if (!vb.bad && !goods.empty()) lists[entry] = std::move(goods);
        }
        if (vb.bad) { err = "malformed section"; return false; }
        {
            // A pack whose VND2 was exported before the exporter read buy_count carries 1 for every good (ammo sold
            // one bullet at a time at the stack's price); the VEND lists it replaces have the true bundle size, and
            // a buy count is the item's own, never the vendor's, so take it from there where VND2 lost it.
            std::unordered_map<uint32_t, uint16_t> bundle;
            for (const auto& kv : out.vendors)
                for (const VendorGoods& g : kv.second)
                    if (g.buyCount > 1) bundle[g.item] = g.buyCount;
            for (auto& kv : lists) {
                for (VendorGoods& g : kv.second)
                    if (g.buyCount == 1)
                        if (auto bit = bundle.find(g.item); bit != bundle.end()) g.buyCount = bit->second;
                out.vendors[kv.first] = std::move(kv.second);
            }
        }
    }
    if (haveSpds) {   // SPDS: u32 n, n creature database guids; u32 m, m object guids (vMaNGOS SPAWN_FLAG_DISABLED)
        Bin db(spdsBody.data(), spdsBody.size());
        const uint32_t n = db.u32();
        if (db.bad || n > 2000000) { err = "malformed section"; return false; }
        for (uint32_t i = 0; i < n && !db.bad; ++i) {
            auto it = out.spawnByGuid.find(db.u32());
            if (!db.bad && it != out.spawnByGuid.end() && it->second < out.spawns.size()) out.spawns[it->second].disabled = 1;
        }
        const uint32_t m = db.u32();
        if (db.bad || m > 2000000) { err = "malformed section"; return false; }
        for (uint32_t i = 0; i < m && !db.bad; ++i) {
            auto it = out.goSpawnByGuid.find(db.u32());
            if (!db.bad && it != out.goSpawnByGuid.end() && it->second < out.goSpawns.size()) out.goSpawns[it->second].state |= 0x80;   // (despawned until a script respawns it)
        }
        if (db.bad) { err = "malformed section"; return false; }
    }
    if (haveGevt) {   // GEVT (WoWVita, offline_events.cpp): the holidays - see export_world_sql.py build_events
        Bin eb(gevtBody.data(), gevtBody.size());
        const uint32_t ne = eb.u32();
        if (eb.bad || ne > 1024) { err = "malformed section"; return false; }
        for (uint32_t i = 0; i < ne && !eb.bad; ++i) {
            GameEventDef e;
            e.id = eb.u16(); e.kind = (EventKind)std::min<uint8_t>(eb.u8(), 7); e.year = eb.u16();
            e.month = eb.u8(); e.day = eb.u8(); e.hour = eb.u8(); e.minute = eb.u8();
            e.occurrenceMin = eb.u32(); e.lengthMin = eb.u32(); e.holiday = eb.u16(); e.name = eb.str();
            if (!eb.bad) out.gameEvents.push_back(std::move(e));
        }
        out.spawnEvent.assign(out.spawns.size(), 0);
        out.goSpawnEvent.assign(out.goSpawns.size(), 0);
        const uint32_t nc = eb.u32();
        if (eb.bad || nc > 2000000) { err = "malformed section"; return false; }
        for (uint32_t i = 0; i < nc && !eb.bad; ++i) {
            const uint32_t guid = eb.u32();
            const int16_t ev = (int16_t)eb.u16();
            auto it = out.spawnByGuid.find(guid);
            if (!eb.bad && it != out.spawnByGuid.end() && it->second < out.spawnEvent.size()) out.spawnEvent[it->second] = ev;
        }
        const uint32_t ng = eb.u32();
        if (eb.bad || ng > 2000000) { err = "malformed section"; return false; }
        for (uint32_t i = 0; i < ng && !eb.bad; ++i) {
            const uint32_t guid = eb.u32();
            const int16_t ev = (int16_t)eb.u16();
            auto it = out.goSpawnByGuid.find(guid);
            if (!eb.bad && it != out.goSpawnByGuid.end() && it->second < out.goSpawnEvent.size()) out.goSpawnEvent[it->second] = ev;
        }
        const uint32_t nq = eb.u32();
        if (eb.bad || nq > 100000) { err = "malformed section"; return false; }
        for (uint32_t i = 0; i < nq && !eb.bad; ++i) {
            const uint32_t q = eb.u32();
            const uint16_t ev = eb.u16();
            if (!eb.bad) out.questEvent[q] = ev;
        }
        const uint32_t nd = eb.u32();
        if (eb.bad || nd > 100000) { err = "malformed section"; return false; }
        for (uint32_t i = 0; i < nd && !eb.bad; ++i) {
            const uint32_t guid = eb.u32();
            GameEventCreatureChange c;
            c.event = eb.u16(); c.entry = eb.u32(); c.display = eb.u32(); c.equipment = eb.u32(); c.spellStart = eb.u32(); c.spellEnd = eb.u32();
            auto it = out.spawnByGuid.find(guid);
            if (!eb.bad && it != out.spawnByGuid.end()) out.eventCreatureChanges[it->second].push_back(c);
        }
        if (eb.bad) { err = "malformed section"; return false; }
    }
    if (haveWpwd) {   // WPWD: u32 n, (u8 kind, u32 key, u16 point index, f32 wander_distance) - creature_movement's random moves at a point
        Bin wb(wpwdBody.data(), wpwdBody.size());
        const uint32_t nw = wb.u32();
        if (wb.bad || nw > 100000) { err = "malformed section"; return false; }
        for (uint32_t i = 0; i < nw && !wb.bad; ++i) {
            const uint8_t kind = wb.u8();
            const uint32_t key = wb.u32();
            const uint16_t pt = wb.u16();
            const float wd = wb.f32();
            if (wb.bad) break;
            auto& m = kind == 0 ? out.waypointsByGuid : kind == 1 ? out.waypointsByEntry : out.waypointsSpecial;
            auto it = m.find(key);
            if (it != m.end() && pt < it->second.size()) it->second[pt].wander = wd;
        }
        if (wb.bad) { err = "malformed section"; return false; }
    }
    out.formatVersion = version;
    addCompanionKits(out);   // WoWVita: every class's spells, for companions hired like on Microbot (".z add")
    addBasicsQuests(out);    // WoWVita: Microbot's "The Basics I-IV" (any innkeeper)
    out.indexQuests();
    const std::vector<std::string> problems = out.validate();
    if (!problems.empty()) {
        err = "pack validation failed: " + problems.front();
        if (problems.size() > 1) err += " (+" + std::to_string(problems.size() - 1) + " more)";
        return false;
    }
    err.clear();
    return true;
}

bool loadWorldData(const char* path, WorldData& out, std::string& err, int textLang) {
    FILE* f = fopen(path, "rb");
    if (!f) { err = std::string("cannot open ") + path; return false; }
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); err = "seek failed"; return false; }
    const long len = ftell(f);
    if (len <= 0 || (unsigned long)len > kWorldDataMaxBytes) { fclose(f); err = "offline pack has an impossible size"; return false; }
    Bytes buf((size_t)len);
    rewind(f);
    const size_t got = fread(buf.data(), 1, buf.size(), f);
    fclose(f);
    if (got != buf.size()) { err = "short read"; return false; }
    return loadWorldDataBuffer(buf.data(), buf.size(), out, err, textLang);
}

size_t loadLocalizedTextsFile(const char* path, WorldData& w, int lang) {
    if (lang == 0) return 0;   // English is the base text
    FILE* f = fopen(path, "rb");
    if (!f) return 0;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return 0; }
    const long len = ftell(f);
    if (len <= 0 || (unsigned long)len > (16u << 20)) { fclose(f); return 0; }
    Bytes buf((size_t)len);
    rewind(f);
    const size_t got = fread(buf.data(), 1, buf.size(), f);
    fclose(f);
    if (got != buf.size()) return 0;
    Bytes raw;
    if (!zlibInflate(buf.data(), buf.size(), raw, 0, 32u << 20)) return 0;
    Bin b{raw.data(), raw.size()};
    return readLocalizedTexts(b, w, lang);
}

// ---------------------------------------------------------------- built-in sample
//
// Northshire Abbey. Numbers are hand-authored to be readable and to give one complete fight,
// not to be a faithful copy of any server database. The exporter replaces this with the real
// creature_template / creature / loot values from a Vanilla database.
void sampleSpell(WorldData& w, uint32_t id, const char* name, SpellKind kind, uint8_t school, uint32_t castMs,
                 uint32_t cd, float minR, float maxR, uint8_t pt, uint32_t cost, int32_t lo, int32_t hi,
                 uint32_t dur, uint32_t tick, bool friendly, bool autoAttack, int32_t threat = 0) {
    SpellDef s;
    s.id = id; s.name = name; s.kind = kind; s.school = school; s.castMs = castMs; s.cooldownMs = cd;
    s.minRange = minR; s.maxRange = maxR; s.powerType = pt; s.powerCost = cost;
    s.amountMin = lo; s.amountMax = hi; s.durationMs = dur; s.tickMs = tick;
    s.friendly = friendly; s.startsAutoAttack = autoAttack; s.threatBonus = threat;
    w.spells.push_back(std::move(s));
}

void sampleItem(WorldData& w, uint32_t entry, const char* name, uint32_t display, uint32_t quality, uint32_t invType,
                uint32_t maxStack, uint32_t sell, uint32_t delay, float lo, float hi) {
    ItemTemplate t;
    t.entry = entry; t.name = name; t.displayId = display; t.quality = quality; t.inventoryType = invType;
    t.maxStack = maxStack; t.sellPrice = sell; t.buyPrice = sell * 4; t.delayMs = delay;
    t.dmgMin = lo; t.dmgMax = hi; t.cls = 2; t.subclass = 7;   // 7 = one-handed sword
    w.items.push_back(std::move(t));
}

bool buildSampleWorldData(WorldData& w) {
    w = WorldData();
    w.name = "Northshire Abbey (offline sample)";
    w.mapId = 0;
    w.zoneId = 9;                                  // Northshire Valley
    w.spawnX = -8949.95f; w.spawnY = -132.49f; w.spawnZ = 83.53f; w.spawnO = 3.07f;

    const uint32_t factionMonster = 32, factionDefias = 14, factionStormwind = 12, factionHuman = 1;

    // ---- creatures
    struct C { uint32_t entry; const char* name; uint32_t display; uint16_t lvl; uint32_t hp, xp, dmgMin, dmgMax, atkMs; uint32_t loot; };
    const C cs[] = {
        {299, "Young Wolf", 903, 1, 40, 45, 2, 4, 2000, 1},
        {6, "Kobold Vermin", 41, 1, 55, 50, 2, 5, 1900, 2},
        {73, "Defias Thug", 377, 2, 60, 60, 3, 6, 2100, 3},
        {197, "Marshal McBride", 1297, 30, 500, 0, 8, 12, 2000, 0},
    };
    for (const C& c : cs) {
        CreatureTemplate t;
        t.entry = c.entry;
        t.name = c.name;
        t.displayId = c.display;
        t.minLevel = t.maxLevel = c.lvl;
        t.faction = c.entry == 197 ? factionStormwind : (c.entry == 73 ? factionDefias : factionMonster);
        t.hp = c.hp;
        t.xp = c.xp;
        t.dmgMin = (uint16_t)c.dmgMin;
        t.dmgMax = (uint16_t)c.dmgMax;
        t.attackMs = c.atkMs;
        t.lootId = c.loot;
        t.npcFlags = c.entry == 197 ? 3 : 0;   // gossip | quest giver
        t.power = c.entry == 6 ? 200u : 0u;    // the kobold can pay for its Fireball
        t.combatReach = 1.5f;
        t.creatureType = c.entry == 299 ? 1 : 7;   // beast / humanoid
        if (c.entry == 6) t.abilities[t.abilityCount++] = 133;   // Kobold Fireball: gives the rogue something to Kick
        w.creatures.push_back(std::move(t));
    }
    w.creatures[3].subname = "Northshire Guard";
    w.creatures[3].aggroRange = 0.0f;

    // ---- spawns around the abbey
    struct S { uint32_t entry; float dx, dy, dz, o; };
    const S ss[] = {
        {299, 9, 4, 0, 1.0f}, {299, 15, -3, 0, 2.0f}, {299, 21, 6, 0, 4.0f}, {299, 6, -9, 0, 0.5f},
        {6, -10, 8, 0, 3.0f}, {6, -18, 2, 0, 5.0f}, {6, 2, -14, 0, 2.5f},
        {73, 26, -8, 0, 3.5f}, {73, 31, -2, 0, 4.5f},
        {197, 3, -2, 0, 1.5f},
    };
    for (const S& s : ss) {
        Spawn sp;
        sp.entry = s.entry;
        sp.x = w.spawnX + s.dx; sp.y = w.spawnY + s.dy; sp.z = w.spawnZ + s.dz; sp.o = s.o;
        sp.respawnMs = 30000;
        w.spawns.push_back(sp);
    }

    // ---- items
    sampleItem(w, 25, "Worn Shortsword", 1542, 1, 21, 1, 1, 1900, 1.0f, 3.0f);
    sampleItem(w, 38, "Recruit's Shirt", 9900, 1, 4, 1, 1, 0, 0.0f, 0.0f);
    sampleItem(w, 2589, "Linen Cloth", 6803, 1, 0, 20, 13, 0, 0.0f, 0.0f);
    sampleItem(w, 750, "Tough Wolf Meat", 6362, 1, 0, 10, 4, 0, 0.0f, 0.0f);

    // ---- loot
    auto loot = [&](uint32_t id, uint32_t lo, uint32_t hi, std::initializer_list<LootItem> items) {
        LootTable t;
        t.id = id; t.moneyMin = lo; t.moneyMax = hi;
        for (const LootItem& i : items) t.items.push_back(i);
        w.loot.push_back(std::move(t));
    };
    loot(1, 5, 23, {{750, 6000, 1, 2}, {2589, 3000, 1, 2}});
    loot(2, 4, 18, {{2589, 4000, 1, 1}});
    loot(3, 10, 35, {{2589, 5000, 1, 2}, {25, 1500, 1, 1}});

    // ---- spells (a deliberately small, documented subset)
    sampleSpell(w, 6603, "Attack", SpellKind::Melee, 0, 0, 0, 0, 5, 0, 0, 1, 2, 0, 0, false, true);
    sampleSpell(w, 78, "Heroic Strike", SpellKind::Melee, 0, 0, 0, 0, 5, 1, 15, 8, 12, 0, 0, false, true, 20);
    sampleSpell(w, 6673, "Battle Shout", SpellKind::Buff, 0, 0, 0, 0, 0, 1, 10, 0, 0, 120000, 0, false, false);
    sampleSpell(w, 355, "Taunt", SpellKind::Taunt, 0, 0, 0, 0, 5, 0, 0, 0, 0, 0, 0, false, false, 200);
    sampleSpell(w, 2050, "Lesser Heal", SpellKind::Heal, 1, 1500, 0, 0, 40, 0, 30, 40, 50, 0, 0, true, false);
    sampleSpell(w, 2061, "Flash Heal", SpellKind::Heal, 1, 1500, 0, 0, 40, 0, 45, 70, 85, 0, 0, true, false);
    sampleSpell(w, 585, "Smite", SpellKind::Damage, 1, 2000, 0, 0, 30, 0, 20, 12, 16, 0, 0, false, false);
    sampleSpell(w, 1243, "Power Word: Fortitude", SpellKind::Buff, 1, 0, 0, 0, 30, 0, 20, 0, 0, 1800000, 0, true, false);
    sampleSpell(w, 133, "Fireball", SpellKind::Damage, 2, 2500, 0, 0, 35, 0, 30, 14, 22, 0, 0, false, false);
    sampleSpell(w, 116, "Frostbolt", SpellKind::Damage, 4, 1800, 0, 0, 30, 0, 25, 12, 18, 0, 0, false, false);
    sampleSpell(w, 2136, "Fire Blast", SpellKind::Damage, 2, 0, 8000, 0, 20, 0, 25, 12, 16, 0, 0, false, false);
    sampleSpell(w, 589, "Shadow Word: Pain", SpellKind::Dot, 5, 0, 0, 0, 30, 0, 25, 6, 6, 18000, 2000, false, false);
    sampleSpell(w, 1752, "Sinister Strike", SpellKind::Melee, 0, 0, 0, 0, 5, 3, 45, 10, 14, 0, 0, false, true);
    sampleSpell(w, 2098, "Eviscerate", SpellKind::Melee, 0, 0, 0, 0, 5, 3, 35, 15, 20, 0, 0, false, true);
    sampleSpell(w, 1766, "Kick", SpellKind::Interrupt, 0, 0, 10000, 0, 5, 3, 25, 0, 0, 0, 0, false, false);

    // ---- the four companions
    auto bot = [&](int i, const char* name, uint8_t race, uint8_t cls, uint8_t gender, Role role, uint16_t lvl,
                   uint32_t hp, uint32_t power, uint8_t pt, uint32_t display, std::initializer_list<uint32_t> spells) {
        BotTemplate& b = w.bots[(size_t)i];
        b.name = name; b.race = race; b.cls = cls; b.gender = gender; b.role = role;
        b.level = lvl; b.hp = hp; b.power = power; b.powerType = pt; b.displayId = display;
        b.skin = 1; b.face = 1;
        b.spellCount = 0;
        for (uint32_t s : spells) b.spells[b.spellCount++] = s;
        b.equipment[15] = 25;   // main hand
        b.equipment[3] = 38;    // shirt
        b.followDistance = role == Role::Tank ? 3.5f : 6.0f;
    };
    //        i  name          race cls gender role            lvl hp  power pt display
    bot(0, "Brom", 1, 1, 0, Role::Tank, 10, 320, 100, 1, 49, {6603, 78, 355, 6673});
    bot(1, "Elara", 1, 5, 1, Role::Healer, 10, 240, 260, 0, 50, {585, 2050, 2061, 1243});
    bot(2, "Mira", 7, 8, 1, Role::Caster, 10, 200, 300, 0, 60, {133, 116, 2136});
    bot(3, "Rik", 3, 4, 0, Role::Dps, 10, 230, 100, 3, 51, {6603, 1752, 2098, 1766});

    // ---- quests
    QuestDef q;
    q.id = 7;
    q.title = "Kobold Camp Cleanup";
    q.details = "Kobold vermin have been seen near the abbey. Thin their numbers.";
    q.completion = "The abbey is safer already.";
    q.level = 2;
    q.giverCreature = 197;
    q.objective.kind = 0;
    q.objective.target = 6;
    q.objective.count = 5;
    q.objective.text = "Kobold Vermin slain";
    q.rewardXp = 250;
    q.rewardMoney = 100;
    q.rewardItems[0] = 2589;
    q.rewardCounts[0] = 3;
    w.quests.push_back(q);

    // ---- faction hostility (both directions are required explicitly)
    auto hostile = [&](uint32_t a, uint32_t b) { w.hostility.push_back(HostilePair{a, b}); };
    hostile(factionHuman, factionMonster); hostile(factionMonster, factionHuman);
    hostile(factionHuman, factionDefias); hostile(factionDefias, factionHuman);
    (void)factionStormwind;

    for (QuestDef& q : w.quests) normalizeQuest(q);
    addCompanionKits(w);
    addBasicsQuests(w);
    w.indexQuests();
    return w.validate().empty();
}

// ---------------------------------------------------------------- WoWVita: quests
void normalizeQuest(QuestDef& q) {
    if (!q.givers.empty() || !q.enders.empty() || q.basics) return;   // already whole
    if (q.giverCreature) { q.givers.push_back(q.giverCreature); q.enders.push_back(q.giverCreature); }
    if (q.objective.count) {
        if (q.objective.kind == 0) { q.killEntry[0] = q.objective.target; q.killCount[0] = q.objective.count; q.objText[0] = q.objective.text; }
        else { q.reqItem[0] = q.objective.target; q.reqItemCount[0] = q.objective.count; }
    }
    for (int k = 0; k < 3; ++k) { q.rewItem[(size_t)k] = q.rewardItems[(size_t)k]; q.rewCount[(size_t)k] = q.rewardCounts[(size_t)k]; }
    q.money = (int32_t)q.rewardMoney;
    q.objectivesText = q.objective.text;
    q.requestText = q.completion;
    q.rewardText = q.completion;
}

const GoTemplate* WorldData::gameObject(uint32_t entry) const {
    auto it = goIndex.find(entry);
    return it == goIndex.end() ? nullptr : &goTemplates[it->second];
}


const SpellInfo* WorldData::spellInfo(uint32_t id) const {
    auto it = spellInfoIndex.find(id);
    return it == spellInfoIndex.end() ? nullptr : &spellInfos[it->second];
}

const ItemStats* WorldData::itemStat(uint32_t entry) const {
    auto it = itemStats.find(entry);
    return it == itemStats.end() ? nullptr : &it->second;
}

// Without spellidx.txt (the game's SpellCastTimes / SpellDuration / SpellRange / SpellRadius) these guesses keep spells
// working: a cast time from the index's usual values, 30 s auras, 30 yd spells, 10 yd areas.
int32_t WorldData::castTimeMs(const SpellInfo& s, uint32_t level) const {
    auto it = castTimes.find(s.castingTimeIndex);
    if (it == castTimes.end()) {
        static const int32_t kGuess[] = {0, 0, 250, 500, 1000, 2000, 5000, 10000, 20000, 30000, 1000, 2000, 5000, 1500, 3000, 4000};
        return s.castingTimeIndex < sizeof(kGuess) / sizeof(kGuess[0]) ? kGuess[s.castingTimeIndex] : 1500;
    }
    int32_t ms = it->second.base + it->second.perLevel * (int32_t)level;
    return std::max(ms, it->second.minimum);
}

// SpellEntry::CalculateDefaultCoefficient / GetCastTimeForBonus and CalculateLevelPenalty (the three effect rows whose coefficient is -1)
float WorldData::bonusCoefficient(const SpellInfo& s, int k) const {
    if (s.bonusCoef[k] >= 0.0f) return s.bonusCoef[k];
    const uint32_t key = s.id * 4 + (uint32_t)k;
    if (auto c = bonusCoefCache_.find(key); c != bonusCoefCache_.end()) return c->second;
    auto isArea = [](uint32_t t) { static const uint8_t kArea[] = {7, 8, 15, 16, 20, 24, 28, 30, 31, 33, 34, 37, 52, 56, 61}; for (uint8_t a : kArea) if (t == a) return true; return false; };
    const bool dot = s.effect[k] == 6 && (s.aura[k] == 3 || s.aura[k] == 8 || s.aura[k] == 53);
    const bool channeled = (s.attrEx & 0x44) != 0;
    auto durationOf = [&]() -> int32_t {
        auto it = durations.find(s.durationIndex);
        if (it == durations.end()) return 0;
        return it->second.base == -1 ? -1 : std::abs(it->second.base);
    };
    auto castOf = [&]() -> int32_t {   // GetCastTime(nullptr): rank 0
        auto it = castTimes.find(s.castingTimeIndex);
        if (it == castTimes.end()) return 0;
        return std::max(it->second.base + it->second.perLevel * (0 - (int32_t)s.baseLevel), it->second.minimum);
    };
    int32_t cast = !channeled ? castOf() : durationOf();
    if (cast > 7000) cast = 7000;
    if (cast < 1500) cast = 1500;
    if (dot && !channeled) cast = 3500;
    int32_t overTime = 0; int effects = 0; bool direct = false, area = false;
    for (int i = 0; i < 3; ++i) if (isArea(s.targetA[i]) || isArea(s.targetB[i])) area = true;
    for (int i = 0; i < 3; ++i) {
        switch (s.effect[i]) {
            case 2: case 8: case 9: case 7: case 62: case 10: direct = true; break;
            case 6:
                switch (s.aura[i]) {
                    case 3: case 8: case 53: if (durationOf()) overTime = durationOf(); break;
                    case 4: ++effects; break;
                    case 33: ++effects; break;
                    case 5: case 12: case 26: effects += 2; break;
                    default: break;
                }
                break;
            default: break;
        }
    }
    if (overTime > 0 && cast > 0 && direct) {
        int32_t orig = castOf();
        if (orig > 7000) orig = 7000;
        if (orig < 1500) orig = 1500;
        const float pt = ((float)overTime / 15000.0f) / (((float)overTime / 15000.0f) + ((float)orig / 3500.0f));
        if (dot) cast = (int32_t)((float)cast * pt);
        else if (pt < 1.0f) cast = (int32_t)((float)cast * (1.0f - pt));
        else cast = 0;
    }
    if (area) cast /= 2;
    for (int j = 0; j < 3; ++j)
        if (s.effect[j] == 9 || (s.effect[j] == 6 && s.aura[j] == 53)) { cast /= 2; break; }
    float castF = (float)cast;
    for (int i = 0; i < effects; ++i) castF *= 0.95f;
    float dotFactor = 1.0f;
    if (dot) {
        if (!channeled) dotFactor = (float)durationOf() / 15000.0f;
        int ticks = 6;   // GetAuraMaxTicks
        const int32_t d = durationOf() > 30000 ? 30000 : durationOf();
        if (d == 0) ticks = 1;
        else for (int j = 0; j < 3; ++j)
            if (s.effect[j] == 6 && (s.aura[j] == 3 || s.aura[j] == 8 || s.aura[j] == 53)) { if (s.amplitude[j]) ticks = (int)(d / (int32_t)s.amplitude[j]); break; }
        if (ticks) dotFactor /= (float)ticks;
    }
    const float penalty = (s.spellLevel <= 0 || s.spellLevel > 20) ? 1.0f : 1.0f - (20.0f - (float)s.spellLevel) * 0.0375f;   // CalculateLevelPenalty
    const float c = castF / 3500.0f * dotFactor * penalty;
    bonusCoefCache_[key] = c;
    return c;
}

int32_t WorldData::durationMs(const SpellInfo& s, uint32_t level) const {
    if (!s.durationIndex) return 0;
    auto it = durations.find(s.durationIndex);
    if (it == durations.end()) {
        const SpellDef* d = spell(s.id);
        if (d && d->durationMs) return (int32_t)d->durationMs;
        // (no table to read it from: what is plainly permanent stays until cancelled - mounts, forms, stealth, aspects, auras,
        // stances - not 30 s, which cut a mount or Aspect of the Monkey off)
        for (int k = 0; k < 3; ++k)
            if (s.effect[k] == 6 && (s.aura[k] == 78 || s.aura[k] == 36 || s.aura[k] == 16)) return -1;
        if (s.name.rfind("Aspect of", 0) == 0 || s.name.rfind("Summon ", 0) == 0 && s.aura[0] == 78) return -1;
        return 30000;
    }   // (no spellidx.txt: the pack's own value first)
    int32_t ms = it->second.base;
    if (ms < 0) return -1;   // until cancelled
    ms += it->second.perLevel * (int32_t)level;
    if (it->second.maximum > 0) ms = std::min(ms, it->second.maximum);
    return ms;
}

float WorldData::rangeMax(const SpellInfo& s) const {
    auto it = ranges.find(s.rangeIndex);
    if (it == ranges.end()) return s.rangeIndex == 1 ? 0.0f : s.rangeIndex == 2 ? 5.0f : 30.0f;
    return it->second.maxR;
}

float WorldData::rangeMin(const SpellInfo& s) const {
    auto it = ranges.find(s.rangeIndex);
    return it == ranges.end() ? 0.0f : it->second.minR;
}

float WorldData::radius(const SpellInfo& s, int k) const {
    if (!s.radiusIndex[k]) return 0.0f;
    auto it = radii.find(s.radiusIndex[k]);
    return it == radii.end() ? 10.0f : it->second.radius;
}

bool loadSpellIndex(const char* path, WorldData& w) {
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    char line[256];
    size_t n = 0;
    while (std::fgets(line, sizeof line, f)) {
        char kind = line[0];
        unsigned id = 0;
        if (kind == 'C' || kind == 'D') {
            int a = 0, b = 0, c = 0;
            if (std::sscanf(line + 1, "%u %d %d %d", &id, &a, &b, &c) == 4) {
                if (kind == 'C') w.castTimes[id] = SpellCastTime{a, b, c};
                else w.durations[id] = SpellDurationRow{a, b, c};
                ++n;
            }
        } else if (kind == 'R') {
            float a = 0, b = 0;
            if (std::sscanf(line + 1, "%u %f %f", &id, &a, &b) == 3) { w.ranges[id] = SpellRangeRow{a, b}; ++n; }
        } else if (kind == 'A') {
            float a = 0, b = 0, c = 0;
            if (std::sscanf(line + 1, "%u %f %f %f", &id, &a, &b, &c) == 4) { w.radii[id] = SpellRadiusRow{a, b, c}; ++n; }
        }
    }
    std::fclose(f);
    w.spellIndexLoaded = n > 0;
    return n > 0;
}

// remainders 22 (I4): the "@randprop<TAB>id<TAB>name" lines of spells.txt (the client reads the same
// lines for tooltips; the auction search needs the suffix server-side, as upstream does)
bool loadRandPropNames(const char* path, WorldData& w) {
    FILE* f = std::fopen(path, "rb");
    if (!f) return false;
    char line[512];
    size_t n = 0;
    while (std::fgets(line, sizeof line, f)) {
        if (std::strncmp(line, "@randprop\t", 10)) continue;
        char* p = line + 10;
        char* tab = std::strchr(p, '\t');
        if (!tab) continue;
        *tab = 0;
        std::string nm = tab + 1;
        while (!nm.empty() && (nm.back() == '\n' || nm.back() == '\r')) nm.pop_back();
        const uint32_t id = (uint32_t)std::strtoul(p, nullptr, 10);
        if (id && !nm.empty()) { w.randPropNames[id] = nm; ++n; }
    }
    std::fclose(f);
    return n > 0;
}

const QuestDef* WorldData::quest(uint32_t id) const {
    auto it = questIndex.find(id);
    return it == questIndex.end() ? nullptr : &quests[it->second];
}

void WorldData::indexQuests() {
    questIndex.clear();
    questsByGiver.clear();
    questsByEnder.clear();
    questsByGoGiver.clear();
    questsByGoEnder.clear();
    questPrevChain.clear();
    questStartItem.clear();
    for (size_t i = 0; i < quests.size(); ++i) {
        const QuestDef& q = quests[i];
        questIndex[q.id] = (uint32_t)i;
        for (uint32_t g : q.givers) questsByGiver[g].push_back(q.id);
        for (uint32_t e : q.enders) questsByEnder[e].push_back(q.id);
        for (uint32_t g : q.goGivers) questsByGoGiver[g].push_back(q.id);
        for (uint32_t e : q.goEnders) questsByGoEnder[e].push_back(q.id);
        if (q.nextInChain) questPrevChain[q.nextInChain].push_back(q.id);   // parity audit Q1: SatisfyQuestPrevChain
    }
    for (const auto& [entry, st] : itemStats)
        if (st.startQuest && !questStartItem.count(st.startQuest)) questStartItem[st.startQuest] = entry;
}

// Microbot WoW's companion quests. Its wiki: from the <Companions> NPC, handed in at the companion NPCs in city inns,
// four companions at level 14 when they are done. Here any innkeeper gives and takes them; the objectives are WoWVita's
// (the wiki does not list them). Objective "creatures" are markers the server counts itself (kBasicsMark + n).
void addBasicsQuests(WorldData& w) {
    struct B { uint32_t id; uint16_t level; const char* title; const char* details; const char* objectives;
               const char* o1; uint16_t c1; const char* o2; uint16_t c2; uint32_t money, xp; };
    static const B kB[4] = {
        {kBasicsQuest + 1, 1, "The Basics I",
         "Adventurers looking for work pass through every inn, $N. Hire one and they will follow you, fight beside you and heal "
         "you.$B$BTalk to me and choose a class and a role, or use Social > Allies > Hire while you stand near an innkeeper. "
         "The first one costs next to nothing.",
         "Hire a companion at an innkeeper.", "Companion hired", 1, nullptr, 0, 50, 100},
        {kBasicsQuest + 2, 5, "The Basics II",
         "A companion does what you tell it. Give yours an order - Social > Allies, or .z come, .z stay, .z move - and then "
         "win a few fights together.$B$BDo that and I will trust you with a second one.",
         "Give your companions an order, then defeat 5 enemies with a companion at your side.", "Order given", 1,
         "Enemies defeated with a companion", 5, 200, 400},
        {kBasicsQuest + 3, 10, "The Basics III",
         "With two at your back you must tell them what matters. Mark an enemy for them - Allies > Marks > Focus it, or "
         ".z focusmark - and they kill it first.$B$BMark one, then show me you can lead two.",
         "Mark an enemy for your companions (Focus it), then defeat 8 enemies with two companions at your side.",
         "Enemy marked", 1, "Enemies defeated with two companions", 8, 500, 900},
        {kBasicsQuest + 4, 14, "The Basics IV",
         "One last lesson, $N: a full party. Lead three companions through twelve fights and the fourth seat is yours.",
         "Defeat 12 enemies with three companions at your side.", "Enemies defeated with three companions", 12, nullptr, 0,
         1000, 1500},
    };
    for (int i = 0; i < 4; ++i) {
        const B& b = kB[i];
        bool have = false;
        for (const QuestDef& q : w.quests) have = have || q.id == b.id;
        if (have) continue;
        QuestDef q;
        q.id = b.id;
        q.basics = (uint8_t)(i + 1);
        q.level = q.minLevel = b.level;
        q.title = b.title;
        q.details = b.details;
        q.objectivesText = b.objectives;
        q.requestText = "Well, $N? How do your companions fare?";
        q.rewardText = "Well done, $N. You lead them well.";
        q.completion = q.requestText;
        if (i) q.prev.push_back((int32_t)(b.id - 1));
        q.nextInChain = i < 3 ? b.id + 1 : 0;
        q.killEntry[0] = kBasicsMark + 1; q.killCount[0] = b.c1; q.objText[0] = b.o1;
        if (b.o2) { q.killEntry[1] = kBasicsMark + 2; q.killCount[1] = b.c2; q.objText[1] = b.o2; }
        q.money = (int32_t)b.money;
        q.rewardXp = b.xp;
        w.quests.push_back(std::move(q));
    }
}

// ---------------------------------------------------------------- WoWVita: companions of every class (Microbot's ".z add")
// The packs carry the spells of the four default companions only; a hired paladin, hunter, warlock, druid or shaman
// needs its own. These are added once after loading (an id the pack already has is kept as the pack has it).
void addCompanionKits(WorldData& w) {
    auto add = [&](uint32_t id, const char* name, SpellKind kind, uint8_t school, uint32_t castMs, uint32_t cd, float maxR,
                   uint8_t pt, uint32_t cost, int32_t lo, int32_t hi, uint32_t dur, uint32_t tick, bool friendly, bool melee,
                   int32_t threat = 0) {
        if (w.spell(id)) return;
        sampleSpell(w, id, name, kind, school, castMs, cd, 0, maxR, pt, cost, lo, hi, dur, tick, friendly, melee, threat);
    };
    // the default companions' (packs made before the kits had them all)
    add(6603, "Attack", SpellKind::Melee, 0, 0, 0, 5, 0, 0, 1, 2, 0, 0, false, true);
    add(78, "Heroic Strike", SpellKind::Melee, 0, 0, 0, 5, 1, 15, 8, 12, 0, 0, false, true, 20);
    add(355, "Taunt", SpellKind::Taunt, 0, 0, 0, 5, 0, 0, 0, 0, 0, 0, false, false, 200);
    add(2050, "Lesser Heal", SpellKind::Heal, 1, 1500, 0, 40, 0, 30, 40, 50, 0, 0, true, false);
    add(585, "Smite", SpellKind::Damage, 1, 2000, 0, 30, 0, 20, 12, 16, 0, 0, false, false);
    add(589, "Shadow Word: Pain", SpellKind::Dot, 5, 0, 0, 30, 0, 25, 6, 6, 18000, 2000, false, false);
    add(133, "Fireball", SpellKind::Damage, 2, 2500, 0, 35, 0, 30, 14, 22, 0, 0, false, false);
    add(116, "Frostbolt", SpellKind::Damage, 4, 1800, 0, 30, 0, 25, 12, 18, 0, 0, false, false);
    add(1752, "Sinister Strike", SpellKind::Melee, 0, 0, 0, 5, 3, 45, 10, 14, 0, 0, false, true);
    add(2098, "Eviscerate", SpellKind::Melee, 0, 0, 0, 5, 3, 35, 15, 20, 0, 0, false, true);
    add(1766, "Kick", SpellKind::Interrupt, 0, 0, 10000, 5, 3, 25, 0, 0, 0, 0, false, false);
    add(6673, "Battle Shout", SpellKind::Buff, 0, 0, 0, 0, 1, 10, 0, 0, 120000, 0, false, false);
    add(2061, "Flash Heal", SpellKind::Heal, 1, 1500, 0, 40, 0, 45, 70, 85, 0, 0, true, false);
    add(1243, "Power Word: Fortitude", SpellKind::Buff, 1, 0, 0, 30, 0, 20, 0, 0, 1800000, 0, true, false);
    add(2136, "Fire Blast", SpellKind::Damage, 2, 0, 8000, 20, 0, 25, 12, 16, 0, 0, false, false);
    // paladin
    add(639, "Holy Light", SpellKind::Heal, 1, 2500, 0, 40, 0, 50, 80, 100, 0, 0, true, false);
    add(20271, "Judgement", SpellKind::Damage, 1, 0, 10000, 10, 0, 25, 18, 26, 0, 0, false, false, 40);
    add(19740, "Blessing of Might", SpellKind::Buff, 1, 0, 0, 30, 0, 20, 0, 0, 300000, 0, true, false);
    // hunter
    add(75, "Auto Shot", SpellKind::Damage, 0, 0, 2500, 35, 0, 0, 8, 13, 0, 0, false, false);
    add(3044, "Arcane Shot", SpellKind::Damage, 6, 0, 6000, 35, 0, 25, 13, 18, 0, 0, false, false);
    add(1978, "Serpent Sting", SpellKind::Dot, 3, 0, 0, 35, 0, 15, 4, 4, 15000, 3000, false, false);
    // warlock
    add(686, "Shadow Bolt", SpellKind::Damage, 5, 1700, 0, 30, 0, 25, 13, 18, 0, 0, false, false);
    add(172, "Corruption", SpellKind::Dot, 5, 0, 0, 30, 0, 35, 8, 8, 12000, 3000, false, false);
    // druid
    add(5176, "Wrath", SpellKind::Damage, 3, 1500, 0, 30, 0, 20, 12, 15, 0, 0, false, false);
    add(8921, "Moonfire", SpellKind::Damage, 6, 0, 0, 30, 0, 25, 9, 12, 0, 0, false, false);
    add(5185, "Healing Touch", SpellKind::Heal, 3, 1500, 0, 40, 0, 25, 40, 55, 0, 0, true, false);
    add(1126, "Mark of the Wild", SpellKind::Buff, 3, 0, 0, 30, 0, 20, 0, 0, 1800000, 0, true, false);
    add(6795, "Growl", SpellKind::Taunt, 0, 0, 10000, 5, 0, 0, 0, 0, 0, 0, false, false, 200);
    // shaman
    add(403, "Lightning Bolt", SpellKind::Damage, 3, 1500, 0, 30, 0, 20, 13, 17, 0, 0, false, false);
    add(8042, "Earth Shock", SpellKind::Damage, 3, 0, 6000, 20, 0, 30, 19, 22, 0, 0, false, false, 60);
    add(331, "Healing Wave", SpellKind::Heal, 3, 1500, 0, 40, 0, 25, 34, 44, 0, 0, true, false);
    // the specs' own (Microbot's talents page: prot / arms / fury, holy / shadow, fire / frost / arcane, feral / balance /
    // resto, enhancement / elemental / resto ...)
    add(772, "Rend", SpellKind::Dot, 0, 0, 0, 5, 1, 10, 5, 5, 9000, 3000, false, false);
    add(6807, "Maul", SpellKind::Melee, 0, 0, 0, 5, 1, 15, 10, 14, 0, 0, false, true, 30);
    add(1082, "Claw", SpellKind::Melee, 0, 0, 0, 5, 3, 45, 10, 14, 0, 0, false, true);
    add(1079, "Rip", SpellKind::Dot, 0, 0, 0, 5, 3, 30, 6, 6, 12000, 2000, false, false);
    add(19434, "Aimed Shot", SpellKind::Damage, 0, 3000, 6000, 35, 0, 35, 30, 40, 0, 0, false, false);
    add(8092, "Mind Blast", SpellKind::Damage, 5, 1500, 8000, 30, 0, 50, 30, 36, 0, 0, false, false);
    add(15407, "Mind Flay", SpellKind::Damage, 5, 3000, 0, 20, 0, 45, 30, 36, 0, 0, false, false);
    add(5143, "Arcane Missiles", SpellKind::Damage, 6, 3000, 0, 30, 0, 85, 30, 36, 0, 0, false, false);
    add(348, "Immolate", SpellKind::Damage, 2, 2000, 0, 30, 0, 25, 14, 18, 0, 0, false, false);
    add(8050, "Flame Shock", SpellKind::Dot, 2, 0, 6000, 20, 0, 30, 6, 6, 12000, 3000, false, false);
    add(774, "Rejuvenation", SpellKind::Heal, 3, 0, 0, 40, 0, 25, 30, 36, 0, 0, true, false);
    add(1064, "Chain Heal", SpellKind::Heal, 3, 2500, 0, 40, 0, 60, 50, 60, 0, 0, true, false);
    // area spells (SpellDef::radius > 0: everything around the target - or the caster, when it is a melee-range one - is hit)
    auto area = [&](uint32_t id, const char* name, uint8_t school, uint32_t castMs, uint32_t cd, float maxR, uint8_t pt,
                    uint32_t cost, int32_t lo, int32_t hi, float radius, int32_t threat = 0) {
        if (w.spell(id)) return;
        add(id, name, SpellKind::Damage, school, castMs, cd, maxR, pt, cost, lo, hi, 0, 0, false, false, threat);
        for (SpellDef& d : w.spells)
            if (d.id == id) d.radius = radius;
    };
    area(6343, "Thunder Clap", 0, 0, 4000, 5, 1, 20, 10, 14, 8, 40);
    area(845, "Cleave", 0, 0, 0, 5, 1, 20, 9, 12, 5, 10);
    area(26573, "Consecration", 1, 0, 8000, 5, 0, 60, 12, 16, 8, 60);
    area(2643, "Multi-Shot", 0, 0, 10000, 35, 0, 50, 14, 18, 6);
    area(15237, "Holy Nova", 1, 0, 0, 5, 0, 70, 10, 14, 10);
    area(2120, "Flamestrike", 2, 3000, 0, 30, 0, 90, 24, 30, 8);
    area(10, "Blizzard", 4, 2000, 0, 30, 0, 80, 18, 24, 8);
    area(1449, "Arcane Explosion", 6, 0, 0, 5, 0, 70, 14, 18, 10);
    area(5740, "Rain of Fire", 2, 2000, 0, 30, 0, 90, 18, 24, 8);
    area(779, "Swipe", 0, 0, 0, 5, 1, 20, 10, 14, 5, 40);
    area(16914, "Hurricane", 3, 2000, 0, 30, 0, 90, 18, 24, 10);
    area(421, "Chain Lightning", 3, 1500, 6000, 30, 0, 80, 22, 28, 8);
    area(1535, "Fire Nova Totem", 2, 0, 15000, 5, 0, 60, 16, 22, 10);
}

namespace {
// Microbot's specs (its .z commands page and talents page). Each spec: the roles it fills (first = its default) and its spells.
struct Spec { const char* name; Role roles[2]; uint8_t nroles; uint32_t spells[7]; };
struct Kit { uint8_t cls; const char* name; uint8_t raceA, raceH, powerType; Spec specs[3]; uint8_t nspecs; };
const Kit* kitOf(uint8_t cls) {
    static const Kit kKits[] = {
        {1, "warrior", 1, 2, 1, {{"protection", {Role::Tank}, 1, {6603, 355, 78, 6343, 6673}},
                                 {"arms", {Role::Dps}, 1, {6603, 78, 772, 6343, 6673}},
                                 {"fury", {Role::Dps}, 1, {6603, 78, 845, 6673}}}, 3},
        {2, "paladin", 3, 0, 0, {{"might", {Role::Tank, Role::Dps}, 2, {6603, 20271, 26573, 19740}},
                                 {"magic", {Role::Healer}, 1, {639, 20271, 26573, 19740, 6603}}}, 2},
        {3, "hunter", 3, 8, 0, {{"marksmanship", {Role::Caster}, 1, {75, 19434, 3044, 2643, 1978}},
                                {"beastmastery", {Role::Caster}, 1, {75, 3044, 1978, 2643}}}, 2},
        {4, "rogue", 1, 5, 3, {{"combat", {Role::Dps}, 1, {6603, 1752, 2098, 1766}}}, 1},
        {5, "priest", 1, 5, 0, {{"holy", {Role::Healer}, 1, {2061, 2050, 15237, 1243, 585}},
                                {"shadow", {Role::Caster}, 1, {8092, 589, 15407, 15237, 1243}}}, 2},
        {7, "shaman", 0, 8, 0, {{"enhancement", {Role::Dps, Role::Tank}, 2, {6603, 8042, 8050, 1535}},
                                {"elemental", {Role::Caster}, 1, {403, 421, 8050, 8042}},
                                {"restoration", {Role::Healer}, 1, {1064, 331, 403}}}, 3},
        {8, "mage", 1, 8, 0, {{"fire", {Role::Caster}, 1, {133, 2136, 2120}},
                              {"frost", {Role::Caster}, 1, {116, 10, 2136}},
                              {"arcane", {Role::Caster}, 1, {5143, 1449, 2136}}}, 3},
        {9, "warlock", 1, 5, 0, {{"destruction", {Role::Caster}, 1, {686, 348, 172, 5740}}}, 1},
        {11, "druid", 4, 6, 0, {{"feral", {Role::Tank, Role::Dps}, 2, {6603, 6795, 6807, 779, 1082, 1079}},
                                {"balance", {Role::Caster}, 1, {5176, 8921, 16914, 1126}},
                                {"restoration", {Role::Healer}, 1, {5185, 774, 1126, 5176}}}, 3},
    };
    for (const Kit& k : kKits)
        if (k.cls == cls) return &k;
    return nullptr;
}
bool specFills(const Spec& s, Role r) {
    for (uint8_t i = 0; i < s.nroles; ++i)
        if (s.roles[i] == r) return true;
    return false;
}
}  // namespace

const char* companionClassName(uint8_t cls) { const Kit* k = kitOf(cls); return k ? k->name : "?"; }

bool companionCanFill(uint8_t cls, Role role) {
    const Kit* k = kitOf(cls);
    if (!k) return false;
    for (uint8_t i = 0; i < k->nspecs; ++i)
        if (specFills(k->specs[i], role)) return true;
    return false;
}

Role companionDefaultRole(uint8_t cls) {
    const Kit* k = kitOf(cls);
    return k ? k->specs[0].roles[0] : Role::Dps;
}

int companionSpecByName(uint8_t cls, const std::string& name) {
    const Kit* k = kitOf(cls);
    if (!k || name.empty()) return -1;
    static const struct { const char* alias; const char* spec; } kAlias[] = {
        {"prot", "protection"}, {"tank", ""}, {"ret", "might"}, {"retribution", "might"}, {"holy", "holy"},
        {"mm", "marksmanship"}, {"marks", "marksmanship"}, {"bm", "beastmastery"}, {"beast", "beastmastery"},
        {"destro", "destruction"}, {"enh", "enhancement"}, {"ele", "elemental"}, {"resto", "restoration"},
        {"cat", "feral"}, {"bear", "feral"}, {"boomkin", "balance"}, {"moonkin", "balance"}};
    std::string n = name;
    for (const auto& a : kAlias)
        if (n == a.alias && a.spec[0]) n = a.spec;
    if (cls == 2 && (n == "holy" || n == "shockadin")) n = "magic";
    if (cls == 2 && n == "protection") n = "might";
    for (uint8_t i = 0; i < k->nspecs; ++i)
        if (n == k->specs[i].name || (n.size() >= 4 && std::string(k->specs[i].name).rfind(n, 0) == 0)) return i;
    return -1;
}

const char* companionSpecName(uint8_t cls, int spec) {
    const Kit* k = kitOf(cls);
    return k && spec >= 0 && spec < k->nspecs ? k->specs[spec].name : "";
}

int companionSpecCount(uint8_t cls) { const Kit* k = kitOf(cls); return k ? k->nspecs : 0; }

int companionPickSpec(uint8_t cls, Role role, int spec) {
    const Kit* k = kitOf(cls);
    if (!k) return -1;
    if (spec >= 0 && spec < k->nspecs && specFills(k->specs[spec], role)) return spec;
    for (uint8_t i = 0; i < k->nspecs; ++i)
        if (specFills(k->specs[i], role)) return i;
    return -1;
}

Role companionSpecRole(uint8_t cls, int spec) {
    const Kit* k = kitOf(cls);
    return k && spec >= 0 && spec < k->nspecs ? k->specs[spec].roles[0] : companionDefaultRole(cls);
}

bool companionClassForFaction(uint8_t cls, bool horde) {
    const Kit* k = kitOf(cls);
    return k && (horde ? k->raceH : k->raceA) != 0;
}

bool companionRaceFits(uint8_t race, uint8_t cls, bool horde) {
    static const uint16_t kClasses[9] = {   // classes each race can be (bit = class id), 1.12
        0,
        (1 << 1) | (1 << 2) | (1 << 4) | (1 << 5) | (1 << 8) | (1 << 9),           // human
        (1 << 1) | (1 << 3) | (1 << 4) | (1 << 7) | (1 << 9),                      // orc
        (1 << 1) | (1 << 2) | (1 << 3) | (1 << 4) | (1 << 5),                      // dwarf
        (1 << 1) | (1 << 3) | (1 << 4) | (1 << 5) | (1 << 11),                     // night elf
        (1 << 1) | (1 << 4) | (1 << 5) | (1 << 8) | (1 << 9),                      // undead
        (1 << 1) | (1 << 3) | (1 << 7) | (1 << 11),                                // tauren
        (1 << 1) | (1 << 4) | (1 << 8) | (1 << 9),                                 // gnome
        (1 << 1) | (1 << 3) | (1 << 4) | (1 << 5) | (1 << 7) | (1 << 8),           // troll
    };
    if (race < 1 || race > 8) return false;
    const bool raceHorde = race == 2 || race == 5 || race == 6 || race == 8;
    return raceHorde == horde && (kClasses[race] & (1 << cls)) != 0;
}

void companionStats(uint8_t cls, Role role, uint16_t level, uint32_t* maxHp, uint32_t* maxPower) {
    const Kit* k = kitOf(cls);
    const uint8_t pt = k ? k->powerType : 0;
    const uint32_t per = role == Role::Tank ? 30u : role == Role::Healer ? 22u : role == Role::Caster ? 20u : 24u;
    if (maxHp) *maxHp = 40u + per * level;
    if (maxPower) *maxPower = pt == 0 ? 60u + 24u * level : 100u;
}

bool companionProfile(const WorldData& w, uint8_t cls, Role role, uint8_t race, uint8_t gender, uint16_t level,
                      const std::string& name, CharacterProfile& out, int spec, bool horde) {
    const Kit* k = kitOf(cls);
    if (!k) return false;
    if (!companionCanFill(cls, role)) role = companionDefaultRole(cls);
    spec = companionPickSpec(cls, role, spec);
    if (spec < 0) return false;
    CharacterProfile p;
    p.used = true;
    p.isBot = true;
    p.skinLook[0] = 1;   // a hired companion: its class / role / spells are its own (not the pack's template)
    p.skinLook[1] = (uint8_t)spec;
    p.name = name;
    const uint8_t defRace = horde ? k->raceH : k->raceA;
    p.race = race && companionRaceFits(race, cls, horde) ? race : (defRace ? defRace : (horde ? 2 : 1));
    p.cls = cls;
    p.gender = gender;
    p.role = (uint8_t)role;
    p.level = level ? level : 1;
    companionStats(cls, role, p.level, &p.maxHp, &p.maxPower);
    p.hp = (int32_t)p.maxHp;
    p.powerType = k->powerType;
    p.power = k->powerType == 1 ? 0 : (int32_t)p.maxPower;
    p.spellCount = 0;
    for (uint32_t id : k->specs[spec].spells)
        if (id && p.spellCount < p.spells.size() && w.spell(id)) p.spells[p.spellCount++] = id;
    if (role == Role::Healer) {   // a healer's heals first (its AI looks them up in order)
        std::stable_partition(p.spells.begin(), p.spells.begin() + p.spellCount, [&](uint32_t id) {
            const SpellDef* s = w.spell(id);
            return s && s->kind == SpellKind::Heal;
        });
    }
    p.equipment[15] = w.item(25) ? 25 : 0;   // a main hand
    p.equipment[3] = w.item(38) ? 38 : 0;    // a shirt
    out = p;
    return true;
}

// Microbot's hiring fee: 1 copper at level 1, at 60 1g / 1g 50s / 2g 50s / 5g for the 1st..4th companion (its wiki);
// between them a curve through those two points (the wiki gives no other levels).
uint32_t companionHireCost(int nth, uint16_t level) {
    static const uint32_t kAt60[4] = {10000, 15000, 25000, 50000};
    const uint32_t base = kAt60[std::max(0, std::min(3, nth))];
    const double f = std::pow(std::min<double>(60, std::max<double>(1, level)) / 60.0, 2.25);
    const uint32_t c = (uint32_t)(base * f + 0.5);
    return std::max<uint32_t>(1u, c);
}

// WoWVita step 7: the game's WorldSafeLocs.dbc (converter: safelocs.txt, "G id map x y z")
bool WorldData::loadSafeLocs(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    char line[2048];   // pack8: a name-filter pattern (X/Y) can run long
    while (fgets(line, sizeof line, f)) {
        unsigned id = 0, map = 0;
        float x = 0, y = 0, z = 0;
        if (line[0] == 'G' && sscanf(line + 1, "%u %u %f %f %f", &id, &map, &x, &y, &z) == 5) safeLocs[id] = {map, x, y, z};
        if (line[0] == 'D') {   // WoWVita durability: D level m0 .. m28 (DurabilityCosts.dbc)
            char* s = line + 1;
            char* end = nullptr;
            const unsigned long lvl = strtoul(s, &end, 10);
            std::array<uint32_t, 29> m{};
            int n = 0;
            for (s = end; n < 29; ++n) { const unsigned long v = strtoul(s, &end, 10); if (end == s) break; m[(size_t)n] = (uint32_t)v; s = end; }
            if (n == 29) durCosts[(uint32_t)lvl] = m;
        }
        float mod = 0;
        if (line[0] == 'Q' && sscanf(line + 1, "%u %f", &id, &mod) == 2) durQuality[id] = mod;   // DurabilityQuality.dbc
        if (line[0] == 'A') {   // parity sweep 4: A id map zone exploreBit flags level (AreaTable.dbc)
            unsigned aid = 0, amap = 0, azone = 0, abit = 0, aflags = 0;
            int alevel = 0;
            if (sscanf(line + 1, "%u %u %u %u %u %d", &aid, &amap, &azone, &abit, &aflags, &alevel) == 6 && aid)
                areas[aid] = AreaInfo{(uint16_t)amap, azone, (uint16_t)abit, aflags, (int16_t)alevel};
        }
        if (line[0] == 'F') {   // batch E: F family petFoodMask [minScale minScaleLevel maxScale maxScaleLevel] (CreatureFamily.dbc;
            unsigned fam = 0, mask = 0;   // the scale columns are optional: an older safelocs.txt has only the diet)
            PetFamilyScale fs;
            int used = 0;
            const int got = sscanf(line + 1, "%u %u %f %u %f %u%n", &fam, &mask, &fs.minScale, &fs.minScaleLevel, &fs.maxScale, &fs.maxScaleLevel, &used);
            if (got >= 2 && fam) {
                petFoodMask[fam] = mask;
                if (got == 6 && fs.minScale > 0.0f) petFamilyScale[fam] = fs;
                if (got == 6 && used > 0) {   // pack8: the family name trails after a tab (may hold spaces)
                    std::string famName = line + 1 + used;
                    const size_t b0 = famName.find_first_not_of(" \t\r\n");
                    const size_t e0 = famName.find_last_not_of(" \t\r\n");
                    if (b0 != std::string::npos) petFamilyName[fam] = famName.substr(b0, e0 - b0 + 1);
                }
            }
        }
        if ((line[0] == 'X' || line[0] == 'Y') && line[1] == '\t') {   // pack8: name-filter regex, rest of line verbatim
            std::string pat = line + 2;
            while (!pat.empty() && (pat.back() == '\n' || pat.back() == '\r')) pat.pop_back();
            if (!pat.empty()) (line[0] == 'X' ? profaneNamePatterns : reservedNamePatterns).push_back(pat);
        }
        if (line[0] == 'K') {   // bank bags: K slot cost (BankBagSlotPrices.dbc)
            unsigned slot = 0, cost = 0;
            if (sscanf(line + 1, "%u %u", &slot, &cost) == 2 && slot) bankPrices[slot] = cost;
        }
        if (line[0] == 'T') {   // batch E: T slot cost (StableSlotPrices.dbc)
            unsigned slot = 0, cost = 0;
            if (sscanf(line + 1, "%u %u", &slot, &cost) == 2 && slot) stablePrices[slot] = cost;
        }
        if (line[0] == 'E') {   // batch C: E id type1..3 amount1..3 spell1..3 (SpellItemEnchantment.dbc)
            unsigned eid = 0, t[3] = {}, sp[3] = {};
            int am[3] = {};
            if (sscanf(line + 1, "%u %u %u %u %d %d %d %u %u %u", &eid, &t[0], &t[1], &t[2], &am[0], &am[1], &am[2], &sp[0], &sp[1], &sp[2]) == 10 && eid) {
                EnchantDef d;
                for (int k = 0; k < 3; ++k) { d.type[k] = (uint8_t)t[k]; d.amount[k] = am[k]; d.spell[k] = sp[k]; }
                enchants[eid] = d;
            }
        }
        if (line[0] == 'R') {   // item properties: R id enchant1..3 (ItemRandomProperties.dbc)
            unsigned id = 0, e[3] = {};
            if (sscanf(line + 1, "%u %u %u %u", &id, &e[0], &e[1], &e[2]) == 4 && id) randProps[id] = {e[0], e[1], e[2]};
        }
        if (line[0] == 'S') {   // parity pass: S id spell1..8 threshold1..8 skill rank (ItemSet.dbc)
            char* s = line + 1;
            char* end = nullptr;
            uint32_t v[19] = {};
            int n = 0;
            for (; n < 19; ++n) { const unsigned long x = strtoul(s, &end, 10); if (end == s) break; v[n] = (uint32_t)x; s = end; }
            if (n == 19 && v[0]) {
                ItemSetInfo is;
                for (int k = 0; k < 8; ++k) { is.spells[(size_t)k] = v[1 + k]; is.thresholds[(size_t)k] = (uint8_t)std::min<uint32_t>(v[9 + k], 255); }
                is.skill = (uint16_t)v[17]; is.skillRank = (uint16_t)v[18];
                itemSets[v[0]] = is;
            }
        }
    }
    fclose(f);
    return !safeLocs.empty();
}

}  // namespace offline
}  // namespace w3n

namespace w3n::offline {
// vMaNGOS GetItemEnchantMod: the chances of an entry added up, one roll over their sum picks the first row that reaches it
uint32_t WorldData::rollRandomProperty(uint32_t item, Rng& rng) const {
    const auto ip = itemRandomProp.find(item);
    if (ip == itemRandomProp.end()) return 0;
    const auto t = randTemplate.find(ip->second);
    if (t == randTemplate.end() || t->second.empty()) return 0;
    float sum = 0;
    for (const RandEntry& r : t->second) if (r.chance > 0.000001f && r.chance <= 100.0f) sum += r.chance;
    if (sum <= 0) return 0;   // I4: an all-invalid template gives no property, not its first row
    const float roll = (float)(rng.next() >> 8) / 16777216.0f * sum;
    float acc = 0;
    for (const RandEntry& r : t->second) {
        if (!(r.chance > 0.000001f && r.chance <= 100.0f)) continue;
        acc += r.chance;
        if (acc >= roll) return randProps.count(r.prop) ? r.prop : 0;   // (an id the DBC does not have: no property, as vMaNGOS logs and gives 0)
    }
    return 0;
}

}  // namespace w3n::offline
