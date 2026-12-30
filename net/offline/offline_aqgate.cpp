// offline_aqgate.cpp - the Ahn'Qiraj gate events, ported from vMaNGOS scripts/kalimdor/silithus/silithus.cpp:
//
//   "A Pawn on the Eternal Board" (8519): accepting it from the Crystalline Tear (QuestAcceptGO_crystalline_tear) summons
//   Anachronos the Ancient at the Tear, and npc_anachronos_the_ancientAI runs the scene on its timers: Fandral Staghelm
//   and the three dragons arrive, the Kaldorei and the Qiraji army (6 wasps / drones / tanks, 3 Anubisath Conquerors,
//   20 infantry) meet at the gate (opened first if it was shut), Merithra / Arygos / Caelestrasz take their dragon forms
//   and strike (Wake, Vengeance, Molten Rain), Anachronos stops time, closes the barrier, the glyphs and the roots with
//   Fandral's help, Fandral shatters the Scepter of the Shifting Sands and leaves, Anachronos gathers the pieces, the
//   quest event happens (GroupEventHappens) and he flies off. The gate goes back to the state it had before the scene.
//
//   "Bang a Gong!" (8743): the first turn-in of the quest to the Scarab Gong (QuestRewarded_scarab_gong) runs
//   scarab_gongAI::BeginAQOpeningEvent - the world announcement, then the roots, the runes and the barrier open on timers
//   (sounds 7114 / 7116 / 7115). The count of gong turn-ins is the saved variable VAR_WE_GONG_BANG_TIMES; one or more
//   means the gate was opened, and it stays open (here: for good - the war effort that closes it again is a realm event).
//   Starting the gong while the scene runs aborts the scene first (AbortScene).
//
//   "Scouring the Desert" (9422) is not here: it is the Silithyst war-effort quest (a Silithyst mound's aura, the
//   OutdoorPvPSI zone contest) and needs the realm-wide mechanics.
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>
#include <ctime>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
inline float angleTo(float ax, float ay, float bx, float by) {
    float a = std::atan2(by - ay, bx - ax);
    if (a < 0) a += 6.2831853f;
    return a;
}
constexpr uint32_t NPC_MERITHRA = 15378, NPC_CAELESTRASZ = 15379, NPC_ARYGOS = 15380, NPC_ANACHRONOS = 15381, NPC_ANACHRONOS_TRIGGER = 15454,
                   NPC_FANDRAL = 15382, NPC_KALDOREI = 15423, NPC_QIRAJI_WASP = 15414, NPC_QIRAJI_DRONE = 15421, NPC_QIRAJI_TANK = 15422,
                   NPC_CONQUEROR = 15424;
constexpr uint32_t QUEST_PAWN = 8519, QUEST_BANG_A_GONG = 8743;
constexpr uint32_t GO_AQ_BARRIER = 176146, GO_AQ_GATE_ROOTS = 176147, GO_AQ_GATE_RUNES = 176148, GO_MERITHRA_WAKE = 180604,
                   GO_CRYSTALLINE_TEAR = 180633, GO_SCARAB_GONG = 180717;
constexpr uint32_t ITEM_SCEPTER = 20738;
constexpr uint32_t SPELL_GREEN_DRAGON_TRANSFORM = 25105, SPELL_RED_DRAGON_TRANSFORM = 25106, SPELL_BLUE_DRAGON_TRANSFORM = 25107,
                   SPELL_BRONZE_DRAGON_TRANSFORM = 25108, SPELL_MERITHRA_WAKE = 25145, SPELL_WAKE_VISUAL = 25172,
                   SPELL_ARYGOS_VENGEANCE = 25149, SPELL_VENGEANCE_VISUAL = 25168, SPELL_CAELESTRASZ_MOLTEN_RAIN = 25150,
                   SPELL_MOLTEN_RAIN_VISUAL = 25169, SPELL_MOLTEN_RAIN_DAMAGE = 25170, SPELL_TIME_STOP = 25158, SPELL_TIME_STOP_VISUAL = 25171,
                   SPELL_GLYPH_OF_WARDING = 25166, SPELL_PRISMATIC_BARRIER = 25159, SPELL_CALL_ANCIENTS = 25167, SPELL_SHATTER_HAMMER = 25182,
                   SPELL_HOVER = 17131;
// broadcast texts, chronological
constexpr int32_t SAY_ANACHRONOS_INTRO_1 = 10909, SAY_FANDRAL_INTRO_2 = 10910, SAY_MERITHRA_INTRO_3 = 10911, EMOTE_ARYGOS_NOD = 10913,
                  SAY_CAELESTRASZ_INTRO_4 = 10914, EMOTE_MERITHRA_GLANCE = 10912, SAY_MERITHRA_INTRO_5 = 10908, SAY_MERITHRA_ATTACK_1 = 10903,
                  SAY_ARYGOS_ATTACK_2 = 10904, SAY_ARYGOS_ATTACK_3 = 10901, SAY_CAELESTRASZ_ATTACK_4 = 10907, SAY_CAELESTRASZ_ATTACK_5 = 10902,
                  SAY_ANACHRONOS_SEAL_1 = 10915, SAY_FANDRAL_SEAL_2 = 10916, SAY_ANACHRONOS_SEAL_3 = 10917, SAY_ANACHRONOS_SEAL_4 = 10930,
                  SAY_ANACHRONOS_SEAL_5 = 10920, SAY_FANDRAL_SEAL_6 = 10921, EMOTE_FANDRAL_EXHAUSTED = 10922, SAY_ANACHRONOS_EPILOGUE_1 = 10923,
                  SAY_ANACHRONOS_EPILOGUE_2 = 10924, SAY_ANACHRONOS_EPILOGUE_3 = 10925, EMOTE_ANACHRONOS_SCEPTER = 10926,
                  SAY_FANDRAL_EPILOGUE_4 = 10927, SAY_FANDRAL_EPILOGUE_5 = 10928, EMOTE_FANDRAL_SHATTER = 10929, SAY_ANACHRONOS_EPILOGUE_6 = 10931,
                  SAY_FANDRAL_EPILOGUE_7 = 10932, EMOTE_ANACHRONOS_DISPPOINTED = 10933, EMOTE_ANACHRONOS_PICKUP = 10934,
                  SAY_ANACHRONOS_EPILOGUE_8 = 10935, GLOBAL_TEXT_CHAMPION = 11427;
