// offline_dragons.cpp - the four Dragons of Nightmare (vMaNGOS scripts/world/dragons_of_nightmare: boss_dragon_of_nightmare,
// boss_ysondre / boss_lethon / boss_emeriss / boss_taerar, npc_dream_fog, npc_spirit_shade, npc_shade_of_taerar,
// npc_demented_druid, go_putrid_shroom):
//   all four: Mark of Nature at the pull, Aura of Nature every 3-5 s (a target with the mark is stunned: SpellEffects
//   EffectDummy 25044), Seeping Fog (two Dream Fogs, left and right, every 2 min), Noxious Breath, Tail Sweep, and the
//   pull to the dragon of whoever it cannot reach for 6 s; the special ability at 75 / 50 / 25 % of health;
//   Ysondre: Lightning Wave, a flock of Demented Druid spirits; Lethon: the Shadow Bolt Whirl (eight cones, one every
//   5 s), Draw Spirit and the Spirit Shades that run to him and heal him; Emeriss: Emeriss Aura (a death in it leaves a
//   Putrid Mushroom), Volatile Infection, Corruption of the Earth; Taerar: Arcane Blast, Bellowing Roar, and at the
//   thresholds he banishes himself for three Shades of Taerar (all three dead - he is back).
//   Dying under the Mark of Nature leaves the "weakened by death" mark that Aura of Nature uses (SpellAuras 25042).
//
// In-house: the data gives Draw Spirit no radius (it falls to the spell's own range, 0 yd), so it reaches the whole group
// within 100 yd; the shades appear at once instead of invisible for 2.5 s; the cones are chosen here (the engine has no
// "in cone 54" target type). Event 66 (HardcodedEvents::DragonsOfNightmare) is modelled below: the saved permutation
// decides which dragon stands at each spawn, and once all four are dead the event stops after its 20 checks and the
// dragons stay away for a rolled 4-7 days. Upstream's check cadence is the game-event scheduler's; here one check a
// minute is used, so the 20 checks are a 20-minute loot window. A partial kill is session state only (open-world
// deaths are not persisted), so logging out with some dragons alive brings the dead ones back on the next login.
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>
#include <ctime>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t NPC_YSONDRE = 14887, NPC_LETHON = 14888, NPC_EMERISS = 14889, NPC_TAERAR = 14890;
constexpr uint32_t NPC_DREAM_FOG = 15224, NPC_DRUID = 15260, NPC_SPIRIT_SHADE = 15261, NPC_SHADE_OF_TAERAR = 15302;
constexpr uint32_t GO_PUTRID_SHROOM = 180517;
constexpr uint32_t SPELL_NOXIOUS_BREATH = 24818, SPELL_TAIL_SWEEP = 15847, SPELL_MARK_OF_NATURE = 25041, SPELL_AURA_OF_NATURE = 25044,
                   SPELL_MARK_PERIODIC = 25042, SPELL_MARK_DEAD = 25040, SPELL_AURA_STUN = 25043, SPELL_DREAM_FOG_AURA = 24777,
                   SPELL_EMERISS_AURA = 24906, SPELL_VOLATILE_INFECTION = 24928, SPELL_CORRUPTION = 24910,
                   SPELL_DRAW_SPIRIT = 24811, SPELL_DARK_OFFERING = 24804, SPELL_ARCANE_BLAST = 24857, SPELL_BELLOWING_ROAR = 22686,
                   SPELL_SELF_STUN = 24883, SPELL_ACID_BREATH = 24839, SPELL_POISON_CLOUD = 24840, SPELL_LIGHTNING_WAVE = 24819,
                   SPELL_CURSE_OF_THORNS = 16247, SPELL_MOONFIRE = 24957, SPELL_SILENCE = 6726;
constexpr uint32_t kWhirl[8] = {24820, 24821, 24822, 24823, 24835, 24836, 24837, 24838};   // Aura::PeriodicTick: spellForTick[ticks % 8]
constexpr uint32_t CF_TRIGGERED = 0x2u, CF_AURA_NOT_PRESENT = 0x20u;
constexpr uint32_t UF_FLAGS = 46, FLAG_NOT_SELECTABLE = 0x02000000u;
constexpr float kPi = 3.14159265f;

