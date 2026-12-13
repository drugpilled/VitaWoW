// offline_ek_stormwind.cpp - Stormwind Rendezvous / The Great Masquerade (vMaNGOS quest_stormwind_rendezvous.cpp).
// Squire Rowe sends the signal, Reginald Windsor rides in, dismisses Mercutio, and once the quest is taken walks the
// player through Stormwind (the guards salute, General Marcus Jonathan kneels) up to the Keep, where he unmasks Lady
// Katrana Prestor as Onyxia. The script's tick table is ported case for case.
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include <algorithm>
#include <cmath>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

namespace {
constexpr uint32_t NPC_WINDSOR = 12580, NPC_ELITE = 12739, NPC_ANDUIN = 1747, NPC_BOLVAR = 1748, NPC_KATRANA = 1749, NPC_CITY_GUARD = 68,
                   NPC_PATROL = 1976, NPC_MERCUTIO = 12581, NPC_MARCUS = 466, NPC_ROYAL = 1756, NPC_ONYXIA = 12756, NPC_ROWE = 17804;
constexpr uint32_t QUEST_RENDEZVOUS = 6402, QUEST_MASQUERADE = 6403;
struct Pt { float x, y, z, o; };
const Pt kRowe[2] = {{-9058.07f, 441.32f, 93.06f, 3.84f}, {-9084.88f, 419.23f, 92.42f, 3.83f}};
const Pt kWalk[24] = {
    {-9050.406250f, 443.974792f, 93.056458f, 0.659825f}, {-8968.008789f, 509.771759f, 96.350754f, 0.679460f},
    {-8954.638672f, 519.920410f, 96.355453f, 0.680187f}, {-8933.738281f, 500.683533f, 93.842247f, 5.941573f},
    {-8923.248047f, 496.464294f, 93.858475f, 0.688045f}, {-8907.830078f, 509.035645f, 93.842529f, 2.163023f},
    {-8927.302734f, 542.173523f, 94.291695f, 0.606364f}, {-8825.773438f, 623.565918f, 93.838066f, 5.484471f},
    {-8795.209961f, 590.400269f, 97.495560f, 0.644063f}, {-8769.717773f, 608.193298f, 97.130692f, 5.507248f},
    {-8736.326172f, 574.955811f, 97.385048f, 3.886185f}, {-8749.043945f, 560.525330f, 97.400307f, 5.502535f},
    {-8730.701172f, 540.466370f, 101.105370f, 5.431850f}, {-8713.182617f, 519.765442f, 97.185402f, 0.707678f},
    {-8673.321289f, 554.135986f, 97.267708f, 6.174048f}, {-8651.262695f, 551.696045f, 97.002983f, 5.525308f},
    {-8618.138672f, 518.573425f, 103.123642f, 5.497819f}, {-8566.013672f, 465.536804f, 104.597160f, 5.481625f},
    {-8548.403320f, 466.680695f, 104.533554f, 5.387382f}, {-8529.294922f, 443.376495f, 104.917046f, 5.399162f},
    {-8507.087891f, 415.847321f, 108.385857f, 5.371674f}, {-8486.496094f, 389.750427f, 108.590248f, 5.391308f},
    {-8455.687500f, 351.054321f, 120.885910f, 5.391308f}, {-8446.392578f, 339.602783f, 121.329506f, 5.359892f}};
const Pt kMove[16] = {
    {-8964.973633f, 512.194519f, 96.355247f, 3.835189f}, {-8963.196289f, 510.056549f, 96.355240f, 3.835189f},
    {-8961.235352f, 507.696808f, 96.595337f, 3.835189f}, {-8959.596680f, 505.725403f, 96.595490f, 3.835189f},
    {-8967.410156f, 515.123535f, 96.354881f, 3.835189f}, {-8968.840820f, 516.844482f, 96.595253f, 3.835189f},
    {-8970.687500f, 519.065796f, 96.595245f, 3.835189f}, {-8958.585938f, 506.907959f, 96.595634f, 2.294317f},
    {-8960.827148f, 505.079407f, 96.593971f, 2.255047f}, {-8962.866211f, 503.415009f, 96.591331f, 2.255047f},
    {-8969.562500f, 520.014587f, 96.595673f, 5.388790f}, {-8971.773438f, 518.239868f, 96.594200f, 5.388790f},
    {-8973.923828f, 516.513611f, 96.590904f, 5.475183f}, {-8976.549805f, 514.405701f, 96.590057f, 5.388790f},
    {-8506.340820f, 338.364441f, 120.88584f, 6.219385f}, {-8449.006836f, 337.693451f, 121.32955f, 5.826686f}};
const Pt kSummon = {-9148.40f, 371.32f, 91.0f, 0.70f};
const int32_t kGuardTexts[8] = {8167, 8170, 8172, 8175, 8177, 8180, 8183, 8184};
constexpr float kWalkSpeed = 2.5f;   // yd/s: GetSpeed(MOVE_WALK)
uint32_t walkMs(const Entity& e, float x, float y) { return 1000u + (uint32_t)(std::hypot(e.x - x, e.y - y) / (kWalkSpeed * 0.001f)); }
void face(Entity& a, const Entity& b) { a.o = std::atan2(b.y - a.y, b.x - a.x); }
}  // namespace

