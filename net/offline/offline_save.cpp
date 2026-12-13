// offline_save.cpp — journaled, checksummed, versioned offline save.
#include <memory>
#include "offline_save.hpp"

#include <algorithm>
#include <condition_variable>
#include <mutex>
#include <pthread.h>
#if defined(__vita__)
#include <3ds.h>
#endif

#include <cstdio>
#include <cstring>

namespace w3n {
namespace offline {

namespace {

constexpr uint32_t kMagic = 0x53443357u;   // 'W','3','D','S'
constexpr size_t kMaxSaveBytes = 1u << 20;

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
    w.u8(p.spellCount);
    for (uint8_t i = 0; i < p.spellCount && i < p.spells.size(); ++i) w.u32(p.spells[i]);
    w.u8(p.bagCount > 20 ? 20 : p.bagCount);
    for (uint8_t i = 0; i < p.bagCount && i < 20; ++i) {
        w.u32(p.bag[i].entry);
        w.u16(p.bag[i].count);
        w.u8(p.bag[i].slot);
    }
    for (uint8_t b : p.skinLook) w.u8(b);
    w.u8(p.appearanceActive ? 1 : 0);
    for (uint32_t e : p.appearanceEquipment) w.u32(e);
}

bool getProfile(Reader& r, CharacterProfile& p, bool hasAppearance = false) {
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
    p.spellCount = r.u8();
    if (p.spellCount > p.spells.size()) return false;
    for (uint8_t i = 0; i < p.spellCount; ++i) p.spells[i] = r.u32();
    p.bagCount = r.u8();
    if (p.bagCount > 20) return false;
    for (uint8_t i = 0; i < p.bagCount; ++i) {
        p.bag[i].entry = r.u32();
        p.bag[i].count = r.u16();
        p.bag[i].slot = r.u8();
    }
    for (uint8_t& b : p.skinLook) b = r.u8();
    if (hasAppearance) {
        p.appearanceActive = r.u8() != 0;
        for (uint32_t& e : p.appearanceEquipment) e = r.u32();
    }
    return !r.bad;
}

void putQuestCompanionProfile(Writer& w, const CharacterProfile& p) {
    putProfile(w, p);
    w.u32(p.appearanceDisplayId); w.u32(p.equipmentLockMask);
    for (uint16_t lost : p.durLost) w.u16(lost);
    for (const ItemEnchants& e : p.equipEnch) {
        w.u32(e.perm); w.u32(e.temp); w.u32(e.tempMs); w.u16(e.charges); w.u32(e.prop);
    }
    w.u8(p.bagCount > kMaxBag ? (uint8_t)kMaxBag : p.bagCount);
    for (int i = 0; i < kMaxBag; ++i) {
        const BagItem& b = p.bag[i];
        w.u32(b.entry); w.u16(b.count); w.u8(b.slot); w.u16(b.durLost); w.u8(b.flags);
        w.u32(b.ench.perm); w.u32(b.ench.temp); w.u32(b.ench.tempMs); w.u16(b.ench.charges); w.u32(b.ench.prop);
    }
    for (uint32_t b : p.wornBag) w.u32(b);
    w.u32(p.petEntry); w.u32(p.petLevel); w.cstr(p.petName); w.u8(p.petHpPct); w.u8(p.petDead ? 1 : 0);
    w.u32(p.petDemon); w.u32(p.petXp); w.u32(p.petHappiness); w.u8(p.petLoyalty);
    w.u32((uint32_t)p.petLoyaltyPts); w.u8(p.stableSlots); w.u8(p.petTrained ? 1 : 0);
    w.u32((uint32_t)p.petTpUsed); w.u8((uint8_t)std::min<size_t>(p.petTaught.size(), 32));
    for (size_t i = 0; i < p.petTaught.size() && i < 32; ++i) w.u32(p.petTaught[i]);
    for (const auto& st : p.stabled) {
        w.u32(st.entry); w.u32(st.level); w.u32(st.xp); w.u32(st.happiness); w.u8(st.loyalty); w.u8(st.hpPct);
        w.u32((uint32_t)st.loyaltyPts); w.cstr(st.name); w.u8(st.trained ? 1 : 0); w.u32((uint32_t)st.tpUsed);
        w.u8((uint8_t)std::min<size_t>(st.taught.size(), 32));
        for (size_t i = 0; i < st.taught.size() && i < 32; ++i) w.u32(st.taught[i]);
    }
    for (uint32_t zone : p.explored) w.u32(zone);
    w.f32(p.restBonus); w.u8(p.restType); w.u32((uint32_t)p.logoutTime); w.u32((uint32_t)(p.logoutTime >> 32));
    w.u8(p.ghost ? 1 : 0); w.u32(p.corpseMap); w.f32(p.corpseX); w.f32(p.corpseY); w.f32(p.corpseZ);
    w.u8(p.companionAssignment);
}

bool getQuestCompanionProfile(Reader& r, CharacterProfile& p, uint16_t version) {
    if (!getProfile(r, p, true)) return false;
    p.appearanceDisplayId = r.u32(); p.equipmentLockMask = r.u32();
    for (uint16_t& lost : p.durLost) lost = r.u16();
    for (ItemEnchants& e : p.equipEnch) {
        e.perm = r.u32(); e.temp = r.u32(); e.tempMs = r.u32(); e.charges = r.u16(); e.prop = r.u32();
    }
    const uint8_t bagCount = r.u8();
    if (bagCount > kMaxBag) return false;
    for (int i = 0; i < kMaxBag; ++i) {
        BagItem& b = p.bag[i];
        b.entry = r.u32(); b.count = r.u16(); b.slot = r.u8(); b.durLost = r.u16(); b.flags = r.u8();
        b.ench.perm = r.u32(); b.ench.temp = r.u32(); b.ench.tempMs = r.u32(); b.ench.charges = r.u16(); b.ench.prop = r.u32();
    }
    p.bagCount = bagCount;
    for (uint32_t& b : p.wornBag) b = r.u32();
    p.petEntry = r.u32(); p.petLevel = r.u32(); p.petName = r.cstr(); p.petHpPct = r.u8(); p.petDead = r.u8() != 0;
    p.petDemon = r.u32(); p.petXp = r.u32(); p.petHappiness = r.u32(); p.petLoyalty = r.u8();
    p.petLoyaltyPts = (int32_t)r.u32(); p.stableSlots = r.u8(); p.petTrained = r.u8() != 0;
    p.petTpUsed = (int32_t)r.u32();
    uint8_t n = r.u8(); if (n > 32) return false;
    for (uint8_t i = 0; i < n && !r.bad; ++i) p.petTaught.push_back(r.u32());
    for (auto& st : p.stabled) {
        st.entry = r.u32(); st.level = r.u32(); st.xp = r.u32(); st.happiness = r.u32(); st.loyalty = r.u8(); st.hpPct = r.u8();
        st.loyaltyPts = (int32_t)r.u32(); st.name = r.cstr(); st.trained = r.u8() != 0; st.tpUsed = (int32_t)r.u32();
        n = r.u8(); if (n > 32) return false;
        for (uint8_t i = 0; i < n && !r.bad; ++i) st.taught.push_back(r.u32());
    }
    for (uint32_t& zone : p.explored) zone = r.u32();
    p.restBonus = r.f32(); p.restType = r.u8();
    { const uint32_t lo = r.u32(), hi = r.u32(); p.logoutTime = (int64_t)(((uint64_t)hi << 32) | lo); }
    p.ghost = r.u8() != 0; p.corpseMap = r.u32(); p.corpseX = r.f32(); p.corpseY = r.f32(); p.corpseZ = r.f32();
    p.companionAssignment = version >= 29 ? r.u8() : (p.skinLook[0] == kCompanionProfileHired ? 1 : 0);
    return !r.bad && p.companionAssignment <= 2;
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
    const uint32_t qn = (uint32_t)d.quests.size();
    payload.u16((uint16_t)qn);
    for (const QuestLogEntry& q : d.quests) {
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
        payload.u32((uint32_t)d.rosterMail[(size_t)c].size());
        for (const auto& m : d.rosterMail[(size_t)c]) {
            payload.u32(m.id); payload.u8(m.type); payload.u8(m.senderSlot); payload.u32(m.senderEntry);
            payload.cstr(m.subject); payload.cstr(m.body);
            payload.u32(m.item); payload.u32(m.itemCount); payload.u32(m.money); payload.u32(m.cod); payload.u32(m.flags);
            payload.u32(m.deliverAt); payload.u32(m.expireAt);
        }
    }
    // version 7: exploration objectives reached
    for (int c = 0; c < 4; ++c) {
        uint32_t n = 0;
        for (const auto& q : d.rosterQuests[(size_t)c]) n += q.explored ? 1 : 0;
        payload.u32(n);
        for (const auto& q : d.rosterQuests[(size_t)c]) if (q.explored) payload.u32(q.id);
    }
    // version 8: durability lost (worn items, the backpack, mailed items)
    for (int c = 0; c < 4; ++c) {
        const CharacterProfile& pr = d.roster[(size_t)c];
        for (uint16_t l : pr.durLost) payload.u16(l);
        for (int i = 0; i < 20; ++i) payload.u16(pr.bag[i].durLost);
        for (const auto& m : d.rosterMail[(size_t)c]) payload.u16(m.itemDurLost);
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
        uint32_t n = 0;
        for (const auto& q : d.rosterQuests[(size_t)c]) n += q.failed ? 1 : 0;
        payload.u32(n);
        for (const auto& q : d.rosterQuests[(size_t)c]) if (q.failed) payload.u32(q.id);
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
        uint32_t n = 0;
        for (const auto& m : d.rosterMail[(size_t)c]) n += m.mailTemplate ? 1 : 0;
        payload.u32(n);
        for (const auto& m : d.rosterMail[(size_t)c]) if (m.mailTemplate) { payload.u32(m.id); payload.u32(m.mailTemplate); }
    }
    payload.u32(d.nextAuctionId);
    payload.u32((uint32_t)d.auctions.size());
    for (const auto& a : d.auctions) {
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
        payload.u32((uint32_t)d.rosterLocks[(size_t)c].size());
        for (const auto& l : d.rosterLocks[(size_t)c]) {
            payload.u32(l.map); payload.u32((uint32_t)(l.resetAt & 0xFFFFFFFF)); payload.u32((uint32_t)((uint64_t)l.resetAt >> 32));
            payload.u32((uint32_t)l.dead.size());
            for (uint32_t x : l.dead) payload.u32(x);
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
        payload.u16(pr.bankCount);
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
    for (const CharacterProfile& b : d.raidParty) putProfile(payload, b);  // version 26: hired raid reserve
    // Version 27: character progression, wardrobe, presets, and companion ability binds.
    for (const OfflineSaveData::CharacterProgress& p : d.rosterProgress) {
        payload.u16(p.cohesionLevel); payload.u32(p.cohesionXp);
        payload.u64(p.companionXpBuffUntil); payload.u64(p.cohesionXpBuffUntil);
        const size_t n = std::min<size_t>(p.unlockedAppearances.size(), 4096);
        payload.u16((uint16_t)n);
        for (size_t i = 0; i < n; ++i) payload.u32(p.unlockedAppearances[i]);
        for (const OfflineSaveData::Outfit& o : p.outfits) {
            payload.u8(o.valid ? 1 : 0);
            for (uint32_t e : o.appearance) payload.u32(e);
        }
        for (uint32_t s : p.quickBindSpell) payload.u32(s);
        for (uint8_t id : p.quickBindCompanion) payload.u8(id);
    }
    // v28: per-character owned recruits and appearance/lock metadata of active profiles.
    for (const auto& roster : d.rosterCompanions) {
        payload.u8((uint8_t)std::min<size_t>(roster.size(), kQuestCompanionCount));
        for (size_t i = 0; i < roster.size() && i < kQuestCompanionCount; ++i)
            putQuestCompanionProfile(payload, roster[i]);
    }
    for (const auto& b : d.bots) { payload.u32(b.appearanceDisplayId); payload.u32(b.equipmentLockMask); }
    for (const auto& b : d.raidParty) { payload.u32(b.appearanceDisplayId); payload.u32(b.equipmentLockMask); }
    for (int c = 0; c < 4; ++c) payload.u8(d.rosterCinematicSeen[(size_t)c] ? 1 : 0);   // version 32
    // Version 33: the working party above remains for older readers; these are the per-character contracts.
    for (int c = 0; c < 4; ++c) {
        for (const CharacterProfile& b : d.rosterBots[(size_t)c]) putProfile(payload, b);
        for (const CharacterProfile& b : d.rosterRaidParty[(size_t)c]) putProfile(payload, b);
        for (uint32_t mask : d.rosterBotGiven[(size_t)c]) payload.u32(mask);
    }
    file.u32(kMagic);
    file.u16(kSaveVersion);
    file.u16(0);
    file.u32((uint32_t)payload.b.size());
    file.raw(payload.b);
    file.u32(fnv(payload.b.data(), payload.b.size()));
}

namespace {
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
    // Journal: keep the previous good file as .bak, then move the new one into place.
    remove(bak.c_str());
    rename(finalPath.c_str(), bak.c_str());   // fails harmlessly when there is no previous save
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
struct AsyncSave {
    std::mutex m;
    std::condition_variable cv;
    std::string path;
    Bytes bytes;
    bool pending = false, busy = false, started = false, failed = false;
    std::string error;
};
AsyncSave& asyncSave() { static AsyncSave* a = new AsyncSave; return *a; }   // (never destroyed: the thread may outlive the statics)

void* asyncSaveThread(void*) {
    AsyncSave& a = asyncSave();
    for (;;) {
        std::string path, err;
        Bytes bytes;
        {
            std::unique_lock<std::mutex> g(a.m);
            a.cv.wait(g, [&] { return a.pending; });
            path = a.path;
            bytes.swap(a.bytes);
            a.pending = false;
            a.busy = true;
        }
        const bool ok = writeSaveFile(path, bytes, err);
        {
            std::lock_guard<std::mutex> g(a.m);
            a.busy = false;
            if (!ok) { a.failed = true; a.error = err; }
        }
        a.cv.notify_all();
    }
    return nullptr;
}
}  // namespace

void saveOfflineFlush() {
    AsyncSave& a = asyncSave();
    std::unique_lock<std::mutex> g(a.m);
    a.cv.wait(g, [&] { return !a.pending && !a.busy; });
}

bool saveOffline(const char* path, const OfflineSaveData& d, std::string& err) {
    saveOfflineFlush();   // (an autosave still being written must not land after this one)
    Writer file;
    buildSaveFile(d, file);
    return writeSaveFile(path, file.b, err);
}

bool saveOfflineAsync(const char* path, const OfflineSaveData& d, std::string& err) {
#if defined(__vita__)
    // The Vita: written on the calling thread, as before b624. With the background writer the heap broke at the first autosave
    // (perf_events: HEAP CORRUPT in the frame after the save was queued; dumps: malloc bin with bk = 0xFFFFFFFF), with a bare
    // pthread (b649) and with threadCreate (b654) alike. A 50-200 ms hitch every 20 s beats a crash 20 s in. The thread stays for
    // the PC build and the tests.
    return saveOffline(path, d, err);
#endif
    AsyncSave& a = asyncSave();
    Writer file;
    buildSaveFile(d, file);
    {
        std::unique_lock<std::mutex> g(a.m);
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
                a.pending = false;
                g.unlock();
                std::string werr;
                const bool ok = writeSaveFile(path2, b2, werr);
                if (!ok) err = werr;
                return ok;
            }
            a.started = true;
        }
        if (hadFailed) { a.cv.notify_all(); return false; }   // (the one before failed: said once; this one is queued all the same)
    }
    a.cv.notify_all();
    err.clear();
    return true;
}

namespace {
bool loadFile(const char* path, OfflineSaveData& out, std::string& err) {
    FILE* f = fopen(path, "rb");
    if (!f) { err = "no save file"; return false; }
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); err = "seek failed"; return false; }
    const long len = ftell(f);
    if (len < 16 || (unsigned long)len > kMaxSaveBytes) { fclose(f); err = "bad save size"; return false; }
    Bytes buf((size_t)len);
    rewind(f);
    const size_t got = fread(buf.data(), 1, buf.size(), f);
    fclose(f);
    if (got != buf.size()) { err = "short read"; return false; }
    Reader r(buf);
    if (r.u32() != kMagic) { err = "not a WoW3DS save"; return false; }
    const uint16_t ver = r.u16();
    r.u16();
    const uint32_t payloadLen = r.u32();
    if (r.bad || payloadLen > r.left() || payloadLen + 4 != r.left()) { err = "truncated save"; return false; }
    const uint8_t* payload = buf.data() + r.pos;
    const uint32_t want = [&] { Reader c(buf, r.pos + payloadLen); return c.u32(); }();
    if (fnv(payload, payloadLen) != want) { err = "save checksum mismatch"; return false; }
    if (ver < 1 || ver > kSaveVersion) { err = "unsupported save version " + std::to_string(ver); return false; }
    Reader p(payload, payloadLen);
    auto dHeap = std::make_unique<OfflineSaveData>();   // (140 KB: not on the Vita's 256 KB main stack, with open() above it)
    OfflineSaveData& d = *dHeap;
    d.version = ver;
    (void)p.u32();   // payload format version (the file header already carries it)
    d.seed = p.u32();
    d.playTimeSec = p.u32();
    d.rosterCount = p.u8();
    if (d.rosterCount > 4) { err = "malformed character roster"; return false; }
    for (CharacterProfile& c : d.roster)
        if (!getProfile(p, c, ver >= 27)) { err = "malformed character profile"; return false; }
    d.active = p.u8();
    if (d.active >= 4) d.active = 0;
    if (d.rosterCount && d.roster[d.active].used) d.player = d.roster[d.active];
    for (CharacterProfile& b : d.bots)
        if (!getProfile(p, b, ver >= 27)) { err = "malformed companion profile"; return false; }
    d.commands.tank = p.u8();
    d.commands.healer = p.u8();
    d.commands.dps1 = p.u8();
    d.commands.dps2 = p.u8();
    d.commands.formation = p.u8();
    p.u8();
    const uint16_t qn = p.u16();
    if (qn > 64) { err = "malformed quest log"; return false; }
    for (uint16_t i = 0; i < qn && !p.bad; ++i) {
        QuestLogEntry q;
        q.id = p.u32();
        for (uint16_t& k : q.kills) k = p.u16();
        for (uint16_t& k : q.items) k = p.u16();
        q.complete = p.u8() != 0;
        d.quests.push_back(q);
    }
    if (ver >= 2) {
        for (int c = 0; c < 4 && !p.bad; ++c) {
            const uint16_t n = p.u16();
            if (n > 64) { err = "malformed quest log"; return false; }
            for (uint16_t i = 0; i < n && !p.bad; ++i) {
                QuestLogEntry q;
                q.id = p.u32();
                for (uint16_t& k : q.kills) k = p.u16();
                for (uint16_t& k : q.items) k = p.u16();
                q.complete = p.u8() != 0;
                d.rosterQuests[(size_t)c].push_back(q);
            }
            const uint16_t nd = p.u16();
            if (nd > 16000) { err = "malformed quest list"; return false; }
            for (uint16_t i = 0; i < nd && !p.bad; ++i) d.rosterDone[(size_t)c].push_back(p.u32());
        }
    } else {
        d.rosterQuests[d.active] = d.quests;   // version 1: the one log was the active character's
    }
    if (ver >= 3) {
        for (int c = 0; c < 4 && !p.bad; ++c) {
            const uint16_t nb = p.u16();
            if (nb > 4000) { err = "malformed spell book"; return false; }
            for (uint16_t i = 0; i < nb && !p.bad; ++i) d.rosterBook[(size_t)c].push_back(p.u32());
            const uint8_t na = p.u8();
            if (na > 120) { err = "malformed action bar"; return false; }
            for (uint8_t i = 0; i < na && !p.bad; ++i) d.rosterBar[(size_t)c].push_back(p.u32());
        }
    }
    if (ver >= 4) {
        for (int c = 0; c < 4 && !p.bad; ++c) {
            const uint16_t ns = p.u16();
            if (ns > 1000) { err = "malformed skills"; return false; }
            for (uint16_t i = 0; i < ns && !p.bad; ++i) d.rosterSkills[(size_t)c].push_back(p.u32());
            d.rosterTalentResets[(size_t)c] = p.u8();
            d.rosterTalentResetDay[(size_t)c] = p.u32();
        }
    }
    if (ver >= 5) {
        for (int c = 0; c < 4 && !p.bad; ++c) {
            for (uint32_t& m : d.rosterTaxi[(size_t)c]) m = p.u32();
            auto& b = d.rosterBind[(size_t)c];
            b.map = p.u32(); b.zone = p.u32(); b.x = p.f32(); b.y = p.f32(); b.z = p.f32();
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
            for (uint32_t i = 0; i < n && i < 200 && !p.bad; ++i) {
                OfflineSaveData::Letter m;
                m.id = p.u32(); m.type = p.u8(); m.senderSlot = p.u8(); m.senderEntry = p.u32();
                m.subject = p.cstr(); m.body = p.cstr();
                m.item = p.u32(); m.itemCount = p.u32(); m.money = p.u32(); m.cod = p.u32(); m.flags = p.u32();
                m.deliverAt = p.u32(); m.expireAt = p.u32();
                d.rosterMail[(size_t)c].push_back(m);
            }
        }
    }
    if (ver >= 7) {
        for (int c = 0; c < 4 && !p.bad; ++c) {
            const uint32_t n = p.u32();
            for (uint32_t i = 0; i < n && i < 64 && !p.bad; ++i) {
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
        }
    if (ver >= 12)
        for (int c = 0; c < 4 && !p.bad; ++c) {
            CharacterProfile& pr = d.roster[(size_t)c];
            for (uint32_t& v : pr.explored) v = p.u32();
            pr.restBonus = p.f32(); pr.restType = p.u8();
            const uint32_t lo = p.u32(), hi = p.u32();
            pr.logoutTime = (int64_t)(((uint64_t)hi << 32) | lo);
        }
    if (ver >= 13)
        for (int c = 0; c < 4 && !p.bad; ++c) {
            const uint32_t n = p.u32();
            for (uint32_t i = 0; i < n && i < 64 && !p.bad; ++i) {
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
            pr.bankCount = std::min<uint8_t>(p.u8(), 24);
            for (int i = 0; i < pr.bankCount && !p.bad; ++i) {
                BagItem& b = pr.bank[(size_t)i];
                b.entry = p.u32(); b.count = p.u16(); b.durLost = p.u16(); b.flags = p.u8();
                b.ench.perm = p.u32(); b.ench.temp = p.u32(); b.ench.tempMs = p.u32(); b.ench.charges = p.u16(); if (ver >= 24) b.ench.prop = p.u32();
                b.slot = (uint8_t)i;
            }
            const uint32_t n = p.u32();
            for (uint32_t i = 0; i < n && i < 10000 && !p.bad; ++i) {
                const uint32_t id = p.u32(), t = p.u32();
                for (auto& m : d.rosterMail[(size_t)c]) if (m.id == id) m.mailTemplate = t;
            }
        }
        d.nextAuctionId = p.u32();
        const uint32_t na = p.u32();
        for (uint32_t i = 0; i < na && i < 100000 && !p.bad; ++i) {
            OfflineSaveData::Auction a;
            a.id = p.u32(); a.house = p.u8(); a.item = p.u32(); a.count = p.u32(); a.startBid = p.u32(); a.bid = p.u32();
            a.buyout = p.u32(); a.deposit = p.u32(); a.expireAt = p.u32(); a.owner = p.u8(); a.bidder = p.u8(); a.durLost = p.u16();
            if (!p.bad) d.auctions.push_back(a);
        }
    }
    if (ver >= 18) {
        for (int c = 0; c < 4 && !p.bad; ++c) {
            CharacterProfile& pr = d.roster[(size_t)c];
            auto get = [&](bool& trained, std::vector<uint32_t>& taught, int32_t& used) {
                trained = p.u8() != 0; used = (int32_t)p.u32();
                const uint8_t n = p.u8();
                taught.clear();
                for (uint8_t i = 0; i < n && i < 32 && !p.bad; ++i) taught.push_back(p.u32());
            };
            get(pr.petTrained, pr.petTaught, pr.petTpUsed);
            for (auto& st : pr.stabled) get(st.trained, st.taught, st.tpUsed);
        }
        for (int c = 0; c < 4 && !p.bad; ++c) {
            const uint32_t n = p.u32();
            for (uint32_t i = 0; i < n && i < 64 && !p.bad; ++i) {
                OfflineSaveData::RaidLock l;
                l.map = p.u32();
                const uint32_t lo = p.u32(), hi = p.u32();
                l.resetAt = (int64_t)(((uint64_t)hi << 32) | lo);
                const uint32_t nd = p.u32();
                for (uint32_t k = 0; k < nd && k < 512 && !p.bad; ++k) l.dead.push_back(p.u32());
                if (!p.bad) d.rosterLocks[(size_t)c].push_back(l);
            }
        }
    }
    if (ver >= 19)
        for (int c = 0; c < 4 && !p.bad; ++c) {
            const uint8_t n = p.u8();
            for (uint8_t i = 0; i < n && !p.bad; ++i) d.rosterFlight[(size_t)c].push_back(p.u32());
        }
    if (ver >= 21)
        for (int c = 0; c < 4 && !p.bad; ++c) {
            CharacterProfile& pr = d.roster[(size_t)c];
            for (uint32_t& b : pr.wornBag) b = p.u32();
            const uint16_t n = p.u16();
            if (n > kMaxBag) { p.bad = true; break; }
            for (int i = 0; i < kMaxBag; ++i) pr.bag[i] = BagItem();
            pr.bagCount = (uint8_t)n;
            for (uint16_t i = 0; i < n && !p.bad; ++i) {
                BagItem& b = pr.bag[i];
                b.entry = p.u32(); b.count = p.u16(); b.slot = p.u8(); b.durLost = p.u16(); b.flags = p.u8();
                b.ench.perm = p.u32(); b.ench.temp = p.u32(); b.ench.tempMs = p.u32(); b.ench.charges = p.u16(); if (ver >= 24) b.ench.prop = p.u32();
            }
        }
    if (ver >= 22)
        for (int c = 0; c < 4 && !p.bad; ++c) {
            CharacterProfile& pr = d.roster[(size_t)c];
            for (uint32_t& b : pr.bankBag) b = p.u32();
            pr.bankBagsBought = std::min<uint8_t>(p.u8(), (uint8_t)kBankBags);
            const uint16_t n = p.u16();
            if (n > kMaxBank) { p.bad = true; break; }
            for (int i = 0; i < kMaxBank; ++i) pr.bank[(size_t)i] = BagItem();
            pr.bankCount = (uint8_t)n;
            for (uint16_t i = 0; i < n && !p.bad; ++i) {
                BagItem& b = pr.bank[i];
                b.entry = p.u32(); b.count = p.u16(); b.slot = p.u8(); b.durLost = p.u16(); b.flags = p.u8();
                b.ench.perm = p.u32(); b.ench.temp = p.u32(); b.ench.tempMs = p.u32(); b.ench.charges = p.u16(); if (ver >= 24) b.ench.prop = p.u32();
            }
        }
    if (ver >= 23)
        for (int c = 0; c < 4 && !p.bad; ++c) {
            const uint16_t na = p.u16();
            if (na > 64) { p.bad = true; break; }
            for (uint16_t i = 0; i < na && !p.bad; ++i) {
                SavedAura a;
                a.spell = p.u32(); const uint32_t lo = p.u32(), hi = p.u32(); a.caster = ((uint64_t)hi << 32) | lo;
                a.stacks = p.u8(); a.effMask = p.u8(); a.charges = p.u16(); a.leftMs = p.u32(); a.maxMs = p.u32();
                for (int k = 0; k < 3; ++k) a.amount[k] = (int32_t)p.u32();
                a.hasAmount = p.u8() != 0;
                if (!p.bad) d.rosterAuras[(size_t)c].push_back(a);
            }
            const uint16_t nc = p.u16();
            if (nc > 2000) { p.bad = true; break; }
            for (uint16_t i = 0; i < nc && !p.bad; ++i) {
                SavedCooldown cd;
                cd.id = p.u32(); cd.category = p.u8(); cd.endUnix = p.u32();
                if (!p.bad) d.rosterCooldowns[(size_t)c].push_back(cd);
            }
        }
    if (ver >= 25)
        for (int c = 0; c < 4 && !p.bad; ++c) {
            auto& m = d.rosterMark[(size_t)c];
            m.map = p.u32(); m.zone = p.u32(); m.x = p.f32(); m.y = p.f32(); m.z = p.f32();
        }
    const bool branchLayout = ver >= 27 || (ver == 26 && p.n - p.pos > 4);
    if (branchLayout)
        for (CharacterProfile& b : d.raidParty)
            if (!getProfile(p, b, ver >= 27)) { err = "malformed raid-party profile"; return false; }
    if (ver >= 27) {
        for (OfflineSaveData::CharacterProgress& q : d.rosterProgress) {
            q.cohesionLevel = p.u16(); q.cohesionXp = p.u32();
            q.companionXpBuffUntil = p.u64(); q.cohesionXpBuffUntil = p.u64();
            const uint16_t n = p.u16();
            if (n > 4096) { err = "malformed wardrobe"; return false; }
            q.unlockedAppearances.resize(n);
            for (uint32_t& id : q.unlockedAppearances) id = p.u32();
            for (OfflineSaveData::Outfit& o : q.outfits) {
                o.valid = p.u8() != 0;
                for (uint32_t& e : o.appearance) e = p.u32();
            }
            for (uint32_t& s : q.quickBindSpell) s = p.u32();
            for (uint8_t& id : q.quickBindCompanion) id = p.u8();
            if (q.cohesionLevel < 1 || q.cohesionLevel > 100) { err = "malformed cohesion level"; return false; }
        }
    }
    if (ver >= 28) {
        for (auto& roster : d.rosterCompanions) {
            const uint8_t n = p.u8();
            if (n > kQuestCompanionCount) { err = "malformed recruit count"; return false; }
            roster.resize(n);
            uint64_t seen = 0;
            for (auto& companion : roster) {
                if (!getQuestCompanionProfile(p, companion, ver)) { err = "malformed recruit profile"; return false; }
                const uint8_t id = companion.skinLook[2];
                if (!id || id > kQuestCompanionCount || (seen & (1ull << id))) { err = "invalid or duplicate recruit"; return false; }
                seen |= 1ull << id;
            }
        }
        for (auto& b : d.bots) { b.appearanceDisplayId = p.u32(); b.equipmentLockMask = p.u32(); }
        for (auto& b : d.raidParty) { b.appearanceDisplayId = p.u32(); b.equipmentLockMask = p.u32(); }
    }
    if ((ver == 26 && !branchLayout) || ver >= 32)
        for (int c = 0; c < 4 && !p.bad; ++c) d.rosterCinematicSeen[(size_t)c] = p.u8() != 0;
    else
        d.rosterCinematicSeen.fill(true);   // existing characters should not replay their intro
    if (ver >= 33) {
        for (int c = 0; c < 4; ++c) {
            for (CharacterProfile& b : d.rosterBots[(size_t)c])
                if (!getProfile(p, b, true)) { err = "malformed character party"; return false; }
            for (CharacterProfile& b : d.rosterRaidParty[(size_t)c])
                if (!getProfile(p, b, true)) { err = "malformed character raid contract"; return false; }
            for (uint32_t& mask : d.rosterBotGiven[(size_t)c]) mask = p.u32();
        }
    } else if (d.active < 4) {
        // Old saves had one shared contract. Assign it to the last selected character on migration.
        d.rosterBots[d.active] = d.bots;
        d.rosterRaidParty[d.active] = d.raidParty;
        d.rosterBotGiven[d.active] = d.botGiven;
    }
    if (p.bad) { err = "malformed save payload"; return false; }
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
    out = std::move(d);
    err.clear();
    return true;
}
}  // namespace

bool loadOffline(const char* path, OfflineSaveData& data, std::string& err) {
    saveOfflineFlush();
    std::string first;
    if (loadFile(path, data, first)) return true;
    const std::string bak = std::string(path) + ".bak";
    std::string second;
    if (loadFile(bak.c_str(), data, second)) {
        err = "the main save was unreadable (" + first + "); restored the backup";
        return true;
    }
    err = first + " / backup: " + second;
    return false;
}

bool offlineSaveExists(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    fclose(f);
    return true;
}

bool deleteOfflineSave(const char* path, std::string& err) {
    const std::string p(path);
    remove((p + ".tmp").c_str());
    remove((p + ".bak").c_str());
    if (remove(p.c_str()) != 0) {
        FILE* f = fopen(p.c_str(), "rb");
        if (f) { fclose(f); err = "could not delete the save"; return false; }
    }
    err.clear();
    return true;
}

}  // namespace offline
}  // namespace w3n

