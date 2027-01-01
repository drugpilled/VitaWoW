// offline_mobs_misc.cpp - small object and totem scripts of the open world (vMaNGOS ScriptNames with no engine code):
//   go_containment_coffer (122088: gone after 20 s), go_unforged_seal / go_forged_seal (Dustwallow, Emberstrife's seals: gone
//   on use / after 3 min), go_door_lever_dm (Deadmines: the lever does nothing while the Iron Clad Door stands open),
//   go_transpolyporter (Gnomish Transpolyporters: only with a Transpolyporter Fuse - item 9173 - in the bags),
//   TotemGlebe (the Totem of Glebe shrugs off every aura but its own buff).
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
        if (!o.used || o.dead) continue;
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
}

}  // namespace offline
}  // namespace w3n
