#include "creature_view.hpp"

#include <stdio.h>

#include <algorithm>
#include <initializer_list>

#include "perflog.hpp"
#include "w3d_anim.h"

namespace {

// The first of the ids the model has - 6.43: a sequence that would show the bind pose (w3d_seq_broken: no keys for it) counts as missing
int findSeq(const uint8_t* blob, std::initializer_list<uint16_t> ids) {
    for (uint16_t id : ids) {
        int s = w3d_find_seq(blob, id);
        if (s >= 0 && !w3d_seq_broken(blob, s)) return s;
    }
    return -1;
}
int findSeqOne(const uint8_t* blob, uint16_t id) {   // (an emote / emote state by its id: the same test)
    const int s = w3d_find_seq(blob, id);
    return s >= 0 && !w3d_seq_broken(blob, s) ? s : -1;
}

const W3dAnimSeq* seqAt(const uint8_t* blob, int s) {
    const W3dCreatureHeader* h = w3d_creature(blob);
    return s >= 0 && (uint32_t)s < h->seqCount ? (const W3dAnimSeq*)(blob + h->offSeqs) + s : nullptr;
}

// Playback rate fitted to the ground speed, as the real 1.12 client does it
// (traced): rate = speed / (moveSpeed * |scale|), and a divisor of zero or
// less plays at 1x. The speed-fitted set is the gait plus JumpStart / Jump /
// JumpEnd / JumpLandRun (37/38/39/187); Fall (40) and Mount (91) are never
// fitted and never come through here. A variation sequence's moveSpeed is
// its frequency share (the chance it is picked), not an authored speed, so
// a variant is fitted by its primary sequence's moveSpeed - fitting by the
// share (e.g. 0.25) pinned every variant landing at the clamp.
// Deviations kept, labelled: the rate is clamped to [0.3, 3] (the real
// client does not clamp; the clamp only bites at speeds far from authored),
// and a near-zero ground speed plays at 1x instead of freezing (a standing
// jump's JumpStart, a direction-held landing at a standstill). scale is the
// object scale; the display scale is not in CreatureSeen, so a model scaled
// only by its display is fitted as if unscaled.
float moveRate(const uint8_t* blob, int s, float speed, float scale = 1.0f) {
    const W3dAnimSeq* sq = seqAt(blob, s);
    if (!sq || speed <= 0.1f) return 1.0f;
    float authored = sq->moveSpeed;
    if (sq->animId & W3D_ANIM_VARIANT) {
        const W3dAnimSeq* primary = seqAt(blob, w3d_find_seq(blob, (uint16_t)(sq->animId & ~W3D_ANIM_VARIANT)));
        authored = primary ? primary->moveSpeed : 0.0f;
    }
    const float divisor = authored * (scale < 0 ? -scale : scale);
    if (!(divisor > 0.0f)) return 1.0f;
    const float r = speed / divisor;
    return r < 0.3f ? 0.3f : r > 3.0f ? 3.0f : r;
}

constexpr uint32_t kBackward = 0x2, kStrafeLeft = 0x4, kStrafeRight = 0x8, kForward = 0x1;
constexpr uint32_t kTurnLeft = 0x10, kTurnRight = 0x20, kWalkMode = 0x100;
constexpr uint32_t kJumping = 0x2000, kFallingFar = 0x4000;
// The flags a landing is picked under (#189): direction, turning, walk mode. The real
// client's pick is purely flag-based: no direction held plays JumpEnd even if the unit is
// moving, forward held plays JumpLandRun even at a standstill. Deviation kept, labelled:
// a unit moving with no direction bits counts as running forward here, because an NPC on a
// server path carries no direction bits - flag-pure, every path landing would play the
// stopped JumpEnd while it runs on. The synthetic forward also makes starting or stopping
// change the snapshot and re-pick, as a flag change does in the real client.
constexpr uint32_t kLandFlagMask = kForward | kBackward | kStrafeLeft | kStrafeRight | kTurnLeft | kTurnRight | kWalkMode;
uint32_t landFlags(const CreatureSeen& c) {
    uint32_t f = c.moveFlags & kLandFlagMask;
    if (!(f & (kForward | kBackward | kStrafeLeft | kStrafeRight)) && c.speed > 0.1f) f |= kForward;
    return f;
}
constexpr uint32_t kLatchMs = 600, kCatchUpMs = 150;   // 6.64
constexpr uint8_t kPrioReact = 1, kPrioEmote = 2, kPrioAttack = 3, kPrioCast = 4, kPrioTransition = 5;

int attackSeq(const uint8_t* blob, CreatureWeapon w, bool off) {
    if (off) {
        int s = findSeq(blob, {W3D_ANIM_ATTACK_OFF});
        if (s >= 0) return s;
    }
    switch (w) {
        case CreatureWeapon::TwoHand: return findSeq(blob, {W3D_ANIM_ATTACK_2H, W3D_ANIM_ATTACK_2HL, W3D_ANIM_ATTACK_1H, W3D_ANIM_ATTACK_UNARMED});
        case CreatureWeapon::TwoHandLoose: return findSeq(blob, {W3D_ANIM_ATTACK_2HL, W3D_ANIM_ATTACK_2H, W3D_ANIM_ATTACK_1H, W3D_ANIM_ATTACK_UNARMED});
        case CreatureWeapon::Unarmed: return findSeq(blob, {W3D_ANIM_ATTACK_UNARMED, W3D_ANIM_ATTACK_1H, W3D_ANIM_ATTACK_2H, W3D_ANIM_ATTACK_2HL});
        default: return findSeq(blob, {W3D_ANIM_ATTACK_1H, W3D_ANIM_ATTACK_UNARMED, W3D_ANIM_ATTACK_2H, W3D_ANIM_ATTACK_2HL});
    }
}

int readySeq(const uint8_t* blob, CreatureWeapon w) {
    switch (w) {
        case CreatureWeapon::TwoHand: return findSeq(blob, {W3D_ANIM_READY_2H, W3D_ANIM_READY_2HL, W3D_ANIM_READY_1H, W3D_ANIM_READY_UNARMED});
        case CreatureWeapon::TwoHandLoose: return findSeq(blob, {W3D_ANIM_READY_2HL, W3D_ANIM_READY_2H, W3D_ANIM_READY_1H, W3D_ANIM_READY_UNARMED});
        case CreatureWeapon::Bow: return findSeq(blob, {W3D_ANIM_READY_BOW, W3D_ANIM_READY_1H, W3D_ANIM_READY_UNARMED});
        case CreatureWeapon::Rifle: return findSeq(blob, {W3D_ANIM_READY_RIFLE, W3D_ANIM_READY_BOW, W3D_ANIM_READY_1H, W3D_ANIM_READY_UNARMED});
        case CreatureWeapon::Thrown: return findSeq(blob, {W3D_ANIM_READY_THROWN, W3D_ANIM_READY_1H, W3D_ANIM_READY_UNARMED});
        case CreatureWeapon::Unarmed: return findSeq(blob, {W3D_ANIM_READY_UNARMED, W3D_ANIM_READY_1H});
        default: return findSeq(blob, {W3D_ANIM_READY_1H, W3D_ANIM_READY_UNARMED});
    }
}

int reactSeq(const uint8_t* blob, uint8_t react, CreatureWeapon w) {
    switch (react) {
        case 1: return findSeq(blob, {W3D_ANIM_COMBAT_WOUND});
        case 2: return findSeq(blob, {W3D_ANIM_COMBAT_CRITICAL, W3D_ANIM_COMBAT_WOUND});
        case 3: return findSeq(blob, {W3D_ANIM_DODGE});
        case 4:
            switch (w) {
                case CreatureWeapon::TwoHand: return findSeq(blob, {W3D_ANIM_PARRY_2H, W3D_ANIM_PARRY_1H});
                case CreatureWeapon::TwoHandLoose: return findSeq(blob, {W3D_ANIM_PARRY_2HL, W3D_ANIM_PARRY_2H, W3D_ANIM_PARRY_1H});
                case CreatureWeapon::Unarmed: return findSeq(blob, {W3D_ANIM_PARRY_UNARMED, W3D_ANIM_PARRY_1H});
                default: return findSeq(blob, {W3D_ANIM_PARRY_1H, W3D_ANIM_PARRY_UNARMED});
            }
        case 5: return findSeq(blob, {W3D_ANIM_SHIELD_BLOCK, W3D_ANIM_BLOCK});
        default: return -1;
    }
}

// Some player models animate only the upper body during a shot. A real
// keyed draw may have fewer posed bones than Stand, so the general bind-pose
// heuristic cannot decide whether this sequence is usable.
int shotSeq(const uint8_t* blob, std::initializer_list<uint16_t> ids) {
    const W3dCreatureHeader* h=w3d_creature(blob);
    const W3dAnimSeq* seq=(const W3dAnimSeq*)(blob+h->offSeqs);
    for (uint16_t id:ids) {
        int still=-1, sparse=-1;
        for (uint32_t i=0;i<h->seqCount;++i) {
            if (seq[i].animId!=id || !seq[i].durationMs) continue;
            if (w3d_seq_animated(blob,(int)i)) {
                if (!w3d_seq_broken(blob,(int)i)) return (int)i;
                if (sparse<0) sparse=(int)i;
            } else if (!w3d_seq_broken(blob,(int)i) && still<0) still=(int)i;
        }
        if (sparse>=0) return sparse;
        if (still>=0) return still;
    }
    return -1;
}

int castGoSeq(const uint8_t* blob, CastLook look, bool directed, CreatureWeapon weapon) {
    switch (look) {
        // A melee special (Raptor Strike, Heroic Strike, Sinister Strike ...): the weapon swing itself, not the
        // spell-casting hands its SPELL_GO used to pick.
        case CastLook::Melee: return attackSeq(blob, weapon, false);
        // The 1.12 ranged cycle (benilla-re unitanim): Load (105/106/112) -> Hold (109/110/111) -> Attack
        // (46/49/107), whose end re-picks Load. FireBow (47) is not in the client's ranged set at all, so the
        // loose is AttackBow even after an aimed cast held at full draw.
        case CastLook::Bow: return shotSeq(blob, {W3D_ANIM_ATTACK_BOW, W3D_ANIM_ATTACK_RIFLE});
        case CastLook::Rifle: return shotSeq(blob, {W3D_ANIM_ATTACK_RIFLE, W3D_ANIM_ATTACK_BOW});
        case CastLook::Thrown: return findSeq(blob, {W3D_ANIM_ATTACK_THROWN, W3D_ANIM_ATTACK_1H});
        default:
            return directed ? findSeq(blob, {W3D_ANIM_SPELL_CAST_DIRECTED, W3D_ANIM_SPELL_CAST, W3D_ANIM_SPELL_CAST_OMNI})
                            : findSeq(blob, {W3D_ANIM_SPELL_CAST_OMNI, W3D_ANIM_SPELL_CAST, W3D_ANIM_SPELL_CAST_DIRECTED});
    }
}

// Loops of a unit standing still, in order: casting, its stand state, its emote state, looting, combat, swimming.
int idleSeq(const uint8_t* blob, const CreatureSeen& c) {
    int s = -1;
    if (c.rangedStance != CastLook::Spell && !c.casting) {   // 6.87: aiming / between shots: the ranged ready stance
        switch (c.rangedStance) {
            // Ranged weapon drawn (aiming, and between Auto Shots while it stays out): the Classic cycle is
            // Load once (reach to the quiver, notch, pull), then Hold at full draw (UnitAnimator steps
            // Load -> Hold and restarts it after each Attack). Models without Load/Hold fall back to AttackBow
            // held at its drawn point, then the ready stance.
            case CastLook::Bow:
                s = shotSeq(blob, {W3D_ANIM_LOAD_BOW, W3D_ANIM_HOLD_BOW, W3D_ANIM_ATTACK_BOW, W3D_ANIM_READY_BOW});
                break;
            case CastLook::Rifle:
                s = shotSeq(blob, {W3D_ANIM_LOAD_RIFLE, W3D_ANIM_HOLD_RIFLE, W3D_ANIM_ATTACK_RIFLE, W3D_ANIM_READY_RIFLE, W3D_ANIM_READY_BOW});
                break;
            case CastLook::Thrown:
                s = shotSeq(blob, {W3D_ANIM_LOAD_THROWN, W3D_ANIM_HOLD_THROWN, W3D_ANIM_READY_THROWN, W3D_ANIM_READY_1H});
                break;
            default: break;
        }
        if (s >= 0) return s;
    }
    switch (c.casting) {
        case 1: s = findSeq(blob, {W3D_ANIM_READY_SPELL_DIRECTED, W3D_ANIM_SPELL_PRECAST, W3D_ANIM_READY_SPELL_OMNI}); break;
        case 2: s = findSeq(blob, {W3D_ANIM_READY_SPELL_OMNI, W3D_ANIM_SPELL_PRECAST, W3D_ANIM_READY_SPELL_DIRECTED}); break;
        case 3: s = findSeq(blob, {W3D_ANIM_CHANNEL_CAST_DIRECTED, W3D_ANIM_READY_SPELL_DIRECTED, W3D_ANIM_SPELL_PRECAST}); break;
        case 4: s = findSeq(blob, {W3D_ANIM_CHANNEL_CAST_OMNI, W3D_ANIM_READY_SPELL_OMNI, W3D_ANIM_SPELL_PRECAST}); break;
        // 6.36: opening / gathering at a game object: kneeling, as the original does (not the spell-casting hands)
        case 5: s = findSeq(blob, {W3D_ANIM_KNEEL_LOOP, W3D_ANIM_LOOT, W3D_ANIM_READY_SPELL_OMNI, W3D_ANIM_SPELL_PRECAST}); break;
        default: break;
    }
    if (s >= 0) return s;
    switch (c.standState) {
        case 1: s = findSeq(blob, {W3D_ANIM_SIT_GROUND, 72}); break;
        case 2: case 5: s = findSeq(blob, {W3D_ANIM_SIT_CHAIR_MED, W3D_ANIM_SIT_CHAIR_LOW, W3D_ANIM_SIT_GROUND}); break;
        case 4: s = findSeq(blob, {W3D_ANIM_SIT_CHAIR_LOW, W3D_ANIM_SIT_CHAIR_MED, W3D_ANIM_SIT_GROUND}); break;
        case 6: s = findSeq(blob, {W3D_ANIM_SIT_CHAIR_HIGH, W3D_ANIM_SIT_CHAIR_MED, W3D_ANIM_SIT_GROUND}); break;
        case 3: s = findSeq(blob, {W3D_ANIM_SLEEP, 71}); break;
        case 7: s = findSeq(blob, {W3D_ANIM_DEAD}); break;
        case 8: s = findSeq(blob, {W3D_ANIM_KNEEL_LOOP, 75}); break;
        default: break;
    }
    if (s >= 0) return s;
    if (c.stealth && !c.swimming) {   // #326: Shadowmeld / Stealth / Prowl crouch (StealthStand 120), even in combat
        s = findSeq(blob, {W3D_ANIM_STEALTH_STAND});
        if (s >= 0) return s;
    }
    if (c.loopAnim) {
        s = findSeqOne(blob, c.loopAnim);
        if (s >= 0) return s;
    }
    if (c.looting) {
        // 6.20c: the kneel loop first. "Loot" (50) is the one-shot bend-down of the original (kneel start, the hand
        // reaching): played as a loop for as long as the window is open it looked like the character picking things up
        // over and over. The kneeling pose holds still; only a model without it falls back to the one-shot.
        s = findSeq(blob, {W3D_ANIM_KNEEL_LOOP, W3D_ANIM_LOOT});
        if (s >= 0) return s;
    }
    if (c.inCombat) {
        s = readySeq(blob, c.weapon);
        if (s >= 0) return s;
    }
    if (c.swimming) {
        s = findSeq(blob, {W3D_ANIM_SWIM_IDLE});
        if (s >= 0) return s;
    }
    return findSeq(blob, {W3D_ANIM_STAND});
}

// Moving: swimming, backwards, strafing, walking, running (playback follows the ground speed).
int moveSeq(const uint8_t* blob, const CreatureSeen& c, float* rate) {
    const bool back = (c.moveFlags & kBackward) && !(c.moveFlags & kForward);
    const bool strafeOnly = (c.moveFlags & (kStrafeLeft | kStrafeRight)) && !(c.moveFlags & (kForward | kBackward));
    const bool left = (c.moveFlags & kStrafeLeft) != 0;
    int s = -1;
    if (c.swimming) {
        if (back) s = findSeq(blob, {W3D_ANIM_SWIM_BACKWARDS, W3D_ANIM_SWIM});
        else if (strafeOnly) s = findSeq(blob, {(uint16_t)(left ? W3D_ANIM_SWIM_LEFT : W3D_ANIM_SWIM_RIGHT), W3D_ANIM_SWIM});
        if (s < 0) s = findSeq(blob, {W3D_ANIM_SWIM});   // else walks / runs below
    } else if (back) {
        s = findSeq(blob, {W3D_ANIM_WALK_BACKWARDS, W3D_ANIM_WALK, W3D_ANIM_RUN});
    } else if (strafeOnly) {
        s = findSeq(blob, {(uint16_t)(left ? W3D_ANIM_SHUFFLE_LEFT : W3D_ANIM_SHUFFLE_RIGHT)});
        if (s >= 0) {   // shuffling is authored slow: speed it up rather than sliding
            *rate = c.speed > 4.5f ? 1.6f : 1.0f;
            return s;
        }
    }
    // #326: creeping forward is StealthWalk (119), fitted to the ground speed like the other gaits;
    // backwards and strafing keep their own animations (the stealth set has no variants of them).
    if (s < 0 && c.stealth && !c.swimming && !back && !strafeOnly) s = findSeq(blob, {W3D_ANIM_STEALTH_WALK});
    if (s < 0) s = c.speed < 4.5f ? findSeq(blob, {W3D_ANIM_WALK, W3D_ANIM_RUN}) : findSeq(blob, {W3D_ANIM_RUN, W3D_ANIM_WALK});
    *rate = moveRate(blob, s, c.speed, c.scale);
    return s;
}

}  // namespace

