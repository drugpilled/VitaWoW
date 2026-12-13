// offline_data.cpp — .w3do pack loader, referential-integrity validation and the built-in sample world.
#include "offline_data.hpp"
#include "offline_quest_chains.hpp"

#include <algorithm>
#include <cmath>
#include <cctype>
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
    const uint8_t* take(size_t k) {
        if (!need(k)) return nullptr;
        const uint8_t* q = p + pos;
        pos += k;
        return q;
    }
};

struct Section { uint32_t tag = 0, offset = 0, size = 0, codec = 0; };

constexpr uint32_t fourcc(const char* s) { return (uint32_t)(uint8_t)s[0] | ((uint32_t)(uint8_t)s[1] << 8) | ((uint32_t)(uint8_t)s[2] << 16) | ((uint32_t)(uint8_t)s[3] << 24); }

bool sectionBytes(const uint8_t* file, size_t size, const Section& s, Bytes& out) {
    if (s.offset > size || s.size > size - s.offset) return false;
    if (s.codec == 0) {
        out.assign(file + s.offset, file + s.offset + s.size);
        return true;
    }
    if (s.codec == 1) return zlibInflate(file + s.offset, s.size, out, 0, kWorldDataMaxBytes);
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
    if (b.bad || n > kMaxCreatures) return false;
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
    if (b.bad || n > kMaxSpawns) return false;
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
        if (m > 64) return false;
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
    if (b.bad || n > kMaxItems) return false;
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
    if (b.bad || n > kMaxSpells) return false;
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
    if (b.bad || n > kMaxQuests) return false;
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
    if (b.bad || n > 65536) return false;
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
    if (b.bad || n > 262144) return false;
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
        if (m > 64) return false;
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
    if (b.bad || n > 65536 || nu != 49 || ne != 14 || nf != 6) return false;   // the layout of export_world_sql.py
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

// vMaNGOS area ownership: 2 Alliance, 4 Horde, 0 contested or neutral.
bool readAreaTeams(Bin& b, WorldData& w) {
    const uint32_t n = b.u32();
    if (b.bad || n > 10000) return false;
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t area = b.u32();
        const uint8_t team = b.u8();
        if (area && !b.bad) w.areaTeams[area] = team;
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
    for (uint32_t i = 0; i < n && !b.bad; ++i) {
        const uint32_t e = b.u32();
        const uint8_t l = b.u8();
        PetLevelStats s;
        s.hp = b.u32(); s.mana = b.u32(); s.armor = b.u32(); s.str = b.u32(); s.agi = b.u32(); s.sta = b.u32(); s.inte = b.u32(); s.spi = b.u32();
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
    if (b.bad || n > 2000000) return false;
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
    if (b.bad || n > 1000000) return false;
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
        if (!b.bad) w.texts[id] = std::move(t);
    }
    return !b.bad;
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
        if (!b.bad) w.groups[member] = m;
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
                q.killEntry[(size_t)k] != kPvpBountyCredit && !creature(q.killEntry[(size_t)k]))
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
bool loadWorldDataBuffer(const uint8_t* data, size_t size, WorldData& out, std::string& err) {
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
    for (uint32_t i = 0; i < count; ++i) {
        sections[i].tag = h.u32();
        sections[i].offset = h.u32();
        sections[i].size = h.u32();
        sections[i].codec = h.u32();
        if (h.bad) { err = "truncated section table"; return false; }
        if (sections[i].offset < h.pos || sections[i].offset > size || sections[i].size > size) {
            err = "section points outside the file";
            return false;
        }
    }
    bool haveInfo = false, haveCreatures = false, haveSpawns = false, haveBots = false, haveQuests2 = false;
    Bytes mapsBody, groupsBody, spwhBody;
    bool mapsWide = false;
    bool haveSkl2 = false;
    for (uint32_t i = 0; i < count; ++i) {
        Bytes body;
        if (!sectionBytes(data, size, sections[i], body)) { err = "cannot unpack a section (corrupt or unsupported codec)"; return false; }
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
            case fourcc("WAYP"): ok = readWaypoints(b, out); break;
            case fourcc("CGRP"): ok = readGroups(b, out); break;
            case fourcc("CLNK"): ok = readLinks(b, out); break;
            case fourcc("CADD"): ok = readAddons(b, out); break;
            case fourcc("FTPL"): ok = readFactionTemplates(b, out); break;
            case fourcc("FACT"): ok = readFactionEntries(b, out); break;
            case fourcc("OKRP"): ok = readOnKillRep(b, out); break;
            case fourcc("RSPL"): ok = readRepSpillover(b, out); break;
            case fourcc("QREP"): ok = readQuestRep(b, out); break;
            case fourcc("QSKL"): {   // Kalimdor audit: a quest's required skill
                const uint32_t n = b.u32();
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t q = b.u32(); const uint16_t sk = b.u16(), sv = b.u16(); out.questSkill[q] = {sk, sv}; }
                ok = !b.bad;
                break;
            }
            case fourcc("IREP"): ok = readItemRep(b, out); break;
            case fourcc("ATTP"): ok = readAreaTeleports(b, out); break;
            case fourcc("MAPT"): ok = readMapInfo(b, out); break;
            case fourcc("AREA"): ok = readAreaTeams(b, out); break;
            case fourcc("GYZN"): ok = readGraveyards(b, out); break;
            case fourcc("WTHR"): ok = readWeather(b, out); break;
            case fourcc("ATQR"): ok = readExploreQuests(b, out); break;
            case fourcc("SCR2"): ok = readScripts2(b, out); break;
            case fourcc("COND"): ok = readConditions(b, out); break;
            case fourcc("WPS2"): ok = readWaypoints2(b, out); break;
            case fourcc("GOSP"): ok = readGossip(b, out); break;
            case fourcc("BTX2"): ok = readTexts(b, out); break;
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
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    const uint32_t entry = b.u32(), spellId = b.u32();
                    if (!b.bad) out.creatureSpawnSpells[entry] = spellId;
                }
                ok = !b.bad;
                break;
            }
            case fourcc("MAPS"): if (!mapsWide) mapsBody = body; break;
            case fourcc("MAP2"): mapsBody = body; mapsWide = true; break;
            case fourcc("SPWH"): spwhBody = body; break;   // batch I: hidden trigger spawns (read after SPWN)
            case fourcc("FGEN"): {   // batch M: female creatures (their lines' female text)
                Bin b(body.data(), body.size());
                const uint32_t n = b.u32();
                for (uint32_t i = 0; i < n && !b.bad; ++i) out.femaleCreatures.insert(b.u32());
                break;
            }
            case fourcc("CSTF"): {   // creature static flags
                Bin b(body.data(), body.size());
                const uint32_t n = b.u32();
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t e = b.u32(), f1 = b.u32(), f2 = b.u32(); out.staticFlags[e] = {f1, f2}; }
                break;
            }
            case fourcc("SSTG"): {   // spell_script_target
                Bin b(body.data(), body.size());
                const uint32_t n = b.u32();
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    const uint32_t sp = b.u32();
                    WorldData::ScriptTarget t;
                    t.type = b.u8(); t.entry = b.u32(); t.condition = b.u32();
                    out.scriptTargets[sp].push_back(t);
                }
                break;
            }
            case fourcc("CHSP"): {   // batch I: creatures' own spells (a held creature's bar)
                Bin b(body.data(), body.size());
                const uint32_t n = b.u32();
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    const uint32_t e = b.u32();
                    const uint8_t k = b.u8();
                    std::array<uint32_t, 4> sp{};
                    for (uint8_t j = 0; j < k; ++j) { const uint32_t v = b.u32(); if (j < 4) sp[j] = v; }
                    out.charmSpells[e] = sp;
                }
                break;
            }
            case fourcc("PTRN"): {   // batch H: Beast Training - pet spells' training points, teaching spells
                Bin b(body.data(), body.size());
                uint32_t n = b.u32();
                for (uint32_t i = 0; i < n && i < 100000 && !b.bad; ++i) {
                    const uint32_t sp = b.u32();
                    WorldData::PetTp e;
                    e.tp = b.u16();
                    const uint8_t k = b.u8();
                    for (uint8_t j = 0; j < k && !b.bad; ++j) e.skills.push_back(b.u16());
                    if (!b.bad) out.petTp[sp] = std::move(e);
                }
                n = b.u32();
                for (uint32_t i = 0; i < n && i < 100000 && !b.bad; ++i) {
                    const uint32_t t = b.u32(), l = b.u32();
                    if (!b.bad) { out.petTeach[t] = l; out.petTeachOf[l] = t; }
                }
                break;
            }
            case fourcc("DOOR"): {   // batch H: the doors a boss's death opens (ScriptDev's instance scripts)
                Bin b(body.data(), body.size());
                const uint32_t n = b.u32();
                for (uint32_t i = 0; i < n && i < 10000 && !b.bad; ++i) {
                    const uint32_t e = b.u32();
                    const uint8_t k = b.u8();
                    std::vector<uint32_t> v;
                    for (uint8_t j = 0; j < k && !b.bad; ++j) v.push_back(b.u32());
                    if (!b.bad) out.bossDoors[e] = std::move(v);
                }
                break;
            }
            case fourcc("LGRP"): groupsBody = body; break;
            case fourcc("QRSP"): {   // parity sweep 4: the spells quests teach / cast
                const uint32_t n = b.u32();
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t q = b.u32(); const uint32_t rs = b.u32(), rc = b.u32(); out.questSpells[q] = {rs, rc}; }
                break;
            }
            case fourcc("EXBX"): {   // exploration_basexp
                const uint32_t n = b.u32();
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint8_t l = b.u8(); const uint32_t x = b.u32(); if (l < out.exploreBaseXp.size()) out.exploreBaseXp[l] = x; }
                break;
            }
            case fourcc("TAVN"): {   // the inns (areatrigger_tavern + areatrigger_template)
                const uint32_t n = b.u32();
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    WorldData::Tavern t;
                    t.id = b.u32(); t.map = b.u16(); t.x = b.f32(); t.y = b.f32(); t.z = b.f32(); t.radius = b.f32();
                    t.bx = b.f32(); t.by = b.f32(); t.bz = b.f32(); t.bo = b.f32();
                    out.taverns[t.id] = t;
                }
                break;
            }
            case fourcc("RPRP"): {   // item properties: (item, entry) pairs, then (entry, ItemRandomProperties id, chance) rows
                const uint32_t n = b.u32();
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t e = b.u32(); out.itemRandomProp[e] = b.u32(); }
                const uint32_t m = b.u32();
                for (uint32_t i = 0; i < m && !b.bad; ++i) { const uint32_t en = b.u32(); const uint32_t pid = b.u32(); out.randTemplate[en].push_back({pid, b.f32()}); }
                break;
            }
            case fourcc("PAUR"): {   // spell_pet_auras: (talent spell, pet entry (0: any), the aura the pet gets)
                const uint32_t n = b.u32();
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t sp = b.u32(), pe = b.u32(), au = b.u32(); out.petAuras.push_back({sp, pe, au}); }
                break;
            }
            case fourcc("CLST"): {   // creature_classlevelstats
                const uint32_t n = b.u32();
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
                break;
            }
            case fourcc("CMUL"): {   // creature_template: unit_class and the multipliers
                const uint32_t n = b.u32();
                for (uint32_t i = 0; i < n && !b.bad; ++i) {
                    const uint32_t en = b.u32();
                    WorldData::CreatureStatMods m;
                    m.unitClass = b.u8(); m.health = b.f32(); m.mana = b.f32(); m.armor = b.f32(); m.damage = b.f32(); m.variance = b.f32();
                    if (!b.bad) out.creatureStatMods[en] = m;
                }
                break;
            }
            case fourcc("THRT"): {   // spell_threat: (spell, flat threat, multiplier)
                const uint32_t n = b.u32();
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t sp = b.u32(), th = b.u32(); const float mu = b.f32(); out.spellThreat[sp] = {(float)th, mu}; }
                break;
            }
            case fourcc("ISET"): {   // parity pass: item_template set_id
                const uint32_t n = b.u32();
                for (uint32_t i = 0; i < n && !b.bad; ++i) { const uint32_t e = b.u32(); out.itemSetOf[e] = b.u16(); }
                break;
            }   // (parity pass: loot groups, after LOOT / GOBJ / SKIN)   // read after SPWN / GOBJ, whatever their order
            case fourcc("ITM2"): ok = readItemStats(b, out); break;
            case fourcc("QLOT"): ok = readQuestLoot(b, out); break;
            case fourcc("BOTS"): ok = readBots(b, out); haveBots = true; break;
            case fourcc("HOST"): ok = readHostility(b, out); break;
            case fourcc("VEND"): ok = readVendors(b, out); break;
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
    if (!groupsBody.empty()) {   // u32 n; per table u8 kind (0 creature, 1 object, 2 skinning), u32 id, u16 count, count x u8 group
        Bin gb(groupsBody.data(), groupsBody.size());
        const uint32_t n = gb.u32();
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
    }
    if (!mapsBody.empty()) {
        Bin mb(mapsBody.data(), mapsBody.size());
        if (!readSpawnMaps(mb, out, mapsWide)) { err = "malformed section"; return false; }
    }
    if (!spwhBody.empty()) {
        Bin hb(spwhBody.data(), spwhBody.size());
        const uint32_t n = hb.u32();
        for (uint32_t i = 0; i < n && i < 2000000 && !hb.bad; ++i) {
            const uint32_t k = hb.u32();
            if (!hb.bad && k < out.spawns.size()) out.spawns[k].hidden = 1;
        }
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

bool loadWorldData(const char* path, WorldData& out, std::string& err) {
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
    return loadWorldDataBuffer(buf.data(), buf.size(), out, err);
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
    addQuestCompanions(w);
    w.indexQuests();
    return w.validate().empty();
}

// ---------------------------------------------------------------- WoWVita: approved permanent quest companions
void addQuestCompanions(WorldData& w) {
    struct Seed {
        const char* name; uint8_t race, cls, gender; Role role; bool horde; uint16_t level; uint32_t regionId;
        const char* region; const char* model;
        const char* titles[3]; const char* details[3]; const char* targets[3];
    };
    static const char* kBuildSpecs[36] = {
        "", "", "", "", "", "", "", "", "", "", "", "", "", "", "", "",
        "protection", "holy", "feral", "frost", "holy", "marksmanship", "combat", "affliction",
        "protection", "shadow", "elemental", "beastmastery", "assassination", "demonology", "restoration", "fire",
        "protection", "frost", "protection", "marksmanship"
    };
    static const Seed roster[] = {
        {"Aldren Harrow",1,1,0,Role::Tank,false,9,12,"Elwynn Forest","",{"The Ambush","A Dangerous Trail","Defend the Harrow Family"},
         {"A convoy ambush reveals a planned attack on the family that sheltered Aldren. Clear the raiders from the road.",
          "Follow the attackers' trail and uncover who organized the ambush.",
          "The conspirators return for the family. Help Aldren defend them and end the threat."},{"Defias","Kobold","Defias"}},
        {"Brynja Coppervein",3,2,1,Role::Healer,false,9,1,"Dun Morogh","",{"The Collapse","Sabotage Below","The Evacuation"},
         {"A mine collapse has trapped workers. Help Brynja clear the immediate danger and reach the miners.",
          "Evidence points to deliberate sabotage. Find the saboteurs and protect the remaining workers.",
          "The evacuation is underway, but the saboteurs strike again. Help Brynja get the miners out safely."},{"Trogg","Trogg","Trogg"}},
        {"Haldric Stonepath",3,3,0,Role::Dps,false,18,38,"Loch Modan","",{"The Predator's Trail","Poachers at Work","The Wider Network"},
         {"Predators and poachers are endangering travellers. Help Haldric identify the threat along the trail.",
          "The poachers are organized. Disrupt their operation and recover evidence of their buyers.",
          "Haldric has found a wider network behind the local poaching. Help him break its foothold."},{"Wolf","Tunnel Rat","Trogg"}},
        {"Vessa Coilwhisper",7,9,1,Role::Caster,false,18,11,"Wetlands","",{"A Dangerous Curiosity","The Breach","Contain the Presence"},
         {"An occult artefact has drawn a demonic presence. Help Vessa secure the site and learn what was disturbed.",
          "The expedition leader's recklessness opened a path for the presence. Stop the forces gathering there.",
          "The breach threatens the coast. Help Vessa contain it and secure the artefact."},{"Murloc","Dark Iron","Dark Iron"}},
        {"Elarion Mossvale",4,11,0,Role::Dps,false,25,331,"Ashenvale","",{"A Sickened Grove","The Pattern","Roots of Corruption"},
         {"A grove is sickened by more than ordinary blight. Help Elarion protect it and find the first signs of the source.",
          "The same corruption is appearing beyond the grove. Follow its trail through the wilds.",
          "Elarion has traced the pattern to a local foothold. Help him stop it and preserve the grove."},{"Satyr","Furbolg","Satyr"}},
        {"Sister Maelin",1,5,1,Role::Healer,false,25,10,"Duskwood","",{"The Missing","A Deliberate Hand","Bring Them Home"},
         {"A series of unexplained deaths leads Maelin to missing captives. Search the area and find where they are held.",
          "The deaths were deliberate, and someone is exploiting the captives. Break through the guards and uncover the operation.",
          "The captives can be rescued. Help Maelin reach them and bring the survivors out."},{"Skeleton","Nightbane","Nightbane"}},
        {"Lethira Duskwatch",4,4,1,Role::Dps,false,35,405,"Desolace","",{"Broken Signals","The Informant","Dismantle the Route"},
         {"A Sentinel reconnaissance effort has gone silent. Help Lethira recover its trail.",
          "The operation has an informant and a smuggling route. Find the people keeping it open.",
          "Lethira has identified the network's local base. Help her dismantle it before the evidence disappears."},{"Centaur","Kolkar","Kolkar"}},
        {"Orwin Tinkerspark",7,8,0,Role::Caster,false,39,3,"Badlands","",{"The Betrayal","Secure the Artefact","The Evacuation"},
         {"An expedition studying an artefact has been betrayed from within. Help Orwin find the survivors.",
          "The artefact is unstable. Secure the site while Orwin determines what the traitor changed.",
          "The danger is contained, but the survivors need a way out. Help Orwin evacuate them."},{"Trogg","Dark Iron","Dark Iron"}},
        {"Karg Bloodmark",2,1,0,Role::Tank,true,9,14,"Durotar","",{"The Abandoned Patrol","The Raiders' Trail","No One Left Behind"},
         {"A patrol and nearby civilians were ambushed while their superiors abandoned them. Help Karg reach the survivors.",
          "Pursue the raiders and learn why the patrol was left exposed.",
          "The raiders are preparing another attack. Help Karg stop them and protect the people they targeted."},{"Burning Blade","Kul Tiras","Burning Blade"}},
        {"Salia Gravesong",5,5,1,Role::Healer,true,9,85,"Tirisfal Glades","",{"Bad Stock","The Experiment","Save the Survivors"},
         {"A plague experiment has harmed Forsaken subjects. Help Salia secure the site and identify the dangerous stock.",
          "The experiment was mishandled. Stop those guarding it and find the surviving subjects.",
          "Destroy the dangerous stock and help Salia get the survivors clear of the operation."},{"Scarlet","Deathguard","Scarlet"}},
        {"Verek Blackvein",5,4,0,Role::Dps,true,18,130,"Silverpine Forest","",{"Missing Intelligence","The Framed Courier","The Traitor's Trail"},
         {"Intelligence has gone missing and a courier has been framed. Help Verek recover the first trail of evidence.",
          "The courier was set up. Find the local agents responsible and recover the stolen information.",
          "Verek has exposed the traitor's route. Help him cut off the remaining links."},{"Gnoll","Worgen","Moonrage"}},
        {"Nara Cloudcaller",6,7,1,Role::Healer,true,18,17,"The Barrens","",{"Poisoned Water","Find the Source","Restore the Spring"},
         {"A water source is poisoned or blocked. Help Nara protect those who depend on it.",
          "The contamination leads to a group exploiting the spring. Find those responsible.",
          "The source can be restored. Help Nara clear the threat and reopen access to the water."},{"Quillboar","Razormane","Quillboar"}},
        {"Hamuul Earthstride",6,11,0,Role::Tank,true,25,406,"Stonetalon Mountains","",{"Broken Migration","The Backers","Stop the Damage"},
         {"Extraction work has damaged a wildlife migration route. Help Hamuul protect the animals moving through it.",
          "The damage is backed by a wider operation. Follow the supply trail to its organizers.",
          "The operation is causing lasting harm. Help Hamuul stop it and reopen the route."},{"Venture Co.","Grimtotem","Venture Co."}},
        {"Zekani Embereye",8,8,1,Role::Caster,true,25,400,"Thousand Needles","",{"Stolen Focus","Dangerous Use","Contain the Effect"},
         {"An ancient magical focus has been stolen. Help Zekani trace where it was taken.",
          "The focus is being misused. Stop the group handling it and learn what they activated.",
          "The focus's effects are spreading. Help Zekani contain them and secure the artefact."},{"Centaur","Harpy","Centaur"}},
        {"Rukha Dreadweaver",2,9,1,Role::Caster,true,35,405,"Desolace","",{"A Risky Summoning","The Victims","Scapegoats"},
         {"A demonic presence is tied to a dangerous summoning. Help Rukha find the people caught in it.",
          "The summoners are protecting their work and its victims. Stop them and get the victims clear.",
          "Rukha's superiors are trying to scapegoat her. Help her expose the operation and end the summoning."},{"Burning Blade","Kolkar","Burning Blade"}},
        {"Jekko Wildshot",8,3,0,Role::Dps,true,39,33,"Stranglethorn Vale","",{"Taken Alive","The Buyers","Break the Operation"},
         {"Poachers have captured hunters and beasts for a larger operation. Help Jekko find their holding site.",
          "The captured beasts are being sold. Track down the buyers and their local agents.",
          "Help Jekko break the operation and expose the people who would rebuild it."},{"Bloodsail","Kurzen","Bloodsail"}},
        {"Garrick Vale",1,1,0,Role::Tank,false,9,40,"Westfall","",{"The Mill Under Attack","A Broken Militia","Hold the Mill"},
         {"Organized raiders are targeting a mill. Help Garrick hold the ground the local militia abandoned.",
          "The raiders are exploiting the militia's collapse. Find their staging point and disrupt it.",
          "The next attack is imminent. Help Garrick defend the mill and secure a future for its workers."},{"Defias","Defias","Defias"}},
        {"Elsi Bronzebell",3,5,1,Role::Healer,false,9,1,"Dun Morogh","",{"Empty Shelves","The Missing Supplies","Save the Miners"},
         {"An infirmary is short of essential supplies. Help Elsi secure what the injured miners need.",
          "The supply loss was not an accident. Track down the people diverting the medical stock.",
          "The injured miners need care now. Help Elsi deliver the supplies and protect the infirmary."},{"Trogg","Trogg","Trogg"}},
        {"Talanor Starbough",4,11,0,Role::Tank,false,18,148,"Darkshore","",{"A Refuge in Danger","The Poachers' Trail","A Safer Place"},
         {"Poachers threaten a refuge and the wildlife around it. Help Talanor protect those in immediate danger.",
          "Follow the poachers and find the camp supporting their work.",
          "Talanor needs to move those under his protection. Help secure a safer route and stop the pursuit."},{"Furbolg","Blackwood","Furbolg"}},
        {"Nibbin Gearwhistle",7,8,0,Role::Caster,false,18,38,"Loch Modan","",{"Frozen Camp","Find the Regulator","Shut It Down"},
         {"An experimental device has frozen a camp. Help Nibbin reach the regulator through the danger.",
          "Recover the missing regulator and find out what caused the apparatus to fail.",
          "The device is still dangerous. Help Nibbin dismantle it and make the camp safe."},{"Tunnel Rat","Trogg","Tunnel Rat"}},
        {"Marwen Lightshield",1,2,1,Role::Healer,false,25,44,"Redridge Mountains","",{"A Broken Oath","Expose the Bribe","The Settlement's Defence"},
         {"A settlement's protector has abandoned their oath. Help Marwen discover why its defence failed.",
          "The protector was bribed. Find the people behind the corruption and expose their plan.",
          "The settlement needs defenders. Help Marwen organize the people and hold the line."},{"Blackrock","Blackrock","Blackrock"}},
        {"Dagna Flintlock",3,3,1,Role::Dps,false,25,11,"Wetlands","",{"Stolen Gear","The Ambush Gang","Pay the Debt"},
         {"Dagna was robbed of equipment she needs. Help her recover it from the ambushers.",
          "The theft was part of a gang's work. Find its camp and break its hold on the road.",
          "The gang has left Dagna with a debt and unfinished business. Help her end the threat at its source."},{"Murloc","Mosshide","Mosshide"}},
        {"Corvin Ashdown",1,4,0,Role::Dps,false,35,33,"Stranglethorn Vale","",{"The Betrayed Employer","The Ledger","A Clean Break"},
         {"Corvin's employer betrayed him. Help recover the ledger that proves what the employer is doing.",
          "The ledger names people still involved in the operation. Find them before they destroy the evidence.",
          "Help Corvin expose the remaining operation and leave the employer with no way to pursue him."},{"Bloodsail","Kurzen","Bloodsail"}},
        {"Pellix Sootspark",7,9,0,Role::Caster,false,39,51,"Searing Gorge","",{"Contracts in the Dark","Free the Workers","Contain the Demon"},
         {"A demonic mining operation is hidden behind its contracts. Help Pellix reach the workers being exploited.",
          "Break the contracts and free the workers before the operation can move them.",
          "The demon is loose. Help Pellix contain it and expose the network behind the mine."},{"Dark Iron","Dark Iron","Dark Iron"}},
        {"Mogran Skullcleaver",2,1,0,Role::Tank,true,9,14,"Durotar","",{"Scattered Patrol","The Leaked Routes","Defend the Survivors"},
         {"An insider leaked a patrol's route and left its survivors exposed. Help Mogran defend them.",
          "Find the source of the leak and stop the attackers using the route.",
          "The surviving patrol is under renewed threat. Help Mogran hold the ground and expose the insider."},{"Burning Blade","Kul Tiras","Burning Blade"}},
        {"Thessa Duskveil",5,5,1,Role::Caster,true,9,85,"Tirisfal Glades","",{"The Preacher's Subjects","Evidence of Abuse","Expose the Operation"},
         {"A preacher is exploiting Forsaken as test subjects. Help Thessa find the people being held.",
          "The evidence points to a larger experiment. Stop its guards and recover proof.",
          "Help Thessa expose the operation so its organizers cannot continue elsewhere."},{"Scarlet","Scarlet","Scarlet"}},
        {"Rukhan Windscar",8,7,0,Role::Caster,true,18,17,"The Barrens","",{"Bound Elementals","The Extraction Site","Free the Spirits"},
         {"Elementals have been bound to an extraction operation. Help Rukhan reach the site.",
          "The bindings are maintained by workers and guards. Break through and learn who ordered the work.",
          "Help Rukhan free the elementals and shut down the operation."},{"Quillboar","Razormane","Quillboar"}},
        {"Vorga Grimtotem",6,3,1,Role::Dps,true,18,17,"The Barrens","",{"Beasts for Sale","The Buyers' Trail","Protect the Herds"},
         {"Beasts are being captured for sale. Help Vorga free the animals still held nearby.",
          "Follow the supply trail and identify the buyers arranging the captures.",
          "Help Vorga break the trade and protect other herds from the same operation."},{"Centaur","Razormane","Centaur"}},
        {"Drezza Bonepicker",5,4,1,Role::Dps,true,25,267,"Hillsbrad Foothills","",{"The First Poisoning","A Wider Conspiracy","Name the Guilty"},
         {"A series of poisonings points to a conspiracy. Help Drezza investigate the first local suspects.",
          "The poisoners are protected by a wider group. Find their agents and recover the evidence.",
          "Help Drezza expose the people responsible and cut off the remaining conspirators."},{"Syndicate","Syndicate","Syndicate"}},
        {"Mok'ru Fireeye",2,9,0,Role::Caster,true,25,406,"Stonetalon Mountains","",{"A Fraying Binding","Recover the Components","The Rival"},
         {"A rival has damaged Mok'ru's demon binding. Help him secure the area before it fails.",
          "The binding needs its stolen components. Recover them from the rival's operation.",
          "Mok'ru's former teacher has disowned him. Help him defeat the rival and pursue his own path."},{"Venture Co.","Venture Co.","Venture Co."}},
        {"Keshra Stormhide",6,11,1,Role::Healer,true,35,357,"Feralas","",{"Injured Travellers","Contaminated Water","Move the Survivors"},
         {"Keshra is helping injured travellers and has found a contaminated water source. Help protect them.",
          "Trace the contamination to its source and find those responsible.",
          "Help Keshra relocate the survivors and stop the group that endangered them."},{"Gordunni","Woodpaw","Woodpaw"}},
        {"Zolani Hexsight",8,8,1,Role::Caster,true,39,440,"Tanaris","",{"Unstable Energy","The Device","Shut It Down"},
         {"An arcane energy device is damaging the surrounding area. Help Zolani inspect the site.",
          "The device is being guarded while its energy grows unstable. Stop the guards and reach its controls.",
          "Help Zolani disable the device before it causes further damage."},{"Wastewander","Dunemaul","Wastewander"}},
        {"Grumthar Rootbound",4,1,0,Role::Tank,false,27,331,"Ashenvale","Furbolg",{"A Wounded Stranger","No Safe Ground","A Place of His Own"},
         {"Grumthar was injured after refusing to attack travellers. Help him recover supplies and secure his shelter.",
          "His first refuge is unsafe. Help him gather what he needs to relocate and make a new shelter viable.",
          "Local danger threatens Grumthar's new refuge. Help him resolve the threat and secure a place of his own."},{"Furbolg","Satyr","Furbolg"}},
        {"Glub",7,8,0,Role::Caster,false,21,11,"Wetlands","Murloc",{"Strange Company","Things Worth Keeping","An Unwelcome Discovery"},
         {"Glub's curiosity about a strange object has attracted danger. Help him recover it and escape.",
          "The object points to an abandoned site and an unusual magical phenomenon. Help Glub investigate.",
          "The investigation disturbed something dangerous. Help Glub contain it and secure the site."},{"Murloc","Dark Iron","Murloc"}},
        {"Mokthar",2,1,0,Role::Tank,true,38,15,"Dustwallow Marsh","Ogre",{"Uninvited Guests","Taking Stock","My Ground"},
         {"Intruders have disturbed Mokthar's territory. Help identify them and drive off the immediate threat.",
          "The intruders damaged or stole something Mokthar needs. Help recover it and learn the scope of their operation.",
          "Help Mokthar defeat the threat to his shelter and secure the independent life he has built."},{"Ogre","Dragon","Ogre"}},
        {"Rakka",6,3,1,Role::Dps,true,31,267,"Hillsbrad Foothills","Gnoll",{"Bad Company","Old Debts","No Master's Collar"},
         {"Rakka hires you to recover supplies. She is willing to leave her former pack behind to get what she wants.",
          "Someone Rakka cheated has tracked her down. Help her eliminate the immediate threat.",
          "Her pursuers found her hideout. Help Rakka execute an ambush and make sure they cannot follow."},{"Gnoll","Syndicate","Gnoll"}}
    };
    const auto lower = [](const std::string& in) {
        std::string out = in;
        std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return (char)std::tolower(c); });
        return out;
    };
    const auto displayFor = [](uint8_t race, uint8_t gender) -> uint32_t {
        static const uint32_t male[9] = {0,49,51,53,55,57,59,1563,1478};
        static const uint32_t female[9] = {0,50,52,54,56,58,60,1564,1479};
        return race >= 1 && race <= 8 ? (gender ? female[race] : male[race]) : 49;
    };
    for (size_t n = 0; n < sizeof(roster) / sizeof(roster[0]); ++n) {
        const Seed& seed = roster[n];
        const uint8_t id = (uint8_t)(n + 1);
        bool exists = false;
        for (const QuestCompanionDef& q : w.questCompanions) exists = exists || q.id == id;
        if (exists) continue;
        SafeLoc grave;
        bool haveGrave = false;
        const uint32_t faction = seed.horde ? 67u : 469u;
        for (const GraveyardLink& link : w.graveyards) {
            const WorldData::AreaInfo* a = w.areaInfo(link.zone);
            const bool inRegion = link.zone == seed.regionId || (a && a->zone == seed.regionId);
            if (!inRegion || (link.faction && link.faction != faction)) continue;
            auto sl = w.safeLocs.find(link.safeLoc);
            if (sl != w.safeLocs.end()) { grave = sl->second; haveGrave = true; break; }
        }
        if (!haveGrave) continue;
        QuestCompanionDef d;
        d.id = id; d.name = seed.name; d.region = seed.region; d.regionId = seed.regionId;
        d.race = seed.race; d.cls = seed.cls; d.gender = seed.gender; d.role = (uint8_t)seed.role;
        const QuestChainStage& finalStage = kQuestChainStages[n * 3 + 2];
        d.horde = seed.horde; d.level = finalStage.companionLevel; d.mapId = grave.map;
        d.entry = 900000u + id; d.firstQuest = 82000u + 3u * id;
        // Start the search from the region reference, then move the giver to the first story beat's
        // hostile encampment. This keeps recruits out in the world instead of clustering at inns.
        d.x = grave.x; d.y = grave.y; d.z = grave.z; d.o = 0.0f;
        d.displayId = displayFor(d.race, d.gender);
        if (kBuildSpecs[n][0]) d.spec = (int8_t)companionSpecByName(d.cls, kBuildSpecs[n]);
        if (seed.model[0]) {
            const std::string model = lower(seed.model);
            for (const CreatureTemplate& c : w.creatures)
                if (c.displayId && lower(c.name).find(model) != std::string::npos) { d.displayId = c.displayId; break; }
        }
        for (int k = 0; k < 3; ++k) {
            const QuestChainStage& stage = kQuestChainStages[n * 3 + (size_t)k];
            d.questTitle[(size_t)k] = stage.title;
            d.questDetails[(size_t)k] = stage.description;
            d.targetName[(size_t)k] = seed.targets[k];
        }
        // Pick a real local hostile creature entry for each story beat. This keeps the authored chain
        // playable with the pack's own spawn set instead of adding invented kill targets.
        auto targetFor = [&](const std::string& hint) -> const CreatureTemplate* {
            const std::string needle = lower(hint);
            const CreatureTemplate* best = nullptr;
            float bestDist = 1e30f;
            for (const Spawn& sp : w.spawns) {
                const uint16_t spawnMap = sp.map == 0xFFFF ? (uint16_t)w.mapId : sp.map;
                if (spawnMap != d.mapId) continue;
                const float dist = std::hypot(sp.x - d.x, sp.y - d.y);
                if (dist > 15000.0f || dist >= bestDist) continue;
                const CreatureTemplate* c = w.creature(sp.entry);
                if (!c || c->entry >= 900000u || c->npcFlags || c->creatureType == 8 || c->creatureType == 11) continue;
                if (!w.hostile(c->faction, faction == 67u ? 29u : 12u)) continue;
                if (!needle.empty() && lower(c->name).find(needle) == std::string::npos) continue;
                bestDist = dist; best = c;
            }
            if (best || needle.empty()) return best;
            bestDist = 1e30f;
            for (const Spawn& sp : w.spawns) {
                const uint16_t spawnMap = sp.map == 0xFFFF ? (uint16_t)w.mapId : sp.map;
                if (spawnMap != d.mapId) continue;
                const float dist = std::hypot(sp.x - d.x, sp.y - d.y);
                if (dist > 15000.0f || dist >= bestDist) continue;
                const CreatureTemplate* c = w.creature(sp.entry);
                if (!c || c->entry >= 900000u || c->npcFlags || c->creatureType == 8 || c->creatureType == 11) continue;
                if (!w.hostile(c->faction, faction == 67u ? 29u : 12u)) continue;
                bestDist = dist; best = c;
            }
            return best;
        };
        // Put the recruit near the camp that opens their story. Keep a 55-yard offset from
        // the nearest matching hostile spawn, facing the encampment so the NPC is discoverable
        // without being placed directly in combat.
        const CreatureTemplate* firstTarget = targetFor(d.targetName[0]);
        if (!firstTarget) firstTarget = targetFor(std::string());
        if (firstTarget) {
            const Spawn* camp = nullptr;
            float campDist = 1e30f;
            for (const Spawn& sp : w.spawns) {
                const uint16_t spawnMap = sp.map == 0xFFFF ? (uint16_t)w.mapId : sp.map;
                if (spawnMap != d.mapId || sp.entry != firstTarget->entry) continue;
                const float dist = std::hypot(sp.x - grave.x, sp.y - grave.y);
                if (dist < campDist) { campDist = dist; camp = &sp; }
            }
            if (camp) {
                float dx = grave.x - camp->x, dy = grave.y - camp->y;
                float length = std::hypot(dx, dy);
                if (length < 0.01f) {
                    dx = std::cos(camp->o); dy = std::sin(camp->o); length = 1.0f;
                }
                d.x = camp->x + dx * (55.0f / length);
                d.y = camp->y + dy * (55.0f / length);
                d.z = camp->z;
                d.o = std::atan2(camp->y - d.y, camp->x - d.x);
            }
        }
        // Appending the giver can reallocate creatures. Own the target values before
        // doing so; pointers into that vector would otherwise dangle.
        std::array<CreatureTemplate, 3> localTargets;
        bool completeChain = true;
        for (int k = 0; k < 3; ++k) {
            const CreatureTemplate* target = targetFor(d.targetName[(size_t)k]);
            if (target) localTargets[(size_t)k] = *target;
            else completeChain = false;
        }
        // Never offer a chain whose missing middle quest prevents recruitment.
        if (!completeChain) continue;
        CreatureTemplate giver;
        giver.entry = d.entry; giver.name = d.name; giver.subname = "Quest Companion";
        giver.displayId = d.displayId; giver.minLevel = giver.maxLevel = d.level;
        giver.faction = seed.horde ? 29u : 12u; giver.hp = 1000; giver.xp = 0;
        giver.npcFlags = 2u; giver.creatureType = 7; giver.speed = 0.0f; giver.aggroRange = 0.0f;
        w.creatures.push_back(giver);
        Spawn giverSpawn;
        giverSpawn.entry = d.entry; giverSpawn.map = d.mapId; giverSpawn.x = d.x; giverSpawn.y = d.y;
        giverSpawn.z = d.z; giverSpawn.o = d.o; giverSpawn.respawnMs = 10000;
        w.spawns.push_back(giverSpawn);
        w.spawnExtra.push_back(SpawnExtra());
        uint32_t propDisplay = 1;
        for (const GoTemplate& go : w.goTemplates)
            if (go.type == 10 && go.displayId) { propDisplay = go.displayId; break; }
        uint32_t questItemDisplay = 1;
        for (const ItemTemplate& item : w.items)
            if (item.cls == 12 && item.displayId) { questItemDisplay = item.displayId; break; }
        for (int k = 0; k < 3; ++k) {
            const QuestChainStage& stage = kQuestChainStages[n * 3 + (size_t)k];
            QuestDef q;
            q.id = d.firstQuest + (uint32_t)k; q.level = stage.questLevel;
            // Later stages unlock on the preceding turn-in, without an added level wait.
            q.minLevel = k == 0 ? stage.questLevel : 1;
            q.title = stage.title; q.details = stage.description;
            q.requestText = stage.progress; q.rewardText = stage.completion;
            q.completion = stage.progress; q.givers.push_back(d.entry); q.enders.push_back(d.entry);
            float siteX = d.x + 15.0f * (float)k, siteY = d.y + 12.0f * (float)k, siteZ = d.z;
            float nearestSite = 1e30f;
            for (const Spawn& sp : w.spawns) {
                const uint16_t map = sp.map == 0xFFFF ? (uint16_t)w.mapId : sp.map;
                if (map != d.mapId || sp.entry != localTargets[(size_t)k].entry) continue;
                const float dist = std::hypot(sp.x - d.x, sp.y - d.y);
                if (dist < nearestSite) { nearestSite = dist; siteX = sp.x; siteY = sp.y; siteZ = sp.z; }
            }
            uint32_t lastEvidenceItem = 0;
            for (uint8_t j = 0; j < stage.objectiveCount; ++j) {
                const QuestChainObjective& objective = stage.objectives[j];
                if (j) q.objectivesText += "\n";
                q.objectivesText += "- "; q.objectivesText += objective.text;
                const bool combined = stage.objectiveCount == 5 && j == 1;
                const int slot = stage.objectiveCount == 5 && j > 0 ? (int)j - 1 : (int)j;
                if (combined) {
                    // Rakka's five action beats use two distinct props under one tracker count.
                    q.killCount[0] = 2;
                    q.objText[0] += " / "; q.objText[0] += objective.text;
                } else {
                    q.objText[(size_t)slot] = objective.text;
                }
                const uint32_t serial = (uint32_t)(n * 3 + (size_t)k) * 5u + (uint32_t)slot;
                const bool combat = objective.kind == 1;
                if (combat) {
                    CreatureTemplate foe = localTargets[(size_t)k];
                    foe.entry = 940000u + serial;
                    foe.minLevel = foe.maxLevel = stage.questLevel;
                    foe.npcFlags = 0;
                    if (objective.count == 1) {
                        std::string name = objective.text;
                        const size_t space = name.find(' ');
                        if (space != std::string::npos) name.erase(0, space + 1);
                        if (!name.empty() && name.back() == '.') name.pop_back();
                        foe.name = name;
                    }
                    w.creatures.push_back(foe);
                    q.killEntry[(size_t)slot] = foe.entry;
                    q.killCount[(size_t)slot] = objective.count;
                    for (int piece = 0; piece < objective.count; ++piece) {
                        const float a = (float)(piece + (int)j * 2) * 2.39996f;
                        const float radius = 12.0f + 3.0f * (float)(piece % 4);
                        Spawn sp; sp.entry = foe.entry; sp.map = d.mapId;
                        sp.x = siteX + std::cos(a) * radius; sp.y = siteY + std::sin(a) * radius; sp.z = siteZ;
                        sp.respawnMs = 30000;
                        w.spawns.push_back(sp); w.spawnExtra.push_back(SpawnExtra());
                    }
                } else if (objective.kind == 6) {
                    CreatureTemplate contact = giver;
                    contact.entry = 946000u + serial;
                    contact.name = objective.label;
                    contact.npcFlags = 1u;
                    contact.minLevel = contact.maxLevel = stage.questLevel;
                    contact.speed = 0.0f;
                    w.creatures.push_back(contact);
                    Spawn sp; sp.entry = contact.entry; sp.map = d.mapId;
                    sp.x = siteX + 6.0f; sp.y = siteY + 6.0f; sp.z = siteZ;
                    w.spawns.push_back(sp); w.spawnExtra.push_back(SpawnExtra());
                    q.killEntry[(size_t)slot] = contact.entry;
                    q.killCount[(size_t)slot] = 1;
                    if (lastEvidenceItem) w.questTalkItem[contact.entry] = lastEvidenceItem;
                } else {
                    const uint32_t entry = 930000u + serial;
                    if (!combined) {
                        GoTemplate prop; prop.entry = entry; prop.type = 10; prop.displayId = propDisplay;
                        prop.name = objective.label; prop.data[1] = q.id;
                        prop.data[2] = localTargets[(size_t)k].entry; // encounter opponent template
                        if ((std::string(objective.text).find("Deliver ") == 0 ||
                             std::string(objective.text).find("Return ") == 0) && lastEvidenceItem)
                            prop.data[3] = lastEvidenceItem;
                        if (objective.kind == 4) {
                            ItemTemplate evidence;
                            evidence.entry = 950000u + serial;
                            evidence.name = objective.label;
                            evidence.displayId = questItemDisplay;
                            evidence.cls = 12; evidence.maxStack = std::max<uint8_t>(1, objective.count);
                            w.items.push_back(evidence);
                            prop.data[4] = evidence.entry;
                            q.reqItem[(size_t)slot] = evidence.entry;
                            q.reqItemCount[(size_t)slot] = objective.count;
                            lastEvidenceItem = evidence.entry;
                        }
                        w.goIndex[entry] = (uint32_t)w.goTemplates.size();
                        w.goTemplates.push_back(prop);
                        if (objective.kind != 4) {
                            q.killEntry[(size_t)slot] = 0x80000000u | entry;
                            q.killCount[(size_t)slot] = objective.kind == 2 || objective.kind == 3 ? 1 : objective.count;
                        }
                        if (objective.kind == 2 || objective.kind == 3) {
                            CreatureTemplate ally = giver;
                            ally.entry = 945000u + serial;
                            ally.name = objective.label;
                            ally.npcFlags = 0;
                            ally.minLevel = ally.maxLevel = stage.questLevel;
                            ally.speed = 2.5f;
                            w.creatures.push_back(ally);
                        }
                    }
                    const int pieces = combined || objective.kind == 2 || objective.kind == 3
                        ? 1 : std::max<int>(1, objective.count);
                    for (int piece = 0; piece < pieces; ++piece) {
                        const float a = (float)(piece + (int)j * 2) * 2.39996f;
                        const float radius = 5.0f + 3.0f * (float)(piece % 4);
                        GoSpawn sp; sp.entry = entry; sp.map = d.mapId;
                        sp.x = siteX + std::cos(a) * radius; sp.y = siteY + std::sin(a) * radius; sp.z = siteZ;
                        w.goSpawns.push_back(sp);
                    }
                }
            }
            if (k) q.prev.push_back((int32_t)(q.id - 1));
            q.nextInChain = k < 2 ? q.id + 1 : 0;
            q.races = seed.horde ? ((1u<<1)|(1u<<4)|(1u<<5)|(1u<<7)) : ((1u<<0)|(1u<<2)|(1u<<3)|(1u<<6));
            q.rewardXp = (uint32_t)stage.questLevel * (uint32_t)(20 + 10 * k);
            if (k == 2) q.companionReward = id;
            w.quests.push_back(std::move(q));
        }
        w.questCompanions.push_back(std::move(d));
    }
    w.indexQuests();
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
    for (size_t i = 0; i < quests.size(); ++i) {
        const QuestDef& q = quests[i];
        questIndex[q.id] = (uint32_t)i;
        for (uint32_t g : q.givers) questsByGiver[g].push_back(q.id);
        for (uint32_t e : q.enders) questsByEnder[e].push_back(q.id);
        for (uint32_t g : q.goGivers) questsByGoGiver[g].push_back(q.id);
        for (uint32_t e : q.goEnders) questsByGoEnder[e].push_back(q.id);
    }
}

