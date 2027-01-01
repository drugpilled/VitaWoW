// offline_mobs_misc.cpp - small object and totem scripts of the open world (vMaNGOS ScriptNames with no engine code):
//   go_containment_coffer (122088: gone after 20 s), go_unforged_seal / go_forged_seal (Dustwallow, Emberstrife's seals: gone
//   on use / after 3 min), go_door_lever_dm (Deadmines: the lever does nothing while the Iron Clad Door stands open),
//   go_transpolyporter (Gnomish Transpolyporters: only with a Transpolyporter Fuse - item 9173 - in the bags),
//   TotemGlebe (the Totem of Glebe shrugs off every aura but its own buff),
//   go_suppression (Blackwing Lair's Suppression Devices: vent their trap spell every 5 s until used, which disables
//   one for 30-120 s - for good once Broodlord Lashlayer is dead), go_herod_lever (Scarlet Monastery: toggles Herod's
//   door), mob_annora (Uldaman: invisible and immune until the scorpions round her are dead, then she walks out).
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t GO_CONTAINMENT_COFFER = 122088, GO_UNFORGED_SEAL = 175321, GO_FORGED_SEAL = 175322, GO_DOOR_LEVER_DM = 101833,
                   GO_IRON_CLAD = 16397, GO_TRANSPOLYPORTER_BB = 142172, GO_TRANSPOLYPORTER = 142176;
constexpr uint32_t NPC_TOTEM_GLEBE = 5925, SPELL_BUFF_GLEBE = 8178, SPELL_BUFF_GLEBE_PASSIVE = 8179, ITEM_TRANSPOLYPORTER_FUSE = 9173;
// go_suppression / go_herod_lever / mob_annora
constexpr uint32_t GO_SUPPRESSION = 179784, NPC_LASHLAYER = 12017, MAP_BLACKWING_LAIR = 469;
constexpr uint32_t GO_HEROD_LEVER = 101855, GO_HEROD_DOOR = 101854, GO_BAY_OF_STORMS = 180670;
constexpr uint32_t NPC_ANNORA = 11073, NPC_ANNORA_SCORPION = 7078;
constexpr uint32_t UF_FLAGS = 46;   // UNIT_FIELD_FLAGS
constexpr uint32_t FLAG_IMMUNE_TO_PLAYER = 0x100u, FLAG_IMMUNE_TO_NPC = 0x200u;
constexpr uint32_t GO_FLAG_IN_USE = 0x01u;
}  // namespace

// an object used: the unforged seal is consumed
bool World::mobsMiscObject(Entity& go, uint32_t nowMs) {
    if (go.entry == GO_UNFORGED_SEAL) {   // OnUse: Delete()
        go.despawnMs = nowMs + 1;
        if (go.goSpawn >= 0) objectGone(go, nowMs);
    }
    return false;
}

// GameObjectAI::OnUse answering true: the use stops here
bool World::mobsUseBlocked(const Entity& go) const {
    if (go.entry == GO_DOOR_LEVER_DM) {   // GOHello_go_door_lever_dm: nothing while the Defias door (Iron Clad) is active
        for (const Entity& o : goPool_)
            if (o.used && o.entry == GO_IRON_CLAD && o.goState == 0) return true;
        return false;
    }
    return false;
}

// GameObjectAI::OnUse answering true, with the script's own work done here (before the generic use, as upstream)
bool World::mobsScriptUse(Entity& go, uint32_t nowMs) {
    if (go.entry == GO_SUPPRESSION) {   // go_ai_suppression::OnUse
        if (inst_.map != MAP_BLACKWING_LAIR) return false;   // (no instance data: the script answers false)
        if (go.goState == 1) {   // GO_STATE_READY: disable it (it rearms in tickMobsMisc)
            // As long as Broodlord Lashlayer is alive, the device rearms on a random timer from 30 s to 2 min;
            // after his death it does not rearm for the instance's lifetime (a week, upstream).
            const bool lashlayerDone = instData(2) == 3 || scriptedBossLocked(NPC_LASHLAYER) || allSpawnsDead(NPC_LASHLAYER);
            MobAux& a = mobs_[go.guid];
            a.stage = 1;
            a.t = nowMs + (lashlayerDone ? 7u * 24u * 3600u * 1000u : (30u + rng_.below(91)) * 1000u);
            go.goFlags |= GO_FLAG_IN_USE;
            setObjectState(go, 0);   // GO_STATE_ACTIVE
            go.goLootState = 0;      // GO_READY
        }
        return true;
    }
    if (go.entry == GO_HEROD_LEVER) {   // go_herod_leverAI::OnUse: the nearest Herod door within 40 yd
        if (Entity* door = nearestGo(GO_HEROD_DOOR, go.x, go.y, 40.0f)) {
            if (door->goLootState == 0 || door->goLootState == 2) {   // GO_READY / GO_JUST_DEACTIVATED: UseDoorOrButton
                door->goFlags |= GO_FLAG_IN_USE;
                setObjectState(*door, door->goState ? 0 : 1);
                door->goLootState = 1;   // GO_ACTIVATED (the door's autoClose is 0: it stays as the lever left it)
                door->goCooldownMs = 0;
            } else {   // ResetDoorOrButton
                door->goFlags &= ~GO_FLAG_IN_USE;
                setObjectState(*door, door->goState ? 0 : 1);
                door->goLootState = 2;   // GO_JUST_DEACTIVATED (back to GO_READY on the next tick, as upstream)
                door->goCooldownMs = 0;
            }
        }
        return true;
    }
    return false;
}

