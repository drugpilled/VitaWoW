// offline_aq.cpp - Temple of Ahn'Qiraj's bosses, the parts vMaNGOS does in C++ (ScriptDev's temple_of_ahnqiraj/*.cpp):
//   The Prophet Skeram (boss_skeram: blinks, and at 75 / 50 / 25 % two images of him, the three blinking apart),
//   the Bug Trio (boss_bug_trio: Kri, Yauj and Vem's own casts; one dies - the others devour it and are whole again,
//   only the last one counts and drops), Fankriss (boss_fankriss: the Spawn of Fankriss in waves, Entangle to the three
//   webs with Vekniss Hatchlings), Viscidus (boss_viscidus: frost slows then freezes him, blows shatter him into globs
//   that crawl back - each one killed takes 5 %), the Twin Emperors (boss_twinemperors: one health, Vek'lor proof
//   against blows and Vek'nilash against spells, the heal between them, the swap every 30-40 s, the bugs they turn) and
//   Ouro (boss_ouro: rooted, Sweep and Sand Blast, under the sand every 90 s or when no one is in reach, the mounds,
//   berserk at 20 %).
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t kMapAQ40 = 531;
constexpr uint32_t UF_HEALTH = 22, UF_MAXHEALTH = 28, UF_FLAGS = 46;
constexpr uint32_t FLAG_NOT_SELECTABLE = 0x02000000u, FLAG_PASSIVE = 0x2u;
// Skeram
constexpr uint32_t NPC_SKERAM = 15263;
constexpr float kSkeramBlink[3][4] = {{-8330.1f, 2122.84f, 133.07f, 5.04f}, {-8306.33f, 2062.45f, 133.07f, 1.95f}, {-8349.43f, 2080.26f, 125.66f, 0.407f}};
// the Bug Trio
constexpr uint32_t NPC_KRI = 15511, NPC_YAUJ = 15543, NPC_VEM = 15544, NPC_YAUJ_BROOD = 15621, NPC_POISON_CLOUD = 15933;
constexpr uint32_t SPELL_THRASH = 3391, SPELL_CLEAVE = 19983, SPELL_TOXIC_VOLLEY = 25812, SPELL_RAVAGE = 24213, SPELL_GREAT_HEAL = 25807,
                   SPELL_PANIC = 19408, SPELL_BERSERKER_CHARGE = 26561, SPELL_KNOCK_AWAY = 18813, SPELL_KNOCKDOWN = 19128,
                   SPELL_VENGEANCE = 25790;
constexpr int32_t EMOTE_DEVOUR = 11115;
// Fankriss
constexpr uint32_t NPC_FANKRISS = 15510, NPC_SPAWN_FANKRISS = 15630, NPC_HATCHLING = 15962;
constexpr uint32_t SPELL_MORTAL_WOUND = 25646, SPELL_SPAWN_ENRAGE = 26662;
constexpr uint32_t kEntangle[3] = {720, 731, 1121};
constexpr float kWebs[3][4] = {{-8043.01f, 1254.21f, -84.19f, 1.46f}, {-8003.0f, 1222.9f, -82.1f, 0.0f}, {-8022.68f, 1150.08f, -89.33f, 5.2f}};
constexpr float kWormLocs[3][3] = {{-8076.53f, 1120.37f, -88.50f}, {-8150.18f, 1146.97f, -87.45f}, {-8023.31f, 1242.42f, -83.47f}};
// Viscidus
constexpr uint32_t NPC_VISCIDUS = 15299, NPC_GLOB = 15667, NPC_VISCIDUS_TRIGGER = 15922;
constexpr uint32_t SPELL_POISON_SHOCK = 25993, SPELL_POISONBOLT_VOLLEY = 25991, SPELL_TOXIN_BOLT = 26601, SPELL_TOXIN = 26575,
                   SPELL_TOXIN_CLOUD = 25989, SPELL_SLOWED = 26034, SPELL_SLOWED_MORE = 26036, SPELL_FREEZE = 25937;
constexpr int32_t EMOTE_SLOW = 11343, EMOTE_FREEZE = 11345, EMOTE_FROZEN = 11695, EMOTE_CRACK = 11346, EMOTE_SHATTER = 11347;
constexpr float kViscidusCenter[3] = {-7993.956f, 926.309f, -52.699f};
// the Twin Emperors
constexpr uint32_t NPC_VEKNILASH = 15275, NPC_VEKLOR = 15276, NPC_TWINS_SCARAB = 15316, NPC_TWINS_SCORPION = 15317;
constexpr uint32_t SPELL_HEAL_BROTHER = 7393, SPELL_UPPERCUT = 26007, SPELL_UNBALANCING_STRIKE = 26613, SPELL_DOUBLE_ATTACK = 18943,
                   SPELL_SHADOWBOLT = 26006, SPELL_BLIZZARD = 26607, SPELL_ARCANE_BURST = 568, SPELL_EXPLODE_BUG = 804, SPELL_TWINS_BERSERK = 26662,
                   SPELL_MUTATE_BUG = 802, SPELL_TWIN_TELEPORT_VISUAL = 26638;
// Huhuran / Sartura (remainders 34)
constexpr uint32_t NPC_HUHURAN = 15509, NPC_SARTURA = 15516, NPC_ROYAL_GUARD = 15984;
constexpr uint32_t SPELL_HUH_FRENZY = 26051, SPELL_HUH_BERSERK = 26068, SPELL_WYVERN_STING = 26180,
                   SPELL_ACID_SPIT = 26050, SPELL_NOXIOUS_POISON = 26053;
constexpr uint32_t SPELL_SAR_CLEAVE = 25174, SPELL_SAR_WHIRLWIND = 26083, SPELL_SAR_ENRAGE_HARD = 27680,
                   SPELL_GUARD_KNOCKBACK = 19813, SPELL_GUARD_WHIRLWIND = 26038;
// Ouro
constexpr uint32_t NPC_OURO = 15517, NPC_DIRT_MOUND = 15712, NPC_OURO_SCARAB = 15718;
constexpr uint32_t SPELL_SWEEP = 26103, SPELL_SANDBLAST = 26102, SPELL_BOULDER = 26616, SPELL_OURO_BERSERK = 26615, SPELL_BIRTH = 26262,
                   SPELL_GROUND_RUPTURE = 26100, SPELL_SUBMERGE_VISUAL = 26063;

inline float pctOf(const Entity& e) { return e.maxHp ? 100.0f * (float)e.hp / (float)e.maxHp : 0.0f; }
inline float dxy(const Entity& a, const Entity& b) { return std::hypot(a.x - b.x, a.y - b.y); }
}  // namespace

// ---------------------------------------------------------------- helpers
bool World::aqIsBoss(uint32_t entry) {
    switch (entry) {
        case NPC_SKERAM: case NPC_KRI: case NPC_YAUJ: case NPC_VEM: case NPC_FANKRISS: case NPC_VISCIDUS:
        case NPC_VEKNILASH: case NPC_VEKLOR: case NPC_OURO: case NPC_HUHURAN: case NPC_SARTURA: return true;
        default: return false;
    }
}

void World::aqSetMaxHp(Entity& e, uint32_t maxHp, float pct) {
    e.maxHp = std::max<uint32_t>(1, maxHp);
    e.hp = std::max<int32_t>(1, (int32_t)((float)e.maxHp * pct / 100.0f));
    emit(SimEvent::UnitField, e.guid, 0, UF_MAXHEALTH, (int32_t)e.maxHp, 0, 0);
    emit(SimEvent::UnitField, e.guid, 0, UF_HEALTH, e.hp, 0, 0);
}

void World::aqMove(Entity& e, float x, float y, float z, float o) {   // a creature put elsewhere (the client is told)
    if (&e == player_) { teleport_ = Teleport{inst_.map, x, y, z, o, true}; return; }
    setPosition(e, x, y, z, o);
    e.netMoveState = 1;
    e.moving = false;
}

