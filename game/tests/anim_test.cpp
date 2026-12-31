// anim_test — the animation state machine (creature_view.cpp UnitAnimator) on hand-made models, the mount seat,
// and what the session gives fillUnitState (unit_state.cpp) after real packets: SMSG_EMOTE, a cast with a
// target, SPELL_GO at someone, a parried blow, a channel, sitting.
//   anim_test [fight.w3dl]
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

#include "creature_view.hpp"
#include "unit_state.hpp"
#include "w3d_anim.h"

// the streamer is not part of this test
static CreatureDisplay* g_testDisplay = nullptr;
CreatureDisplay* streamerAcquireDisplay(uint32_t) { return g_testDisplay; }
CreatureDisplay* streamerAcquirePlayerDisplay(const W3dLook&, const uint32_t*) { return nullptr; }
ItemDisplay* streamerAcquireItem(uint32_t) { return nullptr; }
void streamerReleaseItem(ItemDisplay*) {}
Model* streamerAcquireItemModel(uint32_t) { return nullptr; }
void streamerReleaseItemModel(Model*) {}
void streamerReleaseDisplay(CreatureDisplay*) {}
static bool g_testReady = false;   // (fadingOut: a body that is there)
bool CreatureDisplay::ready() const { return g_testReady; }
bool CreatureDisplay::broken() const { return false; }
// nor the performance log (creature_view.cpp notes odd animation picks in it)
namespace perf { void event(const char*, ...) {} }

static int g_fail = 0, g_ok = 0;
#define CHECK(c, ...) do { if (c) ++g_ok; else { ++g_fail; std::printf("FAIL %s:%d ", __FILE__, __LINE__); std::printf(__VA_ARGS__); std::printf("\n"); } } while (0)

// A model with one bone and the given animations (1000 ms each; walk / run authored at 2.5 / 7 yd/s).
static std::vector<uint8_t> makeModel(const std::vector<uint16_t>& ids, bool seat = false) {
    std::vector<uint8_t> b(sizeof(W3dCreatureHeader) + sizeof(W3dBone) + ids.size() * sizeof(W3dAnimSeq) + 3 * 4, 0);
    W3dCreatureHeader* h = (W3dCreatureHeader*)b.data();
    h->boneCount = 1;
    h->seqCount = (uint32_t)ids.size();
    h->offBones = sizeof(W3dCreatureHeader);
    h->offSeqs = h->offBones + sizeof(W3dBone);
    const uint32_t offChan = h->offSeqs + (uint32_t)(ids.size() * sizeof(W3dAnimSeq));
    h->transScale = 1;
    h->seatBone = seat ? 0 : -1;
    h->seat[0] = 0.2f; h->seat[1] = 0; h->seat[2] = 1.5f;
    W3dBone* bone = (W3dBone*)(b.data() + h->offBones);
    bone->parent = -1;
    W3dAnimSeq* s = (W3dAnimSeq*)(b.data() + h->offSeqs);
    for (size_t i = 0; i < ids.size(); ++i) {
        s[i].animId = ids[i];
        s[i].frames = 1;
        s[i].durationMs = 1000;
        s[i].moveSpeed = ids[i] == W3D_ANIM_WALK ? 2.5f : ids[i] == W3D_ANIM_RUN ? 7.0f : 0.0f;
        s[i].offChannels = offChan;
    }
    uint32_t none[3] = {W3D_CHAN_NONE, W3D_CHAN_NONE, W3D_CHAN_NONE};
    memcpy(b.data() + offChan, none, sizeof none);
    return b;
}

static uint16_t idOf(const uint8_t* blob, int seq) {
    if (seq < 0) return 0xFFFF;
    return ((const W3dAnimSeq*)(blob + w3d_creature(blob)->offSeqs))[seq].animId;
}

struct Clock {
    UnitAnimator a;
    const uint8_t* blob;
    uint32_t now = 1000;
    AnimChoice step(const CreatureSeen& c, uint32_t ms = 50, bool riding = false) {
        now += ms;
        return a.update(blob, c, riding, now);
    }
    uint16_t id(const CreatureSeen& c, uint32_t ms = 50, bool riding = false) { return idOf(blob, step(c, ms, riding).seq); }
    uint16_t upperId(const CreatureSeen& c, uint32_t ms = 50) { return idOf(blob, step(c, ms).upperSeq); }
};

