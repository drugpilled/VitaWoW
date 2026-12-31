// offline_save.cpp — journaled, checksummed, versioned offline save.
#include <memory>
#include <type_traits>
#include <utility>
#include "offline_save.hpp"
#include "offline_options.hpp"
#include "../coords.hpp"

#include <algorithm>
#include <pthread.h>
#if defined(__vita__)
#include <3ds.h>
#endif

#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <sys/stat.h>

namespace w3n {
namespace offline {

namespace {

constexpr uint32_t kMagic = 0x53443357u;   // 'W','3','D','S'
// Tier0 G03 (reader/writer symmetry): the reader's size cap and the writer's are the same
// number, and every section count cap below is shared by both sides. The writer never
// emits more than the cap; the reader parses-and-discards any excess an older (uncapped)
// writer already wrote, so later sections stay aligned instead of the save failing.
constexpr size_t kMaxSaveBytes = 4u << 20;
constexpr size_t kMaxLettersPerBox = 2000;   // newest kept (system/auction letters bypass the 100 player-send cap)
constexpr size_t kMaxAuctions = 100000;
constexpr size_t kMaxLocksPerChar = 64;
constexpr size_t kMaxDeadPerLock = 512;
constexpr size_t kMaxInstPerChar = 16, kMaxInstList = 512, kMaxInstRespawn = 8192;   // version 47 caps
constexpr size_t kMaxMailTemplates = 10000;
constexpr size_t kMaxWardrobePerChar = 20000;
size_t mailBegin(const std::vector<OfflineSaveData::Letter>& box) {
    return box.size() > kMaxLettersPerBox ? box.size() - kMaxLettersPerBox : 0;
}
size_t auctionWritten(const OfflineSaveData& d) { return std::min(d.auctions.size(), kMaxAuctions); }

uint32_t fnv(const uint8_t* p, size_t n) {
    uint32_t h = 2166136261u;
    for (size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 16777619u; }
    return h;
}

void putProfile(Writer& w, const CharacterProfile& p) {
    w.u8(p.used ? 1 : 0);
    w.u8(p.isBot ? 1 : 0);
    w.u8(p.role);
    w.u64(p.guid);
    w.cstr(p.name);
    w.u8(p.race); w.u8(p.cls); w.u8(p.gender);
    w.u8(p.skin); w.u8(p.face); w.u8(p.hairStyle); w.u8(p.hairColor); w.u8(p.facialHair);
    w.u16(p.level);
    w.u32(p.xp); w.u32(p.nextXp);
    w.u32((uint32_t)p.hp); w.u32((uint32_t)p.power);
    w.u32(p.maxHp); w.u32(p.maxPower);
    w.u8(p.powerType);
    w.u32(p.money);
    w.f32(p.x); w.f32(p.y); w.f32(p.z); w.f32(p.o);
    w.u32(p.mapId); w.u32(p.zoneId);
    for (uint32_t e : p.equipment) w.u32(e);
    w.u8((uint8_t)std::min<size_t>(p.spellCount, p.spells.size()));
    for (uint8_t i = 0; i < p.spellCount && i < p.spells.size(); ++i) w.u32(p.spells[i]);
    w.u8(p.bagCount > 20 ? 20 : p.bagCount);
    for (uint8_t i = 0; i < p.bagCount && i < 20; ++i) {
        w.u32(p.bag[i].entry);
        w.u16(p.bag[i].count);
        w.u8(p.bag[i].slot);
    }
    for (uint8_t b : p.skinLook) w.u8(b);
}

bool getProfile(Reader& r, CharacterProfile& p) {
    p = CharacterProfile();
    p.used = r.u8() != 0;
    p.isBot = r.u8() != 0;
    p.role = r.u8();
    p.guid = r.u64();
    p.name = r.cstr();
    p.race = r.u8(); p.cls = r.u8(); p.gender = r.u8();
    p.skin = r.u8(); p.face = r.u8(); p.hairStyle = r.u8(); p.hairColor = r.u8(); p.facialHair = r.u8();
    p.level = r.u16();
    p.xp = r.u32(); p.nextXp = r.u32();
    p.hp = (int32_t)r.u32(); p.power = (int32_t)r.u32();
    p.maxHp = r.u32(); p.maxPower = r.u32();
    p.powerType = r.u8();
    p.money = r.u32();
    p.x = r.f32(); p.y = r.f32(); p.z = r.f32(); p.o = r.f32();
    p.mapId = r.u32(); p.zoneId = r.u32();
    for (uint32_t& e : p.equipment) e = r.u32();
    const uint8_t spellN = r.u8();
    p.spellCount = (uint8_t)std::min<size_t>(spellN, p.spells.size());
    for (uint8_t i = 0; i < spellN; ++i) { const uint32_t s = r.u32(); if (i < p.spellCount) p.spells[i] = s; }
    const uint8_t bagN = r.u8();
    p.bagCount = std::min<uint8_t>(bagN, 20);
    for (uint8_t i = 0; i < bagN; ++i) {
        BagItem b;
        b.entry = r.u32();
        b.count = r.u16();
        b.slot = r.u8();
        if (i < p.bagCount) p.bag[i] = b;
    }
    for (uint8_t& b : p.skinLook) b = r.u8();
    if (r.bad) return false;
    if (p.used) {
        // A checksummed but poisoned/hand-edited profile is refused whole, so
        // loadOffline falls back to the .bak instead of playing a NaN position
        // (and autosaving it over the backup). Plain scalar absurdities are
        // repaired rather than bricking the character (Tier0 G02 remainder,
        // S3-B05): level, race/class, gender, money and XP all come back inside
        // the ranges the game itself can produce.
        if (!validPose(p.x, p.y, p.z, p.o)) return false;
        if (p.level < 1) p.level = 1;
        if (p.level > 60) p.level = 60;
        if (p.hp < 0) p.hp = 0;
        if (p.power < 0) p.power = 0;
        if (p.gender > 1) p.gender = 0;
        // Classes each race can be in 1.12 (bit = class id), as companionRaceFits.
        static const uint16_t kClasses[9] = {
            0,
            (1 << 1) | (1 << 2) | (1 << 4) | (1 << 5) | (1 << 8) | (1 << 9),   // human
            (1 << 1) | (1 << 3) | (1 << 4) | (1 << 7) | (1 << 9),              // orc
            (1 << 1) | (1 << 2) | (1 << 3) | (1 << 4) | (1 << 5),              // dwarf
            (1 << 1) | (1 << 3) | (1 << 4) | (1 << 5) | (1 << 11),             // night elf
            (1 << 1) | (1 << 4) | (1 << 5) | (1 << 8) | (1 << 9),              // undead
            (1 << 1) | (1 << 3) | (1 << 7) | (1 << 11),                        // tauren
            (1 << 1) | (1 << 4) | (1 << 8) | (1 << 9),                         // gnome
            (1 << 1) | (1 << 3) | (1 << 4) | (1 << 5) | (1 << 7) | (1 << 8),   // troll
        };
        auto classKnown = [](uint8_t cls) {
            return cls == 1 || cls == 2 || cls == 3 || cls == 4 || cls == 5 ||
                   cls == 7 || cls == 8 || cls == 9 || cls == 11;
        };
        if (!classKnown(p.cls)) p.cls = 1;   // warrior: every race can be one
        if (p.race < 1 || p.race > 8 || !(kClasses[p.race] & (1 << p.cls))) {
            // Keep the class (spells, gear and talents hang off it) and move the
            // race to one that can be it, same faction first when the old race
            // named one (paladin/shaman have no same-faction home in 1.12).
            const bool horde = p.race == 2 || p.race == 5 || p.race == 6 || p.race == 8;
            uint8_t fixed = 0;
            for (int pass = 0; pass < 2 && !fixed; ++pass)
                for (uint8_t race = 1; race <= 8; ++race) {
                    const bool raceHorde = race == 2 || race == 5 || race == 6 || race == 8;
                    if (pass == 0 && raceHorde != horde) continue;
                    if (kClasses[race] & (1 << p.cls)) { fixed = race; break; }
                }
            p.race = fixed ? fixed : 1;
        }
        constexpr uint32_t kMaxMoney = 0x7FFFFFFFu;   // a character holds at most 2^31 - 1 copper
        if (p.money > kMaxMoney) p.money = kMaxMoney;
        // XP: nextXp 0 means "recompute from the tables" (imports), so it stays;
        // anything past the largest real level span is absurd, and xp itself must
        // sit below the next level or the first gain levels repeatedly.
        constexpr uint32_t kMaxNextXp = 1000000u;
        if (p.nextXp > kMaxNextXp) p.nextXp = kMaxNextXp;
        const uint32_t xpCap = p.nextXp ? p.nextXp - 1 : kMaxNextXp - 1;
        if (p.xp > xpCap) p.xp = xpCap;
    }
    return true;
}

// Every coordinate the save carries, checked before a write: a poisoned
// in-memory position must never be written, because each save rotates the
// previous file into .bak and two autosaves would poison both copies.
bool validSaveCoords(const OfflineSaveData& d) {
    auto profileOk = [](const CharacterProfile& pr) {
        return !pr.used || validPose(pr.x, pr.y, pr.z, pr.o);
    };
    for (const auto& pr : d.roster) {
        if (!profileOk(pr)) return false;
        if (pr.ghost && !validPosition(pr.corpseX, pr.corpseY, pr.corpseZ)) return false;
        if (pr.transportEntry &&
            !validDeckOffset(pr.transportOffset[0], pr.transportOffset[1], pr.transportOffset[2], pr.transportOffset[3]))
            return false;
        if (!std::isfinite(pr.restBonus) || pr.restBonus < 0.0f || pr.restBonus > 500000.0f) return false;
    }
    for (const auto& b : d.bots) if (!profileOk(b)) return false;
    for (const auto& set : d.rosterBots) for (const auto& b : set) if (!profileOk(b)) return false;
    auto bindOk = [](const OfflineSaveData::Bind& b) {
        return b.map == 0xFFFFFFFFu || validPosition(b.x, b.y, b.z);
    };
    for (const auto& b : d.rosterBind) if (!bindOk(b)) return false;
    for (const auto& b : d.rosterMark) if (!bindOk(b)) return false;
    return true;
}

}  // namespace

namespace {
bool writeSaveFile(const std::string& finalPath, const Bytes& bytes, std::string& err);
}

// The serialised save (header, payload, checksum) - no file work in it.
static void buildSaveFile(const OfflineSaveData& d, Writer& file) {
    Writer payload;
    payload.u32(d.version);
    payload.u32(d.seed);
    payload.u32(d.playTimeSec);
    payload.u8(d.rosterCount > 4 ? 4 : d.rosterCount);
    for (uint8_t i = 0; i < 4; ++i) putProfile(payload, d.roster[i]);
    payload.u8(d.active < 4 ? d.active : 0);
    for (const CharacterProfile& b : d.bots) putProfile(payload, b);
    payload.u8(d.commands.tank); payload.u8(d.commands.healer);
    payload.u8(d.commands.dps1); payload.u8(d.commands.dps2);
    payload.u8(d.commands.formation);
    payload.u8(0);
    const size_t qn = std::min<size_t>(d.quests.size(), 64);
    payload.u16((uint16_t)qn);
    for (size_t qi = 0; qi < qn; ++qi) { const QuestLogEntry& q = d.quests[qi];
        payload.u32(q.id);
        for (uint16_t k : q.kills) payload.u16(k);
        for (uint16_t k : q.items) payload.u16(k);
        payload.u8(q.complete ? 1 : 0);
    }
    // version 2: each character's quest log and the quests it has done
    for (int c = 0; c < 4; ++c) {
        const std::vector<QuestLogEntry>& log = d.rosterQuests[(size_t)c];
        payload.u16((uint16_t)std::min<size_t>(log.size(), 64));
        for (size_t i = 0; i < log.size() && i < 64; ++i) {
            const QuestLogEntry& q = log[i];
            payload.u32(q.id);
            for (uint16_t k : q.kills) payload.u16(k);
            for (uint16_t k : q.items) payload.u16(k);
            payload.u8(q.complete ? 1 : 0);
        }
        const std::vector<uint32_t>& done = d.rosterDone[(size_t)c];
        payload.u16((uint16_t)std::min<size_t>(done.size(), 16000));
        for (size_t i = 0; i < done.size() && i < 16000; ++i) payload.u32(done[i]);
    }
    // version 3: each character's spell book and action bar
    for (int c = 0; c < 4; ++c) {
        const std::vector<uint32_t>& book = d.rosterBook[(size_t)c];
        payload.u16((uint16_t)std::min<size_t>(book.size(), 4000));
        for (size_t i = 0; i < book.size() && i < 4000; ++i) payload.u32(book[i]);
        const std::vector<uint32_t>& bar = d.rosterBar[(size_t)c];
        payload.u8((uint8_t)std::min<size_t>(bar.size(), 120));
        for (size_t i = 0; i < bar.size() && i < 120; ++i) payload.u32(bar[i]);
    }
    // version 4: skills, talent resets
    for (int c = 0; c < 4; ++c) {
        const std::vector<uint32_t>& sk = d.rosterSkills[(size_t)c];
        payload.u16((uint16_t)std::min<size_t>(sk.size(), 1000));
        for (size_t i = 0; i < sk.size() && i < 1000; ++i) payload.u32(sk[i]);
        payload.u8(d.rosterTalentResets[(size_t)c]);
        payload.u32(d.rosterTalentResetDay[(size_t)c]);
    }
    // version 5: flight paths, bind point
    for (int c = 0; c < 4; ++c) {
        for (uint32_t m : d.rosterTaxi[(size_t)c]) payload.u32(m);
        const auto& b = d.rosterBind[(size_t)c];
        payload.u32(b.map); payload.u32(b.zone); payload.f32(b.x); payload.f32(b.y); payload.f32(b.z);
    }
    // version 6: reputation
    for (int c = 0; c < 4; ++c) {
        payload.u8(d.rosterRepSet[(size_t)c] ? 1 : 0);
        for (const auto& r : d.rosterRep[(size_t)c]) { payload.u32((uint32_t)r.standing); payload.u8(r.flags); }
    }
    payload.u32(d.nextMailId);
    for (int c = 0; c < 4; ++c) {
        const auto& box = d.rosterMail[(size_t)c];
        const size_t begin = mailBegin(box);
        payload.u32((uint32_t)(box.size() - begin));
        for (size_t mi = begin; mi < box.size(); ++mi) { const auto& m = box[mi];
            payload.u32(m.id); payload.u8(m.type); payload.u8(m.senderSlot); payload.u32(m.senderEntry);
            payload.cstr(m.subject); payload.cstr(m.body);
            payload.u32(m.item); payload.u32(m.itemCount); payload.u32(m.money); payload.u32(m.cod); payload.u32(m.flags);
            payload.u32(m.deliverAt); payload.u32(m.expireAt);
        }
    }
    // version 7: exploration objectives reached
    for (int c = 0; c < 4; ++c) {
        const auto& log = d.rosterQuests[(size_t)c];
        const size_t ln = std::min<size_t>(log.size(), 64);   // the log section above writes only these
        uint32_t n = 0;
        for (size_t i = 0; i < ln; ++i) n += log[i].explored ? 1 : 0;
        payload.u32(n);
        for (size_t i = 0; i < ln; ++i) if (log[i].explored) payload.u32(log[i].id);
    }
    // version 8: durability lost (worn items, the backpack, mailed items)
    for (int c = 0; c < 4; ++c) {
        const CharacterProfile& pr = d.roster[(size_t)c];
        for (uint16_t l : pr.durLost) payload.u16(l);
        for (int i = 0; i < 20; ++i) payload.u16(pr.bag[i].durLost);
        const auto& box = d.rosterMail[(size_t)c];
        for (size_t mi = mailBegin(box); mi < box.size(); ++mi) payload.u16(box[mi].itemDurLost);
    }
    // version 9: companions' given items
    for (uint32_t g : d.botGiven) payload.u32(g);
    // version 10: the pet (a hunter's tamed beast, the demon out at logout)
    for (int c = 0; c < 4; ++c) {
        const CharacterProfile& pr = d.roster[(size_t)c];
        payload.u32(pr.petEntry); payload.u32(pr.petLevel); payload.cstr(pr.petName);
        payload.u8(pr.petHpPct); payload.u8(pr.petDead ? 1 : 0); payload.u32(pr.petDemon); payload.u32(pr.petXp);
    }
    // version 11: a ghost and its body
    for (int c = 0; c < 4; ++c) {
        const CharacterProfile& pr = d.roster[(size_t)c];
        payload.u8(pr.ghost ? 1 : 0); payload.u32(pr.corpseMap); payload.f32(pr.corpseX); payload.f32(pr.corpseY); payload.f32(pr.corpseZ);
    }
    // version 12: the explored zones, rest (the bonus, where, when the character left)
    for (int c = 0; c < 4; ++c) {
        const CharacterProfile& pr = d.roster[(size_t)c];
        for (uint32_t v : pr.explored) payload.u32(v);
        payload.f32(pr.restBonus); payload.u8(pr.restType); payload.u32((uint32_t)pr.logoutTime); payload.u32((uint32_t)(pr.logoutTime >> 32));
    }
    // version 13 (batch B): failed quests (an escort)
    for (int c = 0; c < 4; ++c) {
        const auto& log = d.rosterQuests[(size_t)c];
        const size_t ln = std::min<size_t>(log.size(), 64);
        uint32_t n = 0;
        for (size_t i = 0; i < ln; ++i) n += log[i].failed ? 1 : 0;
        payload.u32(n);
        for (size_t i = 0; i < ln; ++i) if (log[i].failed) payload.u32(log[i].id);
    }
    // version 14 (batch C): bag items' flags (a lockbox picked open)
    for (int c = 0; c < 4; ++c)
        for (int i = 0; i < 20; ++i) payload.u8(d.roster[(size_t)c].bag[i].flags);
    // version 15 (batch C2): enchantments of the worn and backpack items
    for (int c = 0; c < 4; ++c) {
        const CharacterProfile& pr = d.roster[(size_t)c];
        auto put = [&](const ItemEnchants& e) { payload.u32(e.perm); payload.u32(e.temp); payload.u32(e.tempMs); payload.u16(e.charges); payload.u32(e.prop); };
        for (const ItemEnchants& e : pr.equipEnch) put(e);
        for (int i = 0; i < 20; ++i) put(pr.bag[i].ench);
    }
    // version 16 (batch E): the pet's happiness / loyalty, the stable
    for (int c = 0; c < 4; ++c) {
        const CharacterProfile& pr = d.roster[(size_t)c];
        payload.u32(pr.petHappiness); payload.u8(pr.petLoyalty); payload.u32((uint32_t)pr.petLoyaltyPts); payload.u8(pr.stableSlots);
        for (const auto& s : pr.stabled) {
            payload.u32(s.entry); payload.u32(s.level); payload.u32(s.xp); payload.u32(s.happiness); payload.u8(s.loyalty);
            payload.u8(s.hpPct); payload.u32((uint32_t)s.loyaltyPts); payload.cstr(s.name);
        }
    }
    // version 17 (batch F): the bank, quest letters' templates, the auction houses
    for (int c = 0; c < 4; ++c) {
        const CharacterProfile& pr = d.roster[(size_t)c];
        payload.u8(pr.bankCount > 24 ? 24 : pr.bankCount);   // (the older sections hold 24; version 22 has them all)
        for (int i = 0; i < pr.bankCount && i < 24; ++i) {
            const BagItem& b = pr.bank[(size_t)i];
            payload.u32(b.entry); payload.u16(b.count); payload.u16(b.durLost); payload.u8(b.flags);
            payload.u32(b.ench.perm); payload.u32(b.ench.temp); payload.u32(b.ench.tempMs); payload.u16(b.ench.charges); payload.u32(b.ench.prop);
        }
        const auto& box = d.rosterMail[(size_t)c];
        uint32_t n = 0;
        for (size_t mi = mailBegin(box); mi < box.size() && n < kMaxMailTemplates; ++mi) n += box[mi].mailTemplate ? 1 : 0;
        payload.u32(n);
        uint32_t written = 0;
        for (size_t mi = mailBegin(box); mi < box.size() && written < kMaxMailTemplates; ++mi)
            if (box[mi].mailTemplate) { payload.u32(box[mi].id); payload.u32(box[mi].mailTemplate); ++written; }
    }
    payload.u32(d.nextAuctionId);
    payload.u32((uint32_t)auctionWritten(d));
    for (size_t ai = 0; ai < auctionWritten(d); ++ai) { const auto& a = d.auctions[ai];
        payload.u32(a.id); payload.u8(a.house); payload.u32(a.item); payload.u32(a.count); payload.u32(a.startBid); payload.u32(a.bid);
        payload.u32(a.buyout); payload.u32(a.deposit); payload.u32(a.expireAt); payload.u8(a.owner); payload.u8(a.bidder); payload.u16(a.durLost);
    }
    // version 18 (batch H): Beast Training (the pet's spells and points, the stabled pets'), raid lockouts
    for (int c = 0; c < 4; ++c) {
        const CharacterProfile& pr = d.roster[(size_t)c];
        auto put = [&](bool trained, const std::vector<uint32_t>& taught, int32_t used) {
            payload.u8(trained ? 1 : 0); payload.u32((uint32_t)used); payload.u8((uint8_t)std::min<size_t>(taught.size(), 32));
            for (size_t i = 0; i < taught.size() && i < 32; ++i) payload.u32(taught[i]);
        };
        put(pr.petTrained, pr.petTaught, pr.petTpUsed);
        for (const auto& st : pr.stabled) put(st.trained, st.taught, st.tpUsed);
    }
    for (int c = 0; c < 4; ++c) {
        const auto& locks = d.rosterLocks[(size_t)c];
        const size_t ln = std::min(locks.size(), kMaxLocksPerChar);
        payload.u32((uint32_t)ln);
        for (size_t li = 0; li < ln; ++li) {
            const auto& l = locks[li];
            payload.u32(l.map); payload.u32((uint32_t)(l.resetAt & 0xFFFFFFFF)); payload.u32((uint32_t)((uint64_t)l.resetAt >> 32));
            const size_t dn = std::min(l.dead.size(), kMaxDeadPerLock);
            payload.u32((uint32_t)dn);
            for (size_t di = 0; di < dn; ++di) payload.u32(l.dead[di]);
        }
    }
    for (int c = 0; c < 4; ++c) {   // version 19 (batch K)
        payload.u8((uint8_t)std::min<size_t>(d.rosterFlight[(size_t)c].size(), 64));
        for (size_t i = 0; i < d.rosterFlight[(size_t)c].size() && i < 64; ++i) payload.u32(d.rosterFlight[(size_t)c][i]);
    }
    for (int c = 0; c < 4; ++c) {   // version 21 (bags): the four worn bags, and every stored item with its virtual slot
        const CharacterProfile& pr = d.roster[(size_t)c];
        for (uint32_t b : pr.wornBag) payload.u32(b);
        payload.u16(pr.bagCount > kMaxBag ? (uint16_t)kMaxBag : (uint16_t)pr.bagCount);
        for (int i = 0; i < pr.bagCount && i < kMaxBag; ++i) {
            const BagItem& b = pr.bag[i];
            payload.u32(b.entry); payload.u16(b.count); payload.u8(b.slot); payload.u16(b.durLost); payload.u8(b.flags);
            payload.u32(b.ench.perm); payload.u32(b.ench.temp); payload.u32(b.ench.tempMs); payload.u16(b.ench.charges); payload.u32(b.ench.prop);
        }
    }
    for (int c = 0; c < 4; ++c) {   // version 22 (the bank's bags): the bank bags, bought slots, every bank item with its slot
        const CharacterProfile& pr = d.roster[(size_t)c];
        for (uint32_t b : pr.bankBag) payload.u32(b);
        payload.u8(pr.bankBagsBought);
        payload.u16((uint16_t)std::min<int>(pr.bankCount, kMaxBank));
        for (int i = 0; i < pr.bankCount && i < kMaxBank; ++i) {
            const BagItem& b = pr.bank[(size_t)i];
            payload.u32(b.entry); payload.u16(b.count); payload.u8(b.slot); payload.u16(b.durLost); payload.u8(b.flags);
            payload.u32(b.ench.perm); payload.u32(b.ench.temp); payload.u32(b.ench.tempMs); payload.u16(b.ench.charges); payload.u32(b.ench.prop);
        }
    }
    for (int c = 0; c < 4; ++c) {   // version 23: buffs and cooldowns
        const auto& au = d.rosterAuras[(size_t)c];
        payload.u16((uint16_t)std::min<size_t>(au.size(), 64));
        for (size_t i = 0; i < au.size() && i < 64; ++i) {
            const SavedAura& a = au[i];
            payload.u32(a.spell); payload.u32((uint32_t)(a.caster & 0xFFFFFFFFull)); payload.u32((uint32_t)(a.caster >> 32));
            payload.u8(a.stacks); payload.u8(a.effMask); payload.u16(a.charges); payload.u32(a.leftMs); payload.u32(a.maxMs);
            for (int k = 0; k < 3; ++k) payload.u32((uint32_t)a.amount[k]);
            payload.u8(a.hasAmount ? 1 : 0);
        }
        const auto& cd = d.rosterCooldowns[(size_t)c];
        payload.u16((uint16_t)std::min<size_t>(cd.size(), 2000));
        for (size_t i = 0; i < cd.size() && i < 2000; ++i) { payload.u32(cd[i].id); payload.u8(cd[i].category); payload.u32(cd[i].endUnix); }
    }
    for (int c = 0; c < 4; ++c) {   // version 25: Ritual of Summoning's mark
        const auto& m = d.rosterMark[(size_t)c];
        payload.u32(m.map); payload.u32(m.zone); payload.f32(m.x); payload.f32(m.y); payload.f32(m.z);
    }
    for (int c = 0; c < 4; ++c) payload.u8(d.rosterCinematicSeen[(size_t)c] ? 1 : 0);   // version 26
    for (int c = 0; c < 4; ++c) {   // version 27: each character's own companions
        for (const CharacterProfile& b : d.rosterBots[(size_t)c]) putProfile(payload, b);
        for (uint32_t g : d.rosterBotGiven[(size_t)c]) payload.u32(g);
    }
    auto putLook = [&](const CharacterProfile& pr) {   // version 28: slot locks and the display-only appearance
        payload.u32(pr.equipmentLockMask);
        payload.u8(pr.appearanceActive ? 1 : 0);
        for (uint32_t e : pr.appearanceEquipment) payload.u32(e);
    };
    for (int c = 0; c < 4; ++c) {
        const auto& wd = d.rosterWardrobe[(size_t)c];
        const size_t wn = std::min(wd.size(), kMaxWardrobePerChar);
        payload.u32((uint32_t)wn);
        for (size_t wi = 0; wi < wn; ++wi) payload.u32(wd[wi]);
        payload.u16(d.rosterOutfitUsed[(size_t)c]);
        for (const auto& o : d.rosterOutfits[(size_t)c]) for (uint32_t e : o) payload.u32(e);
        putLook(d.roster[(size_t)c]);
        for (const CharacterProfile& b : d.rosterBots[(size_t)c]) putLook(b);
    }
    auto putGear = [&](const CharacterProfile& pr) {   // version 29: companion equipment overhaul
        payload.u8(pr.autoGear ? 1 : 0);
        payload.u8(pr.equipInit ? 1 : 0);
        payload.u8(pr.recruitType);
        payload.u8(pr.partyMode);
        payload.u32(pr.recruitEquipMask);
        payload.u32(pr.heirloomEquipMask);
        payload.u32(pr.bagEntry);
        const size_t n = std::min<size_t>(pr.heirloomReserve.size(), 19);
        payload.u8((uint8_t)n);
        for (size_t i = 0; i < n; ++i) payload.u32(pr.heirloomReserve[i]);
    };
    for (int c = 0; c < 4; ++c) {
        putGear(d.roster[(size_t)c]);
        for (const CharacterProfile& b : d.rosterBots[(size_t)c]) putGear(b);
    }
    // Version 30: metadata for every character's companions, in roster order.
    auto putEnchant = [&](const ItemEnchants& e) {
        payload.u32(e.perm); payload.u32(e.temp); payload.u32(e.tempMs); payload.u16(e.charges); payload.u32(e.prop);
    };
    for (const auto& set : d.rosterBots) for (const CharacterProfile& b : set) {
        for (size_t i = 0; i < b.equipment.size(); ++i) { payload.u16(b.durLost[i]); putEnchant(b.equipEnch[i]); }
        for (uint8_t i = 0; i < b.bagCount && i < 20; ++i) {
            payload.u16(b.bag[i].durLost); payload.u8(b.bag[i].flags); putEnchant(b.bag[i].ench);
        }
    }
    // Version 31: full metadata on mail attachments (the same letter slice as version 6).
    for (const auto& box : d.rosterMail)
        for (size_t mi = mailBegin(box); mi < box.size(); ++mi) {
            payload.u8(box[mi].itemFlags); putEnchant(box[mi].itemEnch);
        }
    for (const auto& set : d.rosterBots) for (const auto& b : set) {
        for (size_t i = 0; i < b.heirloomReserve.size() && i < 19; ++i) {
            const BagItem item = i < b.heirloomReserveDetails.size() ? b.heirloomReserveDetails[i] : BagItem();
            payload.u16(item.durLost); putEnchant(item.ench);
        }
    }
    // Version 33: selected ammunition per character.
    for (const auto& pr : d.roster) payload.u32(pr.selectedAmmo);
    // Version 34: equipped stack quantities for all characters and companions.
    for (const auto& pr : d.roster) for (uint16_t n : pr.equipCount) payload.u16(n);
    for (const auto& set : d.rosterBots) for (const auto& bot : set)
        for (uint16_t n : bot.equipCount) payload.u16(n);
    // Version 35: which worn items are soulbound (bound by being worn or used)
    for (const auto& pr : d.roster) payload.u32(pr.equipBound);
    // Version 36: the auction house market, the auctions' active-play time left and crafted units
    payload.u32((uint32_t)(d.ahSeed & 0xFFFFFFFFu)); payload.u32((uint32_t)(d.ahSeed >> 32));
    payload.u32(d.ahRefreshLeftMs); payload.u32(d.ahRefreshes);
    for (const auto& m : d.ahMarkets) {
        payload.u32(m.generation); payload.u32((uint32_t)(m.seed & 0xFFFFFFFFu)); payload.u32((uint32_t)(m.seed >> 32));
        payload.u16((uint16_t)std::min<size_t>(m.taken.size(), 4096));
        for (size_t i = 0; i < m.taken.size() && i < 4096; ++i) payload.u16(m.taken[i]);
    }
    for (size_t ai = 0; ai < auctionWritten(d); ++ai) { payload.u32(d.auctions[ai].leftMs); payload.u16(d.auctions[ai].crafted); }
    // Version 37: crafted provenance (docs/AUCTION_HOUSE_DESIGN.md section 5) of every stored, banked, worn and mailed item
    for (const auto& pr : d.roster) {
        for (int i = 0; i < pr.bagCount && i < kMaxBag; ++i) payload.u16(craftedOf(pr.bag[i]));
        for (int i = 0; i < pr.bankCount && i < kMaxBank; ++i) payload.u16(craftedOf(pr.bank[(size_t)i]));
        payload.u32(pr.equipCrafted);
    }
    for (const auto& box : d.rosterMail)
        for (size_t mi = mailBegin(box); mi < box.size(); ++mi) payload.u16(box[mi].itemCrafted);
    // Version 38: each auction's permanent enchant and random property (parity audit I4)
    for (size_t ai = 0; ai < auctionWritten(d); ++ai) { payload.u32(d.auctions[ai].ench.perm); payload.u32(d.auctions[ai].ench.prop); }
    // Version 39: on-use spell charges left (I5; INT16_MIN = untouched) of stored, banked and worn items
    for (const auto& pr : d.roster) {
        for (int i = 0; i < pr.bagCount && i < kMaxBag; ++i) payload.u16((uint16_t)pr.bag[i].spellCharges);
        for (int i = 0; i < pr.bankCount && i < kMaxBank; ++i) payload.u16((uint16_t)pr.bank[(size_t)i].spellCharges);
        for (int s = 0; s < 19; ++s) payload.u16((uint16_t)pr.equipCharges[(size_t)s]);
    }
    // Version 40: the ship/zeppelin each character logged out aboard (entry + deck offset; T2)
    for (const auto& pr : d.roster) {
        payload.u32(pr.transportEntry);
        for (float f : pr.transportOffset) payload.f32(f);
    }
    // Version 41: pet renamed-once and training-reset cost/time, current pet and both stable slots (P1)
    for (const auto& pr : d.roster) {
        payload.u8(pr.petRenamed ? 1 : 0);
        for (const auto& s : pr.stabled) payload.u8(s.renamed ? 1 : 0);
        payload.u32(pr.petResetCost); payload.u32(pr.petResetTime);
        for (const auto& s : pr.stabled) { payload.u32(s.resetCost); payload.u32(s.resetTime); }
    }
    // Version 42: script saved variables (index/value pairs, map order)
    payload.u16((uint16_t)std::min<size_t>(d.savedVariables.size(), 4096));
    size_t svWritten = 0;
    for (const auto& [index, value] : d.savedVariables) {
        if (svWritten++ >= 4096) break;
        payload.u32(index); payload.u32(value);
    }
    // Version 43: each auction's temporary enchant, time left and charges (parity audit I9)
    for (size_t ai = 0; ai < auctionWritten(d); ++ai) { const auto& a = d.auctions[ai]; payload.u32(a.ench.temp); payload.u32(a.ench.tempMs); payload.u16(a.ench.charges); }
    // Version 44: each roster character's drunk value (remainders 22, F11; upstream saves it too)
    for (const auto& pr : d.roster) payload.u16(pr.drunk);
    // Version 45: each quest-log entry's sparse slot, per character in log order (parity audit Q4;
    // only the entries the version-2 log section wrote)
    for (const auto& log : d.rosterQuests)
        for (size_t i = 0; i < log.size() && i < 64; ++i) payload.u8(log[i].slot);
    // Version 46: pet stance / autocast, current pet (with the entry they belong to) and
    // both stable slots (remainders 14; autocast 0xFF = never recorded, defaults on summon)
    for (const auto& pr : d.roster) {
        payload.u8(pr.petReact); payload.u8(pr.petAutocast); payload.u32(pr.petStateEntry);
        for (const auto& st : pr.stabled) { payload.u8(st.react); payload.u8(st.autocast); }
    }
    // Version 47: used objects' respawn due times and pool draws (12a)
    {
        const size_t ngo = std::min<size_t>(d.goState.size(), 20000);
        payload.u32((uint32_t)ngo);
        for (size_t i = 0; i < ngo; ++i) { payload.u32(d.goState[i].spawn); payload.u32(d.goState[i].expireUnix); payload.u8(d.goState[i].enabled); }
    }
    // Version 48: each roster character's instance saves (parity item 9)
    for (int c = 0; c < 4; ++c) {
        const auto& v = d.rosterInst[(size_t)c];
        const size_t n = std::min(v.size(), kMaxInstPerChar);
        payload.u8((uint8_t)n);
        for (size_t i = 0; i < n; ++i) {
            const SavedInstance& s = v[i];
            payload.u32(s.map);
            payload.u32((uint32_t)(s.resetAt & 0xFFFFFFFF)); payload.u32((uint32_t)((uint64_t)s.resetAt >> 32));
            payload.u32((uint32_t)(s.softAt & 0xFFFFFFFF)); payload.u32((uint32_t)((uint64_t)s.softAt >> 32));
            const size_t nd = std::min(s.done.size(), kMaxInstList);
            payload.u16((uint16_t)nd);
            for (size_t k = 0; k < nd; ++k) payload.u32(s.done[k]);
            const size_t ndat = std::min(s.data.size(), kMaxInstList);
            payload.u16((uint16_t)ndat);
            for (size_t k = 0; k < ndat; ++k) { payload.u32(s.data[k].first); payload.u32(s.data[k].second); }
            const size_t ne = std::min(s.goEntry.size(), kMaxInstList);
            payload.u16((uint16_t)ne);
            for (size_t k = 0; k < ne; ++k) { payload.u32(s.goEntry[k].first); payload.u8(s.goEntry[k].second); }
            const size_t ns = std::min(s.goSpawn.size(), kMaxInstList);
            payload.u16((uint16_t)ns);
            for (size_t k = 0; k < ns; ++k) { payload.u32(s.goSpawn[k].first); payload.u8(s.goSpawn[k].second); }
            const size_t nr = std::min(s.respawn.size(), kMaxInstRespawn);
            payload.u16((uint16_t)nr);
            for (size_t k = 0; k < nr; ++k) { payload.u32(s.respawn[k].first); payload.u32(s.respawn[k].second); }
        }
    }
    file.u32(kMagic);
    file.u16(kSaveVersion);
    file.u16(0);
    file.u32((uint32_t)payload.b.size());
    file.raw(payload.b);
    file.u32(fnv(payload.b.data(), payload.b.size()));
}

namespace {
// Tier0 G03 (S2-O14): never write a save the reader would refuse for size. Past the shared
// cap, shed only what is re-derivable or already spent - duplicate wardrobe entries, then
// read letters carrying no item, money or COD, then any such letter - and if it still does
// not fit, fail without touching the save on disk (the caller surfaces the error).
bool buildSaveFileChecked(const OfflineSaveData& d, Writer& file, std::string& err) {
    buildSaveFile(d, file);
    if (file.b.size() <= kMaxSaveBytes) { err.clear(); return true; }
    auto trimmed = std::make_unique<OfflineSaveData>(d);   // (140 KB: heap, not the Vita stack)
    for (auto& wd : trimmed->rosterWardrobe) {
        std::vector<uint32_t> uniq;
        std::unordered_set<uint32_t> seen;
        for (uint32_t e : wd) if (seen.insert(e).second) uniq.push_back(e);
        wd = std::move(uniq);
    }
    for (int pass = 0; pass < 2; ++pass) {
        for (auto& box : trimmed->rosterMail)
            box.erase(std::remove_if(box.begin(), box.end(), [&](const OfflineSaveData::Letter& m) {
                          return !m.item && !m.money && !m.cod && (pass == 1 || (m.flags & 1));
                      }), box.end());
        file.b.clear();
        buildSaveFile(*trimmed, file);
        if (file.b.size() <= kMaxSaveBytes) { err.clear(); return true; }
    }
    file.b.clear();
    err = "the offline save is too large to write safely; the previous save was left untouched";
    return false;
}

// The file work (the temp file, the journal, the renames): 50-200 ms on the SD card - it stalled the frame every 20 s.
bool writeSaveFile(const std::string& finalPath, const Bytes& bytes, std::string& err) {
    Writer file;
    file.b = bytes;
    const std::string tmp = finalPath + ".tmp";
    const std::string bak = finalPath + ".bak";
    FILE* f = fopen(tmp.c_str(), "wb");
    if (!f) { err = "cannot write " + tmp; return false; }
    setvbuf(f, nullptr, _IOFBF, 16 * 1024);
    const size_t wrote = fwrite(file.b.data(), 1, file.b.size(), f);
    const int flushed = fflush(f);
    const int closed = fclose(f);
    if (wrote != file.b.size() || flushed != 0 || closed != 0) {
        remove(tmp.c_str());
        err = "the save could not be written (SD card full or removed?)";
        return false;
    }
    // Journal with depth (S3-A15/S4-C18): three generations rotate
    // (.bak -> .bak2 -> .bak3) before the new file moves into place, so a
    // damaged state autosaved twice still leaves an older good copy to roll
    // back to. Power dying mid-rotation leaves the newest complete save in
    // .tmp and the previous ones in the generations; loadOffline tries them
    // newest first. The pre-session snapshot (.session-bak) is not rotated.
    const std::string bak2 = finalPath + ".bak2";
    const std::string bak3 = finalPath + ".bak3";
    remove(bak3.c_str());
    rename(bak2.c_str(), bak3.c_str());   // each fails harmlessly when that generation is absent
    rename(bak.c_str(), bak2.c_str());
    rename(finalPath.c_str(), bak.c_str());
    if (rename(tmp.c_str(), finalPath.c_str()) != 0) {
        // The final rename failed: restore the backup so the next launch still has a save.
        rename(bak.c_str(), finalPath.c_str());
        remove(tmp.c_str());
        err = "the save could not be moved into place";
        return false;
    }
    err.clear();
    return true;
}

// The autosave's writer: one thread, the newest save wins (an older one still waiting is replaced).
// pthread objects set up outright, never std::mutex / std::condition_variable: on the Vita libstdc++ takes the program for
// single-threaded, so std::mutex is never locked and a condition_variable wait crashes. That is what the background writer
// stood on when it broke the heap at the first autosave (b624-b654); c.f. LightLock in ctru_common.cpp.
struct AsyncSave {
    pthread_mutex_t m;
    pthread_cond_t cv;
    std::string path;
    Bytes bytes;
    bool pending = false, busy = false, started = false, failed = false;
    std::string error;
    AsyncSave() { pthread_mutex_init(&m, nullptr); pthread_cond_init(&cv, nullptr); }
};
AsyncSave& asyncSave() { static AsyncSave* a = new AsyncSave; return *a; }   // (never destroyed: the thread may outlive the statics)
struct AsyncLock {
    pthread_mutex_t& m;
    explicit AsyncLock(pthread_mutex_t& mm) : m(mm) { pthread_mutex_lock(&m); }
    ~AsyncLock() { pthread_mutex_unlock(&m); }
};

void* asyncSaveThread(void*) {
    AsyncSave& a = asyncSave();
    for (;;) {
        std::string path, err;
        Bytes bytes;
        {
            AsyncLock g(a.m);
            while (!a.pending) pthread_cond_wait(&a.cv, &a.m);
            path = a.path;
            bytes.swap(a.bytes);
            a.pending = false;
            a.busy = true;
        }
        const bool ok = writeSaveFile(path, bytes, err);
        {
            AsyncLock g(a.m);
            a.busy = false;
            if (!ok) { a.failed = true; a.error = err; }
        }
        pthread_cond_broadcast(&a.cv);
    }
    return nullptr;
}
}  // namespace

void saveOfflineFlush() {
    AsyncSave& a = asyncSave();
    AsyncLock g(a.m);
    while (a.pending || a.busy) pthread_cond_wait(&a.cv, &a.m);
}

bool saveOffline(const char* path, const OfflineSaveData& d, std::string& err) {
    if (!validSaveCoords(d)) { err = "refusing to save an invalid position"; return false; }   // .bak stays the last good save
    saveOfflineFlush();   // (an autosave still being written must not land after this one)
    Writer file;
    if (!buildSaveFileChecked(d, file, err)) return false;
    return writeSaveFile(path, file.b, err);
}

bool saveOfflineAsync(const char* path, const OfflineSaveData& d, std::string& err) {
    if (!validSaveCoords(d)) { err = "refusing to save an invalid position"; return false; }
    AsyncSave& a = asyncSave();
    Writer file;
    if (!buildSaveFileChecked(d, file, err)) return false;
    {
        AsyncLock g(a.m);
        const bool hadFailed = a.failed;
        if (hadFailed) { err = a.error; a.failed = false; }
        a.path = path;
        a.bytes.swap(file.b);
        a.pending = true;
        if (!a.started) {
            // The Vita: through the project's threadCreate like every other worker (streamer, log writer, pose thread) - it pins the
            // thread to the cores and priority the game was arranged around. A bare pthread_create left it unpinned beside the main
            // thread, and the game crashed at the first autosave (20 s in) in malloc, with the heap damaged. If it cannot start,
            // the save is written here.
#if defined(__vita__)
            const int e = threadCreate([](void*) { asyncSaveThread(nullptr); }, nullptr, 256u << 10, 0x30 + 4, 1, true) ? 0 : 1;
#else
            pthread_attr_t at;
            pthread_attr_init(&at);
            pthread_attr_setstacksize(&at, 256u << 10);
            pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED);
            pthread_t th;
            const int e = pthread_create(&th, &at, asyncSaveThread, nullptr);
            pthread_attr_destroy(&at);
#endif
            if (e) {
                std::string path2 = a.path;
                Bytes b2;
                b2.swap(a.bytes);
                a.pending = false;   // (no writer thread: nothing else touches this state)
                std::string werr;
                const bool ok = writeSaveFile(path2, b2, werr);
                if (!ok) err = werr;
                return ok;
            }
            a.started = true;
        }
        if (hadFailed) { pthread_cond_broadcast(&a.cv); return false; }   // (the one before failed: said once; this one is queued all the same)
    }
    pthread_cond_broadcast(&a.cv);
    err.clear();
    return true;
}


namespace {
// Tier0 G03 (S3-B09): stored items always end up in a real, unique slot. Entries with no
// item or no count are dropped; a duplicate or out-of-range slot is moved to the first
// free one. Which slots truly exist (worn/bank bag sizes, keyring) is the world's check
// on entry (normalizeBags/normalizeBank); this is the structural repair for every roster
// character, companion included, so nothing is stranded by the save itself.
void repairStoredSlots(CharacterProfile& pr) {
    auto repair = [](auto& items, uint8_t& count, int maxSlots) {
        int kept = 0;
        bool taken[256] = {};
        for (int i = 0; i < count && i < maxSlots; ++i) {
            BagItem item = items[(size_t)i];
            if (!item.entry || !item.count) continue;
            if (item.slot >= maxSlots || taken[item.slot]) {
                int free = -1;
                for (int v = 0; v < maxSlots; ++v) if (!taken[v]) { free = v; break; }
                if (free < 0) continue;   // more items than slots: cannot happen at these caps
                item.slot = (uint8_t)free;
            }
            taken[item.slot] = true;
            items[(size_t)kept++] = item;
        }
        for (int i = kept; i < maxSlots; ++i) items[(size_t)i] = BagItem();
        count = (uint8_t)kept;
    };
    repair(pr.bag, pr.bagCount, kMaxBag);
    repair(pr.bank, pr.bankCount, kMaxBank);
}

// Tier0 G03 (S3-B06, S2-O01): a roster with holes (rosterCount 0, or slot 0 unused while
// later slots hold characters) keeps every used character: slots are compacted, every
// per-slot array moves with its character, and the slot references in mail (senderSlot)
// and auctions (owner/bidder, 1 + slot) are remapped to the same character. A reference
// to a slot nobody occupies is neutralised (a creature letter; the auction bot / no
// bidder) instead of attaching to whoever lands in that slot next.
void repairRoster(OfflineSaveData& d) {
    int map[4] = {-1, -1, -1, -1};
    int used = 0;
    for (int i = 0; i < 4; ++i) if (d.roster[(size_t)i].used) map[i] = used++;
    const bool compact = used != d.rosterCount ||
        (used > 0 && (map[0] != 0 || map[used - 1] != used - 1));
    if (compact) {
        auto moveSlots = [&](auto& arr) {
            std::decay_t<decltype(arr)> next{};
            for (int i = 0; i < 4; ++i) if (map[i] >= 0) next[(size_t)map[i]] = std::move(arr[(size_t)i]);
            arr = std::move(next);
        };
        moveSlots(d.roster); moveSlots(d.rosterQuests); moveSlots(d.rosterDone);
        moveSlots(d.rosterBook); moveSlots(d.rosterBar); moveSlots(d.rosterSkills);
        moveSlots(d.rosterTalentResets); moveSlots(d.rosterTalentResetDay);
        moveSlots(d.rosterTaxi); moveSlots(d.rosterBind); moveSlots(d.rosterMark);
        moveSlots(d.rosterBots); moveSlots(d.rosterBotGiven);
        moveSlots(d.rosterWardrobe); moveSlots(d.rosterOutfits); moveSlots(d.rosterOutfitUsed);
        moveSlots(d.rosterCinematicSeen); moveSlots(d.rosterRep); moveSlots(d.rosterRepSet);
        moveSlots(d.rosterMail); moveSlots(d.rosterLocks); moveSlots(d.rosterInst); moveSlots(d.rosterFlight);
        moveSlots(d.rosterAuras); moveSlots(d.rosterCooldowns);
        d.rosterCount = (uint8_t)used;
        d.active = (d.active < 4 && map[d.active] >= 0) ? (uint8_t)map[d.active] : 0;
    }
    for (auto& box : d.rosterMail) for (auto& m : box) {
        if (m.type != 0) continue;
        if (m.senderSlot < 4 && map[m.senderSlot] >= 0) m.senderSlot = (uint8_t)map[m.senderSlot];
        else { m.type = 3; m.senderSlot = 0; m.senderEntry = 0; }
    }
    for (auto& a : d.auctions) {
        if (a.owner >= 1 && a.owner <= 4) a.owner = map[a.owner - 1] >= 0 ? (uint8_t)(1 + map[a.owner - 1]) : 0;
        else if (a.owner > 4) a.owner = 0;
        if (a.bidder >= 1 && a.bidder <= 4) a.bidder = map[a.bidder - 1] >= 0 ? (uint8_t)(1 + map[a.bidder - 1]) : 0;
        else if (a.bidder > 4 && a.bidder != 0xFF) a.bidder = 0;
    }
    if (compact && used > 0) {
        d.player = d.roster[d.active];
        d.bots = d.rosterBots[d.active];
        d.botGiven = d.rosterBotGiven[d.active];
    }
}

// Tier0 G02 remainder (S3-B05): roster names come back usable and unique. The
// character screen, mail and re-import all key on the name, so a hand-edited or
// damaged save with two characters called the same (or a name with controls in
// it, or none) is repaired plainly: controls/spaces dropped, length capped as
// creation caps it, an empty name becomes "Hero", and a later duplicate gets a
// number ("Same", "Same2") instead of shadowing the first.
void repairRosterNames(OfflineSaveData& d) {
    auto lower = [](std::string s) {
        for (char& c : s) if (c >= 'A' && c <= 'Z') c = (char)(c - 'A' + 'a');
        return s;
    };
    std::vector<std::string> taken;
    for (auto& pr : d.roster) {
        if (!pr.used) continue;
        std::string name;
        for (unsigned char c : pr.name)
            if (c > 0x20 && c != 0x7F) name += (char)c;
        if (name.size() > 12) name.resize(12);
        if (name.size() < 2) name = "Hero";
        std::string candidate = name;
        for (int n = 2; std::find(taken.begin(), taken.end(), lower(candidate)) != taken.end(); ++n) {
            const std::string suffix = std::to_string(n);
            candidate = name.substr(0, 12 - suffix.size()) + suffix;
        }
        pr.name = candidate;
        taken.push_back(lower(candidate));
    }
    if (d.active < 4 && d.roster[d.active].used) d.player.name = d.roster[d.active].name;
}

bool loadFile(const char* path, OfflineSaveData& out, std::string& err,
              OfflineOpenFailure* failure = nullptr) {
    // A6-18: say WHY, not just that it failed. Absent is its own answer (the
    // caller tries the next copy); present-but-unopenable/unreadable right now
    // is Unavailable (card hiccup: leave everything alone and retry); a header
    // from a newer build is NewerVersion however the rest looks; the rest is
    // genuinely Unreadable.
    if (failure) *failure = OfflineOpenFailure::Unreadable;   // every later malformed return
    auto fail = [&](OfflineOpenFailure cause, const std::string& why) {
        if (failure) *failure = cause;
        err = why;
        return false;
    };
    struct stat st {};
    const bool present = stat(path, &st) == 0;
    if (present && S_ISDIR(st.st_mode))
        return fail(OfflineOpenFailure::Unavailable, "the save path is a folder, not a file");
    FILE* f = fopen(path, "rb");
    if (!f)
        return fail(present ? OfflineOpenFailure::Unavailable : OfflineOpenFailure::None,
                    present ? "the save file cannot be opened right now" : "no save file");
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return fail(OfflineOpenFailure::Unavailable, "seek failed"); }
    const long len = ftell(f);
    if (len < 0) { fclose(f); return fail(OfflineOpenFailure::Unavailable, "seek failed"); }
    if (len < 16) { fclose(f); return fail(OfflineOpenFailure::Unreadable, "save is too small to be a save"); }
    // The header alone decides "newer build", even past this build's size cap:
    // a bigger save from a newer version must not be quarantined as corrupt.
    uint8_t head[16] = {};
    rewind(f);
    if (fread(head, 1, sizeof head, f) != sizeof head) {
        const bool ioErr = ferror(f) != 0;
        fclose(f);
        return fail(ioErr ? OfflineOpenFailure::Unavailable : OfflineOpenFailure::Unreadable, "short read");
    }
    Reader hr(head, sizeof head);
    if (hr.u32() != kMagic) { fclose(f); return fail(OfflineOpenFailure::Unreadable, "not a WoW3DS save"); }
    const uint16_t ver = hr.u16();
    if (ver > kSaveVersion) {
        fclose(f);
        return fail(OfflineOpenFailure::NewerVersion,
                    "the save was made by a newer version of the game (save version " +
                        std::to_string(ver) + ", this build reads up to " +
                        std::to_string(kSaveVersion) + ")");
    }
    if (ver < 1) { fclose(f); return fail(OfflineOpenFailure::Unreadable, "unsupported save version 0"); }
    if ((unsigned long)len > kMaxSaveBytes) {
        fclose(f);
        return fail(OfflineOpenFailure::Unreadable, "save is larger than this build can read");
    }
    Bytes buf((size_t)len);
    rewind(f);
    const size_t got = fread(buf.data(), 1, buf.size(), f);
    const bool ioErr = got != buf.size() && ferror(f) != 0;
    fclose(f);
    if (got != buf.size())
        return fail(ioErr ? OfflineOpenFailure::Unavailable : OfflineOpenFailure::Unreadable, "short read");
    Reader r(buf);
    r.u32();   // magic, checked above
    r.u16();   // version, checked above
    r.u16();
    const uint32_t payloadLen = r.u32();
    if (r.bad || payloadLen > r.left() || payloadLen + 4 != r.left())
        return fail(OfflineOpenFailure::Unreadable, "truncated save");
    const uint8_t* payload = buf.data() + r.pos;
    const uint32_t want = [&] { Reader c(buf, r.pos + payloadLen); return c.u32(); }();
    if (fnv(payload, payloadLen) != want)
        return fail(OfflineOpenFailure::Unreadable, "save checksum mismatch");
    Reader p(payload, payloadLen);
    auto dHeap = std::make_unique<OfflineSaveData>();   // (140 KB: not on the Vita's 256 KB main stack, with open() above it)
    OfflineSaveData& d = *dHeap;
    // Tier0 G03: letters/auctions an older uncapped writer wrote past the shared caps are
    // parsed and discarded; the per-letter/per-auction sections later in the file still
    // carry entries for them, so remember how many to skip there (mail: the oldest, a
    // prefix; auctions: the excess tail).
    uint32_t mailSkip[4] = {0, 0, 0, 0};
    uint32_t auctionSkip = 0;
    d.version = ver;
    (void)p.u32();   // payload format version (the file header already carries it)
    d.seed = p.u32();
    d.playTimeSec = p.u32();
    d.rosterCount = p.u8();
    if (d.rosterCount > 4) { err = "malformed character roster"; return false; }
    for (CharacterProfile& c : d.roster)
        if (!getProfile(p, c)) { err = "malformed character profile"; return false; }
    d.active = p.u8();
    if (d.active >= 4) d.active = 0;
    if (d.rosterCount && d.roster[d.active].used) d.player = d.roster[d.active];
    for (CharacterProfile& b : d.bots)
        if (!getProfile(p, b)) { err = "malformed companion profile"; return false; }
    d.commands.tank = p.u8();
    d.commands.healer = p.u8();
    d.commands.dps1 = p.u8();
    d.commands.dps2 = p.u8();
    d.commands.formation = p.u8();
    p.u8();
    const uint16_t qn = p.u16();
    for (uint16_t i = 0; i < qn && !p.bad; ++i) {
        QuestLogEntry q;
        q.id = p.u32();
        for (uint16_t& k : q.kills) k = p.u16();
        for (uint16_t& k : q.items) k = p.u16();
        q.complete = p.u8() != 0;
        if (i < 64) d.quests.push_back(q);
    }
    if (ver >= 2) {
        for (int c = 0; c < 4 && !p.bad; ++c) {
            const uint16_t n = p.u16();
            for (uint16_t i = 0; i < n && !p.bad; ++i) {
                QuestLogEntry q;
                q.id = p.u32();
                for (uint16_t& k : q.kills) k = p.u16();
                for (uint16_t& k : q.items) k = p.u16();
                q.complete = p.u8() != 0;
                if (i < 64) d.rosterQuests[(size_t)c].push_back(q);
            }
            const uint16_t nd = p.u16();
            for (uint16_t i = 0; i < nd && !p.bad; ++i) { const uint32_t id = p.u32(); if (i < 16000) d.rosterDone[(size_t)c].push_back(id); }
        }
    } else {
        d.rosterQuests[d.active] = d.quests;   // version 1: the one log was the active character's
    }
    if (ver >= 3) {
        for (int c = 0; c < 4 && !p.bad; ++c) {
            const uint16_t nb = p.u16();
            for (uint16_t i = 0; i < nb && !p.bad; ++i) { const uint32_t s = p.u32(); if (i < 4000) d.rosterBook[(size_t)c].push_back(s); }
            const uint8_t na = p.u8();
            for (uint8_t i = 0; i < na && !p.bad; ++i) { const uint32_t s = p.u32(); if (i < 120) d.rosterBar[(size_t)c].push_back(s); }
        }
    }
    if (ver >= 4) {
        for (int c = 0; c < 4 && !p.bad; ++c) {
            const uint16_t ns = p.u16();
            for (uint16_t i = 0; i < ns && !p.bad; ++i) { const uint32_t s = p.u32(); if (i < 1000) d.rosterSkills[(size_t)c].push_back(s); }
            d.rosterTalentResets[(size_t)c] = p.u8();
            d.rosterTalentResetDay[(size_t)c] = p.u32();
        }
    }
    if (ver >= 5) {
        for (int c = 0; c < 4 && !p.bad; ++c) {
            for (uint32_t& m : d.rosterTaxi[(size_t)c]) m = p.u32();
            auto& b = d.rosterBind[(size_t)c];
            b.map = p.u32(); b.zone = p.u32(); b.x = p.f32(); b.y = p.f32(); b.z = p.f32();
            if (b.map != 0xFFFFFFFFu && !validPosition(b.x, b.y, b.z)) b = OfflineSaveData::Bind();   // a poisoned bind is dropped, not played
        }
    }
    if (ver >= 6) {
        for (int c = 0; c < 4 && !p.bad; ++c) {
            d.rosterRepSet[(size_t)c] = p.u8() != 0;
            for (auto& r : d.rosterRep[(size_t)c]) { r.standing = (int32_t)p.u32(); r.flags = p.u8(); }
        }
        d.nextMailId = p.u32();
        for (int c = 0; c < 4 && !p.bad; ++c) {
            const uint32_t n = p.u32();
            mailSkip[c] = n > kMaxLettersPerBox ? n - (uint32_t)kMaxLettersPerBox : 0;
            for (uint32_t i = 0; i < n && !p.bad; ++i) {
                OfflineSaveData::Letter m;
                m.id = p.u32(); m.type = p.u8(); m.senderSlot = p.u8(); m.senderEntry = p.u32();
                m.subject = p.cstr(); m.body = p.cstr();
                m.item = p.u32(); m.itemCount = p.u32(); m.money = p.u32(); m.cod = p.u32(); m.flags = p.u32();
                m.deliverAt = p.u32(); m.expireAt = p.u32();
                if (i >= mailSkip[c]) d.rosterMail[(size_t)c].push_back(m);
            }
        }
    }
    if (ver >= 7) {
        for (int c = 0; c < 4 && !p.bad; ++c) {
            const uint32_t n = p.u32();
            for (uint32_t i = 0; i < n && !p.bad; ++i) {
                const uint32_t id = p.u32();
                for (auto& q : d.rosterQuests[(size_t)c]) if (q.id == id) q.explored = true;
            }
        }
    }
    if (ver >= 8) {
        for (int c = 0; c < 4 && !p.bad; ++c) {
            CharacterProfile& pr = d.roster[(size_t)c];
            for (uint16_t& l : pr.durLost) l = p.u16();
            for (int i = 0; i < 20; ++i) pr.bag[i].durLost = p.u16();
            for (uint32_t i = 0; i < mailSkip[c] && !p.bad; ++i) (void)p.u16();
            for (auto& m : d.rosterMail[(size_t)c]) m.itemDurLost = p.u16();
        }
    }
    if (ver >= 9)
        for (uint32_t& g : d.botGiven) g = p.u32();
    if (ver >= 10)
        for (int c = 0; c < 4 && !p.bad; ++c) {
            CharacterProfile& pr = d.roster[(size_t)c];
            pr.petEntry = p.u32(); pr.petLevel = p.u32(); pr.petName = p.cstr();
            pr.petHpPct = p.u8(); pr.petDead = p.u8() != 0; pr.petDemon = p.u32(); pr.petXp = p.u32();
        }
    if (ver >= 11)
        for (int c = 0; c < 4 && !p.bad; ++c) {
            CharacterProfile& pr = d.roster[(size_t)c];
            pr.ghost = p.u8() != 0; pr.corpseMap = p.u32(); pr.corpseX = p.f32(); pr.corpseY = p.f32(); pr.corpseZ = p.f32();
            if (pr.ghost && !validPosition(pr.corpseX, pr.corpseY, pr.corpseZ)) pr.ghost = false;   // alive at the profile pose beats a NaN corpse
        }
    if (ver >= 12)
        for (int c = 0; c < 4 && !p.bad; ++c) {
            CharacterProfile& pr = d.roster[(size_t)c];
            for (uint32_t& v : pr.explored) v = p.u32();
            pr.restBonus = p.f32(); pr.restType = p.u8();
            if (!std::isfinite(pr.restBonus) || pr.restBonus < 0.0f) pr.restBonus = 0.0f;
            if (pr.restBonus > 500000.0f) pr.restBonus = 500000.0f;
            const uint32_t lo = p.u32(), hi = p.u32();
            pr.logoutTime = (int64_t)(((uint64_t)hi << 32) | lo);
        }
    if (ver >= 13)
        for (int c = 0; c < 4 && !p.bad; ++c) {
            const uint32_t n = p.u32();
            for (uint32_t i = 0; i < n && !p.bad; ++i) {
                const uint32_t id = p.u32();
                for (auto& q : d.rosterQuests[(size_t)c]) if (q.id == id) q.failed = true;
            }
        }
    if (ver >= 14)
        for (int c = 0; c < 4 && !p.bad; ++c)
            for (int i = 0; i < 20; ++i) d.roster[(size_t)c].bag[i].flags = p.u8();
    if (ver >= 15)
        for (int c = 0; c < 4 && !p.bad; ++c) {
            CharacterProfile& pr = d.roster[(size_t)c];
            auto get = [&](ItemEnchants& e) { e.perm = p.u32(); e.temp = p.u32(); e.tempMs = p.u32(); e.charges = p.u16(); if (ver >= 24) e.prop = p.u32(); };
            for (ItemEnchants& e : pr.equipEnch) get(e);
            for (int i = 0; i < 20; ++i) get(pr.bag[i].ench);
        }
    if (ver >= 16)
        for (int c = 0; c < 4 && !p.bad; ++c) {
            CharacterProfile& pr = d.roster[(size_t)c];
            pr.petHappiness = p.u32(); pr.petLoyalty = p.u8(); pr.petLoyaltyPts = (int32_t)p.u32(); pr.stableSlots = p.u8();
            for (auto& s : pr.stabled) {
                s.entry = p.u32(); s.level = p.u32(); s.xp = p.u32(); s.happiness = p.u32(); s.loyalty = p.u8();
                s.hpPct = p.u8(); s.loyaltyPts = (int32_t)p.u32(); s.name = p.cstr();
            }
        }
    if (ver >= 17) {
        for (int c = 0; c < 4 && !p.bad; ++c) {
            CharacterProfile& pr = d.roster[(size_t)c];
            const uint8_t bankN = p.u8();
            pr.bankCount = std::min<uint8_t>(bankN, 24);
            for (int i = 0; i < bankN && !p.bad; ++i) {
                BagItem item;
                item.entry = p.u32(); item.count = p.u16(); item.durLost = p.u16(); item.flags = p.u8();
                item.ench.perm = p.u32(); item.ench.temp = p.u32(); item.ench.tempMs = p.u32(); item.ench.charges = p.u16(); if (ver >= 24) item.ench.prop = p.u32();
                item.slot = (uint8_t)i;
                if (i < pr.bankCount) pr.bank[(size_t)i] = item;
            }
            const uint32_t n = p.u32();
            for (uint32_t i = 0; i < n && !p.bad; ++i) {
                const uint32_t id = p.u32(), t = p.u32();
                if (i < kMaxMailTemplates)
                    for (auto& m : d.rosterMail[(size_t)c]) if (m.id == id) m.mailTemplate = t;
            }
        }
        d.nextAuctionId = p.u32();
        const uint32_t na = p.u32();
        auctionSkip = na > kMaxAuctions ? na - (uint32_t)kMaxAuctions : 0;
        for (uint32_t i = 0; i < na && !p.bad; ++i) {
            OfflineSaveData::Auction a;
            a.id = p.u32(); a.house = p.u8(); a.item = p.u32(); a.count = p.u32(); a.startBid = p.u32(); a.bid = p.u32();
            a.buyout = p.u32(); a.deposit = p.u32(); a.expireAt = p.u32(); a.owner = p.u8(); a.bidder = p.u8(); a.durLost = p.u16();
            if (!p.bad && i < kMaxAuctions) d.auctions.push_back(a);
        }
    }
    if (ver >= 18) {
        for (int c = 0; c < 4 && !p.bad; ++c) {
            CharacterProfile& pr = d.roster[(size_t)c];
            auto get = [&](bool& trained, std::vector<uint32_t>& taught, int32_t& used) {
                trained = p.u8() != 0; used = (int32_t)p.u32();
                const uint8_t n = p.u8();
                taught.clear();
                for (uint8_t i = 0; i < n && !p.bad; ++i) { const uint32_t s = p.u32(); if (i < 32) taught.push_back(s); }
            };
            get(pr.petTrained, pr.petTaught, pr.petTpUsed);
            for (auto& st : pr.stabled) get(st.trained, st.taught, st.tpUsed);
        }
        for (int c = 0; c < 4 && !p.bad; ++c) {
            const uint32_t n = p.u32();
            for (uint32_t i = 0; i < n && !p.bad; ++i) {
                OfflineSaveData::RaidLock l;
                l.map = p.u32();
                const uint32_t lo = p.u32(), hi = p.u32();
                l.resetAt = (int64_t)(((uint64_t)hi << 32) | lo);
                const uint32_t nd = p.u32();
                for (uint32_t k = 0; k < nd && !p.bad; ++k) { const uint32_t x = p.u32(); if (k < kMaxDeadPerLock) l.dead.push_back(x); }
                if (!p.bad && i < kMaxLocksPerChar) d.rosterLocks[(size_t)c].push_back(l);
            }
        }
    }
    if (ver >= 19)
        for (int c = 0; c < 4 && !p.bad; ++c) {
            const uint8_t n = p.u8();
            for (uint8_t i = 0; i < n && !p.bad; ++i) { const uint32_t s = p.u32(); if (i < 64) d.rosterFlight[(size_t)c].push_back(s); }
        }
    if (ver >= 21)
        for (int c = 0; c < 4 && !p.bad; ++c) {
            CharacterProfile& pr = d.roster[(size_t)c];
            for (uint32_t& b : pr.wornBag) b = p.u32();
            const uint16_t n = p.u16();
            for (int i = 0; i < kMaxBag; ++i) pr.bag[i] = BagItem();
            pr.bagCount = (uint8_t)std::min<uint16_t>(n, (uint16_t)kMaxBag);
            for (uint16_t i = 0; i < n && !p.bad; ++i) {
                BagItem item;
                item.entry = p.u32(); item.count = p.u16(); item.slot = p.u8(); item.durLost = p.u16(); item.flags = p.u8();
                item.ench.perm = p.u32(); item.ench.temp = p.u32(); item.ench.tempMs = p.u32(); item.ench.charges = p.u16(); if (ver >= 24) item.ench.prop = p.u32();
                if (i < pr.bagCount) pr.bag[i] = item;
            }
        }
    if (ver >= 22)
        for (int c = 0; c < 4 && !p.bad; ++c) {
            CharacterProfile& pr = d.roster[(size_t)c];
            for (uint32_t& b : pr.bankBag) b = p.u32();
            pr.bankBagsBought = std::min<uint8_t>(p.u8(), (uint8_t)kBankBags);
            const uint16_t n = p.u16();
            for (int i = 0; i < kMaxBank; ++i) pr.bank[(size_t)i] = BagItem();
            pr.bankCount = (uint8_t)std::min<uint16_t>(n, (uint16_t)kMaxBank);
            for (uint16_t i = 0; i < n && !p.bad; ++i) {
                BagItem item;
                item.entry = p.u32(); item.count = p.u16(); item.slot = p.u8(); item.durLost = p.u16(); item.flags = p.u8();
                item.ench.perm = p.u32(); item.ench.temp = p.u32(); item.ench.tempMs = p.u32(); item.ench.charges = p.u16(); if (ver >= 24) item.ench.prop = p.u32();
                if (i < pr.bankCount) pr.bank[i] = item;
            }
        }
    if (ver >= 23)
        for (int c = 0; c < 4 && !p.bad; ++c) {
            const uint16_t na = p.u16();
            for (uint16_t i = 0; i < na && !p.bad; ++i) {
                SavedAura a;
                a.spell = p.u32(); const uint32_t lo = p.u32(), hi = p.u32(); a.caster = ((uint64_t)hi << 32) | lo;
                a.stacks = p.u8(); a.effMask = p.u8(); a.charges = p.u16(); a.leftMs = p.u32(); a.maxMs = p.u32();
                for (int k = 0; k < 3; ++k) a.amount[k] = (int32_t)p.u32();
                a.hasAmount = p.u8() != 0;
                if (!p.bad && i < 64) d.rosterAuras[(size_t)c].push_back(a);
            }
            const uint16_t nc = p.u16();
            for (uint16_t i = 0; i < nc && !p.bad; ++i) {
                SavedCooldown cd;
                cd.id = p.u32(); cd.category = p.u8(); cd.endUnix = p.u32();
                if (!p.bad && i < 2000) d.rosterCooldowns[(size_t)c].push_back(cd);
            }
        }
    if (ver >= 25)
        for (int c = 0; c < 4 && !p.bad; ++c) {
            auto& m = d.rosterMark[(size_t)c];
            m.map = p.u32(); m.zone = p.u32(); m.x = p.f32(); m.y = p.f32(); m.z = p.f32();
            if (m.map != 0xFFFFFFFFu && !validPosition(m.x, m.y, m.z)) m = OfflineSaveData::Bind();
        }
    if (ver >= 26)
        for (int c = 0; c < 4 && !p.bad; ++c) d.rosterCinematicSeen[(size_t)c] = p.u8() != 0;
    else
        d.rosterCinematicSeen.fill(true);   // an older save: these characters exist already, so their intro has played
    if (ver >= 27) {
        for (int c = 0; c < 4 && !p.bad; ++c) {
            for (CharacterProfile& b : d.rosterBots[(size_t)c])
                if (!getProfile(p, b)) { err = "malformed companion profile"; return false; }
            for (uint32_t& g : d.rosterBotGiven[(size_t)c]) g = p.u32();
        }
        if (ver >= 28) {
            auto getLook = [&](CharacterProfile& pr) {
                pr.equipmentLockMask = p.u32();
                pr.appearanceActive = p.u8() != 0;
                for (uint32_t& e : pr.appearanceEquipment) e = p.u32();
            };
            for (int c = 0; c < 4 && !p.bad; ++c) {
                const uint32_t n = p.u32();
                d.rosterWardrobe[(size_t)c].resize(std::min<size_t>(n, kMaxWardrobePerChar));
                for (uint32_t i = 0; i < n && !p.bad; ++i) { const uint32_t e = p.u32(); if (i < kMaxWardrobePerChar) d.rosterWardrobe[(size_t)c][i] = e; }
                d.rosterOutfitUsed[(size_t)c] = p.u16();
                for (auto& o : d.rosterOutfits[(size_t)c]) for (uint32_t& e : o) e = p.u32();
                getLook(d.roster[(size_t)c]);
                for (CharacterProfile& b : d.rosterBots[(size_t)c]) getLook(b);
            }
            if (ver >= 29) {
                auto getGear = [&](CharacterProfile& pr) {
                    pr.autoGear = p.u8() != 0;
                    pr.equipInit = p.u8() != 0;
                    pr.recruitType = p.u8();
                    pr.partyMode = p.u8();
                    pr.recruitEquipMask = p.u32();
                    pr.heirloomEquipMask = p.u32();
                    pr.bagEntry = p.u32();
                    const uint8_t n = p.u8();
                    pr.heirloomReserve.resize(std::min<uint8_t>(n, 19));
                    for (uint8_t i = 0; i < n && !p.bad; ++i) { const uint32_t e = p.u32(); if (i < 19) pr.heirloomReserve[i] = e; }
                };
                for (int c = 0; c < 4 && !p.bad; ++c) {
                    getGear(d.roster[(size_t)c]);
                    for (CharacterProfile& b : d.rosterBots[(size_t)c]) getGear(b);
                }
            }
            if (d.rosterCount && d.roster[d.active].used) d.player = d.roster[d.active];
        }
        if (ver >= 30) {
            auto getEnchant = [&](ItemEnchants& e) {
                e.perm = p.u32(); e.temp = p.u32(); e.tempMs = p.u32(); e.charges = p.u16(); e.prop = p.u32();
            };
            for (auto& set : d.rosterBots) for (CharacterProfile& b : set) {
                for (size_t i = 0; i < b.equipment.size(); ++i) { b.durLost[i] = p.u16(); getEnchant(b.equipEnch[i]); }
                for (uint8_t i = 0; i < b.bagCount && !p.bad; ++i) {
                    b.bag[i].durLost = p.u16(); b.bag[i].flags = p.u8(); getEnchant(b.bag[i].ench);
                }
            }
        }
        if (d.active < 4) { d.bots = d.rosterBots[d.active]; d.botGiven = d.rosterBotGiven[d.active]; }
    } else if (d.active < 4) {   // an older save kept one set for the whole save: the character last played keeps it
        d.rosterBots[d.active] = d.bots;
        d.rosterBotGiven[d.active] = d.botGiven;
    }
    if (ver >= 31) for (int c = 0; c < 4 && !p.bad; ++c) {
        auto skipEnchant = [&] { (void)p.u8(); (void)p.u32(); (void)p.u32(); (void)p.u32(); (void)p.u16(); (void)p.u32(); };
        for (uint32_t i = 0; i < mailSkip[c] && !p.bad; ++i) skipEnchant();
        for (auto& m : d.rosterMail[(size_t)c]) {
            m.itemFlags = p.u8();
            auto& e = m.itemEnch;
            e.perm = p.u32(); e.temp = p.u32(); e.tempMs = p.u32(); e.charges = p.u16(); e.prop = p.u32();
        }
    }
    if (ver >= 32) {
        for (auto& set : d.rosterBots) for (auto& b : set) {
            b.heirloomReserveDetails.resize(b.heirloomReserve.size());
            for (size_t i = 0; i < b.heirloomReserve.size(); ++i) {
                auto& item = b.heirloomReserveDetails[i];
                item.entry = b.heirloomReserve[i]; item.count = 1; item.durLost = p.u16();
                auto& e = item.ench;
                e.perm = p.u32(); e.temp = p.u32(); e.tempMs = p.u32(); e.charges = p.u16(); e.prop = p.u32();
            }
        }
        if (d.active < 4) d.bots = d.rosterBots[d.active];
    }
    if (ver >= 33) {
        for (auto& pr : d.roster) pr.selectedAmmo = p.u32();
        if (d.active < 4) d.player.selectedAmmo = d.roster[d.active].selectedAmmo;
    }
    if (ver >= 34) {
        for (auto& pr : d.roster) for (auto& n : pr.equipCount) n = std::max<uint16_t>(1, p.u16());
        for (auto& set : d.rosterBots) for (auto& bot : set)
            for (auto& n : bot.equipCount) n = std::max<uint16_t>(1, p.u16());
        if (d.active < 4) {
            d.player.equipCount = d.roster[d.active].equipCount;
            for (size_t i = 0; i < d.bots.size(); ++i)
                d.bots[i].equipCount = d.rosterBots[d.active][i].equipCount;
        }
    }
    if (ver >= 35) {
        for (auto& pr : d.roster) pr.equipBound = p.u32();
        if (d.active < 4) d.player.equipBound = d.roster[d.active].equipBound;
    }
    if (ver >= 36) {
        d.ahSeed = p.u32(); d.ahSeed |= (uint64_t)p.u32() << 32;
        d.ahRefreshLeftMs = p.u32(); d.ahRefreshes = p.u32();
        for (auto& m : d.ahMarkets) {
            m.generation = p.u32(); m.seed = p.u32(); m.seed |= (uint64_t)p.u32() << 32;
            const uint16_t n = p.u16();
            for (uint16_t i = 0; i < n && !p.bad; ++i) { const uint16_t t = p.u16(); if (i < 4096) m.taken.push_back(t); }
        }
        for (auto& a : d.auctions) { a.leftMs = p.u32(); a.crafted = p.u16(); }
        for (uint32_t i = 0; i < auctionSkip && !p.bad; ++i) { (void)p.u32(); (void)p.u16(); }
        if (ver >= 37) {
            for (auto& pr : d.roster) {
                for (int i = 0; i < pr.bagCount && i < kMaxBag && !p.bad; ++i) pr.bag[i].crafted = p.u16();
                for (int i = 0; i < pr.bankCount && i < kMaxBank && !p.bad; ++i) pr.bank[(size_t)i].crafted = p.u16();
                pr.equipCrafted = p.u32();
            }
            for (int c = 0; c < 4 && !p.bad; ++c) {
                for (uint32_t i = 0; i < mailSkip[c] && !p.bad; ++i) (void)p.u16();
                for (auto& m : d.rosterMail[(size_t)c]) m.itemCrafted = p.u16();
            }
            if (ver >= 38) {
                for (auto& a : d.auctions) { a.ench.perm = p.u32(); a.ench.prop = p.u32(); }   // parity audit I4
                for (uint32_t i = 0; i < auctionSkip && !p.bad; ++i) { (void)p.u32(); (void)p.u32(); }
            }
            if (d.active < 4) {   // (the active character's working copy)
                const CharacterProfile& pr = d.roster[d.active];
                if (d.player.bagCount == pr.bagCount) for (int i = 0; i < pr.bagCount; ++i) d.player.bag[i].crafted = pr.bag[i].crafted;
                if (d.player.bankCount == pr.bankCount) for (int i = 0; i < pr.bankCount; ++i) d.player.bank[(size_t)i].crafted = pr.bank[(size_t)i].crafted;
                d.player.equipCrafted = pr.equipCrafted;
            }
        }
        if (ver >= 39) {
            for (auto& pr : d.roster) {
                for (int i = 0; i < pr.bagCount && i < kMaxBag && !p.bad; ++i) pr.bag[i].spellCharges = (int16_t)p.u16();
                for (int i = 0; i < pr.bankCount && i < kMaxBank && !p.bad; ++i) pr.bank[(size_t)i].spellCharges = (int16_t)p.u16();
                for (int s = 0; s < 19 && !p.bad; ++s) pr.equipCharges[(size_t)s] = (int16_t)p.u16();
            }
            if (d.active < 4) {
                const CharacterProfile& pr = d.roster[d.active];
                if (d.player.bagCount == pr.bagCount) for (int i = 0; i < pr.bagCount; ++i) d.player.bag[i].spellCharges = pr.bag[i].spellCharges;
                if (d.player.bankCount == pr.bankCount) for (int i = 0; i < pr.bankCount; ++i) d.player.bank[(size_t)i].spellCharges = pr.bank[(size_t)i].spellCharges;
                d.player.equipCharges = pr.equipCharges;
            }
        }
    } else {
        // an older save: the old bot's stock goes (the new market replaces it); the rest keep the time they had left, now
        // counted in active play; nothing in them was crafted as far as anyone knows (section 8)
        const uint32_t now = (uint32_t)std::time(nullptr);
        d.auctions.erase(std::remove_if(d.auctions.begin(), d.auctions.end(), [](const OfflineSaveData::Auction& a) { return !a.owner && !a.bidder; }), d.auctions.end());
        for (auto& a : d.auctions) a.leftMs = a.expireAt > now ? std::min<uint32_t>(a.expireAt - now, 24u * 3600u) * 1000u : 1u;
    }
    if (ver >= 40) {
        for (auto& pr : d.roster) {
            pr.transportEntry = p.u32();
            for (float& f : pr.transportOffset) f = p.f32();
            if (pr.transportEntry &&
                !validDeckOffset(pr.transportOffset[0], pr.transportOffset[1], pr.transportOffset[2], pr.transportOffset[3])) {
                pr.transportEntry = 0;   // a poisoned deck offset: log in at the profile pose instead
                for (float& f : pr.transportOffset) f = 0.0f;
            }
        }
        if (d.active < 4) {
            d.player.transportEntry = d.roster[d.active].transportEntry;
            for (int i = 0; i < 4; ++i) d.player.transportOffset[i] = d.roster[d.active].transportOffset[i];
        }
    }
    if (ver >= 41) {   // P1: older saves default renamed=false (inferred from the name) and reset cost 10s
        for (auto& pr : d.roster) {
            pr.petRenamed = p.u8() != 0;
            for (auto& s : pr.stabled) s.renamed = p.u8() != 0;
            pr.petResetCost = p.u32(); pr.petResetTime = p.u32();
            for (auto& s : pr.stabled) { s.resetCost = p.u32(); s.resetTime = p.u32(); }
        }
        if (d.active < 4) {
            const CharacterProfile& pr = d.roster[d.active];
            d.player.petRenamed = pr.petRenamed; d.player.petResetCost = pr.petResetCost; d.player.petResetTime = pr.petResetTime;
            d.player.stabled = pr.stabled;
        }
    }
    if (ver >= 42) {   // script saved variables; older saves read empty (all zero)
        const uint16_t n = p.u16();
        for (uint16_t i = 0; i < n && !p.bad; ++i) {
            const uint32_t index = p.u32();
            const uint32_t value = p.u32();
            if (i < 4096) d.savedVariables[index] = value;
        }
    }
    if (ver >= 43) {   // parity audit I9: an auction's temporary enchant (older saves: none, it was stripped at listing)
        for (auto& a : d.auctions) { a.ench.temp = p.u32(); a.ench.tempMs = p.u32(); a.ench.charges = p.u16(); }
        for (uint32_t i = 0; i < auctionSkip && !p.bad; ++i) { (void)p.u32(); (void)p.u32(); (void)p.u16(); }
    }
    if (ver >= 44) {   // remainders 22 (F11): drunk values (older saves: sober)
        for (auto& pr : d.roster) pr.drunk = p.u16();
        if (d.rosterCount && d.roster[d.active].used) d.player.drunk = d.roster[d.active].drunk;
    }
    if (ver >= 45)   // parity audit Q4: sparse quest-log slots (older saves: none, log order is the slot order)
        for (auto& log : d.rosterQuests)
            for (auto& q : log) q.slot = p.u8();
    if (ver >= 46) {   // remainders 14: pet stance / autocast (older saves: defensive + default autocast)
        for (auto& pr : d.roster) {
            pr.petReact = p.u8(); pr.petAutocast = p.u8(); pr.petStateEntry = p.u32();
            if (pr.petReact > 2) pr.petReact = 1;
            if (pr.petAutocast != 0xFF) pr.petAutocast &= 0xF;
            for (auto& st : pr.stabled) {
                st.react = p.u8(); st.autocast = p.u8();
                if (st.react > 2) st.react = 1;
                if (st.autocast != 0xFF) st.autocast &= 0xF;
            }
        }
        if (d.active < 4) {
            const CharacterProfile& pr = d.roster[d.active];
            d.player.petReact = pr.petReact; d.player.petAutocast = pr.petAutocast; d.player.petStateEntry = pr.petStateEntry;
            d.player.stabled = pr.stabled;
        }
    }
    if (ver >= 47) {   // 12a: used objects (older saves: every object fresh)
        const uint32_t ngo = p.u32();
        if (ngo > 20000) { err = "malformed save payload"; return false; }
        d.goState.clear();
        for (uint32_t i = 0; i < ngo && !p.bad; ++i) {
            SavedGoState g; g.spawn = p.u32(); g.expireUnix = p.u32(); g.enabled = p.u8() ? 1 : 0;
            d.goState.push_back(g);
        }
    }
    if (ver >= 48) {   // parity item 9: the instance saves (older saves: none, every dungeon starts fresh as before)
        for (int c = 0; c < 4 && !p.bad; ++c) {
            const uint8_t n = p.u8();
            for (uint8_t i = 0; i < n && !p.bad; ++i) {
                SavedInstance s;
                s.map = p.u32();
                { const uint32_t lo = p.u32(), hi = p.u32(); s.resetAt = (int64_t)(((uint64_t)hi << 32) | lo); }
                { const uint32_t lo = p.u32(), hi = p.u32(); s.softAt = (int64_t)(((uint64_t)hi << 32) | lo); }
                uint16_t k = p.u16();
                for (uint16_t j = 0; j < k && !p.bad; ++j) s.done.push_back(p.u32());
                k = p.u16();
                for (uint16_t j = 0; j < k && !p.bad; ++j) { const uint32_t a = p.u32(), b = p.u32(); s.data.push_back({a, b}); }
                k = p.u16();
                for (uint16_t j = 0; j < k && !p.bad; ++j) { const uint32_t a = p.u32(); const uint8_t b = p.u8(); s.goEntry.push_back({a, b}); }
                k = p.u16();
                for (uint16_t j = 0; j < k && !p.bad; ++j) { const uint32_t a = p.u32(); const uint8_t b = p.u8(); s.goSpawn.push_back({a, b}); }
                k = p.u16();
                for (uint16_t j = 0; j < k && !p.bad; ++j) { const uint32_t a = p.u32(), b = p.u32(); s.respawn.push_back({a, b}); }
                if (!p.bad && i < kMaxInstPerChar) d.rosterInst[(size_t)c].push_back(std::move(s));
            }
        }
    }
    if (p.bad) { err = "malformed save payload"; return false; }
    if (ver < 29) {   // an older save: the companions keep the gear they have, and the old realm-wide AutoGear switch becomes theirs
        auto carry = [](CharacterProfile& b) { if (b.used) { b.equipInit = true; b.autoGear = g_legacyCompanionAutoGear; } };
        for (CharacterProfile& b : d.bots) carry(b);
        for (auto& set : d.rosterBots) for (CharacterProfile& b : set) carry(b);
    }
    if (ver < 20) {   // WoWVita: a hearthstone for each character of an older save, once (the save is version 20 from now on)
        constexpr uint32_t kHearthstone = 6948;
        auto hasHearth = [](const CharacterProfile& c) {
            for (uint32_t e : c.equipment) if (e == kHearthstone) return true;
            for (uint8_t i = 0; i < c.bagCount && i < 20; ++i) if (c.bag[i].entry == kHearthstone) return true;
            return false;
        };
        for (CharacterProfile& c : d.roster)
            if (c.used && !c.isBot && !hasHearth(c) && c.bagCount < 20) {
                c.bag[c.bagCount].entry = kHearthstone;
                c.bag[c.bagCount].count = 1;
                c.bag[c.bagCount].slot = c.bagCount;   // (older saves: the backpack's own slots)
                ++c.bagCount;
            }
        if (d.rosterCount && d.roster[d.active].used) d.player = d.roster[d.active];
    }
    for (auto& pr : d.roster) repairStoredSlots(pr);
    repairStoredSlots(d.player);
    for (auto& b : d.bots) repairStoredSlots(b);
    for (auto& set : d.rosterBots) for (auto& b : set) repairStoredSlots(b);
    repairRoster(d);
    repairRosterNames(d);
    out = std::move(d);
    err.clear();
    return true;
}
}  // namespace

