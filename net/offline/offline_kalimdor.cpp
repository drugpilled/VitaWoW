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
        const int fv = freeVSlot();
        if (fv < 0 || p.bagCount >= kMaxBag) break;
        BagItem& b = p.bag[p.bagCount];
        b = BagItem();
        b.entry = e;
        b.count = 1;
        b.slot = (uint8_t)fv;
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

namespace w3n {
namespace offline {

// ---------------------------------------------------------------- followers (ScriptedFollowerAI)
//   Tooga (tanaris.cpp npc_tooga: to Torta, his lines on the way, their talk at the end), Shay Leafrunner (feralas.cpp
//   npc_shay_leafrunner: wanders off every minute until Shay's Bell calls her back; to Rockbiter), Ringo (ungoro_crater.cpp
//   npc_ringo: faints every 1-2 min until Spraggle's Canteen revives him; to Spraggle, their talk), Kerlonian Evershade
//   (darkshore.cpp npc_kerlonian: falls asleep until the Horn of Awakening; to Liladris). A follower that dies, or whose
//   leader goes past 100 yd, fails the quest and goes home.
namespace {
enum : uint8_t { F_TOOGA = 0, F_SHAY, F_RINGO, F_KERLONIAN, F_MIST, F_KERNOBEE, F_KINDAL };
struct FollowerDef { uint8_t kind; uint32_t npc, quest, target; float reach, followDist, tx = 0, ty = 0; };   // (target 0: the point tx, ty; npc 0: the quest's giver, whoever she is)
constexpr FollowerDef kFollowers[] = {
    {F_TOOGA, 5955, 1560, 6015, 5.0f, 2.5f},
    {F_SHAY, 7774, 2845, 7765, 20.0f, 5.0f},
    {F_RINGO, 9999, 4491, 9997, 5.0f, 2.5f},
    {F_KERLONIAN, 11218, 5321, 11219, 25.0f, 2.5f},
    {F_MIST, 3568, 938, 3519, 10.0f, 2.5f},   // (npc_mist: to Sentinel Arynia Cloudsbreak)
    {F_KERNOBEE, 7850, 2904, 0, 6.0f, 2.5f, -330.92f, -3.03f},   // EK audit: Gnomeregan's npc_kernobee, out of the Clockwerk Run
    {F_KINDAL, 0, 2969, 0, 0.0f, 2.5f},   // pack4: npc_kindal_moonweaver - no destination; the sprite darters decide (tickKindal)
};
constexpr uint32_t SPELL_SHAYS_BELL = 11402, SPELL_REVIVE_RINGO = 15591, SPELL_AWAKEN = 17536;
template <size_t N> int32_t pick(Rng& r, const int32_t (&a)[N]) { return a[r.below((uint32_t)N)]; }
}  // namespace

World::FollowerRun* World::followerOf(uint64_t guid) {
    for (FollowerRun& f : followers_) if (f.npc == guid) return &f;
    return nullptr;
}

// QuestComplete_npc_terenthis (darkshore.cpp): handing in Escape Through Force / Stealth (994 / 995) to Terenthis summons
// Sentinel Selarin (TEMPSUMMON_TIMED_COMBAT_OR_DEAD_DESPAWN, 2 min, running) and lets the quest_end_script walk and
// speak him; one already within 40 yd (or a summon that fails) skips the script. How Big a Threat? (985): the script
// (Grimclaw) is skipped while one stands within 40 yd. True: the database script is not started.
bool World::klQuestRewardedPre(uint32_t quest, Entity* ender, uint32_t nowMs) {
    if (!ender || ender->objType != 3 || ender->entry != 3693) return false;   // npc_terenthis only
    if (quest == 994 || quest == 995) {
        if (nearestAlive(3694, ender->x, ender->y, 40.0f)) return true;
        Entity* sel = summonCreature(3694, 6409.01f, 381.597f, 13.7997f, 1.0f, 0, nowMs);
        if (!sel) return true;
        sel->summoner = ender->guid; sel->summonType = 9; sel->summonLifeMs = 120000;
        Brain& b = brain(*sel, nowMs); b.runMode = 1; b.pathRun = true;   // SetWalk(false)
        return false;
    }
    if (quest == 985) return nearestAlive(3695, ender->x, ender->y, 40.0f) != nullptr;
    return false;
}

void World::followerQuestAccepted(uint32_t quest, Entity* giver, uint32_t nowMs) {
    if (!giver || giver->objType != 3 || !giver->alive() || !player_ || followerOf(giver->guid)) return;
    for (const FollowerDef& d : kFollowers) {
        if (d.quest != quest || (d.npc && d.npc != giver->entry)) continue;
        FollowerRun f;
        f.npc = giver->guid; f.quest = quest; f.kind = d.kind; f.target = d.target; f.reach = d.reach; f.followDist = d.followDist;
        f.faction = giver->faction; f.npcFlags = giver->npcFlags;
        f.tx = d.tx; f.ty = d.ty;
        f.timer = nowMs + (d.kind == F_TOOGA ? 30000 + rng_.below(30000) : d.kind == F_SHAY ? 30000 : d.kind == F_RINGO ? 30000 + rng_.below(30000)
                                                                                                    : 10000 + rng_.below(35000));
        if (d.kind == F_SHAY) f.endAt = nowMs + 910000;   // (her despawn timer)
        if (d.kind == F_KINDAL) { f.paused = true; f.timer = nowMs + 3000; }   // SetFollowPaused(true), unpaused 3 s later
        followers_.push_back(f);
        giver->npcFlags = 0;
        emit(SimEvent::UnitField, giver->guid, 0, 147, 0, 0, 0);
        giver->faction = d.kind == F_KINDAL ? 231 : player_->faction;   // FACTION_ESCORTEE_KINDAL; else FACTION_ESCORT_*_PASSIVE
        emit(SimEvent::UnitField, giver->guid, 0, 35, (int32_t)giver->faction, 0, 0);
        if (giver->standState) setStandState(*giver, 0);
        if (d.kind == F_SHAY) aiSay(*giver, 3921, -1, player_);
        if (d.kind == F_KERLONIAN) aiSay(*giver, 6540, -1, player_);
        if (d.kind == F_KERNOBEE) aiSay(*giver, 3881, -1, player_);
        if (d.kind == F_KINDAL) {   // QuestAccept_npc_kindal_moonweaver
            giver->unitFlags &= ~0x200u;   // RemoveFlag(UNIT_FLAG_IMMUNE_TO_NPC): the cage's guards can reach her now
            emit(SimEvent::UnitField, giver->guid, 0, 46, (int32_t)giver->unitFlags, 0, 0);
            giver->sheathState = 0;   // SetSheath(SHEATH_STATE_UNARMED)
            aiSay(*giver, 4079, -1, player_);   // SAY_KINDAL_BEGIN
            kindalBegin(*giver, nowMs);
        }
        return;
    }
}

void World::followerEnd(FollowerRun& f, bool failed, uint32_t nowMs) {
    Entity* e = entity(f.npc);
    if (failed) failQuest(f.quest);
    if (e) {   // DisappearAndDie: gone until its database respawn time, then back at its spawn, itself
               // again (a summoned follower returns at once, as before)
        e->faction = f.faction;
        e->npcFlags = f.npcFlags;
        emit(SimEvent::UnitField, e->guid, 0, 35, (int32_t)e->faction, 0, 0);
        emit(SimEvent::UnitField, e->guid, 0, 147, (int32_t)e->npcFlags, 0, 0);
        if (e->standState) setStandState(*e, 0);
        removeAurasOf(*e, 25148, nowMs);   // Kerlonian's sleep does not outlast the follow
        if (e->alive()) {
            e->victim = e->target = 0; e->threatCount = 0;
            if (!despawnUntilRespawn(*e, nowMs)) {   // D4: a summoned follower returns whole (health, power, auras), as endEscort does
                respawn(*e, nowMs);
                brains_.erase(e->guid);
                chase_.erase(e->guid);
            }
        }
    }
    f.npc = 0;
}

bool World::followerMove(Entity& e, uint32_t nowMs) {
    FollowerRun* f = followerOf(e.guid);
    if (!f) return false;
    if (f->wandering) { moveToward(e, f->wx, f->wy, nowMs, 0.5f); return true; }
    if (f->moveX != 0 || f->moveY != 0) { moveToward(e, f->moveX, f->moveY, nowMs, 0.5f); return true; }
    if (f->paused || f->complete || !player_) { e.moving = false; return true; }
    const float d = f->followDist;
    const float tx = player_->x - std::cos(player_->o + 0.785f) * d, ty = player_->y - std::sin(player_->o + 0.785f) * d;
    if (std::hypot(e.x - tx, e.y - ty) > 1.5f) {
        const float saved = e.speed;
        e.speed = std::max(e.speed, player_->speed > 0 ? player_->speed : 7.0f);
        moveToward(e, tx, ty, nowMs, 0.5f);
        e.speed = saved;
    } else e.moving = false;
    return true;
}

void World::followerSpell(Entity& caster, uint32_t spell, uint32_t nowMs) {
    if (!caster.self || (spell != SPELL_SHAYS_BELL && spell != SPELL_REVIVE_RINGO && spell != SPELL_AWAKEN)) return;
    for (FollowerRun& f : followers_) {
        Entity* e = f.npc ? entity(f.npc) : nullptr;
        if (!e || !e->alive() || f.complete) continue;
        if (spell == SPELL_SHAYS_BELL && f.kind == F_SHAY && f.paused) {   // ResumeFollowing
            f.paused = false; f.wandering = false; f.recalled = true;
        } else if (spell == SPELL_REVIVE_RINGO && f.kind == F_RINGO && f.paused && std::hypot(e->x - caster.x, e->y - caster.y) < 30) {
            setStandState(*e, 0);   // ClearFaint
            static const int32_t kWake[4] = {5400, 5399, 5398, 5401};
            aiSay(*e, pick(rng_, kWake), -1, nullptr);
            f.paused = false;
        } else if (spell == SPELL_AWAKEN && f.kind == F_KERLONIAN && f.paused && std::hypot(e->x - caster.x, e->y - caster.y) < 30) {
            removeAurasOf(*e, 25148, nowMs);   // ClearSleeping
            setStandState(*e, 0);
            e->faction = player_->faction;
            emit(SimEvent::UnitField, e->guid, 0, 35, (int32_t)e->faction, 0, 0);
            aiSay(*e, 6612, -1, nullptr);
            f.paused = false;
        }
    }
}

void World::tickFollowers(uint32_t nowMs) {
    for (FollowerRun& f : followers_) {
        if (!f.npc) continue;
        Entity* e = entity(f.npc);
        if (!e || !e->alive()) {   // JustDied: the quest fails
            const bool kindal = f.kind == F_KINDAL;
            followerEnd(f, !f.complete, nowMs);
            if (kindal) { kindal_.clampRespawn = true; kindalCleanup(nowMs); }   // JustDied: SetRespawnTime(10)
            continue;
        }
        if (!player_) continue;
        const float dPlayer = std::hypot(e->x - player_->x, e->y - player_->y);
        if (f.endAt && nowMs >= f.endAt) { followerEnd(f, !f.complete, nowMs); continue; }
        // AssistPlayerInCombat (ScriptedFollowerAI: 100 yd, not the escortee's 40): what attacks the
        // player (or a companion / the player's pet) - busy or not, threat first, switch after.
        if (!f.complete && player_->alive() && e->stunnedUntilMs <= nowMs)
            for (Entity& o : pool_) {
                if (!o.used || o.objType != 3 || !o.alive() || !o.victim || o.petOwner || &o == e) continue;
                const Entity* vic = entity(o.victim);
                if (!vic || !(vic->self || vic->bot || vic->petOwner == player_->guid)) continue;
                if (std::hypot(o.x - e->x, o.y - e->y) > 100.0f || factionFriendly(e->faction, o.faction) ||
                    unitImmune(*e, o) || o.hidden || !lineOfSight(*e, o)) continue;   // never attack friendly
                if (!e->victim) e->victim = e->target = o.guid;
                addThreat(*e, o.guid, 1);
                break;
            }
        if (e->victim) continue;   // (fighting: the creature AI swings; it follows again after - and the
                                   // distance/quest abort below only runs out of combat, UpdateAI)
        // (FollowerAI::UpdateAI: the party too far - a companion in range counts, as a group member
        // does - or the quest no longer in progress: it gives up. Completed from outside (not at its
        // destination talk): it despawns instead of following forever.)
        bool inRange = dPlayer <= 100.0f;
        for (Entity* b : bots_) inRange = inRange || (b && std::hypot(e->x - b->x, e->y - b->y) <= 100.0f);
        // D4: FollowerAI::UpdateAI aborts on distance even in the complete/post-event state (only
        // the quest-status check is skipped once complete) - leaving the end talk behind despawns
        // the follower instead of letting it talk to nobody. No quest failure: it already credited.
        if (f.complete && !inRange) { followerEnd(f, false, nowMs); continue; }
        if (!f.complete && (!inRange || !questInLog(f.quest) || questComplete(f.quest))) {
            if (f.kind == F_KINDAL) {   // OnEscortFailed(false): her timer line, she goes, the quest itself is not failed
                aiSay(*e, 5285, -1, nullptr);   // SAY_KINDAL_FAIL_TIMER
                followerEnd(f, false, nowMs);
                kindalCleanup(nowMs);
            } else
                followerEnd(f, !inRange && questInLog(f.quest) && !questComplete(f.quest), nowMs);
            continue;
        }
        // the destination: the target creature within reach
        if (!f.complete && !f.post) {
            Entity* tgt = nullptr;
            for (Entity& o : pool_) if (f.target && o.used && o.objType == 3 && o.alive() && o.entry == f.target && std::hypot(o.x - e->x, o.y - e->y) <= f.reach) { tgt = &o; break; }
            if (f.kind == F_KERNOBEE && !f.target && std::hypot(f.tx - e->x, f.ty - e->y) <= f.reach) {   // (a point: Kernobee at the way out)
                questEventHappens(f.quest);
                aiSay(*e, 3929, -1, nullptr);
                f.complete = true; f.endAt = nowMs + 5000;
                f.moveX = -297.32f; f.moveY = -7.32f;
                continue;
            }
            if (tgt) {
                f.targetGuid = tgt->guid;
                questEventHappens(f.quest);   // GroupEventHappens
                f.paused = false; f.wandering = false;
                e->moving = false;
                if (f.kind == F_KERLONIAN) { aiSay(*e, 6643, -1, nullptr); f.complete = true; f.endAt = nowMs + 2500; }   // SetFollowComplete(): gone at the next follow check
                else if (f.kind == F_MIST) { f.complete = true; f.endAt = nowMs + 2500; }
                else if (f.kind == F_SHAY) {
                    aiSay(*e, 3917, -1, nullptr); aiSay(*tgt, 3922, -1, nullptr);
                    f.complete = true; f.endAt = nowMs + 30000;
                    f.moveX = tgt->x; f.moveY = tgt->y;
                } else { f.post = true; f.complete = true; f.step = 1; f.timer = nowMs + 1000; }
                continue;
            }
        }
        // the end talk
        if (f.post && nowMs >= f.timer) {
            Entity* tgt = entity(f.targetGuid);
            if (!tgt || !tgt->alive()) { followerEnd(f, false, nowMs); continue; }
            if (f.kind == F_TOOGA) {
                static const int32_t kTalk[6] = {2137, 2138, 2139, 2140, 2141, 2145};
                if (f.step <= 6) aiSay(f.step % 2 ? *e : *tgt, kTalk[f.step - 1], -1, nullptr);
                if (f.step == 6) { f.moveX = -7032.66f; f.moveY = -4906.20f; }   // (to the water)
                f.timer = nowMs + 5000;
                if (f.step == 7) { followerEnd(f, false, nowMs); continue; }
            } else if (f.kind == F_RINGO) {
                switch (f.step) {
                    case 1: aiSay(*e, 5402, -1, nullptr); f.timer = nowMs + 3000; break;
                    case 2: aiSay(*tgt, 5405, -1, nullptr); f.timer = nowMs + 5000; break;
                    case 3: aiSay(*e, 5403, -1, nullptr); f.timer = nowMs + 1000; break;
                    case 4: aiSay(*e, 5393, -1, nullptr); setStandState(*e, 3); f.timer = nowMs + 9000; break;
                    case 5: setStandState(*e, 0); f.timer = nowMs + 1000; break;
                    case 6: aiSay(*e, 5404, -1, nullptr); f.timer = nowMs + 3000; break;
                    case 7: aiSay(*tgt, 5406, -1, nullptr); f.timer = nowMs + 10000; break;
                    case 8: f.timer = nowMs + 5000; break;
                    default: followerEnd(f, false, nowMs); continue;
                }
            }
            ++f.step;
            continue;
        }
        if (f.complete) continue;
        // on the way: each one's habit
        if (f.kind == F_KINDAL && f.paused && nowMs >= f.timer) f.paused = false;   // the 3 s SetFollowPaused(false)
        else if (f.kind == F_TOOGA && nowMs >= f.timer) {
            static const int32_t kRand[8] = {2221, 2222, 2223, 2224, 2225, 2226, 2227, 2228};
            aiSay(*e, pick(rng_, kRand), -1, player_);
            f.timer = nowMs + 30000 + rng_.below(30000);
        } else if (f.kind == F_SHAY) {
            if (f.recalled && dPlayer <= 5.0f) {   // back with the one who rang
                static const int32_t kDone[3] = {3914, 3913, 3916};
                aiSay(*e, pick(rng_, kDone), -1, nullptr);
                f.recalled = false;
                f.timer = nowMs + 60000;
            } else if (!f.paused && !f.recalled && nowMs >= f.timer) {   // off she goes
                f.paused = true; f.wandering = true;
                aiSay(*e, 3918, -1, nullptr);
                static const int32_t kWander[4] = {3912, 3907, 3909, 3911};
                aiSay(*e, pick(rng_, kWander), -1, nullptr);
                const float a = (float)rng_.below(628) / 100.0f, r = 25.0f + (float)rng_.below(1500) / 100.0f;
                f.wx = e->x + std::cos(a) * r; f.wy = e->y + std::sin(a) * r;
                f.timer = 0xFFFFFFFFu;
            }
        } else if (f.kind == F_RINGO && !f.paused && nowMs >= f.timer) {   // SetFaint
            f.paused = true;
            static const int32_t kFaint[4] = {5396, 5397, 5394, 5395};
            aiSay(*e, pick(rng_, kFaint), -1, nullptr);
            setStandState(*e, 3);
            f.timer = nowMs + 60000 + rng_.below(60000);
        } else if (f.kind == F_KERLONIAN && !f.paused && nowMs >= f.timer) {   // SetSleeping
            f.paused = true;
            static const int32_t kEmote[3] = {6811, 6542, 6541}, kSay[4] = {6813, 6543, 6544, 6545};
            aiSay(*e, pick(rng_, kEmote), -1, nullptr);
            aiSay(*e, pick(rng_, kSay), -1, nullptr);
            setStandState(*e, 3);
            e->faction = 35;   // (asleep: nobody's enemy)
            emit(SimEvent::UnitField, e->guid, 0, 35, 35, 0, 0);
            castSpell(*e, 25148, e->guid, nullptr, nowMs, true, 0);
            f.timer = nowMs + 25000 + rng_.below(65000);
        }
    }
    followers_.erase(std::remove_if(followers_.begin(), followers_.end(), [](const FollowerRun& f) { return !f.npc; }), followers_.end());
}

// ---------------------------------------------------------------- Freedom for All Creatures (2969)
//   feralas.cpp npc_kindal_moonweaver (a FollowerAI, above) + npc_captured_sprite_darter: BeginEvent shuts the
//   cage door (143979) and arms every captured sprite darter (7997) within 40 yd of it. Opening the door lets
//   them out one by one (0-3 s apart): faction 10, then a run along one of eleven scripted paths (a start point,
//   then an end point) and gone - saved. A darter in a fight fights back (Mana Burn on a mana user) and only
//   runs on when free; evading steps it back a point. Six saved: GroupEventHappens, her success line, she
//   despawns and is back in 10 s. Six dead: the quest fails with her sprites line. Her death fails it too
//   (FollowerAI::JustDied, back in 10 s); leaving her 100 yd behind aborts with her timer line and does not
//   fail it. In-house: an abort or her death settles the darters where they stand (upstream they would run on
//   and could still credit a quest whose follower is gone).
namespace {
constexpr uint32_t NPC_CAPTURED_SPRITE_DARTER = 7997, GO_CAGE_DOOR = 143979, QUEST_FREEDOM = 2969;
constexpr uint32_t SPELL_MANA_BURN = 11981;
constexpr int32_t SAY_KINDAL_SUCCESS = 4080, SAY_KINDAL_FAIL_SPRITES = 4081;
constexpr uint8_t kSpritePath[11][2] = {{2, 3}, {2, 4}, {2, 5}, {0, 6}, {0, 7}, {0, 8}, {1, 6}, {1, 7}, {1, 8}, {1, 9}, {1, 10}};
constexpr float kSpritePoint[11][3] = {
    {-4531.78f, 807.50f, 59.92f}, {-4513.14f, 765.45f, 60.72f}, {-4529.44f, 825.49f, 60.51f},
    {-4563.52f, 877.13f, 61.07f}, {-4578.42f, 891.02f, 65.79f}, {-4592.71f, 890.61f, 69.11f},
    {-4582.46f, 751.20f, 49.65f}, {-4572.83f, 741.11f, 45.69f}, {-4557.85f, 730.01f, 45.57f},
    {-4529.02f, 706.96f, 60.70f}, {-4515.88f, 696.60f, 64.38f}};
}  // namespace

void World::kindalBegin(Entity& kindal, uint32_t nowMs) {
    kindal_ = KindalEvent();
    kindal_.kindal = kindal.guid;
    // GetClosestGameObjectWithEntry(GO_CAGE_DOOR, 100)
    Entity* gate = nullptr;
    float best = 100.0f;
    for (Entity& o : goPool_) {
        if (!o.used || o.entry != GO_CAGE_DOOR) continue;
        const float d = std::hypot(o.x - kindal.x, o.y - kindal.y);
        if (d <= best) { best = d; gate = &o; }
    }
    if (!gate) return;   // BeginEvent returns: she follows, but no darters are armed
    kindal_.active = true;
    kindal_.gate = gate->guid;
    setObjectState(*gate, 1);   // SetGoState(GO_STATE_READY): shut (the engine's 1 is closed/ready, 0 open/active)
    for (Entity& o : pool_) {
        if (!o.used || o.objType != 3 || !o.alive() || o.entry != NPC_CAPTURED_SPRITE_DARTER) continue;
        if (std::hypot(o.x - gate->x, o.y - gate->y) > 40.0f) continue;
        KindalEvent::Sprite s;
        s.guid = o.guid;
        s.path = (uint8_t)rng_.below(11);          // Reset: m_uiRunPath = urand(0, 10)
        s.runAt = rng_.below(3001);                // m_uiRunStart_Timer = urand(0, 3000), counted only while the door is open
        s.manaAt = nowMs + 3000 + rng_.below(3001);
        kindal_.sprites.push_back(s);
        o.unitFlags &= ~0x200u;   // RemoveFlag(UNIT_FLAG_IMMUNE_TO_NPC)
        emit(SimEvent::UnitField, o.guid, 0, 46, (int32_t)o.unitFlags, 0, 0);
        Brain& b = brain(o, nowMs);
        b.scriptMove = 0; b.idleMoving = false;   // Reset: it waits in the cage
        o.victim = o.target = 0; o.threatCount = 0;
    }
}

void World::kindalCleanup(uint32_t nowMs) {
    for (auto& s : kindal_.sprites) {
        if (Entity* e = entity(s.guid); e && e->alive()) {
            Brain& b = brain(*e, nowMs);
            b.scriptMove = 0; b.idleMoving = false;
            if (s.running) {   // its temporary faction (10) goes back to the template's
                if (const CreatureTemplate* t = data_ ? data_->creature(e->entry) : nullptr) setFactionOf(*e, t->faction);
                e->homeX = e->x; e->homeY = e->y; e->homeZ = e->z;
            }
        }
    }
    kindal_.sprites.clear();
    if (kindal_.clampRespawn) {
        if (Entity* k = entity(kindal_.kindal); k && k->dead && k->respawnAtMs > nowMs + 10000) {
            k->respawnAtMs = nowMs + 10000;
            kindal_.clampRespawn = false;
        }
    }
    if (!kindal_.clampRespawn) kindal_.active = false;
}

void World::tickKindal(uint32_t nowMs) {
    if (!kindal_.active) return;
    Entity* kindal = entity(kindal_.kindal);
    if (kindal_.clampRespawn && kindal && kindal->dead && kindal->respawnAtMs > nowMs + 10000) {
        kindal->respawnAtMs = nowMs + 10000;   // SetRespawnTime(10)
        kindal_.clampRespawn = false;
    }
    // EnterCombat: one of her aggro lines, on a new victim
    if (kindal && kindal->alive() && kindal->victim && kindal->victim != kindal_.lastVictim) {
        if (Entity* v = entity(kindal->victim)) aiSay(*kindal, 4122 + (int32_t)rng_.below(4), -1, v);
    }
    kindal_.lastVictim = kindal ? kindal->victim : 0;
    Entity* gate = kindal_.gate ? gameObject(kindal_.gate) : nullptr;
    const bool gateOpen = gate && gate->goState == 0;   // GO_STATE_ACTIVE
    bool spritesDone = true;
    for (auto& s : kindal_.sprites) {
        if (s.counted) continue;
        Entity* e = entity(s.guid);
        if (!e || !e->used) { s.counted = true; continue; }
        if (!e->alive()) {   // JustDied: SpriteDied, and the corpse is gone at once (ForcedDespawn(10))
            s.counted = true;
            e->despawnMs = nowMs + 1;
            if (++kindal_.died > 5 && kindal && kindal->alive()) {
                if (questInLog(QUEST_FREEDOM) && !questComplete(QUEST_FREEDOM) && !questFailed(QUEST_FREEDOM)) {
                    failQuest(QUEST_FREEDOM);
                    aiSay(*kindal, SAY_KINDAL_FAIL_SPRITES, -1, player_);
                }
                if (FollowerRun* f = followerOf(kindal_.kindal); f && !f->complete) {   // SetFollowComplete(false)
                    f->complete = true; f->paused = false; f->endAt = nowMs + 2500;
                }
            }
            continue;
        }
        spritesDone = false;
        Brain& b = brain(*e, nowMs);
        if (e->victim) {   // in a fight it stays and fights: Mana Burn on a mana user, melee otherwise (the AI swings)
            b.scriptMove = 0;
            if (Entity* v = entity(e->victim); v && v->powerType == 0 && nowMs >= s.manaAt) {   // POWER_MANA
                if (data_ && data_->spellInfo(SPELL_MANA_BURN) && castSpell(*e, SPELL_MANA_BURN, v->guid, nullptr, nowMs, false, 0) == 0)
                    s.manaAt = nowMs + 7000 + rng_.below(3001);
                else
                    s.manaAt = nowMs + 1000;
            }
            continue;
        }
        if (!s.running) {
            if (!gateOpen) continue;
            if (!s.armed) { s.armed = true; s.runAt = nowMs + s.runAt; }
            // the door is open: its 0-3 s timer runs down, then it goes (faction 10 first)
            if (nowMs < s.runAt) continue;
            s.running = true;
            setFactionOf(*e, 10);   // FACTION_ESCORTEE_SPRITE, temporary until respawn
            s.point = 0;
        }
        // running: start point, then end point, then saved (MovePoint; arrival is the next point)
        if (b.evading) { b.scriptMove = 0; continue; }   // EnterEvadeMode: home first, then the same point is re-issued
        if (s.point >= 2) continue;
        const float* pt = kSpritePoint[kSpritePath[s.path][s.point]];
        if (std::hypot(e->x - pt[0], e->y - pt[1]) <= 1.5f) {
            ++s.point;
            b.scriptMove = 0;
            if (s.point >= 2) {   // SpriteSaved, then ForcedDespawn
                s.counted = true;
                e->despawnMs = nowMs + 1;
                if (++kindal_.saved >= 6 && kindal && kindal->alive()) {
                    if (questInLog(QUEST_FREEDOM) && !questComplete(QUEST_FREEDOM) && !questFailed(QUEST_FREEDOM)) {
                        questEventHappens(QUEST_FREEDOM);   // GroupEventHappens
                        aiSay(*kindal, SAY_KINDAL_SUCCESS, -1, player_);
                    }
                    if (FollowerRun* f = followerOf(kindal_.kindal); f && !f->complete) {   // SetFollowComplete + EndEvent
                        f->complete = true; f->paused = false; f->endAt = nowMs + 2500;
                        kindal_.clampRespawn = true;
                    }
                }
            }
            continue;
        }
        b.scriptMove = 1; b.scriptX = pt[0]; b.scriptY = pt[1];
    }
    if (spritesDone && !followerOf(kindal_.kindal) && !kindal_.clampRespawn) kindal_.active = false;
}

}  // namespace offline
}  // namespace w3n

