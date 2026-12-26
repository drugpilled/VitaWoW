// batch C2: Mind Control (SPELL_AURA_MOD_CHARM on a creature: it fights for the caster while the aura lasts) and duels
// with a companion (the Duel spell on one: a countdown, then the two fight until one is down to 1 health).
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
inline float dd2(const Entity& a, const Entity& b) { return std::hypot(a.x - b.x, a.y - b.y); }
constexpr uint32_t kFieldFaction = 35, kFieldCharmedBy = 10;   // UNIT_FIELD_FACTIONTEMPLATE, UNIT_FIELD_CHARMEDBY (low; 8 is UNIT_FIELD_SUMMON)
}  // namespace

// ---------------------------------------------------------------- Mind Control
void World::charmApplied(Entity& caster, Entity& target, uint32_t nowMs) {
    if (target.objType != 3 || target.self || target.bot || target.petOwner || target.charmedBy || !(caster.self || caster.bot)) return;
    target.charmedBy = caster.guid;
    target.charmFaction = target.faction;
    target.faction = caster.faction;
    target.victim = target.target = 0;
    target.threatCount = 0;
    target.moving = false;
    target.petReact = 1; target.petCommand = 1; target.petStaySet = false;   // remainders 19: a fresh charm is defensive + follow (CharmInfo defaults)
    // remainders 21 (CharmInfo::InitCharmCreateSpells): its bar spells are stored on the creature
    // with autocast OFF (ACT_DISABLED; a positive targeted spell is ACT_PASSIVE, not autocastable
    // until toggled) - before, they were read only to draw the bar, so the autocast toggle wrote
    // fields nothing read and a held creature never cast on its own
    for (int i = 0; i < 4; ++i) target.petSpells[i] = 0;
    target.petAutocast = 0;
    if (data_) if (auto it = data_->charmSpells.find(target.entry); it != data_->charmSpells.end())
        for (int i = 0; i < 4; ++i) if (it->second[(size_t)i] && data_->spellInfo(it->second[(size_t)i]))
            target.petSpells[i] = it->second[(size_t)i];
    // HandleModCharm / ModPossess: CombatStop + DeleteThreatList +
    // GetHostileRefManager().deleteReferences() + InterruptNonMeleeSpells - its own cast
    // stops, and nobody keeps it on a threat list (it is on the party's side now), not
    // only whoever was swinging at it this moment
    if (auto it = spellState_.find(target.guid); it != spellState_.end() &&
        (it->second.castSpell || it->second.channelSpell))
        cancelSpellCast(target, 35, nowMs);
    for (Entity& o : pool_)
        if (o.used && o.objType == 3 && &o != &target) {
            for (int i = 0; i < o.threatCount; ++i)
                if (o.threat[i].who == target.guid) { o.threat[i] = o.threat[--o.threatCount]; break; }
            if (o.victim == target.guid) o.victim = o.target = 0;
        }
    if (Entity* me = &caster; me->victim == target.guid) stopAttack(*me, nowMs);
    emit(SimEvent::UnitField, target.guid, 0, kFieldFaction, (int32_t)target.faction, 0, 0);
    emit(SimEvent::UnitField, target.guid, 0, kFieldCharmedBy, (int32_t)(uint32_t)caster.guid, 0, 0);
    emit(SimEvent::ThreatChanged, target.guid, 0, 0, 0);
}

void World::charmRemoved(Entity& target, uint32_t nowMs) {
    if (!target.charmedBy) return;
    const uint64_t was = target.charmedBy;
    target.charmedBy = 0;
    for (int i = 0; i < 4; ++i) target.petSpells[i] = 0;
    target.petAutocast = 0;   // remainders 21: the bar goes with the charm
    target.faction = target.charmFaction;
    target.victim = target.target = 0;
    target.threatCount = 0;
    emit(SimEvent::UnitField, target.guid, 0, kFieldFaction, (int32_t)target.faction, 0, 0);
    emit(SimEvent::UnitField, target.guid, 0, kFieldCharmedBy, 0, 0, 0);
    // RemoveAttackersThreat(caster): what was fighting the held creature drops it and
    // picks up a point of threat on the one who held it instead
    for (Entity& o : pool_)
        if (o.used && o.objType == 3 && &o != &target && o.victim == target.guid) {
            for (int i = 0; i < o.threatCount; ++i)
                if (o.threat[i].who == target.guid) { o.threat[i] = o.threat[--o.threatCount]; break; }
            o.victim = o.target = 0;
            if (Entity* c = entity(was); c && c->alive()) addThreat(o, c->guid, 1);
        }
    // back to itself: it goes for the one who held it, with threat equal to its whole
    // health pool (HandleModCharm / ModPossess: AddThreat(caster, GetMaxHealth())) - a
    // tank does not peel a freed Mind Control target off the priest with one swing
    if (Entity* c = entity(was); c && c->alive() && target.alive() && canAttack(target, *c)) {
        target.victim = target.target = c->guid;
        addThreat(target, c->guid, (int32_t)target.maxHp);
    }
    (void)nowMs;
}

