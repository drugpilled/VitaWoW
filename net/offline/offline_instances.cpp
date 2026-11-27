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
    if (map == 469 && scriptedBossLocked(11583)) inst_.nefStage = 3;   // (Nefarian beaten here: no second event)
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

// ---------------------------------------------------------------- Blackwing Lair (boss_vaelastrasz, boss_victor_nefarius)
namespace {
constexpr uint32_t kMapBWL = 469;
constexpr uint32_t NPC_VAEL = 13020, NPC_NEFARIUS = 10162, NPC_NEFARIAN = 11583, NPC_CHROMATIC = 14302;
constexpr uint32_t kDrakes[5] = {14263, 14261, 14264, 14262, 14265};   // bronze, blue, red, green, black drakonids
constexpr int32_t SAY_VAEL_1 = 9886, SAY_VAEL_2 = 9887, SAY_VAEL_3 = 9888, SAY_GAMES_1 = 9907, SAY_GAMES_2 = 9845;
constexpr uint32_t SPELL_NEFARIUS_BARRIER = 22663, SPELL_ESSENCE_OF_THE_RED = 23513;
constexpr float kDrakeSpawn[2][3] = {{-7599.32f, -1191.72f, 475.545f}, {-7526.27f, -1135.04f, 473.445f}};
constexpr int32_t SAY_NEF_AGGRO = 9973, SAY_NEF_SHADOWFLAME = 9974, SAY_NEF_RAISE = 9883, SAY_NEF_SLAY = 9972, SAY_NEF_DEATH = 9971;
constexpr uint32_t SPELL_SHADOWFLAME = 22539, SPELL_NEF_ROAR = 22686, SPELL_VEIL_OF_SHADOW = 22687, SPELL_NEF_CLEAVE = 20691,
                   SPELL_TAIL_LASH = 23364, SPELL_SHADOWFLAME_PASSIVE = 22992, SPELL_POLYMORPH_WILD = 23603;
constexpr uint32_t NPC_BONE_CONSTRUCT = 14605, NPC_CORRUPTED_INFERNAL = 14668;
constexpr uint32_t kCorruptedTotems[4] = {14662, 14663, 14664, 14666};   // fire nova, stoneskin, healing stream, windfury
// the class calls: class, yell, spell (boss_nefarian HandleClassCall)
struct ClassCall { uint8_t cls; int32_t yell; uint32_t spell; };
constexpr ClassCall kClassCalls[9] = {{1, 9855, 23397}, {2, 9853, 23418}, {3, 9849, 23436}, {4, 9856, 23414}, {5, 9848, 23401},
                                      {7, 9854, 23425}, {8, 9850, 23410}, {9, 9852, 23427}, {11, 9851, 23398}};
constexpr float kNefarianSpawn[3] = {-7515.644f, -1222.698f, 534.7169f}, kNefarianLand[3] = {-7502.002f, -1256.503f, 486.758f};
}  // namespace

const char* World::instanceGossipText(const Entity& e) const {
    if (majordomoGossip(e)) return "Tell me more.";
    if (inst_.map == kMapBWL && e.entry == NPC_VAEL && e.alive() && inst_.vaelStage == 0) return "Vaelastrasz, no!!!";
    if (inst_.map == kMapBWL && e.entry == NPC_NEFARIUS && e.alive() && inst_.nefStage == 0) return "Let the games begin!";
    return nullptr;
}