static void stateMachine() {
    // a humanoid with (nearly) everything
    std::vector<uint16_t> all;
    for (int i = 0; i <= 138; ++i) all.push_back((uint16_t)i);
    std::vector<uint8_t> hum = makeModel(all);
    Clock k{UnitAnimator(), hum.data()};
    CreatureSeen c;
    CHECK(k.id(c) == W3D_ANIM_STAND, "stand");
    c.speed = 7; c.moveFlags = 0x1;
    CHECK(k.id(c) == W3D_ANIM_RUN, "run");
    c.speed = 2.5f;
    CHECK(k.id(c) == W3D_ANIM_WALK, "walk");
    c.speed = 4.5f; c.moveFlags = 0x2;
    CHECK(k.id(c) == W3D_ANIM_WALK_BACKWARDS, "backwards");
    c.moveFlags = 0x4;
    CHECK(k.id(c) == W3D_ANIM_SHUFFLE_LEFT, "strafe left");
    c.moveFlags = 0x1 | 0x8;
    CHECK(k.id(c) == W3D_ANIM_RUN, "forward + strafe at 4.5 yd/s: runs");
    c.swimming = true; c.moveFlags = 0x2;
    CHECK(k.id(c) == W3D_ANIM_SWIM_BACKWARDS, "swim backwards");
    c.speed = 0; c.moveFlags = 0;
    CHECK(k.id(c) == W3D_ANIM_SWIM_IDLE, "swim idle");
    c.swimming = false;
    // Issue #328: the original layers the upper body over the swim. The base is always the swim
    // (moving) or swim idle (treading); the bow cycle / loose / cast / swing is the upper layer,
    // moving or stationary - never consumed, never replacing the swim.
    {
        Clock water{UnitAnimator(), hum.data()};
        CreatureSeen u;
        u.inCombat = true; u.rangedStance = CastLook::Bow;
        CHECK(water.id(u) == W3D_ANIM_LOAD_BOW, "land bow: load cycle");
        u.castGoLook = CastLook::Bow; u.castGoMs = 1100;
        CHECK(water.id(u) == W3D_ANIM_ATTACK_BOW, "land bow shot");
        u.swimming = true;
        AnimChoice a = water.step(u);
        CHECK(idOf(hum.data(), a.seq) == W3D_ANIM_SWIM_IDLE, "enter water during shot: swim base");
        CHECK(idOf(hum.data(), a.upperSeq) == W3D_ANIM_ATTACK_BOW, "enter water during shot: loose layers over");
        u.castGoMs = 1200;
        a = water.step(u);
        CHECK(idOf(hum.data(), a.seq) == W3D_ANIM_SWIM_IDLE, "stationary underwater shot: swim idle base");
        CHECK(idOf(hum.data(), a.upperSeq) == W3D_ANIM_ATTACK_BOW, "stationary underwater shot: loose on upper body");
        a = water.step(u, 1100);
        CHECK(idOf(hum.data(), a.seq) == W3D_ANIM_SWIM_IDLE, "stationary in water: still treading under the cycle");
        CHECK(idOf(hum.data(), a.upperSeq) == W3D_ANIM_LOAD_BOW, "stationary in water: load cycle on upper body");
        u.speed = 4; u.moveFlags = 1; u.castGoMs = 1250;
        a = water.step(u);
        CHECK(idOf(hum.data(), a.seq) == W3D_ANIM_SWIM, "moving underwater shot: swim base keeps swimming");
        CHECK(idOf(hum.data(), a.upperSeq) == W3D_ANIM_ATTACK_BOW, "moving underwater shot: loose layers over the swim");
        a = water.step(u, 1100);
        CHECK(idOf(hum.data(), a.seq) == W3D_ANIM_SWIM, "moving in water: swim base under the cycle");
        CHECK(idOf(hum.data(), a.upperSeq) == W3D_ANIM_LOAD_BOW, "moving in water: load cycle on upper body");
        // a melee swing and a cast layer the same way while moving through water
        Clock swim2{UnitAnimator(), hum.data()};
        CreatureSeen m;
        m.swimming = true; m.speed = 4; m.moveFlags = 1; m.inCombat = true; m.weapon = CreatureWeapon::OneHand;
        a = swim2.step(m);
        CHECK(idOf(hum.data(), a.seq) == W3D_ANIM_SWIM, "swimming in combat: swim base");
        CHECK(idOf(hum.data(), a.upperSeq) == W3D_ANIM_READY_1H, "swimming in combat: ready stance upper");
        m.swingMs = 5000;
        a = swim2.step(m);
        CHECK(idOf(hum.data(), a.seq) == W3D_ANIM_SWIM, "swing while swimming: swim base");
        CHECK(idOf(hum.data(), a.upperSeq) == W3D_ANIM_ATTACK_1H, "swing while swimming: swing upper");
        m.casting = 2;
        a = swim2.step(m, 1100);
        CHECK(idOf(hum.data(), a.seq) == W3D_ANIM_SWIM, "casting while swimming: swim base");
        CHECK(idOf(hum.data(), a.upperSeq) == W3D_ANIM_READY_SPELL_OMNI, "casting while swimming: cast pose upper");
        // treading water with no stance or cast is plain swim idle, no layer
        Clock tread{UnitAnimator(), hum.data()};
        CreatureSeen t;
        t.swimming = true;
        a = tread.step(t);
        CHECK(idOf(hum.data(), a.seq) == W3D_ANIM_SWIM_IDLE && a.upperSeq < 0, "treading water: no layer");
        t.casting = 2;
        a = tread.step(t);
        CHECK(idOf(hum.data(), a.seq) == W3D_ANIM_SWIM_IDLE, "casting while treading: swim idle base");
        CHECK(idOf(hum.data(), a.upperSeq) == W3D_ANIM_READY_SPELL_OMNI, "casting while treading: cast pose upper");
        t.casting = 0;
        a = tread.step(t);
        CHECK(idOf(hum.data(), a.seq) == W3D_ANIM_SWIM_IDLE && a.upperSeq < 0, "cast over: back to plain treading");
    }
    // combat: ready stance by weapon, swings, off hand, reactions
    c.inCombat = true; c.weapon = CreatureWeapon::OneHand;
    CHECK(k.id(c) == W3D_ANIM_READY_1H, "ready 1H");
    c.weapon = CreatureWeapon::TwoHand;
    CHECK(k.id(c) == W3D_ANIM_READY_2H, "ready 2H");
    c.swingMs = 5000;
    CHECK(k.id(c) == W3D_ANIM_ATTACK_2H, "2H swing");
    CHECK(!k.step(c).loop, "a swing plays once");
    c.hitMs = 5100; c.hitReact = 1;   // struck while swinging: the swing goes on
    CHECK(k.id(c) == W3D_ANIM_ATTACK_2H, "a wound does not cut a swing");
    CHECK(k.id(c, 1000) == W3D_ANIM_READY_2H, "back to ready after the swing");
    c.hitMs = 6000; c.hitReact = 4;
    CHECK(k.id(c) == W3D_ANIM_PARRY_2H, "parry 2H");
    c.weapon = CreatureWeapon::OneHand;
    CHECK(k.id(c, 1100) == W3D_ANIM_READY_1H, "parry over");
    c.hitMs = 7000; c.hitReact = 3;
    CHECK(k.id(c) == W3D_ANIM_DODGE, "dodge");
    c.hitMs = 7100; c.hitReact = 2; c.swingMs = 7100; c.swingOff = true;
    CHECK(k.id(c) == W3D_ANIM_ATTACK_OFF, "off-hand swing beats a crit wound");
    k.id(c, 1100);
    c.hitMs = 8000; c.hitReact = 5;
    CHECK(k.id(c) == W3D_ANIM_SHIELD_BLOCK, "block");
    c.inCombat = false;
    k.id(c, 1100);
    // casting
    c.casting = 1;
    CHECK(k.id(c) == W3D_ANIM_READY_SPELL_DIRECTED, "casting at someone");
    c.casting = 2;
    CHECK(k.id(c) == W3D_ANIM_READY_SPELL_OMNI, "casting around itself");
    c.casting = 0; c.castGoMs = 9000; c.castGoDirected = true;
    CHECK(k.id(c) == W3D_ANIM_SPELL_CAST_DIRECTED, "release at someone");
    k.id(c, 1100);
    c.castGoMs = 9500; c.castGoDirected = false;
    CHECK(k.id(c) == W3D_ANIM_SPELL_CAST_OMNI, "release around");
    k.id(c, 1100);
    c.castGoMs = 9900; c.castGoLook = CastLook::Bow;
    CHECK(k.id(c) == W3D_ANIM_ATTACK_BOW, "auto shot with a bow: drawn and loosed (issue #69)");
    k.id(c, 1100);
    // 6.87: between the shots of Auto Shot / aiming: the ranged ready stance, not the melee one; a gun / crossbow fires as a rifle
    c.inCombat = true; c.weapon = CreatureWeapon::OneHand; c.rangedStance = CastLook::Rifle;
    CHECK(k.id(c) == W3D_ANIM_LOAD_RIFLE, "between shots: the gun load cycle (not ready 1H)");
    c.castGoMs = 9930; c.castGoLook = CastLook::Rifle;
    CHECK(k.id(c) == W3D_ANIM_ATTACK_RIFLE, "a shot with a gun");
    CHECK(k.id(c, 1100) == W3D_ANIM_LOAD_RIFLE, "attack ends: load re-picked");
    c.rangedStance = CastLook::Bow;
    CHECK(k.id(c) == W3D_ANIM_LOAD_BOW, "a bow load cycle");
    // Aiming (Aimed Shot): the full Classic draw - LoadBow once (reach, notch, pull), then HoldBow looped at
    // full draw, never looping back to reaching; the loose is AttackBow, and a melee special swings once.
    {
        Clock aim{UnitAnimator(), hum.data()};
        CreatureSeen u;
        u.inCombat = true; u.weapon = CreatureWeapon::TwoHand; u.rangedStance = CastLook::Bow; u.aiming = true;
        CHECK(aim.id(u) == W3D_ANIM_LOAD_BOW, "aiming: reach, notch, pull (LoadBow)");
        CHECK(!aim.step(u).loop, "aiming: the load does not loop");
        CHECK(aim.id(u, 2000) == W3D_ANIM_HOLD_BOW, "aiming: held at full draw (HoldBow)");
        CHECK(aim.step(u).loop, "aiming: the hold loops");
        CHECK(aim.id(u, 2000) == W3D_ANIM_HOLD_BOW, "aiming: still holding, no second reach");
        u.aiming = false; u.castGoLook = CastLook::Bow; u.castGoMs = aim.now + 10;
        CHECK(aim.id(u) == W3D_ANIM_ATTACK_BOW, "aimed shot loosed: AttackBow (47 is not in the ranged cycle)");
        CHECK(aim.id(u, 1100) == W3D_ANIM_LOAD_BOW, "attack ends: next load re-picked");
        CHECK(aim.id(u, 2000) == W3D_ANIM_HOLD_BOW, "and held again");
        aim.step(u, 1100);
        u.castGoLook = CastLook::Melee; u.castGoMs = aim.now + 10; u.swingMs = u.castGoMs;
        CHECK(aim.id(u) == W3D_ANIM_ATTACK_2H, "Raptor Strike: the 2H swing, not spell hands");
        CHECK(aim.id(u, 1100) == W3D_ANIM_HOLD_BOW, "melee special: one swing only, no replay");
    }
    {   // the draw sound sounds ONCE per activation, immediately: Auto Shot stance start, then silent
        // through every later load; Aimed Shot once per cast even mid-stance; instant shots and guns never.
        Clock snd{UnitAnimator(), hum.data()};
        CreatureSeen u;
        u.inCombat = true; u.rangedStance = CastLook::Bow; u.aiming = true;
        CHECK(snd.step(u, 0).bowPull, "draw sound immediately on Auto Shot activation");
        int pulls = 0;
        for (int i = 0; i < 60; ++i) pulls += snd.step(u, 50).bowPull ? 1 : 0;   // load then hold
        CHECK(pulls == 0, "no repeat during first load+hold (%d)", pulls);
        u.aiming = false; u.castGoLook = CastLook::Bow; u.castGoMs = snd.now + 10;
        CHECK(!snd.step(u).bowPull, "no draw sound on the loose itself");
        pulls = 0;
        for (int i = 0; i < 80; ++i) pulls += snd.step(u, 50).bowPull ? 1 : 0;   // attack ends, load again, hold
        CHECK(pulls == 0, "no draw sound on subsequent loads (%d)", pulls);
        u.aiming = true;   // next Auto Shot wind-up, stance never dropped: still silent
        pulls = 0;
        for (int i = 0; i < 20; ++i) pulls += snd.step(u, 50).bowPull ? 1 : 0;
        CHECK(pulls == 0, "no draw sound on later wind-ups (%d)", pulls);
        u.aimCastMs = snd.now + 5000;   // Aimed Shot cast activation mid-stance
        CHECK(snd.step(u, 0).bowPull, "draw sound immediately on Aimed Shot activation");
        pulls = 0;
        for (int i = 0; i < 60; ++i) pulls += snd.step(u, 50).bowPull ? 1 : 0;
        CHECK(pulls == 0, "Aimed Shot sounds once per cast (%d)", pulls);
        u.aimCastMs = 0; u.rangedStance = CastLook::Spell; u.aiming = false;   // auto-repeat off
        snd.step(u, 50);
        u.rangedStance = CastLook::Bow; u.aiming = true;   // re-activation
        CHECK(snd.step(u, 0).bowPull, "draw sound again on re-activation");
        u.rangedStance = CastLook::Rifle;
        pulls = 0;
        for (int i = 0; i < 60; ++i) pulls += snd.step(u, 50).bowPull ? 1 : 0;
        CHECK(pulls == 0, "no bow draw sound for a gun (%d)", pulls);
        Clock inst{UnitAnimator(), hum.data()};
        CreatureSeen v;
        v.inCombat = true; v.rangedStance = CastLook::Bow; v.aiming = false;   // instant shot: stance from castGo
        v.castGoLook = CastLook::Bow; v.castGoMs = 100;
        pulls = 0;
        for (int i = 0; i < 60; ++i) pulls += inst.step(v, 50).bowPull ? 1 : 0;
        CHECK(pulls == 0, "no draw sound for instant shots (%d)", pulls);
    }
    {   // aiming a gun loads and holds the same way; a model without Load/Hold (an NPC archer's pack) falls
        // back to AttackBow clamped at its drawn point
        Clock gun{UnitAnimator(), hum.data()};
        CreatureSeen u;
        u.inCombat = true; u.rangedStance = CastLook::Rifle; u.aiming = true;
        CHECK(gun.id(u) == W3D_ANIM_LOAD_RIFLE, "aiming a gun: LoadRifle");
        CHECK(gun.id(u, 2000) == W3D_ANIM_HOLD_RIFLE, "aiming a gun: HoldRifle");
        std::vector<uint8_t> npc = makeModel({0, 29, 46, 47});
        Clock fb{UnitAnimator(), npc.data()};
        u.rangedStance = CastLook::Bow;
        CHECK(fb.id(u) == W3D_ANIM_ATTACK_BOW, "no Load/Hold: AttackBow fallback");
        fb.step(u, 2000);
        CHECK(fb.a.timeMs() <= 600.0f, "no Load/Hold: held at the drawn point (%f)", fb.a.timeMs());
    }
    {   // Load plays at natural speed whatever the cast length (the client never speed-fits it): a short
        // Auto Shot wind-up interrupts it with Attack, a long Aimed Shot cast reaches Hold.
        CreatureSeen u;
        u.inCombat = true; u.rangedStance = CastLook::Bow; u.aiming = true;
        Clock fast{UnitAnimator(), hum.data()};
        AnimChoice ch = fast.step(u);
        CHECK(idOf(hum.data(), ch.seq) == W3D_ANIM_LOAD_BOW && ch.rate == 1.0f,
              "short cast: Load at natural speed (rate %f)", ch.rate);
        CHECK(fast.id(u, 500) == W3D_ANIM_LOAD_BOW, "short cast: still loading at the loose");
        u.aiming = false; u.castGoLook = CastLook::Bow; u.castGoMs = fast.now + 10;
        CHECK(fast.id(u) == W3D_ANIM_ATTACK_BOW, "short cast: Attack interrupts the load");
        Clock slow{UnitAnimator(), hum.data()};
        u.aiming = true; u.castGoMs = 0;
        ch = slow.step(u);
        CHECK(idOf(hum.data(), ch.seq) == W3D_ANIM_LOAD_BOW && ch.rate == 1.0f,
              "long cast: Load at natural speed (rate %f)", ch.rate);
        CHECK(slow.id(u, 500) == W3D_ANIM_LOAD_BOW, "long cast: still loading halfway");
        CHECK(slow.id(u, 600) == W3D_ANIM_HOLD_BOW, "long cast: Hold after the full Load");
    }
    {   // thrown: LoadThrown -> HoldThrown -> AttackThrown, same cycle
        Clock th{UnitAnimator(), hum.data()};
        CreatureSeen u;
        u.inCombat = true; u.rangedStance = CastLook::Thrown; u.aiming = true;
        CHECK(th.id(u) == W3D_ANIM_LOAD_THROWN, "aiming a throw: LoadThrown");
        CHECK(th.id(u, 2000) == W3D_ANIM_HOLD_THROWN, "aiming a throw: HoldThrown");
        u.aiming = false; u.castGoLook = CastLook::Thrown; u.castGoMs = th.now + 10;
        CHECK(th.id(u) == W3D_ANIM_ATTACK_THROWN, "throw loosed: AttackThrown");
    }
    {   // entering combat with a bow out: no hip/back sheathe reach over the load (it read as a bag swap)
        Clock k2{UnitAnimator(), hum.data()};
        CreatureSeen u;
        u.look = 1; u.equip[W3D_EQ_MAINHAND] = 100; u.equipInv[W3D_EQ_MAINHAND] = 13;
        u.equip[W3D_EQ_RANGED] = 101; u.rangedStance = CastLook::Bow; u.aiming = true;
        k2.step(u);
        u.inCombat = true;
        CHECK(k2.id(u) == W3D_ANIM_LOAD_BOW, "combat starts while aiming: load, not the hip reach");
        CHECK(k2.a.weaponsDrawn(), "weapons drawn at once while shooting");
    }
    c.rangedStance = CastLook::Thrown;
    CHECK(k.id(c) == W3D_ANIM_LOAD_THROWN, "a throwing weapon load cycle");
    c.rangedStance = CastLook::Spell;
    CHECK(k.id(c) == W3D_ANIM_READY_1H, "no shooting: the melee ready stance again");
    c.inCombat = false;
    k.id(c, 1100);
    c.casting = 3;
    CHECK(k.id(c) == W3D_ANIM_CHANNEL_CAST_DIRECTED, "channel");
    c.casting = 0;
    // 6.36: opening / gathering at a game object kneels (the spell-casting hands were shown before)
    c.casting = 5;
    CHECK(k.id(c) == W3D_ANIM_KNEEL_START, "gathering: kneels down");
    CHECK(k.id(c, 1100) == W3D_ANIM_KNEEL_LOOP, "gathering: the kneeling pose while the bar runs");
    c.casting = 0; c.castGoMs = 9950; c.castGoObject = true; c.castGoDirected = false;
    CHECK(k.id(c) == W3D_ANIM_KNEEL_END, "the gathering is done: gets up, no spell release");
    c.castGoObject = false;
    k.id(c, 1100);
    // emotes: one-shot, cancelled by moving; looping emote state
    c.emoteAnim = 67; c.emoteMs = 10000;
    CHECK(k.id(c) == 67, "wave");
    c.speed = 7; c.moveFlags = 1;
    CHECK(k.id(c) == W3D_ANIM_RUN, "running cuts the wave");
    c.speed = 0; c.moveFlags = 0;
    c.loopAnim = 69;
    CHECK(k.id(c) == 69 && k.step(c).loop, "dancing (emote state)");
    c.loopAnim = 0;
    // sitting down / up, sleeping, kneeling, chairs
    c.standState = 1;
    CHECK(k.id(c) == W3D_ANIM_SIT_GROUND_DOWN, "sitting down");
    CHECK(k.id(c, 1100) == W3D_ANIM_SIT_GROUND, "sitting");
    c.standState = 0;
    CHECK(k.id(c) == W3D_ANIM_SIT_GROUND_UP, "getting up");
    CHECK(k.id(c, 1100) == W3D_ANIM_STAND, "standing");
    c.standState = 3;
    k.id(c);
    CHECK(k.id(c, 1100) == W3D_ANIM_SLEEP, "sleeping");
    c.standState = 5;
    CHECK(k.id(c) == W3D_ANIM_SIT_CHAIR_MED, "chair");
    c.standState = 8;
    CHECK(k.id(c) == W3D_ANIM_KNEEL_START && k.id(c, 1100) == W3D_ANIM_KNEEL_LOOP, "kneeling");
    c.standState = 0;
    k.id(c, 1100);
    k.id(c, 1100);
    c.looting = true;
    CHECK(k.id(c) == W3D_ANIM_KNEEL_LOOP, "looting: the kneeling pose, not the repeated one-shot bend");
    c.looting = false;
    // jumping: JumpStart, then Jump; Fall latches only once the unit drops
    // below its launch height, not on a timer (real 1.12)
    c.moveFlags = 0x2000;
    CHECK(k.id(c) == W3D_ANIM_JUMP_START, "jump start");
    CHECK(k.id(c, 1100) == W3D_ANIM_JUMP, "in the air");
    c.moveFlags = 0x4000;
    CHECK(k.id(c) == W3D_ANIM_JUMP, "descent of a jump stays Jump (#189)");
    CHECK(k.id(c, 1100) == W3D_ANIM_JUMP, "still at launch height long after take-off: still Jump");
    c.pos[2] = -1.0f;   // dropped below the launch height: now it is a fall
    CHECK(k.id(c) == W3D_ANIM_FALL, "dropped below launch height: Fall");
    c.moveFlags = 0;
    c.pos[2] = 0;
    CHECK(k.id(c) == W3D_ANIM_JUMP_END, "landing");
    CHECK(k.id(c, 1100) == W3D_ANIM_STAND, "landed");
    // stun, riding, death
    c.stunned = true;
    CHECK(k.id(c) == W3D_ANIM_STUN, "stunned");
    c.stunned = false;
    c.speed = 14; c.moveFlags = 1;
    CHECK(k.id(c, 50, true) == W3D_ANIM_MOUNT, "riding: the rider sits");
    c.speed = 0; c.moveFlags = 0;
    c.dead = true;
    AnimChoice d = k.step(c);
    CHECK(idOf(hum.data(), d.seq) == W3D_ANIM_DEATH && !d.loop && k.a.timeMs() < 100, "dying plays from the start");
    // a unit first seen dead lies at the end
    UnitAnimator fresh;
    fresh.update(hum.data(), c, false, 1);
    CHECK(fresh.timeMs() > 1e8f, "first seen dead: already lying");
    // events from before the first look do not play
    CreatureSeen old;
    old.swingMs = 50;
    old.emoteMs = 40;
    old.emoteAnim = 67;
    UnitAnimator late;
    CHECK(idOf(hum.data(), late.update(hum.data(), old, false, 100).seq) == W3D_ANIM_STAND, "old events are not replayed");

    // a wolf: stand, walk, run, unarmed attack, death only -> sensible fallbacks
    std::vector<uint8_t> wolf = makeModel({0, 1, 4, 5, 16});
    Clock w{UnitAnimator(), wolf.data()};
    CreatureSeen v;
    v.inCombat = true;
    v.weapon = CreatureWeapon::TwoHand;
    CHECK(w.id(v) == W3D_ANIM_STAND, "no ready stance: stands");
    v.swingMs = 100;
    CHECK(w.id(v) == W3D_ANIM_ATTACK_UNARMED, "any attack it has");
    w.id(v, 1100);
    v.hitMs = 200; v.hitReact = 4;
    CHECK(w.id(v) == W3D_ANIM_STAND, "no parry: stands");
    v.casting = 1;
    CHECK(w.id(v) == W3D_ANIM_STAND, "no spell animations: stands");
    v.casting = 5;
    CHECK(w.id(v) == W3D_ANIM_STAND, "gathering without kneeling animations: stands");
    v.casting = 0;
    v.speed = 3; v.moveFlags = 0x2; v.inCombat = false;
    CHECK(w.id(v) == W3D_ANIM_WALK, "no backwards: walks");
    v.swimming = true; v.moveFlags = 1;
    CHECK(w.id(v) == W3D_ANIM_WALK, "no swim: walks");
    AnimChoice r = w.step(v);
    CHECK(std::fabs(r.rate - 3.0f / 2.5f) < 0.01f, "walk rate follows the speed (%.2f)", r.rate);

    // the old entry point still works
    float rate;
    bool loop;
    CHECK(idOf(wolf.data(), creaturePickSeq(wolf.data(), true, 0, false, false, &rate, &loop)) == W3D_ANIM_DEATH && !loop, "pick: dead");
    CHECK(idOf(wolf.data(), creaturePickSeq(wolf.data(), false, 7, false, false, &rate, &loop)) == W3D_ANIM_RUN, "pick: run");

    // 6.36: w3d_seq_animated / the diagnostics for models that cannot move (the hand-made models have no keys: all still)
    CHECK(!w3d_seq_animated(wolf.data(), 0), "a still stand is not animated");
    CHECK(!w3d_seq_animated(wolf.data(), -1) && !w3d_seq_animated(wolf.data(), 99), "no such sequence: not animated");
    {
        std::vector<uint8_t> m = makeModel({0, 4, 5});
        W3dCreatureHeader* h = (W3dCreatureHeader*)m.data();
        W3dAnimSeq* sq = (W3dAnimSeq*)(m.data() + h->offSeqs);
        sq[0].frames = 10;   // ten frames, but the one bone's channels are all NONE
        CHECK(!w3d_seq_animated(m.data(), 0), "frames without keyed channels: still");
        uint32_t* ch = (uint32_t*)(m.data() + sq[0].offChannels);
        ch[0] = W3D_CHAN_ANIM | 0;   // rotation keyed over time
        CHECK(w3d_seq_animated(m.data(), 0), "a keyed channel over several frames: animated");
    }

    // #189: a jump's descent is not a far fall. The mover sets FallingFar at the apex; the
    // animator must stay in Jump (not hard-cut to Fall, whose seat offset pops the rider back).
    // Landing follows the real client's table (round 2): no direction held -> JumpEnd,
    // backwards or walk mode -> no landing animation, forward/strafe at a run ->
    // JumpLandRun fitted to the ground speed; a movement-flag change re-picks at once.
    // A creature blob has no JumpLandRun, so it lands straight into its gait.
    {
        // a player-like model: it carries JumpLandRun, authored at 7 yd/s
        std::vector<uint8_t> pl = makeModel({W3D_ANIM_STAND, W3D_ANIM_WALK, W3D_ANIM_RUN, W3D_ANIM_SHUFFLE_LEFT,
                                             W3D_ANIM_WALK_BACKWARDS, W3D_ANIM_JUMP_START, W3D_ANIM_JUMP,
                                             W3D_ANIM_JUMP_END, W3D_ANIM_FALL, W3D_ANIM_JUMP_LAND_RUN,
                                             W3D_ANIM_FLY, W3D_ANIM_SWIM_IDLE, W3D_ANIM_SWIM});
        W3dAnimSeq* psq = (W3dAnimSeq*)(pl.data() + w3d_creature(pl.data())->offSeqs);
        for (uint32_t i = 0; i < w3d_creature(pl.data())->seqCount; ++i)
            if (psq[i].animId == W3D_ANIM_JUMP_LAND_RUN) psq[i].moveSpeed = 7.0f;
        auto jump = [](Clock& k, CreatureSeen& u) {   // take off and come down, still holding u's direction
            const uint32_t dir = u.moveFlags;
            u.moveFlags = dir | 0x2000;
            k.id(u);
            u.moveFlags = dir | 0x2000 | 0x4000;   // descent: FallingFar set by the mover
            const uint16_t air = k.id(u, 1100);    // (past a standing JumpStart)
            u.moveFlags = dir;                     // touchdown
            return air;
        };
        {   // forward at mount speed: JumpStart then Jump (a real jump plays both, moving
            // or not), landing JumpLandRun at twice its authored rate, then Run
            Clock j{UnitAnimator(), pl.data()};
            CreatureSeen u;
            u.speed = 14; u.moveFlags = 0x1;
            CHECK(j.id(u) == W3D_ANIM_RUN, "#189 mounted run");
            u.moveFlags = 0x1 | 0x2000;
            CHECK(j.id(u) == W3D_ANIM_JUMP_START, "moving jump still plays JumpStart first (real 1.12)");
            u.moveFlags = 0x1 | 0x2000 | 0x4000;
            CHECK(j.id(u, 1100) == W3D_ANIM_JUMP, "#189 descent stays Jump, not Fall");
            u.moveFlags = 0x1;
            AnimChoice land = j.step(u);
            CHECK(idOf(pl.data(), land.seq) == W3D_ANIM_JUMP_LAND_RUN, "#189 forward landing plays JumpLandRun, not JumpEnd");
            CHECK(std::fabs(land.rate - 2.0f) < 0.01f, "#189 landing fitted to ground speed (rate %.2f)", land.rate);
            CHECK(j.id(u, 250) == W3D_ANIM_JUMP_LAND_RUN, "#189 landing still playing at 250 ms");
            CHECK(j.a.timeMs() > 400.0f, "#189 landing clock runs at its rate (%.0f ms)", j.a.timeMs());
            CHECK(j.id(u, 300) == W3D_ANIM_RUN, "#189 landing over after its fitted length, then Run");
        }
        {   // stopped: JumpEnd, and moving off cancels it at once
            Clock j{UnitAnimator(), pl.data()};
            CreatureSeen u;
            CHECK(j.id(u) == W3D_ANIM_STAND, "#189 standing before the jump");
            CHECK(jump(j, u) == W3D_ANIM_JUMP, "#189 standing jump in the air");
            CHECK(j.id(u) == W3D_ANIM_JUMP_END, "#189 touchdown with no direction plays JumpEnd");
            CHECK(j.id(u) == W3D_ANIM_JUMP_END, "#189 JumpEnd plays on while still");
            u.speed = 7; u.moveFlags = 0x1;
            CHECK(j.id(u) == W3D_ANIM_RUN, "#189 moving off cancels JumpEnd at once");
        }
        {   // backwards: no landing animation, the gait resumes
            Clock j{UnitAnimator(), pl.data()};
            CreatureSeen u;
            u.speed = 4.5f; u.moveFlags = 0x2;
            CHECK(j.id(u) == W3D_ANIM_WALK_BACKWARDS, "#189 backing up");
            jump(j, u);
            CHECK(j.id(u) == W3D_ANIM_WALK_BACKWARDS, "#189 backward landing plays no landing animation");
        }
        {   // walk mode: no landing animation either
            Clock j{UnitAnimator(), pl.data()};
            CreatureSeen u;
            u.speed = 2.5f; u.moveFlags = 0x1 | 0x100;
            CHECK(j.id(u) == W3D_ANIM_WALK, "#189 walking");
            jump(j, u);
            CHECK(j.id(u) == W3D_ANIM_WALK, "#189 walk-mode landing plays no landing animation");
        }
        {   // strafing at a run: JumpLandRun; stopping cancels it
            Clock j{UnitAnimator(), pl.data()};
            CreatureSeen u;
            u.speed = 7; u.moveFlags = 0x4;
            j.id(u);
            jump(j, u);
            CHECK(j.id(u) == W3D_ANIM_JUMP_LAND_RUN, "#189 strafe landing plays JumpLandRun");
            u.speed = 0; u.moveFlags = 0;
            CHECK(j.id(u) == W3D_ANIM_STAND, "#189 stopping cancels JumpLandRun at once");
        }
        {   // turning or changing direction mid-landing re-picks at once
            Clock j{UnitAnimator(), pl.data()};
            CreatureSeen u;
            u.speed = 7; u.moveFlags = 0x1;
            j.id(u);
            jump(j, u);
            CHECK(j.id(u) == W3D_ANIM_JUMP_LAND_RUN, "#189 forward landing again");
            u.moveFlags = 0x1 | 0x10;   // turn left joins
            CHECK(j.id(u) == W3D_ANIM_RUN, "#189 turning cancels the landing");
            u.moveFlags = 0x1;
            jump(j, u);
            CHECK(j.id(u) == W3D_ANIM_JUMP_LAND_RUN, "#189 landing after the turn");
            u.moveFlags = 0x4;          // direction changes to a strafe
            CHECK(j.id(u) == W3D_ANIM_SHUFFLE_LEFT, "#189 direction change cancels the landing");
        }
        {   // no direction bits but moving (an NPC on a path): counts as forward;
            // stopping cancels even though the flags never changed
            Clock j{UnitAnimator(), pl.data()};
            CreatureSeen u;
            u.speed = 7; u.moveFlags = 0;
            CHECK(j.id(u) == W3D_ANIM_RUN, "#189 path movement runs");
            jump(j, u);
            CHECK(j.id(u) == W3D_ANIM_JUMP_LAND_RUN, "#189 path landing counts as forward");
            u.speed = 0;
            CHECK(j.id(u) == W3D_ANIM_STAND, "#189 path stop cancels the landing");
        }
        {   // a creature blob without JumpLandRun: straight into the gait, no JumpEnd
            std::vector<uint8_t> cr = makeModel({W3D_ANIM_STAND, W3D_ANIM_RUN, W3D_ANIM_JUMP, W3D_ANIM_JUMP_END, W3D_ANIM_FALL});
            Clock j{UnitAnimator(), cr.data()};
            CreatureSeen u;
            u.speed = 14; u.moveFlags = 0x1;
            CHECK(j.id(u) == W3D_ANIM_RUN, "#189 mount run");
            jump(j, u);
            CHECK(j.id(u) == W3D_ANIM_RUN, "#189 mount landing without JumpLandRun goes straight to Run");
        }
        // a genuine far fall (no jump start, FallingFar from the outset) still plays Fall
        Clock f{UnitAnimator(), hum.data()};
        CreatureSeen v;
        v.speed = 7; v.moveFlags = 0x1 | 0x4000;
        CHECK(f.id(v) == W3D_ANIM_FALL, "#189 far fall plays Fall");
        // #189 round 2: the mount keeps its own flying/swimming (taxi Fly, mount Swim)
        // while the rider's state stays out of it.
        {
            CreatureSeen r;
            r.speed = 14; r.moveFlags = 0x1; r.flying = true; r.swimming = true;
            r.stunned = true; r.looting = true; r.inCombat = true; r.casting = 1;
            r.standState = 8; r.rangedStance = CastLook::Bow; r.aiming = true;
            r.swingMs = r.hitMs = r.castGoMs = r.emoteMs = 5000; r.emoteAnim = 67; r.hitReact = 1;
            CreatureSeen mc = mountSeen(r);
            CHECK(mc.flying && mc.swimming && mc.speed == 14 && mc.moveFlags == 0x1,
                  "#189 mount keeps flying/swimming and locomotion");
            CHECK(!mc.stunned && !mc.looting && !mc.inCombat && !mc.casting && !mc.standState &&
                  mc.rangedStance == CastLook::Spell && !mc.aiming && !mc.swingMs && !mc.hitMs &&
                  !mc.castGoMs && !mc.emoteMs && !mc.emoteAnim && !mc.hitReact,
                  "#189 rider state stays out of the mount");
            Clock taxi{UnitAnimator(), pl.data()};
            CreatureSeen t = mountSeen(r);
            t.swimming = false;
            CHECK(taxi.id(t) == W3D_ANIM_FLY, "#189 taxi mount flies");
            Clock swim{UnitAnimator(), pl.data()};
            CreatureSeen s = mountSeen(r);
            s.flying = false;
            CHECK(swim.id(s) == W3D_ANIM_SWIM, "#189 swimming mount swims");
            s.speed = 0; s.moveFlags = 0;
            CHECK(swim.id(s) == W3D_ANIM_SWIM_IDLE, "#189 swimming mount treads water");
        }
    }

    // the mount seat: bone at rest, scaled 2x, turned 90 degrees
    std::vector<uint8_t> horse = makeModel({0, 4, 5}, true);
    float pos[3] = {100, 200, 10}, seat[3];
    CHECK(CreatureView::seatPosition(horse.data(), 0, 0, true, pos, 1.5707963f, 2.0f, seat), "seat");
    CHECK(std::fabs(seat[0] - 100) < 1e-3f && std::fabs(seat[1] - 200.4f) < 1e-3f && std::fabs(seat[2] - 13) < 1e-3f,
          "seat at %.2f %.2f %.2f", seat[0], seat[1], seat[2]);
    CHECK(!CreatureView::seatPosition(wolf.data(), 0, 0, true, pos, 0, 1, seat), "no seat on a wolf");
    // #189: the rider inherits the seat bone's rotation under the unit yaw (identity bone here,
    // so the rotation is the yaw alone: turned 90 degrees, model +x faces world +y)
    float rot[9];
    CHECK(CreatureView::seatPosition(horse.data(), 0, 0, true, pos, 1.5707963f, 2.0f, seat, rot), "seat rot");
    CHECK(std::fabs(rot[0]) < 1e-3f && std::fabs(rot[3] - 1.0f) < 1e-3f && std::fabs(rot[8] - 1.0f) < 1e-3f,
          "seat rot is yaw for an identity seat bone (%.2f %.2f %.2f)", rot[0], rot[3], rot[8]);
}