constexpr uint32_t EMOTE_ONESHOT_BEG = 20, EMOTE_ONESHOT_SHOUT = 22, EMOTE_ONESHOT_LIFTOFF = 254, EMOTE_ONESHOT_YES = 273;
constexpr uint32_t UF_FLAGS = 46;
constexpr uint32_t FLAG_SPAWNING = 0x2u, FLAG_IMMUNE_TO_NPC = 0x200u, FLAG_NOT_SELECTABLE = 0x02000000u;
constexpr uint32_t SOUND_ROOTS_OPEN = 7114, SOUND_DOOR_OPEN = 7115, SOUND_RUNES_OPEN = 7116;
constexpr uint32_t VAR_WE_GONG_TIME = 30052, VAR_WE_GONG_BANG_TIMES = 30053;
constexpr uint32_t SCENE_BLOCK_TIME = 15u * 60u * 1000u;
constexpr int MAX_KALDOREI = 20, MAX_QIRAJI = 6;

struct Loc { float x, y, z, o; uint32_t entry; };
// aEternalBoardNPCs
constexpr Loc kBoardNpcs[4] = {{-8029.301f, 1534.612f, 2.609f, 3.121f, NPC_FANDRAL}, {-8034.227f, 1536.580f, 2.609f, 6.161f, NPC_ARYGOS},
                               {-8031.935f, 1532.658f, 2.609f, 1.012f, NPC_CAELESTRASZ}, {-8034.106f, 1534.224f, 2.609f, 0.290f, NPC_MERITHRA}};
// aQirajiWarriors (the middle one anchors the random summons)
constexpr Loc kConquerors[3] = {{-8092.12f, 1508.32f, 2.94f, 0.0f, 0}, {-8096.54f, 1525.84f, 2.83f, 0.0f, 0}, {-8097.81f, 1541.74f, 2.88f, 0.0f, 0}};
// aEternalBoardMovement
constexpr float kMove[10][3] = {{-8250.951f, 1500.241f, 110.0f},   // 0 flight position for dragons
                                {-8107.867f, 1526.102f, 2.645f},   // 1 Anachronos gate location
                                {-8103.861f, 1525.923f, 2.677f},   // 2 Fandral gate location
                                {-8110.313f, 1522.049f, 2.618f},   // 3 shattered scepter
                                {-8100.921f, 1527.740f, 2.871f},   // 4 Fandral epilogue location
                                {-8115.270f, 1515.926f, 3.305f},   // 5 Anachronos gather broken scepter 1
                                {-8116.879f, 1530.615f, 3.762f},   // 6 Anachronos gather broken scepter 2
                                {-7997.790f, 1548.664f, 3.738f},   // 7 Fandral exit location
                                {-8061.933f, 1496.196f, 2.556f},   // 8 Anachronos launch location
                                {-8008.705f, 1446.063f, 44.104f}}; // 9 Anachronos flight location
// the trigger's spawn in the database (guid 42922): the dragons' attack point when the pack has no spawn of it
constexpr float kTriggerHome[3] = {-8075.68f, 1523.58f, 2.60944f};
enum { POINT_DRAGON_ATTACK = 0, POINT_EXIT = 1, POINT_GATE = 2, POINT_SCEPTER = 3, POINT_SCEPTER_1 = 4, POINT_SCEPTER_2 = 5, POINT_EPILOGUE = 6 };
enum { AQ_OPEN_IF_CLOSED = 0, AQ_PREPARE_CLOSE = 1, AQ_CLOSE = 2, AQ_RESET = 3, AQ_CLOSE_QUIETLY = 4 };
}  // namespace

bool World::aqGateObject(uint32_t entry) { return entry == GO_AQ_BARRIER || entry == GO_AQ_GATE_ROOTS || entry == GO_AQ_GATE_RUNES; }

// the gong rung once or more: the gate is open (the saved variable, so it survives the save)
bool World::aqGateOpen() const {
    auto it = savedVariables_.find(VAR_WE_GONG_BANG_TIMES);
    return it != savedVariables_.end() && it->second > 0;
}

// ---------------------------------------------------------------- the gate's three objects
Entity* World::aqGateGo(uint32_t entry, float x, float y, float range) {
    Entity* best = nullptr;
    float bd = range;
    for (Entity& o : goPool_) {
        if (!o.used || o.entry != entry) continue;
        const float d = std::hypot(o.x - x, o.y - y);
        if (d <= bd) { bd = d; best = &o; }
    }
    return best;
}

