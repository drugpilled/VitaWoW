// creature_view.hpp — world units -> animated creature instances (stage 5.3/5.4, the animation stage).
// Keeps one streamed CreatureDisplay (and its mount's) and an animation state per unit; independent of the
// network code so the PC harness can drive it with synthetic units (tests/anim_test.cpp).
#pragma once
#include <stdint.h>

#include <string>
#include <unordered_map>
#include <unordered_set>
#include <set>
#include <vector>

#include "world.h"

// Weapon in the main hand: picks the attack, ready, parry animations.
enum class CreatureWeapon : uint8_t { Unarmed = 0, OneHand, TwoHand, TwoHandLoose, Bow, Rifle, Thrown };
// What a spell release looks like: a spell (hands), or a shot / throw.
enum class CastLook : uint8_t { Spell = 0, Bow, Rifle, Thrown, Melee };

struct CreatureSeen {
    uint64_t guid = 0;
    uint32_t displayId = 0;
    uint64_t look = 0;           // player in its own shape: w3d_look_key (drawn from CHRS), else 0
    W3dLook lookParts{};         // valid when look != 0
    float pos[3] = {0, 0, 0};
    float yaw = 0;
    // Grounding diagnostics (main.cpp, units only): the server's Z before snapToGround, how far the
    // snap moved the drawn Z, and whether the unit is standing still / on a server path. Read only
    // by the IDLE LARGE log line for huge stationary units.
    float serverZ = 0, snapDelta = 0;
    bool still = false, pathActive = false;
    float scale = 1;             // object scale (OBJECT_FIELD_SCALE_X)
    // what the unit is doing (main.cpp fills it from the session; creature_view.cpp picks the animation)
    float speed = 0;             // current ground speed, yd/s
    uint32_t moveFlags = 0;      // w3n::MoveFlag: 0x2 backward, 0x4 / 0x8 strafe, 0x2000 jumping, 0x4000 falling far
    bool wardrobePreview = false; // isolated paper doll: show held items without combat animation
    bool dead = false;
    bool swimming = false;
    bool inCombat = false;       // UNIT_FLAG_IN_COMBAT: ready stance
    bool stunned = false;        // UNIT_FLAG_STUNNED
    bool looting = false;        // our own character with a loot window open
    uint8_t standState = 0;      // UNIT_FIELD_BYTES_1 byte 0: 1 sit, 2/4/5/6 chairs, 3 sleep, 7 dead, 8 kneel
    uint16_t loopAnim = 0;       // UNIT_NPC_EMOTESTATE as an animation (working, dancing ...), 0 = none
    uint16_t emoteAnim = 0;      // the last one-shot emote (SMSG_EMOTE) as an animation ...
    uint32_t emoteMs = 0;        // ... and when it came (0 = never)
    CreatureWeapon weapon = CreatureWeapon::Unarmed;
    uint32_t swingMs = 0;        // local time of the unit's last melee swing (0 = none): plays its attack animation
    bool swingOff = false;       // with the off hand
    uint32_t hitMs = 0;          // struck in melee ...
    uint8_t hitReact = 0;        // ... 1 wound, 2 critical, 3 dodge, 4 parry, 5 block
    uint8_t casting = 0;         // 0 no, 1 cast directed, 2 cast omni, 3 channel directed, 4 channel omni, 5 at a game object (kneels)
    uint32_t castGoMs = 0;       // a spell went off ...
    bool castGoDirected = false;
    bool castGoObject = false;   // ... at a game object (opening, gathering): the unit gets up from its knees, no spell release
    CastLook castGoLook = CastLook::Spell;
    // 6.87: shooting - a ranged attack went off a moment ago (Auto Shot repeats every 2-3 s) or one is being aimed (Aimed
    // Shot): the unit holds the bow / gun / throwing weapon in its ready stance instead of its melee one. Spell = none.
    CastLook rangedStance = CastLook::Spell;
    bool aiming = false;         // issue #148: a ranged spell is being aimed right now (the bow is held drawn)
    uint32_t aimCastMs = 0;      // start of a non-auto-repeat ranged cast being aimed (Aimed Shot): its activation
    // Issue #148: the local player's quiver / ammo pouch (ItemDisplayInfo id, 0 = none) and its kind
    // (1 = quiver, class 11 subclass 2; 2 = ammo pouch, subclass 3). Only the local player's worn bags are
    // visible to the client, so other units keep 0.
    uint32_t quiverDisp = 0;
    uint8_t quiverKind = 0;
    uint32_t mountDisplay = 0;   // UNIT_FIELD_MOUNTDISPLAYID: riding (the mount is drawn under the unit)
    bool flying = false;         // on a taxi flight (UNIT_FLAG_TAXI_FLIGHT) or script-flown (MOVEFLAG_FLYING): Fly anim
    uint8_t sheath = 1;          // SheathState (UNIT_FIELD_BYTES_2 byte 0): 0 weapons sheathed, 1 melee out, 2 ranged out
    bool veiled = false;         // stealth / invisibility (UNIT_FIELD_BYTES_1 byte 3): drawn translucent
    bool stealth = false;        // #326: the creep flag (byte 3, 0x02): StealthStand / StealthWalk, not just translucent
    bool feign = false;          // #327: feigning death (UNIT_FLAG 0x20000000, or the Feign Death aura): falls and lies
    bool ghost = false;          // 6.62: a ghost player / a spirit healer: translucent and blue
    float farFade = 1.0f;        // stage 6.12: < 1 at the far edge of the distance units are drawn to (main.cpp)
    bool leaving = false;        // set by CreatureView: no longer listed, fading out where it was (fadeOut)
    bool vanishAtOnce = false;   // never faded out: our own character (first person takes it out of the list)
    // Worn items (stage 5.19): ItemDisplayInfo id and inventory type per W3dEquipSlot (0 = empty / not known yet).
    // Players: PLAYER_VISIBLE_ITEM + the item query (hidden helmet / cloak left out); creatures: the three
    // UNIT_VIRTUAL_ITEM slots (main hand, off hand, ranged).
    uint32_t equip[W3D_EQ_SLOTS] = {};
    uint8_t equipInv[W3D_EQ_SLOTS] = {};
    // Game objects (stage 5.41): doors, chests, levers play Open / Close when GAMEOBJECT_STATE changes, and rest in the pose of
    // the state; objects placed at an angle (GAMEOBJECT_ROTATION with x / y) are drawn with the full rotation.
    bool isGo = false;
    uint8_t goState = 1;         // 0 active (open, pressed), 1 ready (closed), 2 alternative
    uint32_t goStateMs = 0;      // when the state changed in front of us (0 = it was like that when first seen)
    uint32_t goCustomAnimMs = 0; // SMSG_GAMEOBJECT_CUSTOM_ANIM last seen (0 = never)
    uint32_t goCustomAnimId = 0; // its animation id (0, 1, 2 for go_bay_of_storms)
    bool tilted = false;
    float rot[9] = {1, 0, 0, 0, 1, 0, 0, 0, 1};   // model -> render rotation when tilted (row-major)
};