namespace w3n {
namespace offline {

// ---------------------------------------------------------------- objects whose use completes a quest event
//   The Un'Goro crystal pylons (go_northern / eastern / western_crystal_pylon: GOHello -> AreaExploredOrEventHappens
//   for The Northern / Eastern / Western Pylon while it is in the log).
void World::kalimdorObjectUse(const Entity& go) {
    kalimdorSummonUse(go, now_);
    uint32_t quest = 0;
    switch (go.entry) {
        case 164955: quest = 4285; break;   // Northern Crystal Pylon
        case 164957: quest = 4287; break;   // Eastern Crystal Pylon
        case 164956: quest = 4288; break;   // Western Crystal Pylon
        default: return;
    }
    if (questInLog(quest) && !questComplete(quest)) questEventHappens(quest);
}

}  // namespace offline
}  // namespace w3n

namespace w3n {
namespace offline {

// ---------------------------------------------------------------- scripted summons for quest items
//   Grenka Bloodscreech (thousand_needles.cpp event_test_of_endurance: the Harpy Foodstuffs used - three waves of
//   Screeching Harpies 15 s apart, then Grenka herself, fleeing at 15 %), the Hand of Iruxos Crystal (desolace.cpp:
//   a Demon Spirit), the Ghost Magnet (desolace.cpp go_ghost_magnetAI: for 2 min, eight Magrami Spectres drift to it
//   and turn hostile there, each one killed replaced), the Twilight Grove (duskwood.cpp at_twilight_grove: the
//   Twilight Corrupter for The Nightmare's Corruption).
namespace {
constexpr uint32_t NPC_GRENKA = 4490, NPC_SCREECHING_HARPY = 4100, NPC_DEMON_SPIRIT = 11876, NPC_MAGRAMI_SPECTRE = 11560,
                   NPC_TWILIGHT_CORRUPTER = 15625;
constexpr uint32_t GO_HARPY_FOODSTUFFS = 20447, GO_HAND_OF_IRUXOS = 176581, GO_GHOST_MAGNET = 177746;
constexpr uint32_t AT_TWILIGHT_GROVE = 4017, QUEST_NIGHTMARE_CORRUPTION = 8735;
constexpr float kHarpy[2][4] = {{-5587.69f, -1571.45f, 11.21f, 6.14f}, {-5589.63f, -1575.89f, 11.75f, 6.02f}};
}  // namespace

Entity* World::nearestOfEntry(uint32_t entry, float x, float y, float r) {
    Entity* best = nullptr; float bd = r;
    for (Entity& o : pool_)
        if (o.used && o.objType == 3 && o.alive() && o.entry == entry) { const float d = std::hypot(o.x - x, o.y - y); if (d <= bd) { bd = d; best = &o; } }
    return best;
}

void World::kalimdorSummonUse(const Entity& go, uint32_t nowMs) {
    if (!player_) return;
    if (go.entry == GO_HARPY_FOODSTUFFS && !grenka_.active && !nearestOfEntry(NPC_GRENKA, go.x, go.y, 100.0f)) {
        if (Entity* g = summonCreature(NPC_GRENKA, kHarpy[1][0], kHarpy[1][1], kHarpy[1][2], kHarpy[1][3], 60000, nowMs)) {   // TEMPSUMMON_TIMED_OR_DEAD_DESPAWN, MINUTE
            g->reactState = 0;
            g->hidden = true;   // (VISIBILITY_OFF until the third wave)
            emit(SimEvent::Vanish, g->guid, 0, 0, 0);
            grenka_ = GrenkaEvent();
            grenka_.active = true; grenka_.grenka = g->guid; grenka_.player = player_->guid; grenka_.nextMs = nowMs + 5000;
        }
    } else if (go.entry == GO_HAND_OF_IRUXOS) {
        if (Entity* d = summonCreature(NPC_DEMON_SPIRIT, -346.84f, 1765.13f, 138.39f, 5.91f, 120000, nowMs)) sendAt(*d, *player_);
    }
}

void World::kalimdorObjectSummoned(Entity& go, uint32_t nowMs) {
    if (go.entry != GO_GHOST_MAGNET) return;
    for (const GhostMagnet& m : magnets_)   // (another magnet working within 30 yd: this one draws nothing)
        if (const Entity* o = gameObject(m.go); o && o->used && std::hypot(o->x - go.x, o->y - go.y) < 30.0f && nowMs < m.untilMs) return;
    GhostMagnet m;
    m.go = go.guid; m.untilMs = nowMs + 120000; m.left = 8; m.nextMs = nowMs + 5000;
    magnets_.push_back(m);
    summonObject(177749, go.x, go.y, go.z, 0, 120000, nowMs);   // GO_GHOST_MAGNET_AURA, the 120 s swirl
}

void World::kalimdorAreaTrigger(uint32_t id, uint32_t nowMs) {
    if (id == AT_TWILIGHT_GROVE && player_ && questInLog(QUEST_NIGHTMARE_CORRUPTION) && !questComplete(QUEST_NIGHTMARE_CORRUPTION) &&
        !nearestOfEntry(NPC_TWILIGHT_CORRUPTER, player_->x, player_->y, 350.0f))
        summonCreature(NPC_TWILIGHT_CORRUPTER, -10335.9f, -489.051f, 50.6233f, 2.59373f, 0, nowMs);   // (TEMPSUMMON_DEAD_DESPAWN)
    // pack4: at_irontree_wood (felwood.cpp) - a hunter with The Ancient Leaf (7632) complete (the leaf
    // itself is the whole quest) calls the three Ancients for ten minutes; Vartrus takes the leaf.
    // Upstream checks only Hastat within 100 yd before summoning all three again.
    if (id == 3587 && player_ && profiles_[0].cls == 3 && questInLog(7632) && questComplete(7632) &&
        !nearestOfEntry(14526, player_->x, player_->y, 100.0f)) {
        summonCreature(14524, 6194.55f, -1176.35f, 369.056f, 1.1098f, 600000, nowMs);    // Vartrus the Ancient
        summonCreature(14525, 6197.12f, -1135.42f, 366.31f, 5.28025f, 600000, nowMs);    // Stome the Ancient
        summonCreature(14526, 6245.91f, -1165.98f, 366.325f, 2.60598f, 600000, nowMs);   // Hastat the Ancient
    }
}

void World::tickKalimdorSummons(uint32_t nowMs) {
    if (kindal_.active) tickKindal(nowMs);   // pack4: Freedom for All Creatures' darters
    // Grenka's waves
    if (grenka_.active) {
        Entity* g = entity(grenka_.grenka);
        Entity* pl = entity(grenka_.player);
        if (!g || !g->alive()) { grenka_.active = false; }
        else {
            // D4: timed-or-dead - the 60 s counts only out of combat and resets in it, for Grenka
            // (once she shows herself and fights) and for each harpy. Before the third wave she is
            // not in combat, so a player who is dead or gone at the reveal loses her at 60 s.
            if (g->victim && g->despawnMs && g->despawnMs < nowMs + 60000) g->despawnMs = nowMs + 60000;
            for (uint64_t hg : grenka_.harpies)
                if (Entity* h = entity(hg); h && h->alive() && h->victim && h->despawnMs && h->despawnMs < nowMs + 60000)
                    h->despawnMs = nowMs + 60000;
            if (grenka_.wave < 3 && nowMs >= grenka_.nextMs) {
                auto harpy = [&](int i) {
                    if (Entity* h = summonCreature(NPC_SCREECHING_HARPY, kHarpy[i][0], kHarpy[i][1], kHarpy[i][2], kHarpy[i][3], 60000, nowMs)) {
                        grenka_.harpies.push_back(h->guid);
                        h->lootCount = 0; h->noLoot = true;   // (SummonedCreatureJustDied: loot.clear())
                        if (pl && pl->alive()) sendAt(*h, *pl);
                    }
                };
                if (grenka_.wave == 0) harpy(0);
                else if (grenka_.wave == 1) { harpy(0); harpy(1); }
                else {
                    harpy(0);
                    g->hidden = false;   // she shows herself and comes
                    g->reactState = 2;
                    emit(SimEvent::Appear, g->guid, 0, 0, 0);
                    if (pl && pl->alive()) sendAt(*g, *pl);
                }
                ++grenka_.wave;
                grenka_.nextMs = nowMs + 15000;
            }
            if (!grenka_.fled && g->victim && g->hp < (int32_t)g->maxHp * 15 / 100) {   // DoFlee at 15 %
                grenka_.fled = true;
                Brain& b = brain(*g, nowMs);
                b.fleeUntilMs = nowMs + 8000;
            }
        }
    }
    // the ghost magnets
    for (GhostMagnet& m : magnets_) {
        const Entity* go = gameObject(m.go);
        const bool on = go && go->used && nowMs < m.untilMs;
        auto spawnSpectre = [&]() {
            const float a = (float)rng_.below(628) / 100.0f, r = (float)rng_.below(4000) / 100.0f;   // GetRandomPoint(40)
            if (Entity* s = summonCreature(NPC_MAGRAMI_SPECTRE, go->x + std::cos(a) * r, go->y + std::sin(a) * r, go->z, 0, 120000, nowMs)) {
                s->reactState = 0;   // (the blue aura: drifting, harmless)
                if (data_ && data_->spellInfo(17327)) castSpell(*s, 17327, s->guid, nullptr, nowMs, true, 0);   // SPELL_BLUE_AURA
                Brain& b = brain(*s, nowMs);
                b.idleMoving = true; b.idleX = go->x; b.idleY = go->y;
                m.spectres.push_back({s->guid, nowMs + 5000 + rng_.below(4000)});   // curseTimer = urand(5000, 9000)
            }
        };
        if (on && m.left > 0 && nowMs >= m.nextMs) { spawnSpectre(); --m.left; m.nextMs = nowMs + 3000 + rng_.below(5000); }
        // D4: a dead spectre is replaced 20 s after its death (UpdateAI_corpse's corpseTimer), and
        // only if the magnet is still working then; the replacement does not spend a spawn slot.
        for (size_t i = 0; i < m.replaceAt.size();) {
            if (nowMs < m.replaceAt[i]) { ++i; continue; }
            m.replaceAt.erase(m.replaceAt.begin() + (long)i);
            if (on) spawnSpectre();
        }
        for (size_t i = 0; i < m.spectres.size();) {
            Entity* s = entity(m.spectres[i].guid);
            if (!s || !s->alive()) {
                m.spectres.erase(m.spectres.begin() + (long)i);
                if (s) m.replaceAt.push_back(nowMs + 20000);   // it died here; a vanished one schedules nothing
                continue;
            }
            if (s->victim && s->despawnMs && s->despawnMs < nowMs + 120000) s->despawnMs = nowMs + 120000;   // timed-or-dead
            if (s->reactState == 0 && go && std::hypot(s->x - go->x, s->y - go->y) < 4.0f) {   // turnGreen: at the magnet, hostile
                s->reactState = 2;
                s->faction = 16;   // FACTION_ENNEMY
                emit(SimEvent::UnitField, s->guid, 0, 35, 16, 0, 0);
                removeAurasOf(*s, 17327, nowMs);
                if (data_ && data_->spellInfo(18951)) castSpell(*s, 18951, s->guid, nullptr, nowMs, true, 0);   // SPELL_GREEN_AURA
                s->homeX = s->x; s->homeY = s->y; s->homeZ = s->z;
            }
            // npc_magrami_spetreAI::UpdateAI: Curse of the Fallen Magram on its victim
            if (s->victim && nowMs >= m.spectres[i].curseAt) {
                if (Entity* v = entity(s->victim); v && v->alive()) {
                    if (hasAura(*v, 18159)) m.spectres[i].curseAt = nowMs + 5000;
                    else if (castSpell(*s, 18159, v->guid, nullptr, nowMs, false, 0) == 0)
                        m.spectres[i].curseAt = nowMs + 15000 + rng_.below(6000);   // urand(15000, 21000)
                    else m.spectres[i].curseAt = nowMs + 1000;   // DoCastSpellIfCan failed: try again shortly
                } else m.spectres[i].curseAt = nowMs + 5000;
            }
            ++i;
        }
    }
    magnets_.erase(std::remove_if(magnets_.begin(), magnets_.end(), [&](const GhostMagnet& m) {
        const Entity* go = gameObject(m.go);
        return (!go || !go->used || nowMs >= m.untilMs) && m.spectres.empty(); }), magnets_.end());
}

}  // namespace offline
}  // namespace w3n