void World::aqGateSetVisible(Entity& go, bool on) {
    if (go.hidden == !on) return;
    go.hidden = !on;
    emit(on ? SimEvent::Appear : SimEvent::Vanish, go.guid, 0, 0, 0);
}

void World::aqGateSetState(Entity& go, uint8_t state) {
    if (go.goState != state) setObjectState(go, state);
    go.goHomeState = state;
    ekObjectState(go.entry, state, go.x, go.y, 1.0f);   // (the spawn remembers it until the world resets)
}

// AnimateAQGate: phase 0 open and invisible if it was shut, 1 visible (open), 2 shut with the animation, 3 back to what it was,
// 4 shut quietly
void World::aqGateAnimate(Entity* go, int phase) {
    if (!go) return;
    switch (phase) {
        case AQ_OPEN_IF_CLOSED:
            if (go->goState == 1) {   // GO_STATE_READY: shut now
                aqScene_.aqOpen = false;
                aqGateSetState(*go, 0);
                aqGateSetVisible(*go, false);
            }
            break;
        case AQ_PREPARE_CLOSE: aqGateSetVisible(*go, true); break;
        case AQ_CLOSE: aqGateSetState(*go, 1); break;
        case AQ_CLOSE_QUIETLY:
            aqGateSetVisible(*go, false);
            aqGateAnimate(go, AQ_CLOSE);
            aqGateSetVisible(*go, true);
            break;
        case AQ_RESET:
            if (aqScene_.aqOpen) {
                aqGateSetState(*go, 0);
                aqGateSetVisible(*go, false);
                aqGateSetVisible(*go, true);
            }
            break;
        default: break;
    }
}

void World::aqGateSetup(int phase) {
    AqGateScene& s = aqScene_;
    if (phase == AQ_OPEN_IF_CLOSED) {
        const Entity* an = entity(s.anachronos);
        const float ax = an ? an->x : s.x, ay = an ? an->y : s.y;
        s.barrier = aqGateGo(GO_AQ_BARRIER, ax, ay, 200.0f) ? aqGateGo(GO_AQ_BARRIER, ax, ay, 200.0f)->guid : 0;
        s.runes = aqGateGo(GO_AQ_GATE_RUNES, ax, ay, 200.0f) ? aqGateGo(GO_AQ_GATE_RUNES, ax, ay, 200.0f)->guid : 0;
        s.roots = aqGateGo(GO_AQ_GATE_ROOTS, ax, ay, 200.0f) ? aqGateGo(GO_AQ_GATE_ROOTS, ax, ay, 200.0f)->guid : 0;
    }
    aqGateAnimate(gameObject(s.barrier), phase);
    aqGateAnimate(gameObject(s.runes), phase);
    aqGateAnimate(gameObject(s.roots), phase);
}

// ---------------------------------------------------------------- Anachronos' scene
void World::aqGateQuestAccepted(uint32_t id, uint64_t giver, uint32_t nowMs) {
    if (id != QUEST_PAWN || !player_) return;
    Entity* tear = giver ? gameObject(giver) : nullptr;
    if (!tear || tear->entry != GO_CRYSTALLINE_TEAR) tear = aqGateGo(GO_CRYSTALLINE_TEAR, player_->x, player_->y, 60.0f);
    if (!tear) return;
    // already running (or blocked after an abort: the invisible Anachronos waits out SCENE_BLOCK_TIME)
    if (aqScene_.active || nowMs < aqScene_.blockUntil) return;
    if (nearestOfEntry(NPC_ANACHRONOS, tear->x, tear->y, 180.0f)) return;
    Entity* an = summonCreature(NPC_ANACHRONOS, tear->x, tear->y, tear->z, 3.75f, 0, nowMs);   // TEMPSUMMON_CORPSE_DESPAWN
    if (!an) return;
    an->summonType = 5;
    aqScene_ = AqGateScene();
    AqGateScene& s = aqScene_;
    s.active = true;
    s.anachronos = an->guid;
    s.x = tear->x; s.y = tear->y;
    s.player = player_->guid;
    an->unitFlags |= FLAG_SPAWNING;   // Reset(): UNIT_FLAG_SPAWNING (not attackable)
    emit(SimEvent::UnitField, an->guid, 0, UF_FLAGS, (int32_t)an->unitFlags, 0, 0);
    an->reactState = 0;
    s.nextAt = nowMs + 100;   // BeginScene
}

void World::aqGateMove(Entity& e, float x, float y, float z, int point, bool walk) {
    AqGateScene& s = aqScene_;
    for (auto& m : s.moves) if (m.guid == e.guid) { m.x = x; m.y = y; m.z = z; m.point = point; return; }
    e.speed = walk ? 2.5f : (data_ && data_->creature(e.entry) ? data_->creature(e.entry)->speed : e.speed);
    s.moves.push_back({e.guid, x, y, z, point});
}

void World::aqGateStand(Entity& e, uint8_t state) { setStandState(e, state); }

void World::aqGateFlags(Entity& e, uint32_t add, uint32_t remove) {
    e.unitFlags = (e.unitFlags | add) & ~remove;
    emit(SimEvent::UnitField, e.guid, 0, UF_FLAGS, (int32_t)e.unitFlags, 0, 0);
}

void World::aqGateDespawn(Entity& e, uint32_t afterMs, uint32_t nowMs) { e.despawnMs = nowMs + std::max<uint32_t>(1, afterMs); }

