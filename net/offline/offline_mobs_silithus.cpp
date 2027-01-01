// offline_mobs_silithus.cpp - the Silithus Field Duty scripts of vMaNGOS (silithus.cpp, Nostalrius) the engine had none of:
//   npc_Geologist_Larksbane (15183): "The Calling" (8315) turned in - three Glyphed Crystal Prisms appear, he tells the whole
//   story in 26 timed lines (Baristolth of the Shifting Sands answers at the end), the crystals go, he talks again.
//   npc_Krug_SkullSplit (15612) + mob_HiveRegal_HunterKiller (15620) + npc_Shai (15615): the Field Duty Papers event - gossip
//   starts it (quest 8731 under way), nine lines, Merok and Shai step up, the Hunter-Killer walks 16 points from the hive to
//   the camp and attacks Krug; its death completes the event (Krug a quest giver again, a grunt shouts), a vanished
//   Hunter-Killer or a dead Krug resets it.
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t UF_NPC_FLAGS = 147, UF_FACTION = 35;
constexpr uint32_t NPC_LARKSBANE = 15183, NPC_BARISTOLTH = 15180, GO_GLYPHED_CRYSTAL = 180514, QUEST_THE_CALLING = 8315;
constexpr uint32_t NPC_KRUG = 15612, NPC_MEROK = 15613, NPC_SHAI = 15615, NPC_GRUNT = 15616, NPC_HUNTERKILLER = 15620, QUEST_FIELD_DUTY = 8731;
constexpr uint32_t SPELL_THUNDERCLAP = 15588, SPELL_CHARGE = 25821, SPELL_CLEAVE = 11427, SPELL_FEAR = 25815, SPELL_FLASH_HEAL = 17138;
constexpr uint32_t SAY_LINE_1 = 1780131;   // script_texts -1780131 .. -1780139 ride in the pack under their positive numbers (add_silithus_data.py)
constexpr uint8_t EMOTE_TALK = 1, EMOTE_EXCLAMATION = 5;
constexpr uint32_t FLAG_GOSSIP = 0x1u, FLAG_QUESTGIVER = 0x2u;

struct Crystal { float x, y, z, o; };
constexpr Crystal kCrystals[3] = {{-6825.29f, 809.125f, 51.8699f, 0.349065f}, {-6822.21f, 808.584f, 51.5885f, 2.77507f},
                                  {-6823.57f, 811.977f, 51.4426f, 4.41568f}};

// Larksbane_DoAction: what action N does (emote, broadcast text, chat type 0 say / 2 emote) and the wait before the next one
struct LarkStep { uint8_t emote; uint32_t text; int chat; uint32_t delay; };
constexpr LarkStep kLark[28] = {
    {0, 0, 0, 0},
    {EMOTE_TALK, 10762, 0, 4000},        // 1
    {0, 0, 0, 5000},                     // 2: the crystals are used
    {EMOTE_TALK, 10829, 0, 7000},        // 3
    {EMOTE_TALK, 10830, 0, 11000},       // 4
    {EMOTE_TALK, 10831, 0, 9000},        // 5
    {EMOTE_TALK, 10832, 0, 11000},       // 6
    {EMOTE_TALK, 10833, 0, 11000},       // 7
    {EMOTE_EXCLAMATION, 10836, 0, 9000}, // 8
    {0, 10837, 2, 3000},                 // 9: a text emote
    {EMOTE_TALK, 10838, 0, 4000},        // 10
    {EMOTE_TALK, 10839, 0, 12000},       // 11
    {EMOTE_EXCLAMATION, 10840, 0, 9000}, // 12
    {EMOTE_TALK, 10841, 0, 9000},        // 13
    {EMOTE_TALK, 10842, 0, 12000},       // 14
    {EMOTE_TALK, 10843, 0, 12000},       // 15
    {EMOTE_TALK, 10844, 0, 12000},       // 16
    {EMOTE_TALK, 10845, 0, 12000},       // 17
    {EMOTE_TALK, 10846, 0, 12000},       // 18
    {EMOTE_TALK, 10847, 0, 12000},       // 19
    {EMOTE_TALK, 10848, 0, 9000},        // 20
    {EMOTE_TALK, 10849, 0, 3000},        // 21
    {EMOTE_TALK, 10850, 0, 12000},       // 22
    {EMOTE_TALK, 10851, 0, 9000},        // 23
    {EMOTE_TALK, 10852, 0, 3000},        // 24
    {0, 10853, 2, 4000},                 // 25: Baristolth's text emote
    {0, 10854, 0, 5000},                 // 26: Baristolth speaks
    {0, 0, 0, 5000},                     // 27: the crystals go
};

