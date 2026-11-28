// offline_kalimdor.cpp - the Kalimdor audit's ports of vMaNGOS C++ scripts.
//
//   Silithus wind stones (scripts/kalimdor/silithus/silithus.cpp go_wind_stoneAI): a Lesser Wind Stone summons a
//   Templar, a Wind Stone a Duke, a Greater Wind Stone a Lord (royal) - at random, or the one a Crest / Signet / Scepter
//   of Beckoning names. The summon spells (Summon Templar Random 24734 ...) take the Twilight Trappings, the Medallion of
//   Station and the Ring of Lordship as reagents and activate the stone (SPELL_EFFECT_ACTIVATE_OBJECT); the stone goes,
//   the elemental rises facing you, speaks, and attacks 8 s later. Using a stone not dressed as a cultist (the three
//   Twilight Trappings pieces worn) brings Abyssal Punishment.
//   The stones' gossip comes from a newer vMaNGOS database than the 2021 dump the pack uses (whose ScriptName
//   go_pierre_vents no longer exists), so its options are built here. In-house: the worn set pieces go to the bags when
//   an option is chosen (in the original you take them off with the dialog open), so they can be the reagents.
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t kMantle = 20406, kRobe = 20407, kCowl = 20408, kMedallion = 20422, kRingOfLordship = 20451;
constexpr uint32_t SPELL_ABYSSAL_PUNISHMENT = 24803;
constexpr uint32_t UF_FLAGS = 46, FLAG_IMMUNE_TO_PLAYER = 0x100u;

struct StoneOption { uint32_t item, spell; const char* text; };
// (Crest / Signet / Scepter of Beckoning: Fire, Thunder, Stone, Water)
constexpr StoneOption kTemplarOpts[4] = {{20416, 24744, "Summon the Crimson Templar (Crest of Beckoning: Fire)"},
                                         {20418, 24756, "Summon the Hoary Templar (Crest of Beckoning: Thunder)"},
                                         {20419, 24758, "Summon the Earthen Templar (Crest of Beckoning: Stone)"},
                                         {20420, 24760, "Summon the Azure Templar (Crest of Beckoning: Water)"}};
constexpr StoneOption kDukeOpts[4] = {{20432, 24765, "Summon the Duke of Cynders (Signet of Beckoning: Fire)"},
                                      {20433, 24768, "Summon the Duke of Zephyrs (Signet of Beckoning: Thunder)"},
                                      {20435, 24770, "Summon the Duke of Shards (Signet of Beckoning: Stone)"},
                                      {20436, 24772, "Summon the Duke of Fathoms (Signet of Beckoning: Water)"}};
constexpr StoneOption kRoyalOpts[4] = {{20447, 24786, "Summon Prince Skaldrenox (Scepter of Beckoning: Fire)"},
                                       {20448, 24788, "Summon High Marshal Whirlaxis (Scepter of Beckoning: Thunder)"},
                                       {20449, 24789, "Summon Baron Kazum (Scepter of Beckoning: Stone)"},
                                       {20450, 24790, "Summon Lord Skwol (Scepter of Beckoning: Water)"}};
}  // namespace

int World::windStoneTier(uint32_t entry) const {
    switch (entry) {
        case 180456: case 180518: case 180529: case 180544: case 180549: case 180564: return 0;   // Lesser Wind Stone
        case 180461: case 180534: case 180554: return 1;                                           // Wind Stone
        case 180466: case 180539: case 180559: return 2;                                           // Greater Wind Stone
        default: return -1;
    }
}

bool World::wearsTwilightTrappings() const {
    const CharacterProfile& p = profiles_[0];
    bool m = false, r = false, c = false;
    for (uint32_t e : p.equipment) { m = m || e == kMantle; r = r || e == kRobe; c = c || e == kCowl; }
    return m && r && c;
}

std::vector<World::StoneChoice> World::windStoneOptions(const Entity& stone) const {
    std::vector<StoneChoice> out;
    const int tier = windStoneTier(stone.entry);
    if (tier < 0) return out;
    const CharacterProfile& p = profiles_[0];
    auto has = [&](uint32_t item) {
        if (countPlayerItem(item)) return true;
        for (uint32_t e : p.equipment) if (e == item) return true;
        return false;
    };
    if (tier >= 1 && !has(kMedallion)) return out;        // a Duke: the Medallion of Station
    if (tier >= 2 && !has(kRingOfLordship)) return out;   // a Lord: the Ring of Lordship too
    static const uint32_t kRandom[3] = {24734, 24763, 24784};
    static const char* kRandomText[3] = {"Summon a random Templar", "Summon a random Duke", "Summon a random Lord"};
    out.push_back({kRandom[tier], kRandomText[tier]});
    const StoneOption* opts = tier == 0 ? kTemplarOpts : tier == 1 ? kDukeOpts : kRoyalOpts;
    for (int i = 0; i < 4; ++i)
        if (has(opts[i].item)) out.push_back({opts[i].spell, opts[i].text});
    return out;
}

bool World::windStonePunish(Entity& stone, uint32_t nowMs) {
    if (!player_ || wearsTwilightTrappings()) return false;
    // Abyssal Punishment (the stone's trap 180502 casts it): 1388-1613 fire damage, from the stone
    const int32_t dmg = 1388 + (int32_t)rng_.below(226);
    emit(SimEvent::CastFinished, stone.guid, player_->guid, SPELL_ABYSSAL_PUNISHMENT, 0, 0);
    engineDamage(stone, *player_, dmg, SPELL_ABYSSAL_PUNISHMENT, 2, nowMs, 0, false);
    return true;
}