bool World::instanceGossipSelect(Entity& e, uint32_t nowMs) {
    if (majordomoGossip(e)) return summonRagnaros(nowMs);
    if (inst_.map != kMapBWL) return false;
    if (e.entry == NPC_VAEL && inst_.vaelStage == 0) {   // his speech, then the fight
        inst_.vael = e.guid;
        e.npcFlags = 0;
        emit(SimEvent::UnitField, e.guid, 0, 147, 0, 0, 0);
        aiSay(e, SAY_VAEL_1, -1, nullptr);
        inst_.vaelStage = 1;
        inst_.vaelMs = nowMs + 16000;
        return true;
    }
    if (e.entry == NPC_NEFARIUS && inst_.nefStage == 0) {
        inst_.nefarius = e.guid;
        e.npcFlags = 0;
        emit(SimEvent::UnitField, e.guid, 0, 147, 0, 0, 0);
        aiSay(e, SAY_GAMES_1, -1, nullptr);
        inst_.nefStage = 1;
        inst_.nefMs = nowMs + 5000;
        inst_.drakeA = kDrakes[rng_.below(5)];
        do inst_.drakeB = kDrakes[rng_.below(5)]; while (inst_.drakeB == inst_.drakeA);
        return true;
    }
    return false;
}

Entity* World::raidVictim() {   // a random member of the group that still stands (the player otherwise)
    std::vector<Entity*> v;
    if (player_ && player_->alive()) v.push_back(player_);
    for (Entity* b : bots_) if (b && b->alive()) v.push_back(b);
    return v.empty() ? nullptr : v[rng_.below((uint32_t)v.size())];
}

void World::tickBlackwingLair(uint32_t nowMs) {
    // Vaelastrasz: friendly and dying (30 %) until spoken to; then his lines, Essence of the Red and the fight
    if (inst_.vaelStage == 0 && !inst_.vaelHurt) {
        if (Entity* v = nearestAlive(NPC_VAEL, player_ ? player_->x : 0, player_ ? player_->y : 0, 400.0f)) {
            v->hp = std::max<int32_t>(1, (int32_t)v->maxHp * 3 / 10);
            inst_.vaelHurt = true;
        }
    }
    if (inst_.vaelStage >= 1 && inst_.vaelStage < 3 && nowMs >= inst_.vaelMs) {
        Entity* v = entity(inst_.vael);
        if (!v || !v->alive()) { inst_.vaelStage = 3; }
        else if (inst_.vaelStage == 1) { aiSay(*v, SAY_VAEL_2, -1, nullptr); inst_.vaelStage = 2; inst_.vaelMs = nowMs + 10000; }
        else {
            aiSay(*v, SAY_VAEL_3, -1, nullptr);
            setFactionOf(*v, 14);   // FACTION_MONSTER
            aiTryCast(*v, v, SPELL_ESSENCE_OF_THE_RED, 0x2u, 100, nowMs);
            if (Entity* t = raidVictim()) sendAt(*v, *t);
            inst_.vaelStage = 3;
        }
    }
    // Lord Victor Nefarius: the drakonids from both sides (two kinds, a chromatic now and then); 40 down - Nefarian
    if (inst_.nefStage == 1 && nowMs >= inst_.nefMs) {
        Entity* n = entity(inst_.nefarius);
        if (!n) { inst_.nefStage = 0; return; }
        aiSay(*n, SAY_GAMES_2, -1, nullptr);
        aiTryCast(*n, n, SPELL_NEFARIUS_BARRIER, 0x2u, 100, nowMs);
        setFactionOf(*n, 14);
        brain(*n, nowMs).combatMovement = false;
        if (Entity* t = raidVictim()) sendAt(*n, *t);
        inst_.nefStage = 2;
        inst_.nefMs = nowMs + 2000;
        inst_.chromaMs = nowMs + 35000;
    }
    if (inst_.nefStage == 2) {
        if (inst_.drakesKilled >= 40) {   // Nefarian comes down; Nefarius goes
            if (Entity* n = entity(inst_.nefarius)) { n->despawnMs = nowMs + 1; }
            if (Entity* nf = summonCreature(NPC_NEFARIAN, kNefarianSpawn[0], kNefarianSpawn[1], kNefarianSpawn[2], 1.798f, 0, nowMs)) {
                inst_.nefarian = nf->guid;
                setPosition(*nf, kNefarianLand[0], kNefarianLand[1], kNefarianLand[2], 1.798f);
                nf->netMoveState = 1;
                if (Entity* t = raidVictim()) sendAt(*nf, *t);
            }
            inst_.nefStage = 3;
            inst_.nefLand = 1;
            inst_.nefMs = nowMs + 100;
            return;
        }
        if (nowMs >= inst_.nefMs) {
            for (int k = 0; k < 2; ++k)
                if (Entity* d = summonCreature(k ? inst_.drakeB : inst_.drakeA, kDrakeSpawn[k][0], kDrakeSpawn[k][1], kDrakeSpawn[k][2], 5.0f, 0, nowMs))
                    if (Entity* t = raidVictim()) sendAt(*d, *t);
            inst_.nefMs = nowMs + 6000 + rng_.below(1000);
        }
        if (nowMs >= inst_.chromaMs) {
            for (int k = 0; k < 2; ++k)
                if (Entity* d = summonCreature(NPC_CHROMATIC, kDrakeSpawn[k][0], kDrakeSpawn[k][1], kDrakeSpawn[k][2], 5.0f, 0, nowMs))
                    if (Entity* t = raidVictim()) sendAt(*d, *t);
            inst_.chromaMs = nowMs + 35000;
        }
        // a wipe: it all resets
        if (!raidVictim()) { inst_.nefStage = 0; if (Entity* n = entity(inst_.nefarius)) { setFactionOf(*n, 35); n->npcFlags = 1; emit(SimEvent::UnitField, n->guid, 0, 147, 1, 0, 0); } inst_.drakesKilled = 0; }
    }
    if (inst_.nefStage == 3 && inst_.nefarian) {
        Entity* nf = entity(inst_.nefarian);
        if (nf && nf->alive()) {
            if (!raidVictim()) {   // a wipe: he goes (EnterEvadeMode: DeleteLater), Nefarius on his throne again
                nf->despawnMs = nowMs + 1;
                inst_.nefarian = 0; inst_.nefStage = 0; inst_.drakesKilled = 0; inst_.drakeBones.clear(); inst_.nefPhase3 = false;
                if (!entity(inst_.nefarius) || !entity(inst_.nefarius)->alive()) {
                    for (uint32_t i = 0; data_ && i < data_->spawns.size(); ++i)
                        if (data_->spawns[i].entry == NPC_NEFARIUS && data_->spawns[i].map == kMapBWL) {
                            const Spawn& sp = data_->spawns[i];
                            if (Entity* n = summonCreature(NPC_NEFARIUS, sp.x, sp.y, sp.z, sp.o, 0, nowMs)) inst_.nefarius = n->guid;
                        }
                }
            } else tickNefarian(*nf, nowMs);
        }
    }
}