void World::aqGateSummonArmy(uint32_t nowMs) {
    AqGateScene& s = aqScene_;
    auto randomPoint = [&](float& x, float& y) {   // GetRandomPoint(anchor, 20)
        const float ang = rng_.below(62832) / 10000.0f, r = 20.0f * std::sqrt((float)rng_.below(10001) / 10000.0f);
        x = kConquerors[1].x + std::cos(ang) * r; y = kConquerors[1].y + std::sin(ang) * r;
    };
    auto summon = [&](uint32_t entry, float x, float y, float z) -> Entity* {
        Entity* e = summonCreature(entry, x, y, z, 0.0f, 0, nowMs);
        if (!e) return nullptr;
        e->summonType = 5;
        e->noLoot = true;
        s.army.push_back(e->guid);
        return e;
    };
    float x, y;
    for (int i = 0; i < MAX_KALDOREI; ++i) {
        randomPoint(x, y);
        if (Entity* k = summon(NPC_KALDOREI, x, y, kConquerors[1].z)) setFactionOf(*k, 1608);
    }
    std::vector<Entity*> enemies;
    for (int i = 0; i < MAX_QIRAJI; ++i) {
        for (uint32_t entry : {NPC_QIRAJI_WASP, NPC_QIRAJI_DRONE, NPC_QIRAJI_TANK}) {
            randomPoint(x, y);
            if (Entity* q = summon(entry, x, y, kConquerors[1].z)) enemies.push_back(q);
        }
    }
    for (const Loc& l : kConquerors)
        if (Entity* q = summon(NPC_CONQUEROR, l.x, l.y, l.z)) enemies.push_back(q);
    // JustSummoned: the Qiraji go to faction 14 and each takes on the nearest Kaldorei within 40 yd (threat both ways), immune to NPCs
    for (Entity* q : enemies) {
        setFactionOf(*q, 14);
        Entity* near = nullptr; float bd = 40.0f;
        for (uint64_t g : s.army) {
            Entity* k = entity(g);
            if (!k || !k->used || k->entry != NPC_KALDOREI) continue;
            const float d = std::hypot(k->x - q->x, k->y - q->y);
            if (d <= bd) { bd = d; near = k; }
        }
        if (near) {
            q->victim = q->target = near->guid; addThreat(*q, near->guid, 100);
            near->victim = near->target = q->guid; addThreat(*near, q->guid, 100);
        }
        aqGateFlags(*q, FLAG_IMMUNE_TO_NPC, 0);
    }
}

void World::aqGateUnsummonArmy(uint32_t nowMs) {   // DoUnsummonArmy: DisappearAndDie
    for (uint64_t g : aqScene_.army)
        if (Entity* e = entity(g); e && e->used) { e->victim = e->target = 0; e->threatCount = 0; aqGateDespawn(*e, 1, nowMs); }
    aqScene_.army.clear();
}

void World::aqGateCastOnEnemies(uint32_t spell, uint32_t nowMs) {   // DoCastTriggerSpellOnEnemies
    for (uint64_t g : aqScene_.army) {
        Entity* e = entity(g);
        if (!e || !e->used || !e->alive() || e->entry == NPC_KALDOREI) continue;
        if (spell == SPELL_WAKE_VISUAL) {
            if (e->entry == NPC_CONQUEROR) {
                castSpell(*e, spell, e->guid, nullptr, nowMs, true);
                summonObject(GO_MERITHRA_WAKE, e->x, e->y, e->z, 0, 30000, nowMs);
            }
        } else {
            castSpell(*e, spell, e->guid, nullptr, nowMs, true);
        }
    }
}

void World::aqGateTimeStopArmy(uint32_t nowMs) {   // DoTimeStopArmy
    for (uint64_t g : aqScene_.army) {
        Entity* e = entity(g);
        if (!e || !e->used || !e->alive()) continue;
        e->victim = e->target = 0; e->threatCount = 0;
        aqGateFlags(*e, FLAG_SPAWNING | FLAG_NOT_SELECTABLE, 0);
        Brain& b = brain(*e, nowMs);
        b.scriptMove = 2; e->moving = false;
        castSpell(*e, SPELL_TIME_STOP_VISUAL, e->guid, nullptr, nowMs, true);
    }
}

void World::aqGateAbort(uint32_t nowMs) {   // AbortScene
    AqGateScene& s = aqScene_;
    aqGateUnsummonArmy(nowMs);
    for (uint64_t g : {s.fandral, s.merithra, s.caelestrasz, s.arygos})
        if (Entity* e = entity(g); e && e->used) aqGateDespawn(*e, 1, nowMs);
    s.fandral = s.merithra = s.caelestrasz = s.arygos = 0;
    aqGateSetup(AQ_CLOSE_QUIETLY);
    s.stage = 0; s.nextAt = 0; s.moves.clear();
    // Anachronos goes invisible, blocking new attempts to start the scene until the time is up
    if (Entity* an = entity(s.anachronos); an && an->used) {
        an->hidden = true;
        emit(SimEvent::Vanish, an->guid, 0, 0, 0);
        aqGateDespawn(*an, SCENE_BLOCK_TIME, nowMs);
    }
    s.blockUntil = nowMs + SCENE_BLOCK_TIME;
    s.active = false;
}