// Microbot WoW's companion quests. Its wiki: from the <Companions> NPC, handed in at the companion NPCs in city inns,
// four companions at level 14 when they are done. Here any innkeeper gives and takes them; the objectives are WoWVita's
// (the wiki does not list them). Objective "creatures" are markers the server counts itself (kBasicsMark + n).
void addBasicsQuests(WorldData& w) {
    // Explicit, authored PvP objectives. Retail Type 41 quests are unchanged.
    for (uint32_t side=0;side<2;++side) {
        bool found=false; for(const auto& q:w.quests) if(q.id==kPvpBountyQuest+side) found=true;
        if(found) continue;
        QuestDef q; q.id=kPvpBountyQuest+side; q.level=q.minLevel=15;
        q.races=side ? ((1u<<1)|(1u<<4)|(1u<<5)|(1u<<7)) : ((1u<<0)|(1u<<2)|(1u<<3)|(1u<<6));
        q.title=side ? "Road Watch: Alliance Raiders" : "Road Watch: Horde Raiders";
        q.details="Rival adventurers threaten travelers beyond our settlements. Defeat five hostile enemy-faction adventurers, then report to any innkeeper. Friendly travelers and ordinary creatures do not count.";
        q.objectivesText="Defeat 5 hostile enemy-faction pseudoplayers.";
        q.objText[0]="Hostile adventurers defeated";
        q.killEntry[0]=kPvpBountyCredit; q.killCount[0]=5;
        q.requestText="Are the roads safer?"; q.rewardText="The travelers thank you."; q.completion=q.requestText;
        q.money=1000; q.rewardXp=1200; // provisional, once per character
        w.quests.push_back(q);
    }

    if (!w.item(kCompanionRevivalItem)) {
        ItemTemplate charm;
        charm.entry=kCompanionRevivalItem; charm.name="Companion Revival Charm";
        charm.cls=0; charm.quality=2; charm.requiredLevel=15; charm.maxStack=1;
        charm.buyPrice=10000; charm.sellPrice=0;
        w.items.push_back(charm);
    }

    struct B { uint32_t id; uint16_t level; const char* title; const char* details; const char* objectives;
               const char* o1; uint16_t c1; const char* o2; uint16_t c2; uint32_t money, xp; };
    static const B kB[4] = {
        {kBasicsQuest + 1, 5, "The Basics I",
         "Adventurers looking for work pass through every inn, $N. Hire one and they will follow you and fight beside you. "
         "This is the first lesson in managing a party.$B$BTalk to me and choose a class and a role, or use "
         "Social > Allies > Hire while you stand near an innkeeper.",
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

// ---------------------------------------------------------------- WoWVita: approved named quest companions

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

uint32_t mercenaryHireCost(int nth, uint16_t level) {
    return companionHireCost(nth, level) * 4u;
}

uint32_t raidPartyHireCost(uint16_t level) {
    uint64_t total = 0;
    for (int i = 0; i < kRaidActiveReserveCount; ++i) total += mercenaryHireCost(i, level);
    return (uint32_t)std::min<uint64_t>(total, 0xFFFFFFFFu);
}

// WoWVita step 7: the game's WorldSafeLocs.dbc (converter: safelocs.txt, "G id map x y z")
bool WorldData::loadSafeLocs(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    char line[512];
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
        if (line[0] == 'F') {   // batch E: F family petFoodMask (CreatureFamily.dbc)
            unsigned fam = 0, mask = 0;
            if (sscanf(line + 1, "%u %u", &fam, &mask) == 2 && fam) petFoodMask[fam] = mask;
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
    if (safeLocs.empty()) return false;
    addQuestCompanions(*this);
    return true;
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
    for (const RandEntry& r : t->second) sum += r.chance;
    const float roll = (float)(rng.next() >> 8) / 16777216.0f * sum;
    float acc = 0;
    for (const RandEntry& r : t->second) {
        acc += r.chance;
        if (acc >= roll) return randProps.count(r.prop) ? r.prop : 0;   // (an id the DBC does not have: no property, as vMaNGOS logs and gives 0)
    }
    return 0;
}

}  // namespace w3n::offline

