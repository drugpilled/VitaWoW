// offline_mobs.cpp - quest NPCs and objects of the open world that vMaNGOS scripts (ScriptNames) drive and the engine
// had no code for (docs/PARITY_SCRIPTS_TRIAGE.md):
//   go_beached_quest (Darkshore: accepting quests 4722-4733 hands the beached creature's item), go_panther_cage
//   (Thousand Needles: the cage opened during quest 5151 lets the Enraged Panther out at the player),
//   npc_screecher_spirit (Feralas: gossip credit, then unselectable), npc_henze_faulk / npc_narm_faulk (lie dead; Symbol
//   of Life stands them up, a line, they lie down again after 2 min), mob_yenniku (Stranglethorn: Yenniku's Release
//   stuns him, friendly, for 60 s), go_dusty_rug (Hillsbrad: the quest reward sends the captured farmers to the keg),
//   go_corrupted_plant (Felwood: the quest reward swaps the plant for its cleansed twin), npc_threshwackonator
//   (Darkshore follower: gossip starts it, it turns on the player at Gelkak), go_foulweald_totem_mound +
//   npc_enraged_foulweald (Ashenvale King of the Foulweed), npc_shahram (blessing / curse of Shahram).
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t UF_FLAGS = 46, UF_FACTION = 35, UF_EMOTE = 79;
constexpr uint32_t FLAG_SPAWNING = 0x2u, FLAG_IMMUNE_TO_PLAYER = 0x100u, FLAG_NOT_SELECTABLE = 0x02000000u;
constexpr uint8_t F_THRESH = 250;   // a FollowerRun kind of its own (tickFollowers gives it no habit)

constexpr uint32_t NPC_HENZE = 6172, NPC_NARM = 6177, NPC_YENNIKU = 2530, NPC_SCREECHER = 8612, NPC_PANTHER = 10992,
                   NPC_FARMER = 2284, NPC_SHAHRAM = 10718, NPC_THRESH = 6669, NPC_GELKAK = 6667,
                   NPC_FOULWEALD = 12921, NPC_MURGUT = 12918;
constexpr uint32_t GO_PANTHER_CAGE = 176195, GO_DUSTY_RUG = 1728, GO_KEG = 1729, GO_KEG_SMOKE = 1730,
                   GO_KARANG_BANNER = 178205, GO_KARANG_LIGHT = 178207, GO_MOUND = 178206;
constexpr uint32_t SPELL_SYMBOL_OF_LIFE = 8593, SPELL_YENNIKU_RELEASE = 3607, SPELL_CORRUPTED_STRENGTH = 6821,
                   SPELL_BANNER_1 = 20786, SPELL_BANNER_2 = 20783;
constexpr uint32_t EVENT_KING_OF_THE_FOULWEALD = 6721;
constexpr float kFoulwealdSpawn[4][3] = {{2237.48f, -1524.45f, 89.7827f}, {2202.16f, -1544.48f, 87.796f},
                                         {2235.44f, -1578.43f, 86.4944f}, {2260.9f, -1547.91f, 89.1733f}};

// go_corrupted_plant: plant <-> cleansed twin (felwood.cpp go_corrupted_plantAI)
constexpr uint32_t kPlants[][2] = {
    {164885, 164881}, {173324, 173325}, {174608, 174609}, {174684, 174685}, {164886, 164882}, {171939, 171940},
    {171942, 171943}, {174594, 174612}, {174595, 174613}, {174596, 174614}, {174598, 174615}, {174712, 174714},
    {174713, 174715}, {164888, 164883}, {173284, 174622}, {174605, 174623}, {174606, 174624}, {174607, 174625},
    {174686, 174687}, {164887, 164884}, {173327, 173326}, {174599, 174616}, {174600, 174617}, {174601, 174618},
    {174602, 174619}, {174603, 174620}, {174604, 174621}, {174708, 174710}, {174709, 174711}};

inline float dist2d(const Entity& a, float x, float y) { return std::hypot(a.x - x, a.y - y); }
}  // namespace