// the Hunter-Killer's 16 points from the hive to the camp
constexpr float kHunterWay[16][3] = {
    {-7769.14f, 549.365f, -44.1111f}, {-7762.88f, 564.709f, -45.9125f}, {-7749.28f, 589.14f, -47.1617f}, {-7748.5f, 622.853f, -45.2946f},
    {-7730.37f, 643.343f, -46.7866f}, {-7694.24f, 660.321f, -51.0377f}, {-7674.25f, 671.264f, -50.4592f}, {-7655.01f, 671.601f, -47.9161f},
    {-7634.07f, 672.497f, -47.8617f}, {-7603.06f, 667.321f, -48.6429f}, {-7571.59f, 665.263f, -48.3899f}, {-7562.58f, 687.328f, -49.9864f},
    {-7559.18f, 689.958f, -40.8654f}, {-7555.3f, 692.953f, -30.7562f}, {-7548.27f, 697.037f, -25.6632f}, {-7547.07f, 706.949f, -17.7001f}};
constexpr float kHunterSpawn[3] = {-7765.0f, 536.0f, -43.0f};
constexpr float kShaiSpawn[3] = {-7556.6f, 749.007f, -17.5788f}, kShaiDest[3] = {-7553.46f, 720.924f, -16.715f};
constexpr float kMerokSpawn[3] = {-7537.15f, 731.184f, -16.4181f}, kMerokDest[3] = {-7542.45f, 720.155f, -15.6801f};

}  // namespace

// ---------------------------------------------------------------- quest rewarded: "The Calling" turned in to Larksbane
void World::silQuestRewarded(uint32_t id, Entity* ender, uint32_t nowMs) {
    if (id != QUEST_THE_CALLING || !ender || ender->objType != 3 || ender->entry != NPC_LARKSBANE || !ender->alive()) return;
    SilAux& a = sil_[ender->guid];
    if (a.stage) return;
    ender->npcFlags &= ~(FLAG_QUESTGIVER | FLAG_GOSSIP);   // QuestCompleted: no more quests or talk until he is done
    emit(SimEvent::UnitField, ender->guid, 0, UF_NPC_FLAGS, (int32_t)ender->npcFlags, 0, 0);
    a.list.clear();
    for (const Crystal& c : kCrystals)
        if (Entity* go = summonObject(GO_GLYPHED_CRYSTAL, c.x, c.y, c.z, c.o, 600000, nowMs)) a.list.push_back(go->guid);
    a.stage = 1; a.t = nowMs + 4000;
}

void World::silLarksbane(Entity& e, SilAux& a, uint32_t nowMs) {   // Larksbane_DoAction
    if (!a.stage || nowMs < a.t) return;
    if (a.stage == 28) {   // flags back, the scene is over
        e.npcFlags |= FLAG_QUESTGIVER | FLAG_GOSSIP;
        emit(SimEvent::UnitField, e.guid, 0, UF_NPC_FLAGS, (int32_t)e.npcFlags, 0, 0);
        a.stage = 0; a.t = 0;
        return;
    }
    const LarkStep& s = kLark[a.stage];
    if (s.emote) emit(SimEvent::Emote, e.guid, 0, s.emote, 0, 0, 0);
    if (a.stage == 25 || a.stage == 26) {   // Baristolth of the Shifting Sands within 50 yd
        if (Entity* b = nearestAlive(NPC_BARISTOLTH, e.x, e.y, 50.0f)) aiSay(*b, (int32_t)s.text, s.chat, nullptr);
    } else if (a.stage == 27) {   // the crystals are deleted
        for (uint64_t g : a.list)
            if (Entity* c = entity(g); c && c->used) c->despawnMs = nowMs + 1;
        a.list.clear();
    } else if (s.text) {
        aiSay(e, (int32_t)s.text, s.chat, nullptr);
    }
    // (action 2, GameObject::Use on the prisms: a spell-less trap - nothing to show)
    a.t = nowMs + s.delay;
    ++a.stage;
}