// a charmed creature: the caster's target, or what attacks the caster; otherwise it follows
Entity* World::charmOf(const Entity& owner) {
    for (Entity& o : pool_) if (o.used && o.objType == 3 && o.alive() && o.charmedBy == owner.guid) return &o;
    return nullptr;
}

void World::charmedTick(Entity& e, uint32_t nowMs) {
    if (inst_.map == 469 && e.guid == inst_.raz && razorgoreEggTick(e, nowMs)) return;   // (sent to an egg)
    Entity* owner = entity(e.charmedBy);
    // vMaNGOS has no range break on a charm (HandleModCharm / ModPossess end on the aura, the
    // holder's death, or a heartbeat miss): a held creature left 100+ yd behind stays held and
    // comes back, it does not turn on the holder for distance alone
    if (!owner || !owner->alive()) { charmBreak(e, nowMs); return; }
    // P4 second pass: a held creature is disabled while its holder is mounted too
    // (Player::Mount: charm SetEnabled(false); PetAI::_needToStop) - it follows, it does not fight
    const bool disabled = hasAuraTypeRaw(*owner, 78);   // SPELL_AURA_MOUNTED
    if (disabled != e.petDisabled) { e.petDisabled = disabled; petDirty_ = true; }
    Entity* t = e.victim ? entity(e.victim) : nullptr;
    if (t && (!t->alive() || !canAttack(e, *t) || disabled)) t = nullptr;
    // remainders 19 (PetAI on a charmed creature - its bar orders were set but never read):
    // passive picks no target of its own (a commanded attack still stands, as upstream);
    // defensive answers what hits it or its holder, and joins the holder's fight once that
    // fight is hitting back; aggressive also takes the nearest hostile in detection range.
    if (!t && !disabled && e.petReact != 0) {
        for (Entity& o : pool_)
            if (o.used && o.objType == 3 && o.alive() && &o != &e && !o.petOwner && !o.charmedBy &&
                (o.victim == owner->guid || o.victim == e.guid) && canAttack(e, o)) { t = &o; break; }
        if (!t && owner->victim)
            if (Entity* ov = entity(owner->victim); ov && ov->alive() && canAttack(e, *ov) &&
                (ov->victim == owner->guid || ov->victim == e.guid || !owner->self)) t = ov;
        if (!t && e.petReact == 2) {
            float bd = 1e9f;
            for (Entity& o : pool_) {
                if (!o.used || o.objType != 3 || !o.alive() || o.petOwner || o.charmedBy || &o == &e ||
                    !canAttack(e, o) || !hostileTowards(o, *owner)) continue;
                if (data_) if (const CreatureAIInfo* ai = data_->creatureAIInfo(o.entry); ai && ai->civilian) continue;
                const float d = std::hypot(e.x - o.x, e.y - o.y);
                if (d >= bd || d > attackDistance(e, o)) continue;
                if (losFn && !losFn(e.x, e.y, e.z + 1.6f, o.x, o.y, o.z + 1.6f)) continue;
                bd = d; t = &o;
            }
        }
    }
    // stay: only what comes within reach of the stay spot is fought (PetAI::SelectNextTarget)
    if (t && e.petStaySet && e.victim != t->guid && std::hypot(e.x - t->x, e.y - t->y) > 5.0f) t = nullptr;
    // remainders 21 (PetAI autocast on a charmed creature): a bar spell the holder switched to
    // autocast is cast when ready - harmful at its victim, helpful on itself or its holder,
    // never over its own aura, a heal only when hurt (Spell::CanAutoCast). Default is off, so
    // this changes nothing until the holder right-clicks a spell on.
    if (!disabled && useSpellEngine() && nowMs >= e.petNextThinkMs) {
        e.petNextThinkMs = nowMs + 250;
        const int rot = (int)((nowMs / 250) % 4);   // PetAI picks a ready spell at random; rotate, as pets do
        for (int n = 0; n < 4; ++n) { const int i = (rot + n) % 4;
            if (!(e.petAutocast & (1u << i)) || !e.petSpells[i]) continue;
            const SpellInfo* sp = data_ ? data_->spellInfo(e.petSpells[i]) : nullptr;
            if (!sp) continue;
            // remainders 26: upstream's classification, as pets - IsAutocastable, the
            // IsPositiveSpell Sacrifice case, no non-combat spell in combat
            if ((sp->attrEx & 0x00020000u) || (sp->attributes & 0x40u)) continue;
            if (t && (sp->attributes & 0x10000000u)) continue;
            if (!spellIsPositiveVm(*sp)) {
                if (t && castSpell(e, sp->id, t->guid, nullptr, nowMs, false, 0) == 0) break;
                continue;
            }
            const bool selfSpell = sp->targetA[0] == 1 && sp->targetB[0] == 0;
            Entity* dst = selfSpell ? &e : owner;
            bool heal = false;
            for (int k = 0; k < 3; ++k) heal = heal || sp->effect[k] == 10;   // SPELL_EFFECT_HEAL
            if (heal && dst->hp >= (int32_t)dst->maxHp) continue;
            if (hasAuraFrom(*dst, sp->id)) continue;
            if (castSpell(e, sp->id, dst->guid, nullptr, nowMs, false, 0) == 0) break;
        }
    }
    if (t) {
        e.victim = e.target = t->guid;
        if (!inMeleeRange(e, *t)) chaseTo(e, *t, nowMs, std::max(1.0f, e.combatReach));   // (round walls, as a creature's chase does)
        else {
            e.moving = false;
            if (nowMs >= e.nextSwingMs) resolveSwing(e, *t, nowMs);
        }
        return;
    }
    e.victim = e.target = 0;
    if (e.petStaySet) {   // remainders 19: Stay holds its spot instead of following
        if (std::hypot(e.x - e.petStayX, e.y - e.petStayY) > 1.0f) moveAround(e, e.petStayX, e.petStayY, e.petStayZ, nowMs, 0.5f);
        else e.moving = false;
        return;
    }
    // Creature::GetFollowAngle: a charmed creature follows beside its holder (PET_FOLLOW_ANGLE
    // pi/2, PET_FOLLOW_DIST 2 yd), not directly behind (P4 second pass)
    const float fa = owner->o + 1.57079633f;
    const float fx = owner->x + std::cos(fa) * 2.0f, fy = owner->y + std::sin(fa) * 2.0f;
    if (std::hypot(e.x - fx, e.y - fy) > 3.0f) moveAround(e, fx, fy, owner->z, nowMs, 0.5f);
    else e.moving = false;
}