bool loadOffline(const char* path, OfflineSaveData& data, std::string& err,
                 OfflineLoadReport* report) {
    saveOfflineFlush();
    if (report) *report = OfflineLoadReport();
    // Newest first. Power can die inside the journal rotation (writeSaveFile):
    // the final file renamed to .bak, the new one still .tmp, nothing in place —
    // the .tmp is then the newest complete save. Then the generations, then the
    // pre-session snapshot. A copy that does not parse whole (checksummed) is
    // simply not a save; the next older one gets its chance.
    static const char* kSuffixes[] = {"", ".tmp", ".bak", ".bak2", ".bak3", ".session-bak"};
    std::string first;
    bool anyPresent = false, anyNewer = false, anyUnavailable = false;
    for (const char* suffix : kSuffixes) {
        std::string why;
        OfflineOpenFailure cause = OfflineOpenFailure::None;
        if (loadFile((std::string(path) + suffix).c_str(), data, why, &cause)) {
            if (report) {
                report->source = suffix;
                report->restored = suffix[0] != '\0';
            }
            err = suffix[0] ? "the main save was unreadable (" + first + "); restored an older copy"
                            : "";
            return true;
        }
        if (first.empty()) first = why;
        anyPresent |= cause != OfflineOpenFailure::None;
        anyNewer |= cause == OfflineOpenFailure::NewerVersion;
        anyUnavailable |= cause == OfflineOpenFailure::Unavailable;
    }
    // A6-18: the cause decides what the caller may do. A newer copy anywhere
    // means this build must not touch the set; a copy that cannot be read right
    // now means retry later, not quarantine; only all-copies-corrupt is
    // Unreadable. Nothing present at all is not a failure (a fresh profile).
    if (report)
        report->failure = !anyPresent ? OfflineOpenFailure::None
                          : anyNewer  ? OfflineOpenFailure::NewerVersion
                          : anyUnavailable ? OfflineOpenFailure::Unavailable
                                           : OfflineOpenFailure::Unreadable;
    err = first;
    return false;
}