int creaturePickSeq(const uint8_t* blob, bool dead, float speed, bool swimming, bool attacking, float* rate, bool* loop) {
    *rate = 1.0f;
    *loop = true;
    if (dead) {
        int s = findSeq(blob, {W3D_ANIM_DEATH});
        if (s >= 0) { *loop = false; return s; }
        return findSeq(blob, {W3D_ANIM_STAND});
    }
    if (attacking && speed <= 0.1f) {   // #328: a stationary swimmer still shoots / swings (below: moving swims)
        int s = attackSeq(blob, CreatureWeapon::OneHand, false);
        if (s >= 0) { *loop = false; return s; }
    }
    if (speed > 0.1f) {
        CreatureSeen c;
        c.speed = speed;
        c.swimming = swimming;
        c.moveFlags = kForward;
        int s = moveSeq(blob, c, rate);
        if (s >= 0) return s;
    }
    if (swimming) {
        int s = findSeq(blob, {W3D_ANIM_SWIM_IDLE});
        if (s >= 0) return s;
    }
    return findSeq(blob, {W3D_ANIM_STAND});
}

CreatureSeen mountSeen(const CreatureSeen& c) {
    // #189: the mount is not the rider. Clear everything that describes the rider's own
    // state, or the mount inherits it: stunned/looting/ranged stance made it play Stun,
    // kneel, or try LoadBow at idle. What remains is locomotion: speed, moveFlags, dead -
    // and flying/swimming, which describe the mount itself (a taxi mount flies, a mount
    // in deep water swims; clearing those in round 1 killed both).
    CreatureSeen mc = c;
    mc.inCombat = false;
    mc.casting = 0;
    mc.standState = 0;
    mc.loopAnim = 0;
    mc.swingMs = mc.hitMs = mc.castGoMs = mc.emoteMs = 0;
    mc.emoteAnim = 0;
    mc.stunned = false;
    mc.looting = false;
    mc.stealth = false;   // #326/#327: the mount does not crouch or feign with its rider
    mc.feign = false;
    mc.veiled = false;
    mc.rangedStance = CastLook::Spell;
    mc.aiming = false;
    mc.aimCastMs = 0;
    mc.weapon = CreatureWeapon::Unarmed;
    mc.hitReact = 0;
    return mc;
}

// ------------------------------------------------------------------ UnitAnimator
int UnitAnimator::layerRoot(const uint8_t* blob) {
    if (layerBlob_ != blob) { layerBlob_ = blob; layerRoot_ = w3d_upper_body_root(blob); }
    return layerRoot_;
}

void UnitAnimator::startOneShot(const uint8_t* blob, int seq, uint8_t prio, uint32_t nowMs, uint32_t skipMs,
                                float rate, bool isLand, uint32_t landFlagSnapshot) {
    const W3dAnimSeq* sq = seqAt(blob, seq);
    if (!sq || !sq->durationMs) return;
    if (oneSeq_ >= 0 && nowMs - oneStart_ < oneDur_ && prio < onePrio_) return;   // something more important plays
    oneSeq_ = seq;
    onePrio_ = prio;
    if (skipMs > sq->durationMs / 2) skipMs = sq->durationMs / 2;
    oneStart_ = nowMs - skipMs;   // 6.64: the event is older than this frame by skipMs
    oneRate_ = rate > 0.05f ? rate : 1.0f;
    // Wall-clock length at this playback rate, so expiry lands when the animation does.
    oneDur_ = (uint32_t)((float)sq->durationMs / oneRate_ + 0.5f);
    if (!oneDur_) oneDur_ = 1;
    // #333: a cast release or swing layers its upper body over the gait while moving, but only on a
    // model with a usable upper body; on any other model moving cancels it, rather than the full-body
    // pose freezing the legs while the unit slides.
    oneCancelOnMove_ = prio == kPrioReact || prio == kPrioEmote ||
                       ((prio == kPrioCast || prio == kPrioAttack) && layerRoot(blob) < 0);
    oneIsLand_ = isLand;
    landFlags_ = landFlagSnapshot;
    seq_ = -4;   // restart the clock
}

// AnimationData.dbc ids of doors and chests (stage 5.41): 146 Close, 147 Closed, 148 Open, 149 Opened.
namespace { constexpr uint16_t kAnimClose = W3D_ANIM_CLOSE, kAnimClosed = W3D_ANIM_CLOSED, kAnimOpen = W3D_ANIM_OPEN, kAnimOpened = W3D_ANIM_OPENED; }