// a trap's trigger (GameObject::Use by the one who stepped in): the Transpolyporters need the fuse
bool World::mobsTrapBlocked(const Entity& trap, const Entity& who) const {
    if (trap.entry != GO_TRANSPOLYPORTER && trap.entry != GO_TRANSPOLYPORTER_BB) return false;
    return !(who.self && hasItemInBags(ITEM_TRANSPOLYPORTER_FUSE));
}

void World::mobsMiscSpellHit(Entity& target, uint32_t spell, uint32_t nowMs) {
    if (target.entry == NPC_TOTEM_GLEBE && spell != SPELL_BUFF_GLEBE_PASSIVE && spell != SPELL_BUFF_GLEBE) {
        removeAurasOf(target, spell, nowMs);
        removeAurasOf(target, SPELL_BUFF_GLEBE, nowMs);
    }
}

void World::tickMobsMisc(uint32_t nowMs) {
    for (Entity& o : goPool_) {
        if (!o.used) continue;   // (every game object carries dead=true: the loot code's "a corpse may be looted")
        if (o.entry == GO_HEROD_DOOR && o.goLootState == 2) o.goLootState = 0;   // GO_JUST_DEACTIVATED -> GO_READY
        if (o.entry == GO_BAY_OF_STORMS) {   // go_bay_of_stormsAI: first anim after 1 s, then every 3-8 s, cycling 0,1,2
            MobAux& a = mobs_[o.guid];
            if (a.stage == 0) { a.stage = 1; a.t = nowMs + 1000; a.t2 = 0; }
            else if (nowMs >= a.t) {
                emit(SimEvent::GameObjectCustomAnim, o.guid, 0, a.t2, 0, 0, 0);
                a.t2 = (a.t2 + 1) % 3;
                a.t = nowMs + 3000 + rng_.below(5001);
            }
            continue;
        }
        if (o.entry == GO_SUPPRESSION) {   // go_ai_suppression::UpdateAI: the fume timer
            MobAux& a = mobs_[o.guid];
            if (a.stage == 0) { a.stage = 1; a.t = nowMs + rng_.below(5001); }   // urand(0, 5 s) at spawn
            else if (nowMs >= a.t) {
                if (o.goState == 1) {   // GO_STATE_READY: vent (the animation and the trap spell)
                    emit(SimEvent::GameObjectCustomAnim, o.guid, 0, 0, 0, 0, 0);
                    const GoTemplate* t = data_ ? data_->gameObject(o.entry) : nullptr;
                    if (t && t->data[3] && data_->spellInfo(t->data[3]))
                        castSpell(o, t->data[3], 0, nullptr, nowMs, true, 0);
                } else {   // disabled long enough: it rearms
                    o.goFlags &= ~GO_FLAG_IN_USE;
                    setObjectState(o, 1);   // GO_STATE_READY
                }
                a.t = nowMs + 5000;
            }
            continue;
        }
        uint32_t life = 0;
        if (o.entry == GO_CONTAINMENT_COFFER) life = 20000;
        else if (o.entry == GO_UNFORGED_SEAL || o.entry == GO_FORGED_SEAL) life = 180000;
        if (!life) continue;
        MobAux& a = mobs_[o.guid];
        if (a.stage == 0) { a.stage = 1; a.t = nowMs + life; }
        else if (a.stage == 1 && nowMs >= a.t) {   // Despawn() / Delete()
            a.stage = 2;
            if (o.goSpawn >= 0) objectGone(o, nowMs); else o.despawnMs = nowMs + 1;
            mobs_.erase(o.guid);
            break;   // (the pool changed under us: the rest next tick)
        }
    }
    // mob_annora: invisible and immune until no living 7078 scorpion stands within 30 yd, then she shows and walks out
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || e.entry != NPC_ANNORA) continue;
        MobAux& a = mobs_[e.guid];
        if (!e.alive()) { a.stage = 0; continue; }   // a respawn gets a fresh AI upstream: hidden again
        if (a.stage == 0) {   // AnnoraAI's constructor
            a.stage = 1;
            e.hidden = true;   // VISIBILITY_OFF
            e.unitFlags |= FLAG_IMMUNE_TO_PLAYER | FLAG_IMMUNE_TO_NPC;
            emit(SimEvent::UnitField, e.guid, 0, UF_FLAGS, (int32_t)e.unitFlags, 0, 0);
            emit(SimEvent::Vanish, e.guid, 0, 0, 0);
        } else if (a.stage == 1) {
            bool scorpionAlive = false;
            for (const Entity& s : pool_)
                if (s.used && s.objType == 3 && s.entry == NPC_ANNORA_SCORPION && s.alive() &&
                    std::hypot(s.x - e.x, s.y - e.y) <= 30.0f) { scorpionAlive = true; break; }
            if (!scorpionAlive) {
                a.stage = 2;
                e.hidden = false;   // VISIBILITY_ON (the immune flags stay, as upstream: the script never clears them)
                emit(SimEvent::Appear, e.guid, 0, 0, 0);
                Brain& b = brain(e, nowMs);
                b.scriptMove = 1; b.scriptX = -164.3657f; b.scriptY = 210.7687f; b.scriptZ = -49.572f; b.scriptHasZ = true;
                b.runMode = 0;   // she walks out
            }
        } else if (a.stage == 2) {   // arrived: the script move ends and she is a plain creature again
            Brain& b = brain(e, nowMs);
            if (b.scriptMove == 2) { b.scriptMove = 0; a.stage = 3; }
        }
    }
}

}  // namespace offline
}  // namespace w3n