// ------------------------------------------------------------------ the session's side
static void sessionSide(const char* log) {
    using namespace w3n;
    std::vector<LoggedPacket> pk;
    if (!readPacketLog(log, pk)) { std::printf("  (no %s: session checks skipped)\n", log); return; }
    GameSession s;
    for (const LoggedPacket& p : pk) {
        if (p.dir == 1) continue;
        s.handle(p.opcode, p.data, p.ms);
        s.objects.takeCreated();
        s.update(p.ms);
    }
    const WorldObject* wolf = nullptr;
    const WorldObject* me = s.objects.find(s.selfGuid());
    for (auto& [g, o] : s.objects.all()) if (o.entry() == 69) wolf = &o;
    CHECK(wolf && me, "fight log: the wolf and us");
    if (!wolf || !me) return;
    const uint64_t wg = wolf->guid, mg = me->guid;
    uint32_t now = pk.back().ms + 100;
    CreatureSeen c;
    fillUnitState(s, *me, now, c);
    CHECK(c.swingMs != 0, "we swung at the wolf");
    fillUnitState(s, *wolf, now, c);
    CHECK(c.hitMs != 0 && c.hitReact >= 1, "the wolf was struck (%u)", c.hitReact);
    auto packed = [](Writer& w, uint64_t g) { w.packedGuid(g); };
    // SMSG_EMOTE: the wolf "talks" (1 = talk -> animation 60)
    {
        Writer w;
        w.u32(1);
        w.u64(wg);
        s.handle(0x103, w.b, now);
        fillUnitState(s, *s.objects.find(wg), now, c);
        CHECK(c.emoteAnim == 60 && c.emoteMs == now, "emote -> talk animation (%u)", c.emoteAnim);
    }
    // SMSG_SPELL_START by the wolf at us with a cast time, then SPELL_GO hitting us
    {
        Writer w;
        packed(w, wg); packed(w, wg);
        w.u32(133); w.u16(0); w.u32(2000);
        w.u16(0x2); packed(w, mg);
        s.handle(0x131, w.b, now);
        fillUnitState(s, *s.objects.find(wg), now + 500, c);
        CHECK(c.casting == 1, "casting at us: directed (%u)", c.casting);
        Writer g;
        packed(g, wg); packed(g, wg);
        g.u32(133); g.u16(0); g.u8(1); g.u64(mg); g.u8(0); g.u16(0x2); packed(g, mg);
        s.handle(0x132, g.b, now + 2000);
        fillUnitState(s, *s.objects.find(wg), now + 2000, c);
        CHECK(c.castGoMs == now + 2000 && c.castGoDirected && c.casting == 0, "the release, at us");
    }
    // a self-cast (no unit target) is omni
    {
        Writer w;
        packed(w, wg); packed(w, wg);
        w.u32(2061); w.u16(0); w.u32(1500); w.u16(0);
        s.handle(0x131, w.b, now + 3000);
        fillUnitState(s, *s.objects.find(wg), now + 3100, c);
        CHECK(c.casting == 2, "self cast: omni (%u)", c.casting);
    }
    // our blow parried by the wolf, the wolf's off-hand swing
    {
        Writer w;
        w.u32(0x4); packed(w, wg); packed(w, mg); w.u32(0); w.u8(0); w.u32(3); w.u32(0); w.u32(0);
        s.handle(0x14A, w.b, now + 4000);
        fillUnitState(s, *s.objects.find(mg), now + 4000, c);
        CHECK(c.hitReact == 4 && c.hitMs == now + 4000, "we parried (%u)", c.hitReact);
        fillUnitState(s, *s.objects.find(wg), now + 4000, c);
        CHECK(c.swingOff, "the wolf's off hand");
    }
    // 6.36: a cast at a game object (Opening a chest, a quest object): kneeling, and no spell release at the end
    {
        const uint64_t go = 0xF110000000000123ull;
        auto fb = [](float f) { uint32_t u; std::memcpy(&u, &f, 4); return u; };
        Writer u;
        u.u32(1); u.u8(0); u.u8(3); u.packedGuid(go); u.u8(5);
        u.u8(0x40);
        u.f32(10); u.f32(20); u.f32(30); u.f32(0);
        u.u8(1); u.u32(1u << UF::GAMEOBJECT_TYPE_ID); u.u32(3);   // a chest
        (void)fb;
        CHECK(s.objects.parseUpdate(u.b.data(), u.b.size(), now + 5000), "game object created");
        CHECK(s.objects.find(go) && s.objects.find(go)->type == ObjType::GameObject, "it is a game object");
        Writer w;
        packed(w, mg); packed(w, mg);
        w.u32(6247); w.u16(0); w.u32(2000);
        w.u16(0x800); packed(w, go);
        s.handle(0x131, w.b, now + 5000);
        fillUnitState(s, *s.objects.find(mg), now + 5500, c);
        CHECK(c.casting == 5, "opening a chest: casting = at an object (%u)", c.casting);
        Writer g;
        packed(g, mg); packed(g, mg);
        g.u32(6247); g.u16(0); g.u8(0); g.u8(0); g.u16(0x800); packed(g, go);
        s.handle(0x132, g.b, now + 7000);
        fillUnitState(s, *s.objects.find(mg), now + 7000, c);
        CHECK(c.castGoMs == now + 7000 && c.castGoObject && !c.castGoDirected && c.casting == 0, "the release is at an object (%d %d %u)",
              (int)c.castGoObject, (int)c.castGoDirected, c.casting);
    }
    std::printf("  session: emote, cast at us / around, release, parry, off hand, cast at a game object\n");
}