// ---------------------------------------------------------------- quest accepted (a creature, an object or an item)
void World::mobsQuestAccepted(uint32_t id, Entity* giver, uint32_t nowMs) {
    if (!player_) return;
    // QuestAcceptGO_beached_sea: the item is handed over whether or not one is already carried
    uint32_t item = 0;
    if (id == 4722 || id == 4727 || id == 4732) item = 12289;                              // Beached Sea Turtle
    else if (id == 4725 || id == 4731) item = 12292;                                        // Beached Sea Turtle (the other)
    else if (id == 4723 || id == 4728 || id == 4730 || id == 4733) item = 12242;           // Beached Sea Creature
    if (item && giver && giver->objType == 5) addItemToPlayer(item, 1, nowMs);
}

// ---------------------------------------------------------------- quest rewarded
void World::mobsQuestRewarded(uint32_t id, Entity* ender, uint32_t nowMs) {
    mobsWildQuestRewarded(id, ender, nowMs);   // (Nagmara's Potion of Love)
    if (!ender || ender->objType != 5 || !player_) return;
    if (ender->entry == GO_DUSTY_RUG) {   // QuestRewarded_go_dusty_rug: StartEvent (only when it is not running)
        MobAux& a = mobs_[ender->guid];
        if (a.stage) return;
        a.stage = 1; a.t = nowMs + 2000;
        if (Entity* keg = nearestGo(GO_KEG, ender->x, ender->y, 10.0f))   // SetRespawnTime(120) + Refresh: the keg is there again
            if (keg->dead || keg->hidden) { keg->dead = false; keg->hidden = false; emit(SimEvent::Appear, keg->guid, 0, 0, 0); }
        return;
    }
    for (const auto& p : kPlants) {   // QuestRewarded_go_corrupted_plant: the plant is cleansed for 25 minutes
        if (ender->entry != p[0] && ender->entry != p[1]) continue;
        if (ender->entry != p[0]) return;   // (a cleansed twin has no such script)
        if (Entity* c = summonObject(p[1], ender->x, ender->y, ender->z, 0.0f, 25u * 60u * 1000u, nowMs)) {
            MobAux& a = mobs_[c->guid];
            a.g = ender->guid; a.stage = 200;   // removed when the plant is back
            a.t = nowMs + 3000;
        }
        if (ender->goSpawn >= 0) objectGone(*ender, nowMs);   // Despawn(): back after its own respawn time
        return;
    }
}

// ---------------------------------------------------------------- an object used (before the generic use)
bool World::mobsObject(Entity& go, uint32_t nowMs) {
    if (!player_) return false;
    if (mobsEplObject(go, nowMs)) return true;    // (the Sandworm Base)
    if (mobsMiscObject(go, nowMs)) return true;   // (the Unforged Seal)
    if (go.entry == GO_PANTHER_CAGE) {   // go_panther_cage: quest 5151 in progress - the panther within 5 yd is let out at the player
        if (questInLog(5151) && !questComplete(5151))
            if (Entity* p = nearestAlive(NPC_PANTHER, go.x, go.y, 5.0f)) {
                p->unitFlags &= ~(FLAG_SPAWNING | FLAG_IMMUNE_TO_PLAYER);
                emit(SimEvent::UnitField, p->guid, 0, UF_FLAGS, (int32_t)p->unitFlags, 0, 0);
                sendAt(*p, *player_);
            }
        return false;   // (the cage opens as it always did)
    }
    return false;
}