void World::swWalk(Entity& e, float x, float y, float z, bool run, uint32_t nowMs) {
    if (!e.summoned) {   // (a path step moves its home: remember the real one)
        bool known = false;
        for (const SwEvent::Home& h : sw_.homes) if (h.guid == e.guid) known = true;
        if (!known) sw_.homes.push_back({e.guid, e.homeX, e.homeY, e.homeZ, e.homeO});
    }
    while (sw_.paths.size() > 300) sw_.paths.pop_front();   // (long done)
    WaypointNode n; n.x = x; n.y = y; n.z = z;
    sw_.paths.emplace_back(1, n);
    Brain& b = brain(e, nowMs);
    b.path = &sw_.paths.back(); b.wp = 0; b.pathOnce = true; b.wpWaitUntil = nowMs; b.pathRun = run; b.escortQuest = 0;
}

const char* World::swGossipText(const Entity& e) const {
    if (e.entry == NPC_ROWE && e.alive()) {
        const bool ready = (questInLog(QUEST_RENDEZVOUS) && questComplete(QUEST_RENDEZVOUS)) ||
                           (questDone(QUEST_RENDEZVOUS) && !questDone(QUEST_MASQUERADE) && !questInLog(QUEST_MASQUERADE));
        if (ready && !sw_.windsorUp && !sw_.roweStep) return "Let Marshal Windsor know that I am ready.";
    }
    if (e.entry == NPC_WINDSOR && e.guid == sw_.windsor && e.alive() && sw_.accepted && !sw_.beginQuest)
        return "I am ready, as are my forces. Let us end this masquerade!";
    return nullptr;
}

bool World::swGossipSelect(Entity& e, uint32_t nowMs) {
    if (e.entry == NPC_ROWE) {
        sw_.rowe = e.guid; sw_.roweStep = 1; sw_.roweAt = nowMs + 2000;   // (m_bEventProcessed)
        sw_.roweFlags = e.npcFlags;
        e.npcFlags &= ~1u; emit(SimEvent::UnitField, e.guid, 0, 147, (int32_t)e.npcFlags, 0, 0);
        return true;
    }
    if (e.entry == NPC_WINDSOR) {
        sw_.beginQuest = true;
        aiSay(e, 8208, -1, nullptr);   // SAY_WINDSOR12
        e.npcFlags = 0; emit(SimEvent::UnitField, e.guid, 0, 147, 0, 0, 0);
        sw_.at = nowMs;
        return true;
    }
    return false;
}