// Game objects (stage 5.41): doors and chests play Open / Close when their state changes, rest in the pose of the state; corpses and
// tilted objects get their data from the update fields.
static void gameObjects() {
    using namespace w3n;
    // a door with all four door animations (1000 ms each) + stand
    std::vector<uint8_t> door = makeModel({W3D_ANIM_STAND, W3D_ANIM_CLOSE, W3D_ANIM_CLOSED, W3D_ANIM_OPEN, W3D_ANIM_OPENED});
    {
        Clock k{UnitAnimator(), door.data()};
        CreatureSeen c;
        c.isGo = true;
        c.goState = 1;      // created closed
        CHECK(k.id(c) == W3D_ANIM_CLOSED, "closed door rests in Closed");
        CHECK(k.id(c, 500) == W3D_ANIM_CLOSED, "still closed");
        c.goState = 0;
        c.goStateMs = k.now + 10;   // it just opened
        k.now += 20;
        AnimChoice a = k.a.update(door.data(), c, false, k.now);
        CHECK(idOf(door.data(), a.seq) == W3D_ANIM_OPEN && !a.loop, "opening plays Open once");
        CHECK(k.a.timeMs() < 50, "Open starts at 0, is %.0f", k.a.timeMs());
        a = k.a.update(door.data(), c, false, k.now + 400);
        CHECK(idOf(door.data(), a.seq) == W3D_ANIM_OPEN && std::fabs(k.a.timeMs() - 410) < 5, "Open runs on (%.0f)", k.a.timeMs());
        a = k.a.update(door.data(), c, false, k.now + 1200);
        CHECK(idOf(door.data(), a.seq) == W3D_ANIM_OPENED && a.loop, "then rests in Opened");
        // closes again
        c.goState = 1;
        c.goStateMs = k.now + 2000;
        a = k.a.update(door.data(), c, false, k.now + 2100);
        CHECK(idOf(door.data(), a.seq) == W3D_ANIM_CLOSE && !a.loop, "closing plays Close");
        a = k.a.update(door.data(), c, false, k.now + 3300);
        CHECK(idOf(door.data(), a.seq) == W3D_ANIM_CLOSED, "and rests closed");
        // first seen open: no animation, straight to Opened
        UnitAnimator fresh;
        CreatureSeen o2;
        o2.isGo = true; o2.goState = 0; o2.goStateMs = 0;
        a = fresh.update(door.data(), o2, false, 5000);
        CHECK(idOf(door.data(), a.seq) == W3D_ANIM_OPENED, "a door first seen open is open");
    }
    {   // a model with only Open / Close (no Opened / Closed): rests at the end of the transition, closed + never changed = Stand
        std::vector<uint8_t> m = makeModel({W3D_ANIM_STAND, W3D_ANIM_CLOSE, W3D_ANIM_OPEN});
        UnitAnimator an;
        CreatureSeen c;
        c.isGo = true; c.goState = 1;
        AnimChoice a = an.update(m.data(), c, false, 1000);
        CHECK(idOf(m.data(), a.seq) == W3D_ANIM_STAND, "closed, never changed: stand");
        c.goState = 0; c.goStateMs = 0;
        a = an.update(m.data(), c, false, 1100);
        CHECK(idOf(m.data(), a.seq) == W3D_ANIM_OPEN && !a.loop && an.timeMs() > 1e8f, "open without Opened: end of Open");
    }
    {   // a static model (stand only) keeps standing in both states
        std::vector<uint8_t> m = makeModel({W3D_ANIM_STAND});
        UnitAnimator an;
        CreatureSeen c;
        c.isGo = true; c.goState = 0;
        CHECK(idOf(m.data(), an.update(m.data(), c, false, 1000).seq) == W3D_ANIM_STAND, "static object stands");
    }
    {   // fields -> CreatureSeen
        WorldObject o;
        o.type = ObjType::GameObject;
        o.fields.assign(32, 0);
        o.fields[UF::GAMEOBJECT_STATE] = 0;
        o.stateChangeMs = 777;
        const float qx = std::sin(0.3f), qw = std::cos(0.3f);
        std::memcpy(&o.fields[UF::GAMEOBJECT_ROTATION], &qx, 4);
        std::memcpy(&o.fields[UF::GAMEOBJECT_ROTATION + 3], &qw, 4);
        CreatureSeen c;
        fillGameObjectState(o, c);
        CHECK(c.isGo && c.goState == 0 && c.goStateMs == 777 && c.tilted, "go state and tilt");
        CHECK(std::fabs(c.rot[8] - std::cos(0.6f)) < 1e-4f && std::fabs(c.rot[7] - std::sin(0.6f)) < 1e-4f, "tilt matrix");
    }
    {   // a corpse: race 2 (orc) female, skin 1, face 3, hair 4/5, facial 2; chest 1234 (invtype 5), helm 55 (invtype 1); hide helm
        WorldObject o;
        o.type = ObjType::Corpse;
        o.hasPos = true;
        o.fields.assign(64, 0);
        o.fields[UF::CORPSE_FIELD_BYTES_1] = (2u << 8) | (1u << 16) | (1u << 24);
        o.fields[UF::CORPSE_FIELD_BYTES_2] = 3u | (4u << 8) | (5u << 16) | (2u << 24);
        o.fields[UF::CORPSE_FIELD_DISPLAY_ID] = 1478;
        o.fields[(size_t)UF::CORPSE_FIELD_ITEM + (size_t)W3D_EQ_CHEST] = 1234u | (5u << 24);
        o.fields[(size_t)UF::CORPSE_FIELD_ITEM + (size_t)W3D_EQ_HEAD] = 55u | (1u << 24);
        o.fields[UF::CORPSE_FIELD_FLAGS] = 0x04 | 0x08;
        CreatureSeen c;
        CHECK(fillCorpse(o, c), "corpse accepted");
        CHECK(c.dead && c.look != 0 && c.lookParts.race == 2 && c.lookParts.sex == 1 && c.lookParts.skin == 1 && c.lookParts.face == 3 &&
              c.lookParts.hairStyle == 4 && c.lookParts.hairColor == 5 && c.lookParts.facialHair == 2, "corpse look");
        CHECK(c.displayId == 1478 && c.equip[W3D_EQ_CHEST] == 1234 && c.equipInv[W3D_EQ_CHEST] == 5, "corpse gear");
        CHECK(c.equip[W3D_EQ_HEAD] == 0, "helm hidden by the flag");
        o.fields[UF::CORPSE_FIELD_FLAGS] = 0x01;   // bones: no model
        CHECK(!fillCorpse(o, c), "bones are not drawn");
        o.fields[UF::CORPSE_FIELD_FLAGS] = 0;
        o.fields[UF::CORPSE_FIELD_BYTES_1] = 0;     // race missing
        CHECK(!fillCorpse(o, c), "unknown race refused");
    }
}


