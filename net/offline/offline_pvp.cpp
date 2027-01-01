// batch C2: Mind Control (SPELL_AURA_MOD_CHARM on a creature: it fights for the caster while the aura lasts) and duels
// with a companion (the Duel spell on one: a countdown, then the two fight until one is down to 1 health).
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
inline float dd2(const Entity& a, const Entity& b) { return std::hypot(a.x - b.x, a.y - b.y); }
constexpr uint32_t kFieldFaction = 35, kFieldCharmedBy = 10;   // UNIT_FIELD_FACTIONTEMPLATE, UNIT_FIELD_CHARMEDBY (low; 8 is UNIT_FIELD_SUMMON)
constexpr uint32_t kFieldUnitFlags = 46, kFieldPetNumber = 139, kFieldPetNameTimestamp = 140;
constexpr uint32_t kUnitFlagPvp = 0x1000u, kStaticFlagPvpEnabling = 0x00400000u;   // UNIT_FLAG_PVP, CREATURE_STATIC_FLAG_PVP_ENABLING
}  // namespace

// ---------------------------------------------------------------- Mind Control
void World::charmApplied(Entity& caster, Entity& target, uint32_t nowMs) {
    if (target.objType != 3 || target.self || target.bot || target.petOwner || target.charmedBy || !(caster.self || caster.bot)) return;
    // HandleModCharm / ModPossess, on apply: the dummy auras of the summon-possessed
    // spells (126 Eye of Kilrogg, 6272 Eye of Yesmur, 11403 Dream Vision) are stripped
    // from the held creature - removing one is what unsummons its eye upstream
    // (HandleAuraDummy), so a held creature does not keep an eye of its own up
    if (auto it = spellState_.find(target.guid); it != spellState_.end())
        for (int i = it->second.auraCount - 1; i >= 0; --i)
            if (it->second.auras[i].spell == 126 || it->second.auras[i].spell == 6272 ||
                it->second.auras[i].spell == 11403)
                removeEngineAura(target, i, false, nowMs);
    target.charmedBy = caster.guid;
    target.charmFaction = target.faction;
    target.faction = caster.faction;
    target.victim = target.target = 0;
    target.threatCount = 0;
    target.moving = false;
    target.petReact = 1; target.petCommand = 1; target.petStaySet = false;   // remainders 19: a fresh charm is defensive + follow (CharmInfo defaults)
    // HandleModCharm: IsReturning + IsCommandFollow - it comes to its holder first and
    // picks no fight of its own on the way (PetAI::CanAttack's returning branch)
    target.petCommandAttack = false; target.petReturning = true; target.petCommandFollow = true;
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
    // HandleModCharm: a warlock holding a demon gives it a pet number and a name timestamp
    // (just to enable the stat window; a second demon charmed in one session gets a fresh
    // number here, where upstream's client keeps the first one's name by that number).
    // The class byte upstream fixes up alongside has no field here: creature create blocks
    // carry no UNIT_FIELD_BYTES_0 class for a wild creature.
    if (profileOf(caster).cls == 9 && target.creatureType == 3) {   // CLASS_WARLOCK, CREATURE_TYPE_DEMON
        target.petNumber = ++petNumberCounter_;                     // GeneratePetNumber
        target.petNameTimestamp = (uint32_t)std::time(nullptr);
        emit(SimEvent::UnitField, target.guid, 0, kFieldPetNumber, (int32_t)target.petNumber, 0, 0);
        emit(SimEvent::UnitField, target.guid, 0, kFieldPetNameTimestamp, (int32_t)target.petNameTimestamp, 0, 0);
    }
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
    target.petCommandAttack = target.petReturning = target.petCommandFollow = false;
    target.faction = target.charmFaction;
    target.victim = target.target = 0;
    target.threatCount = 0;
    target.moving = false;   // HandleModCharm removal: StopMoving + MoveIdle, then it turns
    // InterruptNonMeleeSpells(true): a cast it was making for its holder does not finish
    // for itself once free (a helpful autocast landing after the break, a harmful one
    // still aimed at the holder's side)
    if (auto it = spellState_.find(target.guid); it != spellState_.end() &&
        (it->second.castSpell || it->second.channelSpell))
        cancelSpellCast(target, 35, nowMs);
    // HandleModCharm / ModPossess removal: the PvP flag it picked up while held goes,
    // unless the creature is PvP-flagged by default (CREATURE_STATIC_FLAG_PVP_ENABLING)
    if ((target.unitFlags & kUnitFlagPvp) && !(data_ && (data_->staticFlags1(target.entry) & kStaticFlagPvpEnabling))) {
        target.unitFlags &= ~kUnitFlagPvp;
        emit(SimEvent::UnitField, target.guid, 0, kFieldUnitFlags, (int32_t)target.unitFlags, 0, 0);
    }
    // ... and a warlock's charmed demon loses its pet number again (the name timestamp stays)
    if (target.petNumber && target.creatureType == 3)
        if (const Entity* c = entity(was); c && profileOf(*c).cls == 9) {
            target.petNumber = 0;
            emit(SimEvent::UnitField, target.guid, 0, kFieldPetNumber, 0, 0, 0);
        }
    emit(SimEvent::UnitField, target.guid, 0, kFieldFaction, (int32_t)target.faction, 0, 0);
    emit(SimEvent::UnitField, target.guid, 0, kFieldCharmedBy, 0, 0, 0);
    // RemoveAttackersThreat(caster) + CombatStop/DeleteThreatList/hostile references:
    // EVERY attacker of the held creature - not only the one swinging at it this
    // moment; a tank who had peeled it kept threat on it and got no point on the
    // holder - drops it and picks up a point of threat on the one who held it instead
    for (Entity& o : pool_) {
        if (!o.used || o.objType != 3 || &o == &target) continue;
        bool attacker = o.victim == target.guid;
        for (int i = 0; i < o.threatCount; ++i)
            if (o.threat[i].who == target.guid) { o.threat[i] = o.threat[--o.threatCount]; attacker = true; break; }
        if (!attacker) continue;
        if (o.victim == target.guid) o.victim = o.target = 0;
        if (Entity* c = entity(was); c && c->alive() && o.alive()) addThreat(o, c->guid, 1);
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
    // PetAI::UpdateAI returns at once under UNIT_STATE_CAN_NOT_REACT (stunned / feared /
    // confused): a feared or confused held creature runs as any creature does instead of
    // fighting and following through the fear, as it did (only a stun was honoured, and
    // only the timer form of it)
    if (const UnitSpellState* st = spellStateIf(e); st && (st->stunned || st->feared || st->confused)) {
        if (st->castSpell || st->channelSpell) cancelSpellCast(e, 35, nowMs);
        if (st->stunned || st->rooted) e.moving = false;
        else heldMovement(e, *st, nowMs);
        return;
    }
    if (e.stunnedUntilMs > nowMs) { e.moving = false; return; }
    e.heldMove = 0;
    const UnitSpellState* st = spellStateIf(e);
    const bool pacified = st && st->pacified;   // IsTempPacified: no attack of its own, movement stands
    // P4 second pass: a held creature is disabled while its holder is mounted too
    // (Player::Mount: charm SetEnabled(false); PetAI::_needToStop) - it follows, it does not fight
    const bool disabled = hasAuraTypeRaw(*owner, 78);   // SPELL_AURA_MOUNTED
    if (disabled != e.petDisabled) { e.petDisabled = disabled; petDirty_ = true; }
    // _needToStop: a held creature whose victim is its own holder stops (threat can put
    // it there as the charm lands); _stopAttack also interrupts its cast
    if (e.victim == owner->guid) { stopAttack(e, nowMs); e.petCommandAttack = false; }
    if (disabled && e.victim) { stopAttack(e, nowMs); e.petCommandAttack = false; }
    if (disabled && st && (st->castSpell || st->channelSpell)) cancelSpellCast(e, 35, nowMs);
    // a cast in progress is finished standing still, facing its target: it neither
    // chases nor swings through its own autocast (or a bar spell the holder ordered)
    if (st && (st->castSpell || st->channelSpell)) {
        e.moving = false;
        if (Entity* ct = entity(st->castSpell ? st->castTarget : st->channelTarget);
            ct && ct->alive() && ct->guid != e.guid)
            e.o = std::atan2(ct->y - e.y, ct->x - e.x);
        return;
    }
    const bool wasInCombat = e.victim != 0 || e.threatCount > 0 || inCombatWith(e);
    Entity* t = e.victim ? entity(e.victim) : nullptr;
    if (t && (!t->alive() || !canAttack(e, *t) || disabled || pacified)) {
        // KilledUnit / CanAttack on a dead target: the attack and any cast stop, then a
        // next target is picked below (SelectNextTarget)
        stopAttack(e, nowMs); e.petCommandAttack = false; t = nullptr;
    }
    // a target it picks itself is never one under breakable crowd control
    // (HasAuraPetShouldAvoidBreaking, as pets: a polymorphed mob is left alone); a
    // commanded target is the holder's choice and stands, above
    auto breakableCc = [&](const Entity& o) {
        const UnitSpellState* ost = spellStateIf(o);
        if (!ost || !data_) return false;
        for (int i = 0; i < ost->auraCount; ++i) {
            const SpellInfo* si = data_->spellInfo(ost->auras[i].spell);
            if (!si || !(si->auraInterruptFlags & 0x2u)) continue;   // AURA_INTERRUPT_DAMAGE_CANCELS
            for (int k = 0; k < 3; ++k)
                if ((ost->auras[i].effMask & (1 << k)) && (ost->auras[i].type[k] == 5 || ost->auras[i].type[k] == 12 || ost->auras[i].type[k] == 56))
                    return true;
        }
        return false;
    };
    // remainders 19 (PetAI on a charmed creature - its bar orders were set but never read),
    // brought to PetAI's own order: passive picks no target of its own (a commanded attack
    // still stands, as upstream); returning under a Follow order (a fresh charm included)
    // picks none until it arrives; at stay only what it can already reach with a melee
    // swing is taken (CanReachWithMeleeAutoAttack, not 5 yd). Defensive answers in
    // SelectNextTarget's order - its own attackers, then its holder's victim, then its
    // holder's attackers; the holder's victim is joined only once this creature is in
    // the fight or that victim is hitting back (OwnerAttacked: the holder swinging at a
    // mob does not send a defensive held creature in). Aggressive also takes the nearest
    // hostile in detection range. Enemy summons are fair targets (only canAttack judges,
    // as upstream's IsValidAttackTarget; party pets and fellow held creatures fail it).
    if (!t && !disabled && !pacified && e.petReact != 0 && !(e.petReturning && e.petCommandFollow)) {
        auto pickable = [&](Entity& o) {
            return o.used && o.objType == 3 && o.alive() && &o != &e && canAttack(e, o) &&
                   !breakableCc(o) && (!e.petStaySet || std::hypot(e.x - o.x, e.y - o.y) <= meleeReachOf(e, o));   // CanReachWithMeleeAutoAttack
        };
        for (Entity& o : pool_)
            if (pickable(o) && o.victim == e.guid) { t = &o; break; }
        if (!t && owner->victim)
            if (Entity* ov = entity(owner->victim); ov && pickable(*ov) &&
                (ov->victim == owner->guid || ov->victim == e.guid || wasInCombat || !owner->self)) t = ov;
        if (!t)
            for (Entity& o : pool_)
                if (pickable(o) && o.victim == owner->guid) { t = &o; break; }
        if (!t && e.petReact == 2) {
            float bd = 1e9f;
            for (Entity& o : pool_) {
                if (!pickable(o) || !hostileTowards(o, *owner)) continue;
                if (data_) if (const CreatureAIInfo* ai = data_->creatureAIInfo(o.entry); ai && ai->civilian) continue;
                const float d = std::hypot(e.x - o.x, e.y - o.y);
                if (d >= bd || d > attackDistance(e, o)) continue;
                if (losFn && !losFn(e.x, e.y, e.z + 1.6f, o.x, o.y, o.z + 1.6f)) continue;
                bd = d; t = &o;
            }
        }
        if (t) startAttack(e, t->guid, nowMs);   // (as a pet: threat on it, it may turn)
    }
    // remainders 21 (PetAI autocast on a charmed creature): a bar spell the holder switched to
    // autocast is cast when ready - harmful at its victim, helpful on the ally set (itself,
    // its holder and the companions, PetAI::UpdateAllies), never over its own aura, a heal
    // only when hurt (Spell::CanAutoCast). Default is off, so this changes nothing until the
    // holder right-clicks a spell on. The classification is upstream's, as pets
    // (remainders 26): IsAutocastable, no non-combat spell in combat, no
    // CANCELS_AUTO_ATTACK_COMBAT spell with a victim, combat-only positive spells held
    // out of combat, Fire Shield only on an ally being melee-attacked, no stun spell on
    // an already-stunned victim, no taunt on a victim already on it.
    if (!disabled && useSpellEngine() && nowMs >= e.petNextThinkMs) {
        e.petNextThinkMs = nowMs + 250;
        const int rot = (int)((nowMs / 250) % 4);   // PetAI picks a ready spell at random; rotate, as pets do
        for (int n = 0; n < 4; ++n) { const int i = (rot + n) % 4;
            if (!(e.petAutocast & (1u << i)) || !e.petSpells[i]) continue;
            const SpellInfo* sp = data_ ? data_->spellInfo(e.petSpells[i]) : nullptr;
            if (!sp) continue;
            if ((sp->attrEx & 0x00020000u) || (sp->attributes & 0x40u)) continue;   // NO_AUTOCAST_AI, PASSIVE
            if (t && (sp->attributes & 0x10000000u)) continue;   // IsNonCombatSpell: not in combat
            if (t && (sp->attributes & 0x00100000u)) continue;   // CANCELS_AUTO_ATTACK_COMBAT with a victim
            if (!spellIsPositiveVm(*sp)) {
                if (!t) continue;
                bool stunAura = false;
                for (int k = 0; k < 3; ++k) stunAura = stunAura || (sp->effect[k] == 6 && sp->aura[k] == 12);
                if (stunAura && (t->stunnedUntilMs > nowMs || hasAuraTypeRaw(*t, 12))) continue;
                const bool taunt = sp->name == "Growl" || sp->name == "Torment" || sp->name == "Suffering";
                if (taunt && t->victim == e.guid) continue;
                if (castSpell(e, sp->id, t->guid, nullptr, nowMs, false, 0) == 0) break;
                continue;
            }
            bool instakill = false, damageDone = false, heal = false;
            for (int k = 0; k < 3; ++k) {
                instakill = instakill || sp->effect[k] == 1;                    // SPELL_EFFECT_INSTAKILL
                damageDone = damageDone || (sp->effect[k] == 6 && sp->aura[k] == 13);   // MOD_DAMAGE_DONE
                heal = heal || sp->effect[k] == 10;                             // SPELL_EFFECT_HEAL
            }
            const bool fireShield = sp->family == 5 && sp->visual == 289;
            bool combatOnly = instakill || damageDone || sp->icon == 153;   // 153: Tainted Blood
            if (!combatOnly && sp->recoveryTime > 0 && (int32_t)sp->recoveryTime > data_->durationMs(*sp, e.level))
                combatOnly = true;
            if (fireShield) combatOnly = false;
            if (combatOnly && !t) continue;
            const bool selfSpell = sp->targetA[0] == 1 && sp->targetB[0] == 0;
            // PetAI::UpdateAI, positive spells: the enemy case first (its own
            // GetAttackerForHelper, else its holder's) for a spell that can be aimed
            // at any unit (TARGET_UNIT - a held priest's Dispel Magic strips the
            // enemy's buff before it cleanses the party); a dispel only where there
            // is something to dispel (SPELL_FAILED_NOTHING_TO_DISPEL)
            auto dispellable = [&](const Entity& dst, bool enemy) {
                bool dispel = false;
                for (int k = 0; k < 3; ++k) if (sp->effect[k] == 38) {   // SPELL_EFFECT_DISPEL
                    dispel = true;
                    const UnitSpellState* dstSt = spellStateIf(dst);
                    if (!dstSt) continue;
                    for (int i = 0; i < dstSt->auraCount; ++i) {
                        if (dstSt->auras[i].passive || dstSt->auras[i].positive != enemy) continue;
                        const SpellInfo* as = data_->spellInfo(dstSt->auras[i].spell);
                        if (as && (int32_t)as->dispel == sp->miscValue[k]) return true;
                    }
                }
                return !dispel;
            };
            bool unitTarget = false;
            for (int k = 0; k < 3; ++k) unitTarget = unitTarget || sp->targetA[k] == 25 || sp->targetB[k] == 25;   // TARGET_UNIT
            if (unitTarget && !selfSpell && !instakill) {
                auto attackerForHelper = [&](const Entity& who) -> Entity* {
                    if (Entity* v = who.victim ? entity(who.victim) : nullptr; v && v->alive()) return v;
                    for (Entity& o : pool_)
                        if (o.used && o.objType == 3 && o.alive() && o.victim == who.guid) return &o;
                    return nullptr;
                };
                Entity* enemy = attackerForHelper(e);
                if (!enemy) enemy = attackerForHelper(*owner);
                if (enemy && enemy->alive() && canAttack(e, *enemy) && dispellable(*enemy, true) &&
                    castSpell(e, sp->id, enemy->guid, nullptr, nowMs, false, 0) == 0) break;
            }
            Entity* allies[2 + kMaxGroup]; int nAllies = 0;
            if (selfSpell) allies[nAllies++] = &e;
            else if (instakill) allies[nAllies++] = owner;
            else {
                allies[nAllies++] = owner;
                for (Entity* b : bots_) if (b && b->alive() && b != owner) allies[nAllies++] = b;
                allies[nAllies++] = &e;
            }
            bool cast = false;
            for (int a = 0; a < nAllies && !cast; ++a) {
                Entity* dst = allies[a];
                if (!dst->alive()) continue;
                if (fireShield) {   // CanAutoCast: only on someone with a melee attacker on them
                    bool attacked = false;
                    for (const Entity& o : pool_) if (o.used && o.alive() && o.victim == dst->guid) { attacked = true; break; }
                    if (!attacked) continue;
                }
                if (heal && dst->hp >= (int32_t)dst->maxHp) continue;
                if (hasAuraFrom(*dst, sp->id)) continue;
                if (!dispellable(*dst, false)) continue;
                cast = castSpell(e, sp->id, dst->guid, nullptr, nowMs, false, 0) == 0;
            }
            if (cast) break;
        }
    }
    if (t) {
        if (e.victim != t->guid) { e.victim = e.target = t->guid; }
        // at stay without a commanded attack it fights where it stands and does not
        // chase (PetAI::DoAttack with chase off: MoveIdle) - it used to leave its spot
        // after anything that came within 5 yd and then ran off
        if (e.petStaySet && !e.petCommandAttack) {
            e.moving = false;
            e.o = std::atan2(t->y - e.y, t->x - e.x);
            if (inMeleeRange(e, *t) && nowMs >= e.nextSwingMs) resolveSwing(e, *t, nowMs);
            return;
        }
        if (!inMeleeRange(e, *t)) chaseTo(e, *t, nowMs, std::max(1.0f, e.combatReach));   // (round walls, as a creature's chase does)
        else {
            e.moving = false;
            e.o = std::atan2(t->y - e.y, t->x - e.x);
            if (nowMs >= e.nextSwingMs) resolveSwing(e, *t, nowMs);
        }
        return;
    }
    if (e.victim) stopAttack(e, nowMs);
    e.petCommandAttack = false;
    if (e.petStaySet) {   // remainders 19: Stay holds its spot instead of following
        if (std::hypot(e.x - e.petStayX, e.y - e.petStayY) > 1.0f) moveAround(e, e.petStayX, e.petStayY, e.petStayZ, nowMs, 0.5f);
        else e.moving = false;
        return;
    }
    // Creature::GetFollowAngle: a charmed creature follows beside its holder (PET_FOLLOW_ANGLE
    // pi/2, PET_FOLLOW_DIST 2 yd), not directly behind (P4 second pass), at the holder's
    // pace so it does not drop behind (PetAI::UpdateAI's UpdateSpeed); arriving ends the
    // returning state, so it may answer attackers again
    const float fa = owner->o + 1.57079633f;
    const float fx = owner->x + std::cos(fa) * 2.0f, fy = owner->y + std::sin(fa) * 2.0f;
    if (std::hypot(e.x - fx, e.y - fy) > 1.5f) {
        const float savedSpeed = e.speed;   // (lent for the step only: it is a wild creature again when free)
        e.speed = std::max(e.speed, owner->speed > 0 ? owner->speed : 7.0f);
        moveAround(e, fx, fy, owner->z, nowMs, 0.5f);
        e.speed = savedSpeed;
    } else {
        e.moving = false;
        e.petReturning = false; e.petCommandFollow = false;
    }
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
