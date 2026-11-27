// offline_instances.cpp — WoWVita batch H: the raid encounters the database cannot run by itself, ported by hand from
// vMaNGOS's ScriptDev (src/scripts): Molten Core's Majordomo Executus and Ragnaros (instance_molten_core,
// boss_majordomo_executus, boss_ragnaros) and Onyxia's three phases (boss_onyxia). The rest of the bosses' timed casts
// and lines come from extract_boss_scripts.py (spell lists / EventAI in the pack); this file is the logic around them:
//   Molten Core: the seven rune bosses dead -> Majordomo and his eight Flamewakers come; Majordomo cannot die - when his
//     adds are dead he yields, the Cache of the Firelord appears, he goes to Ragnaros's lair and, talked to, summons
//     Ragnaros (who kills him). Ragnaros stays in his lava; three minutes into the fight he submerges and eight Sons of
//     Flame come up (90 s, or until they are dead). (Dousing the runes with Aqual Quintessence is not required here:
//     the bosses' deaths are enough.)
//   Onyxia: at 65 % she takes off (fireballs at random targets, Deep Breath, whelps from the two caves), at 40 % she
//     lands and Bellowing Roars (and fights as on the ground before).
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t kMapMC = 409, kMapOnyxia = 249;
constexpr uint32_t NPC_MAJORDOMO = 12018, NPC_RAGNAROS = 11502, NPC_FLAMEWAKER_HEALER = 11663, NPC_FLAMEWAKER_ELITE = 11664,
                   NPC_SON_OF_FLAME = 12143, NPC_ONYXIA = 10184, NPC_ONYXIAN_WHELP = 11262;
constexpr uint32_t GO_FIRELORD_CACHE = 179703;
// the rune bosses: Magmadar, Gehennas, Garr, Shazzrah, Geddon, Sulfuron, Golemagg
constexpr uint32_t kRuneBosses[7] = {11982, 12259, 12057, 12264, 12056, 12098, 11988};
struct Loc { uint32_t entry; float x, y, z, o; };
constexpr Loc kDomoAdds[8] = {
    {NPC_FLAMEWAKER_ELITE, 737.945f, -1156.48f, -118.945f, 4.46804f}, {NPC_FLAMEWAKER_ELITE, 752.520f, -1191.02f, -118.218f, 2.49582f},
    {NPC_FLAMEWAKER_ELITE, 752.953f, -1163.94f, -118.869f, 3.70010f}, {NPC_FLAMEWAKER_ELITE, 738.814f, -1197.40f, -118.018f, 1.83260f},
    {NPC_FLAMEWAKER_HEALER, 746.939f, -1194.87f, -118.016f, 2.21657f}, {NPC_FLAMEWAKER_HEALER, 747.132f, -1158.87f, -118.897f, 4.03171f},
    {NPC_FLAMEWAKER_HEALER, 757.116f, -1170.12f, -118.793f, 3.40339f}, {NPC_FLAMEWAKER_HEALER, 755.910f, -1184.46f, -118.449f, 2.80998f}};
constexpr Loc kDomoSpawn = {NPC_MAJORDOMO, 758.089f, -1176.71f, -118.640f, 3.12414f};
constexpr Loc kDomoLair = {NPC_MAJORDOMO, 847.103f, -816.153f, -229.775f, 4.344f};
constexpr Loc kRagSpawn = {NPC_RAGNAROS, 838.308f, -831.466f, -232.185f, 2.19911f};
constexpr float kWhelpCaves[2][3] = {{-30.127f, -254.463f, -89.440f}, {-30.817f, -177.106f, -89.258f}};
// texts (broadcast_text)
constexpr int32_t SAY_RUNES_DESTROYED = 7566, SAY_DOMO_AGGRO = 7612, SAY_DEFEAT1 = 7561, SAY_DEFEAT2 = 7567, SAY_DEFEAT3 = 7568,
                  SAY_SUMMON_MAJ = 7657, SAY_ARRIVAL1_RAG = 7636, SAY_ARRIVAL3_RAG = 7662, SAY_REINFORCEMENTS1 = 8572,
                  SAY_ONY_PHASE2 = 8288, SAY_ONY_PHASE3 = 8290;