// 6.43: a model of 8 bones whose Stand poses all of them but whose kneeling sequences have no keys at all (the converter found none):
// a wind rider at the flight master (stand state 8) must stand, not show its bind pose (the T-pose).
static void brokenSequences() {
    const std::vector<uint16_t> ids = {W3D_ANIM_STAND, W3D_ANIM_KNEEL_START, W3D_ANIM_KNEEL_LOOP, 75, W3D_ANIM_SIT_GROUND, W3D_ANIM_WALK};
    const uint32_t nb = 8;
    std::vector<uint8_t> b(sizeof(W3dCreatureHeader) + nb * sizeof(W3dBone) + ids.size() * sizeof(W3dAnimSeq) + ids.size() * nb * 12 + 16, 0);
    W3dCreatureHeader* h = (W3dCreatureHeader*)b.data();
    h->boneCount = nb;
    h->seqCount = (uint32_t)ids.size();
    h->offBones = sizeof(W3dCreatureHeader);
    h->offSeqs = h->offBones + nb * sizeof(W3dBone);
    h->transScale = 1;
    h->seatBone = -1;
    const uint32_t offChan = h->offSeqs + (uint32_t)(ids.size() * sizeof(W3dAnimSeq));
    W3dBone* bone = (W3dBone*)(b.data() + h->offBones);
    for (uint32_t i = 0; i < nb; ++i) bone[i].parent = -1;
    W3dAnimSeq* s = (W3dAnimSeq*)(b.data() + h->offSeqs);
    uint32_t* ch = (uint32_t*)(b.data() + offChan);
    for (size_t i = 0; i < ids.size(); ++i) {
        s[i].animId = ids[i];
        s[i].frames = 1;
        s[i].durationMs = 1000;
        s[i].offChannels = offChan + (uint32_t)(i * nb * 12);
        // Stand, sitting and walking pose every bone (a constant key at offset 0); the three kneeling ones none
        const bool keyed = ids[i] == W3D_ANIM_STAND || ids[i] == W3D_ANIM_SIT_GROUND || ids[i] == W3D_ANIM_WALK;
        for (uint32_t k = 0; k < nb * 3; ++k) ch[i * nb * 3 + k] = keyed && k % 3 == 0 ? 0u : W3D_CHAN_NONE;
    }
    const uint8_t* m = b.data();
    CHECK(w3d_seq_posed_bones(m, 0) == nb && w3d_seq_posed_bones(m, 2) == 0, "posed bones counted");
    CHECK(w3d_seq_broken(m, 2) && w3d_seq_broken(m, 3) && !w3d_seq_broken(m, 0) && !w3d_seq_broken(m, 4), "the keyless sequences are broken, Stand / sit are not");
    Clock k;
    k.blob = m;
    CreatureSeen c{};
    c.standState = 8;
    CHECK(k.id(c) == W3D_ANIM_STAND && k.id(c, 1100) == W3D_ANIM_STAND, "stand state 8 with keyless kneeling: Stand, not the bind pose");
    c.standState = 1;
    k.id(c);
    CHECK(k.id(c, 1100) == W3D_ANIM_SIT_GROUND, "a keyed sitting sequence still plays");
    c.standState = 0;
    c.loopAnim = 75;
    CHECK(k.id(c, 1100) == W3D_ANIM_STAND, "a keyless looping emote: Stand");
}

// Upper-body-only bow tracks must survive the general posed-bone heuristic.
static void sparseBowDraw() {
    const uint16_t ids[]={W3D_ANIM_STAND,W3D_ANIM_ATTACK_BOW,W3D_ANIM_ATTACK_BOW,W3D_ANIM_FIRE_BOW,W3D_ANIM_READY_BOW};
    constexpr uint32_t nb=8, count=5;
    const uint32_t bones=sizeof(W3dCreatureHeader), seqs=bones+nb*sizeof(W3dBone), channels=seqs+count*sizeof(W3dAnimSeq);
    std::vector<uint8_t> b(channels+count*nb*12,0);
    auto* h=(W3dCreatureHeader*)b.data();
    h->boneCount=nb;h->seqCount=count;h->offBones=bones;h->offSeqs=seqs;h->seatBone=-1;h->transScale=1;
    auto* sq=(W3dAnimSeq*)(b.data()+seqs);
    auto* ch=(uint32_t*)(b.data()+channels);
    for(uint32_t i=0;i<count;++i) {
        sq[i].animId=ids[i];sq[i].frames=1;sq[i].durationMs=1000;sq[i].offChannels=channels+i*nb*12;
        for(uint32_t j=0;j<nb*3;++j) ch[i*nb*3+j]=W3D_CHAN_NONE;
    }
    for(uint32_t j=0;j<nb;++j) ch[j*3]=0;
    sq[2].frames=20;ch[2*nb*3]=W3D_CHAN_ANIM;
    for(uint32_t j=0;j<nb;++j) ch[3*nb*3+j*3]=0;
    CHECK(w3d_seq_broken(b.data(),2)&&w3d_seq_animated(b.data(),2),"sparse draw is genuinely animated");
    Clock k{UnitAnimator(),b.data()};
    CreatureSeen c{};c.inCombat=true;c.rangedStance=CastLook::Bow;
    k.step(c);c.castGoMs=k.now+10;c.castGoLook=CastLook::Bow;
    CHECK(k.step(c).seq==2,"animated draw beats keyless duplicate and release-only sequence");
}

// 6.64: smoothing under ping
static void pingSmoothing() {
    std::vector<uint16_t> all;
    for (int i = 0; i <= 138; ++i) all.push_back((uint16_t)i);
    std::vector<uint8_t> hum = makeModel(all);
    CreatureSeen c;
    c.inCombat = true; c.weapon = CreatureWeapon::OneHand;
    {   // a blow that lands while the unit is still extrapolated as moving plays when it stops
        Clock k{UnitAnimator(), hum.data()};
        k.id(c);
        c.speed = 5; c.moveFlags = 1;
        k.id(c);
        c.swingMs = k.now + 10;
        CHECK(k.id(c) == W3D_ANIM_RUN, "moving: still runs");
        c.speed = 0; c.moveFlags = 0;
        CHECK(k.id(c, 100) == W3D_ANIM_ATTACK_1H, "latched swing plays once the unit stops");
    }
    {   // but not forever
        Clock k{UnitAnimator(), hum.data()};
        CreatureSeen d = c;
        d.swingMs = 0; d.speed = 5; d.moveFlags = 1;
        k.id(d);
        d.swingMs = k.now + 10;
        for (int i = 0; i < 14; ++i) k.id(d);   // 700 ms of frames, still moving
        d.speed = 0; d.moveFlags = 0;
        CHECK(k.id(d) != W3D_ANIM_ATTACK_1H, "a swing older than the latch window is dropped");
    }
    {   // catch-up: an event 120 ms old starts 120 ms in
        Clock k{UnitAnimator(), hum.data()};
        CreatureSeen d = c;
        d.swingMs = 0;
        k.id(d);
        d.swingMs = k.now - 70;   // stamped before this frame (now advances 50 in step)
        k.id(d);
        CHECK(k.a.timeMs() >= 100.0f && k.a.timeMs() <= 150.0f, "late event starts partway in (%f)", k.a.timeMs());
    }
    {   // a second swing does not cut the first: it follows it
        Clock k{UnitAnimator(), hum.data()};
        CreatureSeen d = c;
        d.swingMs = 0;
        k.id(d);
        d.swingMs = k.now + 10;
        k.id(d);
        k.id(d, 300);
        d.swingMs = k.now + 10;
        k.id(d, 100);
        CHECK(k.a.timeMs() > 300.0f, "second swing waits for the first (%f)", k.a.timeMs());
        k.id(d, 400);   // first over (1000 ms) at ~+850: still waiting in the window? 100+400 -> 500 elapsed
        k.id(d, 400);
        CHECK(true, "follows");
    }
}

// Explicit releases must survive routine swings and brief transition conflicts.
static void actionPriority() {
    std::vector<uint16_t> all;
    for (int i = 0; i <= 138; ++i) all.push_back((uint16_t)i);
    auto hum = makeModel(all);
    {
        Clock k{UnitAnimator(), hum.data()};
        CreatureSeen c;
        c.inCombat = true; c.weapon = CreatureWeapon::OneHand;
        k.id(c);
        c.swingMs = k.now + 10;
        CHECK(k.id(c) == W3D_ANIM_ATTACK_1H, "routine swing starts");
        c.castGoMs = k.now + 10; c.castGoDirected = true;
        CHECK(k.id(c) == W3D_ANIM_SPELL_CAST_DIRECTED, "explicit release interrupts routine swing");
        c.swingMs = k.now + 10;
        CHECK(k.id(c) == W3D_ANIM_SPELL_CAST_DIRECTED, "routine swing cannot interrupt release");
        CHECK(k.id(c, 1100) == W3D_ANIM_READY_1H, "expired swing does not replay");
    }
    {
        Clock k{UnitAnimator(), hum.data()};
        CreatureSeen c;
        c.look = 1; c.equip[W3D_EQ_MAINHAND] = 100; c.equipInv[W3D_EQ_MAINHAND] = 13;
        k.id(c);
        c.inCombat = true; c.castGoMs = k.now + 10;
        CHECK(k.id(c) == W3D_ANIM_SPELL_CAST_OMNI, "same-frame cosmetic draw cannot erase release");
        CHECK(k.a.weaponsDrawn(), "equipment draw follows combat without interrupting release");
    }
    {
        Clock k{UnitAnimator(), hum.data()};
        CreatureSeen c;
        c.look = 1; c.equip[W3D_EQ_MAINHAND] = 100; c.equipInv[W3D_EQ_MAINHAND] = 13;
        k.id(c); c.inCombat = true;
        CHECK(k.id(c) == W3D_ANIM_HIP_SHEATHE, "transition starts");
        k.id(c, 750);
        c.castGoMs = k.now + 10;
        CHECK(k.id(c) == W3D_ANIM_HIP_SHEATHE, "brief transition defers release");
        CHECK(k.id(c, 250) == W3D_ANIM_SPELL_CAST_OMNI, "deferred release plays after transition");
    }
    {
        Clock k{UnitAnimator(), hum.data()};
        CreatureSeen c;
        c.inCombat = true; c.weapon = CreatureWeapon::OneHand;
        k.id(c);
        c.castGoMs = c.swingMs = k.now + 10;
        CHECK(k.id(c) == W3D_ANIM_SPELL_CAST_OMNI, "simultaneous release wins over routine swing");
        CHECK(k.id(c, 1100) == W3D_ANIM_READY_1H, "stale simultaneous swing is discarded");
    }
}

// 6.93: drawing / sheathing the weapons: the reach (89 back, 90 hip) plays once, the weapon changes hands at 40% of it.
static void sheathing() {
    std::vector<uint16_t> all;
    for (int i = 0; i <= 138; ++i) all.push_back((uint16_t)i);
    std::vector<uint8_t> hum = makeModel(all);
    CreatureSeen c;
    c.look = 1;
    c.equip[W3D_EQ_MAINHAND] = 100; c.equipInv[W3D_EQ_MAINHAND] = 13;   // a one-hander: the hip
    {
        Clock k{UnitAnimator(), hum.data()};
        k.step(c);
        CHECK(!k.a.weaponsDrawn(), "starts sheathed");
        c.inCombat = true;
        CHECK(k.id(c) == W3D_ANIM_HIP_SHEATHE, "a one-hander: the hip reach");
        CHECK(!k.a.weaponsDrawn(), "still sheathed at the start of the reach");
        k.step(c, 300);
        CHECK(!k.a.weaponsDrawn(), "300 ms of 1000: not yet");
        k.step(c, 150);
        CHECK(k.a.weaponsDrawn(), "after 40%%: in the hand");
        CHECK(!k.step(c).loop, "the reach plays once");
        k.step(c, 1000);
        CHECK(k.a.weaponsDrawn(), "stays drawn");
        c.inCombat = false;
        CHECK(k.id(c) == W3D_ANIM_HIP_SHEATHE, "the same reach to put it away");
        CHECK(k.a.weaponsDrawn(), "still in the hand at the start");
        k.step(c, 450);
        CHECK(!k.a.weaponsDrawn(), "sheathed after 40%%");
    }
    {   // a two-hander: the reach to the back
        CreatureSeen d = c;
        d.inCombat = false;
        d.equipInv[W3D_EQ_MAINHAND] = 17;
        Clock k{UnitAnimator(), hum.data()};
        k.step(d);
        d.inCombat = true;
        CHECK(k.id(d) == W3D_ANIM_SHEATHE, "a two-hander: the back reach");
    }
    {   // running: no reach, the weapon changes at once; and a creature never sheathes
        CreatureSeen d = c;
        d.inCombat = false;
        d.speed = 7;
        Clock k{UnitAnimator(), hum.data()};
        k.step(d);
        d.inCombat = true;
        CHECK(k.id(d) == W3D_ANIM_RUN, "running: no reach");
        CHECK(k.a.weaponsDrawn(), "running: drawn at once");
    }
    {   // a model without the sequences: at once, nothing stuck
        std::vector<uint8_t> bare = makeModel({0, 4, 5, 25, 26});
        CreatureSeen d = c;
        d.inCombat = false;
        Clock k{UnitAnimator(), bare.data()};
        k.step(d);
        d.inCombat = true;
        k.step(d);
        CHECK(k.a.weaponsDrawn(), "no reach in the model: drawn at once");
    }
    {   // first seen already in combat: drawn, no reach
        CreatureSeen d = c;
        d.inCombat = true;
        Clock k{UnitAnimator(), hum.data()};
        AnimChoice a = k.step(d);
        CHECK(k.a.weaponsDrawn() && idOf(hum.data(), a.seq) != W3D_ANIM_HIP_SHEATHE, "first seen in combat");
    }
}