void World::aqResetThreat(Entity& e) {
    e.threatCount = 0;
    e.victim = e.target = 0;
    if (Entity* t = raidVictim()) sendAt(e, *t);
}

// the bosses' timed casts: by hand here (a ScriptDev boss no spell list covers)
bool World::aqDue(uint32_t& at, uint32_t lo, uint32_t hi, uint32_t nowMs) {
    if (!at) { at = nowMs + lo + rng_.below(hi - lo + 1); return false; }
    if (nowMs < at) return false;
    at = nowMs + lo + rng_.below(hi - lo + 1);
    return true;
}

Entity* World::aqBossNear(uint32_t entry, float range) {   // the spawned one (not a summoned copy)
    if (!player_) return nullptr;
    Entity* best = nullptr; float bd = range;
    for (Entity& o : pool_)
        if (o.used && o.objType == 3 && o.alive() && o.entry == entry && !o.summoned) {
            const float d = std::hypot(o.x - player_->x, o.y - player_->y);
            if (d <= bd) { bd = d; best = &o; }
        }
    if (!best && (entry == NPC_OURO || entry == 15989)) best = nearestAlive(entry, player_->x, player_->y, range);   // (Sapphiron: summoned since 2023)
    return best;
}

// ---------------------------------------------------------------- damage (one health for the twins; Viscidus's hits)
bool World::aqDamage(Entity& src, Entity& dst, int32_t& dmg, uint32_t spell, uint8_t school, uint32_t nowMs) {
    if (dst.entry == NPC_VEKLOR && school == 0) { emit(SimEvent::Damage, src.guid, dst.guid, spell, 0, school, 0x10); return true; }   // immune: blows
    if (dst.entry == NPC_VEKNILASH && school != 0) { emit(SimEvent::Damage, src.guid, dst.guid, spell, 0, school, 0x10); return true; } // immune: spells
    if (dst.entry == NPC_VISCIDUS) {
        auto& v = inst_.aq.visc;
        if (v.phase == 0 && school == 4) {   // frost: slowed, slowed more, frozen (SpellHit)
            ++v.hits;
            if (v.hits == 100) aiSay(dst, EMOTE_SLOW, -1, nullptr);
            if (v.hits >= 100 && v.hits < 150) aiTryCast(dst, &dst, SPELL_SLOWED, 0x2u, 100, nowMs);
            if (v.hits == 150) { aiSay(dst, EMOTE_FREEZE, -1, nullptr); removeAurasOf(dst, SPELL_SLOWED, nowMs); }
            if (v.hits >= 150 && v.hits < 200) aiTryCast(dst, &dst, SPELL_SLOWED_MORE, 0x2u, 100, nowMs);
            if (v.hits >= 200) {
                aiSay(dst, EMOTE_FROZEN, -1, nullptr);
                removeAurasOf(dst, SPELL_SLOWED_MORE, nowMs);
                aiTryCast(dst, &dst, SPELL_FREEZE, 0x2u, 100, nowMs);
                v.phase = 1; v.hits = 0; v.frozenEnd = nowMs + 15000;
            }
        } else if (v.phase == 1 && school == 0) {   // frozen: blows crack him (UnitAuraProcHandler, Viscidus Freeze)
            ++v.hits;
            if (v.hits == 50) aiSay(dst, EMOTE_CRACK, -1, nullptr);
            if (v.hits == 100) aiSay(dst, EMOTE_SHATTER, -1, nullptr);
            if (v.hits >= 150) { v.shatter = true; }
        } else if (v.phase == 2) {
            dmg = 0;   // (gone into globs)
            return true;
        }
    }
    return false;
}

void World::aqDamageTaken(Entity& dst, int32_t dmg, uint32_t nowMs) {
    (void)nowMs;
    if (dst.entry != NPC_VEKLOR && dst.entry != NPC_VEKNILASH) return;   // DamageTaken: the brother loses the same share
    Entity* other = entity(dst.entry == NPC_VEKLOR ? inst_.aq.veknilash : inst_.aq.veklor);
    if (!other || !other->alive() || !dst.maxHp) return;
    const int32_t share = (int32_t)((float)dmg / (float)dst.maxHp * (float)other->maxHp);
    other->hp = std::max<int32_t>(1, other->hp - share);
    emit(SimEvent::UnitField, other->guid, 0, UF_HEALTH, other->hp, 0, 0);
}

void World::aqDied(Entity& e, uint32_t nowMs) {
    auto& a = inst_.aq;
    // mob_qiraji_mindslayer JustDied: Mana Burn (26049) on the closest living player
    if (e.entry == 15246 && player_ && player_->alive() && data_ && data_->spellInfo(26049)) {
        // (JustDied runs while vMaNGOS still counts it a live caster: the area spell finds its targets round it; here it
        // is stood up for the cast only)
        const int32_t hp0 = e.hp; const bool dead0 = e.dead;
        e.dead = false; e.hp = 1;
        forceHit_ = true;
        castSpell(e, 26049, player_->guid, nullptr, nowMs, true, 0);
        forceHit_ = false;
        e.hp = hp0; e.dead = dead0;
    }
    // Skeram: an image goes (and its Fulfillment); he dies - the images with him
    if (e.entry == NPC_SKERAM) {
        if (std::find(a.images.begin(), a.images.end(), e.guid) != a.images.end()) { e.despawnMs = nowMs + 1; return; }
        for (uint64_t g : a.images) if (Entity* i = entity(g); i && i->alive()) { i->hp = 0; i->dead = true; i->despawnMs = nowMs + 1; emit(SimEvent::Death, i->guid, 0, 0, 0); }
        a.images.clear();
        a.skeramNext = 75;
    }
    // the Bug Trio: not the last - devoured by the others, no loot
    if (e.entry == NPC_KRI || e.entry == NPC_YAUJ || e.entry == NPC_VEM) {
        ++a.bugsDead;
        if (e.entry == NPC_KRI) if (Entity* c = summonCreature(NPC_POISON_CLOUD, e.x, e.y, e.z, 0, 60000, nowMs)) (void)c;   // SPELL_SUMMON_CLOUD
        if (e.entry == NPC_YAUJ)
            for (int i = 0; i < 10; ++i) {
                const float ang = (float)rng_.below(628) / 100.0f, r = 5.0f + (float)rng_.below(30);
                if (Entity* b = summonCreature(NPC_YAUJ_BROOD, e.x + std::cos(ang) * r, e.y + std::sin(ang) * r, e.z, 0, 0, nowMs))
                    if (Entity* t = raidVictim()) sendAt(*b, *t);
            }
        if (a.bugsDead < 3) {
            a.noLoot.push_back(e.guid);
            e.despawnMs = nowMs + 4000;
            for (uint32_t id : {NPC_KRI, NPC_YAUJ, NPC_VEM}) {
                Entity* o = nearestAlive(id, e.x, e.y, 200.0f);
                if (!o) continue;
                if (e.entry == NPC_VEM) aiTryCast(*o, o, SPELL_VENGEANCE, 0x2u, 100, nowMs);
                a.devour.push_back({o->guid, nowMs + 4000});
                moveToward(*o, e.x, e.y, nowMs, 1.0f);
            }
            aiSay(e, EMOTE_DEVOUR, -1, nullptr);
        }
    }
    // the twins: one dies, both die
    if (e.entry == NPC_VEKLOR || e.entry == NPC_VEKNILASH) {
        Entity* other = entity(e.entry == NPC_VEKLOR ? a.veknilash : a.veklor);
        if (other && other->alive()) applyDamage(*other, *other, other->hp + 1, 0, 6, nowMs);
    }
    // a Viscidus glob killed: 5 % of him
    if (e.entry == NPC_GLOB) {
        auto it = std::find(a.visc.globs.begin(), a.visc.globs.end(), e.guid);
        if (it != a.visc.globs.end()) {
            a.visc.globs.erase(it);
            if (Entity* v = entity(a.visc.boss); v && v->alive()) {
                v->hp = std::max<int32_t>(1, v->hp - (int32_t)(v->maxHp / 20));
                emit(SimEvent::UnitField, v->guid, 0, UF_HEALTH, v->hp, 0, 0);
            }
        }
    }
}