// ---------------------------------------------------------------- Krug Skullsplit: gossip starts the event
// GossipHello_npc_Krug_SkullSplit / GossipSelect_npc_Krug_SkullSplit: two pages - "Continue."
// first, then "Very well, let's go!", and only the second starts the event (and closes the menu).
const char* World::silGossipText(const Entity& e) const {
    if (e.entry != NPC_KRUG || !e.alive() || !questInLog(QUEST_FIELD_DUTY) || questComplete(QUEST_FIELD_DUTY)) return nullptr;
    auto it = sil_.find(e.guid);
    if (it != sil_.end() && it->second.stage != 0) return nullptr;   // EVENT_NOT_STARTED only
    return it != sil_.end() && it->second.gossipPage2 ? "Very well, let's go!" : "Continue.";
}

bool World::silGossipSelect(Entity& e, uint32_t nowMs) {
    if (!silGossipText(e)) return false;
    SilAux& a = sil_[e.guid];
    if (!a.gossipPage2) { a.gossipPage2 = true; return true; }   // the next page, not the event
    a.gossipPage2 = false;
    silKrugStart(e, a, nowMs);
    return true;
}

void World::gossipHello(const Entity& e) {   // a fresh talk starts on the first page again
    if (e.entry != NPC_KRUG) return;
    if (auto it = sil_.find(e.guid); it != sil_.end()) it->second.gossipPage2 = false;
}

bool World::gossipSelectReopens(const Entity& e) const {
    if (e.entry != NPC_KRUG || !silGossipText(e)) return false;
    auto it = sil_.find(e.guid);
    return it == sil_.end() || !it->second.gossipPage2;
}

void World::silKrugStart(Entity& e, SilAux& a, uint32_t nowMs) {   // StartEvent
    if (a.stage != 0) return;
    aiSay(e, (int32_t)SAY_LINE_1, -1, nullptr);
    a.t3 = nowMs + 3000;   // m_uiGruntSpeachTimer
    a.t = nowMs + 10000; a.n = 0; a.speech = true; a.grunt = false;
    if (Entity* hk = summonCreature(NPC_HUNTERKILLER, kHunterSpawn[0], kHunterSpawn[1], kHunterSpawn[2], 0.8f, 0, nowMs)) {
        hk->keepFar = true;   // (a script's walker: the world keeps it however far from the player it is on its way)
        hk->summonType = 4; hk->summonLifeMs = 450000;   // TEMPSUMMON_TIMED_DESPAWN_OUT_OF_COMBAT, 450 s
        a.stage = 1;
        a.hk = hk->guid;
        a.merok = a.shai = 0;   // InitOtherNPCsGuids
        if (Entity* m = nearestAlive(NPC_MEROK, e.x, e.y, 100.0f)) a.merok = m->guid;
        if (Entity* s = nearestAlive(NPC_SHAI, e.x, e.y, 100.0f)) a.shai = s->guid;
        setFactionOf(*hk, 35);
        sil_[hk->guid] = SilAux();   // (its own state: the walk and the four casts)
    }
    e.npcFlags &= ~FLAG_QUESTGIVER;
    emit(SimEvent::UnitField, e.guid, 0, UF_NPC_FLAGS, (int32_t)e.npcFlags, 0, 0);
}

void World::silKrugReset(Entity& e, SilAux& a, uint32_t nowMs) {   // ResetEvent (the quest giver flag stays as it was, as upstream)
    a.stage = 0; a.gossipPage2 = false;
    if (Entity* hk = a.hk ? entity(a.hk) : nullptr) { if (hk->used) hk->despawnMs = nowMs + 1; }
    a.hk = 0; a.t = 0; a.n = 0; a.t2 = nowMs + 120000; a.speech = false; a.grunt = false;
    // ResetOtherNPCsPosition
    auto sendBack = [&](uint64_t g, const float* to) {
        Entity* x = g ? entity(g) : nullptr;
        if (!x || !x->used || !x->alive()) return;
        x->homeX = to[0]; x->homeY = to[1]; x->homeZ = to[2];
        Brain& b = brain(*x, nowMs);
        b.scriptMove = 1; b.scriptX = to[0]; b.scriptY = to[1]; b.scriptZ = to[2];
    };
    sendBack(a.merok, kMerokSpawn);
    sendBack(a.shai, kShaiSpawn);
    scriptFoes_.erase(std::remove_if(scriptFoes_.begin(), scriptFoes_.end(), [&](const std::pair<uint64_t, uint64_t>& f) { return f.first == e.guid || f.second == e.guid; }), scriptFoes_.end());
}