// the dragons' attack point: the trigger NPC within 60 yd of Anachronos
void World::aqGateTriggerPos(float& x, float& y, float& z) {
    const Entity* an = entity(aqScene_.anachronos);
    if (const Entity* t = an ? nearestOfEntry(NPC_ANACHRONOS_TRIGGER, an->x, an->y, 60.0f) : nullptr) { x = t->x; y = t->y; z = t->z; return; }
    x = kTriggerHome[0]; y = kTriggerHome[1]; z = kTriggerHome[2];
}

void World::aqGateSendDragon(Entity* d, uint32_t nowMs) {   // the dragon runs at the trigger, untouchable
    if (!d) return;
    float x, y, z;
    aqGateTriggerPos(x, y, z);
    aqGateMove(*d, x, y, z, POINT_DRAGON_ATTACK, false);
    aqGateFlags(*d, FLAG_NOT_SELECTABLE | FLAG_SPAWNING | FLAG_IMMUNE_TO_NPC, 0);
    (void)nowMs;
}

void World::aqGateFly(Entity* d, uint32_t nowMs, float flightX, float flightY, float flightZ, uint32_t despawnMs) {
    if (!d) return;
    d->scriptFly = true;
    aqGateMove(*d, flightX, flightY, flightZ, POINT_EXIT, false);
    aqGateDespawn(*d, despawnMs, nowMs);
}

// a point reached (MovementInform / SummonedMovementInform)
void World::aqGateArrived(Entity& e, int point, uint32_t nowMs) {
    AqGateScene& s = aqScene_;
    Entity* an = entity(s.anachronos);
    if (e.guid == s.anachronos) {
        switch (point) {
            case POINT_GATE:   // casts Time Stop when he reaches the gate
                aqSay(*an, SAY_ANACHRONOS_SEAL_4, nullptr);
                castSpell(*an, SPELL_TIME_STOP, an->guid, nullptr, nowMs, true);
                aqGateTimeStopArmy(nowMs);
                s.nextAt = nowMs + 7000;
                break;
            case POINT_SCEPTER_1:   // picks up the pieces
                aqSay(*an, EMOTE_ANACHRONOS_PICKUP, nullptr);
                s.nextAt = nowMs + 2000;
                aqGateStand(*an, 8);   // UNIT_STAND_STATE_KNEEL
                break;
            case POINT_SCEPTER_2:
                aqSay(*an, SAY_ANACHRONOS_EPILOGUE_8, nullptr);
                s.nextAt = nowMs + 4000;
                aqGateStand(*an, 8);
                break;
            case POINT_EXIT: s.nextAt = nowMs + 1000; break;
            default: break;
        }
        return;
    }
    if (e.guid == s.fandral) {
        switch (point) {
            case POINT_EPILOGUE:
                aqSay(e, SAY_FANDRAL_EPILOGUE_7, nullptr);
                if (an) e.o = angleTo(e.x, e.y, an->x, an->y);
                aqGateUnsummonArmy(nowMs);
                aqGateSetup(AQ_RESET);
                s.nextAt = nowMs + 8000;
                break;
            case POINT_SCEPTER: aqGateMove(e, kMove[4][0], kMove[4][1], kMove[4][2], POINT_EPILOGUE, true); break;
            case POINT_EXIT: aqGateDespawn(e, 1, nowMs); break;
            default: break;
        }
        return;
    }
    if (point == POINT_DRAGON_ATTACK) {
        if (e.entry == NPC_MERITHRA) { aqSay(e, SAY_MERITHRA_ATTACK_1, nullptr); s.nextAt = nowMs + 5000; }
        else if (e.entry == NPC_CAELESTRASZ) { aqSay(e, SAY_CAELESTRASZ_ATTACK_5, nullptr); s.nextAt = nowMs + 3000; }
        else if (e.entry == NPC_ARYGOS) { aqSay(e, SAY_ARYGOS_ATTACK_3, nullptr); s.nextAt = nowMs + 4000; }
    }
}

void World::aqSay(Entity& e, int32_t text, Entity* target) { aiSay(e, text, -1, target); }