// Sequence for a simple state (kept for the old callers and tests): death, attack, run / walk / swim, stand.
int creaturePickSeq(const uint8_t* blob, bool dead, float speed, bool swimming, bool attacking, float* rate, bool* loop);

// What the mount's animator sees of its rider: locomotion only (speed, movement flags, dead,
// and whether the mount itself is flying on a taxi or swimming). The rider's own state -
// stunned, looting, casting, aiming, stand state, swings - must not leak into the mount (#189).
CreatureSeen mountSeen(const CreatureSeen& c);

// One unit's animation over time: events (swings, hits, casts, emotes, sitting down, jumping) start one-shot
// animations, the state (moving, casting, sitting, in combat ...) picks the loop under them.
struct AnimChoice { int seq = -1; float rate = 1; bool loop = true; uint16_t animId = 0;
                    bool bowPull = false;   // this frame a bow activation starts: sound the draw once, immediately
                    // An upper-body layer over the base sequence in seq, as the original layers it:
                    // a shot / cast / swing over the swim (#328), or an instant cast / swing over the
                    // gait while moving (#333); -1 = none. upperTimeMs is its own clock; upperLoop
                    // wraps it (the swim's ranged cycle / cast pose) instead of clamping (a one-shot).
                    int upperSeq = -1; float upperTimeMs = 0; bool upperLoop = true; uint16_t upperAnimId = 0; };