uint8_t World::memberClass(const Entity& e) const {
    if (&e == player_) return profiles_[0].cls;
    for (int i = 0; i < kMaxGroup; ++i) if (bots_[i] == &e) return profiles_[1 + i].cls;
    return 0;
}

// boss_nefarianAI: he lands (Shadow Flame on the way), then his casts on their timers, a class call every 25-35 s,
//   at 20 % the drakonids' bones rise (Raise Drakonids); a wipe - he goes and Nefarius waits again
void World::tickNefarian(Entity& nf, uint32_t nowMs) {
    Brain& b = brain(nf, nowMs);
    if (inst_.nefLand && nowMs >= inst_.nefMs) {
        if (inst_.nefLand == 1) {
            aiSay(nf, SAY_NEF_AGGRO, -1, nullptr);
            b.combatMovement = false;
            inst_.nefLand = 2; inst_.nefMs = nowMs + 2500;
        } else if (inst_.nefLand == 2) {
            aiSay(nf, SAY_NEF_SHADOWFLAME, -1, nullptr);
            inst_.nefLand = 3; inst_.nefMs = nowMs + 1000;
        } else {
            b.combatMovement = true;
            if (Entity* t = raidVictim()) { sendAt(nf, *t); aiTryCast(nf, t, SPELL_SHADOWFLAME_PASSIVE, 0x2u, 100, nowMs); }
            inst_.nefLand = 0;
            inst_.nefT[0] = nowMs + 18000 + rng_.below(7000); inst_.nefT[1] = nowMs + 25000 + rng_.below(5000);
            inst_.nefT[2] = nowMs + 15000; inst_.nefT[3] = nowMs + 7000 + rng_.below(3000); inst_.nefT[4] = nowMs + 10000;
            inst_.nefT[5] = nowMs + 25000 + rng_.below(10000); inst_.nefT[6] = nowMs + 5000;
            inst_.nefCalls.clear();
            for (const ClassCall& c : kClassCalls) inst_.nefCalls.push_back(c.cls);
        }
        return;
    }
    if (inst_.nefLand || !nf.victim) return;
    Entity* victim = entity(nf.victim);
    auto due = [&](uint32_t& at, uint32_t lo, uint32_t hi, bool ok) { if (nowMs < at || !ok) return false; at = nowMs + lo + rng_.below(hi - lo + 1); return true; };
    if (due(inst_.nefT[0], 18000, 25000, true)) aiTryCast(nf, &nf, SPELL_SHADOWFLAME, 0, 100, nowMs);
    if (due(inst_.nefT[1], 25000, 30000, true)) aiTryCast(nf, &nf, SPELL_NEF_ROAR, 0, 100, nowMs);
    if (victim && due(inst_.nefT[2], 10000, 15000, true)) aiTryCast(nf, victim, SPELL_VEIL_OF_SHADOW, 0, 100, nowMs);
    if (victim && due(inst_.nefT[3], 7000, 10000, true)) aiTryCast(nf, victim, SPELL_NEF_CLEAVE, 0, 100, nowMs);
    if (due(inst_.nefT[4], 4000, 8000, true)) aiTryCast(nf, &nf, SPELL_TAIL_LASH, 0, 100, nowMs);
    // the class call: a random class of those not yet found missing; everyone of it takes its curse
    if (nowMs >= inst_.nefT[5] && !inst_.nefCalls.empty()) {
        const uint32_t k = rng_.below((uint32_t)inst_.nefCalls.size());
        const uint8_t cls = inst_.nefCalls[k];
        const ClassCall* cc = nullptr;
        for (const ClassCall& c : kClassCalls) if (c.cls == cls) cc = &c;
        std::vector<Entity*> hit;
        if (player_ && player_->alive() && memberClass(*player_) == cls) hit.push_back(player_);
        for (Entity* m : bots_) if (m && m->alive() && memberClass(*m) == cls) hit.push_back(m);
        if (hit.empty() || !cc) { inst_.nefCalls.erase(inst_.nefCalls.begin() + k); }
        else {
            aiSay(nf, cc->yell, -1, nullptr);
            ++inst_.nefCallsMade;
            for (Entity* m : hit) {
                if (cls == 4) {   // rogues: pulled to him (NefarianClassCallRogueScript), then paralyzed
                    const float a = (float)rng_.below(628) / 100.0f;
                    const float tx = nf.x + std::cos(a) * 5.0f, ty = nf.y + std::sin(a) * 5.0f;
                    if (m == player_) teleport_ = Teleport{inst_.map, tx, ty, nf.z, a - 3.14159f, true};
                    else setPosition(*m, tx, ty, nf.z, a - 3.14159f);
                }
                castSpell(*m, cc->spell, m->guid, nullptr, nowMs, true, 0);
                if (cls == 9)   // warlocks: two Corrupted Infernals each (NefarianClassCallWarlockScript)
                    for (int i = 0; i < 2; ++i)
                        if (Entity* inf = summonCreature(NPC_CORRUPTED_INFERNAL, m->x + (i ? 2.0f : -2.0f), m->y, m->z, 0, 0, nowMs)) sendAt(*inf, *m);
                if (cls == 7)   // shamans: a corrupted totem (NefarianCorruptedTotemsScript: one of four at random)
                    summonCreature(kCorruptedTotems[rng_.below(4)], m->x + 1.5f, m->y, m->z, 0, 0, nowMs);
            }
            inst_.nefT[5] = nowMs + 25000 + rng_.below(10000);
        }
    }
    // a mage's Wild Magic: every 5 s someone within 60 yd is polymorphed (NefarianClassCallMageAuraScript)
    if (nowMs >= inst_.nefT[6]) {
        inst_.nefT[6] = nowMs + 5000;
        std::vector<Entity*> group;
        if (player_ && player_->alive()) group.push_back(player_);
        for (Entity* m : bots_) if (m && m->alive()) group.push_back(m);
        for (Entity* mage : group) {
            if (!hasAuraFrom(*mage, 23410) || hasAuraFrom(*mage, SPELL_POLYMORPH_WILD)) continue;
            std::vector<Entity*> near;
            for (Entity* t : group) if (!hasAuraFrom(*t, SPELL_POLYMORPH_WILD) && std::hypot(t->x - mage->x, t->y - mage->y) <= 60.0f) near.push_back(t);
            if (!near.empty()) castSpell(*mage, SPELL_POLYMORPH_WILD, near[rng_.below((uint32_t)near.size())]->guid, nullptr, nowMs, true, 0);
        }
    }
    if (!inst_.nefPhase3 && nf.hp < (int32_t)(nf.maxHp / 5)) {
        inst_.nefPhase3 = true;
        aiSay(nf, SAY_NEF_RAISE, -1, nullptr);
        for (const auto& at : inst_.drakeBones)
            if (Entity* bc = summonCreature(NPC_BONE_CONSTRUCT, at[0], at[1], at[2], 0, 0, nowMs))
                if (Entity* t = raidVictim()) sendAt(*bc, *t);
        inst_.drakeBones.clear();
    }
}