AnimChoice UnitAnimator::updateGo(const uint8_t* blob, const CreatureSeen& c, uint32_t nowMs) {
    AnimChoice a;
    started_ = true;
    lastMs_ = nowMs;
    const bool active = c.goState == 0;
    const int stand = w3d_find_seq(blob, W3D_ANIM_STAND);
    const int trans = w3d_find_seq(blob, active ? kAnimOpen : kAnimClose);
    const int pose = w3d_find_seq(blob, active ? kAnimOpened : kAnimClosed);
    const float idleT = (float)(nowMs % 1000000u);
    int s;
    float t;
    bool loop = true;
    const W3dAnimSeq* ts = seqAt(blob, trans);
    // A custom animation (SMSG_GAMEOBJECT_CUSTOM_ANIM): upstream ids 0, 1, 2 are the model's own
    // AnimateCustom0/1/2 sequences, kept in the converted blob in model order when the converter
    // retained them. Play that sequence once from when it arrived; if the blob has no such
    // sequence, fall through to the state pose. (Which sequences survive conversion is a
    // converter-data question; nothing here can invent one the blob does not carry.)
    if (c.goCustomAnimMs && c.goCustomAnimId < 3) {
        if (const W3dAnimSeq* cs = seqAt(blob, (int)c.goCustomAnimId);
            cs && cs->durationMs && (uint32_t)(nowMs - c.goCustomAnimMs) < cs->durationMs) {
            a.seq = (int)c.goCustomAnimId;
            a.loop = false;
            a.rate = 1.0f;
            seq_ = a.seq;
            timeMs_ = (float)(uint32_t)(nowMs - c.goCustomAnimMs);
            a.animId = cs->animId;
            return a;
        }
    }
    if (ts && ts->durationMs && c.goStateMs && (uint32_t)(nowMs - c.goStateMs) < ts->durationMs) {   // the change we just saw
        s = trans;
        t = (float)(uint32_t)(nowMs - c.goStateMs);
        loop = false;
    } else if (pose >= 0) {                         // the object's own resting pose for this state
        s = pose;
        t = idleT;
    } else if (trans >= 0 && (active || c.goStateMs)) {   // none: stay at the end of the transition (closed + never changed = the bind pose)
        s = trans;
        t = 1e9f;
        loop = false;
    } else {
        s = stand;
        t = idleT;
    }
    a.seq = s;
    a.loop = loop;
    a.rate = 1.0f;
    seq_ = s;
    timeMs_ = t;
    if (const W3dAnimSeq* sq = seqAt(blob, s)) a.animId = sq->animId;
    return a;
}

float UnitAnimator::roll() {
    rng_ ^= rng_ << 13; rng_ ^= rng_ >> 17; rng_ ^= rng_ << 5;
    return (float)(rng_ >> 8) / 16777216.0f;
}