class UnitAnimator {
public:
    // blob = the unit's model; riding = drawn on a mount (rider pose). Returns the sequence to draw now.
    AnimChoice update(const uint8_t* blob, const CreatureSeen& c, bool riding, uint32_t nowMs);
    float timeMs() const { return timeMs_; }
    // 6.93: players' weapons are in the hand (true) or sheathed. Follows UNIT_FLAG_IN_COMBAT, but changes at the middle of the
    // Sheathe / HipSheathe reach when one plays (the hand arrives at the weapon), at once otherwise.
    bool weaponsDrawn() const { return drawn_; }
    // A creature's sheath as drawn: the old one until the reach animation's swap point, then the new.
    uint8_t sheathShown() const { return shownSheath_; }
    void reset() { *this = UnitAnimator(); }
    // A game object: the sequence for its state (Closed / Opened, or the end of Close / Open), the transition while one plays.
    AnimChoice updateGo(const uint8_t* blob, const CreatureSeen& c, uint32_t nowMs);
private:
    // rate: playback speed of the one-shot (a running landing is fitted to the ground speed);
    // its wall-clock length shrinks by the same factor. landFlags: a landing one-shot, with
    // the movement flags it landed under - any change to them re-picks at once (#189).
    void startOneShot(const uint8_t* blob, int seq, uint8_t prio, uint32_t nowMs, uint32_t skipMs = 0,
                      float rate = 1.0f, bool isLand = false, uint32_t landFlags = 0);
    uint32_t pendSwing_ = 0, pendHit_ = 0, pendCast_ = 0, pendEmote_ = 0, seenAt_[4] = {0, 0, 0, 0};   // 6.64: events waiting to play
    int oneSeq_ = -1;            // one-shot playing (-1 none)
    uint8_t onePrio_ = 0;
    uint32_t oneStart_ = 0, oneDur_ = 0;   // oneDur_: wall-clock length (already divided by oneRate_)
    bool oneCancelOnMove_ = false;
    float oneRate_ = 1.0f;                 // playback rate of the one-shot (landings fitted to speed)
    bool oneIsLand_ = false;               // the one-shot is a landing: cancelled by a movement-flag change
    uint32_t landFlags_ = 0;               // direction / turn / walk-mode flags at touchdown
    int seq_ = -2;
    float timeMs_ = 0;
    int upperSeq_ = -2;      // the upper-body layer's sequence and clock (#328 swim base, #333 gait)
    float upperTimeMs_ = 0;
    uint32_t lastMs_ = 0;
    bool started_ = false, wasDead_ = false, firstSeenDead_ = false, wasAirborne_ = false;
    uint32_t aimLoadStartMs_ = 0;   // when the LoadBow/LoadRifle draw started (then HoldBow/HoldRifle)
    bool aimLoaded_ = false;        // this cycle's load finished: stay in Hold until the Attack re-picks Load
    bool bowStanceSounded_ = false;  // this bow stance already sounded its one draw (activation only, not per load)
    uint32_t lastAimCastMs_ = 0;    // last non-auto-repeat ranged cast activation that sounded
    uint8_t lastStand_ = 0xFF, lastCasting_ = 0;
    bool wasStealth_ = false, wasFeign_ = false;   // #326/#327: entering either eats its own cast release
    uint32_t stealthSinceMs_ = 0, feignSinceMs_ = 0;
    const uint8_t* layerBlob_ = nullptr;   // #333: w3d_upper_body_root cache (the land layering gate)
    int layerRoot_ = -1;
    int layerRoot(const uint8_t* blob);
    bool drawInit_ = false, drawn_ = false, want_ = false;   // 6.93
    uint8_t shownSheath_ = 1;
    uint32_t drawSwapAt_ = 0;                                  // when drawn_ follows want_ (0 = now / nothing pending)
    uint32_t lastSwing_ = 0, lastHit_ = 0, lastEmote_ = 0, lastCastGo_ = 0;
    int jumpLoop_ = -1;            // issue #50: the variation of the air loop picked at the take-off (-1: the first)
    uint32_t airborneStartMs_ = 0; // when this airborne stretch began (the step-off Fall latch counts from here)
    bool jumpStarted_ = false;     // this airborne stretch began as a jump (Jumping flag at take-off), not a step-off (FallingFar only)
    float launchZ_ = 0;            // height the jump launched from (last grounded height): Fall latches below it
    float groundZ_ = 0;            // last grounded height seen (the first airborne frame is already risen)
    bool haveGroundZ_ = false;
    bool fallLatched_ = false;     // Fall has taken over from Jump / the held gait for this airborne stretch
    uint32_t rng_ = 0x2545F491u;   // (the variations' dice)
public:
    float roll();                  // 0..1 (xorshift); seedRoll for tests
    void seedRoll(uint32_t s) { rng_ = s ? s : 1u; }
};

