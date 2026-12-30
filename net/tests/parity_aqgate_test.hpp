// WoWVita: the Ahn'Qiraj gate events (net/offline/offline_aqgate.cpp: "A Pawn on the Eternal Board" 8519 and the Scarab Gong's
// "Bang a Gong!" 8743) - ONLY_AQGATE=1. Included by offline_spells_test.cpp after its Harness / CHECK helpers.
#pragma once
#include <memory>

static int parity_aqgate_tests(const WorldData& data) {
    int fails = 0;
    std::string err;
    printf("\n== AQ gate: Anachronos' scene and the Scarab Gong ==\n");
    // The shipped pack predates the gate events' rows: lend what the patch script (tools/offline_data/add_aq_gate.py's
    // export) brings, so the test runs on either pack.
    WorldData& pack = const_cast<WorldData&>(data);
    auto lendText = [&](uint32_t id, const char* male) {
        if (pack.texts.count(id)) return;
        BroadcastText t; t.male = male; t.chatType = 0;
        pack.texts[id] = t;
    };
    for (uint32_t id = 10901; id <= 10935; ++id) lendText(id, "scene line");
    lendText(11427, "$n, Champion of the Bronze Dragonflight, has rung the Scarab Gong.");
    auto lendCreature = [&](uint32_t entry, uint32_t faction, int hp) {
        if (data.creature(entry)) return;
        CreatureTemplate t;
        t.entry = entry; t.name = "Lent"; t.displayId = 1;
        t.minLevel = t.maxLevel = 60; t.faction = faction; t.hp = (uint32_t)hp;
        t.dmgMin = 1; t.dmgMax = 2; t.speed = 7.0f;
        pack.creatures.push_back(t);
    };
    lendCreature(15381, 35, 100000); lendCreature(15382, 35, 100000);
    lendCreature(15378, 35, 100000); lendCreature(15379, 35, 100000); lendCreature(15380, 35, 100000);
    lendCreature(15423, 250, 1000); lendCreature(15414, 310, 1000); lendCreature(15421, 310, 1000); lendCreature(15422, 310, 1000);
    lendCreature(15424, 310, 5000); lendCreature(15454, 35, 100);
    auto lendObject = [&](uint32_t entry) {
        if (data.gameObject(entry)) return;
        GoTemplate g;
        g.entry = entry; g.type = 5; g.displayId = 1; g.name = "Lent";
        pack.goIndex[entry] = (uint32_t)pack.goTemplates.size();
        pack.goTemplates.push_back(g);
    };
    for (uint32_t e : {176146u, 176147u, 176148u, 180604u, 180633u, 180717u}) lendObject(e);
    auto lendQuest = [&](uint32_t id, const char* title, uint8_t flags) {
        if (data.quest(id)) return;
        QuestDef q;
        q.id = id; q.title = title; q.flags = flags;
        pack.quests.push_back(q);
    };
    lendQuest(8519, "A Pawn on the Eternal Board", 2);   // an event quest: only the scene completes it
    lendQuest(8743, "Bang a Gong!", 0);
    pack.indexQuests();

    {   // what the pack patch brings
        const QuestDef* q = data.quest(8519);
        CHECK(q && std::find(q->goGivers.begin(), q->goGivers.end(), 180633u) != q->goGivers.end(), "8519 is given by the Crystalline Tear (180633)");
        CHECK(q && std::find(q->enders.begin(), q->enders.end(), 15192u) != q->enders.end(), "... and taken by Anachronos (15192)");
        CHECK(!data.quest(9422), "9422 (Scouring the Desert, the Silithyst war effort) is not in the pack");
    }
    removeSave("/tmp/w3d_offline_spells/aqgate_a.w3d");
    auto box = std::make_unique<Harness>();
    Harness& h = *box;
    h.party = false;
    CharCreateInfo ci; ci.name = "Gatekeeper"; ci.race = 1; ci.cls = 5;
    if (!h.start(pack, "/tmp/w3d_offline_spells/aqgate_a.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; p->maxHp = 1000000; p->hp = 1000000;
    w.profiles_[0].mapId = 1;
    p->x = -8028.9f; p->y = 1538.6f; p->z = 2.6094f;
    h.run(800);
    auto chatHas = [&](const char* needle) {
        for (const auto& line : h.gs.chat) if (line.text.find(needle) != std::string::npos) return true;
        return false;
    };
    // the gate: the three objects stand shut (a fixture of its own, where the database puts them)
    auto gateObject = [&](uint32_t entry) -> Entity* {
        if (Entity* o = w.aqGateGo(entry, -8133.5f, 1525.2f, 30.0f)) return o;
        return w.summonObject(entry, -8133.5f, 1525.2f, 17.5f, 0, 24 * 3600 * 1000, h.now);
    };
    Entity* barrier = gateObject(176146); Entity* runes = gateObject(176148); Entity* roots = gateObject(176147);
    CHECK(barrier && runes && roots, "the gate's barrier, runes and roots exist");
    if (!barrier || !runes || !roots) return fails;
    for (Entity* g : {barrier, runes, roots}) { w.setObjectState(*g, 1); g->hidden = false; }
    const uint64_t gb = barrier->guid, gr = runes->guid, gt = roots->guid;
    CHECK(!w.aqGateOpen(), "a fresh game: the gong was never rung, the gate is shut");
    auto stateOf = [&](uint64_t g) { Entity* o = w.gameObject(g); return o ? (int)o->goState : -1; };

    // ---- 8519 accepted from the Crystalline Tear
    Entity* tear = w.summonObject(180633, -8028.91f, 1538.62f, 2.6094f, 0, 24 * 3600 * 1000, h.now);
    CHECK(tear != nullptr, "the Crystalline Tear stands where the database puts it");
    w.forceQuestForTest(8519);
    h.gs.chat.clear();
    w.questAccepted(8519, tear ? tear->guid : 0, h.now);
    CHECK(w.aqScene_.active, "accepting 8519 at the Tear starts the scene");
    Entity* an = w.entity(w.aqScene_.anachronos);
    CHECK(an && an->entry == 15381 && std::hypot(an->x - (-8028.91f), an->y - 1538.62f) < 1.0f,
          "Anachronos the Ancient is summoned at the Tear");
    CHECK(an && (an->unitFlags & 0x2u), "he stands not attackable (UNIT_FLAG_SPAWNING)");
    const uint64_t anG = an ? an->guid : 0;
    // a second accept while it runs summons no second Anachronos
    w.questAccepted(8519, tear ? tear->guid : 0, h.now);
    int ancients = 0;
    for (const Entity& e : w.pool_) if (e.used && e.entry == 15381) ++ancients;
    CHECK(ancients == 1, "the scene runs once (%d Anachronos)", ancients);
    h.run(2300);   // 0.1 s + 2 s: the other dragons and Fandral
    CHECK(w.aqScene_.fandral && w.aqScene_.merithra && w.aqScene_.caelestrasz && w.aqScene_.arygos,
          "Fandral and the three dragons arrive");
    CHECK(w.entity(w.aqScene_.merithra) && w.entity(w.aqScene_.merithra)->npcFlags == 0, "the dragons carry no npc flags");
    h.run(3500);   // stage 1 (3 s) + stage 2: the armies and the open gate
    int kaldorei = 0, qiraji = 0, conquerors = 0, wasps = 0, drones = 0, tanks = 0;
    for (uint64_t g : w.aqScene_.army) {
        Entity* e = w.entity(g);
        if (!e) continue;
        if (e->entry == 15423) { if (e->faction == 1608) ++kaldorei; }
        else if (e->faction == 14) ++qiraji;
        conquerors += e->entry == 15424; wasps += e->entry == 15414; drones += e->entry == 15421; tanks += e->entry == 15422;
    }
    CHECK(kaldorei == 20 && wasps == 6 && drones == 6 && tanks == 6 && conquerors == 3,
          "20 Kaldorei, 6 wasps / drones / tanks and 3 Conquerors take the field (%d %d %d %d %d)", kaldorei, wasps, drones, tanks, conquerors);
    CHECK(qiraji == 21, "the Qiraji are faction 14 (%d)", qiraji);
    CHECK(stateOf(gb) == 0 && stateOf(gr) == 0 && stateOf(gt) == 0, "the shut gate stands open for the battle (%d %d %d)",
          stateOf(gb), stateOf(gr), stateOf(gt));
    CHECK(w.gameObject(gb)->hidden && !w.aqScene_.aqOpen, "... invisible, remembered as shut before the scene");
    bool conqImmune = false;
    for (uint64_t g : w.aqScene_.army) if (Entity* e = w.entity(g); e && e->entry == 15424 && (e->unitFlags & 0x200u)) conqImmune = true;
    CHECK(conqImmune, "the Qiraji are immune to NPCs (UNIT_FLAG_IMMUNE_TO_NPC)");
    // through the dragons: Merithra, Arygos, Caelestrasz in turn
    bool sawMerithraRun = false, sawVisible = false, sawDragonForm = false;
    const uint32_t merithraBefore = w.entity(w.aqScene_.merithra) ? w.entity(w.aqScene_.merithra)->displayId : 0;
    uint32_t t = 0;
    for (; t < 120000 && w.aqScene_.active && w.aqScene_.stage < 21; t += 200) {
        h.run(200);
        if (const Entity* m = w.entity(w.aqScene_.merithra); m && m->displayId != merithraBefore) sawDragonForm = true;
        if (w.aqScene_.stage >= 10 && w.aqScene_.stage < 14) sawMerithraRun = true;
        if (w.aqScene_.stage >= 20 && !w.gameObject(gb)->hidden) sawVisible = true;
    }
    CHECK(sawMerithraRun, "Merithra attacks first (stage 10-13 reached)");
    CHECK(sawVisible, "the open gate is made visible for the close (AQ_PREPARE_CLOSE)");
    if (data.spellInfo(25105) && data.creature(15413)) CHECK(sawDragonForm, "Merithra takes her dragon form (spell 25105 -> template 15413's model)");
    else printf("  (this pack has no transform spells: the dragon form is not checked)\n");
    // Time Stop: Anachronos at the gate, the army frozen
    for (; t < 300000 && w.aqScene_.active && w.aqScene_.stage < 33; t += 200) h.run(200);
    CHECK(w.aqScene_.stage >= 33, "the scene reaches the barrier (stage %u)", w.aqScene_.stage);
    bool allFrozen = true; int frozen = 0;
    for (uint64_t g : w.aqScene_.army) if (Entity* e = w.entity(g); e && e->alive()) { ++frozen; if (!(e->unitFlags & 0x02000000u)) allFrozen = false; }
    CHECK(frozen > 0 && allFrozen, "Time Stop froze the whole army (%d not selectable)", frozen);
    CHECK(stateOf(gb) == 1, "the barrier closes first (%d)", stateOf(gb));
    for (; t < 400000 && w.aqScene_.active && w.aqScene_.stage < 36; t += 200) h.run(200);
    CHECK(stateOf(gb) == 1 && stateOf(gr) == 1 && stateOf(gt) == 1, "barrier, glyphs and roots shut (%d %d %d)", stateOf(gb), stateOf(gr), stateOf(gt));
    CHECK(!w.questComplete(8519), "the quest is not done before the epilogue");
    for (; t < 700000 && w.aqScene_.active; t += 200) h.run(200);
    CHECK(!w.aqScene_.active, "the scene ends (%u ms of 200 ms steps)", t);
    CHECK(w.questComplete(8519), "GroupEventHappens: 8519 is complete (go back to Anachronos in Tanaris)");
    CHECK(stateOf(gb) == 1 && stateOf(gr) == 1 && stateOf(gt) == 1, "the gate is shut again, as before the scene (%d %d %d)",
          stateOf(gb), stateOf(gr), stateOf(gt));
    CHECK(!w.gameObject(gb)->hidden && !w.gameObject(gr)->hidden && !w.gameObject(gt)->hidden, "... and visible");
    h.run(25000);   // Fandral's 15 s and Anachronos' flight
    int left = 0;
    for (const Entity& e : w.pool_)
        if (e.used && (e.entry == 15423 || e.entry == 15414 || e.entry == 15421 || e.entry == 15422 || e.entry == 15424 || e.entry == 15382 ||
                       e.entry == 15378 || e.entry == 15379 || e.entry == 15380) && e.summoned) ++left;
    CHECK(left == 0, "armies, Fandral and the dragons are gone (%d left)", left);
    CHECK(!w.entity(anG) || !w.entity(anG)->used, "Anachronos flew off");
    CHECK(chatHas("scene line") || chatHas("We must act quickly"), "the scene's lines reached the chat log");

    // ---- the scene runs again from a fresh accept after it ended; the gate was open before: it is given back open
    for (Entity* g : {w.gameObject(gb), w.gameObject(gr), w.gameObject(gt)}) w.setObjectState(*g, 0);
    w.setQuestState({}, {});
    w.forceQuestForTest(8519);
    w.questAccepted(8519, tear ? tear->guid : 0, h.now);
    CHECK(w.aqScene_.active, "accepting it again (a new character's run) starts the scene again");
    h.run(8000);
    CHECK(w.aqScene_.aqOpen && stateOf(gb) == 0, "a gate that stood open stays open through the battle");
    // ---- the gong aborts the scene
    w.setQuestState({}, {});
    for (Entity* g : {w.gameObject(gb), w.gameObject(gr), w.gameObject(gt)}) w.setObjectState(*g, 1);
    Entity* gong = w.summonObject(180717, -8085.0f, 1535.0f, 3.0f, 0, 24 * 3600 * 1000, h.now);
    CHECK(gong != nullptr, "the Scarab Gong");
    w.aqScene_.aqOpen = true;
    CHECK(w.aqScene_.active && w.aqScene_.stage >= 3, "the scene is running (stage %u)", w.aqScene_.stage);
    w.forceQuestForTest(8743);
    h.gs.chat.clear();
    w.questRewarded(8743, gong ? gong->guid : 0, h.now);
    CHECK(w.savedVariables_[30053] == 1 && w.aqGateOpen(), "the first turn-in counts the gong once (saved variable 30053)");
    CHECK(!w.aqScene_.active && w.aqScene_.blockUntil > h.now, "ringing the gong aborts the scene and blocks a new one for 15 minutes");
    CHECK(stateOf(gb) == 1 && stateOf(gr) == 1 && stateOf(gt) == 1, "the abort shut the gate quietly (%d %d %d)", stateOf(gb), stateOf(gr), stateOf(gt));
    CHECK(w.aqGong_.active, "the opening runs");
    h.run(200);
    CHECK(chatHas("Champion of the Bronze Dragonflight"), "the world is told who rang the gong (11427)");
    h.run(5000);   // the abort adds 8 s to the 1 s start: nothing yet
    CHECK(stateOf(gt) == 1 && stateOf(gr) == 1 && stateOf(gb) == 1, "the opening waits out the abort's 8 s (%d %d %d)", stateOf(gt), stateOf(gr), stateOf(gb));
    h.run(4300);
    CHECK(stateOf(gt) == 0 && stateOf(gr) == 1 && stateOf(gb) == 1, "first the roots open (%d %d %d)", stateOf(gt), stateOf(gr), stateOf(gb));
    h.run(5000);
    CHECK(stateOf(gr) == 0 && stateOf(gb) == 1, "5 s later the runes (%d %d)", stateOf(gr), stateOf(gb));
    h.run(8000);
    CHECK(stateOf(gb) == 0 && stateOf(gr) == 0 && stateOf(gt) == 0, "8 s later the barrier: the gate stands open");
    h.run(11000);
    CHECK(!w.aqGong_.active && w.savedVariables_.count(30052) && w.savedVariables_[30052] > 0, "the event ends and saves the time of the ringing (30052)");
    // a second turn-in only counts
    w.forceQuestForTest(8743);
    h.gs.chat.clear();
    w.questRewarded(8743, gong ? gong->guid : 0, h.now);
    h.run(300);
    CHECK(w.savedVariables_[30053] == 2 && !w.aqGong_.active && !chatHas("Champion of the Bronze Dragonflight"),
          "a later ringing only counts (no announcement, no event)");
    // the scene is blocked while the abort's time runs, then possible again
    w.setQuestState({}, {});
    w.forceQuestForTest(8519);
    w.questAccepted(8519, tear ? tear->guid : 0, h.now);
    CHECK(!w.aqScene_.active, "accepting 8519 right after the abort starts nothing (blocked)");
    // the object hook: a gate object spawned later comes up open
    CHECK(World::aqGateObject(176146) && World::aqGateObject(176147) && World::aqGateObject(176148) && !World::aqGateObject(180717),
          "the three gate objects are the ones the open state applies to");
    removeSave("/tmp/w3d_offline_spells/aqgate_a.w3d");
    return fails;
}