void World::aqGateStage(uint32_t nowMs) {
    AqGateScene& s = aqScene_;
    Entity* an = entity(s.anachronos);
    if (!an || !an->used) { s.active = false; return; }
    Entity* fandral = entity(s.fandral);
    Entity* merithra = entity(s.merithra);
    Entity* caelestrasz = entity(s.caelestrasz);
    Entity* arygos = entity(s.arygos);
    auto ok = [](Entity* e) { return e && e->used; };
    auto after = [&](uint32_t ms) { s.nextAt = nowMs + ms; };
    auto transform = [&](Entity* d, uint32_t spell) { if (ok(d)) castSpell(*d, spell, d->guid, nullptr, nowMs, true); };
    auto liftoff = [&](Entity* d) { if (ok(d)) emit(SimEvent::Emote, d->guid, 0, EMOTE_ONESHOT_LIFTOFF, 0, 0, 0); };
    auto hover = [&](Entity* d, uint32_t spell) {
        if (!ok(d)) return;
        castSpell(*d, SPELL_HOVER, d->guid, nullptr, nowMs, true);   // AddAura(17131)
        castSpell(*d, spell, d->guid, nullptr, nowMs, true);
    };
    switch (s.stage) {
        case 0: {   // summon the other dragons
            for (const Loc& l : kBoardNpcs) {
                Entity* e = summonCreature(l.entry, l.x, l.y, l.z, l.o, 0, nowMs);
                if (!e) continue;
                e->summonType = 5;
                if (l.entry == NPC_FANDRAL) s.fandral = e->guid;
                else {   // (the dragons lose their npc flags)
                    e->npcFlags = 0;
                    emit(SimEvent::UnitField, e->guid, 0, 147, 0, 0, 0);
                    (l.entry == NPC_MERITHRA ? s.merithra : l.entry == NPC_CAELESTRASZ ? s.caelestrasz : s.arygos) = e->guid;
                }
            }
            after(2000);
            break;
        }
        case 1: aqSay(*an, SAY_ANACHRONOS_INTRO_1, nullptr); after(3000); break;
        case 2:   // summon the warriors; the gate opens (quietly) if it was shut
            aqGateSummonArmy(nowMs);
            aqGateSetup(AQ_OPEN_IF_CLOSED);
            emit(SimEvent::Emote, an->guid, 0, EMOTE_ONESHOT_SHOUT, 0, 0, 0);
            after(3000);
            break;
        case 3:
            if (ok(fandral)) { fandral->o = angleTo(fandral->x, fandral->y, an->x, an->y); aqSay(*fandral, SAY_FANDRAL_INTRO_2, nullptr); }
            after(6000);
            break;
        case 4:
            if (ok(merithra)) {
                if (ok(fandral)) fandral->o = angleTo(fandral->x, fandral->y, merithra->x, merithra->y);
                aqSay(*merithra, EMOTE_MERITHRA_GLANCE, nullptr);
            }
            after(2000);
            break;
        case 5: if (ok(merithra)) aqSay(*merithra, SAY_MERITHRA_INTRO_3, nullptr); after(3000); break;
        case 6:
            if (ok(arygos)) { aqSay(*arygos, EMOTE_ARYGOS_NOD, nullptr); emit(SimEvent::Emote, arygos->guid, 0, EMOTE_ONESHOT_YES, 0, 0, 0); }
            after(4000);
            break;
        case 7: if (ok(caelestrasz)) aqSay(*caelestrasz, SAY_CAELESTRASZ_INTRO_4, nullptr); after(9000); break;
        case 8: if (ok(merithra)) aqSay(*merithra, SAY_MERITHRA_INTRO_5, nullptr); after(5000); break;
        case 9:   // Merithra to attack - continues when the point is reached
            aqGateSendDragon(merithra, nowMs);
            s.nextAt = 0;
            break;
        case 10: transform(merithra, SPELL_GREEN_DRAGON_TRANSFORM); after(2000); break;
        case 11: liftoff(merithra); after(1000); break;
        case 12:
            if (ok(arygos)) aqSay(*arygos, SAY_ARYGOS_ATTACK_2, nullptr);
            hover(merithra, SPELL_MERITHRA_WAKE);
            after(3000);
            break;
        case 13: aqGateCastOnEnemies(SPELL_WAKE_VISUAL, nowMs); after(5000); break;
        case 14:   // Merithra on flight
            aqGateFly(merithra, nowMs, kMove[0][0], kMove[0][1], kMove[0][2], 20000);
            after(1000);
            break;
        case 15: aqGateSendDragon(arygos, nowMs); s.nextAt = 0; break;
        case 16: transform(arygos, SPELL_BLUE_DRAGON_TRANSFORM); after(2000); break;
        case 17: liftoff(arygos); after(1000); break;
        case 18: hover(arygos, SPELL_ARYGOS_VENGEANCE); after(3000); break;
        case 19: aqGateCastOnEnemies(SPELL_VENGEANCE_VISUAL, nowMs); after(3000); break;
        case 20:
            aqGateSetup(AQ_PREPARE_CLOSE);
            aqGateFly(arygos, nowMs, kMove[0][0], kMove[0][1], kMove[0][2], 20000);
            after(1000);
            break;
        case 21: if (ok(caelestrasz)) aqSay(*caelestrasz, SAY_CAELESTRASZ_ATTACK_4, nullptr); after(1000); break;
        case 22: aqGateSendDragon(caelestrasz, nowMs); s.nextAt = 0; break;
        case 23: transform(caelestrasz, SPELL_RED_DRAGON_TRANSFORM); after(2000); break;
        case 24: liftoff(caelestrasz); after(1000); break;
        case 25: hover(caelestrasz, SPELL_CAELESTRASZ_MOLTEN_RAIN); after(3000); break;
        case 26:
            aqGateCastOnEnemies(SPELL_MOLTEN_RAIN_VISUAL, nowMs);
            aqGateCastOnEnemies(SPELL_MOLTEN_RAIN_DAMAGE, nowMs);
            after(5000);
            break;
        case 27:   // Caelestrasz on flight
            aqGateFly(caelestrasz, nowMs, kMove[0][0], kMove[0][1], kMove[0][2], 20000);
            if (ok(fandral)) an->o = angleTo(an->x, an->y, fandral->x, fandral->y);
            aqSay(*an, SAY_ANACHRONOS_SEAL_1, nullptr);
            after(5000);
            break;
        case 28:
            if (ok(fandral)) { fandral->o = angleTo(fandral->x, fandral->y, an->x, an->y); aqSay(*fandral, SAY_FANDRAL_SEAL_2, nullptr); }
            after(3000);
            break;
        case 29: aqSay(*an, SAY_ANACHRONOS_SEAL_3, nullptr); after(1000); break;
        case 30:   // Anachronos and Fandral to the gate
            aqGateMove(*an, kMove[1][0], kMove[1][1], kMove[1][2], POINT_GATE, false);
            after(1000);
            break;
        case 31:
            if (ok(fandral)) aqGateMove(*fandral, kMove[2][0], kMove[2][1], kMove[2][2], POINT_GATE, false);
            s.nextAt = 0;
            break;
        case 32:
            castSpell(*an, SPELL_PRISMATIC_BARRIER, an->guid, nullptr, nowMs, true);
            aqGateAnimate(gameObject(s.barrier), AQ_CLOSE);
            after(5000);
            break;
        case 33:
            castSpell(*an, SPELL_GLYPH_OF_WARDING, an->guid, nullptr, nowMs, true);
            aqGateAnimate(gameObject(s.runes), AQ_CLOSE);
            after(4000);
            break;
        case 34: aqSay(*an, SAY_ANACHRONOS_SEAL_5, nullptr); after(3000); break;
        case 35:
            if (ok(fandral)) {
                castSpell(*fandral, SPELL_CALL_ANCIENTS, fandral->guid, nullptr, nowMs, true);
                aqGateAnimate(gameObject(s.roots), AQ_CLOSE);
                aqSay(*fandral, SAY_FANDRAL_SEAL_6, nullptr);
            }
            after(9000);
            break;
        case 36:
            if (ok(fandral)) {
                aqSay(*fandral, EMOTE_FANDRAL_EXHAUSTED, nullptr);
                aqGateStand(*fandral, 8);
                an->o = angleTo(an->x, an->y, fandral->x, fandral->y);
            }
            after(1000);
            break;
        case 37: aqSay(*an, SAY_ANACHRONOS_EPILOGUE_1, nullptr); after(6000); break;
        case 38: aqSay(*an, SAY_ANACHRONOS_EPILOGUE_2, nullptr); after(5000); break;
        case 39: aqSay(*an, SAY_ANACHRONOS_EPILOGUE_3, nullptr); after(15000); break;
        case 40:
            setVirtualItem(*an, 0, ITEM_SCEPTER);
            sendVirtualItems(*an);
            if (ok(fandral)) aqSay(*an, EMOTE_ANACHRONOS_SCEPTER, fandral);
            after(1500);
            break;
        case 41:
            setVirtualItem(*an, 0, 0);
            sendVirtualItems(*an);
            emit(SimEvent::Emote, an->guid, 0, EMOTE_ONESHOT_BEG, 0, 0, 0);
            after(1500);
            break;
        case 42:
            if (ok(fandral)) {
                setVirtualItem(*fandral, 0, ITEM_SCEPTER);
                sendVirtualItems(*fandral);
                aqGateStand(*fandral, 0);
                aqSay(*fandral, SAY_FANDRAL_EPILOGUE_4, nullptr);
            }
            after(3000);
            break;
        case 43: if (ok(fandral)) aqSay(*fandral, SAY_FANDRAL_EPILOGUE_5, nullptr); after(9000); break;
        case 44:
            if (ok(fandral)) {
                castSpell(*fandral, SPELL_SHATTER_HAMMER, fandral->guid, nullptr, nowMs, true);
                aqSay(*fandral, EMOTE_FANDRAL_SHATTER, nullptr);
                setVirtualItem(*fandral, 0, 0);
                sendVirtualItems(*fandral);
            }
            after(3000);
            break;
        case 45:
            if (ok(fandral)) aqGateMove(*fandral, kMove[3][0], kMove[3][1], kMove[3][2], POINT_SCEPTER, true);
            aqSay(*an, SAY_ANACHRONOS_EPILOGUE_6, nullptr);
            s.nextAt = 0;
            break;
        case 46:
            if (ok(fandral)) {
                aqGateMove(*fandral, kMove[7][0], kMove[7][1], kMove[7][2], POINT_EXIT, false);
                aqGateDespawn(*fandral, 15000, nowMs);
            }
            after(4000);
            break;
        case 47: aqSay(*an, EMOTE_ANACHRONOS_DISPPOINTED, nullptr); after(1000); break;
        case 48:
            aqGateMove(*an, kMove[5][0], kMove[5][1], kMove[5][2], POINT_SCEPTER_1, true);
            s.nextAt = 0;
            break;
        case 49:
            aqGateMove(*an, kMove[6][0], kMove[6][1], kMove[6][2], POINT_SCEPTER_2, true);
            aqGateStand(*an, 0);
            s.nextAt = 0;
            break;
        case 50:   // complete the quest
            if (player_ && questInLog(QUEST_PAWN) && !questComplete(QUEST_PAWN) && !questFailed(QUEST_PAWN)) questEventHappens(QUEST_PAWN);
            aqGateStand(*an, 0);
            after(4000);
            break;
        case 51:   // to the exit
            aqGateMove(*an, kMove[8][0], kMove[8][1], kMove[8][2], POINT_EXIT, false);
            s.nextAt = 0;
            break;
        case 52:   // (the bronze form: the transform spell the original calls)
            an->speed = 2.5f;
            aqGateFlags(*an, FLAG_NOT_SELECTABLE | FLAG_SPAWNING | FLAG_IMMUNE_TO_NPC, 0);
            castSpell(*an, SPELL_BRONZE_DRAGON_TRANSFORM, an->guid, nullptr, nowMs, true);
            after(1000);
            break;
        case 53: emit(SimEvent::Emote, an->guid, 0, EMOTE_ONESHOT_LIFTOFF, 0, 0, 0); after(1000); break;
        case 54:
            aqGateFly(an, nowMs, kMove[9][0], kMove[9][1], kMove[9][2], 5000);
            s.nextAt = 0;
            s.active = false;   // the scene is over; Anachronos is on his way out (blocks nothing: he is gone in 5 s)
            s.done = true;
            break;
        default: s.nextAt = 0; break;
    }
}