AnimChoice UnitAnimator::update(const uint8_t* blob, const CreatureSeen& c, bool riding, uint32_t nowMs) {
    if (c.isGo) return updateGo(blob, c, nowMs);
    AnimChoice a;
    float dt = started_ ? (float)(int32_t)(nowMs - lastMs_) : 0.0f;
    if (dt < 0 || dt > 1000) dt = 0;
    lastMs_ = nowMs;
    if (!started_) {   // the first look: no events from the past, a dead unit lies already
        started_ = true;
        firstSeenDead_ = c.dead;
        lastStand_ = c.standState;
        lastSwing_ = c.swingMs;
        lastHit_ = c.hitMs;
        lastEmote_ = c.emoteMs;
        lastCastGo_ = c.castGoMs;
        lastCasting_ = c.casting;
        wasAirborne_ = (c.moveFlags & (kJumping | kFallingFar)) != 0 && !c.swimming;
        wasStealth_ = c.stealth;
        wasFeign_ = !c.dead && (c.feign || c.standState == 7);   // first seen feigning: already lying, no fall
        stealthSinceMs_ = feignSinceMs_ = nowMs;
    }
    const bool moving = c.speed > 0.1f;
    const bool airborne = (c.moveFlags & (kJumping | kFallingFar)) != 0 && !c.swimming;
    // #327: feigning death reads as dead to the animation driver (the real client's dead test
    // includes stand state 7) while health stays up: the feign flag / aura, or stand state 7
    // itself (the offline server and scripted corpses send only that).
    const bool feigning = !c.dead && (c.feign || c.standState == 7);
    const bool canLayer = !riding && !c.swimming && layerRoot(blob) >= 0;   // #333

    // ---- events
    if (c.dead) {
        oneSeq_ = -1;
        pendSwing_ = pendHit_ = pendCast_ = pendEmote_ = 0;
    } else {
        // #326/#327: entering stealth or feign death is the animation (crouch / fall); the
        // activation's own SPELL_GO must not also play the spell-casting hands over it.
        if (feigning && !wasFeign_) {
            feignSinceMs_ = nowMs;
            pendCast_ = 0;
            const int s = findSeq(blob, {W3D_ANIM_DEATH});
            if (s >= 0) startOneShot(blob, s, kPrioTransition, nowMs);
        }
        if (c.stealth && !wasStealth_) {
            stealthSinceMs_ = nowMs;
            pendCast_ = 0;
            if (oneSeq_ >= 0 && onePrio_ == kPrioCast) oneSeq_ = -1;
        }
        wasFeign_ = feigning;
        wasStealth_ = c.stealth;
        if (c.standState != lastStand_) {   // sitting down / getting up / lying down / kneeling
            const uint8_t from = lastStand_, to = c.standState;
            lastStand_ = to;
            int s = -1;
            if (to == 1) s = findSeq(blob, {W3D_ANIM_SIT_GROUND_DOWN});
            else if (to == 3) s = findSeq(blob, {W3D_ANIM_SLEEP_DOWN});
            else if (to == 8) s = findSeq(blob, {W3D_ANIM_KNEEL_START});
            else if (to == 0 && from == 1) s = findSeq(blob, {W3D_ANIM_SIT_GROUND_UP});
            else if (to == 0 && from == 3) s = findSeq(blob, {W3D_ANIM_SLEEP_UP});
            else if (to == 0 && from == 8) s = findSeq(blob, {W3D_ANIM_KNEEL_END});
            if (s >= 0 && !moving) startOneShot(blob, s, kPrioTransition, nowMs);
        }
        if (c.casting != lastCasting_) {   // 6.36: kneeling down to open / gather something
            if (c.casting == 5 && lastCasting_ != 5) {
                int s = findSeq(blob, {W3D_ANIM_KNEEL_START});
                if (s >= 0 && !moving) startOneShot(blob, s, kPrioTransition, nowMs);
            }
            lastCasting_ = c.casting;
        }
        // issue #50: each of the jump's animations plays one of its variations, by the chance it has (a night elf's somersault)
        // How this airborne stretch began decides the whole chain (real 1.12, traced): a jump
        // launch (the Jumping flag at take-off) plays JumpStart then Jump, even at a run -
        // JumpStart is armed by the jump event, not by standing still. A step-off (FallingFar
        // only) plays neither: the previous gait holds briefly, then Fall latches (the state
        // pick below). The mover sets FallingFar the moment a jump starts descending (for fall
        // damage), so that flag alone cannot tell a jump's descent from a far fall - switching
        // to Fall at the apex hard-cut the mount's pose and the seat (and rider with it) popped
        // to Fall's seat offset, reading as the character reappearing further back (#189).
        if (airborne && !wasAirborne_) {
            airborneStartMs_ = nowMs;
            jumpStarted_ = (c.moveFlags & kJumping) != 0;
            launchZ_ = haveGroundZ_ ? groundZ_ : c.pos[2];
            fallLatched_ = false;
            // Re-jumping (or stepping off) during a landing enters the air chain at once:
            // the landing one-shot never plays on over the airborne unit.
            if (oneIsLand_) { oneSeq_ = -1; oneIsLand_ = false; }
        }
        if (airborne && !wasAirborne_ && !riding && !c.flying) {
            if (jumpStarted_) {
                const int s = w3d_pick_variant(blob, findSeq(blob, {W3D_ANIM_JUMP_START}), roll());
                if (s >= 0) startOneShot(blob, s, kPrioTransition, nowMs, 0, moveRate(blob, s, c.speed, c.scale));
            }
            jumpLoop_ = w3d_pick_variant(blob, w3d_find_seq(blob, W3D_ANIM_JUMP), roll());
        } else if (!airborne && wasAirborne_ && !riding && !c.swimming && !c.flying) {
            // A short hop can touch down inside JumpStart: it ends here, not on the ground.
            if (oneSeq_ >= 0) {
                const W3dAnimSeq* os = seqAt(blob, oneSeq_);
                if (os && (os->animId & ~W3D_ANIM_VARIANT) == W3D_ANIM_JUMP_START) oneSeq_ = -1;
            }
            // #189 round 2, the real client's landing table (traced): touchdown with no
            // direction held plays JumpEnd; landing backwards or in walk mode plays no
            // landing at all, the gait just resumes; landing at a run (forward or
            // strafing) plays JumpLandRun, fitted to the ground speed. Creature blobs
            // do not carry JumpLandRun (it is not in the converter's creature list, and
            // adding it would force a reconvert), so a mount or NPC lands straight into
            // its gait, which is what the real client resolves it to for them; player
            // models keep every sequence and do play it. Any later movement-flag
            // change re-picks at once (the snapshot cancel below), so a landing never
            // plays on over a stop, a turn or a direction change.
            jumpStarted_ = false;
            fallLatched_ = false;
            const uint32_t dir = c.moveFlags & (kForward | kBackward | kStrafeLeft | kStrafeRight);
            const bool backwards = (dir & kBackward) && !(dir & kForward);
            int s = -1;
            float rate = 1.0f;
            // Flag-pure, the real client plays JumpEnd whenever no direction is held, moving
            // or not; the !moving here is the labelled NPC-path deviation (see landFlags).
            // Direction held at a standstill plays JumpLandRun, as in the real client.
            if (!dir && !moving) {
                s = w3d_pick_variant(blob, findSeq(blob, {W3D_ANIM_JUMP_END}), roll());
                if (s >= 0) rate = moveRate(blob, s, c.speed, c.scale);
            } else if (!backwards && !(c.moveFlags & kWalkMode)) {
                s = w3d_pick_variant(blob, findSeq(blob, {W3D_ANIM_JUMP_LAND_RUN}), roll());
                if (s >= 0) rate = moveRate(blob, s, c.speed, c.scale);
            }
            if (s >= 0) startOneShot(blob, s, kPrioTransition, nowMs, 0, rate, true, landFlags(c));
        }
        // 6.64: smoothing under ping. An event is latched until it can play (the unit stands still, nothing of equal rank is
        // mid-swing) for up to kLatchMs, and starts as far in as it has aged (up to kCatchUpMs), so that a late packet
        // or a unit still extrapolated as moving does not lose or delay the blow.
        auto latch = [&](uint32_t stamp, uint32_t last, uint32_t& pend, uint32_t& seenAt) {
            if (stamp && stamp != last) { pend = stamp; seenAt = nowMs; }
            if (pend && nowMs - seenAt > kLatchMs) pend = 0;   // waited too long: the moment has passed
        };
        auto age = [&](uint32_t pend) { uint32_t a = nowMs - pend; return a > kCatchUpMs ? (a < 1000 ? kCatchUpMs : 0u) : a; };
        latch(c.swingMs, lastSwing_, pendSwing_, seenAt_[0]);
        latch(c.castGoMs, lastCastGo_, pendCast_, seenAt_[1]);
        latch(c.hitMs, lastHit_, pendHit_, seenAt_[2]);
        latch(c.emoteMs, lastEmote_, pendEmote_, seenAt_[3]);
        // The activation release of stealth / feign death itself (its SPELL_GO can land a frame
        // either side of the flag): the crouch / fall is the animation, no casting hands.
        if (pendCast_ && (feigning ||
                          (c.stealth && (pendCast_ > stealthSinceMs_ ? pendCast_ - stealthSinceMs_
                                                                     : stealthSinceMs_ - pendCast_) < 250)))
            pendCast_ = 0;
        // Explicit actions take precedence over routine swings. Do not consume a
        // pending release while a higher-priority transition still blocks it.
        // While moving, a release that can layer starts at once over the base - the swim in
        // water (#328, even gathering at an object), the gait on land (#333); one that cannot
        // layer on land (no usable upper body, gathering at an object) waits for a standstill.
        if (pendCast_ && (!moving || c.swimming || (canLayer && !c.castGoObject))) {
            const bool blocked = oneSeq_ >= 0 && nowMs - oneStart_ < oneDur_ && onePrio_ > kPrioCast;
            if (!blocked) {
                int s = c.castGoObject ? findSeq(blob, {W3D_ANIM_KNEEL_END})
                                       : castGoSeq(blob, c.castGoLook, c.castGoDirected, c.weapon);
                // The Attack ends the load/hold cycle: when it finishes, the next Load starts (re-pick, as 1.12).
                if (c.castGoLook == CastLook::Bow || c.castGoLook == CastLook::Rifle || c.castGoLook == CastLook::Thrown)
                    aimLoaded_ = false;
                // A bow / melee shot starts at its first frame: the ping catch-up skip ate the draw's start.
                const uint32_t skip = c.castGoLook == CastLook::Bow || c.castGoLook == CastLook::Melee ? 0 : age(pendCast_);
                if (s >= 0) startOneShot(blob, s, kPrioCast, nowMs, skip);
                // A melee special's blow also arrives as a swing (SMSG_ATTACKERSTATEUPDATE): one swing, not two.
                if (c.castGoLook == CastLook::Melee && pendSwing_ &&
                    (pendSwing_ > pendCast_ ? pendSwing_ - pendCast_ : pendCast_ - pendSwing_) < 250)
                    pendSwing_ = 0;
                pendCast_ = 0;
            }
        }
        if (pendSwing_ && (!moving || c.swimming || canLayer)) {   // a swing layers over swim (#328) or gait (#333)
            const bool blocked = oneSeq_ >= 0 && nowMs - oneStart_ < oneDur_ && onePrio_ >= kPrioAttack;
            if (!blocked) {
                int s = attackSeq(blob, c.weapon, c.swingOff);
                if (s >= 0) startOneShot(blob, s, kPrioAttack, nowMs, age(pendSwing_));
                pendSwing_ = 0;
            }
        }
        if (pendHit_ && (!moving || c.swimming)) {
            int s = reactSeq(blob, c.hitReact, c.weapon);
            if (s >= 0) startOneShot(blob, s, kPrioReact, nowMs, age(pendHit_));
            pendHit_ = 0;
        }
        if (pendEmote_ && c.emoteAnim && (!moving || c.swimming)) {
            int s = findSeqOne(blob, c.emoteAnim);
            if (s >= 0) startOneShot(blob, s, kPrioEmote, nowMs, age(pendEmote_));
            pendEmote_ = 0;
        }
    }
    // #328: the original layers the upper body over the swim - a shot / cast / swing plays on the
    // torso, arms and head while the body keeps swimming or treading water, moving or stationary.
    // The state pick below keeps the swim as the base sequence and puts the action in the upper
    // layer (AnimChoice::upperSeq); events are no longer consumed in water.
    lastSwing_ = c.swingMs;
    lastCastGo_ = c.castGoMs;
    lastHit_ = c.hitMs;
    lastEmote_ = c.emoteMs;
    wasAirborne_ = airborne;
    if (!airborne) { groundZ_ = c.pos[2]; haveGroundZ_ = true; }
    // A landing ends the moment the movement flags it was picked under change (stop,
    // start, turn, direction, walk mode): the real client re-picks then, it does not
    // let the landing play out over the new gait.
    if (oneSeq_ >= 0 && (nowMs - oneStart_ >= oneDur_ || (moving && oneCancelOnMove_ && !c.swimming) ||
                         (c.stunned && !feigning) ||   // #327: the feign fall is not cut by a stun flag
                         (oneIsLand_ && landFlags(c) != landFlags_))) {
        oneSeq_ = -1;
        oneIsLand_ = false;
    }

    // ---- 6.93: drawing / sheathing the weapons. The reach animation is the same both ways (89 for a weapon on the back, 90 for the
    // hip); the weapon changes place at the middle of it. No reach (moving, mounted, no such sequence, nothing to sheathe): at once.
    // Players draw/sheathe with combat (their sheath byte is not sent); a creature's weapons follow
    // its sheath state (creature_addon / SET_SHEATH): out only in melee or ranged sheath.
    const bool wantDrawn = c.look ? c.inCombat : c.sheath != 0;
    if (!drawInit_) { drawInit_ = true; drawn_ = want_ = wantDrawn; shownSheath_ = c.sheath; }
    if (wantDrawn != want_) {
        want_ = wantDrawn;
        drawSwapAt_ = 0;
        int s = -1;
        const bool main = c.equip[W3D_EQ_MAINHAND] != 0, off = c.equip[W3D_EQ_OFFHAND] != 0, rng = c.equip[W3D_EQ_RANGED] != 0;
        // In the real client the sheathe reach plays on the arm bones only; here it is a full-body one-shot, so
        // it must never cover the ranged Load/Hold cycle (the hip reach read as a bag swap instead of the
        // quiver reach). While a ranged weapon is out the swap is instant.
        if (!c.dead && !moving && !riding && !c.swimming && (main || off || rng) &&
            !c.aiming && c.rangedStance == CastLook::Spell) {
            const bool back = (main && c.equipInv[W3D_EQ_MAINHAND] == 17) || (!main && !off);
            s = back ? findSeq(blob, {W3D_ANIM_SHEATHE, W3D_ANIM_HIP_SHEATHE}) : findSeq(blob, {W3D_ANIM_HIP_SHEATHE, W3D_ANIM_SHEATHE});
        }
        // An explicit action started this frame must not be replaced by the cosmetic reach.
        if (oneSeq_ >= 0 && onePrio_ == kPrioCast && nowMs - oneStart_ < oneDur_) s = -1;
        if (s >= 0) {
            startOneShot(blob, s, kPrioTransition, nowMs);
            if (oneSeq_ == s) { oneCancelOnMove_ = true; drawSwapAt_ = oneStart_ + oneDur_ * 2 / 5; }
        }
        if (!drawSwapAt_) drawn_ = want_;
    }
    if (drawSwapAt_ && ((int32_t)(nowMs - drawSwapAt_) >= 0 || oneSeq_ < 0 || c.dead)) { drawn_ = want_; drawSwapAt_ = 0; }
    if (drawn_ == want_) shownSheath_ = c.sheath;   // the swap point passed (or no reach): show the new sheath

    // ---- the state
    // #333: a cast release / swing in progress while the unit moves (or is airborne) layers over
    // the locomotion below instead of replacing it; standing still it plays full-body as before.
    const bool overlaying = oneSeq_ >= 0 && (onePrio_ == kPrioCast || onePrio_ == kPrioAttack) &&
                            canLayer && !feigning && (moving || airborne);
    int s = -1;
    if (c.dead) {
        s = findSeq(blob, {W3D_ANIM_DEATH});
        a.loop = false;
        if (s < 0) { s = findSeq(blob, {W3D_ANIM_DEAD, W3D_ANIM_STAND}); a.loop = true; }
    } else if (riding) {
        s = findSeq(blob, {W3D_ANIM_MOUNT, W3D_ANIM_SIT_GROUND, W3D_ANIM_STAND});
    } else if (c.flying) {   // a taxi mount in the air
        s = findSeq(blob, {W3D_ANIM_FLY, W3D_ANIM_RUN, W3D_ANIM_WALK, W3D_ANIM_STAND});
    } else if (c.swimming) {
        // #328: the swim is always the base; the action layers over it (below).
        s = moving ? moveSeq(blob, c, &a.rate)
                   : findSeq(blob, {W3D_ANIM_SWIM_IDLE, W3D_ANIM_SWIM, W3D_ANIM_STAND});
    } else if (feigning) {   // #327: fall (Death, the entry one-shot), then lie (Dead) - over combat, bow stance, all of it
        const W3dAnimSeq* os = oneSeq_ >= 0 ? seqAt(blob, oneSeq_) : nullptr;
        if (os && (os->animId & ~W3D_ANIM_VARIANT) == W3D_ANIM_DEATH) {
            s = oneSeq_;
            a.loop = false;
            a.rate = oneRate_;
        } else {
            s = findSeq(blob, {W3D_ANIM_DEAD, W3D_ANIM_DEATH, W3D_ANIM_STAND});
            if (const W3dAnimSeq* sq = seqAt(blob, s))
                if ((sq->animId & ~W3D_ANIM_VARIANT) == W3D_ANIM_DEATH) a.loop = false;   // no Dead pose: stay at the fall's end
        }
    } else if (c.stunned) {
        s = findSeq(blob, {W3D_ANIM_STUN, W3D_ANIM_STAND});
    } else if (oneSeq_ >= 0 && !overlaying) {
        s = oneSeq_;
        a.loop = false;
        a.rate = oneRate_;   // a running landing plays fitted to the ground speed
    } else if (airborne) {
        // When Fall takes over (real 1.12, traced): after a jump launch, once the unit has
        // dropped 0.111 yd below its launch height (pos[2] is the true height while airborne:
        // the grounding snap skips jumping/falling units) - so a normal jump stays in Jump
        // almost to touchdown and only a jump off a drop becomes a fall. After a step-off,
        // the gait holds for about 500 ms first, then Fall. Labelled approximation: a jump
        // still airborne after 3 s latches Fall anyway, in case the height never updates
        // (a stale extrapolated position would otherwise clamp Jump's last pose forever).
        if (!fallLatched_) {
            if (jumpStarted_)
                fallLatched_ = ((c.moveFlags & kFallingFar) && c.pos[2] < launchZ_ - 0.111f) ||
                               nowMs - airborneStartMs_ >= 3000;
            else
                fallLatched_ = nowMs - airborneStartMs_ >= 500;
        }
        if (fallLatched_) {
            s = findSeq(blob, {W3D_ANIM_FALL, W3D_ANIM_JUMP});   // Fall is never speed-fitted: rate stays 1
        } else if (jumpStarted_) {
            s = findSeq(blob, {W3D_ANIM_JUMP, W3D_ANIM_FALL});
            if (jumpLoop_ >= 0 && (uint32_t)jumpLoop_ < w3d_creature(blob)->seqCount) {   // (the take-off's pick)
                const W3dAnimSeq* js = seqAt(blob, jumpLoop_);
                if (js && (js->animId & ~W3D_ANIM_VARIANT) == W3D_ANIM_JUMP) s = jumpLoop_;
            }
            if (const W3dAnimSeq* js = seqAt(blob, s))   // Jump is speed-fitted; a Fall fallback is not
                if ((js->animId & ~W3D_ANIM_VARIANT) == W3D_ANIM_JUMP) a.rate = moveRate(blob, s, c.speed, c.scale);
        } else {
            s = moving ? moveSeq(blob, c, &a.rate) : idleSeq(blob, c);   // step-off: the gait holds until Fall latches
        }
        if (s < 0) s = moving ? moveSeq(blob, c, &a.rate) : idleSeq(blob, c);
        // #189: Jump is an arc, not a loop - clamp at its end mid-air instead of repeating its
        // root translation (each repeat snapped the seat, and rider, back). Fall loops.
        if (const W3dAnimSeq* asq = seqAt(blob, s))
            if ((asq->animId & ~W3D_ANIM_VARIANT) == W3D_ANIM_JUMP) a.loop = false;
    } else if (moving) {
        s = moveSeq(blob, c, &a.rate);
    } else {
        s = idleSeq(blob, c);
    }
    // Ranged cycle: Load plays once at natural speed (the real client never speed-fits it to the cast; a
    // short Auto Shot wind-up simply interrupts it with Attack), then Hold loops at full draw until the
    // Attack ends the cycle and the next Load is re-picked. A model without Load/Hold falls back to
    // AttackBow clamped at its drawn point, never looping back to an undrawn arm.
    // The draw sound sounds ONCE per activation, immediately: when the bow stance starts being aimed
    // (Auto Shot switched on; the stance then persists between shots, so later loads stay silent) and
    // once per non-auto-repeat ranged cast (Aimed Shot, via aimCastMs, even mid-stance). Instant shots
    // never aim, so they never sound it. No waiting for the Load midpoint.
    if (c.rangedStance != CastLook::Bow) bowStanceSounded_ = false;
    if (!c.dead && c.rangedStance == CastLook::Bow &&
        ((c.aiming && !bowStanceSounded_) || (c.aimCastMs && c.aimCastMs != lastAimCastMs_))) {
        a.bowPull = true;
        bowStanceSounded_ = true;
        if (c.aimCastMs) lastAimCastMs_ = c.aimCastMs;
    }
    // #328: in water the action is the upper layer over the swim base: a one-shot (shot loose,
    // swing, cast release, reaction, emote) first, else the ranged cycle / casting pose / ready
    // stance / stun the idle pick would name on land. No stance and no cast: no layer, plain swim.
    int upper = -1;
    bool upperLoop = true;
    if (c.swimming && !c.dead && !riding) {
        if (oneSeq_ >= 0) { upper = oneSeq_; upperLoop = false; }
        else if (c.stunned) upper = findSeq(blob, {W3D_ANIM_STUN});
        else if (c.rangedStance != CastLook::Spell || c.casting || c.inCombat) {
            CreatureSeen u = c;
            u.standState = 0; u.loopAnim = 0; u.looting = false; u.swimming = false;
            upper = idleSeq(blob, u);
            if (const W3dAnimSeq* us = seqAt(blob, upper))
                if (us->animId == W3D_ANIM_STAND || us->animId == W3D_ANIM_SWIM_IDLE) upper = -1;
        }
    }
    const bool layered = upper >= 0;
    int& cyc = layered ? upper : s;   // the ranged cycle runs on the layer in water, the base on land
    bool& cycLoop = layered ? upperLoop : a.loop;
    const int cycPrev = layered ? upperSeq_ : seq_;
    const bool rangedCycle = (c.rangedStance == CastLook::Bow || c.rangedStance == CastLook::Rifle ||
                              c.rangedStance == CastLook::Thrown) &&
                             oneSeq_ < 0 && (!moving || c.swimming) && !riding && cyc >= 0 && seqAt(blob, cyc);
    bool aimClamp = false;
    float aimClampMs = 0;
    if ((moving && !c.swimming) || c.rangedStance == CastLook::Spell) aimLoaded_ = false;
    if (rangedCycle) {
        const uint16_t holdId = c.rangedStance == CastLook::Bow ? W3D_ANIM_HOLD_BOW
                                : c.rangedStance == CastLook::Rifle ? W3D_ANIM_HOLD_RIFLE : W3D_ANIM_HOLD_THROWN;
        if (aimLoaded_) {   // idleSeq names Load first; this cycle already loaded, so stay at full draw
            const int hold = shotSeq(blob, {holdId});
            if (hold >= 0) cyc = hold;
        }
        const uint16_t id = seqAt(blob, cyc)->animId;
        const bool load = id == W3D_ANIM_LOAD_BOW || id == W3D_ANIM_LOAD_RIFLE || id == W3D_ANIM_LOAD_THROWN;
        if (load && cyc != cycPrev) aimLoadStartMs_ = nowMs;
        if (load && cyc == cycPrev && (float)(nowMs - aimLoadStartMs_) >= (float)seqAt(blob, cyc)->durationMs) {
            aimLoaded_ = true;
            const int hold = shotSeq(blob, {holdId});
            if (hold >= 0) cyc = hold;   // drawn: hold it (the clock resets on the sequence change below)
            else { aimClamp = true; aimClampMs = (float)seqAt(blob, cyc)->durationMs; }   // no Hold: stay at full draw
        }
        const uint16_t nowId = seqAt(blob, cyc)->animId;
        if (nowId == W3D_ANIM_LOAD_BOW || nowId == W3D_ANIM_LOAD_RIFLE || nowId == W3D_ANIM_LOAD_THROWN) cycLoop = false;
        if (nowId == W3D_ANIM_ATTACK_BOW || nowId == W3D_ANIM_ATTACK_RIFLE) { aimClamp = true; aimClampMs = (float)seqAt(blob, cyc)->durationMs * 0.6f; }
        if (aimClamp) cycLoop = false;
    }
    if (overlaying && s >= 0 && s != oneSeq_) {   // #333: the gait in seq, the cast / swing in the upper layer
        upper = oneSeq_;                          // (upper is the swim layer in water; canLayer excludes it)
        upperLoop = false;
    }
    a.seq = s;
    if (s != seq_) {
        // A unit first seen dead lies at the end of its death animation. A one-shot starting
        // in the upper layer must not restart the base clock (startOneShot clobbers seq_): the
        // swim (#328) / gait (#333) underneath is unchanged, so its clock simply advances. A
        // one-shot entered full-body from its layer (the unit stopped mid-cast, or left the
        // water standing) keeps its own clock, not the skip.
        if (seq_ == -4 && upper >= 0) timeMs_ += dt * a.rate;
        else timeMs_ = (c.dead && firstSeenDead_) ? 1e9f
                       : (oneSeq_ >= 0 && s == oneSeq_ ? (float)(nowMs - oneStart_) * oneRate_ : 0.0f);
        seq_ = s;
    } else {
        timeMs_ += dt * a.rate;
        if (a.loop && timeMs_ > 1e7f) timeMs_ = 0;   // keep float precision
    }
    if (aimClamp && !layered && timeMs_ > aimClampMs) timeMs_ = aimClampMs;
    // the upper layer's own clock: over the gait (#333) it is the one-shot's elapsed time, so
    // moving / stopping / entering the water mid-cast never restarts it; over the swim (#328)
    // a looping cycle / cast pose runs on its own clock below.
    if (overlaying && upper >= 0 && upper == oneSeq_) {
        upperTimeMs_ = (float)(nowMs - oneStart_) * oneRate_;
        upperSeq_ = upper;
    } else if (upper != upperSeq_) {
        upperTimeMs_ = (oneSeq_ >= 0 && upper == oneSeq_) ? (float)(nowMs - oneStart_) * oneRate_ : 0.0f;
        upperSeq_ = upper;
    } else if (upper >= 0) {
        upperTimeMs_ += dt * ((oneSeq_ >= 0 && upper == oneSeq_) ? oneRate_ : 1.0f);
        if (upperLoop && upperTimeMs_ > 1e7f) upperTimeMs_ = 0;
    }
    if (aimClamp && layered && upperTimeMs_ > aimClampMs) upperTimeMs_ = aimClampMs;
    a.upperSeq = upper;
    a.upperTimeMs = upperTimeMs_;
    a.upperLoop = upperLoop;
    if (const W3dAnimSeq* us = seqAt(blob, upper)) a.upperAnimId = us->animId;
    if (!c.dead) firstSeenDead_ = false;
    wasDead_ = c.dead;
    if (const W3dAnimSeq* sq = seqAt(blob, s)) a.animId = sq->animId;
    return a;
}