void World::swQuestAccepted(uint32_t quest, Entity* giver, uint32_t nowMs) {
    if (quest != QUEST_MASQUERADE || !giver || giver->entry != NPC_WINDSOR || giver->guid != sw_.windsor) return;
    sw_.beginQuest = true; sw_.accepted = true; sw_.greet = false;
    sw_.despawnAt = nowMs + 30u * 60000u;
    sw_.at = nowMs + 1000;
    giver->npcFlags &= ~2u; emit(SimEvent::UnitField, giver->guid, 0, 147, (int32_t)giver->npcFlags, 0, 0);
}

World::SwHomePt World::swHomeOf(const Entity& e) const {
    for (const SwEvent::Home& h : sw_.homes) if (h.guid == e.guid) return {h.x, h.y, h.z, h.o};
    return {e.homeX, e.homeY, e.homeZ, e.homeO};
}

void World::swPokeRowe(uint32_t nowMs) {   // PokeRowe: Squire Rowe lets players proceed again
    (void)nowMs;
    if (sw_.roweKnows) return;
    sw_.roweKnows = true;
    sw_.windsorUp = false;
}

// Squire Rowe: out to the flare, kneel, back, Windsor summoned, home
void World::swTickRowe(uint32_t nowMs) {
    Entity* r = sw_.rowe ? entity(sw_.rowe) : nullptr;
    if (!r || !r->alive()) { sw_.roweStep = 0; return; }
    Brain& b = brain(*r, nowMs);
    const bool walking = b.path != nullptr;
    switch (sw_.roweStep) {
        case 1: if (nowMs < sw_.roweAt) return; swWalk(*r, kRowe[0].x, kRowe[0].y, kRowe[0].z, true, nowMs); sw_.roweStep = 2; break;
        case 2: if (walking) return; swWalk(*r, kRowe[1].x, kRowe[1].y, kRowe[1].z, true, nowMs); sw_.roweStep = 3; break;
        case 3: if (walking) return;
            emit(SimEvent::Emote, r->guid, 0, 68, 0, 0, 0);   // (EMOTE_ONESHOT_KNEEL)
            sw_.roweAt = nowMs + 5000; sw_.roweStep = 4; break;
        case 4: if (nowMs < sw_.roweAt) return;
            swWalk(*r, kRowe[0].x, kRowe[0].y, kRowe[0].z, true, nowMs); sw_.roweAt = nowMs + 1500; sw_.roweStep = 5; break;
        case 5: {
            if (nowMs < sw_.roweAt) return;
            Entity* w = summonCreature(NPC_WINDSOR, kSummon.x, kSummon.y, kSummon.z, kSummon.o, 0, nowMs);
            if (w) {
                sw_.windsor = w->guid; sw_.windsorUp = true; sw_.roweKnows = false;
                sw_.tick = 0; sw_.begin = true; sw_.beginAt = 0; sw_.summonHorse = sw_.shooHorse = sw_.greet = sw_.beginQuest = sw_.accepted = false;
                sw_.needCheck = sw_.phaseFinale = sw_.combatEnded = sw_.over = false;
                for (auto& g : sw_.guards) g = 0;
                for (auto& g : sw_.drags) g = 0;
                for (int i = 0; i < 6; ++i) sw_.guardNeed[i] = false;
                sw_.despawnAt = nowMs + 5u * 60000u;
                sw_.at = nowMs;
                w->mountDisplay = 2410; emit(SimEvent::UnitField, w->guid, 0, 133, 2410, 0, 0);   // (MOUNT_WINDSOR)
                w->npcFlags &= ~2u; emit(SimEvent::UnitField, w->guid, 0, 147, (int32_t)w->npcFlags, 0, 0);
                swWalk(*w, kWalk[0].x, kWalk[0].y, kWalk[0].z, true, nowMs);
            }
            sw_.roweStep = 6; break;
        }
        case 6: {
            const SwHomePt h = swHomeOf(*r); swWalk(*r, h.x, h.y, h.z, false, nowMs); sw_.roweStep = 7; break;
        }
        case 7: if (walking) return;
            r->npcFlags |= 1u; emit(SimEvent::UnitField, r->guid, 0, 147, (int32_t)r->npcFlags, 0, 0);
            aiSay(*r, 14389, -1, nullptr);   // SAY_SIGNAL_SENT
            sw_.roweStep = 0; break;
        default: sw_.roweStep = 0; break;
    }
}