void World::silKrug(Entity& e, SilAux& a, uint32_t nowMs) {   // npc_Krug_SkullSplitAI::UpdateAI
    if (a.stage == 2 && nowMs >= a.t2) { silKrugReset(e, a, nowMs); return; }   // 30 minutes after the event is done
    if (a.speech && nowMs >= a.t) {
        auto say = [&](uint32_t line, uint32_t wait) { aiSay(e, (int32_t)(SAY_LINE_1 + line), -1, nullptr); a.t = nowMs + wait; ++a.n; };
        auto goTo = [&](uint64_t g, const float* to) {
            Entity* x = g ? entity(g) : nullptr;
            if (!x || !x->used || !x->alive()) return;
            x->homeX = to[0]; x->homeY = to[1]; x->homeZ = to[2];
            Brain& b = brain(*x, nowMs);
            b.scriptMove = 1; b.scriptX = to[0]; b.scriptY = to[1]; b.scriptZ = to[2];
        };
        switch (a.n) {
            case 0: say(1, 10000); break;
            case 1: say(2, 10000); break;
            case 2: say(3, 10000); break;
            case 3: say(4, 6500); break;
            case 4: say(5, 1000); break;
            case 5: goTo(a.merok, kMerokDest); goTo(a.shai, kShaiDest); say(6, 6000); break;
            case 6: aiSay(e, (int32_t)(SAY_LINE_1 + 7), -1, nullptr); ++a.n; break;
            default: break;
        }
    }
    if (a.grunt && nowMs >= a.t3) {   // the legion grunts shout (FOR THE HORDE!)
        std::vector<uint64_t> gs;
        for (Entity& g : pool_)
            if (g.used && g.objType == 3 && g.entry == NPC_GRUNT && g.alive() && std::hypot(g.x - e.x, g.y - e.y) <= 100.0f) gs.push_back(g.guid);
        for (uint64_t g : gs) if (Entity* x = entity(g)) aiSay(*x, (int32_t)(SAY_LINE_1 + 8), -1, nullptr);
        a.grunt = false;
    }
    // Merok and Shai that arrived stand where they are
    for (uint64_t g : {a.merok, a.shai}) {
        Entity* x = g ? entity(g) : nullptr;
        if (!x || !x->used || !x->alive()) continue;
        Brain& b = brain(*x, nowMs);
        if (b.scriptMove == 2) b.scriptMove = 0;
    }
    // clean unwanted states
    Entity* hk = a.hk ? entity(a.hk) : nullptr;
    const bool hkHere = hk && hk->used;
    if (hkHere && a.stage == 0) hk->despawnMs = nowMs + 1;
    else if (!hkHere && a.stage == 1) silKrugReset(e, a, nowMs);
}

void World::silDied(Entity& e, uint32_t nowMs) {
    if (e.entry == NPC_KRUG) {   // JustDied: ResetEvent
        silKrugReset(e, sil_[e.guid], nowMs);
        return;
    }
    if (e.entry != NPC_HUNTERKILLER) return;
    for (auto& kv : sil_) {   // SummonedCreatureJustDied: CompleteEvent
        SilAux& a = kv.second;
        if (a.hk != e.guid || a.stage != 1) continue;
        Entity* k = entity(kv.first);
        if (!k || !k->used) continue;
        a.t2 = nowMs + 1800000; a.stage = 2; a.speech = false; a.grunt = true;
        a.t3 = nowMs + 3000;
        k->npcFlags |= FLAG_QUESTGIVER;
        scriptFoes_.erase(std::remove_if(scriptFoes_.begin(), scriptFoes_.end(), [&](const std::pair<uint64_t, uint64_t>& f) { return f.first == e.guid || f.second == e.guid; }), scriptFoes_.end());
        emit(SimEvent::UnitField, k->guid, 0, UF_NPC_FLAGS, (int32_t)k->npcFlags, 0, 0);
        return;
    }
}