inline bool isDragon(uint32_t e) { return e >= NPC_YSONDRE && e <= NPC_TAERAR; }
inline float pctOf(const Entity& e) { return e.maxHp ? 100.0f * (float)e.hp / (float)e.maxHp : 0.0f; }
inline float normAngle(float a) { while (a > kPi) a -= 2 * kPi; while (a < -kPi) a += 2 * kPi; return a; }
}  // namespace


// ---------------------------------------------------------------- event 66: the rotation (HardcodedEvents.cpp)
namespace {
constexpr uint32_t VAR_REQ_UPDATE = 30001, VAR_RESP_TIME = 30002, VAR_PERM_1 = 30004;
constexpr uint32_t kDragonSpawns[4] = {NPC_YSONDRE, NPC_LETHON, NPC_EMERISS, NPC_TAERAR};
int dragonSlot(uint32_t spawnEntry) {
    for (int i = 0; i < 4; ++i) if (kDragonSpawns[i] == spawnEntry) return i;
    return -1;
}
}  // namespace

bool World::dragonEventActiveAt(int64_t unixNow) const {
    auto it = savedVariables_.find(VAR_RESP_TIME);
    return it == savedVariables_.end() || (int64_t)it->second <= unixNow;
}

uint32_t World::dragonPermutedEntry(uint32_t spawnEntry) const {
    const int slot = dragonSlot(spawnEntry);
    if (slot < 0) return spawnEntry;
    uint32_t perm[4];
    for (int i = 0; i < 4; ++i) {
        auto it = savedVariables_.find(VAR_PERM_1 + (uint32_t)i);
        perm[i] = it == savedVariables_.end() ? 0 : it->second;
        if (!isDragon(perm[i])) return spawnEntry;   // unset / corrupt: each stands as itself (upstream's perm 0)
        for (int j = 0; j < i; ++j) if (perm[j] == perm[i]) return spawnEntry;
    }
    return perm[slot];
}

void World::applyDragonPermutation(Entity& e) {
    if (!data_ || e.objType != 3 || e.summoned || (e.guid >> 48) != 0xF130) return;
    const uint32_t idx = (uint32_t)(e.guid & 0xFFFFFF);
    if (idx < 1 || idx > data_->spawns.size()) return;
    const uint32_t spawnEntry = data_->spawns[idx - 1].entry;
    if (!isDragon(spawnEntry)) return;
    const uint32_t want = dragonPermutedEntry(spawnEntry);
    if (e.entry != want) updateCreatureEntry(e, want);
}

void World::dragonEventCheck(uint32_t nowMs, int64_t unixNow) {
    DragonEventState& ev = dragonEvent_;
    if (!ev.initialized) { ev.initialized = true; ev.away = !dragonEventActiveAt(unixNow); }
    if (ev.away) {
        if (dragonEventActiveAt(unixNow)) {   // the rolled absence is over: they return, permuted
            ev.away = false;
            for (bool& d : ev.dead) d = false;
            nextActivationMs_ = 0;
        }
        return;
    }
    // a dragon seen alive at its spawn is not dead, whatever an earlier session state said
    if (data_) for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || e.summoned || !e.alive() || (e.guid >> 48) != 0xF130) continue;
        const uint32_t idx = (uint32_t)(e.guid & 0xFFFFFF);
        if (idx >= 1 && idx <= data_->spawns.size())
            if (int slot = dragonSlot(data_->spawns[idx - 1].entry); slot >= 0) ev.dead[slot] = false;
    }
    for (bool d : ev.dead) if (!d) return;   // any alive: the event runs on (respawns forced to maximum upstream)
    uint32_t& counter = savedVariables_[VAR_REQ_UPDATE];
    if (!counter) counter = 20;              // DEF_STOP_DELAY
    if (--counter) return;
    uint32_t perm[4] = {NPC_LETHON, NPC_EMERISS, NPC_YSONDRE, NPC_TAERAR};   // PermutateDragons' starting order
    for (int i = 3; i > 0; --i) std::swap(perm[i], perm[rng_.below((uint32_t)i + 1)]);
    for (int i = 0; i < 4; ++i) savedVariables_[VAR_PERM_1 + (uint32_t)i] = perm[i];
    savedVariables_[VAR_RESP_TIME] = (uint32_t)(unixNow + (4 + (int64_t)rng_.below(4)) * 86400);
    counter = 20;
    ev.away = true;
    nextActivationMs_ = 0;   // the corpses / any standing dragon go with the event
    (void)nowMs;
}