uint8_t World::windStoneSelect(Entity& stone, uint32_t spell, uint32_t nowMs) {
    if (!player_ || windStoneTier(stone.entry) < 0) return 28;
    bool offered = false;
    for (const StoneChoice& c : windStoneOptions(stone)) offered = offered || c.spell == spell;
    if (!offered) return 28;
    // (in-house: the disguise comes off into the bags so its pieces can be the spell's reagents)
    CharacterProfile& p = profiles_[0];
    for (size_t s = 0; s < p.equipment.size(); ++s) {
        const uint32_t e = p.equipment[s];
        if (e != kMantle && e != kRobe && e != kCowl && e != kMedallion && e != kRingOfLordship) continue;
        if (p.bagCount >= 16) break;
        BagItem& b = p.bag[p.bagCount];
        b = BagItem();
        b.entry = e;
        b.count = 1;
        b.slot = p.bagCount;
        ++p.bagCount;
        p.equipment[s] = 0;
    }
    recomputeGear();
    emit(SimEvent::ItemGained, player_->guid, 0, 0, 0, 0, 0xFF);   // (the bags and the worn items changed)
    scriptCast_ = true;   // (the stone's gossip casts it: not a spell of the book)
    const uint8_t r = castSpell(*player_, spell, stone.guid, nullptr, nowMs, false, 0);
    scriptCast_ = false;
    return r;
}

// SPELL_EFFECT_ACTIVATE_OBJECT on a wind stone: go_wind_stoneAI::OnActivateBySpell
bool World::windStoneActivated(Entity& stone, uint32_t spell, const Entity& caster, uint32_t nowMs) {
    if (windStoneTier(stone.entry) < 0) return false;
    static const uint32_t kTemplars[4] = {15209, 15211, 15212, 15307}, kDukes[4] = {15206, 15207, 15208, 15220},
                          kRoyals[4] = {15203, 15204, 15205, 15305};
    uint32_t npc = 0;
    switch (spell) {
        case 24734: npc = kTemplars[rng_.below(4)]; break;
        case 24763: npc = kDukes[rng_.below(4)]; break;
        case 24784: npc = kRoyals[rng_.below(4)]; break;
        case 24744: npc = 15209; break; case 24756: npc = 15212; break; case 24758: npc = 15307; break; case 24760: npc = 15211; break;
        case 24765: npc = 15206; break; case 24768: npc = 15220; break; case 24770: npc = 15208; break; case 24772: npc = 15207; break;
        case 24786: npc = 15203; break; case 24788: npc = 15204; break; case 24789: npc = 15205; break; case 24790: npc = 15305; break;
        default: return false;
    }
    float x = stone.x, y = stone.y, z = stone.z, o = stone.o;
    switch (stone.entry) {   // (vMaNGOS: guessed / sniffed spots in front of three of the stones)
        case 180461: x = -7927.48f; y = 1935.30f; z = 5.61f; o = 4.76475f; break;
        case 180534: x = -6998.52f; y = 1223.02f; z = 9.16f; o = 4.76475f; break;
        case 180554: x = -6716.82f; y = 1674.36f; z = 8.51f; o = 4.76475f; break;
        default: break;
    }
    if (Entity* c = summonCreature(npc, x, y, z, o, 60000, nowMs)) {
        c->unitFlags |= FLAG_IMMUNE_TO_PLAYER;
        c->reactState = 0;   // (it waits the 8 s)
        emit(SimEvent::UnitField, c->guid, 0, UF_FLAGS, (int32_t)c->unitFlags, 0, 0);
        brain(*c, nowMs);
        WindSummon w;
        w.guid = c->guid;
        w.caster = caster.guid;
        w.t0 = nowMs;
        w.text = npc == 15209 || npc == 15211 || npc == 15212 || npc == 15307 ? 0u : npc == 15206 || npc == 15207 || npc == 15208 || npc == 15220 ? 1u : 2u;
        windSummons_.push_back(w);
    }
    objectGone(stone, nowMs);   // (me->Despawn(): back after its respawn time)
    return true;
}

void World::tickWindSummons(uint32_t nowMs) {
    for (size_t i = 0; i < windSummons_.size();) {
        WindSummon& w = windSummons_[i];
        Entity* c = entity(w.guid);
        if (!c || !c->alive()) { windSummons_.erase(windSummons_.begin() + (long)i); continue; }
        Entity* who = entity(w.caster);
        if (w.stage == 0 && nowMs - w.t0 >= 1500) {   // it turns to the one who called it ...
            if (who) { c->o = std::atan2(who->y - c->y, who->x - c->x); c->netMoveState = 1; }
            w.stage = 1;
        }
        if (w.stage == 1 && nowMs - w.t0 >= 1600) {   // ... speaks ...
            static const int32_t kTexts[3][4] = {{10686, 10694, 10695, 10696}, {10801, 10802, 10803, 10804}, {10805, 10806, 10807, 10810}};
            aiSay(*c, kTexts[w.text][rng_.below(4)], -1, who);
            w.stage = 2;
        }
        if (w.stage == 2 && nowMs - w.t0 >= 8000) {   // ... and attacks
            c->unitFlags &= ~FLAG_IMMUNE_TO_PLAYER;
            c->reactState = 2;
            emit(SimEvent::UnitField, c->guid, 0, UF_FLAGS, (int32_t)c->unitFlags, 0, 0);
            if (who && who->alive()) { c->victim = c->target = who->guid; c->aiState = 1; addThreat(*c, who->guid, 1); }
            w.stage = 3;
        }
        // TEMPSUMMON_TIMED_OR_DEAD_DESPAWN: the minute runs only out of combat
        if (c->victim || c->threatCount) c->despawnMs = nowMs + 60000;
        ++i;
    }
}

}  // namespace offline
}  // namespace w3n