namespace {

// Issue #148: is the bow string drawn right now? HoldBow is full draw; LoadBow reaches it near its end (the
// reach/notch comes first, so the string model must not show drawn from the first frame); during the AttackBow
// release it is drawn until the release event, estimated at roughly the first two thirds. The splits are estimates to validate on
// device - the character animation, not this swap, carries the exact loose moment.
bool bowDrawn(const uint8_t* blob, const CreatureSeen& c, const AnimChoice& a, float timeMs) {
    // The bow cycle / shot may be the upper layer - over the swim in water (#328), over the
    // gait for an instant shot while moving (#333): judge that layer, on its own clock.
    const uint16_t animId = a.upperSeq >= 0 ? a.upperAnimId : a.animId;
    const int seqIdx = a.upperSeq >= 0 ? a.upperSeq : a.seq;
    if (a.upperSeq >= 0) timeMs = a.upperTimeMs;
    if (animId == W3D_ANIM_HOLD_BOW) return true;
    const W3dCreatureHeader* h = w3d_creature(blob);
    if (seqIdx < 0 || (uint32_t)seqIdx >= h->seqCount) return false;
    const W3dAnimSeq* seq = (const W3dAnimSeq*)(blob + h->offSeqs);
    const uint32_t dur = seq[seqIdx].durationMs;
    if (animId == W3D_ANIM_LOAD_BOW) return dur && timeMs >= (float)dur * 0.75f;
    if (c.aiming && c.rangedStance == CastLook::Bow) return true;   // AttackBow-clamp fallback: held drawn
    if (animId != W3D_ANIM_ATTACK_BOW && animId != W3D_ANIM_ATTACK_RIFLE) return false;
    return dur && timeMs < (float)dur * 0.65f;
}

// ------------------------------------------------------------------ worn items (stage 5.19)
// Where an item hangs on its bearer: attachment candidates in order (W3dAttachId); none = not drawn.
// Players sheathe their weapons out of combat (hip, back) and draw them in combat; a creature's follow
// its sheath state: melee sheath holds the melee weapons (ranged on the back), ranged sheath holds the
// ranged weapon (melee sheathed), unarmed sheathes everything. 'drawn' is the reach animation's swap
// point: before it a creature changing sheath still shows the old placement, as a player does.
// side: shoulders 0 = left, 1 = right. shooting: a bow / gun / throw is being fired (the ranged weapon is in hand).
int wornAttach(const CreatureSeen& c, int slot, int side, bool shooting, bool drawn, int out[3]) {
    const int inv = slot < W3D_EQ_SLOTS ? c.equipInv[slot] : 0;   // slot == W3D_EQ_SLOTS: the quiver / pouch (#148)
    const bool player = c.look != 0;
    const bool handsFree = player ? (drawn || c.wardrobePreview)   // 6.93: players' follow the reach animation, not the flag
                                  : c.sheath == 1;                 // creature melee weapons in hand only in melee sheath
    const bool rangedOut = shooting || (!player && c.sheath == 2);
    int n = 0;
    auto add = [&](int a) { out[n++] = a; };
    switch (slot) {
        case W3D_EQ_HEAD: add(W3D_ATT_HELM); break;
        case W3D_EQ_SHOULDERS: add(side ? W3D_ATT_RSHOULDER : W3D_ATT_LSHOULDER); break;
        case W3D_EQ_MAINHAND:
            if (shooting) break;
            if (handsFree) { add(W3D_ATT_RHAND); }
            // 6.92, as WoWee: a two-hander on the back (attachment 12, with an extra turn); a one-hander on the left hip (32);
            // the "sheath" points 26 / 27 carry no orientation of their own and stay as the last resort
            else if (inv == 17) { add(W3D_ATT_BACK); add(W3D_ATT_LARGE_LEFT); add(W3D_ATT_LARGE_RIGHT); }
            else { add(W3D_ATT_HIP_LEFT); add(W3D_ATT_HIP_RIGHT); add(W3D_ATT_SHEATH_MAIN); }
            break;
        case W3D_EQ_OFFHAND:
            if (inv == 14) {   // shield: its own sheath point (28), else the back
                if (handsFree) add(W3D_ATT_SHIELD);
                else { add(W3D_ATT_SHEATH_SHIELD); add(W3D_ATT_BACK); }
            } else if (inv == 23) {   // held in off hand (book, orb): only in hand
                if (handsFree && !shooting) add(W3D_ATT_LHAND);
            } else if (!shooting) {
                if (handsFree) add(W3D_ATT_LHAND);
                else { add(W3D_ATT_HIP_RIGHT); add(W3D_ATT_HIP_LEFT); add(W3D_ATT_SHEATH_OFF); }
            }
            break;
        case W3D_EQ_RANGED:
            if (rangedOut) { add(inv == 15 ? W3D_ATT_LHAND : W3D_ATT_RHAND); }                 // bow / crossbow in the left hand
            else if (inv == 15 || (inv == 26 && !player)) { add(W3D_ATT_BACK); add(W3D_ATT_LARGE_RIGHT); add(W3D_ATT_LARGE_LEFT); }   // bows, guns on the back
            else if (inv == 26 || (c.wardrobePreview && inv == 25)) { add(W3D_ATT_BACK); add(W3D_ATT_LARGE_RIGHT); add(W3D_ATT_LARGE_LEFT); }
            break;
        case W3D_EQ_SLOTS:   // issue #148: quiver on the back, ammo pouch on the hip. Attachment orientation is
                             // unverified against game data; fallbacks keep it visible if the first point is absent.
            if (c.quiverKind == 1) { add(W3D_ATT_BACK); add(W3D_ATT_LARGE_LEFT); add(W3D_ATT_LARGE_RIGHT); }
            else if (c.quiverKind == 2) { add(W3D_ATT_HIP_RIGHT); add(W3D_ATT_HIP_LEFT); add(W3D_ATT_BACK); }
            break;
        default: break;
    }
    return n;
}

bool findAttach(const uint8_t* blob, const int* ids, int n, CreatureInstance::Worn* w) {
    const W3dCreatureHeader* h = w3d_creature(blob);
    if (!h->attachCount || !h->offAttach) return false;
    const W3dAttach* at = (const W3dAttach*)(blob + h->offAttach);
    for (int i = 0; i < n; ++i)
        for (uint32_t k = 0; k < h->attachCount; ++k)
            if (at[k].id == ids[i] && at[k].bone >= 0 && (uint32_t)at[k].bone < h->boneCount) {
                w->bone = at[k].bone;
                w->pos[0] = at[k].pos[0]; w->pos[1] = at[k].pos[1]; w->pos[2] = at[k].pos[2];
                w->backFix = at[k].id == W3D_ATT_BACK;
                return true;
            }
    return false;
}

constexpr int kWornEq[6] = {W3D_EQ_HEAD, W3D_EQ_SHOULDERS, W3D_EQ_MAINHAND, W3D_EQ_OFFHAND, W3D_EQ_RANGED,
                            W3D_EQ_SLOTS};   // last: the quiver / ammo pouch (#148), not an equipment slot

void releaseWorn(UnitWorn& w) {
    for (Model*& m : w.model) if (m) { streamerReleaseItemModel(m); m = nullptr; }
    if (w.item) streamerReleaseItem(w.item);
    w = UnitWorn();
}

// Models of the item in 'slot' of a unit: acquired once its ITEM entry is in. Helmets are per race / sex.
void updateWorn(UnitWorn& w, const CreatureSeen& c, int slot) {
    const uint32_t want = slot < W3D_EQ_SLOTS ? c.equip[slot] : c.quiverDisp;   // #148
    if (w.disp != want) {
        releaseWorn(w);
        w.disp = want;
        w.item = want ? streamerAcquireItem(want) : nullptr;
    }
    if (!w.item || w.resolved || w.item->state != AssetState::Ready) return;
    w.resolved = true;
    if (!w.item->ok) return;
    const W3dItemDisplay& d = w.item->d;
    uint32_t id[2] = {0, 0};
    if (slot == W3D_EQ_HEAD) {
        if (c.lookParts.race >= 1 && c.lookParts.race <= 8) id[0] = d.helm[(c.lookParts.race - 1) * 2 + (c.lookParts.sex & 1)];
    } else if (slot == W3D_EQ_SHOULDERS) {
        id[0] = d.model[0] ? d.model[0] : d.model[1];
        id[1] = d.model[1] ? d.model[1] : d.model[0];
    } else if (slot == W3D_EQ_RANGED) {
        id[0] = d.model[0];
        id[1] = d.model[1];   // #148: the drawn pose, swapped in while the string is pulled (0 = none baked)
    } else {
        id[0] = d.model[0];
    }
    for (int i = 0; i < 2; ++i) w.model[i] = id[i] ? streamerAcquireItemModel(id[i]) : nullptr;
}

}  // namespace