void World::charmBreak(Entity& e, uint32_t nowMs) {
    if (auto it = spellState_.find(e.guid); it != spellState_.end()) {   // its charm aura goes (charmRemoved follows)
        UnitSpellState& st = it->second;
        for (int i = st.auraCount - 1; i >= 0; --i)
            for (int k = 0; k < 3; ++k)
                if ((st.auras[i].effMask & (1 << k)) && (st.auras[i].type[k] == 6 || st.auras[i].type[k] == 2 ||
                    (st.auras[i].type[k] == 177 && st.auras[i].spell == 28410))) { removeEngineAura(e, i, false, nowMs); k = 3; }
    }
    if (e.charmedBy) charmRemoved(e, nowMs);
}

// ---------------------------------------------------------------- batch J: a companion mind-controlled by a boss
void World::turnCompanion(Entity& b, uint32_t spell, uint32_t ms, uint32_t nowMs) {
    if (!b.bot || !b.alive()) return;
    b.turnedUntilMs = nowMs + ms;
    if (spell) emit(SimEvent::AuraApplied, b.guid, 0, spell, (int32_t)ms, 0, 0);
    b.victim = b.target = 0;
    for (Entity& o : pool_)   // (the creatures leave it be)
        if (o.used && o.objType == 3 && o.victim == b.guid) { o.victim = o.target = 0; for (int i = 0; i < o.threatCount; ++i) if (o.threat[i].who == b.guid) o.threat[i].value = 0; }
    emit(SimEvent::ThreatChanged, b.guid, 0, 0, 0);
}

void World::tickTurned(uint32_t nowMs) {
    for (Entity* b : bots_) {
        if (!b || !b->turnedUntilMs) continue;
        if (!b->alive() || nowMs >= b->turnedUntilMs) {   // free again
            b->turnedUntilMs = 0;
            b->victim = b->target = 0;
            for (Entity* o : bots_) if (o && o->victim == b->guid) { o->victim = o->target = 0; }
            if (player_ && player_->victim == b->guid) stopAttack(*player_, nowMs);
            emit(SimEvent::ThreatChanged, b->guid, 0, 0, 0);
            continue;
        }
        Entity* v = b->victim ? entity(b->victim) : nullptr;
        if (!v || !v->alive() || turned(*v)) {   // the nearest of the group
            Entity* best = nullptr; float bd = 1e9f;
            if (player_ && player_->alive()) { best = player_; bd = dd2(*b, *player_); }
            for (Entity* o : bots_) if (o && o != b && o->alive() && !turned(*o) && dd2(*b, *o) < bd) { bd = dd2(*b, *o); best = o; }
            if (best) startAttack(*b, best->guid, nowMs);
        }
    }
}