// One item model of a unit (helmet, shoulders, a weapon): the ITEM entry and the models acquired from it.
struct UnitWorn {
    uint32_t disp = 0;                      // ItemDisplayInfo id wanted
    ItemDisplay* item = nullptr;
    bool resolved = false;                  // models taken from the ITEM entry
    Model* model[2] = {nullptr, nullptr};   // shoulders: left, right; ranged: [0] bind pose, [1] drawn pose (#148); else [0]
};

class CreatureView {
public:
    // Once per frame with the units to show (the caller picks them: in range, nearest first).
    // Units missing from 'seen' stop being drawn at once, but their displays are kept for a
    // short grace (#325): in a dense town the crowd cap can drop a borderline unit for a few
    // frames while the player moves, and releasing at once meant a reload and a fresh fade-in
    // when it came back - models appearing and disappearing. After the grace they are dropped,
    // and only the kGraceUnits last listed are kept at all (#358: memory in a crowded city).
    static constexpr uint32_t kGraceMs = 2500;
    static constexpr size_t kGraceUnits = 8;
    void update(const std::vector<CreatureSeen>& seen, uint32_t nowMs, std::vector<CreatureInstance>& out);
    // True if the unit was drawn as a model this frame (no marker needed).
    bool drawn(uint64_t guid) const;
    // Stage 6.12: the unit is tracked and its display is not in the pack (the only case a marker stands in for it).
    bool missing(uint64_t guid) const;
    // Listed, in the pack, but its body is not there (yet): nothing stands in for it.
    bool loading(uint64_t guid) const;
    bool fadeIn = true;          // stage 6.12: a unit appears over kFadeMs (the "Fade in" setting)
    // A drawn unit that leaves the list (despawned, out of the server's sight, past the crowd limit) fades out where it was over
    // kFadeOutMs, and fades back from there if it returns meanwhile.
    bool fadeOut = false;
    static constexpr uint32_t kFadeOutMs = 400;
    // Bind-pose bounds of the model a unit is drawn with, already multiplied by the display scale (not the object scale).
    bool bounds(uint64_t guid, float bmin[3], float bmax[3]) const;
    void clear();
    // 6.36: models drawn for the first time that cannot animate (no sequences, no Stand, or a Stand that is a still pose):
    // one line each, for perf_events.txt (the caller drains them)
    // 6.44c: one line on what a drawn unit plays (perf log "unit near"): animation, frames, bones it poses against Stand; false: not drawn
    bool describeUnit(uint64_t guid, char* buf, size_t n) const;
    std::vector<std::string> takeDiag() { std::vector<std::string> d; d.swap(diag_); return d; }
    // Bow activations since the last drain (guid + position): the caller plays shoot_bow_draw at once.
    // Once per Auto Shot activation (stance start) and once per Aimed Shot cast, never per load.
    struct BowPull { uint64_t guid = 0; float pos[3] = {0, 0, 0}; };
    std::vector<BowPull> takeBowPulls() { std::vector<BowPull> p; p.swap(bowPulls_); return p; }
    int tracked() const { return (int)units_.size(); }
    int ready() const { return ready_; }
    // Where a mount's rider sits (world space) at this pose; false without a seat. When rot is
    // given it receives the rider's model->world rotation (row-major): the seat bone's own
    // rotation under the unit yaw, as the real client parents the rider frame to the seat bone
    // (#189: position-only seating left the rider upright while the saddle rolled under them).
    static bool seatPosition(const uint8_t* mountBlob, int seq, float timeMs, bool loop, const float pos[3], float yaw,
                             float scale, float out[3], float rot[9] = nullptr);

private:
    static constexpr int kWornSlots = 6;   // + the quiver / ammo pouch (#148)
    struct Unit {
        CreatureDisplay* disp = nullptr;
        CreatureDisplay* next = nullptr;        // armour changed: the new display is built while the old one is drawn
        uint64_t eqKey = 0;
        uint64_t eqFailedKey = 0;   // the armour state whose replacement display failed to build (retried later, never per frame)
        uint32_t eqRetryMs = 0;     // not before this time
        uint8_t eqFails = 0;
        uint8_t loadFails = 0;      // the display broke while loading (no memory, a failed read): asked for again at loadRetryMs
        uint32_t loadRetryMs = 0;
        UnitWorn worn[kWornSlots];   // helmet, shoulders, main hand, off hand, ranged, quiver / pouch
        CreatureDisplay* mount = nullptr;
        uint32_t displayId = 0, mountDisplay = 0;
        uint64_t look = 0;
        bool missing = false;    // not in the pack: marker (until the display changes)
        uint32_t shownMs = 0;    // stage 6.12: first drawn (with this display) - the fade-in starts there; 0 = not yet
        uint32_t frame = 0;
        uint32_t lastSeenMs = 0;   // #325: last frame the caller listed this unit (the display grace)
        CreatureSeen listed;           // as last listed, for fading out
        float shownFade = 0;           // the opacity it was last drawn at (0: not drawn last frame)
        bool drawn = false;
        UnitAnimator anim, mountAnim;
        AnimChoice last;                     // 6.44c: what it played last frame (describeUnit)
        const uint8_t* lastBlob = nullptr;
    };
    std::unordered_map<uint64_t, Unit> units_;
    std::vector<std::string> diag_;
    std::vector<BowPull> bowPulls_;
    std::unordered_set<const uint8_t*> noted_;
    static uint32_t retryPause(uint8_t& fails);   // 1, 2, 4, then 8 s
    static void equipRetryLater(Unit& u, uint64_t failedKey, uint32_t nowMs);
    void noteModel(const uint8_t* blob, uint32_t displayId);
    void noteUnit(const CreatureSeen& c);
    void notePlay(const CreatureSeen& c, const uint8_t* blob, const AnimChoice& a, bool riding);   // 6.43c: what a model plays (log)
    void noteIdleLarge(const CreatureSeen& c, const uint8_t* blob, const AnimChoice& a, const W3dDisplay& disp);
    void noteMountSeat(const CreatureSeen& c, const uint8_t* mountBlob, const AnimChoice& ma, float scale);   // #189
    std::set<uint32_t> notedPlay_;
    std::set<uint64_t> notedIdleLarge_;   // (display, seq) already logged
    std::set<uint64_t> notedMountSeat_;   // #189: (mount display, seq) already logged
    std::unordered_set<uint32_t> notedDisplays_;
    uint32_t frame_ = 0;
    int ready_ = 0;
};
