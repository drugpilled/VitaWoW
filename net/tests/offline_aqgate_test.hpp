// Parity gap 6: the Ahn'Qiraj gate event (silithus.cpp npc_anachronos_the_ancient, scarab_gongAI). Needs the pack that
// tools/offline_data/add_aq_gate.py patched: ONLY_AQGATE=1 ./offline_spells_test <that pack>
#pragma once
#include <memory>
#define AQ_HARNESS(h) auto h##_box = std::make_unique<Harness>(); Harness& h = *h##_box

static int parityAqGateTests(const WorldData& data) {
    std::string err;
    const uint32_t kBarrier = 176146, kRoots = 176147, kRunes = 176148;
    printf("\n== the Ahn'Qiraj gate: the pack ==\n");
    CHECK(data.quest(8519) != nullptr, "A Pawn on the Eternal Board (8519) is in the pack");
    const QuestDef* q = data.quest(8519);
    CHECK(q && std::find(q->goGivers.begin(), q->goGivers.end(), 180633u) != q->goGivers.end(), "the Crystalline Tear gives it");
    CHECK(q && std::find(q->enders.begin(), q->enders.end(), 15192u) != q->enders.end(), "Anachronos in Tanaris ends it");
    for (uint32_t e : {15381u, 15382u, 15423u, 15414u, 15421u, 15422u, 15424u})
        CHECK(data.creature(e) != nullptr, "creature %u is in the pack", e);
    for (uint32_t t : {10909u, 10935u, 10901u, 10930u}) CHECK(data.texts.count(t) != 0, "text %u is in the pack", t);
    for (uint32_t s : {25105u, 25107u, 25106u, 25145u, 25149u, 25150u, 25158u, 25170u}) CHECK(data.spellInfo(s) != nullptr, "spell %u is in the pack", s);
    CHECK(data.gameObject(180604) != nullptr, "Merithra's Wake is in the pack");
    CHECK(data.texts.count(11427) != 0, "the champion's announcement is in the pack");
    CHECK(data.quest(9422) == nullptr, "Scouring the Desert (Silithus outdoor PvP) stays out");
    if (!data.quest(8519) || !data.creature(15381)) { printf("  (this pack lacks the scene: run add_aq_gate.py)\n"); return 1; }

    auto obj = [&](World& w, uint32_t entry) -> Entity* {
        for (Entity& o : w.goPool_) if (o.used && o.entry == entry) return &o;
        return nullptr;
    };
    auto count = [&](World& w, uint32_t entry) { int n = 0; for (Entity& e : w.pool_) if (e.used && e.objType == 3 && e.entry == entry && e.alive()) ++n; return n; };
    auto chatHas = [&](Harness& h, const char* needle) {
        for (const auto& line : h.gs.chat) if (line.text.find(needle) != std::string::npos) return true;
        return false;
    };
    (void)chatHas;
    auto toStage = [&](Harness& h, World& w, uint32_t stage, uint32_t maxMs) {   // run until the scene is at (or past) a stage
        for (uint32_t t = 0; t < maxMs && w.aqg_.active && w.aqg_.stage < stage; t += 250) h.run(250);
        return !w.aqg_.active || w.aqg_.stage >= stage;
    };

    {   // ---- the whole scene
        printf("\n== A Pawn on the Eternal Board: the scene from the Crystalline Tear to the quest ==\n");
        removeSave("/tmp/w3d_offline_spells/aqgate_scene.w3d");
        AQ_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Gatekeeper"; ci.race = 1; ci.cls = 5;
        if (!h.start(data, "/tmp/w3d_offline_spells/aqgate_scene.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(500);
        p->level = 60; p->maxHp = 10000000; p->hp = 10000000;
        w.changeMap(1, -8040.0f, 1530.0f, 2.6f, 3.1f, h.now); h.run(2000);
        p = w.player();
        p->maxHp = 10000000; p->hp = 10000000;
        Entity* barrier = obj(w, kBarrier); Entity* roots = obj(w, kRoots); Entity* runes = obj(w, kRunes);
        CHECK(barrier && roots && runes, "the gate's three objects stand there (%d %d %d)", barrier != nullptr, roots != nullptr, runes != nullptr);
        if (!barrier || !roots || !runes) return 1;
        CHECK(barrier->goState == 1 && roots->goState == 1 && runes->goState == 1, "the gate is shut (%u %u %u)", barrier->goState, roots->goState, runes->goState);
        const uint64_t bg = barrier->guid, rg = roots->guid, ug = runes->guid;
        Entity* tear = w.summonObject(180633, -8028.91f, 1538.62f, 2.6094f, 0, 3600000, h.now);
        CHECK(tear != nullptr, "the Crystalline Tear");
        if (!tear) return 1;
        w.forceQuestForTest(8519);
        w.questAccepted(8519, tear->guid, h.now);
        CHECK(w.aqg_.active, "accepting it starts the scene");
        CHECK(count(w, 15381) == 1, "Anachronos the Ancient stands at the Tear");
        // a second accept (another character, say) while it runs starts nothing new
        w.questAccepted(8519, tear->guid, h.now);
        CHECK(count(w, 15381) == 1, "no second Anachronos");
        h.run(2600);
        CHECK(count(w, 15382) == 1 && count(w, 15378) == 1 && count(w, 15379) == 1 && count(w, 15380) == 1, "Fandral and the three dragons arrive");
        h.run(4000);
        const int kal = count(w, 15423), wasps = count(w, 15414), drones = count(w, 15421), tanks = count(w, 15422), cons = count(w, 15424);
        CHECK(kal == 20 && wasps == 6 && drones == 6 && tanks == 6 && cons == 3, "20 Kaldorei and 18 + 3 Qiraji (%d %d %d %d %d)", kal, wasps, drones, tanks, cons);
        barrier = w.gameObject(bg); roots = w.gameObject(rg); runes = w.gameObject(ug);
        CHECK(barrier && barrier->goState == 0 && barrier->hidden, "the shut gate is opened without a show (open, hidden)");
        int immune = 0;
        for (Entity& e : w.pool_) if (e.used && e.objType == 3 && e.entry == 15424 && (e.unitFlags & 0x200u)) ++immune;
        CHECK(immune == 3, "the conquerors are immune to creatures (%d)", immune);
        // the dragons run to the quest trigger and turn: wait for the Wake, Vengeance and Molten Rain stages
        CHECK(toStage(h, w, 12, 90000), "Merithra turns on the army (stage %u)", w.aqg_.stage);
        Entity* mer = w.entity(w.aqg_.merithra);
        CHECK(mer && mer->displayId != 0 && w.spellState(*mer).auraCount > 0, "Merithra has taken her dragon form (aura count %d)", mer ? w.spellState(*mer).auraCount : -1);
        CHECK(toStage(h, w, 14, 30000), "the Wake is cast on the army (stage %u)", w.aqg_.stage);
        int wakes = 0;
        for (Entity& o : w.goPool_) if (o.used && o.entry == 180604) ++wakes;
        CHECK(wakes == 3, "Merithra's Wake lies on each of the three conquerors (%d)", wakes);
        CHECK(toStage(h, w, 15, 30000), "Merithra takes off (stage %u)", w.aqg_.stage);
        h.run(4000);
        mer = w.entity(w.aqg_.merithra);
        CHECK(mer && mer->scriptFly && mer->z > 8.0f, "she flies: climbing (z %.1f)", mer ? mer->z : -1.f);
        CHECK(toStage(h, w, 21, 90000), "past the three dragons' attacks (stage %u)", w.aqg_.stage);
        barrier = w.gameObject(bg);
        CHECK(barrier && !barrier->hidden, "the gate is shown again, ready to close");
        CHECK(toStage(h, w, 32, 120000), "Anachronos at the gate, time stopped (stage %u)", w.aqg_.stage);
        CHECK(toStage(h, w, 36, 60000), "the gate closes (stage %u)", w.aqg_.stage);
        barrier = w.gameObject(bg); roots = w.gameObject(rg); runes = w.gameObject(ug);
        CHECK(barrier && roots && runes && barrier->goState == 1 && roots->goState == 1 && runes->goState == 1, "barrier, glyphs and roots are all closed");
        int frozen = 0;
        for (uint64_t g : w.aqg_.army) if (Entity* e = w.entity(g); e && (e->unitFlags & 0x02000000u)) ++frozen;
        CHECK(frozen > 0 || w.aqg_.army.empty(), "time stopped for the army (%d frozen)", frozen);
        for (int i = 0; i < 20 && w.aqg_.active && !w.questComplete(8519); ++i) h.run(10000);
        CHECK(w.questComplete(8519), "the quest is complete");
        h.run(30000);
        CHECK(!w.aqg_.active, "the scene is over");
        CHECK(count(w, 15423) == 0 && count(w, 15424) == 0 && count(w, 15414) == 0, "the army is gone");
        barrier = w.gameObject(bg);
        CHECK(barrier && barrier->goState == 1, "the gate is shut again, as it was");
        CHECK(count(w, 15381) == 0, "Anachronos is gone");
    }

    {   // ---- killing Anachronos aborts it; no new scene for 15 minutes
        printf("\n== A Pawn on the Eternal Board: Anachronos killed ==\n");
        removeSave("/tmp/w3d_offline_spells/aqgate_abort.w3d");
        AQ_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Gatebreaker"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/aqgate_abort.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(500);
        p->level = 60;
        w.changeMap(1, -8040.0f, 1530.0f, 2.6f, 3.1f, h.now); h.run(2000);
        Entity* tear = w.summonObject(180633, -8028.91f, 1538.62f, 2.6094f, 0, 3600000, h.now);
        w.forceQuestForTest(8519);
        w.questAccepted(8519, tear->guid, h.now);
        h.run(9000);
        CHECK(count(w, 15423) == 20, "the armies are up");
        Entity* a = w.entity(w.aqg_.anachronos);
        CHECK(a != nullptr, "Anachronos");
        if (a) { a->hp = 0; a->dead = true; }
        h.run(1000);
        CHECK(!w.aqg_.active, "the scene is over");
        CHECK(count(w, 15423) == 0 && count(w, 15414) == 0 && count(w, 15382) == 0, "the army and the cast are gone");
        Entity* barrier = obj(w, kBarrier);
        CHECK(barrier && barrier->goState == 1 && !barrier->hidden, "the gate stands shut, shown");
        w.forceQuestForTest(8519);
        w.questAccepted(8519, tear->guid, h.now);
        CHECK(!w.aqg_.active, "no new scene for 15 minutes");
    }

    {   // ---- the gong opens the gate, and it stays open
        printf("\n== Bang a Gong!: the gate opens ==\n");
        removeSave("/tmp/w3d_offline_spells/aqgate_gong.w3d");
        AQ_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Gongringer"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/aqgate_gong.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); Entity* p = w.player(); h.run(500);
        p->level = 60;
        w.changeMap(1, -8100.0f, 1525.0f, 3.0f, 3.1f, h.now); h.run(2000);
        Entity* gong = w.summonObject(180717, -8069.05f, 1641.72f, 27.03f, 0, 3600000, h.now);
        CHECK(gong != nullptr, "the Scarab Gong");
        w.setQuestState({}, {8743});   // (handed in: the quest wants the Scepter of the Shifting Sands)
        CHECK(w.questDone(8743), "Bang a Gong! is handed in");
        w.questRewarded(8743, gong->guid, h.now);
        CHECK(w.aqGong_.active, "the gate opening starts");
        h.run(100);
        CHECK(chatHas(h, "Champion of the Bronze Dragonflight"), "the champion is announced");
        h.run(1500);
        CHECK(obj(w, kRoots) && obj(w, kRoots)->goState == 0 && obj(w, kRunes)->goState == 1, "the roots are first");
        h.run(5500);
        CHECK(obj(w, kRunes)->goState == 0 && obj(w, kBarrier)->goState == 1, "the runes 5 s later");
        h.run(8500);
        CHECK(obj(w, kBarrier)->goState == 0, "the barrier 8 s after that");
        CHECK(!w.aqGong_.active, "and it is over");
        // leaving and coming back: the gate is open (the quest is done)
        w.changeMap(0, -9000.0f, 400.0f, 70.0f, 0, h.now); h.run(1000);
        w.changeMap(1, -8100.0f, 1525.0f, 3.0f, 3.1f, h.now); h.run(2000);
        CHECK(obj(w, kBarrier) && obj(w, kBarrier)->goState == 0 && obj(w, kRoots)->goState == 0 && obj(w, kRunes)->goState == 0, "the gate is open on coming back");
        // the scene, with the gate open: it closes it, then opens it again
        Entity* tear = w.summonObject(180633, -8028.91f, 1538.62f, 2.6094f, 0, 3600000, h.now);
        w.forceQuestForTest(8519);
        w.questAccepted(8519, tear->guid, h.now);
        h.run(9000);
        CHECK(w.aqg_.wasOpen, "the scene saw the gate open");
        for (int i = 0; i < 40 && w.aqg_.active; ++i) h.run(10000);
        CHECK(!w.aqg_.active && obj(w, kBarrier) && obj(w, kBarrier)->goState == 0, "afterwards the gate is open again");
    }
    return fails ? 1 : 0;
}