// spells
constexpr uint32_t SPELL_MAGIC_REFLECTION = 20619, SPELL_DAMAGE_SHIELD = 21075, SPELL_TELEPORT_RANDOM = 20618,
                   SPELL_ELEMENTAL_FIRE = 19773, SPELL_FLAMEBREATH = 18435, SPELL_CLEAVE = 19983, SPELL_WINGBUFFET = 18500,
                   SPELL_KNOCK_AWAY = 19633, SPELL_TAILSWEEP = 15847, SPELL_FIREBALL = 18392, SPELL_DEEP_BREATH = 18351,
                   SPELL_BELLOWING_ROAR = 18431;
constexpr uint32_t UF_FLAGS = 46, UF_FACTION = 35, UF_NPC_FLAGS = 147;
constexpr uint32_t FLAG_NOT_SELECTABLE = 0x02000000u, FLAG_PASSIVE = 0x2u;
}  // namespace

bool World::scriptedBossLocked(uint32_t entry) const {
    if (std::find(scriptedDone_.begin(), scriptedDone_.end(), entry) != scriptedDone_.end()) return true;
    auto it = instanceDone_.find(inst_.map);
    return it != instanceDone_.end() && std::find(it->second.begin(), it->second.end(), entry) != it->second.end();
}

void World::instanceEnter(uint32_t map, uint32_t nowMs) {
    inst_ = InstanceRun();
    inst_.map = map;
    if (map == kMapMC && !scriptedBossLocked(NPC_RAGNAROS)) {
        // the rune bosses already dead in this instance (or under a lockout): Majordomo is waiting
        int dead = 0;
        for (uint32_t b : kRuneBosses) dead += runeBossDead(b) ? 1 : 0;
        inst_.runeBossesDead = dead;
        if (dead >= 7) summonMajordomo(scriptedBossLocked(NPC_MAJORDOMO), nowMs);
    }
}

bool World::runeBossDead(uint32_t entry) const {
    if (!data_) return false;
    for (const Entity& e : pool_) if (e.used && e.objType == 3 && e.entry == entry && !e.summoned && e.dead) return true;
    for (uint32_t i = 0; i < data_->spawns.size(); ++i) {
        const Spawn& s = data_->spawns[i];
        if (s.entry != entry || s.map != kMapMC) continue;
        if (lockedSpawns.count(i)) return true;
        if (i < spawnRespawnAt_.size() && spawnRespawnAt_[i] && now_ < spawnRespawnAt_[i]) return true;
    }
    return false;
}

void World::summonMajordomo(bool inLair, uint32_t nowMs) {
    const Loc& at = inLair ? kDomoLair : kDomoSpawn;
    Entity* d = summonCreature(NPC_MAJORDOMO, at.x, at.y, at.z, at.o, 0, nowMs);
    if (!d) return;
    inst_.domo = d->guid;
    brain(*d, nowMs).invincibleHp = std::max<uint32_t>(1, d->maxHp / 100);   // (he yields; he never dies)
    if (inLair) { domoYielded(*d, nowMs, true); return; }
    for (const Loc& a : kDomoAdds)
        if (Entity* e = summonCreature(a.entry, a.x, a.y, a.z, a.o, 0, nowMs)) inst_.domoAdds.push_back(e->guid);
    aiSay(*d, SAY_RUNES_DESTROYED, -1, nullptr);
    inst_.stage = 1;
}

// Majordomo gives up: friendly, out of the fight, the cache; later in Ragnaros's lair with his gossip
void World::domoYielded(Entity& d, uint32_t nowMs, bool alreadyInLair) {
    d.faction = 35;
    emit(SimEvent::UnitField, d.guid, 0, UF_FACTION, d.faction, 0, 0);
    d.victim = 0; d.target = 0;
    d.threatCount = 0;
    for (Entity& o : pool_) if (o.used) { if (o.victim == d.guid) o.victim = 0; if (o.target == d.guid) o.target = 0; }
    Brain& b = brain(d, nowMs);
    b.inCombat = false;
    b.castingDelay = 0x7FFFFFFF;
    if (alreadyInLair) {
        d.npcFlags = 1;   // UNIT_NPC_FLAG_GOSSIP: "Summon Ragnaros"
        emit(SimEvent::UnitField, d.guid, 0, UF_NPC_FLAGS, d.npcFlags, 0, 0);
        inst_.stage = 4;
        return;
    }
    aiSay(d, SAY_DEFEAT1, -1, nullptr);
    summonObject(GO_FIRELORD_CACHE, 766.605f, -1175.82f, -119.313f, 3.45152f, 3600000, nowMs);
    instanceDone_[inst_.map].push_back(NPC_MAJORDOMO);
    scriptedBossDied_ = NPC_MAJORDOMO;   // (the session: his lockout)
    inst_.stage = 2;
    inst_.atMs = nowMs + 6000;
}