void World::swEndScene(Entity& w, uint32_t nowMs) {   // EndScene: Bolvar and Anduin go home, Onyxia is gone
    if (Entity* bolvar = nearestOfEntry(NPC_BOLVAR, w.x, w.y, 150.0f)) {
        setStandState(*bolvar, 0);
        const SwHomePt h = swHomeOf(*bolvar);
        swWalk(*bolvar, h.x, h.y, h.z, false, nowMs);
    }
    if (Entity* anduin = nearestOfEntry(NPC_ANDUIN, w.x, w.y, 150.0f)) {
        const SwHomePt h = swHomeOf(*anduin);
        const uint32_t t = walkMs(*anduin, h.x, h.y);
        swWalk(*anduin, h.x, h.y, h.z, false, nowMs);
        sw_.finalAt = nowMs + t; sw_.phaseFinale = true;
    } else { sw_.finalAt = nowMs + 1000; sw_.phaseFinale = true; }
    w.despawnMs = nowMs + 7u * 60000u;   // (JustDied: DespawnOrUnsummon)
    sw_.over = true;
}

void World::tickStormwind(uint32_t nowMs) {
    swTickRowe(nowMs);
    // the end of it (UpdateAI_corpse): everyone faces home, then Rowe may go again
    if (sw_.over && sw_.phaseFinale && nowMs >= sw_.finalAt) {
        for (uint32_t en : {NPC_BOLVAR, NPC_ANDUIN})
            if (Entity* c = nearestOfEntry(en, kMove[15].x, kMove[15].y, 200.0f)) { c->o = swHomeOf(*c).o; if (en == NPC_BOLVAR) { c->npcFlags = data_->creature(en) ? data_->creature(en)->npcFlags : c->npcFlags; emit(SimEvent::UnitField, c->guid, 0, 147, (int32_t)c->npcFlags, 0, 0); } }
        for (uint64_t g : sw_.drags) if (Entity* d = entity(g)) if (d->alive() && d->entry == NPC_ELITE) {   // (the Elite Guards that lived are Royal Guards again)
            ekUpdateEntry(*d, NPC_ROYAL); d->victim = d->target = 0; d->threatCount = 0; d->hp = (int32_t)d->maxHp;
        }
        sw_.phaseFinale = false; sw_.over = false;
        swPokeRowe(nowMs);
        sw_.windsor = 0; sw_.windsorUp = false;
    }
    if (sw_.katranaBackAt && nowMs >= sw_.katranaBackAt) {   // (Katrana's 30 minutes are up)
        sw_.katranaBackAt = 0;
        if (Entity* k = entity(sw_.katrana)) { k->hidden = false; emit(SimEvent::Respawn, k->guid, 0, 0, 0); }
        sw_.katrana = 0;
    }
    Entity* w = sw_.windsor ? entity(sw_.windsor) : nullptr;
    if (!w) {
        if (sw_.windsor && !sw_.over) { swPokeRowe(nowMs); sw_.windsor = 0; sw_.windsorUp = false; }
        return;
    }
    if (sw_.over) return;
    if (!w->alive()) { swPokeRowe(nowMs); w->despawnMs = nowMs + 7u * 60000u; sw_.windsor = 0; sw_.windsorUp = false; return; }
    swUpdate(*w, nowMs);
}