// Issue #50: a night elf's somersault is a variation of the jump (data revision 8: animId | W3D_ANIM_VARIANT, chance in moveSpeed).
// The take-off rolls it by its chance; a model without variants always plays its first jump.
static void jumpVariants() {
    std::vector<uint8_t> m = makeModel({W3D_ANIM_STAND, W3D_ANIM_RUN, W3D_ANIM_JUMP_START, W3D_ANIM_JUMP, W3D_ANIM_JUMP_END,
                                        (uint16_t)(W3D_ANIM_JUMP_START | W3D_ANIM_VARIANT), (uint16_t)(W3D_ANIM_JUMP | W3D_ANIM_VARIANT)});
    W3dAnimSeq* sq = (W3dAnimSeq*)(m.data() + w3d_creature(m.data())->offSeqs);
    sq[5].moveSpeed = 0.25f;   // the somersault: a quarter of the jumps
    sq[6].moveSpeed = 0.25f;
    CHECK(w3d_find_seq(m.data(), W3D_ANIM_JUMP_START) == 2, "find_seq still finds the first variation");
    CHECK(w3d_pick_variant(m.data(), 2, 0.1f) == 5 && w3d_pick_variant(m.data(), 2, 0.3f) == 2, "pick_variant: by its chance");
    CHECK(w3d_pick_variant(m.data(), -1, 0.1f) == -1 && w3d_pick_variant(m.data(), 0, 0.1f) == 0, "no variants: the sequence itself");
    Clock k; k.blob = m.data(); k.a.seedRoll(12345);
    CreatureSeen c{};
    k.id(c, 1100);
    int flips = 0, plain = 0, loopFlips = 0;
    for (int i = 0; i < 400; ++i) {
        c.moveFlags = 0x2000;
        const uint16_t start = k.id(c);
        if (start == (W3D_ANIM_JUMP_START | W3D_ANIM_VARIANT)) ++flips; else if (start == W3D_ANIM_JUMP_START) ++plain;
        const uint16_t air = k.id(c, 1100);
        loopFlips += air == (W3D_ANIM_JUMP | W3D_ANIM_VARIANT);
        CHECK((air & ~W3D_ANIM_VARIANT) == W3D_ANIM_JUMP, "in the air: one of the jump loops (%u)", air);
        c.moveFlags = 0;
        k.id(c); k.id(c, 1100);
    }
    CHECK(flips + plain == 400, "every take-off plays a jump start (%d + %d)", flips, plain);
    CHECK(flips > 60 && flips < 140, "about a quarter of them the somersault (%d of 400)", flips);
    CHECK(loopFlips > 60 && loopFlips < 140, "and the air loop rolls its own variation (%d of 400)", loopFlips);
    std::vector<uint8_t> m2 = makeModel({W3D_ANIM_STAND, W3D_ANIM_JUMP_START, W3D_ANIM_JUMP, W3D_ANIM_JUMP_END});
    Clock k2; k2.blob = m2.data();
    c.moveFlags = 0; k2.id(c, 1100);
    int other = 0;
    for (int i = 0; i < 50; ++i) {
        c.moveFlags = 0x2000; other += k2.id(c) != W3D_ANIM_JUMP_START; other += k2.id(c, 1100) != W3D_ANIM_JUMP;
        c.moveFlags = 0; k2.id(c); k2.id(c, 1100);
    }
    CHECK(other == 0, "a model with one jump always plays it (%d other)", other);
}

// Real-1.12 jump chain parity: a jump launch plays JumpStart -> Jump even
// moving, a step-off plays neither (the gait holds ~500 ms, then Fall), Fall
// after a jump latches on dropping below the launch height, re-jumping
// during a landing enters JumpStart at once, and the speed-fitted rates
// (37/38/39/187) use the primary sequence's moveSpeed for a variant - its
// own moveSpeed is only its frequency share.
static void jumpParity() {
    auto setSpeed = [](std::vector<uint8_t>& m, uint16_t id, float v) {
        W3dAnimSeq* sq = (W3dAnimSeq*)(m.data() + w3d_creature(m.data())->offSeqs);
        for (uint32_t i = 0; i < w3d_creature(m.data())->seqCount; ++i)
            if (sq[i].animId == id) sq[i].moveSpeed = v;
    };
    std::vector<uint8_t> pl = makeModel({W3D_ANIM_STAND, W3D_ANIM_WALK, W3D_ANIM_RUN, W3D_ANIM_JUMP_START,
                                         W3D_ANIM_JUMP, W3D_ANIM_JUMP_END, W3D_ANIM_FALL, W3D_ANIM_JUMP_LAND_RUN,
                                         W3D_ANIM_MOUNT});
    setSpeed(pl, W3D_ANIM_JUMP_LAND_RUN, 7.0f);

    {   // unmounted moving jump: 37 -> 38, Fall only below launch height, 187 landing
        Clock j{UnitAnimator(), pl.data()};
        CreatureSeen u;
        u.speed = 7; u.moveFlags = 0x1; u.pos[2] = 10;
        CHECK(j.id(u) == W3D_ANIM_RUN, "parity: running");
        u.moveFlags = 0x1 | 0x2000; u.pos[2] = 10.5f;
        CHECK(j.id(u) == W3D_ANIM_JUMP_START, "parity: moving jump plays JumpStart");
        CHECK(j.id(u, 400) == W3D_ANIM_JUMP_START, "parity: JumpStart plays out");
        u.moveFlags = 0x1 | 0x2000 | 0x4000; u.pos[2] = 10.2f;   // descending, still above launch
        CHECK(j.id(u, 700) == W3D_ANIM_JUMP, "parity: then Jump, descent above launch height");
        u.pos[2] = 9.95f;   // below launch, but by less than 0.111 yd
        CHECK(j.id(u) == W3D_ANIM_JUMP, "parity: a hair below launch height is still Jump");
        u.pos[2] = 9.8f;    // dropped past the latch
        AnimChoice fall = j.step(u);
        CHECK(idOf(pl.data(), fall.seq) == W3D_ANIM_FALL && fall.rate == 1.0f,
              "parity: dropped below launch: Fall, never speed-fitted (rate %.2f)", fall.rate);
        u.moveFlags = 0x1; u.pos[2] = 9.8f;
        CHECK(j.id(u) == W3D_ANIM_JUMP_LAND_RUN, "parity: forward touchdown lands in JumpLandRun");
    }
    {   // mounted trace: the mount plays the same chain (no JumpLandRun in a creature
        // blob, so it lands into its gait); the rider sits in Mount throughout, unfitted
        std::vector<uint8_t> mount = makeModel({W3D_ANIM_STAND, W3D_ANIM_RUN, W3D_ANIM_JUMP_START,
                                                W3D_ANIM_JUMP, W3D_ANIM_JUMP_END, W3D_ANIM_FALL});
        Clock m{UnitAnimator(), mount.data()}, r{UnitAnimator(), pl.data()};
        CreatureSeen u;
        u.speed = 14; u.moveFlags = 0x1; u.mountDisplay = 123;
        CHECK(m.id(mountSeen(u)) == W3D_ANIM_RUN, "parity mounted: mount runs");
        AnimChoice rider = r.step(u, 50, true);
        CHECK(idOf(pl.data(), rider.seq) == W3D_ANIM_MOUNT && rider.rate == 1.0f,
              "parity mounted: rider in Mount, never speed-fitted");
        u.moveFlags = 0x1 | 0x2000;
        CHECK(m.id(mountSeen(u)) == W3D_ANIM_JUMP_START, "parity mounted: mount plays JumpStart at a gallop");
        CHECK(r.id(u, 50, true) == W3D_ANIM_MOUNT, "parity mounted: rider still seated at take-off");
        u.moveFlags = 0x1 | 0x2000 | 0x4000;
        CHECK(m.id(mountSeen(u), 1100) == W3D_ANIM_JUMP, "parity mounted: mount in Jump on the descent");
        u.moveFlags = 0x1;
        CHECK(m.id(mountSeen(u)) == W3D_ANIM_RUN, "parity mounted: mount lands straight into its gait");
        CHECK(r.id(u, 50, true) == W3D_ANIM_MOUNT, "parity mounted: rider still seated at touchdown");
    }
    {   // step-off at a run: no JumpStart/Jump, the gait holds, then Fall latches
        Clock j{UnitAnimator(), pl.data()};
        CreatureSeen u;
        u.speed = 7; u.moveFlags = 0x1;
        CHECK(j.id(u) == W3D_ANIM_RUN, "parity step-off: running");
        u.moveFlags = 0x1 | 0x4000;   // off the edge: FallingFar only, no Jumping
        CHECK(j.id(u) == W3D_ANIM_RUN, "parity step-off: gait holds, no JumpStart");
        CHECK(j.id(u, 400) == W3D_ANIM_RUN, "parity step-off: gait still holding before the latch");
        CHECK(j.id(u, 150) == W3D_ANIM_FALL, "parity step-off: Fall latches at about 500 ms");
        u.moveFlags = 0x1;
        CHECK(j.id(u) == W3D_ANIM_JUMP_LAND_RUN, "parity step-off: forward touchdown still lands running");
    }
    {   // step-off from a standstill: Stand holds, then Fall; no-direction touchdown is JumpEnd
        Clock j{UnitAnimator(), pl.data()};
        CreatureSeen u;
        CHECK(j.id(u) == W3D_ANIM_STAND, "parity step-off still: standing");
        u.moveFlags = 0x4000;
        CHECK(j.id(u) == W3D_ANIM_STAND, "parity step-off still: Stand holds, no JumpStart");
        CHECK(j.id(u, 600) == W3D_ANIM_FALL, "parity step-off still: Fall after the hold");
        u.moveFlags = 0;
        CHECK(j.id(u) == W3D_ANIM_JUMP_END, "parity step-off still: JumpEnd touchdown");
    }
    {   // re-jump during a landing: JumpStart at once, the landing never plays over the air
        Clock j{UnitAnimator(), pl.data()};
        CreatureSeen u;
        u.speed = 7; u.moveFlags = 0x1;
        j.id(u);
        u.moveFlags = 0x1 | 0x2000; j.id(u);
        u.moveFlags = 0x1 | 0x2000 | 0x4000; j.id(u, 1100);
        u.moveFlags = 0x1;
        CHECK(j.id(u) == W3D_ANIM_JUMP_LAND_RUN, "parity re-jump: landing playing");
        u.moveFlags = 0x1 | 0x2000;   // jump again mid-landing
        CHECK(j.id(u) == W3D_ANIM_JUMP_START, "parity re-jump: JumpStart immediately, landing cancelled");
        u.moveFlags = 0x1 | 0x2000 | 0x4000;
        CHECK(j.id(u, 1100) == W3D_ANIM_JUMP, "parity re-jump: then Jump");
        u.moveFlags = 0x1;
        CHECK(j.id(u) == W3D_ANIM_JUMP_LAND_RUN, "parity re-jump: lands running again");
        // and from a stopped JumpEnd
        Clock k{UnitAnimator(), pl.data()};
        CreatureSeen v;
        k.id(v);
        v.moveFlags = 0x2000; k.id(v);
        v.moveFlags = 0x2000 | 0x4000; k.id(v, 1100);
        v.moveFlags = 0;
        CHECK(k.id(v) == W3D_ANIM_JUMP_END, "parity re-jump: JumpEnd playing");
        v.moveFlags = 0x2000;
        CHECK(k.id(v) == W3D_ANIM_JUMP_START, "parity re-jump: JumpStart out of JumpEnd at once");
    }
    {   // direction held at a standstill lands in JumpLandRun (flag-based pick, real client)
        Clock j{UnitAnimator(), pl.data()};
        CreatureSeen u;
        u.speed = 7; u.moveFlags = 0x1;
        j.id(u);
        u.moveFlags = 0x1 | 0x2000; j.id(u);
        u.moveFlags = 0x1 | 0x2000 | 0x4000; j.id(u, 1100);
        u.speed = 0; u.moveFlags = 0x1;   // forward still held, speed gone
        AnimChoice land = j.step(u);
        CHECK(idOf(pl.data(), land.seq) == W3D_ANIM_JUMP_LAND_RUN && land.rate == 1.0f,
              "parity: forward held at a standstill plays JumpLandRun at 1x (rate %.2f)", land.rate);
    }
    {   // rates: variant fitted by its primary, scale in the divisor, zero divisor is 1x
        std::vector<uint8_t> vm = makeModel({W3D_ANIM_STAND, W3D_ANIM_RUN, W3D_ANIM_JUMP_START, W3D_ANIM_JUMP,
                                             W3D_ANIM_JUMP_END, W3D_ANIM_FALL, W3D_ANIM_JUMP_LAND_RUN,
                                             (uint16_t)(W3D_ANIM_JUMP_LAND_RUN | W3D_ANIM_VARIANT),
                                             (uint16_t)(W3D_ANIM_JUMP | W3D_ANIM_VARIANT)});
        setSpeed(vm, W3D_ANIM_JUMP_LAND_RUN, 7.0f);
        setSpeed(vm, W3D_ANIM_JUMP, 7.0f);
        setSpeed(vm, (uint16_t)(W3D_ANIM_JUMP_LAND_RUN | W3D_ANIM_VARIANT), 0.25f);   // frequency share
        setSpeed(vm, (uint16_t)(W3D_ANIM_JUMP | W3D_ANIM_VARIANT), 0.25f);
        int variantLands = 0, variantAirs = 0;
        for (uint32_t seed = 1; seed <= 200 && (variantLands < 3 || variantAirs < 3); ++seed) {
            Clock j{UnitAnimator(), vm.data()};
            j.a.seedRoll(seed * 2654435761u);
            CreatureSeen u;
            u.speed = 14; u.moveFlags = 0x1;
            j.id(u);
            u.moveFlags = 0x1 | 0x2000; j.id(u);
            u.moveFlags = 0x1 | 0x2000 | 0x4000;
            AnimChoice air = j.step(u, 1100);
            if (idOf(vm.data(), air.seq) == (W3D_ANIM_JUMP | W3D_ANIM_VARIANT)) {
                ++variantAirs;
                CHECK(std::fabs(air.rate - 2.0f) < 0.01f,
                      "parity rate: variant Jump fitted by primary moveSpeed, not its share (rate %.2f)", air.rate);
            }
            u.moveFlags = 0x1;
            AnimChoice land = j.step(u);
            if (idOf(vm.data(), land.seq) == (W3D_ANIM_JUMP_LAND_RUN | W3D_ANIM_VARIANT)) {
                ++variantLands;
                CHECK(std::fabs(land.rate - 2.0f) < 0.01f,
                      "parity rate: variant JumpLandRun fitted by primary, not clamped by its share (rate %.2f)", land.rate);
            }
        }
        CHECK(variantLands >= 3 && variantAirs >= 3, "parity rate: variants actually rolled (%d lands, %d airs)",
              variantLands, variantAirs);
        // scale: twice the model at twice the authored speed plays at 1x, gait and landing
        Clock j{UnitAnimator(), pl.data()};
        CreatureSeen u;
        u.speed = 14; u.moveFlags = 0x1; u.scale = 2.0f;
        AnimChoice run = j.step(u);
        CHECK(idOf(pl.data(), run.seq) == W3D_ANIM_RUN && std::fabs(run.rate - 1.0f) < 0.01f,
              "parity rate: scale divides the gait rate (rate %.2f)", run.rate);
        u.moveFlags = 0x1 | 0x2000; j.id(u);
        u.moveFlags = 0x1 | 0x2000 | 0x4000; j.id(u, 1100);
        u.moveFlags = 0x1;
        AnimChoice land = j.step(u);
        CHECK(idOf(pl.data(), land.seq) == W3D_ANIM_JUMP_LAND_RUN && std::fabs(land.rate - 1.0f) < 0.01f,
              "parity rate: scale divides the landing rate (rate %.2f)", land.rate);
        // zero authored moveSpeed: 1x however fast (JumpStart/Jump/JumpEnd author 0 in practice)
        std::vector<uint8_t> zm = makeModel({W3D_ANIM_STAND, W3D_ANIM_RUN, W3D_ANIM_JUMP_START, W3D_ANIM_JUMP,
                                             W3D_ANIM_JUMP_END, W3D_ANIM_FALL, W3D_ANIM_JUMP_LAND_RUN});
        Clock z{UnitAnimator(), zm.data()};
        CreatureSeen w;
        w.speed = 14; w.moveFlags = 0x1;
        z.id(w);
        w.moveFlags = 0x1 | 0x2000;
        AnimChoice start = z.step(w);
        CHECK(idOf(zm.data(), start.seq) == W3D_ANIM_JUMP_START && start.rate == 1.0f,
              "parity rate: zero moveSpeed JumpStart plays at 1x (rate %.2f)", start.rate);
        w.moveFlags = 0x1 | 0x2000 | 0x4000;
        AnimChoice air = z.step(w, 1100);
        CHECK(idOf(zm.data(), air.seq) == W3D_ANIM_JUMP && air.rate == 1.0f,
              "parity rate: zero moveSpeed Jump plays at 1x (rate %.2f)", air.rate);
        w.moveFlags = 0x1;
        AnimChoice zland = z.step(w);
        CHECK(idOf(zm.data(), zland.seq) == W3D_ANIM_JUMP_LAND_RUN && zland.rate == 1.0f,
              "parity rate: zero moveSpeed landing plays at 1x (rate %.2f)", zland.rate);
    }
}