// ---------------------------------------------------------------- the Scarab Gong
void World::aqGateQuestRewarded(uint32_t id, uint64_t ender, uint32_t nowMs) {
    if (id != QUEST_BANG_A_GONG) return;
    (void)ender;
    const uint32_t awarded = savedVariables_.count(VAR_WE_GONG_BANG_TIMES) ? savedVariables_[VAR_WE_GONG_BANG_TIMES] : 0;
    savedVariables_[VAR_WE_GONG_BANG_TIMES] = awarded + 1;   // the black crystals given
    if (awarded != 0 || !player_) return;   // only the first to ring it
    Entity* gong = aqGateGo(GO_SCARAB_GONG, player_->x, player_->y, 150.0f);
    if (!gong) return;
    AqGong& g = aqGong_;
    g = AqGong();
    g.gong = gong->guid;
    g.barrier = aqGateGo(GO_AQ_BARRIER, gong->x, gong->y, 150.0f) ? aqGateGo(GO_AQ_BARRIER, gong->x, gong->y, 150.0f)->guid : 0;
    g.runes = aqGateGo(GO_AQ_GATE_RUNES, gong->x, gong->y, 150.0f) ? aqGateGo(GO_AQ_GATE_RUNES, gong->x, gong->y, 150.0f)->guid : 0;
    g.roots = aqGateGo(GO_AQ_GATE_ROOTS, gong->x, gong->y, 150.0f) ? aqGateGo(GO_AQ_GATE_ROOTS, gong->x, gong->y, 150.0f)->guid : 0;
    if (!g.barrier || !g.runes || !g.roots) { g = AqGong(); return; }
    uint32_t extra = 0;
    // abort "A Pawn on the Eternal Board" if it is running
    if (aqScene_.active || nearestOfEntry(NPC_ANACHRONOS, gong->x, gong->y, 180.0f)) {
        if (aqScene_.active) aqGateAbort(nowMs);
        extra = 8000;
    }
    // should not be open
    if (const Entity* b = gameObject(g.barrier); b && b->goState == 0) { g = AqGong(); return; }
    aiSay(*gong, GLOBAL_TEXT_CHAMPION, -1, player_);   // SendBroadcastTextToWorld
    g.active = true;
    g.nextAt = nowMs + 1000 + extra;
}

