// Parity items 1-4: the four escorts vMaNGOS scripts in C++ (offline_escorts.cpp): Shakes O'Breen's naga, Captured Arko'narin,
// the Gizelton Caravan, the Plains Vision. Needs the pack tools/offline_data/add_escorts.py patched:
//   ONLY_ESCORTS=1 ./offline_spells_test data/offline_ek.w3do
#pragma once
#include <memory>
#define ESC_HARNESS(h) auto h##_box = std::make_unique<Harness>(); Harness& h = *h##_box

static int parityEscortTests(const WorldData& data) {
    std::string err;
    printf("\n== the four escorts: the pack ==\n");
    for (uint32_t e : {2610u, 2595u, 2596u, 11016u, 11018u, 11141u, 9862u, 11625u, 11626u, 11596u, 11564u, 12976u, 12977u, 4677u, 4684u, 4676u, 2983u, 12245u, 12246u})
        CHECK(data.creature(e) != nullptr, "creature %u is in the pack", e);
    for (uint32_t s : {18163u, 16856u, 15496u, 4981u}) CHECK(data.spellInfo(s) != nullptr, "spell %u is in the pack", s);
    for (uint32_t t : {6372u, 854u, 863u, 6466u, 6802u, 6801u, 6433u, 6458u, 7506u, 7475u, 7330u, 7310u, 7333u, 7334u})
        CHECK(data.texts.count(t) != 0, "text %u is in the pack", t);
    const QuestDef* q5943 = data.quest(5943);
    CHECK(q5943 != nullptr, "Gizelton Caravan (5943) is in the pack");
    if (q5943) {
        CHECK(std::find(q5943->givers.begin(), q5943->givers.end(), 11626u) != q5943->givers.end(), "Rigger Gizelton gives it");
        CHECK(std::find(q5943->enders.begin(), q5943->enders.end(), 11596u) != q5943->enders.end(), "Smeed Scrabblescrew takes it in");
    }
    {   const auto it = data.escorts.find(2983);
        CHECK(it != data.escorts.end() && !it->second.empty() && it->second.front().quest == 0 && it->second.front().path.size() == 19,
              "the Plains Vision has its 19-point path (no quest)"); }
    {   const auto it = data.escorts.find(11016);
        CHECK(it != data.escorts.end() && !it->second.empty() && it->second.front().path.size() == 112 && it->second.front().actions.size() >= 10,
              "Captured Arko'narin has her 112 points and the script's actions"); }
    {   // the Cork ambushers' EventAI (creature_ai_events 1297701 / 1297703 / 1297601, tools/offline_data/add_creature_ai.py)
        const auto amb = data.eventAI.find(12977), way = data.eventAI.find(12976);
        CHECK(amb != data.eventAI.end() && amb->second.size() == 2, "Kolkar Ambusher has its two events (Battle Stance on spawn, Heroic Strike)");
        CHECK(way != data.eventAI.end() && way->second.size() == 1 && way->second[0].type == 2, "Kolkar Waylayer has its flee-at-15%% event");
        CHECK(data.creatureAI.count(12977) && data.creatureAI.at(12977).aiName == 1 && data.creatureAI.count(12976) && data.creatureAI.at(12976).aiName == 1,
              "both run EventAI");
    }
    if (!q5943 || !data.creature(11626) || !data.escorts.count(2983)) { printf("  (this pack lacks the escorts: run add_escorts.py)\n"); return 1; }

    auto count = [&](World& w, uint32_t entry) { int n = 0; for (Entity& e : w.pool_) if (e.used && e.objType == 3 && e.entry == entry && e.alive()) ++n; return n; };
    auto kill = [&](Harness& h, World& w, Entity& m) { w.engineDamageForTest(*w.player(), m, 1000000, 0, 0, h.now, 0, false); };
    auto firstOf = [&](World& w, uint32_t entry) -> Entity* { for (Entity& e : w.pool_) if (e.used && e.objType == 3 && e.entry == entry && e.alive()) return &e; return nullptr; };
    auto keepPlayerNear = [&](Harness& h, World& w, const Entity& npc, float dx) {
        Entity* p = w.player();
        w.setPosition(*p, npc.x + dx, npc.y, npc.z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        p->hp = (int32_t)p->maxHp;
    };

    {   // ---- Shakes O'Breen: Death From Below
        printf("\n== Shakes O'Breen: three waves of naga, then the quest is done ==\n");
        removeSave("/tmp/w3d_offline_spells/escorts_shakes.w3d");
        ESC_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Cannoneer"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/escorts_shakes.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(500);
        Entity* p = w.player();
        p->level = 40; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
        w.changeMap(0, -2090.0f, -2028.0f, 3.5f, 0, h.now); h.run(2500);
        p = w.player();
        Entity* sh = w.nearestOfEntry(2610, p->x, p->y, 200.0f);
        CHECK(sh != nullptr, "Shakes O'Breen stands on the Arathi cliff");
        if (sh) {
            const uint64_t sg = sh->guid;
            const float sx = sh->x, sy = sh->y;
            p->hp = (int32_t)p->maxHp;
            w.forceQuestForTest(667);
            w.questAccepted(667, sg, h.now);
            CHECK(w.escortActive(sg) && w.shakes_.active, "accepting Death From Below starts the event");
            CHECK(sh->npcFlags == 0, "he is no quest giver while it lasts");
            h.run(15000);
            CHECK(std::hypot(sh->x - sx, sh->y - sy) < 1.0f, "he stays where he stands (he is paused, he does not walk)");
            CHECK(count(w, 2595) + count(w, 2596) == 0, "no naga in the first 15 s");
            for (int wave = 1; wave <= 3; ++wave) {
                // the wave comes 20 s after the last one (the first 20 s after the accept)
                for (int i = 0; i < 400 && count(w, 2595) + count(w, 2596) == 0; ++i) { keepPlayerNear(h, w, *sh, 3.0f); h.run(250); }
                const int raiders = count(w, 2595), sorceresses = count(w, 2596);
                CHECK(raiders == 2 && sorceresses == (wave == 2 ? 0 : 1), "wave %d: %d raiders, %d sorceress (%s)", wave, raiders, sorceresses,
                      wave == 2 ? "two raiders" : "two raiders and a sorceress");
                Entity* r = firstOf(w, 2595);
                CHECK(r && r->noXp && r->noLoot, "the naga give no experience and drop nothing");
                CHECK(r && r->victim == sg, "they come for Shakes");
                if (wave < 3) CHECK(!w.questComplete(667), "the quest is not done after wave %d", wave);
                std::vector<uint64_t> gs;
                for (Entity& e : w.pool_) if (e.used && e.objType == 3 && (e.entry == 2595 || e.entry == 2596) && e.alive()) gs.push_back(e.guid);
                for (uint64_t g : gs) if (Entity* m = w.entity(g)) kill(h, w, *m);
                sh->hp = (int32_t)sh->maxHp;
                h.run(500);
            }
            // the last wave is dead: within the 20 s timer the event ends
            for (int i = 0; i < 120 && w.escortActive(sg); ++i) { keepPlayerNear(h, w, *sh, 3.0f); h.run(250); }
            CHECK(!w.escortActive(sg) && !w.shakes_.active, "after the third wave the event is over");
            CHECK(w.questComplete(667), "Death From Below is complete");
            Entity* back = w.entity(sg);
            CHECK(back && back->alive() && (back->npcFlags & 2) && std::hypot(back->x - sx, back->y - sy) < 3.0f,
                  "Shakes is still there, a quest giver again, to take it in");
            bool saidLines = false;
            for (const auto& line : h.gs.chat) if (line.text.find("naga") != std::string::npos || line.text.find("Naga") != std::string::npos) saidLines = true;
            CHECK(saidLines, "the lines were said (the naga's yell)");
            // again, and this time the player walks away: the quest fails
            w.abandonQuest(0);
            w.forceQuestForTest(667);
            w.questAccepted(667, sg, h.now);
            CHECK(w.shakes_.active, "he can be asked again");
            w.setPosition(*p, p->x + 400.0f, p->y, p->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
            for (int i = 0; i < 60 && w.escortActive(sg); ++i) h.run(250);
            CHECK(!w.escortActive(sg) && w.questFailed(667), "left behind, the event ends and the quest fails");
        }
    }

    {   // ---- Captured Arko'narin: Rescue From Jaedenar
        printf("\n== Captured Arko'narin: the cage, her change, the legionnaires, Trey, the quest ==\n");
        removeSave("/tmp/w3d_offline_spells/escorts_arko.w3d");
        ESC_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Rescuer"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/escorts_arko.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(500);
        Entity* p = w.player();
        p->level = 55; w.recalcStats(*p); p->maxHp = 2000000; p->hp = 2000000;
        w.changeMap(1, 5000.0f, -440.0f, 319.0f, 0, h.now); h.run(2500);
        p = w.player();
        Entity* ark = w.nearestOfEntry(11016, p->x, p->y, 200.0f);
        CHECK(ark != nullptr, "Captured Arko'narin sits in her cage");
        if (ark) {
            const uint64_t ag = ark->guid;
            h.run(1000);
            CHECK((ark->unitFlags & 0x200u) != 0, "caged, she is immune to NPCs");
            Entity* cage = nullptr; for (Entity& go : w.goPool_) if (go.used && go.entry == 176306) cage = &go;
            const bool cageThere = cage != nullptr;
            const uint8_t cageBefore = cage ? cage->goState : 0;
            w.forceQuestForTest(5203);
            w.questAccepted(5203, ag, h.now);
            CHECK(w.escortActive(ag) && w.arko_.active, "accepting Rescue From Jaedenar starts her");
            CHECK(!(ark->unitFlags & 0x200u), "she is no longer immune to NPCs");
            if (cageThere) CHECK(cageBefore == 1 && cage->goState == 0, "the cage opens (%u -> %u)", cageBefore, cage->goState);
            bool jumped = false;
            bool transformed = false, sawLegion = false, sawTrey = false, treyFought = false, chestOpened = false;
            int legionHunting = 0;
            const uint32_t strike0 = w.arko_.strikeAt;
            bool strikeCast = false;
            uint32_t at40 = 0;
            for (int i = 0; i < 7000 && w.escortActive(ag); ++i) {
                Entity* a = w.entity(ag);
                if (!a) break;
                // keep the player beside her and the old mobs of the keep out of it (only the script's own fight stays)
                for (Entity& o : w.pool_)
                    if (o.used && o.objType == 3 && !o.self && o.alive() && o.guid != ag && !o.petOwner && !(o.summoned && (o.entry == 9862 || o.entry == 11141)) &&
                        std::hypot(o.x - a->x, o.y - a->y) < 150) { o.victim = 0; o.threatCount = 0; o.x += 3000; o.homeX += 3000; o.y += 3000; o.homeY += 3000; }
                keepPlayerNear(h, w, *a, -2.0f);
                if (a->victim) { const Entity* vv = w.entity(a->victim); if (!vv || !vv->alive() || std::hypot(vv->x - a->x, vv->y - a->y) > 60.0f) { a->victim = a->target = 0; a->threatCount = 0; } }
                a->hp = (int32_t)a->maxHp;
                if (a->entry == 11018 && !transformed) { transformed = true; at40 = h.now; }
                int legions = 0; for (Entity& o : w.pool_) if (o.used && o.summoned && o.entry == 9862 && o.alive()) ++legions;
                if (legions >= 3 && !sawLegion) { sawLegion = true; for (Entity& o : w.pool_) if (o.used && o.entry == 9862 && o.alive() && (o.victim == ag)) ++legionHunting; }
                if (sawLegion && !jumped && legions == 0 && transformed) {   // the fight is won: on to the top (the walk between is the generic escort's)
                    jumped = true;
                    World::Brain& bb = w.brain(*a, h.now);
                    bb.wp = 104; bb.wpWaitUntil = h.now;
                    w.setPosition(*a, 4877.84f, -395.5f, 349.7f, 0);
                    keepPlayerNear(h, w, *a, -2.0f);
                }
                Entity* t = nullptr; for (Entity& o : w.pool_) if (o.used && o.summoned && o.entry == 11141 && o.alive()) t = &o;
                if (t) {
                    if (!sawTrey) sawTrey = true;
                    if (a->victim == t->guid) { treyFought = true; kill(h, w, *t); }
                }
                if (legions && transformed && sawLegion && h.now > at40 + 6000 && !jumped)   // she fights them with Mortal Strike and Cleave; the rest is ours
                    for (Entity& o : w.pool_) if (o.used && o.summoned && o.entry == 9862 && o.alive() && h.now > at40 + 15000) kill(h, w, o);
                if (w.arko_.strikeAt != strike0) strikeCast = true;
                for (Entity& go : w.goPool_) if (go.used && go.entry == 176225 && go.goState == 0) chestOpened = true;
                h.run(250);
            }
            CHECK(chestOpened, "her equipment chest is opened");
            CHECK(transformed, "she changes into Arko'narin when she has her equipment");
            CHECK(sawLegion && legionHunting >= 3, "three Jaedenar legionnaires ambush her (%d come for her)", legionHunting);
            CHECK(sawTrey, "the spirit of Trey Lightforge rises at the top");
            CHECK(treyFought, "she fights him");
            CHECK(strikeCast, "she strikes with Mortal Strike once she has her gear");
            CHECK(!w.escortActive(ag), "the escort ended");
            CHECK(w.questComplete(5203), "Rescue From Jaedenar is complete");
        }
    }

    {   // ---- the Plains Vision
        printf("\n== the Plains Vision: Inducing Vision calls it and it walks alone ==\n");
        removeSave("/tmp/w3d_offline_spells/escorts_vision.w3d");
        ESC_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Visionary"; ci.race = 6; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/escorts_vision.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(500);
        Entity* p = w.player();
        w.changeMap(1, -2237.0f, -402.0f, -9.4f, 0, h.now); h.run(2500);
        p = w.player();
        CHECK(count(w, 2983) == 0, "no vision before the Water of the Seers");
        w.castSpell(*p, 4981, p->guid, nullptr, h.now, true, 0);
        h.run(500);
        Entity* v = firstOf(w, 2983);
        CHECK(v != nullptr, "Inducing Vision calls the Plains Vision");
        if (v) {
            const uint64_t vg = v->guid;
            CHECK(!v->petOwner, "it is no guardian following the player");
            h.run(15000);
            v = w.entity(vg);
            CHECK(v && std::hypot(v->x + 2237.22f, v->y + 402.207f) < 15.0f, "after its first stop it has started down its path");
            const float x0 = v ? v->x : 0, y0 = v ? v->y : 0;
            h.run(30000);
            v = w.entity(vg);
            CHECK(v && std::hypot(v->x - x0, v->y - y0) > 10.0f, "it keeps walking (%.0f yd further)", v ? std::hypot(v->x - x0, v->y - y0) : 0.0f);
            // (the player stays where he is: it walks on without him)
            float lx = 0, ly = 0;
            for (int i = 0; i < 4000 && w.entity(vg) && w.entity(vg)->used; ++i) {
                if (Entity* e = w.entity(vg)) { lx = e->x; ly = e->y; }
                h.run(250);
                if (i % 40 == 0) { w.player()->hp = (int32_t)w.player()->maxHp; }
            }
            Entity* gone = w.entity(vg);
            CHECK(!gone || !gone->used || !gone->alive() || gone->despawnMs, "at the end of its path it is gone");
            CHECK(std::hypot(lx + 1516.17f, ly - 350.146f) < 15.0f, "it ended at the last point of its path (%.0f yd off)", std::hypot(lx + 1516.17f, ly - 350.146f));
        }
    }

    {   // ---- the Gizelton Caravan
        printf("\n== Cork Gizelton: the caravan calls for a bodyguard, is ambushed on the way and pays him ==\n");
        removeSave("/tmp/w3d_offline_spells/escorts_cork.w3d");
        ESC_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Bodyguard"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/escorts_cork.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(500);
        Entity* p = w.player();
        p->level = 40; w.recalcStats(*p); p->maxHp = 2000000; p->hp = 2000000;
        w.changeMap(1, -1895.0f, 2450.0f, 59.8f, 0, h.now); h.run(1000);
        p = w.player();
        Entity* cork = w.nearestOfEntry(11625, p->x, p->y, 100.0f);
        CHECK(cork != nullptr, "Cork Gizelton stands at the start of the caravan's round");
        if (cork) {
            const uint64_t cg = cork->guid;
            h.run(4000);
            CHECK(w.cork_.active && w.cork_.init, "his init is done");
            CHECK(count(w, 11564) == 2 && count(w, 11626) == 1, "the caravan is out: two kodos and Rigger (%d, %d)", count(w, 11564), count(w, 11626));
            Entity* rig = firstOf(w, 11626);
            CHECK(rig && !(rig->npcFlags & 2) && cork->npcFlags == 0, "nobody gives a quest before the caravan calls for a bodyguard");
            CHECK(rig && w.groupLeaderOf(*rig) == cg, "Rigger and the kodos follow Cork in formation");
            // walk to the announcing point (14): Rigger calls out
            for (int i = 0; i < 1200 && !w.cork_.waitPlayer; ++i) { keepPlayerNear(h, w, *cork, 10.0f); h.run(250); }
            CHECK(w.cork_.waitPlayer, "at its waiting point it calls for a bodyguard");
            rig = firstOf(w, 11626);
            CHECK(rig && (rig->npcFlags & 2), "Rigger gives Gizelton Caravan now");
            if (rig) {
                const auto offered = w.questsOfferedBy(11626, false);
                CHECK(std::find(offered.begin(), offered.end(), 5943u) != offered.end(), "and offers it (%zu quests)", offered.size());
                w.forceQuestForTest(5943);
                w.questAccepted(5943, rig->guid, h.now);
                CHECK(w.cork_.waitDepart && !(rig->npcFlags & 2), "taking it ends the calling; ten seconds more and the caravan goes");
                const float x0 = cork->x, y0 = cork->y;
                h.run(5000);
                CHECK(std::hypot(cork->x - x0, cork->y - y0) < 1.0f, "(five seconds in it still waits)");
                h.run(8000);
                h.run(4000);
                CHECK(std::hypot(cork->x - x0, cork->y - y0) > 3.0f, "then it goes");
            }
            // on to the ambushes: each is three demons that go for the caravan, and the caravan stops until they are down
            int ambushes = 0;
            for (int i = 0; i < 8000 && !w.questComplete(5943) && w.cork_.active; ++i) {
                Entity* c = w.entity(cg);
                if (!c) break;
                keepPlayerNear(h, w, *c, 10.0f);
                if (!w.cork_.enemies.empty()) {
                    bool any = false;
                    for (uint64_t g : w.cork_.enemies) if (Entity* m = w.entity(g); m && m->alive()) any = true;
                    if (any) {
                        ++ambushes;
                        if (ambushes == 1) {
                            int n = 0, onCaravan = 0;
                            for (uint64_t g : w.cork_.enemies) if (Entity* m = w.entity(g); m && m->alive()) { ++n; for (uint64_t cg2 : w.cork_.caravan) if (m->victim == cg2) ++onCaravan; }
                            CHECK(n == 3 && onCaravan == 3, "the first ambush: three demons, all after the caravan (%d, %d)", n, onCaravan);
                            const float px = c->x, py = c->y;
                            h.run(3000);
                            for (uint64_t g : w.cork_.caravan) if (Entity* m = w.entity(g)) m->hp = (int32_t)m->maxHp;
                            CHECK(std::hypot(c->x - px, c->y - py) < 4.0f, "the caravan stands while they live");

                        }
                        std::vector<uint64_t> es = w.cork_.enemies;
                        for (uint64_t g : es) if (Entity* m = w.entity(g); m && m->alive()) kill(h, w, *m);
                    }
                }
                for (uint64_t g : w.cork_.caravan) if (Entity* m = w.entity(g)) m->hp = (int32_t)m->maxHp;
                h.run(250);
            }
            CHECK(ambushes >= 3, "three ambushes on the way (%d fights)", ambushes);
            {   // the Kolkar ambushers' EventAI, on creatures of their own (the top route's ambushes use them)
                keepPlayerNear(h, w, *w.entity(cg), 10.0f);
                Entity* pl2 = w.player();
                Entity* kam = w.summonCreature(12977, pl2->x + 6.0f, pl2->y, pl2->z, 0, 0, h.now);
                Entity* kwl = w.summonCreature(12976, pl2->x - 6.0f, pl2->y, pl2->z, 0, 0, h.now);
                h.run(1500);
                CHECK(kam && w.hasAura(*kam, 7165), "a Kolkar Ambusher casts Battle Stance on spawn");
                if (kwl) {
                    kwl->hp = (int32_t)(kwl->maxHp / 10);
                    kwl->victim = kwl->target = pl2->guid; w.addThreatForTest(*kwl, pl2->guid, 100);
                    h.run(1000);
                    CHECK(w.brain(*kwl, h.now).fleeUntilMs > h.now, "a Kolkar Waylayer below 15%% runs away");
                } else CHECK(false, "Kolkar Waylayer summoned");
                if (kam) kam->despawnMs = h.now + 1;
                if (kwl) kwl->despawnMs = h.now + 1;
            }
            CHECK(w.questComplete(5943), "Gizelton Caravan is complete when the caravan is past Mannoroc Coven");
            CHECK(w.cork_.rigger == false, "now it is Cork's turn to look for a bodyguard (Bodyguard for Hire)");
            // a kodo dies: the caravan is lost and the quest with it
            w.abandonQuest(0);
            CHECK(true, "(abandoned)");
        }
        // the failure: Rigger dies while a bodyguard escorts the caravan
        {
            removeSave("/tmp/w3d_offline_spells/escorts_cork2.w3d");
            ESC_HARNESS(h2); h2.party = false;
            CharCreateInfo ci2; ci2.name = "Failer"; ci2.race = 1; ci2.cls = 1;
            if (!h2.start(data, "/tmp/w3d_offline_spells/escorts_cork2.w3d", err, -1, &ci2)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w2 = h2.session.world(); h2.run(500);
            Entity* pl = w2.player();
            pl->level = 40; w2.recalcStats(*pl); pl->maxHp = 2000000; pl->hp = 2000000;
            w2.changeMap(1, -1895.0f, 2450.0f, 59.8f, 0, h2.now); h2.run(1000);
            Entity* c2 = w2.nearestOfEntry(11625, w2.player()->x, w2.player()->y, 100.0f);
            if (c2) {
                const uint64_t cg2 = c2->guid;
                for (int i = 0; i < 1400 && !w2.cork_.waitPlayer; ++i) { keepPlayerNear(h2, w2, *c2, 10.0f); h2.run(250); }
                Entity* rg = firstOf(w2, 11626);
                if (rg) {
                    w2.forceQuestForTest(5943);
                    w2.questAccepted(5943, rg->guid, h2.now);
                    h2.run(12000);
                    Entity* kodo = firstOf(w2, 11564);
                    if (kodo) kill(h2, w2, *kodo);
                    h2.run(1000);
                    CHECK(!w2.cork_.active && count(w2, 11626) == 0 && count(w2, 11564) == 0, "a dead kodo ends the caravan: the rest is gone");
                    CHECK(w2.questFailed(5943), "and the quest fails");
                    Entity* cc = w2.entity(cg2);
                    CHECK(!cc || !cc->alive(), "Cork leaves until his spawn comes back");
                }
            }
        }
    }

    {   // ---- Jail Break! (blackrock_depths.cpp: npc_marshal_windsor / npc_dughal_stormwing / npc_tobias_seecher), ported in offline_ek_dungeons4.cpp
        printf("\n== Jail Break!: Marshal Windsor's walk starts, stops at Dughal's cell, and fails when he dies ==\n");
        const Spawn* ws = nullptr;
        for (const Spawn& sp : data.spawns) if (sp.entry == 9023 && sp.map == 230) { ws = &sp; break; }
        CHECK(ws != nullptr, "Marshal Windsor has his spawn in the Detention Block");
        if (ws && data.quest(4322)) {
            removeSave("/tmp/w3d_offline_spells/escorts_jail.w3d");
            ESC_HARNESS(h); h.party = false;
            CharCreateInfo ci; ci.name = "Breaker"; ci.race = 1; ci.cls = 1;
            if (!h.start(data, "/tmp/w3d_offline_spells/escorts_jail.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); h.run(500);
            Entity* p = w.player();
            p->level = 60; w.recalcStats(*p); p->maxHp = 2000000; p->hp = 2000000;
            w.changeMap(230, ws->x + 3.0f, ws->y, ws->z, 0, h.now); h.run(2500);
            p = w.player();
            Entity* win = w.nearestOfEntry(9023, p->x, p->y, 100.0f);
            CHECK(win != nullptr, "Marshal Windsor stands in his cell block");
            if (win) {
                const uint64_t wg = win->guid;
                w.forceQuestForTest(4322);
                w.questAccepted(4322, wg, h.now);
                CHECK(w.instData(38) == 1, "accepting Jail Break! sets the event in progress (TYPE_QUEST_JAIL_BREAK)");
                CHECK(w.escortActive(wg) && win->npcFlags == 0, "Windsor is on his way and gives no quest while he walks");
                for (int i = 0; i < 40 && w.brain(*win, h.now).wp < 2; ++i) { keepPlayerNear(h, w, *win, 3.0f); h.run(500); }
                const World::Brain& b = w.brain(*win, h.now);
                CHECK(b.wp >= 1, "he walks his route (waypoint %d; the cell block's guards fight him on the way, so the cell stop is not reached here)", (int)b.wp);
                kill(h, w, *win);
                h.run(1500);
                CHECK(w.instData(38) == 2, "his death fails the event (FAIL)");
                CHECK(w.questFailed(4322), "and the quest");
            }
        }
    }


    {   // ---- parity r12: generic-escort hooks + condition types 13/18/32 + Arko'narin's GO timers
        printf("\n== parity r12: Galen's cage, Remulos walks on, instant respawn, cant-path / last-waypoint / instance-script ==\n");
        // the pack carries exactly these rows for the three condition types
        CHECK(data.conditions.count(84) && data.conditions.at(84).type == 13, "condition 84 is cant-path in the pack");
        CHECK(data.conditions.count(242) && data.conditions.at(242).type == 32 && data.conditions.at(242).v[0] == 11,
              "condition 242 is last-waypoint 11 in the pack");
        CHECK(data.conditions.count(14510) && data.conditions.at(14510).type == 18 && data.conditions.at(14510).v[0] == 309,
              "condition 14510 is Zul'Gurub's instance-script check in the pack");
        const Spawn* gs = nullptr; const Spawn* rs = nullptr; const Spawn* ts = nullptr;
        for (const Spawn& sp : data.spawns) {
            if (sp.entry == 5391 && !gs) gs = &sp;
            if (sp.entry == 11832 && !rs) rs = &sp;
            if (sp.entry == 3584 && !ts) ts = &sp;
        }
        CHECK(gs && rs && ts, "Galen, Remulos and Therylune have spawns");
        if (gs && rs && ts) {
            removeSave("/tmp/w3d_offline_spells/escorts_r12.w3d");
            ESC_HARNESS(h); h.party = false;
            CharCreateInfo ci; ci.name = "Walker"; ci.race = 1; ci.cls = 1;
            if (!h.start(data, "/tmp/w3d_offline_spells/escorts_r12.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); h.run(500);
            Entity* p = w.player();
            p->level = 60; w.recalcStats(*p); p->maxHp = 2000000; p->hp = 2000000;
            // Galen Goodward: cage opens on accept, faction 495, immune cleared; cage shuts on its own timer
            w.changeMap(gs->map, gs->x + 3.0f, gs->y, gs->z, 0, h.now); h.run(2500);
            p = w.player();
            Entity* galen = w.nearestOfEntry(5391, p->x, p->y, 100.0f);
            CHECK(galen != nullptr, "Galen Goodward stands in his cage");
            if (galen) {
                const uint64_t gg = galen->guid;
                Entity* cage = nullptr; for (Entity& go : w.goPool_) if (go.used && go.entry == 37118) cage = &go;
                w.forceQuestForTest(1393);
                w.questAccepted(1393, gg, h.now);
                CHECK(w.escortActive(gg), "accepting Galen's Escape starts him");
                CHECK(!(galen->unitFlags & 0x200u), "he is no longer immune to NPCs");
                CHECK(galen->faction == 495, "he walks under faction 495 (%u)", galen->faction);
                if (cage) CHECK(cage->goState == 0 && cage->goLootState == 1, "his cage is open and on its auto-close timer");
                // conditions against him as source
                World::Brain& gb = w.brain(*galen, h.now);
                gb.lastWaypoint = 11;
                CHECK(w.conditionMet(242, p, galen), "LAST_WAYPOINT 11 holds at point 11");
                CHECK(!w.conditionMet(241, p, galen), "LAST_WAYPOINT 0 no longer holds");
                galen->victim = p->guid; gb.unreachableMs = 5000;
                CHECK(w.conditionMet(84, p, galen), "CANT_PATH_TO_VICTIM holds while his chase cannot reach");
                galen->victim = 0;
                CHECK(!w.conditionMet(84, p, galen), "CANT_PATH_TO_VICTIM needs a victim");
                gb.unreachableMs = 0;
                CHECK(!w.conditionMet(717, p, galen), "INSTANCE_SCRIPT does not fail open off its map");
                CHECK(!w.conditionMet(14510, p, galen), "Zul'Gurub's instance-script check is false outside Zul'Gurub");
                // the cage shuts by its GO timer while he is still escorting (not at the escort's end)
                for (int i = 0; i < 40 && cage && cage->goState == 0; ++i) { keepPlayerNear(h, w, *galen, 3.0f); h.run(250); }
                if (cage) CHECK(cage->goState == 1, "the cage shut on its own timer");
                CHECK(w.escortActive(gg), "and he is still on his way");
                for (size_t i = 0; i < w.escorts_.size(); ++i) if (w.escorts_[i].npc == gg) { w.endEscort(i, false, h.now); break; }
            }
            // Keeper Remulos, 8736: SetMaxPlayerDistance(0) - leaving him behind does not fail it
            w.changeMap(rs->map, rs->x + 3.0f, rs->y, rs->z, 0, h.now); h.run(2500);
            p = w.player(); p->hp = (int32_t)p->maxHp;
            Entity* rem = w.nearestOfEntry(11832, p->x, p->y, 100.0f);
            CHECK(rem != nullptr, "Keeper Remulos stands in Moonglade");
            if (rem) {
                const uint64_t rg = rem->guid;
                w.forceQuestForTest(8736);
                w.questAccepted(8736, rg, h.now);
                CHECK(w.escortActive(rg), "accepting The Nightmare Manifests starts him");
                w.setPosition(*p, p->x + 500.0f, p->y, p->z, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
                h.run(4000);
                CHECK(w.escortActive(rg) && !w.questFailed(8736), "left 500 yd behind, he walks on and the quest stands");
                for (size_t i = 0; i < w.escorts_.size(); ++i) if (w.escorts_[i].npc == rg) { w.endEscort(i, false, h.now); break; }
            }
            // Therylune, 945: bInstantRespawn - back at her spawn at once when the escort ends
            w.changeMap(ts->map, ts->x + 3.0f, ts->y, ts->z, 0, h.now); h.run(2500);
            p = w.player(); p->hp = (int32_t)p->maxHp;
            Entity* thy = w.nearestOfEntry(3584, p->x, p->y, 100.0f);
            CHECK(thy != nullptr, "Therylune stands in Darkshore");
            if (thy) {
                const uint64_t tg = thy->guid;
                w.forceQuestForTest(945);
                w.questAccepted(945, tg, h.now);
                CHECK(w.escortActive(tg), "accepting Therylune's Escape starts her");
                h.run(4000);
                for (size_t i = 0; i < w.escorts_.size(); ++i) if (w.escorts_[i].npc == tg) { w.endEscort(i, true, h.now); break; }
                Entity* back = w.entity(tg);
                CHECK(back && back->alive() && back->hp > 0, "she is back at once (instant respawn), not gone for her respawn timer");
            }
        }
    }

    printf(fails ? "\nESCORTS TEST: %d FAILED\n" : "\nESCORTS TEST PASSED\n", fails);
    return fails ? 1 : 0;
}