// ------------------------------------------------------------------ CreatureView
bool CreatureView::seatPosition(const uint8_t* blob, int seq, float timeMs, bool loop, const float pos[3], float yaw,
                                float scale, float out[3], float rot[9]) {
    const W3dCreatureHeader* h = w3d_creature(blob);
    if (h->seatBone < 0 || (uint32_t)h->seatBone >= h->boneCount) return false;
    static std::vector<W3dMat34> pose;
    if (pose.size() < h->boneCount) pose.resize(h->boneCount);
    w3d_anim_pose(blob, seq, timeMs, loop ? 1 : 0, pose.data());
    const float* M = pose[h->seatBone].m;
    float p[3];
    for (int r = 0; r < 3; ++r) p[r] = (M[r * 4] * h->seat[0] + M[r * 4 + 1] * h->seat[1] + M[r * 4 + 2] * h->seat[2] + M[r * 4 + 3]) * scale;
    const float cy = cosf(yaw), sy = sinf(yaw);
    out[0] = pos[0] + p[0] * cy - p[1] * sy;
    out[1] = pos[1] + p[0] * sy + p[1] * cy;
    out[2] = pos[2] + p[2];
    if (rot) {
        // #189: the rider inherits the seat bone's rotation (columns normalised: the bone
        // matrix carries scale, the rider keeps its own), under the unit yaw. Without this the
        // seat point rolls/pitches with the gallop and jump while the rider stays upright,
        // translating across the saddle - the reported sway along the mount's side.
        float n[3];
        for (int c = 0; c < 3; ++c) {
            n[c] = sqrtf(M[c] * M[c] + M[4 + c] * M[4 + c] + M[8 + c] * M[8 + c]);
            if (n[c] < 1e-6f) n[c] = 1.0f;
        }
        float b[9];
        for (int r = 0; r < 3; ++r)
            for (int c = 0; c < 3; ++c) b[r * 3 + c] = M[r * 4 + c] / n[c];
        for (int c = 0; c < 3; ++c) {
            rot[c]     = cy * b[c] - sy * b[3 + c];
            rot[3 + c] = sy * b[c] + cy * b[3 + c];
            rot[6 + c] = b[6 + c];
        }
    }
    return true;
}

void CreatureView::noteModel(const uint8_t* blob, uint32_t displayId) {
    if (noted_.size() >= 512 || !noted_.insert(blob).second) return;
    const W3dCreatureHeader* h = w3d_creature(blob);
    char buf[200];
    const unsigned long disp = displayId, seqs = h->seqCount, bones = h->boneCount;
    const int stand = w3d_find_seq(blob, W3D_ANIM_STAND);
    if (h->seqCount == 0)
        snprintf(buf, sizeof buf, "ANIM MODEL display %lu: no animation sequences (%lu bones) - it stands in its bind pose", disp, bones);
    else if (stand < 0)
        snprintf(buf, sizeof buf, "ANIM MODEL display %lu: no Stand sequence (%lu sequences, %lu bones)", disp, seqs, bones);
    else if (!w3d_seq_animated(blob, stand)) {
        const W3dAnimSeq* sq = seqAt(blob, stand);
        snprintf(buf, sizeof buf, "ANIM MODEL display %lu: Stand is a still pose (%lu frames, %lu ms; %lu sequences, %lu bones) - it will not move",
                 disp, sq ? (unsigned long)sq->frames : 0ul, sq ? (unsigned long)sq->durationMs : 0ul, seqs, bones);
    } else {
        // 6.43: sequences that would show the bind pose (skipped by findSeq: the unit plays Stand instead)
        int o = snprintf(buf, sizeof buf, "ANIM MODEL display %lu: sequences without keys (bind pose, Stand played instead):", disp);
        int found = 0;
        const W3dAnimSeq* sq = (const W3dAnimSeq*)(blob + h->offSeqs);
        for (uint32_t i = 0; i < h->seqCount && o < (int)sizeof buf - 24; ++i)
            if (w3d_seq_broken(blob, (int)i)) {
                o += snprintf(buf + o, sizeof buf - o, " %u (%lu of %lu bones)", (unsigned)sq[i].animId,
                              (unsigned long)w3d_seq_posed_bones(blob, (int)i), (unsigned long)w3d_seq_posed_bones(blob, stand));
                ++found;
            }
        if (!found) return;
    }
    if (diag_.size() < 64) diag_.push_back(buf);
}

// 6.36: a unit that stands still and is shown with something other than its Stand loop (stunned, a stand state, a looping emote,
// a cast, moving flags without speed): one line per model, so a frozen unit can be told from a still model
void CreatureView::noteUnit(const CreatureSeen& c) {
    if (c.isGo || c.dead || c.look || c.speed > 0.1f) return;
    const bool odd = c.stunned || c.standState || c.loopAnim || c.casting || c.inCombat;
    if (!odd || notedDisplays_.size() >= 48 || !notedDisplays_.insert(c.displayId).second) return;
    char buf[200];
    snprintf(buf, sizeof buf, "ANIM UNIT display %lu: idle is not Stand - stunned %d, stand state %d, looping emote %d, casting %d, in combat %d, move flags 0x%lX",
             (unsigned long)c.displayId, (int)c.stunned, (int)c.standState, (int)c.loopAnim, (int)c.casting, (int)c.inCombat,
             (unsigned long)c.moveFlags);
    if (diag_.size() < 64) diag_.push_back(buf);
}

// 6.43c: the first time a display is drawn, what it plays: the animation, its frames and how many bones it poses against Stand (a model in its
// bind pose - the wind riders' T-pose - shows "poses 0 of N" or "seq -1")
void CreatureView::notePlay(const CreatureSeen& c, const uint8_t* blob, const AnimChoice& a, bool riding) {
    if (notedPlay_.size() >= 400 || !notedPlay_.insert(c.displayId | (c.isGo ? 0x80000000u : 0u)).second) return;
    const W3dCreatureHeader* h = w3d_creature(blob);
    const W3dAnimSeq* sq = seqAt(blob, a.seq);
    const int stand = w3d_find_seq(blob, W3D_ANIM_STAND);
    char buf[240];
    snprintf(buf, sizeof buf, "ANIM PLAY %s display %lu: anim %d (seq %d of %lu, %lu frames, %lu ms, poses %lu of %lu bones; Stand %s, poses %lu) "
             "stand state %d, flying %d, riding %d, move flags 0x%lX",
             c.isGo ? "object" : "unit", (unsigned long)c.displayId, sq ? (int)sq->animId : -1, a.seq, (unsigned long)h->seqCount,
             sq ? (unsigned long)sq->frames : 0ul, sq ? (unsigned long)sq->durationMs : 0ul, (unsigned long)w3d_seq_posed_bones(blob, a.seq),
             (unsigned long)h->boneCount, stand < 0 ? "missing" : w3d_seq_animated(blob, stand) ? "moves" : "still",
             (unsigned long)w3d_seq_posed_bones(blob, stand), (int)c.standState, (int)c.flying, (int)riding, (unsigned long)c.moveFlags);
    if (diag_.size() < 400) diag_.push_back(buf);
}