// ---------------------------------------------------------------- Aura of Nature (SpellEffects EffectDummy 25044)
bool World::dragonScriptEffect(Entity& caster, const SpellInfo& s, int k, Entity* t, uint32_t nowMs) {
    (void)caster;
    if (s.id != SPELL_AURA_OF_NATURE || k != 0 || !t) return false;
    if (hasAuraFrom(*t, SPELL_MARK_DEAD)) castSpell(*t, SPELL_AURA_STUN, t->guid, nullptr, nowMs, true, 0);   // the mark: stunned
    if (t->standState) setStandState(*t, 0);
    return true;
}

// ---------------------------------------------------------------- a death under the dragons' marks (SpellAuras AURA_REMOVE_BY_DEATH)
void World::dragonPlayerDied(Entity& e, bool emerissAura, bool markOfNature, uint32_t nowMs) {
    if (emerissAura)   // 24904 Summon Putrid Mushroom: a trap object where it fell, gone after go_putrid_shroom's 2 min + 1 s
        summonObject(GO_PUTRID_SHROOM, e.x, e.y, e.z, e.o, 121000, nowMs);
    if (markOfNature) castSpell(e, SPELL_MARK_DEAD, e.guid, nullptr, nowMs, true, 0);   // "weakened by death": Aura of Nature's mark
}

// ---------------------------------------------------------------- deaths: Shades of Taerar count, the rest are bookkeeping
void World::dragonDied(Entity& e, uint32_t nowMs) {
    if (e.entry == NPC_SHADE_OF_TAERAR) {
        for (auto& kv : dragons_) {
            DragonState& s = kv.second;
            auto it = std::find(s.shades.begin(), s.shades.end(), e.guid);
            if (it == s.shades.end()) continue;
            if (++s.shadesDead >= 3) {   // SummonedCreatureJustDied: the third is down - Taerar is back, his guardians go
                Entity* d = entity(kv.first);
                if (d && d->alive()) {
                    removeAurasOf(*d, SPELL_SELF_STUN, nowMs);
                    d->unitFlags &= ~FLAG_NOT_SELECTABLE;
                    emit(SimEvent::UnitField, d->guid, 0, UF_FLAGS, (int32_t)d->unitFlags, 0, 0);
                }
                s.shadesUntil = 0; s.shadesDead = 0;
                for (uint64_t g : s.shades) if (Entity* x = entity(g); x && x->alive()) x->despawnMs = nowMs + 1;   // RemoveGuardians
                s.shades.clear();
            }
            return;
        }
        return;
    }
    if (isDragon(e.entry)) {
        if (data_ && !e.summoned && (e.guid >> 48) == 0xF130) {   // event 66 counts spawn deaths, not summons
            const uint32_t idx = (uint32_t)(e.guid & 0xFFFFFF);
            if (idx >= 1 && idx <= data_->spawns.size())
                if (int slot = dragonSlot(data_->spawns[idx - 1].entry); slot >= 0) dragonEvent_.dead[slot] = true;
        }
        auto it = dragons_.find(e.guid);
        if (it == dragons_.end()) return;
        DragonState& s = it->second;
        for (uint64_t g : s.druids) if (Entity* x = entity(g); x && x->alive()) x->despawnMs = nowMs + 30000;   // (TIMED_DESPAWN_OUT_OF_COMBAT)
        s.druids.clear();
        s.on = false;
    }
}