void World::instanceDied(Entity& e, uint32_t nowMs) {
    if (inst_.map == kMapBWL && e.entry == NPC_NEFARIAN && e.guid == inst_.nefarian) {   // his lockout (a summon: by entry)
        instanceDone_[inst_.map].push_back(NPC_NEFARIAN);
        scriptedBossDied_ = NPC_NEFARIAN;
    }
    if (inst_.map == kMapBWL && inst_.nefStage == 2 && e.summoned &&
        (e.entry == NPC_CHROMATIC || std::find(std::begin(kDrakes), std::end(kDrakes), e.entry) != std::end(kDrakes))) {
        ++inst_.drakesKilled;
        inst_.drakeBones.push_back({e.x, e.y, e.z});   // (their bones rise at Nefarian's 20 %)
    }
    if (inst_.map == kMapBWL && e.entry == NPC_NEFARIAN && e.guid == inst_.nefarian) aiSay(e, SAY_NEF_DEATH, -1, nullptr);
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
    if (inst_.map == kMapBWL) { tickBlackwingLair(nowMs); return; }
    if (inst_.map == 230 || inst_.map == 329 || inst_.map == 531) { tickDungeonEvents(nowMs); return; }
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

// ---------------------------------------------------------------- batch I: dungeon and AQ events (ScriptDev)
//   Blackrock Depths' Ring of Law (at_ring_of_law, npc_grimstone): the arena, entered - waves of beasts, then one of six
//     champions; Stratholme: Ramstein when the slaughterhouse's abominations are dead (instance_stratholme), the
//     postboxes (go_stratholme_postbox: three postmen each, the Postmaster at the third); Ahn'Qiraj: the Ouro Spawner
//     (npc_ouro_spawner: Ouro rises at 25 yd), C'Thun (the Eye first; the body, out of reach till then, fights after)
namespace {
constexpr uint32_t kMapBRD = 230, kMapStrat = 329, kMapAQ40 = 531;
constexpr uint32_t AT_RING_OF_LAW = 1526;
constexpr uint32_t kRingMob[6] = {8925, 8926, 8927, 8928, 8933, 8932}, kRingBoss[6] = {9027, 9028, 9029, 9030, 9031, 9032};
constexpr uint32_t NPC_RAMSTEIN = 10439, NPC_BILE_SPEWER = 10416, NPC_VENOM_BELCHER = 10417, NPC_POSTMAN = 11142,
                   NPC_MALOWN = 11143, NPC_OURO = 15517, NPC_OURO_SPAWNER = 15957, NPC_CTHUN = 15727, NPC_EYE_OF_CTHUN = 15589;
constexpr uint32_t kPostboxes[6] = {176346, 176349, 176350, 176351, 176352, 176353};
constexpr uint32_t kRingDone = 0xF0000001u, kPostmasterDone = 0xF0000002u;
}  // namespace

bool World::instanceFlag(uint32_t f) const { return scriptedBossLocked(f); }
void World::setInstanceFlag(uint32_t f) { if (!instanceFlag(f)) instanceDone_[inst_.map].push_back(f); }

bool World::allSpawnsDead(uint32_t entry) const {
    if (!data_) return false;
    bool any = false;
    for (uint32_t i = 0; i < data_->spawns.size(); ++i) {
        const Spawn& sp = data_->spawns[i];
        if (sp.entry != entry || sp.map != inst_.map) continue;
        any = true;
        const bool deadNow = (i < spawnRespawnAt_.size() && spawnRespawnAt_[i] && now_ < spawnRespawnAt_[i]) || lockedSpawns.count(i);
        if (deadNow) continue;
        bool corpse = false;
        for (const Entity& e : pool_) if (e.used && e.objType == 3 && !e.summoned && e.entry == entry && (e.guid & 0xFFFFFF) == i + 1) corpse = e.dead;
        if (!corpse) return false;
    }
    return any;
}

void World::dungeonEventObject(Entity& go, uint32_t nowMs) {
    if (!player_ || inst_.map != kMapStrat) return;
    if (std::find(std::begin(kPostboxes), std::end(kPostboxes), go.entry) == std::end(kPostboxes) || instanceFlag(kPostmasterDone)) return;
    if (std::find(inst_.postboxes.begin(), inst_.postboxes.end(), go.entry) != inst_.postboxes.end()) return;
    inst_.postboxes.push_back(go.entry);
    for (int k = 0; k < 3; ++k) {
        const float a = (float)k * 2.1f;
        if (Entity* m = summonCreature(NPC_POSTMAN, player_->x + std::cos(a) * 5.0f, player_->y + std::sin(a) * 5.0f, player_->z, a, 0, nowMs)) sendAt(*m, *player_);
    }
    if (inst_.postboxes.size() >= 3) {
        if (Entity* pm = summonCreature(NPC_MALOWN, 3681.64f, -3504.43f, 135.951f, 2.42968f, 0, nowMs)) sendAt(*pm, *player_);
        setInstanceFlag(kPostmasterDone);
    }
}

void World::dungeonEventAreaTrigger(uint32_t id, uint32_t nowMs) {
    if (id != AT_RING_OF_LAW || inst_.map != kMapBRD || inst_.ringStage || instanceFlag(kRingDone) || !player_ || !player_->alive()) return;
    inst_.ringStage = 1;
    inst_.ringMs = nowMs + 3000;
    inst_.ringMob = kRingMob[rng_.below(6)];
}

void World::tickDungeonEvents(uint32_t nowMs) {
    if (inst_.map == kMapBRD && inst_.ringStage) {
        if (nowMs < inst_.ringMs) return;
        auto mob = [&](int n) {
            for (int k = 0; k < n; ++k)
                if (Entity* m = summonCreature(inst_.ringMob, 608.960f + (float)k, -235.322f, -53.907f, 1.857f, 0, nowMs)) {
                    inst_.ringAdds.push_back(m->guid);
                    if (Entity* t = raidVictim()) sendAt(*m, *t);
                }
        };
        // the waves (npc_grimstone: 1, 2, 1, a new kind, 1, 2, 1), then the champion once they are all down
        static const int kWave[8] = {0, 1, 2, 1, 1, 2, 1, 0};
        static const uint32_t kGap[8] = {0, 3000, 4000, 12000, 3000, 4000, 3000, 0};
        if (inst_.ringStage >= 1 && inst_.ringStage <= 6) {
            if (inst_.ringStage == 4) inst_.ringMob = kRingMob[rng_.below(6)];
            mob(kWave[inst_.ringStage]);
            inst_.ringMs = nowMs + kGap[inst_.ringStage + 1 < 8 ? inst_.ringStage + 1 : 7];
            ++inst_.ringStage;
            return;
        }
        if (inst_.ringStage == 7) {
            for (uint64_t g : inst_.ringAdds) if (const Entity* a = entity(g)) if (a->alive()) { inst_.ringMs = nowMs + 1000; return; }
            if (Entity* b = summonCreature(kRingBoss[rng_.below(6)], 644.300f, -175.989f, -53.739f, 3.418f, 0, nowMs)) {
                inst_.ringBoss = b->guid;
                if (Entity* t = raidVictim()) sendAt(*b, *t);
            }
            inst_.ringStage = 8;
            inst_.ringMs = nowMs + 1000;
            return;
        }
        const Entity* b = entity(inst_.ringBoss);
        if (!b || !b->alive()) { setInstanceFlag(kRingDone); inst_.ringStage = 0; }
        else inst_.ringMs = nowMs + 1000;
        if (!raidVictim()) inst_.ringStage = 0;   // (a wipe: the arena again)
        return;
    }
    if (inst_.map == kMapStrat && nowMs >= inst_.checkMs) {
        inst_.checkMs = nowMs + 2000;
        if (!instanceFlag(NPC_RAMSTEIN) && allSpawnsDead(NPC_BILE_SPEWER) && allSpawnsDead(NPC_VENOM_BELCHER)) {
            setInstanceFlag(NPC_RAMSTEIN);
            if (Entity* r = summonCreature(NPC_RAMSTEIN, 4032.35f, -3380.567f, 119.739571f, 4.7614f, 0, nowMs))
                if (Entity* t = raidVictim()) sendAt(*r, *t);
        }
        return;
    }
    if (inst_.map == kMapAQ40 && player_) {
        if (!instanceFlag(NPC_OURO))
            if (Entity* sp = nearestAlive(NPC_OURO_SPAWNER, player_->x, player_->y, 25.0f)) {
                setInstanceFlag(NPC_OURO);
                if (Entity* o = summonCreature(NPC_OURO, sp->x, sp->y, sp->z, sp->o, 0, nowMs))
                    if (Entity* t = raidVictim()) sendAt(*o, *t);
                sp->despawnMs = nowMs + 1;
            }
        Entity* body = entity(inst_.cthun);
        if (!body) body = nearestAlive(NPC_CTHUN, player_->x, player_->y, 300.0f);
        if (body && body->alive()) {
            inst_.cthun = body->guid;
            if (!inst_.eye) {   // the Eye first; the body out of reach
                body->unitFlags |= 0x02000000u | 0x2u;
                emit(SimEvent::UnitField, body->guid, 0, 46, body->unitFlags, 0, 0);
                brain(*body, nowMs).combatMovement = false;
                if (Entity* e = summonCreature(NPC_EYE_OF_CTHUN, body->x, body->y, body->z, 3.44f, 0, nowMs)) {
                    inst_.eye = e->guid;
                    brain(*e, nowMs).combatMovement = false;
                }
            } else if (!inst_.cthunAwake) {
                const Entity* e = entity(inst_.eye);
                if (!e || !e->alive()) {   // the Eye is dead: C'Thun himself
                    inst_.cthunAwake = true;
                    body->unitFlags &= ~(0x02000000u | 0x2u);
                    emit(SimEvent::UnitField, body->guid, 0, 46, body->unitFlags, 0, 0);
                    if (Entity* t = raidVictim()) sendAt(*body, *t);
                }
            }
        }
    }
}

}  // namespace offline
}  // namespace w3n