// ---------------------------------------------------------------- the tick
void World::tickAQ(uint32_t nowMs) {
    if (inst_.map != kMapAQ40 || !player_) return;
    auto& a = inst_.aq;
    // corpses that drop nothing (a bug devoured)
    for (uint64_t g : a.noLoot) if (Entity* c = entity(g)) { c->lootCount = 0; c->lootMoney = 0; c->looted = true; }

    // ---- The Prophet Skeram (boss_skeram Reset seeds differ from the repeats: True Fulfillment first
    // 10-15 s then 20.5-25 s, Blink first 15-20 s then 10-18 s; a wipe zeroes both, not just Blink)
    auto skDue = [&](uint32_t& at, uint32_t iLo, uint32_t iHi, uint32_t lo, uint32_t hi) {
        if (!at) { at = nowMs + iLo + rng_.below(iHi - iLo + 1); return false; }
        if (nowMs < at) return false;
        at = nowMs + lo + rng_.below(hi - lo + 1);
        return true;
    };
    if (Entity* sk = aqBossNear(NPC_SKERAM, 150.0f)) {
        // boss_skeram CancelFulfillment: the previous victim loses the control and its three
        // companion auras (2313 cast speed / resistance / run speed, 26525 healing done,
        // 26526 root / snare / stun immunity)
        auto cancelFulfillment = [&] {
            if (Entity* prev = a.skControlled ? entity(a.skControlled) : nullptr) {
                if (UnitSpellState* st = spellStateIfMutable(*prev))
                    for (int i = st->auraCount - 1; i >= 0; --i)
                        if (st->auras[i].spell == 785 || st->auras[i].spell == 2313 ||
                            st->auras[i].spell == 26525 || st->auras[i].spell == 26526)
                            removeEngineAura(*prev, i, false, nowMs);
                prev->turnedUntilMs = 0;
                prev->victim = prev->target = 0;
            }
            a.skControlled = 0;
        };
        if (!sk->victim) {   // Reset / JustReachedHome
            a.skeramNext = 75; a.skBlink = 0; a.skTF = 0;
            if (a.skControlled) cancelFulfillment();
        } else {
            // True Fulfillment: the nearest companion within 40 yd turns on the group for 20 s,
            // casting instantly, running faster, healing far stronger and immune to roots,
            // snares and stuns; the timer rearms only on a landed cast
            if (!a.skTF) a.skTF = nowMs + 10000 + rng_.below(5001);
            else if (nowMs >= a.skTF) {
                Entity* best = nullptr; float bd = 40.0f;
                for (Entity* bt : bots_) if (bt && bt->alive() && !turned(*bt) && std::hypot(bt->x - sk->x, bt->y - sk->y) < bd) { bd = std::hypot(bt->x - sk->x, bt->y - sk->y); best = bt; }
                if (best && aiTryCast(*sk, best, 785, 0x2u | 0x4u | 0x20u, 100, nowMs) == 0) {   // triggered, forced, aura-not-present
                    cancelFulfillment();
                    for (uint32_t s : {2313u, 26525u, 26526u}) aiTryCast(*sk, best, s, 0x2u | 0x4u, 100, nowMs);
                    turnCompanion(*best, 785, 20000, nowMs);
                    a.skControlled = best->guid;
                    a.skTF = nowMs + 20500 + rng_.below(4501);
                }
            }
            if (skDue(a.skBlink, 15000, 20000, 10000, 18000)) {
                const auto& p = kSkeramBlink[rng_.below(3)];
                aqMove(*sk, p[0], p[1], p[2], p[3]);
                aqResetThreat(*sk);
            }
            if (pctOf(*sk) < (float)a.skeramNext && a.skeramNext > 0) {   // SPELL_SUMMON_IMAGES: two images, the three blink apart
                const float pct = pctOf(*sk);
                const float share = pct < 25.0f ? 0.50f : pct < 50.0f ? 0.20f : 0.10f;
                a.skeramNext -= 25;
                int order[3] = {0, 1, 2};
                for (int i = 2; i > 0; --i) std::swap(order[i], order[rng_.below((uint32_t)i + 1)]);
                std::vector<Entity*> three{sk};
                for (int k = 0; k < 2; ++k)
                    if (Entity* im = summonCreature(NPC_SKERAM, sk->x, sk->y, sk->z, sk->o, 0, nowMs)) {
                        a.images.push_back(im->guid);
                        aqSetMaxHp(*im, (uint32_t)((float)im->maxHp * share), pct);
                        three.push_back(im);
                    }
                for (size_t k = 0; k < three.size(); ++k) {
                    const auto& p = kSkeramBlink[order[k % 3]];
                    aqMove(*three[k], p[0], p[1], p[2], p[3]);
                    aqResetThreat(*three[k]);
                }
            }
        }
    }
    for (size_t i = 0; i < a.images.size();) {   // images whose fight is over go
        Entity* im = entity(a.images[i]);
        if (!im || !im->alive()) { a.images.erase(a.images.begin() + (long)i); continue; }
        if (!im->victim && !raidVictim()) im->despawnMs = nowMs + 1;
        ++i;
    }

    // ---- the Bug Trio
    for (size_t i = 0; i < a.devour.size();) {   // eating: whole again after 4 s
        Entity* o = entity(a.devour[i].guid);
        if (!o || !o->alive()) { a.devour.erase(a.devour.begin() + (long)i); continue; }
        if (nowMs >= a.devour[i].at) {
            o->hp = (int32_t)o->maxHp;
            emit(SimEvent::UnitField, o->guid, 0, UF_HEALTH, o->hp, 0, 0);
            aqResetThreat(*o);
            a.devour.erase(a.devour.begin() + (long)i);
            continue;
        }
        ++i;
    }
    auto eating = [&](const Entity& e) { for (const auto& d : a.devour) if (d.guid == e.guid) return true; return false; };
    // boss_bug_trio Reset() seeds each timer differently from its repeat (Ravage first at 4-9 s, then 12-20 s;
    // Knockdown first at 5-8 s, then 15-20 s; ...): seed a zeroed timer with the Reset range, repeat with the other
    auto dueInit = [&](uint32_t& at, uint32_t iLo, uint32_t iHi, uint32_t lo, uint32_t hi) {
        if (!at) { at = nowMs + iLo + rng_.below(iHi - iLo + 1); return false; }
        if (nowMs < at) return false;
        at = nowMs + lo + rng_.below(hi - lo + 1);
        return true;
    };
    if (Entity* kri = aqBossNear(NPC_KRI, 150.0f); kri && kri->victim && !eating(*kri)) {
        Entity* v = entity(kri->victim);
        if (v && dueInit(a.kT[0], 4000, 8000, 5000, 12000)) aiTryCast(*kri, v, SPELL_CLEAVE, 0, 100, nowMs);
        if (dueInit(a.kT[1], 8000, 10000, 8000, 14000)) aiTryCast(*kri, kri, SPELL_TOXIC_VOLLEY, 0, 100, nowMs);
        if (dueInit(a.kT[2], 4000, 7000, 2000, 8000)) aiTryCast(*kri, kri, SPELL_THRASH, 0, 100, nowMs);
    }
    if (Entity* yj = aqBossNear(NPC_YAUJ, 150.0f); yj && yj->victim && !eating(*yj)) {
        Entity* v = entity(yj->victim);
        if (dueInit(a.yT[0], 10000, 20000, 20000, 20000)) { aiTryCast(*yj, yj, SPELL_PANIC, 0, 100, nowMs); aqResetThreat(*yj); }
        if (dueInit(a.yT[1], 10000, 20000, 12000, 12000)) {
            Entity* low = yj;
            if (pctOf(*yj) > 93.0f)
                for (uint32_t id : {NPC_KRI, NPC_VEM}) if (Entity* o = nearestAlive(id, yj->x, yj->y, 100.0f); o && pctOf(*o) < pctOf(*low)) low = o;
            // upstream's heal timer only resets on a cast: all whole, it stays expired and she heals the first hurt
            if (pctOf(*low) < 100.0f) aiTryCast(*yj, low, SPELL_GREAT_HEAL, 0, 100, nowMs); else a.yT[1] = nowMs;
        }
        if (v && dueInit(a.yT[2], 4000, 9000, 12000, 20000)) aiTryCast(*yj, v, SPELL_RAVAGE, 0, 100, nowMs);
    }
    if (Entity* vm = aqBossNear(NPC_VEM, 150.0f); vm && vm->victim && !eating(*vm)) {
        Entity* v = entity(vm->victim);
        if (dueInit(a.vT[0], 10000, 15000, 15000, 20000)) {
            // likewise the charge timer: nobody out of melee, it stays expired instead of skipping a whole cycle
            if (Entity* t = raidVictim(); t && !inMeleeRange(*vm, *t)) aiTryCast(*vm, t, SPELL_BERSERKER_CHARGE, 0, 100, nowMs);
            else a.vT[0] = nowMs;
        }
        // boss_vem's melee timers run from combat start; only the cast waits for melee range,
        // an expired timer stays expired out of reach instead of reseeding a whole cycle
        auto dueMelee = [&](uint32_t& at, uint32_t iLo, uint32_t iHi, uint32_t lo, uint32_t hi) {
            if (!at) { at = nowMs + iLo + rng_.below(iHi - iLo + 1); return false; }
            if (nowMs < at || !v || !inMeleeRange(*vm, *v)) return false;
            at = nowMs + lo + rng_.below(hi - lo + 1);
            return true;
        };
        if (dueMelee(a.vT[1], 15000, 20000, 10000, 14000)) {
            aiTryCast(*vm, v, SPELL_KNOCK_AWAY, 0, 100, nowMs);
            for (int i = 0; i < vm->threatCount; ++i) if (vm->threat[i].who == v->guid) vm->threat[i].value = vm->threat[i].value / 5;   // (-80 %)
        }
        if (dueMelee(a.vT[2], 5000, 8000, 15000, 20000)) aiTryCast(*vm, v, SPELL_KNOCKDOWN, 0, 100, nowMs);
    }
    if (!aqBossNear(NPC_KRI, 300) && !aqBossNear(NPC_YAUJ, 300) && !aqBossNear(NPC_VEM, 300)) {}   // (all down)
    else if (!raidVictim()) {   // a wipe: Reset() again, so the next pull gets the first-cast timers, not stale ones
        a.bugsDead = 0; a.devour.clear();
        for (uint32_t& t : a.kT) t = 0;
        for (uint32_t& t : a.yT) t = 0;
        for (uint32_t& t : a.vT) t = 0;
    }

    // ---- Fankriss
    if (Entity* fk = aqBossNear(NPC_FANKRISS, 200.0f); fk && (fk->victim || fk->threatCount) && !brain(*fk, nowMs).evading) {
        naxxZone(*fk);   // (SetInCombatWithZone)
        Entity* v = entity(fk->victim);
        if (v && aqDue(a.fT[0], 4000, 8000, nowMs)) aiTryCast(*fk, v, SPELL_MORTAL_WOUND, 0, 100, nowMs);
        if (!a.wormAt) { a.wormAt = nowMs + 20000 + rng_.below(10000); a.wormsLeft = 1; }
        if (nowMs >= a.wormAt) {   // a wave of 1-3 worms, 4-8 s apart; enraged 15 / 20 / 25 s later
            const auto& p = kWormLocs[rng_.below(3)];
            if (Entity* w = summonCreature(NPC_SPAWN_FANKRISS, p[0], p[1], p[2], 0, 50000, nowMs)) {   // TEMPSUMMON_TIMED_DESPAWN_OUT_OF_COMBAT 50000 (paused below while it fights)
                if (Entity* t = raidVictim()) sendAt(*w, *t);
                a.worms.push_back({w->guid, nowMs + 15000 + 5000 * (uint32_t)(a.wormIndex)});
            }
            ++a.wormIndex;
            if (--a.wormsLeft > 0) a.wormAt = nowMs + 4000 + rng_.below(4000);
            else {
                const uint32_t n = 1 + rng_.below(3);
                a.wormAt = nowMs + 18000 + (n - 1) * 7000 + rng_.below(5000);
                a.wormsLeft = (int)n; a.wormIndex = 0;
            }
        }
        // the webs (boss_fankriss ReinitializeWebTimers/HandleHatchlings): one rotation is three Entangles, the
        // webs shuffled, at 2-18 / 15-28 / 25-45 s (the first rotation delayed 8 s, so none before 10 s); the next
        // rotation starts only once all three have cast AND the 45 s rotation timer (53 s first) has run out.
        // A cast web's webAt is ~0u; the rotation timer rides in hatchDue as a guid-0 entry (the hatchling loop
        // below drops it when due, which is exactly "rotation timer elapsed" from then on).
        auto initWebs = [&](uint32_t add) {
            int order[3] = {0, 1, 2};
            for (int i = 2; i > 0; --i) std::swap(order[i], order[rng_.below((uint32_t)i + 1)]);
            const uint32_t lo[3] = {2000, 15000, 25000}, span[3] = {16000, 13000, 20000};
            for (int i = 0; i < 3; ++i) a.webAt[order[i]] = nowMs + add + lo[i] + rng_.below(span[i] + 1);
            a.hatchDue.push_back({0, nowMs + add + 45000});
        };
        if (!a.webAt[0] && !a.webAt[1] && !a.webAt[2]) initWebs(8000);
        for (int k = 0; k < 3; ++k) {   // the webs: someone to a web, hatchlings at all three
            if (a.webAt[k] == ~0u || nowMs < a.webAt[k]) continue;
            Entity* t = raidVictim();
            if (!t) continue;   // (upstream's timer likewise stays expired until a target is webbed)
            a.webAt[k] = ~0u;
            aqMove(*t, kWebs[k][0], kWebs[k][1], kWebs[k][2], kWebs[k][3]);
            castSpell(*fk, kEntangle[k], t->guid, nullptr, nowMs, true, 0);
            int alive = 0;
            for (uint64_t g : a.hatchlings) if (const Entity* h = entity(g); h && h->alive()) ++alive;
            for (const auto& w : kWebs) {
                const int n = std::min(4, 20 - alive);
                const int m = n > 2 ? 2 + (int)rng_.below((uint32_t)n - 1) : n;
                for (int i = 0; i < m; ++i)
                    if (Entity* h = summonCreature(NPC_HATCHLING, w[0] + (float)i, w[1], w[2], 0, 65000, nowMs)) {
                        a.hatchlings.push_back(h->guid); ++alive;
                        a.hatchDue.push_back({h->guid, nowMs + 2500});
                    }
            }
        }
        if (a.webAt[0] == ~0u && a.webAt[1] == ~0u && a.webAt[2] == ~0u) {   // all three cast: next rotation when its timer is out
            auto rot = std::find_if(a.hatchDue.begin(), a.hatchDue.end(), [](const auto& d) { return d.guid == 0; });
            if (rot == a.hatchDue.end() || nowMs >= rot->at) {
                if (rot != a.hatchDue.end()) a.hatchDue.erase(rot);
                initWebs(0);
            }
        }
    } else if (fk || !raidVictim()) {
        // remainders 26 (D3): boss_fankriss Reset re-seeds everything - the Mortal Wound
        // timer, the worm wave (next pull starts with one worm again, not the wave size the
        // last pull reached) and the hatchling count all carried over before, so a re-pull
        // could take an instant Mortal Wound and spawn a full wave at once
        a.fT[0] = 0; a.wormsLeft = 0; a.wormIndex = 0; a.hatchlings.clear();
        a.wormAt = 0; a.webAt[0] = a.webAt[1] = a.webAt[2] = 0;
        a.hatchDue.erase(std::remove_if(a.hatchDue.begin(), a.hatchDue.end(), [](const auto& d) { return d.guid == 0; }), a.hatchDue.end());
    }
    for (size_t i = 0; i < a.worms.size();) {
        Entity* w = entity(a.worms[i].guid);
        if (!w || !w->alive()) { a.worms.erase(a.worms.begin() + (long)i); continue; }
        if (a.worms[i].at && nowMs >= a.worms[i].at) { aiTryCast(*w, w, SPELL_SPAWN_ENRAGE, 0x2u, 100, nowMs); a.worms[i].at = 0; }
        ++i;
    }
    for (size_t i = 0; i < a.hatchDue.size();) {   // 2.5 s, then the hatchlings go for the nearest
        if (nowMs < a.hatchDue[i].at) { ++i; continue; }
        if (Entity* h = entity(a.hatchDue[i].guid); h && h->alive() && !h->victim) {
            Entity* best = nullptr; float bd = 200.0f;
            std::vector<Entity*> g;
            if (player_->alive()) g.push_back(player_);
            for (Entity* b : bots_) if (b && b->alive()) g.push_back(b);
            for (Entity* m : g) if (dxy(*m, *h) < bd) { bd = dxy(*m, *h); best = m; }
            if (best) sendAt(*h, *best);
        }
        a.hatchDue.erase(a.hatchDue.begin() + (long)i);
    }
    // boss_fankriss summons are TEMPSUMMON_TIMED_DESPAWN_OUT_OF_COMBAT (worms 50 s, hatchlings
    // 65 s): the despawn clock only runs out of combat, so push the deadline out by each tick
    // spent fighting - a worm used to live forever after a wipe, a hatchling vanished mid-fight
    // at 65 s however hard it was being hit
    {
        const uint32_t delta = a.oocLast && nowMs > a.oocLast && nowMs - a.oocLast <= 5000 ? nowMs - a.oocLast : 0;
        a.oocLast = nowMs;
        if (delta) {
            auto hold = [&](uint64_t g) {
                if (Entity* e = entity(g); e && e->alive() && e->despawnMs && (e->victim || e->threatCount || brain(*e, nowMs).inCombat))
                    e->despawnMs += delta;
            };
            for (const auto& wm : a.worms) hold(wm.guid);
            for (uint64_t g : a.hatchlings) hold(g);
        }
    }

    // ---- Viscidus
    if (Entity* vs = aqBossNear(NPC_VISCIDUS, 200.0f)) {
        auto& v = a.visc;
        v.boss = vs->guid;
        if (!vs->victim && v.phase != 2) {
            // remainders 26 (D3): boss_viscidus Reset re-seeds Poison Shock / Volley / Toxin
            // (7-12 / 10-15 / 30-40 s); the expired timers carried over, so a re-pull after an
            // evade took all three at once. A pending toxin trigger is the trigger's own AI
            // upstream and still fires, so toxinDue stands.
            v.phase = 0; v.hits = 0; v.shatter = false; v.frozenEnd = 0;
            v.t[0] = v.t[1] = v.t[2] = 0;
        }
        if (vs->victim && v.phase == 0) {
            // boss_viscidus: Poison Shock / Poison Bolt Volley rearm only on CAST_OK
            if (!v.t[0]) v.t[0] = nowMs + 7000 + rng_.below(5001);
            else if (nowMs >= v.t[0] && aiTryCast(*vs, vs, SPELL_POISON_SHOCK, 0, 100, nowMs) == 0) v.t[0] = nowMs + 7000 + rng_.below(5001);
            if (!v.t[1]) v.t[1] = nowMs + 10000 + rng_.below(5001);
            else if (nowMs >= v.t[1] && aiTryCast(*vs, vs, SPELL_POISONBOLT_VOLLEY, 0, 100, nowMs) == 0) v.t[1] = nowMs + 10000 + rng_.below(5001);
            if (!v.t[2]) v.t[2] = nowMs + 30000 + rng_.below(10001);
            else if (nowMs >= v.t[2]) {   // a toxin cloud where someone stands: random threat-list target in line of sight
                std::vector<Entity*> cand;
                for (int i = 0; i < vs->threatCount; ++i)
                    if (Entity* m = entity(vs->threat[i].who); m && m->alive() && lineOfSight(*vs, *m)) cand.push_back(m);
                if (!cand.empty()) {
                    Entity* t = cand[rng_.below((uint32_t)cand.size())];
                    v.t[2] = nowMs + 30000 + rng_.below(10001);
                    if (Entity* tr = summonCreature(NPC_VISCIDUS_TRIGGER, t->x, t->y, t->z, t->o, 180000, nowMs)) {
                        aiTryCast(*vs, tr, SPELL_TOXIN_BOLT, 0x2u | 0x4u, 100, nowMs);
                        brain(*tr, nowMs).combatMovement = false;
                        // mob_viscidus_trigger: the cloud itself waits 3 s (m_uiToxinDelayTimer), then the
                        // trigger turns hostile and casts Toxin Cloud + Toxin once
                        v.toxinDue.push_back({tr->guid, nowMs + 3000});
                    }
                }
            }
        }
        for (size_t i = 0; i < v.toxinDue.size();) {
            if (nowMs < v.toxinDue[i].at) { ++i; continue; }
            if (Entity* tr = entity(v.toxinDue[i].guid); tr && tr->alive()) {
                tr->faction = 14;   // hostile, so the cloud hurts the raid and not the boss
                aiTryCast(*tr, tr, SPELL_TOXIN_CLOUD, 0x2u, 100, nowMs);
                aiTryCast(*tr, tr, SPELL_TOXIN, 0x2u, 100, nowMs);
            }
            v.toxinDue.erase(v.toxinDue.begin() + (long)i);
        }
        if (v.phase == 1 && !v.shatter && nowMs >= v.frozenEnd) { v.phase = 0; v.hits = 0; }   // the freeze wore off
        if (v.phase == 1 && v.shatter) {   // Viscidus Explode: globs (one per 5 %), he is gone till they are dead or back
            v.shatter = false;
            removeAurasOf(*vs, SPELL_FREEZE, nowMs);
            if (pctOf(*vs) < 5.0f) { applyDamage(*vs, *vs, vs->hp + 1, 0, 6, nowMs); }
            else {
                v.phase = 2; v.hits = 0; v.globSpeedAt = nowMs + 4000;
                const int n = (int)(pctOf(*vs) / 5.0f);
                for (int i = 0; i < n; ++i) {   // boss_viscidus JustSummoned: the globs spawn on a 52 yd circle around the room's centre
                    const float ang = 6.2831853f * (float)i / (float)n;
                    if (Entity* g = summonCreature(NPC_GLOB, kViscidusCenter[0] + std::cos(ang) * 52.0f, kViscidusCenter[1] + std::sin(ang) * 52.0f, kViscidusCenter[2], 0, 0, nowMs)) {
                        v.globs.push_back(g->guid);
                        Brain& gb = brain(*g, nowMs); gb.meleeAttack = false; gb.combatMovement = false;
                        g->speed = 1.0f;   // (slow, then faster: SPELL_GLOB_SPEED)
                        moveToward(*g, kViscidusCenter[0], kViscidusCenter[1], nowMs, 1.0f);
                    }
                }
                vs->unitFlags |= FLAG_NOT_SELECTABLE | FLAG_PASSIVE;
                emit(SimEvent::UnitField, vs->guid, 0, UF_FLAGS, (int32_t)vs->unitFlags, 0, 0);
                brain(*vs, nowMs).meleeAttack = false;
                aqMove(*vs, kViscidusCenter[0], kViscidusCenter[1], kViscidusCenter[2], 1.68f);
            }
        }
        if (v.phase == 2) {
            for (size_t i = 0; i < v.globs.size();) {   // a glob that reaches the middle rejoins him
                Entity* g = entity(v.globs[i]);
                if (!g || !g->alive()) { v.globs.erase(v.globs.begin() + (long)i); continue; }
                if (std::hypot(g->x - kViscidusCenter[0], g->y - kViscidusCenter[1]) < 3.0f) { g->despawnMs = nowMs + 650; v.globs.erase(v.globs.begin() + (long)i); continue; }
                g->victim = g->target = 0;
                if (nowMs >= v.globSpeedAt) g->speed = std::min(7.0f, g->speed + 0.25f);
                moveToward(*g, kViscidusCenter[0], kViscidusCenter[1], nowMs, 1.0f);
                ++i;
            }
            if (nowMs >= v.globSpeedAt) v.globSpeedAt = nowMs + 1000;
            if (v.globs.empty()) {   // ResetViscidusState
                v.phase = 0;
                vs->unitFlags &= ~(FLAG_NOT_SELECTABLE | FLAG_PASSIVE);
                emit(SimEvent::UnitField, vs->guid, 0, UF_FLAGS, (int32_t)vs->unitFlags, 0, 0);
                brain(*vs, nowMs).meleeAttack = true;
                aqResetThreat(*vs);
            }
        }
    }

    // ---- the Twin Emperors
    Entity* vn = entity(a.veknilash); if (!vn || !vn->alive()) { vn = aqBossNear(NPC_VEKNILASH, 250.0f); a.veknilash = vn ? vn->guid : 0; }
    Entity* vl = entity(a.veklor); if (!vl || !vl->alive()) { vl = aqBossNear(NPC_VEKLOR, 250.0f); a.veklor = vl ? vl->guid : 0; }
    if ((vn && vn->victim && !vl) || (vl && vl->victim && !vn)) {   // Aggro: the brother comes too (from across the room)
        if (!vl) { vl = forceSpawn(NPC_VEKLOR, nowMs); a.veklor = vl ? vl->guid : 0; }
        if (!vn) { vn = forceSpawn(NPC_VEKNILASH, nowMs); a.veknilash = vn ? vn->guid : 0; }
    }
    if (vn && vl && (vn->victim || vl->victim)) {
        if (!vn->victim) if (Entity* t = raidVictim()) sendAt(*vn, *t);   // (they come together)
        if (!vl->victim) if (Entity* t = raidVictim()) sendAt(*vl, *t);
        const bool frozen = nowMs < a.twinFrozen;
        // remainders 26 (D3): the emperors enrage at 60 minutes (ENRAGE_TIMER, per emperor;
        // CheckEnrage waits out the teleport freeze, then force-applies Berserk 26662 and
        // re-arms for its 5 minute duration) - there was no enrage at all before
        {
            Entity* twins[2] = {vn, vl};
            for (int k = 0; k < 2; ++k) {
                if (!a.twinEnrageAt[k]) a.twinEnrageAt[k] = nowMs + 3600000;
                else if (nowMs >= a.twinEnrageAt[k] && !frozen && !hasAuraFrom(*twins[k], SPELL_TWINS_BERSERK)) {
                    aiTryCast(*twins[k], twins[k], SPELL_TWINS_BERSERK, 0x2u, 100, nowMs);
                    a.twinEnrageAt[k] = nowMs + 300000;
                }
            }
        }
        if (aqDue(a.tT[0], 30000, 40000, nowMs)) {   // the swap: each to the other's place, 2 s still, threat to the nearest
            const float x = vn->x, y = vn->y, z = vn->z;
            aqMove(*vn, vl->x, vl->y, vl->z, vn->o);
            aqMove(*vl, x, y, z, vl->o);
            aiTryCast(*vn, vn, SPELL_TWIN_TELEPORT_VISUAL, 0x2u, 100, nowMs);
            aiTryCast(*vl, vl, SPELL_TWIN_TELEPORT_VISUAL, 0x2u, 100, nowMs);
            for (Entity* e : {vn, vl}) {
                e->threatCount = 0; e->victim = e->target = 0;
                Entity* best = nullptr; float bd = 1e9f;
                if (player_->alive()) { best = player_; bd = dxy(*player_, *e); }
                for (Entity* b : bots_) if (b && b->alive() && dxy(*b, *e) < bd) { bd = dxy(*b, *e); best = b; }
                if (best) { addThreat(*e, best->guid, 3000); sendAt(*e, *best); }
            }
            a.twinFrozen = nowMs + 2000;
        }
        if (!frozen) {
            if (dxy(*vn, *vl) <= 60.0f && aqDue(a.tT[1], 1500, 1500, nowMs)) {   // Heal Brother, both ways
                aiTryCast(*vl, vn, SPELL_HEAL_BROTHER, 0x2u, 100, nowMs);
                aiTryCast(*vn, vl, SPELL_HEAL_BROTHER, 0x2u, 100, nowMs);
            }
            // Vek'nilash: Unbalancing Strike, Uppercut, Double Attack; Vek'lor: Shadow Bolt, Blizzard, Arcane Burst
            if (!hasAuraFrom(*vn, SPELL_DOUBLE_ATTACK)) aiTryCast(*vn, vn, SPELL_DOUBLE_ATTACK, 0x2u, 100, nowMs);
            if (Entity* v = entity(vn->victim)) {
                if (aqDue(a.tT[2], 8000, 18000, nowMs)) aiTryCast(*vn, v, SPELL_UNBALANCING_STRIKE, 0, 100, nowMs);
                if (inMeleeRange(*vn, *v) && aqDue(a.tT[3], 14000, 29000, nowMs)) aiTryCast(*vn, v, SPELL_UPPERCUT, 0, 100, nowMs);
            }
            if (Entity* v = entity(vl->victim)) {
                if (aqDue(a.tT[4], 1800, 2500, nowMs)) aiTryCast(*vl, v, SPELL_SHADOWBOLT, 0, 100, nowMs);
                if (aqDue(a.tT[5], 15000, 20000, nowMs)) if (Entity* t = raidVictim()) aiTryCast(*vl, t, SPELL_BLIZZARD, 0, 100, nowMs);
                if (dxy(*vl, *v) < 10.0f && aqDue(a.tT[6], 5000, 10000, nowMs)) aiTryCast(*vl, vl, SPELL_ARCANE_BURST, 0, 100, nowMs);
            }
            // the bugs: Vek'nilash mutates one (10-15 s), Vek'lor makes one explode (7-10 s)
            auto turnBug = [&](Entity& twin, uint32_t spell) {
                std::vector<Entity*> bugs;
                for (Entity& o : pool_)
                    if (o.used && o.objType == 3 && o.alive() && (o.entry == NPC_TWINS_SCARAB || o.entry == NPC_TWINS_SCORPION) && dxy(o, twin) <= 20.0f &&
                        !hasAuraFrom(o, SPELL_MUTATE_BUG) && !hasAuraFrom(o, SPELL_EXPLODE_BUG)) bugs.push_back(&o);
                if (bugs.empty()) return;
                Entity* b = bugs[rng_.below((uint32_t)bugs.size())];
                aiTryCast(*b, b, spell, 0x2u, 100, nowMs);
                b->faction = 14;
                emit(SimEvent::UnitField, b->guid, 0, 35, (int32_t)b->faction, 0, 0);
                if (spell == SPELL_MUTATE_BUG) { b->hp = (int32_t)b->maxHp; }
                if (Entity* t = raidVictim()) sendAt(*b, *t);
            };
            if (aqDue(a.tT[7], 10000, 15000, nowMs)) turnBug(*vn, SPELL_MUTATE_BUG);
            if (aqDue(a.tT[8], 7000, 10000, nowMs)) turnBug(*vl, SPELL_EXPLODE_BUG);
        } else { vn->moving = vl->moving = false; }
    } else if (vn || vl) { for (uint32_t& t : a.tT) t = 0; a.twinEnrageAt[0] = a.twinEnrageAt[1] = 0; a.twinFrozen = 0; }

    // ---- Princess Huhuran (boss_huhuran, remainders 34 D3): the extracted list carried
    // Wyvern Sting / Acid Spit / Noxious Poison on the script's timers, but her Frenzy
    // and her Berserk (under 31 % or five minutes in, Wyvern Sting stopping then) were
    // missing entirely. Hand-run the rotation; every timer rearms only on CAST_OK, as
    // upstream. Frenzy/Berserk spells ride the exporter wanted set for the bundle
    // rebuild if the shipped pack lacks them (the timer then stays expired, as CAST_OK
    // semantics want). Her 80 yd MoveInLineOfSight aggro (and the Bug Trio's
    // 60 yd) landed in remainders 53, beside Fankriss's 100 yd.
    if (Entity* hu = aqBossNear(NPC_HUHURAN, 200.0f)) {
        kdStripExtracted(*hu, SPELL_WYVERN_STING, nowMs);
        kdStripExtracted(*hu, SPELL_ACID_SPIT, nowMs);
        kdStripExtracted(*hu, SPELL_NOXIOUS_POISON, nowMs);
        if (hu->victim) {
            auto castDue = [&](uint32_t& at, uint32_t iLo, uint32_t iHi, uint32_t lo, uint32_t hi,
                               Entity* target, uint32_t spell, uint32_t flags = 0) {
                if (!at) { at = nowMs + iLo + rng_.below(iHi - iLo + 1); return false; }
                if (nowMs < at || !target) return false;
                if (aiTryCast(*hu, target, spell, flags, 100, nowMs) != 0) return false;
                at = nowMs + lo + rng_.below(hi - lo + 1);
                return true;
            };
            Entity* v = entity(hu->victim);
            // Frenzy only while the aura is down (upstream's timer underflows if it
            // expires under the aura; that slip is not reproduced - it stays expired)
            if (!hasAura(*hu, SPELL_HUH_FRENZY) &&
                castDue(a.huhT[0], 25000, 35000, 25000, 35000, hu, SPELL_HUH_FRENZY))
                aiSay(*hu, 7797, -1, nullptr);   // EMOTE_GENERIC_FRENZY_KILL
            if (!a.huhBerserk)   // no Wyvern Sting during the berserk; its timer waits
                castDue(a.huhT[1], 18000, 28000, 15000, 32000, v, SPELL_WYVERN_STING);
            castDue(a.huhT[2], 8000, 8000, 5000, 10000, v, SPELL_ACID_SPIT);
            {
                std::vector<Entity*> cand;
                for (int i = 0; i < hu->threatCount; ++i)
                    if (Entity* t = entity(hu->threat[i].who); t && t->alive()) cand.push_back(t);
                castDue(a.huhT[3], 10000, 20000, 12000, 24000,
                        cand.empty() ? nullptr : cand[rng_.below((uint32_t)cand.size())], SPELL_NOXIOUS_POISON);
            }
            if (!a.huhT[4]) a.huhT[4] = nowMs + 300000;
            if (a.huhBerserk) aiTryCast(*hu, hu, SPELL_HUH_BERSERK, 0x20u, 100, nowMs);   // CF_AURA_NOT_PRESENT
            else if (pctOf(*hu) < 31.0f || nowMs >= a.huhT[4]) {
                aiSay(*hu, 4428, -1, nullptr);   // EMOTE_GENERIC_BERSERK
                a.huhBerserk = true;
            }
        } else if (!hu->threatCount) {
            for (uint32_t& t : a.huhT) t = 0;
            a.huhBerserk = false;
        }
    }

    // ---- Battleguard Sartura and her Royal Guards (boss_sartura /
    // mob_sartura_royal_guard, remainders 34 D3): Cleave/Knockback and Whirlwind were
    // extracted, but the whirlwind phase (15 s her, 8 s a guard, the next one only
    // after it ends), the random aggro resets (every 3-7 s, 1-2 s while whirlwinding)
    // and her ten-minute hard enrage as a triggered cast in the whirlwind were not.
    // Her 20 % Enrage stays the extracted health event. The y > 1780 leash evades the
    // whole encounter, as upstream (dead guards respawn there; here the evade resets
    // the living, and a dead guard stays dead until the instance resets).
    {
        auto assignRandomThreat = [&](Entity& e) {
            std::vector<Entity*> cand;
            for (int i = 0; i < e.threatCount; ++i)
                if (Entity* t = entity(e.threat[i].who); t && t->alive()) cand.push_back(t);
            if (cand.empty()) return;
            Entity* t = cand[rng_.below((uint32_t)cand.size())];
            e.threatCount = 0; e.victim = e.target = 0;
            addThreat(e, t->guid, 1000 + (int32_t)rng_.below(1001));
            sendAt(e, *t);
        };
        // one whirlwind-phase rotation: melee cast, whirlwind cast + phase end, aggro reset
        auto whirlwindRotation = [&](Entity& e, auto& t, uint32_t meleeSpell, bool meleeOnly,
                                     uint32_t meleeILo, uint32_t meleeIHi, uint32_t meleeLo, uint32_t meleeHi,
                                     uint32_t wwSpell, uint32_t wwILo, uint32_t wwIHi, uint32_t wwPhase,
                                     uint32_t wwNextLo, uint32_t wwNextHi) {
            Entity* v = entity(e.victim);
            if (t[2]) {   // in the whirlwind: aggro resets often, no melee cast
                if (nowMs >= t[3]) { assignRandomThreat(e); t[3] = nowMs + 1000 + rng_.below(1001); }
                if (nowMs >= t[2]) {
                    t[2] = 0;
                    t[1] = nowMs + wwNextLo + rng_.below(wwNextHi - wwNextLo + 1);
                    t[3] = nowMs + 3000 + rng_.below(4001);
                }
                return;
            }
            if (!t[1]) t[1] = nowMs + wwILo + rng_.below(wwIHi - wwILo + 1);
            else if (nowMs >= t[1] && aiTryCast(e, &e, wwSpell, 0, 100, nowMs) == 0) {
                assignRandomThreat(e);
                t[2] = nowMs + wwPhase;
                t[3] = nowMs + 1000 + rng_.below(1001);
            }
            if (!t[3]) t[3] = nowMs + 5000 + rng_.below(2501);
            else if (nowMs >= t[3]) { assignRandomThreat(e); t[3] = nowMs + 3000 + rng_.below(4001); }
            if (!t[0]) t[0] = nowMs + meleeILo + rng_.below(meleeIHi - meleeILo + 1);
            else if (nowMs >= t[0] && v && (!meleeOnly || inMeleeRange(e, *v)) &&
                     aiTryCast(e, v, meleeSpell, 0, 100, nowMs) == 0)
                t[0] = nowMs + meleeLo + rng_.below(meleeHi - meleeLo + 1);
        };
        Entity* sar = aqBossNear(NPC_SARTURA, 250.0f);
        std::vector<Entity*> guards;
        for (Entity& e : pool_)
            if (e.used && e.objType == 3 && e.alive() && e.entry == NPC_ROYAL_GUARD && !e.summoned) guards.push_back(&e);
        if (sar) {
            kdStripExtracted(*sar, SPELL_SAR_CLEAVE, nowMs);
            kdStripExtracted(*sar, SPELL_SAR_WHIRLWIND, nowMs);
            kdStripExtracted(*sar, SPELL_SAR_ENRAGE_HARD, nowMs);
            if (sar->victim) {
                naxxZone(*sar);   // SetInCombatWithZone on the pull
                whirlwindRotation(*sar, a.sarT, SPELL_SAR_CLEAVE, false, 4000, 4000, 3000, 4000,
                                  SPELL_SAR_WHIRLWIND, 8000, 12000, 15000, 5000, 10000);
                // Enrage under 20 % is hand-run too (the extracted health event only
                // lands where the database gave her no AI of its own)
                if (pctOf(*sar) <= 20.0f && !hasAura(*sar, 26527) &&
                    aiTryCast(*sar, sar, 26527, a.sarT[2] ? 0x2u : 0, 100, nowMs) == 0)
                    aiSay(*sar, 2384, -1, nullptr);   // EMOTE_ENRAGE
                if (!a.sarHardAt) a.sarHardAt = nowMs + 600000;
                else if (!a.sarHardEnraged && nowMs >= a.sarHardAt &&
                         aiTryCast(*sar, sar, SPELL_SAR_ENRAGE_HARD, a.sarT[2] ? 0x2u : 0, 100, nowMs) == 0) {
                    aiSay(*sar, 4428, -1, nullptr);   // EMOTE_ENRAGEHARD
                    a.sarHardEnraged = true;
                }
            } else if (!sar->threatCount) {
                for (uint32_t& t : a.sarT) t = 0;
                a.sarHardAt = 0; a.sarHardEnraged = false;
            }
        }
        for (Entity* g : guards) {
            kdStripExtracted(*g, SPELL_GUARD_KNOCKBACK, nowMs);
            kdStripExtracted(*g, SPELL_GUARD_WHIRLWIND, nowMs);
            if (g->victim) {
                naxxZone(*g);
                whirlwindRotation(*g, a.guardT[g->guid], SPELL_GUARD_KNOCKBACK, true, 6000, 12000, 8000, 14000,
                                  SPELL_GUARD_WHIRLWIND, 8000, 10000, 8000, 2000, 6000);
            } else if (!g->threatCount) a.guardT.erase(g->guid);
        }
        // the leash: dragged past y 1780, the encounter evades (checked on their timers
        // upstream; every tick here reaches the same state)
        auto leashCheck = [&](Entity* e) { return e && e->victim && e->y > 1780.0f; };
        bool leash = leashCheck(sar);
        for (Entity* g : guards) leash = leash || leashCheck(g);
        if (leash) {
            if (sar && sar->alive()) aiEnterEvade(*sar, brain(*sar, nowMs), nowMs);
            for (Entity* g : guards) aiEnterEvade(*g, brain(*g, nowMs), nowMs);
        }
    }

    // ---- Ouro (rooted; Sweep, Sand Blast; under the sand every 90 s or when no one is in reach)
    if (Entity* ou = entity(a.ouro); ou && ou->alive() && ou->entry == NPC_OURO) {
        Brain& ob = brain(*ou, nowMs);
        ob.combatMovement = false;
        if (!a.ouroUnder && (ou->victim || ou->threatCount)) {
            naxxZone(*ou);
            if (!a.ouroNoMelee) { a.ouroNoMelee = nowMs + 10000; a.ouroGrace = nowMs + 10000; }
            Entity* v = entity(ou->victim);
            if (aqDue(a.oT[0], 20500, 20500, nowMs)) aiTryCast(*ou, ou, SPELL_SWEEP, 0, 100, nowMs);
            if (v && aqDue(a.oT[1], 20000, 25000, nowMs)) {
                aiTryCast(*ou, v, SPELL_SANDBLAST, 0, 100, nowMs);
                for (int i = 0; i < ou->threatCount; ++i) if (ou->threat[i].who == v->guid) ou->threat[i].value = 0;
            }
            if (!a.ouroBerserk && pctOf(*ou) < 20.0f) { aiTryCast(*ou, ou, SPELL_OURO_BERSERK, 0x2u, 100, nowMs); a.ouroBerserk = true; }
            const bool reach = v && inMeleeRange(*ou, *v);
            if (reach) a.ouroNoMelee = nowMs + std::max<uint32_t>(3000, a.ouroGrace > nowMs ? a.ouroGrace - nowMs : 0);
            if (a.ouroBerserk) {
                if (aqDue(a.oT[2], 10000, 10000, nowMs))
                    if (Entity* t = raidVictim()) if (Entity* m = summonCreature(NPC_DIRT_MOUND, t->x, t->y, t->z, 0, 0, nowMs)) sendAt(*m, *t);
                if (!reach && aqDue(a.oT[3], 2000, 2000, nowMs)) if (Entity* t = raidVictim()) aiTryCast(*ou, t, SPELL_BOULDER, 0, 100, nowMs);
            } else if ((a.ouroSubmergeAt && nowMs >= a.ouroSubmergeAt) || (!reach && a.ouroNoMelee && nowMs >= a.ouroNoMelee)) {
                // Submerge: five mounds, a trigger following someone; 30 s under
                aiTryCast(*ou, ou, SPELL_SUBMERGE_VISUAL, 0x2u, 100, nowMs);
                ou->unitFlags |= FLAG_NOT_SELECTABLE;
                emit(SimEvent::UnitField, ou->guid, 0, UF_FLAGS, (int32_t)ou->unitFlags, 0, 0);
                ob.meleeAttack = false;
                for (int i = 0; i < 5; ++i)
                    if (Entity* t = raidVictim()) if (Entity* m = summonCreature(NPC_DIRT_MOUND, t->x + (float)i, t->y, t->z, 0, 0, nowMs)) { a.mounds.push_back(m->guid); sendAt(*m, *t); }
                a.ouroFollow = raidVictim() ? raidVictim()->guid : 0;
                a.ouroUnder = true;
                a.ouroUpAt = nowMs + 30000;
            }
            if (!a.ouroSubmergeAt) a.ouroSubmergeAt = nowMs + 90000;
        } else if (a.ouroUnder && nowMs >= a.ouroUpAt) {   // up again by the one the trigger followed; Ground Rupture within 20 yd
            Entity* t = entity(a.ouroFollow);
            if (!t || !t->alive()) t = raidVictim();
            if (t) aqMove(*ou, t->x, t->y, t->z, ou->o);
            removeAurasOf(*ou, SPELL_SUBMERGE_VISUAL, nowMs);
            ou->unitFlags &= ~FLAG_NOT_SELECTABLE;
            emit(SimEvent::UnitField, ou->guid, 0, UF_FLAGS, (int32_t)ou->unitFlags, 0, 0);
            ob.meleeAttack = true;
            aiTryCast(*ou, ou, SPELL_BIRTH, 0x2u, 100, nowMs);
            std::vector<Entity*> g;
            if (player_->alive()) g.push_back(player_);
            for (Entity* b : bots_) if (b && b->alive()) g.push_back(b);
            for (Entity* m : g) if (dxy(*m, *ou) < 20.0f) aiTryCast(*ou, m, SPELL_GROUND_RUPTURE, 0x2u, 100, nowMs);
            for (uint64_t m : a.mounds) if (Entity* me = entity(m)) me->despawnMs = nowMs + 1;
            a.mounds.clear();
            a.ouroUnder = false;
            a.ouroSubmergeAt = nowMs + 90000;
            a.ouroGrace = nowMs + 10000;
            a.ouroNoMelee = nowMs + 10000;
            a.oT[0] = a.oT[1] = 0;
            aqResetThreat(*ou);
        }
        if (!a.ouroUnder && !ou->victim && !ou->threatCount && (ob.evading || !ob.inCombat)) {
            // (not the tick he rises: threat is clear then too, but inCombat still stands;
            // evading alone is not enough - creature AI clears it at home before this tick)
            // remainders 26 (D3): boss_ouro Reset - Sweep/Sand Blast timers, the berserk
            // latch and the submerge clock re-seed; before, an evaded Ouro re-pulled with
            // expired timers (instant Sweep, instant submerge) and never berserked again
            // because the latch stayed set after the aura was cleared at reset
            a.oT[0] = a.oT[1] = a.oT[2] = a.oT[3] = 0;
            a.ouroBerserk = false; a.ouroSubmergeAt = 0; a.ouroNoMelee = 0; a.ouroGrace = 0;
        }
        if (!raidVictim()) {   // a wipe: back under for good (JustReachedHome: it despawns, the spawner waits again)
            for (uint64_t m : a.mounds) if (Entity* me = entity(m)) me->despawnMs = nowMs + 1;
            a.mounds.clear();
            ou->despawnMs = nowMs + 2000;
            a.ouro = 0; a.ouroUnder = false; a.ouroBerserk = false; a.ouroSubmergeAt = 0;
            inst_.ouroWiped = true;
        }
    }
}

}  // namespace offline
}  // namespace w3n
