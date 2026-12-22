// offline_companion_emotes.cpp — companions react with emotes, contextually:
// they mirror the player's sit / kneel / dance / wave / bow / salute / sleep, cheer when the
// player levels up, cry after a battle a fellow companion died in, and roar occasionally
// after battle. One-shot animations go out as SimEvent::Emote (SMSG_EMOTE, Emotes.dbc id),
// the voice/text as SimEvent::TextEmote (SMSG_TEXT_EMOTE, TextEmotes.dbc id); sit/sleep are
// stand states and dance is the looping emote state, so all of it renders like a player's.
//
// Guards: alive companions only, out of combat, near the player (40 yd), not on a taxi,
// not mind-controlled/charmed, not paused/retreating. A mounted companion skips one-shots
// and states (it does not dismount to dance); it rejoins a mirrored state once on foot.
// Reactions are staggered by a small random delay so the party does not move as one robot.
#include "offline_core.hpp"

#include <cmath>

namespace w3n {
namespace offline {
namespace {

// Emotes.dbc ids (animation) and TextEmotes.dbc ids (voice/text) of the reactions.
constexpr uint32_t kAnimBow = 2, kAnimWave = 3, kAnimCheer = 4, kAnimDance = 10,
                   kAnimRoar = 15, kAnimCry = 18, kAnimSalute = 66, kAnimKneel = 68;
constexpr uint32_t kTextBow = 17, kTextCheer = 21, kTextDance = 34, kTextCry = 31,
                   kTextKneel = 59, kTextRoar = 75, kTextSalute = 78, kTextWave = 101;
constexpr float kEmoteRange = 40.0f;
constexpr uint32_t kRoarCooldownMs = 120000;

float dist2d(float ax, float ay, float bx, float by) { return std::hypot(ax - bx, ay - by); }
}  // namespace

// A companion that may emote right now (the shared guards).
bool World::companionCanEmote(const Entity& bot) const {
    if (!bot.bot || !bot.alive() || !player_ || !player_->alive()) return false;
    if (bot.botIndex < 0 || bot.botIndex >= kMaxParty) return false;   // hired companions, not raid allies
    if (flightActive_ || bot.flying || bot.charmedBy || bot.turnedUntilMs) return false;
    if (bot.pausedUntilMs || bot.tacticalMode == 3) return false;       // paused / retreating
    if (bot.victim || inCombatWith(bot)) return false;                  // never in combat
    if (dist2d(bot.x, bot.y, player_->x, player_->y) > kEmoteRange) return false;
    return true;
}

void World::scheduleCompanionEmote(Entity& bot, uint32_t nowMs, uint32_t anim, uint32_t text,
                                   uint8_t stand, uint32_t loop) {
    CompanionEmoteState::Pending p;
    p.guid = bot.guid;
    p.atMs = nowMs + 250 + rng_.below(900);   // stagger: a beat after the player, not in unison
    p.anim = anim;
    p.text = text;
    p.stand = stand;
    p.loop = loop;
    compEmote_.pending.push_back(p);
}

void World::companionEmoteAll(uint32_t nowMs, uint32_t anim, uint32_t text, uint8_t stand, uint32_t loop) {
    for (int i = 0; i < kMaxParty; ++i) {
        Entity* bot = bots_[i];
        if (bot && companionCanEmote(*bot)) scheduleCompanionEmote(*bot, nowMs, anim, text, stand, loop);
    }
}

// The player did a text emote: mirror the social ones.
void World::companionPlayerTextEmote(uint32_t textEmote, uint32_t nowMs) {
    if (!player_ || !player_->alive()) return;
    switch (textEmote) {
        case kTextWave: companionEmoteAll(nowMs, kAnimWave, kTextWave); break;
        case kTextBow: companionEmoteAll(nowMs, kAnimBow, kTextBow); break;
        case kTextSalute: companionEmoteAll(nowMs, kAnimSalute, kTextSalute); break;
        case kTextKneel: companionEmoteAll(nowMs, kAnimKneel, kTextKneel); break;
        case kTextDance:
            compEmote_.mirrorDance = true;
            companionEmoteAll(nowMs, 0, 0, 0xFF, kAnimDance);
            break;
        default: break;   // other emotes are the player's own
    }
}

// The player sat / slept / stood: companions adopt and leave the state with them.
void World::companionPlayerStandState(uint8_t state, uint32_t nowMs) {
    if (state == 1 || state == 3) {
        compEmote_.mirrorStand = state;
        compEmote_.mirrorDance = false;
        companionEmoteAll(nowMs, 0, 0, state, 0);
    } else if (state == 0) {
        if (compEmote_.mirrorStand) {
            compEmote_.mirrorStand = 0;
            companionEmoteAll(nowMs, 0, 0, 0, 0xFFFFFFFFu);
        }
        if (compEmote_.mirrorDance) {   // standing up ends the dance too
            compEmote_.mirrorDance = false;
            companionEmoteAll(nowMs, 0, 0, 0xFF, 0);
        }
    }
}

void World::companionPlayerLeveled(uint32_t nowMs) {
    companionEmoteAll(nowMs, kAnimCheer, kTextCheer);
}

void World::tickCompanionEmotes(uint32_t nowMs) {
    if (!player_) return;
    // The player moving ends a mirrored dance (and they are plainly not sitting any more).
    if (compEmote_.mirrorDance && player_->moving) {
        compEmote_.mirrorDance = false;
        companionEmoteAll(nowMs, 0, 0, 0xFF, 0);
    }
    if (compEmote_.mirrorStand && player_->standState == 0 && player_->moving) {
        compEmote_.mirrorStand = 0;
        companionEmoteAll(nowMs, 0, 0, 0, 0xFFFFFFFFu);
    }

    // Combat edges: cry for a fallen companion, roar (occasionally) after a won fight.
    bool partyCombat = player_->alive() && (player_->victim || inCombatWith(*player_));
    bool anyCompanionAlive = false;
    for (int i = 0; i < kMaxParty; ++i) {
        Entity* bot = bots_[i];
        if (!bot) continue;
        if (bot->alive()) {
            anyCompanionAlive = true;
            if (bot->victim || inCombatWith(*bot)) partyCombat = true;
        } else if (compEmote_.partyWasInCombat && !(compEmote_.deadAtCombatStart & (1u << i))) {
            compEmote_.companionDiedInCombat = true;
        }
    }
    if (partyCombat && !compEmote_.partyWasInCombat) {
        compEmote_.companionDiedInCombat = false;
        compEmote_.deadAtCombatStart = 0;
        for (int i = 0; i < kMaxParty; ++i)
            if (bots_[i] && !bots_[i]->alive()) compEmote_.deadAtCombatStart |= 1u << i;
        // A fight breaks up mirrored states at once.
        if (compEmote_.mirrorDance) { compEmote_.mirrorDance = false; companionEmoteAll(nowMs, 0, 0, 0xFF, 0); }
        compEmote_.mirrorStand = 0;
    }
    if (!partyCombat && compEmote_.partyWasInCombat && player_->alive() && anyCompanionAlive) {
        if (compEmote_.companionDiedInCombat) {
            companionEmoteAll(nowMs, kAnimCry, kTextCry);   // once, for the fallen
        } else if (nowMs >= compEmote_.roarCooldownUntilMs &&
                   (int)rng_.below(100) < compEmote_.roarChancePct) {
            companionEmoteAll(nowMs, kAnimRoar, kTextRoar);
            compEmote_.roarCooldownUntilMs = nowMs + kRoarCooldownMs;
        }
        compEmote_.companionDiedInCombat = false;
    }
    compEmote_.partyWasInCombat = partyCombat;

    // Fire due reactions (re-checked against the guards: combat may have started meanwhile).
    for (size_t i = 0; i < compEmote_.pending.size();) {
        const CompanionEmoteState::Pending p = compEmote_.pending[i];
        if (nowMs < p.atMs) { ++i; continue; }
        compEmote_.pending.erase(compEmote_.pending.begin() + (long)i);
        Entity* bot = entity(p.guid);
        if (!bot || !companionCanEmote(*bot)) continue;
        const bool mounted = entityMounted(*bot);
        if (p.stand != 0xFF) {
            if (mounted && p.stand != 0) continue;   // no sitting on a mount; rejoins when on foot
            if (bot->standState != p.stand) {
                if (p.stand == 0) companionStand(*bot);   // also ends food/drink auras
                else {
                    bot->moving = false;
                    bot->standState = p.stand;
                    emit(SimEvent::UnitField, bot->guid, 0, 138, p.stand, 0, 0);
                }
            }
        }
        if (p.loop != 0xFFFFFFFFu) {
            if (mounted && p.loop != 0) continue;   // no dancing on a mount
            if (bot->emoteState != p.loop) {
                bot->emoteState = p.loop;
                if (p.loop) bot->moving = false;
                emit(SimEvent::UnitField, bot->guid, 0, 148, (int32_t)p.loop, 0, 0);   // UNIT_NPC_EMOTESTATE
            }
        }
        if (p.anim && !mounted) emit(SimEvent::Emote, bot->guid, player_->guid, p.anim, 0, 0, 0);
        if (p.text && !mounted) emit(SimEvent::TextEmote, bot->guid, player_->guid, p.text, 0, 0, 0);
    }

    // A companion that was mounted/far when the player sat or danced joins in once it can;
    // one that entered combat or mounted up drops the mirrored state.
    for (int i = 0; i < kMaxParty; ++i) {
        Entity* bot = bots_[i];
        if (!bot || !bot->alive()) continue;
        const bool can = companionCanEmote(*bot) && !entityMounted(*bot);
        if (compEmote_.mirrorStand && can && bot->standState != compEmote_.mirrorStand && !busyCasting(*bot))
            scheduleCompanionEmote(*bot, nowMs, 0, 0, compEmote_.mirrorStand, 0);
        if (compEmote_.mirrorDance && can && bot->emoteState != kAnimDance && !busyCasting(*bot))
            scheduleCompanionEmote(*bot, nowMs, 0, 0, 0xFF, kAnimDance);
        if (!can && bot->emoteState == kAnimDance) {
            bot->emoteState = 0;
            emit(SimEvent::UnitField, bot->guid, 0, 148, 0, 0, 0);
        }
    }
}

}  // namespace offline
}  // namespace w3n