// ---------------------------------------------------------------- duels with a companion
bool World::duelPair(const Entity& a, const Entity& b) const {
    if (!duelActive_ || !duelWith_) return false;
    return (a.self && b.guid == duelWith_) || (b.self && a.guid == duelWith_);
}

uint8_t World::requestDuel(uint64_t bot, uint32_t nowMs) {
    Entity* b = entity(bot);
    if (!player_ || !player_->alive() || !b || !b->bot || !b->alive()) return 1;
    if (duelWith_) return 2;   // (one at a time)
    if (player_->victim || b->victim) return 3;   // (not in a fight)
    if (dd2(*player_, *b) > 30.0f) return 4;
    duelWith_ = bot;
    duelActive_ = false;
    duelStartAt_ = nowMs + 3000;   // (DUEL_COUNTDOWN)
    duelX_ = (player_->x + b->x) / 2; duelY_ = (player_->y + b->y) / 2;
    duelOutSince_ = 0; duelOutWarned_ = false;
    b->pausedUntilMs = 0;
    return 0;
}

void World::endDuel(Entity* winner, Entity* loser, uint8_t how, uint32_t nowMs) {
    if (!duelWith_) return;
    Entity* b = entity(duelWith_);
    duelWith_ = 0;
    duelOutSince_ = 0; duelOutWarned_ = false;
    const bool wasActive = duelActive_;
    duelActive_ = false;
    for (Entity* x : {player_, b}) {
        if (!x) continue;
        if (x->victim && (x->victim == (player_ ? player_->guid : 0) || (b && x->victim == b->guid))) stopAttack(*x, nowMs);
        x->victim = 0;
        // the opponent's harmful auras go (DuelComplete: RemoveAurasDueToSpellByCancel of the duel's spells)
        if (auto it = spellState_.find(x->guid); it != spellState_.end()) {
            UnitSpellState& st = it->second;
            const uint64_t other = x == player_ ? (b ? b->guid : 0) : (player_ ? player_->guid : 0);
            for (int i = st.auraCount - 1; i >= 0; --i)
                if (!st.auras[i].passive && !st.auras[i].positive && st.auras[i].caster == other) removeEngineAura(*x, i, false, nowMs);
        }
    }
    if (b) { b->threatCount = 0; }
    // 0xE9: the duel's end - a = the winner, b = the loser, flags how (0 won, 1 fled, 2 cancelled before it began)
    emit(SimEvent::Message, winner ? winner->guid : 0, loser ? loser->guid : 0, 0, wasActive ? 1 : 0, how, 0xE9);
}

void World::tickDuel(uint32_t nowMs) {
    if (!duelWith_) return;
    Entity* b = entity(duelWith_);
    if (!b || !b->alive() || !player_ || !player_->alive()) { endDuel(nullptr, nullptr, 2, nowMs); return; }
    if (!duelActive_) {
        if (nowMs >= duelStartAt_) {
            duelActive_ = true;
            b->victim = b->target = player_->guid;
            emit(SimEvent::Message, player_->guid, b->guid, 0, 0, 0, 0xE8);   // 0xE8: the duel began
        }
        return;
    }
    // remainders 19 (Player::CheckDuelDistance): leaving the flag's 75 yd sends
    // SMSG_DUEL_OUTOFBOUNDS and starts a 10 s clock; coming back inside 70 yd (the
    // hysteresis band) sends SMSG_DUEL_INBOUNDS and clears it; still out when the
    // clock runs out, the one who left has fled. It used to end at once past 60 yd.
    // (The companion is held to the same bounds; it does not flee on its own, so in
    // practice this is the player's clock.)
    {
        const float pd = std::hypot(player_->x - duelX_, player_->y - duelY_);
        const float bd = std::hypot(b->x - duelX_, b->y - duelY_);
        const bool playerOut = duelOutWarned_ ? pd > 70.0f : pd > 75.0f;
        const bool botOut = duelOutWarned_ ? bd > 70.0f : bd > 75.0f;
        if (playerOut || botOut) {
            if (!duelOutWarned_) {
                duelOutWarned_ = true;
                duelOutSince_ = nowMs;
                emit(SimEvent::Message, player_->guid, b->guid, 0, 0, 0, 0xE1);   // 0xE1: out of bounds
            } else if (nowMs >= duelOutSince_ + 10000) {
                if (playerOut) endDuel(b, player_, 1, nowMs);
                else endDuel(player_, b, 1, nowMs);
                return;
            }
        } else if (duelOutWarned_) {
            duelOutWarned_ = false;
            duelOutSince_ = 0;
            emit(SimEvent::Message, player_->guid, b->guid, 0, 0, 0, 0xE2);   // 0xE2: back in bounds
        }
    }
    if (b->victim != player_->guid) b->victim = b->target = player_->guid;   // (the companion keeps at it)
}

}  // namespace offline
}  // namespace w3n