// ---------------------------------------------------------------- EnterEvadeMode (RemoveGuardians, the mark off, Taerar unbanished)
void World::dragonReset(Entity& d, DragonState& s, uint32_t nowMs) {
    auto drop = [&](std::vector<uint64_t>& v, uint32_t after) {
        for (uint64_t g : v) if (Entity* x = entity(g); x && x->alive()) x->despawnMs = nowMs + after;
        v.clear();
    };
    drop(s.fogs, 1); drop(s.shades, 1); drop(s.spirits, 1); drop(s.druids, 30000);
    if (d.alive()) {
        removeAurasOf(d, SPELL_MARK_OF_NATURE, nowMs);
        removeAurasOf(d, SPELL_SELF_STUN, nowMs);
        if (d.unitFlags & FLAG_NOT_SELECTABLE) {
            d.unitFlags &= ~FLAG_NOT_SELECTABLE;
            emit(SimEvent::UnitField, d.guid, 0, UF_FLAGS, (int32_t)d.unitFlags, 0, 0);
        }
    }
    s = DragonState();
}

// ---------------------------------------------------------------- the tick
void World::tickDragons(uint32_t nowMs) {
    if (nowMs >= dragonEvent_.nextCheckMs) {   // one event-66 check a minute (see the header note)
        dragonEvent_.nextCheckMs = nowMs + 60000;
        dragonEventCheck(nowMs, (int64_t)std::time(nullptr));
    }
    if (!player_) return;
    const std::vector<Entity*> group = naxxGroup();
    auto rnd = [&](uint32_t lo, uint32_t hi) { return lo + rng_.below(hi - lo + 1); };
    auto randomTarget = [&]() -> Entity* {   // SelectAttackingTarget(RANDOM, SELECT_FLAG_PLAYER_NOT_GM) from the threat list
        return group.empty() ? nullptr : group[rng_.below((uint32_t)group.size())];
    };
    auto spawnAt = [&](uint32_t entry, const Entity& d, float angle, float dist, uint32_t life) -> Entity* {
        return summonCreature(entry, d.x + std::cos(angle) * dist, d.y + std::sin(angle) * dist, d.z, d.o, life, nowMs);
    };
    for (Entity& d : pool_) {
        if (!d.used || d.objType != 3 || !isDragon(d.entry)) continue;
        auto sit = dragons_.find(d.guid);
        DragonState* sp = sit == dragons_.end() ? nullptr : &sit->second;
        const bool fighting = d.alive() && (d.victim || d.threatCount) && !brain(d, nowMs).evading;
        if (!fighting) {
            if (sp && sp->on) dragonReset(d, *sp, nowMs);
            continue;
        }
        DragonState& s = dragons_[d.guid];
        const uint32_t dt = s.last ? std::min<uint32_t>(nowMs - s.last, 250) : 0;
        s.last = nowMs;
        Entity* victim = entity(d.victim);
        // ---- the pull: Aggro (Mark of Nature, the yell and the dragon's own opening spell)
        if (!s.on) {
            s.on = true;
            s.counter = 1;
            s.aura = 0; s.fog = nowMs + 20000; s.breath = nowMs + rnd(7000, 10000); s.tail = nowMs + 10000; s.noReach = 0;
            aiTryCast(d, &d, SPELL_MARK_OF_NATURE, CF_TRIGGERED | CF_AURA_NOT_PRESENT, 100, nowMs);
            switch (d.entry) {
                case NPC_YSONDRE: aiSay(d, 10880, -1, nullptr); s.t[0] = nowMs + rnd(10000, 13000); break;
                case NPC_LETHON: aiSay(d, 10883, -1, nullptr); s.t[0] = nowMs + 5000; s.whirlTicks = 0; break;
                case NPC_EMERISS: aiSay(d, 10885, -1, nullptr); s.t[0] = 0; s.t[1] = nowMs + rnd(11000, 13000); break;
                default: aiSay(d, 10886, -1, nullptr); s.t[0] = nowMs + rnd(11000, 13000); s.t[1] = nowMs + rnd(27000, 30000); break;
            }
        }
        // ---- Taerar banished: nothing but the leash is kept (UpdateDragonAI returns false)
        const bool banished = d.entry == NPC_TAERAR && s.shadesUntil;
        if (banished) {
            if (nowMs >= s.shadesUntil) {   // DoUnbanish after 2 min
                removeAurasOf(d, SPELL_SELF_STUN, nowMs);
                d.unitFlags &= ~FLAG_NOT_SELECTABLE;
                emit(SimEvent::UnitField, d.guid, 0, UF_FLAGS, (int32_t)d.unitFlags, 0, 0);
                s.shadesUntil = 0; s.shadesDead = 0;
            }
        }
        // ---- Aura of Nature
        if (!banished && nowMs >= s.aura && aiTryCast(d, &d, SPELL_AURA_OF_NATURE, 0, 100, nowMs) == 0) s.aura = nowMs + rnd(3000, 5000);
        // ---- the special ability at 75 / 50 / 25 %
        if (!banished && pctOf(d) < 100.0f - (float)s.counter * 25.0f) {
            bool done = false;
            switch (d.entry) {
                case NPC_EMERISS:
                    if (aiTryCast(d, &d, SPELL_CORRUPTION, 0, 100, nowMs) == 0) { aiSay(d, 10884, -1, nullptr); done = true; }
                    break;
                case NPC_LETHON:
                    if (aiTryCast(d, &d, SPELL_DRAW_SPIRIT, 0, 100, nowMs) == 0) {
                        aiSay(d, 10882, -1, nullptr);
                        for (Entity* m : group)   // Draw Spirit's hit: a Spirit Shade in the player's likeness, for Lethon
                            if (std::hypot(m->x - d.x, m->y - d.y) <= 100.0f)
                                if (Entity* sh = summonCreature(NPC_SPIRIT_SHADE, m->x, m->y, m->z, m->o, 60000, nowMs)) {
                                    sh->displayId = m->displayId;
                                    emit(SimEvent::UnitField, sh->guid, 0, 131, (int32_t)m->displayId, 0, 0);   // UNIT_FIELD_DISPLAYID
                                    sh->unitFlags |= 0x2u;   // passive: it does not fight
                                    emit(SimEvent::UnitField, sh->guid, 0, UF_FLAGS, (int32_t)sh->unitFlags, 0, 0);
                                    dragonAux_[sh->guid] = {nowMs + 2500, 0, 0, 0};
                                    s.spirits.push_back(sh->guid);
                                }
                        done = true;
                    }
                    break;
                case NPC_TAERAR:
                    if (aiTryCast(d, &d, SPELL_SELF_STUN, 0, 100, nowMs) == 0) {
                        // Summon Shade of Taerar left / right / front (24841 / 24842 / 24843); selectable no more for 2 min
                        const float ang[3] = {d.o + kPi / 2, d.o - kPi / 2, d.o};
                        for (int i = 0; i < 3; ++i)
                            if (Entity* sh = spawnAt(NPC_SHADE_OF_TAERAR, d, ang[i], 6.0f, 0)) {
                                s.shades.push_back(sh->guid);
                                dragonAux_[sh->guid] = {nowMs + rnd(10000, 12000), nowMs + rnd(8000, 15000), 0, 0};
                                if (Entity* t = randomTarget()) sendAt(*sh, *t);
                            }
                        d.unitFlags |= FLAG_NOT_SELECTABLE;
                        emit(SimEvent::UnitField, d.guid, 0, UF_FLAGS, (int32_t)d.unitFlags, 0, 0);
                        aiSay(d, 10887, -1, nullptr);
                        s.shadesUntil = nowMs + 120000; s.shadesDead = 0;
                        done = true;
                    }
                    break;
                default: {   // Ysondre: Summon Demented Druid Spirit, 3 to 15 of them (0.75 a player)
                    uint8_t n = (uint8_t)group.size();
                    uint8_t amount = n < 20 ? (uint8_t)(n * 0.75f) : 15;
                    if (amount < 3) amount = 3;
                    for (uint8_t i = 0; i < amount; ++i)
                        if (Entity* dr = summonCreature(NPC_DRUID, d.x, d.y, d.z, d.o, 0, nowMs)) {
                            s.druids.push_back(dr->guid);
                            dragonAux_[dr->guid] = {nowMs + rnd(4000, 10000), nowMs + rnd(1000, 5000), nowMs + rnd(5000, 12000), 0};
                            if (Entity* t = randomTarget()) sendAt(*dr, *t);
                        }
                    aiSay(d, 10881, -1, nullptr);
                    done = true;
                    break;
                }
            }
            if (done) ++s.counter;
        }
        if (!banished) {
            // ---- the dragon's own spells (UpdateDragonAI)
            switch (d.entry) {
                case NPC_YSONDRE:
                    if (nowMs >= s.t[0]) if (Entity* t = randomTarget()) if (aiTryCast(d, t, SPELL_LIGHTNING_WAVE, 0, 100, nowMs) == 0) s.t[0] = nowMs + rnd(8000, 12000);
                    break;
                case NPC_EMERISS:
                    if (nowMs >= s.t[0] && aiTryCast(d, &d, SPELL_EMERISS_AURA, 0, 100, nowMs) == 0) s.t[0] = nowMs + 10000;
                    if (nowMs >= s.t[1]) if (Entity* t = randomTarget()) if (aiTryCast(d, t, SPELL_VOLATILE_INFECTION, CF_AURA_NOT_PRESENT, 100, nowMs) == 0) s.t[1] = nowMs + rnd(10000, 16000);
                    break;
                case NPC_LETHON:   // Aura::PeriodicTick 24834: every 5 s the next of the eight cones
                    if (nowMs >= s.t[0]) {
                        s.t[0] += 5000;
                        if (s.t[0] <= nowMs) s.t[0] = nowMs + 5000;
                        const uint32_t sp2 = kWhirl[s.whirlTicks % 8];
                        const float angle = (float)(s.whirlTicks % 8 < 4 ? (int)(s.whirlTicks % 8) : (int)(s.whirlTicks % 8) - 8) * kPi / 4.0f;
                        ++s.whirlTicks;
                        const SpellInfo* si = data_ ? data_->spellInfo(sp2) : nullptr;
                        const float radius = si && data_->radius(*si, 0) > 0 ? data_->radius(*si, 0) : 60.0f;
                        for (Entity* m : group) {
                            if (std::hypot(m->x - d.x, m->y - d.y) > radius) continue;
                            const float rel = normAngle(std::atan2(m->y - d.y, m->x - d.x) - (d.o + angle));
                            if (std::fabs(rel) <= kPi / 3.0f)   // HasInArc(2 pi / 3, angle)
                                castSpell(d, sp2, m->guid, nullptr, nowMs, true, 0);
                        }
                    }
                    break;
                default:
                    if (nowMs >= s.t[0]) if (Entity* t = randomTarget()) if (aiTryCast(d, t, SPELL_ARCANE_BLAST, 0, 100, nowMs) == 0) s.t[0] = nowMs + rnd(10000, 16000);
                    if (nowMs >= s.t[1] && aiTryCast(d, &d, SPELL_BELLOWING_ROAR, 0, 100, nowMs) == 0) s.t[1] = nowMs + rnd(25000, 28000);
                    break;
            }
            // ---- Summon Player: not in reach (or sight) for 6 s - the dragon draws him in
            if (victim && victim->alive() && (!inMeleeRange(d, *victim) || !lineOfSight(d, *victim))) {
                s.noReach += dt;
                if (s.noReach > 6000) {
                    const float a = d.o;
                    const float tx = d.x + std::cos(a) * 3.0f, ty = d.y + std::sin(a) * 3.0f;
                    if (victim == player_) teleport_ = Teleport{currentMap(), tx, ty, d.z, a + kPi, true};
                    else if (victim->bot) setPosition(*victim, tx, ty, d.z, a + kPi);
                    s.noReach = 0;
                }
            } else s.noReach = 0;
            // ---- Seeping Fog: two Dream Fogs, to the left and the right, every 2 min 0.3 s
            if (nowMs >= s.fog) {
                for (float a : {d.o + kPi / 2, d.o - kPi / 2})
                    if (Entity* f = spawnAt(NPC_DREAM_FOG, d, a, 10.0f, 60000)) {
                        s.fogs.push_back(f->guid);
                        dragonAux_[f->guid] = {0, 0, 0, 0};
                    }
                s.fog = nowMs + 120300;
            }
            // ---- Noxious Breath, Tail Sweep
            if (nowMs >= s.breath && victim && aiTryCast(d, victim, SPELL_NOXIOUS_BREATH, 0, 100, nowMs) == 0) s.breath = nowMs + rnd(9000, 11000);
            if (nowMs >= s.tail && aiTryCast(d, &d, SPELL_TAIL_SWEEP, 0, 100, nowMs) == 0) s.tail = nowMs + rnd(6000, 8000);
        }
        // ---- the ones it summoned
        // Dream Fog (npc_dream_fog): its aura, and a new target from the dragon's threat every 6-10 s (4-8 s after touching it)
        for (uint64_t g : s.fogs) {
            Entity* f = entity(g);
            if (!f || !f->alive()) continue;
            auto& a = dragonAux_[g];
            if (!hasAuraFrom(*f, SPELL_DREAM_FOG_AURA)) aiTryCast(*f, f, SPELL_DREAM_FOG_AURA, CF_TRIGGERED | CF_AURA_NOT_PRESENT, 100, nowMs);
            if (nowMs >= a[0]) {
                Entity* t = randomTarget();
                if (t && t->guid != f->victim) {
                    f->threatCount = 0;
                    sendAt(*f, *t);
                    a[0] = nowMs + rnd(6000, 10000);
                } else if (!a[0]) a[0] = nowMs + 1000;
            }
            if (Entity* v = entity(f->victim); v && std::hypot(v->x - f->x, v->y - f->y) < 2.0f) a[0] = std::max(a[0], nowMs + rnd(4000, 8000));
        }
        // Spirit Shades (npc_spirit_shade): after 2.5 s to Lethon; within 5 yd - Dark Offering heals him, and it is gone
        for (uint64_t g : s.spirits) {
            Entity* sh = entity(g);
            if (!sh || !sh->alive()) continue;
            if (nowMs < dragonAux_[g][0]) continue;
            if (std::hypot(sh->x - d.x, sh->y - d.y) < 5.0f) {
                castSpell(*sh, SPELL_DARK_OFFERING, d.guid, nullptr, nowMs, true, 0);
                sh->despawnMs = nowMs + 300;
                dragonAux_[g][0] = 0xFFFFFFFFu;
            } else {
                Brain& b = brain(*sh, nowMs);
                b.scriptMove = 1; b.scriptX = d.x; b.scriptY = d.y; b.scriptZ = d.z;
            }
        }
        // Demented Druids (npc_demented_druid): Curse of Thorns, Moonfire, Silence
        for (uint64_t g : s.druids) {
            Entity* dr = entity(g);
            if (!dr || !dr->alive() || !dr->victim) continue;
            auto& a = dragonAux_[g];
            Entity* v = entity(dr->victim);
            if (nowMs >= a[0]) if (Entity* t = randomTarget(); t && !hasAuraFrom(*t, SPELL_CURSE_OF_THORNS))
                if (aiTryCast(*dr, t, SPELL_CURSE_OF_THORNS, CF_AURA_NOT_PRESENT, 100, nowMs) == 0) a[0] = nowMs + rnd(13000, 16000);
            if (nowMs >= a[1] && v && aiTryCast(*dr, v, SPELL_MOONFIRE, 0, 100, nowMs) == 0) a[1] = nowMs + rnd(3000, 6000);
            if (nowMs >= a[2]) {
                std::vector<Entity*> mana;
                for (Entity* m : group) if (m->powerType == 0 && m->maxPower) mana.push_back(m);
                if (!mana.empty()) {
                    Entity* t = mana[rng_.below((uint32_t)mana.size())];
                    if (aiTryCast(*dr, t, SPELL_SILENCE, CF_AURA_NOT_PRESENT, 100, nowMs) == 0) a[2] = nowMs + rnd(10000, 14000);
                }
            }
        }
        // Shades of Taerar (npc_shade_of_taerar): Acid Breath, Poison Cloud
        for (uint64_t g : s.shades) {
            Entity* sh = entity(g);
            if (!sh || !sh->alive() || !sh->victim) continue;
            auto& a = dragonAux_[g];
            if (nowMs >= a[0]) if (Entity* v = entity(sh->victim)) if (aiTryCast(*sh, v, SPELL_ACID_BREATH, 0, 100, nowMs) == 0) a[0] = nowMs + rnd(10000, 15000);
            if (nowMs >= a[1] && aiTryCast(*sh, sh, SPELL_POISON_CLOUD, 0, 100, nowMs) == 0) a[1] = nowMs + rnd(15000, 20000);
        }
    }
}

}  // namespace offline
}  // namespace w3n