// ---------------------------------------------------------------- a spell that hit a creature
void World::mobsSpellHit(Entity& target, Entity& caster, uint32_t spell, uint32_t nowMs) {
    if (target.objType != 3 || !target.alive()) return;
    mobsMiscSpellHit(target, spell, nowMs);   // (the Totem of Glebe)
    mobsWildSpellHit(target, spell, nowMs);   // (Mission: Possible But Not Probable)
    if ((target.entry == NPC_HENZE || target.entry == NPC_NARM) && spell == SPELL_SYMBOL_OF_LIFE) {
        MobAux& a = mobs_[target.guid];
        if (a.stage == 1 && target.standState) {   // SpellHit: up, the dynamic dead flag off, its line, once
            setStandState(target, 0);
            aiSay(target, 2283, -1, &caster);
            a.stage = 2; a.t = nowMs + 120000;   // lifeTimer
        }
        return;
    }
    if (target.entry == NPC_YENNIKU && spell == SPELL_YENNIKU_RELEASE && caster.self && questInLog(592) && !questComplete(592)) {
        MobAux& a = mobs_[target.guid];
        if (a.stage == 1) return;   // (bReset)
        a.stage = 1; a.t = nowMs + 60000;
        target.emoteState = 64;   // EMOTE_STATE_STUN
        emit(SimEvent::UnitField, target.guid, 0, UF_EMOTE, 64, 0, 0);
        target.victim = target.target = 0; target.threatCount = 0;   // CombatStop, DeleteThreatList
        setFactionOf(target, 83);   // horde generic
    }
}

// ---------------------------------------------------------------- the spawn of a server-made creature (lying dead ...)
void World::mobsTalked(Entity& e, uint32_t nowMs) {
    (void)nowMs;
    if (e.entry == NPC_SCREECHER && e.alive()) {   // GossipHello_npc_screecher_spirit: TalkedToCreature, then unselectable
        questCredit(e.entry, e.guid);
        e.unitFlags |= FLAG_NOT_SELECTABLE;
        emit(SimEvent::UnitField, e.guid, 0, UF_FLAGS, (int32_t)e.unitFlags, 0, 0);
    }
}

// ---------------------------------------------------------------- gossip: Threshwackonator's key
const char* World::mobsGossipText(const Entity& e) const {
    if (const char* t = mobsWildGossipText(e)) return t;   // (Nagmara's Potion of Love)
    if (e.entry == NPC_THRESH && e.alive() && questInLog(2078) && !questComplete(2078) && !const_cast<World*>(this)->followerOf(e.guid))
        return "[PH] Insert key";
    return nullptr;
}

bool World::mobsGossipSelect(Entity& e, uint32_t nowMs) {
    if (mobsWildGossipText(e)) return mobsWildGossipSelect(e, nowMs);   // (Nagmara)
    if (!mobsGossipText(e) || !player_) return false;
    FollowerRun f;
    f.npc = e.guid; f.quest = 2078; f.kind = F_THRESH; f.target = 0; f.reach = 0; f.followDist = 2.5f;
    f.faction = e.faction; f.npcFlags = e.npcFlags;
    followers_.push_back(f);
    aiSay(e, 3012, -1, player_);   // EMOTE_START
    e.npcFlags = 0;
    emit(SimEvent::UnitField, e.guid, 0, 147, 0, 0, 0);
    e.faction = player_->faction;   // (FollowerAI::StartFollow: the player's side)
    emit(SimEvent::UnitField, e.guid, 0, UF_FACTION, (int32_t)e.faction, 0, 0);
    return true;
}

// ---------------------------------------------------------------- SEND_EVENT (scripted_event_id)
bool World::mobsEvent(uint32_t eventId, Entity& source, Entity* target, uint32_t nowMs) {
    (void)source;
    if (eventId == EVENT_KING_OF_THE_FOULWEALD && target && target->objType == 5 && target->entry == GO_MOUND) {
        MobAux& a = mobs_[target->guid];
        if (a.stage) return true;   // EventStart: only from phase 0
        a.stage = 1; a.t = nowMs + 170000;
        a.list.clear();
        for (int i = 0; i < 2; ++i)
            if (Entity* f = summonCreature(NPC_FOULWEALD, kFoulwealdSpawn[i][0], kFoulwealdSpawn[i][1], kFoulwealdSpawn[i][2], 0.0f, 420000, nowMs)) {
                a.list.push_back(f->guid);
                foulwealdGo(*f, target->guid, nowMs);
            }
        return true;
    }
    return false;
}