void World::tickAqGate(uint32_t nowMs) {
    AqGateScene& s = aqScene_;
    if (s.active || !s.moves.empty()) {
        // movement: each walker keeps heading to its point; arrival is MovementInform
        for (size_t i = 0; i < s.moves.size();) {
            const AqGateScene::Move m = s.moves[i];
            Entity* e = entity(m.guid);
            if (!e || !e->used || !e->alive()) { s.moves.erase(s.moves.begin() + (long)i); continue; }
            Brain& b = brain(*e, nowMs);
            const float d = std::hypot(e->x - m.x, e->y - m.y);
            if (e->scriptFly) {   // the flight: the height closes in as it goes
                const float dz = m.z - e->z;
                e->z += std::max(-0.4f, std::min(0.4f, dz * 0.05f));
            }
            if (d <= 1.5f) {
                s.moves.erase(s.moves.begin() + (long)i);
                b.scriptMove = 0; e->moving = false;
                aqGateArrived(*e, m.point, nowMs);
                continue;
            }
            b.scriptMove = 1; b.scriptX = m.x; b.scriptY = m.y;
            ++i;
        }
        if (s.active && s.nextAt && nowMs >= s.nextAt) {
            s.nextAt = 0;
            aqGateStage(nowMs);
            if (s.active || s.done) ++s.stage;
            if (s.done) { s.done = false; s.active = false; }
        }
        if (s.active) {
            // JustDied: Anachronos killed - the scene is aborted
            const Entity* an = entity(s.anachronos);
            if (!an || !an->used || !an->alive()) aqGateAbort(nowMs);
        }
    }
    AqGong& g = aqGong_;
    if (g.active && g.nextAt && nowMs >= g.nextAt) {
        Entity* gong = gameObject(g.gong);
        auto open = [&](uint64_t guid, uint32_t sound) {   // ResetDoorOrButton + UseDoorOrButton, the sound
            if (Entity* go = gameObject(guid)) { aqGateSetState(*go, 0); aqGateSetVisible(*go, true); }
            if (gong) emit(SimEvent::PlaySound, gong->guid, 0, sound, 0, 0, 0);
        };
        switch (g.step) {
            case 0: open(g.roots, SOUND_ROOTS_OPEN); g.nextAt = nowMs + 5000; ++g.step; break;
            case 1: open(g.runes, SOUND_RUNES_OPEN); g.nextAt = nowMs + 8000; ++g.step; break;
            case 2: open(g.barrier, SOUND_DOOR_OPEN); g.nextAt = nowMs + 10000; ++g.step; break;
            default:   // the war stage: the time of the ringing is saved, the event is done
                savedVariables_[VAR_WE_GONG_TIME] = (uint32_t)std::time(nullptr);
                g = AqGong();
                break;
        }
    }
}

}  // namespace offline
}  // namespace w3n