bool snapshotOfflineSave(const char* path, const std::string& sourceSuffix) {
    const std::string from = std::string(path) + sourceSuffix;
    const std::string to = std::string(path) + ".session-bak";
    if (from == to) return true;   // already playing from the snapshot itself
    FILE* in = fopen(from.c_str(), "rb");
    if (!in) return false;
    const std::string tmp = to + ".tmp";
    FILE* out = fopen(tmp.c_str(), "wb");
    if (!out) { fclose(in); return false; }
    char buf[16 * 1024];
    bool ok = true;
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, in)) > 0)
        if (fwrite(buf, 1, n, out) != n) { ok = false; break; }
    ok = ok && ferror(in) == 0;
    ok = fflush(out) == 0 && ok;
    ok = fclose(out) == 0 && ok;
    fclose(in);
    if (!ok) { remove(tmp.c_str()); return false; }
    if (rename(tmp.c_str(), to.c_str()) != 0) {
        // Where rename-over is refused, step the old snapshot aside first.
        const std::string old = to + ".old";
        remove(old.c_str());
        if (rename(to.c_str(), old.c_str()) != 0 || rename(tmp.c_str(), to.c_str()) != 0) {
            rename(old.c_str(), to.c_str());
            remove(tmp.c_str());
            return false;
        }
        remove(old.c_str());
    }
    return true;
}

bool offlineSaveExists(const char* path) {
    // Any journal member counts: with the final file absent but a backup present
    // (power loss mid-rotation), the save exists and loadOffline recovers it — a
    // fresh profile here would overwrite the backup on its first save. Present
    // but unopenable counts too (stat, not fopen): that is Unavailable, not fresh.
    for (const char* suffix : {"", ".tmp", ".bak", ".bak2", ".bak3", ".session-bak"}) {
        struct stat st {};
        if (stat((std::string(path) + suffix).c_str(), &st) == 0) return true;
    }
    return false;
}

bool deleteOfflineSave(const char* path, std::string& err) {
    const std::string p(path);
    for (const char* suffix : {".tmp", ".bak", ".bak2", ".bak3", ".session-bak", ".session-bak.tmp"})
        remove((p + suffix).c_str());
    if (remove(p.c_str()) != 0) {
        struct stat st {};
        if (stat(p.c_str(), &st) == 0) { err = "could not delete the save"; return false; }
    }
    err.clear();
    return true;
}

}  // namespace offline
}  // namespace w3n