// ---------------------------------------------------------------- mob_HiveRegal_HunterKiller
void World::silHunterKiller(Entity& e, SilAux& a, uint32_t nowMs) {
    auto ur = [&](uint32_t lo, uint32_t hi) { return lo + rng_.below(hi - lo + 1); };
    Brain& b = brain(e, nowMs);
    if (!a.reached) {   // the walk: point after point, friendly (faction 35), no fight meanwhile
        if (b.scriptMove == 1) return;
        if (a.n >= 16) {   // at the camp: hostile, goes for Krug, home here
            a.reached = true; b.scriptMove = 0;
            setFactionOf(e, 14);
            e.homeX = e.x; e.homeY = e.y; e.homeZ = e.z; e.homeO = e.o;
            if (Entity* k = nearestAlive(NPC_KRUG, e.x, e.y, 50.0f)) {   // AttackStart(krug); Krug answers as any creature hit would
                scriptFoes_.push_back({e.guid, k->guid});
                ekHostileTo(e, *k);
                if (!k->victim) ekHostileTo(*k, e);
            }
            a.t = 17000; a.t2 = ur(15000, 20000); a.t3 = ur(4000, 8000); a.t4 = ur(5000, 10000);
            a.last = nowMs;
            return;
        }
        b.scriptMove = 1; b.scriptX = kHunterWay[a.n][0]; b.scriptY = kHunterWay[a.n][1]; b.scriptZ = kHunterWay[a.n][2];
        ++a.n;
        return;
    }
    const uint32_t dt = nowMs - a.last; a.last = nowMs;
    Entity* v = e.victim ? entity(e.victim) : nullptr;
    if (!v || !v->alive() || busyCasting(e)) return;
    auto due = [&](uint32_t& t) { if (t <= dt) return true; t -= dt; return false; };
    if (due(a.t)) { aiTryCast(e, v, SPELL_THUNDERCLAP, 0, 100, nowMs); a.t = 20000; }
    if (due(a.t2)) {   // Charge: a player of the threat list between 5 and 30 yd
        for (int i = 0; i < e.threatCount; ++i) {
            Entity* p = entity(e.threat[i].who);
            if (!p || !p->alive() || !(p->self || p->bot)) continue;
            const float d = std::hypot(p->x - e.x, p->y - e.y);
            if (d < 5.0f || d > 30.0f) continue;
            aiTryCast(e, p, SPELL_CHARGE, 0, 100, nowMs);
            a.t2 = ur(30000, 35000);
            break;
        }
    }
    if (due(a.t3)) { aiTryCast(e, v, SPELL_CLEAVE, 0, 100, nowMs); a.t3 = ur(5000, 12000); }
    if (due(a.t4)) { aiTryCast(e, v, SPELL_FEAR, 0, 100, nowMs); a.t4 = ur(58000, 63000); }
}

// ---------------------------------------------------------------- npc_Shai: Flash Heal on the friend missing most health
void World::silHealer(Entity& e, SilAux& a, uint32_t spell, uint32_t nowMs) {
    if (!a.last) { a.last = nowMs; a.t = 12000; }
    const uint32_t dt = nowMs - a.last; a.last = nowMs;
    if (!e.victim || busyCasting(e)) return;
    if (a.t > dt) { a.t -= dt; return; }
    Entity* best = nullptr;
    int32_t bestMissing = 0;
    for (Entity& o : pool_) {
        if (!o.used || !o.alive() || !o.maxHp || std::hypot(o.x - e.x, o.y - e.y) > 60.0f || !isFriendlyTo(e, o)) continue;
        const int32_t missing = (int32_t)o.maxHp - o.hp;
        if (missing >= 1 && missing > bestMissing) { bestMissing = missing; best = &o; }
    }
    if (best && aiTryCast(e, best, spell, 0, 100, nowMs) == 0) a.t = 12000;
    else a.t = 0;
}

// ---------------------------------------------------------------- the tick
void World::tickMobsSilithus(uint32_t nowMs) {
    std::vector<uint64_t> guids;
    for (Entity& e : pool_)
        if (e.used && e.objType == 3 && e.alive() && (e.entry == NPC_LARKSBANE || e.entry == NPC_KRUG || e.entry == NPC_HUNTERKILLER || e.entry == NPC_SHAI))
            guids.push_back(e.guid);
    for (uint64_t g : guids) {
        Entity* e = entity(g);
        if (!e || !e->used || !e->alive()) continue;
        if (e->entry == NPC_LARKSBANE) { auto it = sil_.find(g); if (it != sil_.end()) silLarksbane(*e, it->second, nowMs); }
        else if (e->entry == NPC_KRUG) { auto it = sil_.find(g); if (it != sil_.end()) silKrug(*e, it->second, nowMs); }
        else if (e->entry == NPC_HUNTERKILLER) { auto it = sil_.find(g); if (it != sil_.end()) silHunterKiller(*e, it->second, nowMs); }
        else silHealer(*e, sil_[g], SPELL_FLASH_HEAL, nowMs);
    }
    for (auto it = sil_.begin(); it != sil_.end();) {   // gone creatures' state goes (Krug's stays for the reset)
        Entity* e = entity(it->first);
        if (!e || !e->used) it = sil_.erase(it); else ++it;
    }
}

}  // namespace offline
}  // namespace w3n