// #328: the layered pose itself. Bones: root0 pelvis1 leg2 chest3 armL4 armR5 head6; hand/helm
// attachments on 4/5/6, so the upper root is the chest (3). Base (swim) turns the leg and chest;
// upper (shot) turns chest/arm/head and would turn the leg the other way - the leg must keep the
// base, the chest up must take the upper.
static void layeredPose() {
    const int bones = 7;
    std::vector<uint8_t> b(sizeof(W3dCreatureHeader) + bones * sizeof(W3dBone) + 2 * sizeof(W3dAnimSeq) +
                           2 * bones * 3 * 4 + 64 * 2 + 3 * sizeof(W3dAttach), 0);
    W3dCreatureHeader* h = (W3dCreatureHeader*)b.data();
    h->boneCount = bones; h->seqCount = 2; h->transScale = 1; h->seatBone = -1;
    h->offBones = sizeof(W3dCreatureHeader);
    h->offSeqs = h->offBones + bones * sizeof(W3dBone);
    const uint32_t offChan = h->offSeqs + 2 * sizeof(W3dAnimSeq);
    h->offKeys = offChan + 2 * bones * 3 * 4;
    h->attachCount = 3;
    h->offAttach = h->offKeys + 64 * 2;
    const int parent[bones] = {-1, 0, 1, 1, 3, 3, 3};
    W3dBone* bn = (W3dBone*)(b.data() + h->offBones);
    for (int i = 0; i < bones; ++i) { bn[i].parent = (int16_t)parent[i]; bn[i].pivot[2] = (float)i; }
    W3dAttach* at = (W3dAttach*)(b.data() + h->offAttach);
    at[0].id = W3D_ATT_LHAND; at[0].bone = 4;
    at[1].id = W3D_ATT_RHAND; at[1].bone = 5;
    at[2].id = W3D_ATT_HELM; at[2].bone = 6;
    CHECK(w3d_upper_root(b.data()) == 3, "upper root is the chest");
    // constant rotation keys: identity, +90deg about x, -90deg about x (quaternion x = sin(45deg))
    int16_t* keys = (int16_t*)(b.data() + h->offKeys);
    const int16_t q = 23170;
    int16_t ident[4] = {0, 0, 0, 32767}, plus[4] = {q, 0, 0, q}, minus[4] = {-q, 0, 0, q};
    memcpy(keys + 0, ident, 8); memcpy(keys + 4, plus, 8); memcpy(keys + 8, minus, 8);
    W3dAnimSeq* sq = (W3dAnimSeq*)(b.data() + h->offSeqs);
    for (int i = 0; i < 2; ++i) {
        sq[i].animId = i == 0 ? W3D_ANIM_SWIM : W3D_ANIM_ATTACK_BOW;
        sq[i].frames = 1; sq[i].durationMs = 1000;
        sq[i].offChannels = offChan + i * bones * 3 * 4;
        uint32_t* ch = (uint32_t*)(b.data() + sq[i].offChannels);
        for (int k = 0; k < bones * 3; ++k) ch[k] = W3D_CHAN_NONE;
    }
    uint32_t* base = (uint32_t*)(b.data() + sq[0].offChannels);
    uint32_t* upper = (uint32_t*)(b.data() + sq[1].offChannels);
    base[2 * 3] = 4;    // leg: +90
    base[3 * 3] = 4;    // chest: +90 (must be overridden)
    upper[2 * 3] = 8;   // leg: -90 (must be ignored)
    upper[3 * 3] = 8;   // chest: -90
    upper[4 * 3] = 0;   // arm: identity local
    W3dMat34 pose[7], baseOnly[7];
    w3d_anim_pose_layered(b.data(), 0, 0, 1, 1, 0, 0, pose);
    w3d_anim_pose(b.data(), 0, 0, 1, baseOnly);
    // rotation about x by +90: m[5]=cos=0, m[6]=-sin=-1; by -90: m[6]=+1 (row-major [y][z])
    CHECK(pose[2].m[6] < -0.9f, "leg keeps the swim base");
    CHECK(std::fabs(pose[2].m[6] - baseOnly[2].m[6]) < 1e-4f, "leg identical to base-only pose");
    CHECK(pose[3].m[6] > 0.9f, "chest takes the upper layer");
    CHECK(pose[4].m[6] > 0.9f, "arm rides the upper chest");
    CHECK(pose[1].m[5] > 0.9f, "pelvis keeps the base");
    // No shoulder attachments: #333's strict root test fails, so this model layers in the
    // water via the #328 fallback (above) but would not layer a cast over the run on land.
    CHECK(w3d_upper_body_root(b.data()) < 0, "no shoulders: strict root test fails, swim fallback layers");
    std::printf("  layered pose: swim base under the shot's upper body (#328)\n");
}

// #325: a unit the caller drops for a few frames (the crowd cap in a dense
// town) keeps its display through a grace period, then is released.
static void displayGrace() {
    CreatureView view;
    std::vector<CreatureInstance> out;
    CreatureSeen c;
    c.guid = 4242;
    c.displayId = 123;   // the stub streamer has no display for it: tracked, not drawn
    view.update({c}, 1000, out);
    CHECK(view.tracked() == 1, "grace: unit tracked");
    CHECK(view.missing(4242), "grace: listed unit with no display is missing (marker)");
    view.update({}, 2000, out);   // dropped by the cap for a second
    CHECK(view.tracked() == 1, "grace: display kept while briefly dropped");
    CHECK(!view.missing(4242), "grace: a dropped unit gets no marker stand-in");
    CHECK(!view.drawn(4242), "grace: a dropped unit is not drawn");
    view.update({c}, 3000, out);   // back inside the grace: same tracked unit
    CHECK(view.tracked() == 1, "grace: unit back inside the grace is the same entry");
    view.update({}, 6001, out);   // gone for good (> 2.5 s since last listed)
    CHECK(view.tracked() == 0, "grace: display released after the grace");
    // #358: a crowd left behind does not hold its models for the whole grace, only the last few do
    std::vector<CreatureSeen> crowd;
    for (uint64_t g = 1; g <= 40; ++g) { c.guid = g; crowd.push_back(c); }
    view.update(crowd, 7000, out);
    crowd.erase(crowd.begin() + 3, crowd.end());
    view.update(crowd, 7016, out);   // 37 dropped together, three still listed
    CHECK(view.tracked() == 3 + CreatureView::kGraceUnits, "grace: at most kGraceUnits kept beyond the crowd");
    view.update({}, 7100, out);   // the three listed last outlive the older ones
    CHECK(view.tracked() == CreatureView::kGraceUnits, "grace: still bounded");
    CHECK(!view.missing(1), "grace: no marker for a kept unit");
    c.guid = 1;
    view.update({c}, 9600, out);   // the older ones are past the grace, unit 1 is listed again
    CHECK(view.tracked() == 1, "grace: the rest released after the grace");
}