void World::swUpdate(Entity& w, uint32_t nowMs) {
    SwEvent& s = sw_;
    Entity* player = player_;
    auto say = [&](Entity& who, int32_t id, Entity* to = nullptr) { aiSay(who, id, -1, to); };
    auto near = [&](uint32_t entry) { return nearestOfEntry(entry, w.x, w.y, 150.0f); };
    auto guardAt = [&](int i) -> Entity* { return s.guards[i] ? entity(s.guards[i]) : nullptr; };
    auto setFlags = [&](Entity& e, uint32_t flags) { e.npcFlags = flags; emit(SimEvent::UnitField, e.guid, 0, 147, (int32_t)flags, 0, 0); };
    auto emote = [&](Entity& e, uint32_t id) { emit(SimEvent::Emote, e.guid, 0, id, 0, 0, 0); };

    if (nowMs >= s.despawnAt) {   // (in case of idle / afk players)
        swPokeRowe(nowMs);
        w.despawnMs = nowMs + 1; s.windsor = 0; s.windsorUp = false;
        return;
    }
    // the guards he knelt in line kneel when they arrive
    for (int i = 0; i < 6; ++i)
        if (s.guardNeed[i] && nowMs >= s.guardAt[i]) {
            if (Entity* g = guardAt(i)) { g->o = kMove[i + 7].o; setStandState(*g, 8); }
            s.guardNeed[i] = false;
        }
    // the guards of the city who see him pass: a salute and a line
    if (s.needCheck && w.y >= 360.0f)
        for (Entity& g : pool_) {
            if (!g.used || g.objType != 3 || !g.alive() || (g.entry != NPC_CITY_GUARD && g.entry != NPC_ROYAL && g.entry != NPC_PATROL)) continue;
            if (std::hypot(g.x - w.x, g.y - w.y) >= 8.0f) continue;
            bool known = false;
            for (int i = 0; i < 30; ++i) if (s.guards[i] == g.guid) known = true;
            if (known) continue;
            int slot = -1;
            for (int i = 0; i < 30; ++i) if (!s.guards[i]) { slot = i; break; }
            if (slot < 0) continue;
            face(g, w); emote(g, 66);   // (EMOTE_ONESHOT_SALUTE)
            say(g, kGuardTexts[rng_.below(8)]);
            s.guards[slot] = g.guid;
        }
    if (s.begin) {   // he rides up to the first point, waits three seconds
        if (std::hypot(w.x - kWalk[0].x, w.y - kWalk[0].y) < 2.0f) {
            if (!s.beginAt) s.beginAt = nowMs + 3000;
            if (nowMs >= s.beginAt) {
                s.begin = false;
                if (Entity* rowe = nearestOfEntry(NPC_ROWE, w.x, w.y, 50.0f)) emote(*rowe, 66);
                s.at = nowMs + 2000; s.summonHorse = true;
            }
        }
    }
    if (s.summonHorse && nowMs >= s.at) {   // the horse is dismissed: Mercutio stands beside him
        s.summonHorse = false;
        w.mountDisplay = 0; emit(SimEvent::UnitField, w.guid, 0, 133, 0, 0, 0);
        if (Entity* m = summonCreature(NPC_MERCUTIO, w.x + 1.5f, w.y, w.z, w.o, 60000, nowMs)) { s.mercutio = m->guid; face(w, *m); }
        s.shooHorse = true; s.at = nowMs + 2000;
    }
    if (s.shooHorse && nowMs >= s.at) {
        s.shooHorse = false;
        if (Entity* m = entity(s.mercutio)) {
            say(w, 8091);   // SAY_WINDSOR1
            swWalk(*m, -9148.395508f, 371.322174f, 90.543655f, true, nowMs);
            m->despawnMs = nowMs + 20000;
        }
        s.greet = true; s.at = nowMs + 5000;
    }
    if (!s.beginQuest) {
        if (s.greet && nowMs >= s.at) {
            if (player) {
                face(w, *player);
                setFlags(w, w.npcFlags | 2u);   // (the quest giver again)
                say(w, 8090, player);   // SAY_WINDSOR2
            }
            s.greet = false;
        }
        return;
    }
    if (nowMs < s.at) return;

    uint32_t timer = 0;
    int eventGuard = 6;
    const int tick = s.tick;
    Entity* marcus = near(NPC_MARCUS);
    auto walkTo = [&](Entity& e, const Pt& p) -> uint32_t { const uint32_t t = walkMs(e, p.x, p.y); swWalk(e, p.x, p.y, p.z, false, nowMs); return t; };
    switch (tick) {
        case 0: s.despawnAt = nowMs + 20u * 60000u; say(w, 8107); timer = 5000; break;
        case 1: w.o = 0.659f; say(w, 8109); timer = 5000; break;
        case 2: {
            for (int i = 0; i < 6; ++i) {
                const Pt& p = kMove[i + 1];
                if (Entity* g = summonCreature(NPC_CITY_GUARD, p.x, p.y, p.z, p.o, 240000, nowMs)) { s.guards[i] = g->guid; setFlags(*g, g->npcFlags & ~1u); }
            }
            if (Entity* o = summonCreature(NPC_KATRANA, -9075.6f, 466.11f, 120.383f, 6.27f, 10000, nowMs)) {
                o->displayId = 11686; emit(SimEvent::UnitField, o->guid, 0, 131, 11686, 0, 0);   // (invisible)
                o->unitFlags |= 0x02000000u; emit(SimEvent::UnitField, o->guid, 0, 46, (int32_t)o->unitFlags, 0, 0);
                say(*o, 8119);
            }
            if (marcus) { swWalk(*marcus, kMove[0].x, kMove[0].y, kMove[0].z, false, nowMs); setStandState(*marcus, 0); }
            timer = walkTo(w, kWalk[1]);
            break;
        }
        case 3: if (marcus) say(*marcus, 8121); timer = 5000; break;
        case 4: say(w, 8123); timer = 5000; break;
        case 5: say(w, 8133); timer = 5000; break;
        case 6: if (marcus) say(*marcus, 8124); timer = 5000; break;
        case 7: if (marcus) say(*marcus, 8125); timer = 5000; break;
        case 8: if (marcus) say(*marcus, 8132); timer = 10000; break;
        case 9: say(w, 8126); timer = 5000; break;
        case 10: say(w, 8134); timer = 5000; break;
        case 11: if (marcus) { if (Entity* g = guardAt(0)) face(*marcus, *g); say(*marcus, 8127); } break;
        case 12: eventGuard = 0; break;
        case 13: eventGuard = 1; break;
        case 14: eventGuard = 2; timer = 5000; break;
        case 15: if (marcus) { if (Entity* g = guardAt(3)) face(*marcus, *g); say(*marcus, 8128); } break;
        case 16: eventGuard = 3; break;
        case 17: eventGuard = 4; break;
        case 18: eventGuard = 5; timer = 5000; break;
        case 19: if (marcus) { face(*marcus, w); say(*marcus, 8129); } timer = 5000; break;
        case 20: if (marcus) emote(*marcus, 66); timer = 5000; break;
        case 21: if (marcus) say(*marcus, 8130); timer = 5000; break;
        case 22:
            if (marcus) timer = walkTo(*marcus, kMove[13]);
            else timer = 1000;
            break;
        case 23:
            if (marcus) { setStandState(*marcus, 8); marcus->o = kMove[13].o; face(w, *marcus); say(w, 8205); }
            timer = 10000; break;
        case 24: if (Entity* g = guardAt(0)) face(w, *g); say(w, 8206); timer = 5000; break;
        case 28: s.needCheck = true; break;
        case 29:
            if (marcus) { setStandState(*marcus, 0); const SwHomePt h = swHomeOf(*marcus); swWalk(*marcus, h.x, h.y, h.z, false, nowMs); }   // (ForcedDespawn + Respawn: home again)
            break;
        case 43:
            s.despawnAt = nowMs + 10u * 60000u;
            s.beginQuest = false;
            setFlags(w, 1u);   // UNIT_NPC_FLAG_GOSSIP
            say(w, 8207);
            break;
        case 50:
            say(w, 8210);
            if (Entity* b = near(NPC_BOLVAR)) setFlags(*b, b->npcFlags & ~3u);
            if (Entity* k = near(NPC_KATRANA)) setFlags(*k, k->npcFlags & ~3u);
            timer = 4000; break;
        case 51: if (Entity* b = near(NPC_BOLVAR)) say(*b, 8212); break;
        case 52:
            if (Entity* a = near(NPC_ANDUIN)) swWalk(*a, kMove[14].x, kMove[14].y, kMove[14].z, true, nowMs);
            timer = 5000; break;
        case 53: if (Entity* k = near(NPC_KATRANA)) { face(w, *k); say(w, 8211); } timer = 5000; break;
        case 54: if (Entity* k = near(NPC_KATRANA)) say(*k, 8214); timer = 4000; break;
        case 55: if (Entity* k = near(NPC_KATRANA)) say(*k, 8215); timer = 10000; break;
        case 56: if (Entity* k = near(NPC_KATRANA)) say(*k, 8216); timer = 5000; break;
        case 57: say(w, 8218); timer = 5000; break;
        case 58: say(w, 8226, &w); timer = 5000; break;
        case 59: say(w, 8227); timer = 4000; break;
        case 60: say(w, 8219); timer = 5000; break;
        case 61: say(w, 8228, &w); timer = 2000; break;
        case 62: if (Entity* k = near(NPC_KATRANA)) castSpell(w, 20358, k->guid, nullptr, nowMs, false, 0); timer = 10000; break;   // (Windsor Read Tablets)
        case 63:
            if (Entity* k = near(NPC_KATRANA)) {
                s.katrana = k->guid;
                ekUpdateEntry(*k, NPC_ONYXIA);
                k->faction = 35; emit(SimEvent::UnitField, k->guid, 0, 35, 35, 0, 0);   // (immune to NPCs: nothing fights her yet)
                k->unitFlags |= 0x02u; emit(SimEvent::UnitField, k->guid, 0, 46, (int32_t)k->unitFlags, 0, 0);
                k->npcFlags = 0; emit(SimEvent::UnitField, k->guid, 0, 147, 0, 0, 0);
            }
            timer = 1000; break;
        case 64: if (Entity* b = near(NPC_BOLVAR)) say(*b, 8236, b); timer = 2000; break;
        case 65: {
            if (Entity* b = near(NPC_BOLVAR)) { timer = walkMs(*b, kMove[15].x, kMove[15].y); swWalk(*b, kMove[15].x, kMove[15].y, kMove[15].z, true, nowMs); }
            if (Entity* o = near(NPC_ONYXIA)) say(*o, 8235); else timer = 4000;
            break;
        }
        case 66: if (Entity* b = near(NPC_BOLVAR)) say(*b, 8237); break;
        case 67: if (Entity* o = near(NPC_ONYXIA)) say(*o, 8238); timer = 2000; break;
        case 68:
            if (Entity* o = near(NPC_ONYXIA)) {
                say(*o, 8239);
                int n = 0;
                for (Entity& g : pool_) {
                    if (!g.used || g.objType != 3 || !g.alive() || g.entry != NPC_ROYAL || std::hypot(g.x - o->x, g.y - o->y) > 25.0f || n >= 10) continue;
                    s.drags[n++] = g.guid;
                    ekUpdateEntry(g, NPC_ELITE);
                    g.faction = 35; emit(SimEvent::UnitField, g.guid, 0, 35, 35, 0, 0);   // (spawning: not yet)
                    if (rng_.below(3) == 0) say(g, 8245);
                }
            }
            timer = 4000; break;
        case 69:
            if (Entity* o = near(NPC_ONYXIA)) { (void)o; w.unitFlags |= 0x20000000u; emit(SimEvent::UnitField, w.guid, 0, 46, (int32_t)w.unitFlags, 0, 0); setStandState(w, 7); }   // (Windsor's Death: feigned)
            timer = 1500; break;
        case 70: say(w, 8247); timer = 1000; break;
        case 71:
            if (Entity* o = near(NPC_ONYXIA)) {
                say(*o, 8246);
                if (Entity* b = near(NPC_BOLVAR)) {
                    for (int i = 0; i < 10 && s.drags[i]; ++i)
                        if (Entity* g = entity(s.drags[i])) {
                            const CreatureTemplate* t = data_->creature(NPC_ELITE);
                            if (t) { g->faction = t->faction; emit(SimEvent::UnitField, g->guid, 0, 35, (int32_t)g->faction, 0, 0); }
                            ekHostileTo(*g, *b); ekHostileTo(*b, *g);
                        }
                }
            }
            timer = 5000; break;
        case 72:
            if (Entity* o = near(NPC_ONYXIA)) { say(*o, 8248); castSpell(*o, 20466, o->guid, nullptr, nowMs, true, 0); }
            timer = 1000; break;
        case 73:
            if (Entity* o = near(NPC_ONYXIA)) {   // ForcedDespawn: Katrana is away for thirty minutes
                ekUpdateEntry(*o, NPC_KATRANA);
                o->victim = o->target = 0; o->unitFlags &= ~0x02u; emit(SimEvent::UnitField, o->guid, 0, 46, (int32_t)o->unitFlags, 0, 0);
                o->hidden = true; emit(SimEvent::Vanish, o->guid, 0, 0, 0);
                s.katrana = o->guid; s.katranaBackAt = nowMs + 30u * 60000u;
            }
            timer = 15000; break;
        case 74:
            if (Entity* b = near(NPC_BOLVAR)) say(*b, 8266, b);
            /* falls through */
        case 75:
            s.tick = 100; s.phaseFinale = true;   // come back when combat is done
            timer = 0;
            s.at = nowMs + timer;
            return;   // (Tick = 100; the script's trailing Tick++ then makes it 101)
        case 76:
            if (Entity* b = near(NPC_BOLVAR)) {
                say(*b, 8249);
                setFlags(*b, b->npcFlags | 2u);
                setStandState(*b, 8);
            }
            timer = 1000; break;
        case 77: questEventHappens(QUEST_MASQUERADE); say(w, 8250); timer = 8000; break;
        case 78:
            say(w, 8251);
            engineDamage(w, w, w.hp + 1000000, 5, 0, nowMs, 0, false);   // (spell 5: death)
            swEndScene(w, nowMs);
            s.beginQuest = false;
            return;
        default: break;
    }
    if (eventGuard < 6) {
        float X = 0, Y = 0;
        uint32_t t = 0;
        if (Entity* g = guardAt(eventGuard)) {
            const Pt& p = kMove[eventGuard + 7];
            swWalk(*g, p.x, p.y, p.z, false, nowMs);
            X = g->x - p.x; Y = g->y - p.y;
            t = 1000u + (uint32_t)(std::hypot(X, Y) / (kWalkSpeed * 0.001f));
        } else t = 1000;
        s.guardAt[eventGuard] = nowMs + t;
        s.guardNeed[eventGuard] = true;
        timer = 1000;
    }
    if (tick > 26 && tick < 44) {
        const Pt& p = kWalk[tick - 25];
        timer = walkTo(w, p);
        w.o = p.o;
    } else if (tick > 44 && tick < 50) {
        const Pt& p = kWalk[tick - 26];
        timer = walkTo(w, p);
        w.o = p.o;
    } else if (s.phaseFinale) {
        Entity* b = near(NPC_BOLVAR);
        if (b) {
            bool fighting = false;
            for (uint64_t g : s.drags) if (Entity* d = g ? entity(g) : nullptr) if (d->alive() && d->entry == NPC_ELITE) fighting = true;
            if (!fighting && !s.combatEnded) {
                swWalk(*b, -8447.39f, 335.35f, 121.747f, false, nowMs);
                s.combatEnded = true;
                s.at = nowMs + 5000;
                s.tick = 76;
                return;
            }
        }
    }
    s.tick = tick + 1;
    s.at = nowMs + timer;
}

}  // namespace offline
}  // namespace w3n