// Huge stationary units (Ancient Protectors and their kin): one line per (display, sequence) with
// everything that decides where the model stands - the sequence playing, its root bone's translation
// range over the whole sequence (an offset root is what sinks / decentres a model at a standstill:
// grounding only ever overwrites Z), how far grounding moved it from the server's Z, and how many
// bones ignore part of their parent. Gated to height > 4 yd at speed <= 0.1 and logged once per
// (display, seq), so the cost is a few flops for stationary units and nothing after the first line.
// #189: one line per (mount display, sequence) with everything that decides where the rider sits:
// the seat bone and its bind offset, and how far the seat point travels over the whole sequence
// (fore/aft, side-to-side, up/down, in yards at draw scale). A seat that travels far sideways in
// Run, or sits far back in Jump/Fall versus Run, is the sway / jump-back offset measured, not guessed.
void CreatureView::noteMountSeat(const CreatureSeen& c, const uint8_t* mountBlob, const AnimChoice& ma, float scale) {
    if (ma.seq < 0 || notedMountSeat_.size() >= 128 ||
        !notedMountSeat_.insert(((uint64_t)c.mountDisplay << 32) | (uint32_t)ma.seq).second)
        return;
    const W3dCreatureHeader* h = w3d_creature(mountBlob);
    const W3dAnimSeq* sq = seqAt(mountBlob, ma.seq);
    float lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0};
    bool have = false;
    if (sq && sq->durationMs) {
        const float pos[3] = {0, 0, 0};
        for (int k = 0; k <= 16; ++k) {
            float seat[3];
            if (!seatPosition(mountBlob, ma.seq, (float)sq->durationMs * (float)k / 16.0f, true, pos, 0.0f, scale, seat)) break;
            for (int j = 0; j < 3; ++j) {
                if (!have || seat[j] < lo[j]) lo[j] = seat[j];
                if (!have || seat[j] > hi[j]) hi[j] = seat[j];
            }
            have = true;
        }
    }
    char buf[320];
    snprintf(buf, sizeof buf,
             "MOUNT SEAT mount display %lu rider display %lu: anim %d seq %d dur %lu ms seatBone %d seat (%.2f,%.2f,%.2f) "
             "seat travel fore/aft %.2f side %.2f up/down %.2f yd, seat x %.2f..%.2f y %.2f..%.2f z %.2f..%.2f",
             (unsigned long)c.mountDisplay, (unsigned long)c.displayId, sq ? (int)sq->animId : -1, ma.seq,
             sq ? (unsigned long)sq->durationMs : 0ul, (int)h->seatBone, h->seat[0], h->seat[1], h->seat[2],
             have ? hi[0] - lo[0] : 0.0f, have ? hi[1] - lo[1] : 0.0f, have ? hi[2] - lo[2] : 0.0f,
             lo[0], hi[0], lo[1], hi[1], lo[2], hi[2]);
    if (diag_.size() < 400) diag_.push_back(buf);
}

void CreatureView::noteIdleLarge(const CreatureSeen& c, const uint8_t* blob, const AnimChoice& a, const W3dDisplay& disp) {
    if (c.isGo || c.dead || c.speed > 0.1f || a.seq < 0) return;
    const W3dCreatureHeader* h = w3d_creature(blob);
    const float scale = w3d_unit_draw_scale(c.scale, &disp);
    const float height = (h->bmax[2] - h->bmin[2]) * scale;
    if (!(height > 4.0f) || notedIdleLarge_.size() >= 128 ||
        !notedIdleLarge_.insert(((uint64_t)c.displayId << 32) | (uint32_t)a.seq).second)
        return;
    const W3dAnimSeq* sq = seqAt(blob, a.seq);
    const W3dBone* bones = (const W3dBone*)(blob + h->offBones);
    int root = 0;   // the first parentless bone (bone 0 in practice)
    unsigned ignoreParent = 0, ignoreTrans = 0;
    for (uint32_t b = 0; b < h->boneCount; ++b) {
        if (bones[b].parent < 0) { root = (int)b; break; }
    }
    for (uint32_t b = 0; b < h->boneCount; ++b) {
        if (bones[b].flags & 0x7) ++ignoreParent;
        if (bones[b].flags & 0x1) ++ignoreTrans;
    }
    float tmin[3] = {0, 0, 0}, tmax[3] = {0, 0, 0};
    if (sq && (uint32_t)root < h->boneCount) {
        const uint32_t chan = ((const uint32_t*)(blob + sq->offChannels))[root * 3 + 1];
        if (chan != W3D_CHAN_NONE) {
            const int16_t* keys = (const int16_t*)(blob + h->offKeys) + (chan & ~W3D_CHAN_ANIM);
            const uint32_t n = (chan & W3D_CHAN_ANIM) ? sq->frames : 1;
            for (uint32_t k = 0; k < n; ++k)
                for (int j = 0; j < 3; ++j) {
                    const float v = keys[k * 3 + j] * h->transScale;
                    if (!k || v < tmin[j]) tmin[j] = v;
                    if (!k || v > tmax[j]) tmax[j] = v;
                }
        }
    }
    char buf[384];
    snprintf(buf, sizeof buf,
             "IDLE LARGE display %lu: anim %d seq %d dur %lu ms scale %.2f height %.2f yd serverZ %.2f snapDelta %+.2f "
             "still %d pathActive %d speed %.2f root bone %d trans min (%.2f,%.2f,%.2f) max (%.2f,%.2f,%.2f) "
             "ignoreParent %u/%lu bones (translation %u)",
             (unsigned long)c.displayId, sq ? (int)sq->animId : -1, a.seq, sq ? (unsigned long)sq->durationMs : 0ul, scale,
             height, c.serverZ, c.snapDelta, (int)c.still, (int)c.pathActive, c.speed, root, tmin[0], tmin[1], tmin[2],
             tmax[0], tmax[1], tmax[2], ignoreParent, (unsigned long)h->boneCount, ignoreTrans);
    if (diag_.size() < 400) diag_.push_back(buf);
}

bool CreatureView::describeUnit(uint64_t guid, char* buf, size_t n) const {
    auto it = units_.find(guid);
    if (it == units_.end() || !it->second.lastBlob || !it->second.drawn) return false;
    const Unit& u = it->second;
    const W3dCreatureHeader* h = w3d_creature(u.lastBlob);
    const W3dAnimSeq* sq = seqAt(u.lastBlob, u.last.seq);
    const int stand = w3d_find_seq(u.lastBlob, W3D_ANIM_STAND);
    snprintf(buf, n, "display %lu: anim %d (seq %d of %lu, %lu frames, poses %lu of %lu bones; Stand poses %lu)%s", (unsigned long)u.displayId,
             sq ? (int)sq->animId : -1, u.last.seq, (unsigned long)h->seqCount, sq ? (unsigned long)sq->frames : 0ul,
             (unsigned long)w3d_seq_posed_bones(u.lastBlob, u.last.seq), (unsigned long)h->boneCount,
             (unsigned long)w3d_seq_posed_bones(u.lastBlob, stand), u.mount ? " (mounted)" : "");
    return true;
}

uint32_t CreatureView::retryPause(uint8_t& fails) {
    if (fails < 4) ++fails;
    return 1000u << (fails - 1);
}

// The replacement display for a changed armour state could not be built: the old display stays, but the state is no
// longer recorded as shown, so it is built again after a pause (1, 2, 4, 8 s, then every 8 s) - not on every frame.
void CreatureView::equipRetryLater(Unit& u, uint64_t failedKey, uint32_t nowMs) {
    u.eqKey = failedKey ^ 1ull;   // (any value that is not the wanted state)
    u.eqFailedKey = failedKey;
    u.eqRetryMs = nowMs + retryPause(u.eqFails);
}