void World::foulwealdGo(Entity& f, uint64_t mound, uint32_t nowMs) {   // MovePoint to the mound, home there
    const Entity* m = entity(mound);
    if (!m) return;
    MobAux& fa = mobs_[f.guid];
    fa.g = mound; fa.stage = 10; fa.t = nowMs + 1000;
    f.homeX = m->x; f.homeY = m->y; f.homeZ = m->z;
    Brain& b = brain(f, nowMs);
    b.scriptMove = 1; b.scriptX = m->x; b.scriptY = m->y; b.scriptZ = m->z;
}

void World::mobsDied(Entity& e, uint32_t nowMs) {   // JustDied of the Enraged Foulweald: the mound sends a replacement
    mawsDied(e, nowMs);   // mob_maws JustDied: the world broadcast
    if (e.entry != NPC_FOULWEALD) return;
    auto it = mobs_.find(e.guid);
    if (it == mobs_.end() || !it->second.g) return;
    Entity* m = entity(it->second.g);
    e.despawnMs = nowMs + 60000;   // DespawnOrUnsummon(60000)
    if (!m) return;
    MobAux& ma = mobs_[m->guid];
    if (ma.stage != 1) return;   // EnragedFoulwealdJustDied: only while phase 1
    for (uint64_t& g : ma.list) {
        if (g != e.guid) continue;
        const int pos = (int)rng_.below(4);
        if (Entity* f = summonCreature(NPC_FOULWEALD, kFoulwealdSpawn[pos][0], kFoulwealdSpawn[pos][1], kFoulwealdSpawn[pos][2], 0.0f, 420000, nowMs)) {
            g = f->guid;
            foulwealdGo(*f, m->guid, nowMs);
        }
    }
}

// ---------------------------------------------------------------- the tick
void World::tickMobs(uint32_t nowMs) {
    if (!player_ || !data_) return;
    if (nowMs < mobsNext_) return;
    mobsNext_ = nowMs + 100;
    tickMobPets(nowMs);
    tickMobsEpl(nowMs);
    tickMobsMisc(nowMs);
    tickMobsWild(nowMs);
    tickMobsSilithus(nowMs);
    // creatures
    for (Entity& e : pool_) {
        if (!e.used || e.objType != 3 || !e.alive()) continue;
        switch (e.entry) {
            case NPC_HENZE: case NPC_NARM: {   // Reset: lies down (dead stand state and dynamic flag)
                MobAux& a = mobs_[e.guid];
                if (a.stage == 0) { a.stage = 1; if (!e.standState) setStandState(e, 7); }
                else if (a.stage == 2 && nowMs >= a.t) {   // lifeTimer out: EnterEvadeMode resets it
                    a = MobAux(); a.stage = 1;
                    setStandState(e, 7);
                }
                break;
            }
            case NPC_YENNIKU: {
                auto it = mobs_.find(e.guid);
                if (it != mobs_.end() && it->second.stage == 1 && nowMs >= it->second.t) {   // Reset_Timer out
                    it->second = MobAux();
                    e.emoteState = 0; emit(SimEvent::UnitField, e.guid, 0, UF_EMOTE, 0, 0, 0);
                    setFactionOf(e, 28);   // troll, bloodscalp
                    aiEnterEvade(e, brain(e, nowMs), nowMs);
                }
                break;
            }
            case NPC_SHAHRAM: {   // npc_shahramAI: one debuff in range, then one buff, within 5 s; gone after 10 s
                MobAux& a = mobs_[e.guid];
                if (a.stage == 0) { a.stage = 1; a.t = nowMs + 10000; a.t2 = nowMs + 5000; }
                if (nowMs >= a.t) { e.despawnMs = nowMs + 1; break; }
                if (nowMs < a.t2 && a.stage < 3) {
                    uint32_t sp = 0;
                    if (a.stage == 1) {
                        static const uint32_t kDebuff[3] = {16597, 16596, 16600};
                        sp = kDebuff[rng_.below(3)];
                        const Entity* v = e.victim ? entity(e.victim) : nullptr;
                        if (!v || dist2d(e, v->x, v->y) > 10.0f) sp = 0;
                    } else {
                        static const uint32_t kBuff[4] = {16599, 16601, 16598, 16598};
                        sp = kBuff[rng_.below(4)];
                    }
                    if (sp && data_->spellInfo(sp) && aiTryCast(e, &e, sp, 0x2u, 100, nowMs) == 0) ++a.stage;   // DoCastSpellIfCan(self, CF_TRIGGERED)
                } else if (nowMs >= a.t2) e.despawnMs = nowMs + 1;
                break;
            }
            case NPC_FOULWEALD: tickFoulweald(e, nowMs); break;
            default: break;
        }
    }
    // Threshwackonator meets Gelkak: he says his line, Thresh turns on the player (MoveInLineOfSight)
    for (FollowerRun& f : followers_) {
        if (f.kind != F_THRESH || !f.npc || f.complete) continue;
        Entity* e = entity(f.npc);
        if (!e || !e->alive() || e->victim) continue;
        Entity* g = nearestAlive(NPC_GELKAK, e->x, e->y, 10.0f);
        if (!g) continue;
        aiSay(*g, 2704, -1, player_);   // SAY_AT_CLOSE (said by Gelkak)
        setFactionOf(*e, 14);           // FACTION_HOSTILE
        sendAt(*e, *player_);           // AttackStart(holder)
        f.complete = true;              // SetFollowComplete
    }
    // objects: the rug's event, the totem mound's phases, the cleansed plants
    for (auto it = mobs_.begin(); it != mobs_.end();) {
        Entity* o = entity(it->first);
        MobAux& a = it->second;
        if (!o && (it->first >> 48) != 0xF110) { it = mobs_.erase(it); continue; }   // a creature that is gone
        if (!o || o->objType != 5) { ++it; continue; }
        if (o->entry == GO_DUSTY_RUG) {
            if (a.stage && nowMs >= a.t) tickRug(*o, a, nowMs);
        } else if (o->entry == GO_MOUND) {
            if (a.stage && a.stage <= 4 && nowMs >= a.t) tickMound(*o, a, nowMs);
        } else if (a.stage == 200 && nowMs >= a.t) {   // a cleansed plant: gone when its corrupted twin is back
            a.t = nowMs + 3000;
            const Entity* plant = entity(a.g);
            if (plant && plant->used && !plant->dead && !plant->hidden && plant->goSpawn >= 0 &&
                goActive_.size() > (size_t)plant->goSpawn && goActive_[(size_t)plant->goSpawn]) {
                o->despawnMs = nowMs + 1;
                it = mobs_.erase(it);
                continue;
            }
        }
        ++it;
    }
}