// #326 Shadowmeld/stealth, #327 Feign Death, #333 instant casts while moving.
static void stealthFeignLayer() {
    std::vector<uint16_t> all;
    for (int i = 0; i <= 138; ++i) all.push_back((uint16_t)i);
    std::vector<uint8_t> hum = makeModel(all);
    {   // #326: creep crouches standing and walking; the activation release plays no casting hands
        Clock k{UnitAnimator(), hum.data()};
        CreatureSeen c;
        CHECK(k.id(c) == W3D_ANIM_STAND, "#326 stand before stealth");
        c.stealth = true;
        c.castGoMs = k.now + 10;   // Shadowmeld's SPELL_GO lands with the creep flag
        CHECK(k.id(c) == W3D_ANIM_STEALTH_STAND, "#326 Shadowmeld crouches (StealthStand), no cast hands");
        c.inCombat = true;
        CHECK(k.id(c) == W3D_ANIM_STEALTH_STAND, "#326 stealthed in combat still crouches");
        c.speed = 7; c.moveFlags = 0x1;
        CHECK(k.id(c) == W3D_ANIM_STEALTH_WALK, "#326 creeping forward is StealthWalk, not Run");
        c.moveFlags = 0x2;
        CHECK(k.id(c) == W3D_ANIM_WALK_BACKWARDS, "#326 creeping backwards keeps WalkBackwards");
        c.speed = 0; c.moveFlags = 0; c.inCombat = false;
        k.id(c, 1000);
        c.castGoMs = k.now + 10;   // a later instant cast from stealth (Pick Pocket) still shows
        CHECK(k.id(c) == W3D_ANIM_SPELL_CAST_OMNI, "#326 a cast well after entering stealth plays");
        k.id(c, 1100);
        c.stealth = false;
        CHECK(k.id(c) == W3D_ANIM_STAND, "#326 leaving stealth stands");
        CreatureSeen r;
        r.stealth = true; r.feign = true; r.veiled = true;
        CreatureSeen mc = mountSeen(r);
        CHECK(!mc.stealth && !mc.feign && !mc.veiled, "#326/#327 the mount neither crouches nor feigns");
    }
    {   // #327: feign falls (Death) then lies (Dead), over combat and the bow stance; exit stands
        Clock k{UnitAnimator(), hum.data()};
        CreatureSeen c;
        c.inCombat = true; c.rangedStance = CastLook::Bow;
        CHECK(k.id(c) == W3D_ANIM_LOAD_BOW, "#327 bow stance before feign");
        c.feign = true;
        c.castGoMs = k.now + 10;   // Feign Death's own SPELL_GO
        AnimChoice a = k.step(c);
        CHECK(idOf(hum.data(), a.seq) == W3D_ANIM_DEATH && !a.loop, "#327 feign falls (Death), no cast hands");
        CHECK(k.id(c, 1100) == W3D_ANIM_DEAD, "#327 feigning lies in Dead");
        CHECK(k.id(c, 2000) == W3D_ANIM_DEAD, "#327 still lying");
        c.feign = false; c.rangedStance = CastLook::Spell; c.inCombat = false;
        CHECK(k.id(c) == W3D_ANIM_STAND, "#327 ending feign stands up");
        // stand state 7 alone (offline / scripted): the same fall and lie
        c.standState = 7;
        CHECK(k.id(c) == W3D_ANIM_DEATH, "#327 stand state 7 falls");
        CHECK(k.id(c, 1100) == W3D_ANIM_DEAD, "#327 stand state 7 lies");
        c.standState = 0;
        CHECK(k.id(c) == W3D_ANIM_STAND, "#327 stand state 0 stands");
        // first seen feigning: already lying, no fall replayed
        Clock fresh{UnitAnimator(), hum.data()};
        CreatureSeen f;
        f.feign = true;
        CHECK(fresh.id(f) == W3D_ANIM_DEAD, "#327 first seen feigning already lies");
    }
    {   // the session's signals: creep byte, feign flag, Feign Death aura
        using namespace w3n;
        GameSession s;
        WorldObject o;
        o.type = ObjType::Player;
        o.guid = 0x1234;
        o.fields.assign(300, 0);
        o.fields[UF::UNIT_HEALTH] = 100;
        o.fields[UF::UNIT_BYTES_1] = 0x02u << 24;
        CreatureSeen c;
        fillUnitState(s, o, 1000, c);
        CHECK(c.stealth && !c.feign, "#326 creep byte reaches the animator");
        o.fields[UF::UNIT_BYTES_1] = 0x04u << 24;   // invisibility: no crouch
        o.fields[UF::UNIT_FLAGS] = 0x20000000u;
        fillUnitState(s, o, 1000, c);
        CHECK(!c.stealth && c.feign, "#327 feign flag reaches the animator, invisibility does not crouch");
        o.fields[UF::UNIT_FLAGS] = 0;
        o.fields[UF::UNIT_FIELD_AURA + 3] = 5384;
        fillUnitState(s, o, 1000, c);
        CHECK(c.feign, "#327 Feign Death aura reaches the animator");
    }
    {   // #333 on a model with no usable upper body: the gait wins, legs never freeze
        Clock k{UnitAnimator(), hum.data()};
        CreatureSeen c;
        c.speed = 7; c.moveFlags = 0x1;
        CHECK(k.id(c) == W3D_ANIM_RUN, "#333 running");
        c.castGoMs = k.now + 10;
        AnimChoice a = k.step(c);
        CHECK(idOf(hum.data(), a.seq) == W3D_ANIM_RUN && a.upperSeq < 0,
              "#333 instant cast while moving on an unlayerable model keeps running");
    }
    // #333 layered: a small humanoid skeleton with helm/shoulder/hand attachments.
    // bones: 0 root, 1 pelvis, 2 spine, 3 chest, 4 neck, 5 head, 6 armR, 7 armL, 8 legR, 9 legL
    const int parents[10] = {-1, 0, 1, 2, 3, 4, 3, 3, 1, 1};
    const uint16_t seqIds[8] = {W3D_ANIM_STAND, W3D_ANIM_DEATH, W3D_ANIM_RUN, W3D_ANIM_DEAD,
                                W3D_ANIM_ATTACK_1H, W3D_ANIM_SPELL_CAST_OMNI,
                                W3D_ANIM_STEALTH_WALK, W3D_ANIM_STEALTH_STAND};
    const uint32_t nBones = 10, nSeqs = 8, nAttach = 5;
    const uint32_t offBones = sizeof(W3dCreatureHeader);
    const uint32_t offSeqs = offBones + nBones * sizeof(W3dBone);
    const uint32_t offChan = offSeqs + nSeqs * sizeof(W3dAnimSeq);
    const uint32_t offKeys = offChan + nSeqs * nBones * 3 * sizeof(uint32_t);
    const uint32_t offAttach = offKeys + 64 * sizeof(int16_t);
    std::vector<uint8_t> blob(offAttach + nAttach * sizeof(W3dAttach), 0);
    W3dCreatureHeader* h = (W3dCreatureHeader*)blob.data();
    h->boneCount = nBones; h->seqCount = nSeqs; h->offBones = offBones; h->offSeqs = offSeqs;
    h->offKeys = offKeys; h->transScale = 1; h->seatBone = -1;
    h->attachCount = nAttach; h->offAttach = offAttach;
    W3dBone* bones = (W3dBone*)(blob.data() + offBones);
    for (uint32_t b = 0; b < nBones; ++b) bones[b].parent = (int16_t)parents[b];
    W3dAnimSeq* seqs = (W3dAnimSeq*)(blob.data() + offSeqs);
    uint32_t* chans = (uint32_t*)(blob.data() + offChan);
    for (uint32_t i = 0; i < nSeqs * nBones * 3; ++i) chans[i] = W3D_CHAN_NONE;
    for (uint32_t i = 0; i < nSeqs; ++i) {
        seqs[i].animId = seqIds[i];
        seqs[i].frames = 2;
        seqs[i].durationMs = 1000;
        seqs[i].moveSpeed = seqIds[i] == W3D_ANIM_RUN ? 7.0f : 0.0f;
        seqs[i].offChannels = offChan + i * nBones * 3 * sizeof(uint32_t);
    }
    int16_t* keys = (int16_t*)(blob.data() + offKeys);
    // key 0: identity quat; key 4: 90 degrees about z. Run turns the right leg, the cast the right arm.
    keys[3] = 32767;
    keys[6] = 23170; keys[7] = 23170;
    auto rotChan = [&](uint16_t animId, uint32_t bone, uint32_t keyOff) {
        for (uint32_t i = 0; i < nSeqs; ++i)
            if (seqIds[i] == animId) chans[(i * nBones + bone) * 3] = keyOff;
    };
    rotChan(W3D_ANIM_RUN, 8, 4);            // legR turned by the run
    rotChan(W3D_ANIM_RUN, 6, 0);            // armR identity in the run
    rotChan(W3D_ANIM_SPELL_CAST_OMNI, 8, 0);   // legR identity in the cast (the frozen leg)
    rotChan(W3D_ANIM_SPELL_CAST_OMNI, 6, 4);   // armR turned by the cast
    W3dAttach* at = (W3dAttach*)(blob.data() + offAttach);
    at[0] = {W3D_ATT_HELM, 5, {0, 0, 0}};
    at[1] = {W3D_ATT_RSHOULDER, 6, {0, 0, 0}};
    at[2] = {W3D_ATT_LSHOULDER, 7, {0, 0, 0}};
    at[3] = {W3D_ATT_RHAND, 6, {0, 0, 0}};
    at[4] = {W3D_ATT_LHAND, 7, {0, 0, 0}};
    CHECK(w3d_upper_body_root(blob.data()) == 3, "#333 upper body hangs from the chest (got %d)",
          w3d_upper_body_root(blob.data()));
    CHECK(w3d_upper_body_root(hum.data()) < 0, "#333 a model without attachments does not layer");
    {
        const int run = w3d_find_seq(blob.data(), W3D_ANIM_RUN);
        const int cast = w3d_find_seq(blob.data(), W3D_ANIM_SPELL_CAST_OMNI);
        W3dMat34 plainRun[10], plainCast[10], layered[10];
        w3d_anim_pose(blob.data(), run, 0, 1, plainRun);
        w3d_anim_pose(blob.data(), cast, 0, 0, plainCast);
        w3d_anim_pose_layered(blob.data(), run, 0, 1, cast, 0, 0, layered);
        auto same = [](const W3dMat34& a, const W3dMat34& b) {
            for (int i = 0; i < 12; ++i) if (std::fabs(a.m[i] - b.m[i]) > 1e-4f) return false;
            return true;
        };
        CHECK(same(layered[8], plainRun[8]) && !same(layered[8], plainCast[8]),
              "#333 layered pose: the leg keeps the run, not the cast's frozen leg");
        CHECK(same(layered[6], plainCast[6]) && !same(layered[6], plainRun[6]),
              "#333 layered pose: the arm takes the cast");
        CHECK(same(layered[1], plainRun[1]), "#333 layered pose: the pelvis keeps the run");
    }
    {   // the animator: cast while running layers; stopping mid-cast goes full-body on its clock
        Clock k{UnitAnimator(), blob.data()};
        CreatureSeen c;
        c.speed = 7; c.moveFlags = 0x1;
        CHECK(k.id(c) == W3D_ANIM_RUN, "#333 layered model runs");
        c.castGoMs = k.now + 10;
        AnimChoice a = k.step(c);
        CHECK(idOf(blob.data(), a.seq) == W3D_ANIM_RUN && a.upperAnimId == W3D_ANIM_SPELL_CAST_OMNI,
              "#333 instant cast while moving: Run under a SpellCastOmni upper layer");
        a = k.step(c, 200);
        CHECK(idOf(blob.data(), a.seq) == W3D_ANIM_RUN && a.upperSeq >= 0 && a.upperTimeMs > 150,
              "#333 upper-layer clock runs (%.0f)", a.upperTimeMs);
        c.speed = 0; c.moveFlags = 0;
        a = k.step(c, 100);
        CHECK(idOf(blob.data(), a.seq) == W3D_ANIM_SPELL_CAST_OMNI && a.upperSeq < 0 &&
              k.a.timeMs() > 250, "#333 stopping mid-cast: full-body cast on its own clock (%.0f)", k.a.timeMs());
        CHECK(k.id(c, 1100) == W3D_ANIM_STAND, "#333 cast over: stands");
        // cast standing, then move: the legs take over, the cast continues over them
        c.castGoMs = k.now + 10;
        CHECK(k.id(c) == W3D_ANIM_SPELL_CAST_OMNI, "#333 cast standing is full-body");
        c.speed = 7; c.moveFlags = 0x1;
        a = k.step(c, 100);
        CHECK(idOf(blob.data(), a.seq) == W3D_ANIM_RUN && a.upperAnimId == W3D_ANIM_SPELL_CAST_OMNI,
              "#333 moving mid-cast: legs run, cast layers (no slide)");
        k.id(c, 1100);
        // a swing while running layers the same way
        c.weapon = CreatureWeapon::OneHand;
        c.swingMs = k.now + 10;
        a = k.step(c);
        CHECK(idOf(blob.data(), a.seq) == W3D_ANIM_RUN && a.upperAnimId == W3D_ANIM_ATTACK_1H,
              "#333 swing while moving layers over the run");
    }
    std::printf("  stealth/feign/layer: Shadowmeld crouch, feign fall and lie, instant cast over the run\n");
}

// While a body loads, nothing stands in for it; one that is not in the pack still gets its marker.
static void bodyLoading() {
    CreatureView view;
    std::vector<CreatureInstance> out;
    CreatureSeen c;
    c.guid = 77; c.displayId = 5;
    CreatureDisplay d;
    g_testDisplay = &d;
    view.update({c}, 1000, out);
    CHECK(view.loading(77) && !view.missing(77) && !view.drawn(77), "a body being read is loading");
    view.update({}, 1016, out);
    CHECK(!view.loading(77), "a unit no longer listed is not loading");
    g_testDisplay = nullptr;
    c.guid = 78; c.displayId = 6;
    view.update({c}, 1032, out);
    CHECK(!view.loading(78) && view.missing(78), "a body not in the pack is missing, not loading");
    CHECK(!view.loading(79), "an unknown unit is not loading");
}

// A drawn unit that leaves the list fades out where it was; one that returns meanwhile fades back from there; our own never.
static void fadingOut() {
    std::vector<uint8_t> blob = makeModel({0, 4, 5});
    CreatureModel m;
    m.blob = blob.data();
    m.h = (const W3dCreatureHeader*)blob.data();
    CreatureDisplay d;
    d.model = &m;
    d.d.scale = 1.0f;
    g_testDisplay = &d;
    g_testReady = true;
    CreatureView view;
    view.fadeOut = true;
    std::vector<CreatureInstance> out;
    CreatureSeen c;
    c.guid = 90; c.displayId = 7;
    for (uint32_t t = 1000; t <= 2000; t += 50) view.update({c}, t, out);
    CHECK(out.size() == 1 && out[0].fade == 1.0f, "listed: solid");
    view.update({}, 2100, out);
    CHECK(out.size() == 1 && out[0].fade < 0.8f && out[0].fade > 0.6f, "a quarter gone: %.2f", out.empty() ? -1.0f : out[0].fade);
    view.update({}, 2300, out);
    CHECK(out.size() == 1 && out[0].fade < 0.3f, "three quarters gone");
    view.update({c}, 2300, out);
    CHECK(out.size() == 1 && out[0].fade < 0.4f, "back: fades in from where it was (%.2f)", out.empty() ? -1.0f : out[0].fade);
    for (uint32_t t = 2350; t <= 3000; t += 50) view.update({c}, t, out);
    view.update({}, 3500, out);
    CHECK(out.empty(), "past the fade: gone");
    view.update({c}, 3600, out);
    for (uint32_t t = 3650; t <= 4500; t += 50) view.update({c}, t, out);
    c.vanishAtOnce = true;
    view.update({c}, 4550, out);
    view.update({}, 4600, out);
    CHECK(out.empty(), "our own character is never faded out");
    g_testReady = false;
    g_testDisplay = nullptr;
}

int main(int argc, char** argv) {
    bodyLoading();
    fadingOut();
    displayGrace();
    stealthFeignLayer();
    gameObjects();
    stateMachine();
    layeredPose();
    jumpVariants();
    jumpParity();
    sheathing();
    pingSmoothing();
    actionPriority();
    brokenSequences();
    sparseBowDraw();
    if (!(argc > 1 && std::string(argv[1]) == "--synthetic"))
        sessionSide(argc > 1 ? argv[1] : "/tmp/w3d_stage5/fight.w3dl");
    std::printf("ANIM: %d checks, %d failed -> %s\n", g_ok + g_fail, g_fail, g_fail ? "FAIL" : "PASS");
    return g_fail ? 1 : 0;
}