// The gossip option: Ragnaros comes
bool World::summonRagnaros(uint32_t nowMs) {
    Entity* d = entity(inst_.domo);
    if (!d || inst_.stage != 4 || entity(inst_.rag)) return false;
    d->npcFlags = 0;
    emit(SimEvent::UnitField, d->guid, 0, UF_NPC_FLAGS, 0, 0, 0);
    aiSay(*d, SAY_SUMMON_MAJ, -1, nullptr);
    Entity* r = summonCreature(NPC_RAGNAROS, kRagSpawn.x, kRagSpawn.y, kRagSpawn.z, kRagSpawn.o, 0, nowMs);
    if (!r) return false;
    inst_.rag = r->guid;
    r->unitFlags |= FLAG_NOT_SELECTABLE | FLAG_PASSIVE;   // (rising from the lava)
    emit(SimEvent::UnitField, r->guid, 0, UF_FLAGS, r->unitFlags, 0, 0);
    Brain& b = brain(*r, nowMs);
    b.combatMovement = false;   // (he stays in his lava)
    inst_.stage = 5;
    inst_.atMs = nowMs + 8000;
    return true;
}

bool World::majordomoGossip(const Entity& e) const {
    return e.entry == NPC_MAJORDOMO && e.guid == inst_.domo && inst_.stage == 4;
}

void World::instanceDied(Entity& e, uint32_t nowMs) {
    if (inst_.map == kMapMC) {
        if (std::find(std::begin(kRuneBosses), std::end(kRuneBosses), e.entry) != std::end(kRuneBosses) && !e.summoned) {
            if (++inst_.runeBossesDead >= 7 && !entity(inst_.domo) && !scriptedBossLocked(NPC_RAGNAROS))
                summonMajordomo(scriptedBossLocked(NPC_MAJORDOMO), nowMs);
        }
        if (e.entry == NPC_RAGNAROS && e.guid == inst_.rag) {
            instanceDone_[inst_.map].push_back(NPC_RAGNAROS);
            scriptedBossDied_ = NPC_RAGNAROS;
            for (uint64_t g : inst_.sons) if (Entity* s = entity(g)) if (s->alive()) s->despawnMs = nowMs + 1000;
            inst_.stage = 7;
        }
    }
}