void World::tickRug(Entity& rug, MobAux& a, uint32_t nowMs) {   // go_dusty_rugAI::UpdateAI
    switch (a.stage) {
        case 1: {   // the captured farmers go to the keg
            Entity* keg = nearestGo(GO_KEG, rug.x, rug.y, 10.0f);
            a.list.clear();
            if (keg)
                for (Entity& c : pool_)
                    if (c.used && c.objType == 3 && c.alive() && c.entry == NPC_FARMER && dist2d(c, rug.x, rug.y) <= 30.0f) {
                        a.list.push_back(c.guid);
                        Brain& b = brain(c, nowMs);
                        b.scriptMove = 1; b.scriptX = keg->x; b.scriptY = keg->y; b.scriptZ = keg->z;
                    }
            a.t = nowMs + 4500; a.stage = 2;
            break;
        }
        case 2:   // the first kneels
            if (!a.list.empty()) if (Entity* f = entity(a.list.front())) if (f->alive()) setStandState(*f, 8);   // UNIT_STAND_STATE_KNEEL
            a.t = nowMs + 2000; a.stage = 3;
            break;
        case 3: {   // smoke over the keg, the first stands, and they all drop dead
            if (Entity* keg = nearestGo(GO_KEG, rug.x, rug.y, 10.0f)) summonObject(GO_KEG_SMOKE, keg->x, keg->y, keg->z + 1.0f, 0.0f, 120000, nowMs);
            if (!a.list.empty()) if (Entity* f = entity(a.list.front())) if (f->alive()) setStandState(*f, 0);
            for (uint64_t g : a.list)
                if (Entity* f = entity(g); f && f->alive()) { brain(*f, nowMs).scriptMove = 0; f->hp = 0; onDeath(*f, *f, nowMs); }   // DoKillUnit
            a.list.clear();
            a.t = nowMs + 20000; a.stage = 4;
            break;
        }
        default: a = MobAux(); break;   // step 4: done
    }
}