void CreatureView::update(const std::vector<CreatureSeen>& seen, uint32_t nowMs, std::vector<CreatureInstance>& out) {
    out.clear();
    ++frame_;
    ready_ = 0;
    for (const CreatureSeen& c : seen) units_[c.guid].frame = frame_;
    // the ones drawn a moment ago that are no longer listed: drawn on where they were, fading
    static std::vector<CreatureSeen> leaving;
    leaving.clear();
    for (auto& [guid, u] : units_) {
        if (u.frame == frame_) continue;
        const uint32_t gone = nowMs - u.lastSeenMs;
        if (!fadeOut || u.shownFade <= 0.0f || u.listed.vanishAtOnce || gone >= kFadeOutMs) { u.shownFade = 0; continue; }
        CreatureSeen c = u.listed;
        c.leaving = true;
        c.speed = 0;
        c.moveFlags = 0;
        c.farFade = u.shownFade * (1.0f - (float)gone / (float)kFadeOutMs);
        leaving.push_back(c);
    }
    for (size_t n = 0; n < seen.size() + leaving.size(); ++n) {
        const CreatureSeen& c = n < seen.size() ? seen[n] : leaving[n - seen.size()];
        Unit& u = units_[c.guid];
        u.frame = frame_;
        if (!c.leaving) {
            // back while it was still fading out: it fades in again from about where it had got to
            const uint32_t gone = u.lastSeenMs ? nowMs - u.lastSeenMs : 0;
            if (fadeOut && u.shownMs && u.shownFade > 0.0f && gone > 100 && gone < kFadeOutMs) {
                const uint32_t had = (uint32_t)(u.shownFade * (1.0f - (float)gone / (float)kFadeOutMs) * (float)kFadeMs);
                u.shownMs = std::max(1u, nowMs - had);
            }
            u.lastSeenMs = nowMs ? nowMs : 1;
            u.listed = c;
        }
        u.drawn = false;
        // A display that broke while loading stayed broken for as long as the unit was listed. Others leave and come
        // back; our own character is always listed, so one failure on arrival hid it until the next login.
        if (u.disp && u.disp->broken()) {
            if (!u.loadRetryMs) {
                u.loadRetryMs = std::max(1u, nowMs + retryPause(u.loadFails));
                perf::event("model of unit %llx (display %u%s) failed to load (try %u): asked for again later", (unsigned long long)c.guid,
                            (unsigned)c.displayId, c.look ? ", player" : "", (unsigned)u.loadFails);
            } else if ((int32_t)(nowMs - u.loadRetryMs) >= 0) {
                streamerReleaseDisplay(u.disp);
                u.disp = nullptr;   // (fresh, below)
                u.loadRetryMs = 0;
            }
        } else {
            u.loadRetryMs = 0;
            if (u.disp && u.disp->ready()) u.loadFails = 0;
        }
        const bool fresh = !u.disp && !u.missing;
        const uint64_t eqKey = c.look ? w3d_equip_key(c.equip) : 0;
        if (u.displayId != c.displayId || u.look != c.look || fresh) {   // new, morph, new look
            if (u.disp) streamerReleaseDisplay(u.disp);
            if (u.next) streamerReleaseDisplay(u.next);
            u.next = nullptr;
            u.displayId = c.displayId;
            u.look = c.look;
            u.eqKey = eqKey;
            if (c.look) {   // a player in its own shape; no race model in the pack -> its creature display
                u.disp = streamerAcquirePlayerDisplay(c.lookParts, c.equip);
                if (!u.disp && c.displayId) u.disp = streamerAcquireDisplay(c.displayId);
            } else {
                u.disp = c.displayId ? streamerAcquireDisplay(c.displayId) : nullptr;
            }
            u.missing = !u.disp;
            u.anim.reset();
            u.anim.seedRoll((uint32_t)(c.guid ^ (c.guid >> 32)) * 2654435761u ^ nowMs);   // (each unit its own dice)
            u.shownMs = 0;   // (6.12: a new or changed display fades in again)
        } else if (c.look && u.eqKey != eqKey && !(eqKey == u.eqFailedKey && u.eqFails && nowMs < u.eqRetryMs)) {
            // armour changed (or its item info arrived): build the new display while the old one is still drawn
            if (u.next) streamerReleaseDisplay(u.next);
            u.eqKey = eqKey;
            u.next = streamerAcquirePlayerDisplay(c.lookParts, c.equip);
            if (!u.next && !u.disp) u.missing = true;
            else if (!u.next) equipRetryLater(u, eqKey, nowMs);   // (the old display must not stay for good: wide boots after they are off)
        }
        if (u.next && (u.next->ready() || u.next->failed || !u.disp || !u.disp->ready())) {
            if (u.next->failed && u.disp) {   // keep the old one for now, and try the new armour again after a pause
                streamerReleaseDisplay(u.next);
                equipRetryLater(u, eqKey, nowMs);
            } else {
                if (u.disp) streamerReleaseDisplay(u.disp);
                u.disp = u.next;
                u.eqFails = 0;
            }
            u.next = nullptr;
            u.missing = !u.disp;
        }
        if (u.mountDisplay != c.mountDisplay) {   // mounting / dismounting
            if (u.mount) streamerReleaseDisplay(u.mount);
            u.mount = c.mountDisplay ? streamerAcquireDisplay(c.mountDisplay) : nullptr;
            u.mountDisplay = c.mountDisplay;
            u.mountAnim.reset();
        }
        if (!u.disp || !u.disp->ready()) continue;
        const uint8_t* blob = u.disp->model->blob;
        if (!c.isGo && !c.leaving) { noteModel(blob, c.displayId); noteUnit(c); }
        if (!u.shownMs) u.shownMs = nowMs ? nowMs : 1;
        if (!c.isGo && u.disp->model->h) {   // 6.74: sizes, once per display - the three terms and the model's height (to see which one is off)
            static uint32_t said[80];
            static int nSaid = 0;
            bool seen = false;
            for (int k = 0; k < nSaid; ++k) seen = seen || said[k] == c.displayId;
            if (!seen && nSaid < 80) {
                said[nSaid++] = c.displayId;
                const W3dCreatureHeader* hh = u.disp->model->h;
                const float ds = u.disp->d.scale > 0.01f ? u.disp->d.scale : 1.0f, s = w3d_unit_draw_scale(c.scale, &u.disp->d);
                perf::event("size: display %u: unit scale %.2f, display+model %.2f (model %.3f) -> drawn at %.2f; model %.2f x %.2f x %.2f yd -> height %.2f yd",
                            (unsigned)c.displayId, c.scale, ds, u.disp->d.modelScaleMilli / 1000.0f, s, hh->bmax[0] - hh->bmin[0],
                            hh->bmax[1] - hh->bmin[1], hh->bmax[2] - hh->bmin[2], (hh->bmax[2] - hh->bmin[2]) * s);
            }
        }
        CreatureInstance ci;
        ci.disp = u.disp;
        {   // stage 6.12: appearing (kFadeMs from the first frame drawn), and fading out at the far edge
            const uint32_t age = nowMs - u.shownMs;
            float f = fadeIn && age < kFadeMs ? (float)age / (float)kFadeMs : 1.0f;
            if (fadeIn || c.leaving) f = std::min(f, c.farFade);
            if (!c.leaving) u.shownFade = f;
            ci.fade = f >= 0.97f ? 1.0f : f;
            if (c.veiled) ci.fade = std::min(ci.fade, 0.4f);
            if (c.ghost) { ci.fade = std::min(ci.fade, 0.5f); ci.tint = 0x00FFC890u; }   // 6.62: R 0x90, G 0xC8, B 0xFF
        }
        ci.guid = c.guid;
        ci.pos[0] = c.pos[0]; ci.pos[1] = c.pos[1]; ci.pos[2] = c.pos[2];
        ci.yaw = c.yaw;
        ci.scale = c.scale;
        ci.tilted = c.tilted;
        if (c.tilted) for (int k = 0; k < 9; ++k) ci.rot[k] = c.rot[k];
        // riding: the mount moves (its own walk / run / jump), the unit sits in its seat
        bool riding = false;
        if (u.mount && u.mount->ready() && !c.dead) {
            const uint8_t* mb = u.mount->model->blob;
            AnimChoice ma = u.mountAnim.update(mb, mountSeen(c), false, nowMs);
            CreatureInstance mi = ci;
            mi.mountedPair = true;   // #189: seat was computed at this exact pose; render must not share/memoize it
            ci.mountedPair = true;
            mi.disp = u.mount;
            mi.guid = 0;
            mi.riderGuid = c.guid;
            mi.seq = ma.seq;
            mi.timeMs = u.mountAnim.timeMs();
            mi.loop = ma.loop;
            const float ms = w3d_unit_draw_scale(c.scale, &u.mount->d);
            float seat[3];
            float seatRot[9];
            if (seatPosition(mb, ma.seq, mi.timeMs, ma.loop, c.pos, c.yaw, ms, seat, seatRot)) {
                ci.pos[0] = seat[0]; ci.pos[1] = seat[1]; ci.pos[2] = seat[2];
                ci.tilted = true;   // #189: rider frame parented to the seat bone, as the real client
                for (int k = 0; k < 9; ++k) ci.rot[k] = seatRot[k];
                riding = true;
            }
            noteMountSeat(c, mb, ma, ms);
            out.push_back(mi);
        }
        AnimChoice a = u.anim.update(blob, c, riding, nowMs);
        if (a.bowPull && !c.dead && !c.leaving) {
            BowPull p;
            p.guid = c.guid;
            p.pos[0] = c.pos[0]; p.pos[1] = c.pos[1]; p.pos[2] = c.pos[2];
            bowPulls_.push_back(p);
        }
        if (!c.leaving) { notePlay(c, blob, a, riding); noteIdleLarge(c, blob, a, u.disp->d); }
        u.last = a;
        u.lastBlob = blob;
        ci.seq = a.seq;
        ci.timeMs = u.anim.timeMs();
        ci.loop = a.loop;
        ci.upperSeq = a.upperSeq;   // #328 swim layer / #333 gait layer
        ci.upperTimeMs = a.upperTimeMs;
        ci.upperLoop = a.upperLoop;
        ci.wornCount = 0;
        // item models: helmet, shoulders, weapons
        const bool shooting = c.equip[W3D_EQ_RANGED] && (c.rangedStance != CastLook::Spell ||
                                                         (c.castGoMs && nowMs - c.castGoMs < 1500 && c.castGoLook != CastLook::Spell));
        for (int k = 0; k < CreatureView::kWornSlots; ++k) {
            const int slot = kWornEq[k];
            UnitWorn& w = u.worn[k];
            updateWorn(w, c, slot);
            if (!w.resolved) continue;
            // Issue #148: the quiver / pouch shows only with a matching ranged weapon equipped (bow / crossbow
            // for a quiver, gun / crossbow for a pouch; inventory type 26 covers both, so either may show).
            if (slot == W3D_EQ_SLOTS) {
                const int rinv = c.equipInv[W3D_EQ_RANGED];
                const bool match = c.equip[W3D_EQ_RANGED] &&
                                   ((c.quiverKind == 1 && (rinv == 15 || rinv == 26)) ||
                                    (c.quiverKind == 2 && rinv == 26));
                if (!match) continue;
            }
            for (int side = 0; side < (slot == W3D_EQ_SHOULDERS ? 2 : 1); ++side) {
                // Issue #148: while the string is drawn, the ranged slot draws its drawn-pose model instead.
                Model* model = w.model[side];
                if (slot == W3D_EQ_RANGED && w.model[1] && w.model[1]->state == AssetState::Ready && w.model[1]->h &&
                    bowDrawn(blob, c, a, u.anim.timeMs()))
                    model = w.model[1];
                if (!model || model->state != AssetState::Ready || !model->h ||
                    ci.wornCount >= CreatureInstance::kMaxWorn) continue;
                int cand[4];
                CreatureSeen shown = c;
                if (!c.look) shown.sheath = u.anim.sheathShown();   // the old sheath until the reach swaps
                int n = wornAttach(shown, slot, side, shooting, u.anim.weaponsDrawn(), cand);
                CreatureInstance::Worn wi{};
                wi.model = model;
                if (n && findAttach(blob, cand, n, &wi)) {
                    if (slot == W3D_EQ_OFFHAND) wi.backFix = 0;   // a shield on the back keeps the bone's orientation (as WoWee)
                    ci.worn[ci.wornCount++] = wi;
                }
            }
        }
        out.push_back(ci);
        u.drawn = true;
        if (!c.leaving) ++ready_;
    }
    // #358: at most kGraceUnits are kept that way. Running through a city drops units all the time, and every
    // one held its model and textures for the whole grace, on top of the crowd that is drawn.
    static std::vector<uint32_t> dropped;   // how long ago each unlisted unit was last listed
    dropped.clear();
    for (const auto& [g, u] : units_) if (u.frame != frame_) dropped.push_back(nowMs - u.lastSeenMs);
    uint32_t graceMs = kGraceMs;
    if (dropped.size() > kGraceUnits) {
        std::nth_element(dropped.begin(), dropped.begin() + (kGraceUnits - 1), dropped.end());
        graceMs = std::min(graceMs, dropped[kGraceUnits - 1]);
    }
    size_t kept = 0;
    for (auto it = units_.begin(); it != units_.end();) {
        if (it->second.frame != frame_) it->second.drawn = false;
        // #325: keep a just-dropped unit's display for a grace period (see creature_view.hpp);
        // a unit back inside it is drawn again at once, with no reload and no second fade-in.
        if (it->second.frame != frame_ && (nowMs - it->second.lastSeenMs > graceMs || ++kept > kGraceUnits)) {
            if (it->second.disp) streamerReleaseDisplay(it->second.disp);
            if (it->second.next) streamerReleaseDisplay(it->second.next);
            if (it->second.mount) streamerReleaseDisplay(it->second.mount);
            for (UnitWorn& w : it->second.worn) releaseWorn(w);
            it = units_.erase(it);
        } else {
            ++it;
        }
    }
}

bool CreatureView::drawn(uint64_t guid) const {
    auto it = units_.find(guid);
    return it != units_.end() && it->second.drawn;
}

bool CreatureView::missing(uint64_t guid) const {
    auto it = units_.find(guid);
    // #325: only a unit the caller listed this frame - one kept through the display grace
    // is over the crowd limit, and those get no marker stand-in.
    return it != units_.end() && it->second.frame == frame_ && it->second.missing;
}

bool CreatureView::loading(uint64_t guid) const {
    auto it = units_.find(guid);
    return it != units_.end() && it->second.frame == frame_ && !it->second.drawn && !it->second.missing;
}

bool CreatureView::bounds(uint64_t guid, float bmin[3], float bmax[3]) const {
    auto it = units_.find(guid);
    if (it == units_.end() || !it->second.drawn || !it->second.disp || !it->second.disp->model || !it->second.disp->model->h) return false;
    const W3dCreatureHeader* h = it->second.disp->model->h;
    const float k = it->second.disp->d.scale > 0.01f ? it->second.disp->d.scale : 1.0f;
    for (int i = 0; i < 3; ++i) { bmin[i] = h->bmin[i] * k; bmax[i] = h->bmax[i] * k; }
    return true;
}

void CreatureView::clear() {
    for (auto& [g, u] : units_) {
        if (u.disp) streamerReleaseDisplay(u.disp);
        if (u.next) streamerReleaseDisplay(u.next);
        if (u.mount) streamerReleaseDisplay(u.mount);
        for (UnitWorn& w : u.worn) releaseWorn(w);
    }
    units_.clear();
    bowPulls_.clear();
    ready_ = 0;
}