void World::instanceTick(uint32_t nowMs) {
    if (inst_.map == kMapMC) {
        Entity* d = entity(inst_.domo);
        if (inst_.stage == 1 && d && d->alive()) {
            Brain& b = brain(*d, nowMs);
            if (d->victim) b.inCombat = true;
            if (b.inCombat && !inst_.domoAggro) { inst_.domoAggro = true; aiSay(*d, SAY_DOMO_AGGRO, -1, nullptr); }
            if (b.inCombat && nowMs >= inst_.nextA) {   // a shield every 30 s (Magic Reflection / Damage Shield), a teleport
                aiTryCast(*d, d, (inst_.flip ^= 1) ? SPELL_MAGIC_REFLECTION : SPELL_DAMAGE_SHIELD, 0, 100, nowMs);
                inst_.nextA = nowMs + 30000;
            }
            if (b.inCombat && nowMs >= inst_.nextB) {
                if (Entity* t = aiTarget(*d, d, 4, 0, 0, nullptr)) aiTryCast(*d, t, SPELL_TELEPORT_RANDOM, 0, 100, nowMs);
                inst_.nextB = nowMs + 25000 + rng_.below(5000);
            }
            bool addsAlive = false;
            for (uint64_t g : inst_.domoAdds) if (const Entity* a = entity(g)) addsAlive = addsAlive || a->alive();
            if (!addsAlive) domoYielded(*d, nowMs, false);
        } else if (inst_.stage == 2 && d && nowMs >= inst_.atMs) {
            aiSay(*d, SAY_DEFEAT2, -1, nullptr);
            inst_.stage = 3; inst_.atMs = nowMs + 26000;
        } else if (inst_.stage == 3 && d && nowMs >= inst_.atMs) {
            aiSay(*d, SAY_DEFEAT3, -1, nullptr);   // he teleports away: gone here, waiting in Ragnaros's lair
            d->despawnMs = nowMs + 1;
            inst_.domo = 0;
            summonMajordomo(true, nowMs);
        } else if (inst_.stage == 5 && nowMs >= inst_.atMs) {   // Ragnaros up: Majordomo burns, then the fight
            Entity* r = entity(inst_.rag);
            if (r) aiSay(*r, SAY_ARRIVAL1_RAG, -1, nullptr);
            if (r && d) aiTryCast(*r, d, SPELL_ELEMENTAL_FIRE, 0x2u, 100, nowMs);   // (triggered)
            if (d) d->despawnMs = nowMs + 2500;
            inst_.stage = 6; inst_.atMs = nowMs + 6000;
        } else if (inst_.stage == 6) {
            Entity* r = entity(inst_.rag);
            if (!r || !r->alive()) return;
            Brain& b = brain(*r, nowMs);
            if (r->unitFlags & FLAG_NOT_SELECTABLE && !inst_.submerged && nowMs >= inst_.atMs) {
                aiSay(*r, SAY_ARRIVAL3_RAG, -1, nullptr);
                r->unitFlags &= ~(FLAG_NOT_SELECTABLE | FLAG_PASSIVE);
                emit(SimEvent::UnitField, r->guid, 0, UF_FLAGS, r->unitFlags, 0, 0);
                inst_.nextA = nowMs + 180000;   // (submerges three minutes in)
            }
            if (!inst_.submerged && ((!b.inCombat && !r->victim) || (r->unitFlags & FLAG_NOT_SELECTABLE))) return;
            if (!inst_.submerged && nowMs >= inst_.nextA) {   // under the lava: the Sons of Flame
                inst_.submerged = true;
                aiSay(*r, SAY_REINFORCEMENTS1, -1, nullptr);
                r->unitFlags |= FLAG_NOT_SELECTABLE;
                emit(SimEvent::UnitField, r->guid, 0, UF_FLAGS, r->unitFlags, 0, 0);
                b.castingDelay = 0x7FFFFFFF;
                b.meleeAttack = false;
                inst_.sons.clear();
                for (int k = 0; k < 8; ++k) {
                    const float a = (float)k * 0.785f;
                    if (Entity* s = summonCreature(NPC_SON_OF_FLAME, r->x + std::cos(a) * 12.0f, r->y + std::sin(a) * 12.0f, r->z + 2.0f, a, 0, nowMs)) {
                        inst_.sons.push_back(s->guid);
                        if (Entity* v = aiTarget(*r, r, 4, 0, 0, nullptr)) { s->victim = v->guid; addThreat(*s, v->guid, 10); }
                    }
                }
                inst_.nextB = nowMs + 90000;
            } else if (inst_.submerged) {
                bool sons = false;
                for (uint64_t g : inst_.sons) if (const Entity* s = entity(g)) sons = sons || s->alive();
                if (!sons || nowMs >= inst_.nextB) {   // back up
                    inst_.submerged = false;
                    r->unitFlags &= ~FLAG_NOT_SELECTABLE;
                    emit(SimEvent::UnitField, r->guid, 0, UF_FLAGS, r->unitFlags, 0, 0);
                    b.castingDelay = 0;
                    b.meleeAttack = true;
                    inst_.nextA = nowMs + 180000;
                }
            }
        }
        return;
    }
    if (inst_.map == kMapOnyxia) {
        Entity* o = nullptr;
        for (Entity& e : pool_) if (e.used && e.objType == 3 && e.entry == NPC_ONYXIA) { o = &e; break; }
        if (!o || !o->alive()) return;
        Brain& b = brain(*o, nowMs);
        if (!b.inCombat && !o->victim) {   // (a reset: on the ground, phase 1)
            if (inst_.onyPhase != 1) {
                if (inst_.onyPhase == 2) { setPosition(*o, inst_.groundX, inst_.groundY, inst_.groundZ, o->o); o->netMoveState = 1; }
                inst_.onyPhase = 1; b.combatMovement = true; b.meleeAttack = true;
            }
            return;
        }
        const uint32_t hpPct = o->maxHp ? (uint32_t)((uint64_t)std::max<int32_t>(0, o->hp) * 100 / o->maxHp) : 100;
        auto every = [&](uint32_t& at, uint32_t lo, uint32_t hi) {
            if (nowMs < at) return false;
            at = nowMs + lo + (hi > lo ? rng_.below(hi - lo) : 0);
            return true;
        };
        Entity* victim = entity(o->victim);
        if (inst_.onyPhase == 1 && hpPct <= 65) {   // takes off
            inst_.onyPhase = 2;
            aiSay(*o, SAY_ONY_PHASE2, -1, nullptr);
            b.combatMovement = false; b.meleeAttack = false;
            o->moving = false;
            inst_.groundX = o->x; inst_.groundY = o->y; inst_.groundZ = o->z;
            setPosition(*o, o->x, o->y, o->z + 12.0f, o->o);
            o->netMoveState = 1;   // (the client: one stop packet there)
            o->homeX = inst_.groundX; o->homeY = inst_.groundY; o->homeZ = inst_.groundZ;   // (home stays on the ground)
            inst_.t[5] = nowMs + 3000; inst_.t[6] = nowMs + 20000; inst_.t[7] = nowMs + 10000;
        } else if (inst_.onyPhase == 2 && hpPct <= 40) {   // lands
            inst_.onyPhase = 3;
            aiSay(*o, SAY_ONY_PHASE3, -1, nullptr);
            setPosition(*o, inst_.groundX, inst_.groundY, inst_.groundZ, o->o);
            o->netMoveState = 1;
            b.combatMovement = true; b.meleeAttack = true;
            inst_.t[4] = nowMs + 5000;
        }
        if (inst_.onyPhase == 2) {
            if (every(inst_.t[5], 3000, 5000)) if (Entity* t = aiTarget(*o, o, 4, 0, 0, nullptr)) aiTryCast(*o, t, SPELL_FIREBALL, 0, 100, nowMs);
            if (every(inst_.t[6], 35000, 45000)) aiTryCast(*o, o, SPELL_DEEP_BREATH, 0x2u, 100, nowMs);
            if (every(inst_.t[7], 30000, 30000))
                for (int k = 0; k < 10; ++k) {
                    const float* c = kWhelpCaves[k & 1];
                    if (Entity* w = summonCreature(NPC_ONYXIAN_WHELP, c[0] + (float)(k / 2) * 1.5f, c[1], c[2], 0, 120000, nowMs))
                        if (Entity* t = aiTarget(*o, o, 4, 0, 0, nullptr)) { w->victim = t->guid; addThreat(*w, t->guid, 10); }
                }
            return;
        }
        // on the ground (1 and 3)
        if (victim && every(inst_.t[0], 10000, 20000)) aiTryCast(*o, victim, SPELL_FLAMEBREATH, 0, 100, nowMs);
        if (victim && every(inst_.t[1], 5000, 10000)) aiTryCast(*o, victim, SPELL_CLEAVE, 0, 100, nowMs);
        if (victim && every(inst_.t[2], 10000, 20000)) aiTryCast(*o, victim, inst_.onyPhase == 1 ? SPELL_WINGBUFFET : SPELL_KNOCK_AWAY, 0, 100, nowMs);
        if (every(inst_.t[3], 10000, 15000)) aiTryCast(*o, o, SPELL_TAILSWEEP, 0, 100, nowMs);
        if (inst_.onyPhase == 3 && every(inst_.t[4], 15000, 30000)) aiTryCast(*o, o, SPELL_BELLOWING_ROAR, 0, 100, nowMs);
    }
}

}  // namespace offline
}  // namespace w3n