void World::tickMound(Entity& mound, MobAux& a, uint32_t nowMs) {   // go_foulweald_totem_moundAI::UpdateAI
    ++a.stage;
    if (a.stage == 2) a.t = nowMs + 10000;   // wait
    else if (a.stage == 3) {                 // Chief Murgut walks in, the banner lit
        if (Entity* m = summonCreature(NPC_MURGUT, kFoulwealdSpawn[3][0], kFoulwealdSpawn[3][1], kFoulwealdSpawn[3][2], 0.0f, 120000, nowMs)) {
            m->homeX = mound.x; m->homeY = mound.y; m->homeZ = mound.z;
            Brain& b = brain(*m, nowMs);
            b.scriptMove = 1; b.scriptX = mound.x; b.scriptY = mound.y; b.scriptZ = mound.z;
            if (Entity* ban = nearestGo(GO_KARANG_BANNER, mound.x, mound.y, 10.0f)) summonObject(GO_KARANG_LIGHT, ban->x, ban->y, ban->z, 0.0f, 120000, nowMs);
        }
        a.t = nowMs + 120000;
    } else if (a.stage >= 4) {   // EventEnded: the banner goes, the mound resets
        if (Entity* ban = nearestGo(GO_KARANG_BANNER, mound.x, mound.y, 10.0f)) ban->despawnMs = nowMs + 1;
        const uint64_t g = mound.guid;
        mobs_[g] = MobAux();
    }
}

void World::tickFoulweald(Entity& e, uint32_t nowMs) {   // npc_enraged_foulwealdAI::UpdateAI
    auto it = mobs_.find(e.guid);
    if (it == mobs_.end()) return;
    MobAux& a = it->second;
    if (a.stage == 10 && nowMs >= a.t) {   // Reset: Corrupted Strength on (first tick of its life)
        a.stage = 11; a.t = nowMs;
        if (!hasAuraFrom(e, SPELL_CORRUPTED_STRENGTH) && data_->spellInfo(SPELL_CORRUPTED_STRENGTH))
            castSpell(e, SPELL_CORRUPTED_STRENGTH, e.guid, nullptr, nowMs, true, 0);
    }
    if (a.stage < 11) return;
    Brain& hb = brain(e, nowMs);
    if (e.victim) { if (hb.scriptMove) hb.scriptMove = 0; return; }   // a fight is its own again
    if (hb.scriptMove == 2 && nowMs >= a.t) hb.scriptMove = 0;        // it has arrived / its pause is over
    if (nowMs < a.t) return;
    Entity* ban = nearestGo(GO_KARANG_BANNER, e.x, e.y, 30.0f);
    if (!ban) { a.t = nowMs + 1000; return; }
    Brain& b = brain(e, nowMs);
    if (dist2d(e, ban->x, ban->y) <= 3.5f) {   // HitBanner: it cracks the banner, says its line, waits 10 s
        b.scriptMove = 2; e.moving = false;
        if (data_->spellInfo(SPELL_BANNER_1)) { const float d[3] = {ban->x, ban->y, ban->z}; castSpell(e, SPELL_BANNER_1, 0, d, nowMs, false, 0); }
        aiSay(e, 8398, -1, nullptr);
        a.t = nowMs + 10000;
    } else {
        b.scriptMove = 1; b.scriptX = ban->x; b.scriptY = ban->y; b.scriptZ = ban->z;
        a.t = nowMs + 1000;
    }
}

Entity* World::nearestGo(uint32_t entry, float x, float y, float r) {
    Entity* best = nullptr;
    float bd = r;
    for (Entity& o : goPool_) {
        if (!o.used || o.entry != entry) continue;
        const float d = std::hypot(o.x - x, o.y - y);
        if (d <= bd) { bd = d; best = &o; }
    }
    return best;
}

}  // namespace offline
}  // namespace w3n
