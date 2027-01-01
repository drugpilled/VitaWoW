// Parity scripts: quest NPCs, objects and pets of the open world (offline_mobs.cpp and friends).
//   ONLY_MOBS=1 ./offline_spells_test data/offline_ek.w3do
// Included by offline_spells_test.cpp after its Harness / CHECK helpers.
#pragma once
#include <memory>

static int mobsTests(const WorldData& data) {
    std::string err;
    auto setup = [&](Harness& h, const char* path, std::string& e2) {
        removeSave(path);
        CharCreateInfo ci; ci.name = "Mobster"; ci.race = 1; ci.cls = 1;
        return h.start(data, path, e2, -1, &ci);
    };
    auto haveItem = [&](World& w, uint32_t item) {
        const CharacterProfile& pr = w.playerProfile();
        int n = 0; for (int i = 0; i < pr.bagCount; ++i) if (pr.bag[(size_t)i].entry == item) n += pr.bag[(size_t)i].count;
        return n;
    };
    printf("\n== quest NPCs and objects: the pack ==\n");
    for (uint32_t e : {6172u, 6177u, 2530u, 8612u, 10992u, 2284u, 10718u, 6669u, 6667u, 12921u, 12918u})
        CHECK(data.creature(e) != nullptr, "creature %u is in the pack", e);
    for (uint32_t g : {176195u, 1728u, 1729u, 1730u, 178205u, 178206u, 178207u, 164885u, 164881u})
        CHECK(data.gameObject(g) != nullptr, "object %u is in the pack", g);
    for (uint32_t s : {8593u, 3607u, 6821u, 20786u, 20783u, 16597u, 16596u, 16600u, 16599u, 16601u, 16598u})
        CHECK(data.spellInfo(s) != nullptr, "spell %u is in the pack", s);
    for (uint32_t t : {2283u, 8398u, 2704u, 3012u}) CHECK(data.texts.count(t) != 0, "text %u is in the pack", t);

    auto box = std::make_unique<Harness>(); Harness& h = *box; h.party = false;
    if (!setup(h, "/tmp/w3d_offline_spells/mobs_a.w3d", err)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); h.run(1500);
    Entity* p = w.player();
    p->level = 60; p->maxHp = 2000000000; p->hp = 2000000000;
    auto keepAlive = [&]() { if (Entity* q = w.player()) { q->maxHp = 2000000000; q->hp = 2000000000; } };

    {   printf("\n== Darkshore: the beached creatures hand their item ==\n");
        Entity* go = w.summonObject(175226, p->x + 3, p->y, p->z, 0, 600000, h.now);
        CHECK(go != nullptr, "a beached creature object stands");
        const int before = haveItem(w, 12289);
        w.forceQuestForTest(4722);
        w.questAccepted(4722, go ? go->guid : 0, h.now);
        CHECK(haveItem(w, 12289) == before + 1, "quest 4722 from the object gives the Beached Sea Turtle item (%d -> %d)", before, haveItem(w, 12289));
        w.forceQuestForTest(4723);
        w.questAccepted(4723, go ? go->guid : 0, h.now);
        CHECK(haveItem(w, 12242) >= 1, "quest 4723 gives the Beached Sea Creature item");
        w.questAccepted(4722, 0, h.now);
        CHECK(haveItem(w, 12289) == before + 1, "from anyone but an object nothing is handed");
    }
    {   printf("\n== Thousand Needles: the panther cage ==\n");
        Entity* cage = w.summonObject(176195, p->x + 6, p->y, p->z, 0, 600000, h.now);
        Entity* pan = w.summonCreature(10992, p->x + 7, p->y, p->z, 0, 0, h.now);
        CHECK(cage && pan, "cage and panther");
        if (cage && pan) {
            pan->unitFlags |= 0x2u | 0x100u;
            w.mobsObject(*cage, h.now);
            CHECK((pan->unitFlags & 0x100u) && !pan->victim, "without the quest the panther stays");
            w.forceQuestForTest(5151);
            w.mobsObject(*cage, h.now);
            CHECK(!(pan->unitFlags & 0x102u), "with quest 5151 the panther is free");
            CHECK(pan->victim == p->guid, "and goes for the player");
            pan->despawnMs = h.now + 1;
        }
    }
    {   printf("\n== Feralas: the Screecher Spirit ==\n");
        Entity* sp = w.summonCreature(8612, p->x + 5, p->y, p->z, 0, 0, h.now);
        CHECK(sp != nullptr, "the spirit stands");
        if (sp) {
            w.mobsTalked(*sp, h.now);
            CHECK(sp->unitFlags & 0x02000000u, "after the talk it is not selectable");
            sp->despawnMs = h.now + 1;
        }
    }
    {   printf("\n== Henze Faulk: lies dead until Symbol of Life ==\n");
        Entity* hz = w.summonCreature(6172, p->x + 5, p->y, p->z, 0, 0, h.now);
        CHECK(hz != nullptr, "Henze stands");
        if (hz) {
            const uint64_t g = hz->guid;
            h.run(500);
            hz = w.entity(g);
            CHECK(hz->standState == 7, "he lies dead (%u)", hz->standState);
            w.mobsSpellHit(*hz, *w.player(), 8593, h.now);
            CHECK(hz->standState == 0, "Symbol of Life stands him up");
            h.run(119000);
            hz = w.entity(g);
            CHECK(hz && hz->standState == 0, "still up before 2 minutes");
            h.run(3000);
            hz = w.entity(g);
            CHECK(hz && hz->standState == 7, "after 2 minutes he lies down again");
            hz->despawnMs = h.now + 1;
        }
    }
    {   printf("\n== Stranglethorn: Yenniku's Release ==\n");
        Entity* y = w.summonCreature(2530, p->x + 5, p->y, p->z, 0, 0, h.now);
        CHECK(y != nullptr, "Yenniku stands");
        if (y) {
            const uint64_t g = y->guid;
            const uint32_t f0 = y->faction;
            w.mobsSpellHit(*y, *w.player(), 3607, h.now);
            CHECK(y->faction == f0, "without quest 592 the spell does nothing");
            w.forceQuestForTest(592);
            w.mobsSpellHit(*y, *w.player(), 3607, h.now);
            CHECK(y->faction == 83 && y->emoteState == 64, "with it he is stunned and friendly");
            h.run(61000); keepAlive();
            y = w.entity(g);
            CHECK(y && y->faction == 28 && y->emoteState == 0, "after 60 s he is a Bloodscalp again (%u)", y ? y->faction : 0);
            if (y) y->despawnMs = h.now + 1;
        }
    }
    {   printf("\n== Hillsbrad: the Dusty Rug and the farmers ==\n");
        Entity* rug = w.summonObject(1728, p->x + 4, p->y, p->z, 0, 600000, h.now);
        Entity* keg = w.summonObject(1729, p->x + 8, p->y, p->z, 0, 600000, h.now);
        Entity* f1 = w.summonCreature(2284, p->x + 12, p->y, p->z, 0, 0, h.now);
        Entity* f2 = w.summonCreature(2284, p->x + 12, p->y + 2, p->z, 0, 0, h.now);
        CHECK(rug && keg && f1 && f2, "rug, keg and two farmers");
        if (rug && keg && f1 && f2) {
            const uint64_t g1 = f1->guid, g2 = f2->guid;
            w.mobsQuestRewarded(1, rug, h.now);
            h.run(2500); keepAlive();
            CHECK(w.entity(g1)->alive(), "the farmers are walking, not dead yet");
            h.run(5000); keepAlive();
            CHECK(w.entity(g1)->alive() && w.entity(g2)->alive(), "at the keg they are alive");
            h.run(4000); keepAlive();
            CHECK(!w.entity(g1)->alive() && !w.entity(g2)->alive(), "after the smoke both farmers are dead");
            bool smoke = false; for (Entity& o : w.goPool_) if (o.used && o.entry == 1730) smoke = true;
            CHECK(smoke, "the keg smokes");
        }
    }
    {   printf("\n== Felwood: a corrupted plant is cleansed ==\n");
        Entity* pl = w.summonObject(164885, p->x + 4, p->y + 5, p->z, 0, 600000, h.now);
        CHECK(pl != nullptr, "a plant");
        if (pl) {
            w.mobsQuestRewarded(1, pl, h.now);
            bool twin = false; for (Entity& o : w.goPool_) if (o.used && o.entry == 164881) twin = true;
            CHECK(twin, "its cleansed twin takes its place");
        }
    }
    {   printf("\n== Ashenvale: King of the Foulweed ==\n");
        Entity* m = w.summonObject(178206, p->x + 10, p->y, p->z, 0, 1200000, h.now);
        Entity* ban = w.summonObject(178205, p->x + 12, p->y, p->z, 0, 1200000, h.now);
        CHECK(m && ban, "mound and banner");
        if (m && ban) {
            const uint64_t mg = m->guid;
            CHECK(w.mobsEvent(6721, *w.player(), m, h.now), "the event starts on the mound");
            int n = 0; for (Entity& e : w.pool_) if (e.used && e.entry == 12921 && e.alive()) ++n;
            CHECK(n == 2, "two Enraged Foulweald (%d)", n);
            Entity* fw = nullptr; for (Entity& e : w.pool_) if (e.used && e.entry == 12921 && e.alive()) fw = &e;
            if (fw) {
                const uint64_t fg = fw->guid;
                h.run(3000); keepAlive();
                w.entity(fg)->hp = 0; w.onDeath(*w.entity(fg), *w.player(), h.now);
                h.run(300);
                n = 0; for (Entity& e : w.pool_) if (e.used && e.entry == 12921 && e.alive()) ++n;
                CHECK(n == 2, "a fallen one is replaced (%d)", n);
            }
            m = w.entity(mg);
            w.mobsEvent(6721, *w.player(), m, h.now);
            n = 0; for (Entity& e : w.pool_) if (e.used && e.entry == 12921 && e.alive()) ++n;
            CHECK(n == 2, "a second start while it runs adds nothing (%d)", n);
        }
    }
    {   printf("\n== Shahram ==\n");
        Entity* s = w.summonCreature(10718, p->x + 3, p->y, p->z, 0, 0, h.now);
        CHECK(s != nullptr, "Shahram stands");
        if (s) {
            const uint64_t g = s->guid;
            Entity* v = w.summonCreature(3098, p->x + 5, p->y, p->z, 0, 0, h.now);
            if (v) { s->victim = s->target = v->guid; }
            h.run(1000); keepAlive();
            h.run(11000); keepAlive();
            CHECK(w.entity(g) == nullptr || !w.entity(g)->alive() || w.entity(g)->despawnMs != 0, "he leaves after ten seconds");
        }
    }

    {   printf("\n== Eastern Plaguelands: Smokey's explosives, the caravan ==\n");
        for (uint32_t e : {16232u, 16226u, 12247u}) CHECK(data.creature(e) != nullptr, "creature %u is in the pack", e);
        CHECK(data.gameObject(177668) != nullptr && data.spellInfo(19250) != nullptr, "the mark and the explosives are in the pack");
        Entity* mark = w.summonObject(177668, p->x + 6, p->y + 6, p->z, 0, 600000, h.now);
        Entity* st = w.summonCreature(12247, p->x + 8, p->y + 6, p->z, 0, 0, h.now);
        CHECK(mark && st, "a mark and a Scourge Structure");
        if (mark && st) {
            const uint64_t sg = st->guid;
            w.forceQuestForTest(6041);
            const SpellInfo* sp = data.spellInfo(19250);
            CHECK(sp && w.mobsEplScriptEffect(*w.player(), *sp, 0, mark, h.now), "the explosives are a script effect on the mark");
            CHECK(!w.entity(sg)->alive(), "the structure is destroyed");
            CHECK(mark->despawnMs != 0 || mark->goSpawn >= 0, "the mark is gone");
        }
        // the caravan: a mule and a guard, one group
        Entity* mule = w.summonCreature(16232, p->x + 40, p->y, p->z, 0, 0, h.now);
        Entity* did = w.summonCreature(16226, p->x + 42, p->y, p->z, 0, 0, h.now);
        CHECK(mule && did, "a mule and Didier");
        if (mule && did) {
            w.joinCreatureGroup(*did, *mule, 2.0f, 0.0f, 0x7);
            const uint64_t mg = mule->guid, dg = did->guid;
            h.run(600); keepAlive();
            CHECK(w.entity(mg)->reactState == 0 && w.entity(dg)->reactState == 0, "both stand passive");
            CHECK(w.gossipMenuOf(*w.entity(dg)) == 7165, "Didier offers his first menu");
            w.entity(mg)->hp = w.entity(mg)->hp - 1;
            w.addThreatForTest(*w.entity(mg), w.player()->guid, 5);
            h.run(400); keepAlive();
            CHECK(w.entity(dg)->reactState == 2 && w.entity(mg)->reactState == 2, "a blow on the mule turns the whole caravan hostile");
            w.entity(mg)->hp = 0; w.onDeath(*w.entity(mg), *w.player(), h.now);
            w.aiJustDied(*w.entity(mg), w.player(), h.now);
            CHECK(w.mobs_[dg].t3 == 1, "Didier knows the mule died");
            w.entity(dg)->victim = w.entity(dg)->target = 0; w.entity(dg)->threatCount = 0;
            w.entity(dg)->x = w.entity(dg)->homeX; w.entity(dg)->y = w.entity(dg)->homeY;
            h.run(800); keepAlive();
            CHECK(w.mobs_[dg].t3 == 2 && w.gossipMenuOf(*w.entity(dg)) == 7168, "home, he tells and offers the second menu");
        }
        Entity* sw = w.summonObject(180795, p->x + 4, p->y + 4, p->z, 0, 600000, h.now);
        CHECK(sw != nullptr, "a Sandworm Base");
        if (sw) {
            const uint64_t g = sw->guid;
            w.mobsObject(*sw, h.now);
            CHECK(w.entity(g) && w.entity(g)->despawnMs != h.now + 1, "first use: it stays");
            w.mobsObject(*w.entity(g), h.now);
            CHECK(w.entity(g)->despawnMs == h.now + 1, "second use: it goes");
        }
    }
    {   printf("\n== engineering toys and novelty pets ==\n");
        for (uint32_t e : {2673u, 2674u, 12426u, 7527u, 8937u, 8836u, 8776u, 15073u, 14878u}) CHECK(data.creature(e) != nullptr, "creature %u is in the pack", e);
        Entity* d = w.summonCreature(2673, p->x + 6, p->y - 6, p->z, 0, 0, h.now);
        CHECK(d != nullptr, "a Target Dummy");
        if (d) {
            const uint64_t g = d->guid;
            h.run(500); keepAlive();
            CHECK(w.hasAuraFrom(*w.entity(g), 4044), "it carries its passive aura");
            h.run(14000); keepAlive();
            CHECK(w.entity(g)->alive(), "alive before 15 s");
            h.run(2000); keepAlive();
            CHECK(!w.entity(g)->alive(), "a corpse after 15 s");
        }
        Entity* mine = w.summonCreature(7527, p->x - 10, p->y, p->z, 0, 0, h.now);
        Entity* foe = w.summonCreature(3098, p->x - 30, p->y, p->z, 0, 0, h.now); if (foe) foe->faction = 14;   // a hostile (Kobold? a boar)
        CHECK(mine && foe, "a Land Mine and a foe");
        if (mine && foe) {
            const uint64_t mg = mine->guid, fg = foe->guid;
            mine->faction = w.player()->faction;
            h.run(11000); keepAlive();
            CHECK(w.entity(mg) && w.entity(mg)->alive(), "armed and waiting");
            w.entity(fg)->x = w.entity(mg)->x + 2; w.entity(fg)->y = w.entity(mg)->y;
            h.run(2500); keepAlive();
            CHECK(w.entity(mg) == nullptr || !w.entity(mg)->alive() || w.entity(mg)->despawnMs != 0, "an enemy within 5 yd sets it off");
            if (Entity* f = w.entity(fg)) f->despawnMs = h.now + 1;
        }
        Entity* bomb = w.summonCreature(8937, p->x, p->y - 10, p->z, 0, 0, h.now);
        if (bomb) {
            const uint64_t g = bomb->guid;
            h.run(1000); keepAlive();
            CHECK(w.hasAuraFrom(*w.entity(g), 13260) || w.mobs_[g].stage >= 1, "the bomb dispenser is armed");
            h.run(61000); keepAlive();
            CHECK(w.mobs_.count(g) == 0 || w.mobs_[g].stage == 2, "a minute on it explodes");
        }
        {   // Jubjub and the Dark Iron Mug
            Entity* mug = w.summonObject(165578, p->x + 2, p->y, p->z, 0, 600000, h.now);
            Entity* jj = w.summonCreature(14878, p->x + 9, p->y, p->z, 0, 0, h.now);
            CHECK(mug && jj, "a Dark Iron Mug and Jubjub");
            if (mug && jj) {
                const uint64_t jg = jj->guid, mg = mug->guid;
                const SpellInfo* sp = data.spellInfo(23845);
                CHECK(sp != nullptr, "Attract Jubjub is in the pack");
                if (sp) w.mobsScriptEffect(*w.player(), *sp, 0, jj, h.now);
                h.run(10000); keepAlive();
                CHECK(w.entity(mg) == nullptr || !w.entity(mg)->used || w.entity(mg)->despawnMs != 0, "Jubjub guzzles and the mug is gone");
                CHECK(w.entity(jg) && !w.brain(*w.entity(jg), h.now).scriptMove, "and he is free again");
                if (w.entity(jg)) w.entity(jg)->despawnMs = h.now + 1;
            }
        }
        Entity* hf = w.summonCreature(15073, p->x + 10, p->y + 10, p->z, 0, 0, h.now);
        if (hf) { const uint64_t g = hf->guid; h.run(2600); CHECK(w.mobs_[g].stage == 2, "the Hellfire visual after two seconds"); hf = w.entity(g); if (hf) hf->despawnMs = h.now + 1; }
        Entity* ch = w.summonCreature(8836, p->x + 10, p->y - 10, p->z, 0, 0, h.now);
        if (ch) {
            const uint64_t g = ch->guid;
            h.run(500); keepAlive();
            w.entity(g)->hp = w.entity(g)->hp - 1;
            h.run(500); keepAlive();
            CHECK(w.hasAuraFrom(*w.entity(g), 13168), "hurt, the Battle Chicken has Chicken Fury");
            w.entity(g)->despawnMs = h.now + 1;
        }
    }
    {   printf("\n== small objects and totems ==\n");
        Entity* cof = w.summonObject(122088, p->x + 5, p->y - 5, p->z, 0, 600000, h.now);
        CHECK(cof != nullptr, "a Containment Coffer");
        if (cof) { const uint64_t g = cof->guid; h.run(500); h.run(21000); CHECK(w.entity(g) == nullptr || !w.entity(g)->used || w.entity(g)->dead || w.entity(g)->despawnMs != 0, "it goes after 20 s"); }
        Entity* seal = w.summonObject(175321, p->x + 5, p->y - 8, p->z, 0, 600000, h.now);
        if (seal) { w.mobsObject(*seal, h.now); CHECK(seal->despawnMs == h.now + 1, "an Unforged Seal is gone when used"); }
        Entity* lever = w.summonObject(101833, p->x + 5, p->y + 8, p->z, 0, 600000, h.now);
        Entity* door = w.summonObject(16397, p->x + 7, p->y + 8, p->z, 0, 600000, h.now);
        if (lever && door) {
            door->goState = 1;
            CHECK(!w.mobsUseBlocked(*lever), "the lever works with the door shut");
            door->goState = 0;
            CHECK(w.mobsUseBlocked(*lever), "and does nothing with it open");
        }
        Entity* tg = w.summonCreature(5925, p->x - 5, p->y + 5, p->z, 0, 0, h.now);
        if (tg) {
            CHECK(data.spellInfo(8178) != nullptr, "Glebe's buff is in the pack");
            w.mobsSpellHit(*tg, *w.player(), 1243, h.now);
            tg->despawnMs = h.now + 1;
        }
    }
    {   printf("\n== Silithus: Geologist Larksbane's story, Krug Skullsplit's papers ==\n");
        for (uint32_t e : {15183u, 15180u, 15612u, 15613u, 15615u, 15616u, 15620u})
            CHECK(data.creature(e) != nullptr, "creature %u is in the pack", e);
        CHECK(data.gameObject(180514) != nullptr, "the Glyphed Crystal Prism is in the pack");
        for (uint32_t sp : {15588u, 25821u, 11427u, 25815u, 17138u}) CHECK(data.spellInfo(sp) != nullptr, "spell %u is in the pack", sp);
        for (uint32_t t = 10829; t <= 10854; ++t) if (t != 10834 && t != 10835) CHECK(data.texts.count(t) != 0, "text %u is in the pack", t);
        CHECK(data.texts.count(10762) != 0, "text 10762 is in the pack");
        for (uint32_t t = 1780131; t <= 1780139; ++t) CHECK(data.texts.count(t) != 0, "Krug's line %u is in the pack", t);
        {   const auto& t5 = data.texts.at(1780135);
            CHECK(t5.chatType == 2, "Krug's fifth line is an emote (%d)", (int)t5.chatType); }

        // Larksbane: The Calling turned in
        Entity* lk = w.summonCreature(15183, p->x + 12, p->y + 12, p->z, 0, 0, h.now);
        CHECK(lk != nullptr, "Larksbane stands");
        if (lk) {
            const uint64_t g = lk->guid;
            lk->npcFlags |= 3;
            w.silQuestRewarded(8312, lk, h.now);
            CHECK(w.sil_.find(g) == w.sil_.end() || w.sil_[g].stage == 0, "another quest starts nothing");
            w.silQuestRewarded(8315, lk, h.now);
            CHECK(!(w.entity(g)->npcFlags & 3), "turned in: no quests, no talk");
            auto prisms = [&]() { int n = 0; for (Entity& o : w.goPool_) if (o.used && o.entry == 180514 && o.despawnMs > h.now + 1000) ++n; return n; };
            CHECK(prisms() == 3, "three prisms stand (%d)", prisms());
            CHECK(w.sil_[g].stage == 1, "the story waits for its first line");
            h.run(4200); keepAlive();
            CHECK(w.sil_[g].stage == 2, "his first line is said after 4 s (%u)", (unsigned)w.sil_[g].stage);
            h.run(60000); keepAlive();
            CHECK(w.sil_[g].stage > 6 && w.sil_[g].stage < 28, "the story goes on (%u)", (unsigned)w.sil_[g].stage);
            CHECK(prisms() == 3, "the prisms stay through the story");
            h.run(200000); keepAlive();
            CHECK(w.sil_[g].stage == 0, "the story ends (%u)", (unsigned)w.sil_[g].stage);
            CHECK(prisms() == 0, "the prisms are gone (%d)", prisms());
            CHECK((w.entity(g)->npcFlags & 3) == 3, "he gives quests and talks again");
            w.entity(g)->despawnMs = h.now + 1;
        }

        // Krug
        w.forceQuestForTest(8731);
        const float oldX = p->x, oldY = p->y, oldZ = p->z;
        p->x = -7548.0f; p->y = 715.0f; p->z = -17.0f;   // (summons far from the player are culled: stand by the Hunter-Killer's road)
        Entity* kr = w.summonCreature(15612, p->x - 6, p->y, p->z, 0, 0, h.now);
        Entity* me = w.summonCreature(15613, p->x - 8, p->y + 3, p->z, 0, 0, h.now);
        Entity* sh = w.summonCreature(15615, p->x - 8, p->y - 3, p->z, 0, 0, h.now);
        Entity* gr = w.summonCreature(15616, p->x - 10, p->y, p->z, 0, 0, h.now);
        CHECK(kr && me && sh && gr, "Krug, Merok, Shai and a grunt");
        if (kr && me && sh && gr) {
            const uint64_t kg = kr->guid, mg = me->guid, sg = sh->guid;
            kr->npcFlags |= 3;
            CHECK(w.silGossipText(*kr) && !strcmp(w.silGossipText(*kr), "Continue."),
                  "with Field Duty under way Krug's first page is Continue.");
            CHECK(w.worldGossipText(*kr) != nullptr, "and the world's gossip carries it");
            CHECK(w.gossipSelectReopens(*kr), "selecting it shows the next page, not the event");
            CHECK(w.silGossipSelect(*kr, h.now), "Continue. is picked");
            CHECK(w.sil_[kg].stage == 0 && w.silGossipText(*w.entity(kg)) &&
                  !strcmp(w.silGossipText(*w.entity(kg)), "Very well, let's go!"),
                  "the second page offers to go, the event not started yet");
            w.gossipHello(*w.entity(kg));
            CHECK(w.silGossipText(*w.entity(kg)) && !strcmp(w.silGossipText(*w.entity(kg)), "Continue."),
                  "talking to him again starts back on the first page");
            CHECK(w.silGossipSelect(*w.entity(kg), h.now) && w.silGossipSelect(*w.entity(kg), h.now),
                  "through both pages, the gossip starts the event");
            CHECK(w.silGossipText(*w.entity(kg)) == nullptr, "not twice");
            CHECK(!(w.entity(kg)->npcFlags & 2), "Krug is no quest giver meanwhile");
            uint64_t hg = w.sil_[kg].hk;
            Entity* hk = hg ? w.entity(hg) : nullptr;
            CHECK(hk && hk->entry == 15620, "the Hunter-Killer comes");
            if (hk) CHECK(hk->faction == 35, "friendly while it walks (%u)", hk->faction);
            h.run(300); keepAlive();
            h.run(9800); keepAlive();
            CHECK(w.sil_[kg].n == 1, "Krug's first line after 10 s (%u)", (unsigned)w.sil_[kg].n);
            h.run(40000); keepAlive();
            CHECK(w.sil_[kg].n >= 6, "the speech goes on (%u)", (unsigned)w.sil_[kg].n);
            CHECK(w.entity(mg) && w.entity(sg) && std::fabs(w.entity(mg)->homeX - (-7542.45f)) < 0.1f && std::fabs(w.entity(sg)->homeX - (-7553.46f)) < 0.1f,
                  "Merok and Shai are sent to their posts");
            // the Hunter-Killer reaches the camp
            hk = w.entity(hg);
            if (hk) {
                for (int k = 0; k < 400 && hk && hk->faction != 14; ++k) { h.run(100); keepAlive(); hk = w.entity(hg); }   // it walks the last points
                h.run(200); keepAlive();
                hk = w.entity(hg);
                CHECK(hk && hk->faction == 14, "at the camp it turns hostile (%u)", hk ? hk->faction : 0u);
                bool onList = false;
                if (hk) for (int i = 0; i < hk->threatCount; ++i) if (hk->threat[i].who == kg) onList = true;
                CHECK(hk && (hk->victim == kg || onList), "and goes for Krug (victim %llx)", hk ? (unsigned long long)hk->victim : 0ull);
                CHECK(w.scriptFoes_.size() == 1 && w.canAttack(*hk, *w.entity(kg)) && w.canAttack(*w.entity(kg), *hk), "the two are enemies");
                if (hk) {   // Krug's death is a reset, the Hunter-Killer's the end
                    hk->hp = 0; w.onDeath(*hk, *w.player(), h.now); w.aiJustDied(*hk, w.player(), h.now);
                    CHECK(w.sil_[kg].stage == 2, "its death completes the event");
                    CHECK((w.entity(kg)->npcFlags & 2) != 0, "Krug is a quest giver again");
                    CHECK(w.silGossipText(*w.entity(kg)) == nullptr, "no second start while it is done");
                    h.run(3300); keepAlive();
                    CHECK(!w.sil_[kg].grunt, "the grunts have shouted");
                    w.sil_[kg].t2 = h.now;
                    h.run(300); keepAlive();
                    CHECK(w.sil_[kg].stage == 0, "thirty minutes on it can be run again");
                    CHECK(w.silGossipText(*w.entity(kg)) != nullptr && (w.entity(kg)->npcFlags & 1), "and Krug offers it");
                }
            }
            // a Hunter-Killer that vanishes resets the event
            w.silGossipSelect(*w.entity(kg), h.now); w.silGossipSelect(*w.entity(kg), h.now);
            hg = w.sil_[kg].hk;
            CHECK(w.sil_[kg].stage == 1 && hg, "started again");
            if (Entity* x = w.entity(hg)) x->despawnMs = h.now + 1;
            h.run(500); keepAlive();
            CHECK(w.sil_[kg].stage == 0, "the Hunter-Killer gone: the event resets");
            // Krug's death resets it too
            w.silGossipSelect(*w.entity(kg), h.now); w.silGossipSelect(*w.entity(kg), h.now);
            CHECK(w.sil_[kg].stage == 1, "started a third time");
            w.entity(kg)->hp = 0; w.onDeath(*w.entity(kg), *w.player(), h.now); w.aiJustDied(*w.entity(kg), w.player(), h.now);
            CHECK(w.sil_[kg].stage == 0, "Krug dead: the event resets");
            for (uint64_t g : {kg, mg, sg}) if (Entity* x = w.entity(g)) x->despawnMs = h.now + 1;
            if (gr) gr->despawnMs = h.now + 1;
        }
        p->x = oldX; p->y = oldY; p->z = oldZ;   // (the next sections stand where they did)
        p->dead = false; p->hp = (int32_t)p->maxHp;   // (the fight with Krug can leave the player dead: the next sections need them alive)
        w.clearAurasForTest(*p);
    }
    {   printf("\n== Durotar: Lazy Peons sleep, wake, work, sleep again ==\n");
        for (uint32_t e : {10556u, 11447u, 15047u, 14395u}) CHECK(data.creature(e) != nullptr, "creature %u is in the pack", e);
        for (uint32_t g : {175784u, 176589u}) CHECK(data.gameObject(g) != nullptr, "object %u is in the pack", g);
        for (uint32_t s : {17743u, 19938u, 24178u, 22948u, 12747u, 21748u, 8599u})
            CHECK(data.spellInfo(s) != nullptr, "spell %u is in the pack", s);
        for (uint32_t t : {5774u, 9502u}) CHECK(data.texts.count(t) != 0, "text %u is in the pack", t);
        p = w.player();
        Entity* pile = w.summonObject(175784, p->x + 18, p->y, p->z, 0, 600000, h.now);
        Entity* peon = w.summonCreature(10556, p->x + 8, p->y, p->z, 0, 0, h.now);
        CHECK(pile && peon, "a lumber pile and a Lazy Peon");
        if (pile && peon) {
            const uint64_t g = peon->guid;
            const float homeX = peon->x;
            w.forceQuestForTest(5441);
            h.run(500); keepAlive();
            peon = w.entity(g);
            CHECK(peon && w.hasAura(*peon, 17743), "the peon sleeps under Peon Sleeping");
            CHECK(w.castSpell(*w.player(), 19938, g, nullptr, h.now, true, 0) == 0, "Awaken Peon lands");
            int kills = -1;
            for (const auto& q : w.questLog_) if (q.id == 5441) kills = q.kills[0];
            CHECK(kills == 1, "Lazy Peons credits the woken peon (%d)", kills);
            h.run(3500); keepAlive();
            peon = w.entity(g);
            CHECK(peon && !w.hasAura(*peon, 17743), "3 s on, the sleep is off him");
            h.run(3000); keepAlive();
            peon = w.entity(g);
            CHECK(peon && peon->x > homeX + 0.5f, "and he walks toward the lumber pile (%.1f -> %.1f)", homeX, peon ? peon->x : 0);
            h.run(20000); keepAlive();
            peon = w.entity(g);
            CHECK(peon && peon->emoteState == 234, "at the pile he works (emote %u)", peon ? peon->emoteState : 0);
            w.castSpell(*w.player(), 19938, g, nullptr, h.now, true, 0);
            kills = -1;
            for (const auto& q : w.questLog_) if (q.id == 5441) kills = q.kills[0];
            CHECK(kills == 1, "waking a working peon credits nothing (%d)", kills);
            h.run(121000); keepAlive();
            peon = w.entity(g);
            CHECK(peon && peon->emoteState == 0, "after 2 minutes he stops working");
            h.run(20000); keepAlive();
            peon = w.entity(g);
            CHECK(peon && std::fabs(peon->x - homeX) < 2.0f && w.hasAura(*peon, 17743),
                  "he walks home and sleeps again (x %.1f, home %.1f)", peon ? peon->x : 0, homeX);
            if (peon) peon->despawnMs = h.now + 1;
            pile->despawnMs = h.now + 1;
        }
    }
    {   printf("\n== Feralas: Mushgog's timers, Invocation, Enrage, Black Lotus ==\n");
        p = w.player();
        p->dead = false; keepAlive();
        w.setPlayerInvulnerable(true);   // the Invocation drop must not kill the test player
        w.clearAurasForTest(*p);
        Entity* grin = w.summonCreature(14395, p->x + 30, p->y, p->z, 0, 0, h.now);
        Entity* mush = w.summonCreature(11447, p->x + 10, p->y, p->z, 0, 0, h.now);
        CHECK(grin && mush, "Griniblix and Mushgog");
        if (grin && mush) {
            const uint64_t g = mush->guid;
            w.addThreatForTest(*mush, p->guid, 1000);
            mush->victim = mush->target = p->guid;
            p->z = 200.0f;   // above the arena floor: the Invocation pulls him down
            h.run(1500); keepAlive();
            mush = w.entity(g); p = w.player();
            CHECK(mush && std::hypot(p->x - mush->x, p->y - mush->y) < 3.0f,
                  "the Invocation pulls the player onto Mushgog");
            CHECK(w.worldScripts_.count(g) && w.worldScripts_[g].flag2, "Griniblix announced the fight");
            for (int i = 0; i < 12; ++i) { h.run(500); keepAlive(); }   // (chunked: a recalc mid-run resets the 2B maxHp, and an unattended 6 s lets Mushgog kill the tester and evade, wiping the auras under test)
            p = w.player();
            mush = w.entity(g);
            CHECK(w.hasAura(*p, 12747) || w.hasAura(*p, 22948), "Roots / Spore Cloud landed on the player");
            mush = w.entity(g);
            if (mush) {
                // Enrage is attempted once, even mid-cast upstream: drop his health between casts
                for (int i = 0; i < 60; ++i) {
                    const auto& a = w.worldScripts_[g];
                    const UnitSpellState* st = w.spellStateIf(*mush);
                    if ((!st || !st->castSpell) && a.t > h.now + 1500 && a.t2 > h.now + 1500 && a.t3 > h.now + 1500) break;
                    h.run(500); keepAlive();
                    mush = w.entity(g);
                    if (!mush) break;
                }
                if (mush) mush->hp = (int32_t)(mush->maxHp / 10);
                h.run(2000); keepAlive();
                mush = w.entity(g);
                CHECK(mush && w.hasAura(*mush, 8599), "under 20 %% Mushgog enrages");
                mush->despawnMs = h.now + 1;
            }
            grin->despawnMs = h.now + 1;
        }
        int lotus = 0;
        for (int i = 0; i < 30; ++i) {
            Entity* m = w.summonCreature(11447, p->x + 20 + i, p->y + 20, p->z, 0, 0, h.now);
            if (!m) break;
            w.worldScriptsDied(*m, h.now);
            m->despawnMs = h.now + 1;
            h.run(100); keepAlive();
        }
        for (Entity& o : w.goPool_) if (o.used && o.entry == 176589) ++lotus;
        CHECK(lotus >= 1, "Mushgog's death leaves a Black Lotus 1 time in 6 (%d in 30)", lotus);
    }
    {   printf("\n== Zul'Gurub: the Jinxed Hoodoo Pile charms and dies ==\n");
        p = w.player();
        p->dead = false; keepAlive();
        w.clearAurasForTest(*p);
        Entity* far = w.summonCreature(15047, p->x + 20, p->y - 20, p->z, 0, 0, h.now);
        if (far) {
            h.run(1000); keepAlive();
            CHECK(!w.hasAura(*w.player(), 24178) && far->alive(), "a pile 20 yd away does nothing");
            far->despawnMs = h.now + 1;
            h.run(500); keepAlive();
        }
        p = w.player();
        Entity* pile = w.summonCreature(15047, p->x + 3, p->y, p->z, 0, 0, h.now);
        CHECK(pile != nullptr, "a Jinxed Hoodoo Pile");
        if (pile) {
            const uint64_t g = pile->guid;
            h.run(500); keepAlive();
            pile = w.entity(g);
            CHECK(w.hasAura(*w.player(), 24178), "Will of Hakkar is on the player within 5 yd");
            CHECK(pile && pile->alive(), "the pile lives while the charm holds");
            w.removeSpellAura(*w.player(), 24178);
            h.run(500); keepAlive();
            pile = w.entity(g);
            CHECK(!pile || !pile->alive(), "once the charm is gone the pile dies");
        }
    }
    w.setPlayerInvulnerable(false);
    {   printf("\n== Blackwing Lair: the Suppression Device vents, use disables it ==\n");
        CHECK(data.gameObject(179784) != nullptr && data.spellInfo(22247) != nullptr,
              "the Suppression Device and its trap spell are in the pack");
        Entity* dev = w.summonObject(179784, p->x + 3, p->y, p->z, 0, 600000, h.now);
        CHECK(dev != nullptr, "a Suppression Device stands");
        if (dev) {
            const uint64_t g = dev->guid;
            dev->goState = 1;   // GO_STATE_READY, as spawned
            bool vented = false;
            for (int t = 0; t < 70 && !vented; ++t) { h.run(100); keepAlive(); vented = w.hasAuraFrom(*w.player(), 22247); }
            CHECK(vented, "ready, it vents the Suppression Aura on the player within 5 s");
            const uint32_t savedMap = w.inst_.map;
            w.inst_.map = 469;   // Blackwing Lair (the script needs its instance)
            dev = w.entity(g);
            w.setPosition(*w.player(), dev->x + 2, dev->y, dev->z, 0);
            CHECK(w.useGameObject(*dev, h.now) == World::GoToggled && dev->goState == 0 && (dev->goFlags & 0x01u),
                  "using it disables it (active, in use)");
            const uint32_t rearm = w.mobs_[g].t - h.now;
            CHECK(rearm >= 30000 && rearm <= 120000, "it rearms in 30-120 s while Lashlayer lives (%u ms)", rearm);
            w.removeAurasOf(*w.player(), 22247, h.now);
            h.run(6000); keepAlive();
            CHECK(!w.hasAuraFrom(*w.player(), 22247), "disabled, it does not vent");
            // the rearm: the timer out, it is ready again and vents on the next 5 s beat
            w.mobs_[g].t = h.now;
            h.run(200); keepAlive();
            dev = w.entity(g);
            CHECK(dev && dev->goState == 1 && !(dev->goFlags & 0x01u), "the timer out, it rearms");
            vented = false;
            for (int t = 0; t < 130 && !vented; ++t) { h.run(100); keepAlive(); vented = w.hasAuraFrom(*w.player(), 22247); }
            dev = w.entity(g);
            CHECK(vented, "rearmed, it vents again (dev %p state %u dist %.1f timer-in %d)", (void*)dev,
                  dev ? dev->goState : 99, dev ? std::hypot(w.player()->x - dev->x, w.player()->y - dev->y) : -1,
                  (int)(w.mobs_[g].t - h.now));
            // spell_bwl_suppression_aura: a stealthed player is excluded from the vent
            w.removeAurasOf(*w.player(), 22247, h.now);
            CHECK(w.castSpell(*w.player(), 1784, w.player()->guid, nullptr, h.now, true, 0) == 0 &&
                  w.spellState(*w.player()).stealthed > 0, "the player stealths by the device");
            h.run(6000); keepAlive();
            CHECK(!w.hasAuraFrom(*w.player(), 22247), "stealthed, the vent does not land");
            w.removeAurasOf(*w.player(), 1784, h.now);
            vented = false;
            for (int t = 0; t < 130 && !vented; ++t) { h.run(100); keepAlive(); vented = w.hasAuraFrom(*w.player(), 22247); }
            CHECK(vented, "out of stealth, the next vent lands again");
            // Lashlayer dead: using it disables it for the instance's lifetime
            w.instData_[469][2] = 3;   // TYPE_LASHLAYER DONE
            dev = w.entity(g);
            w.useGameObject(*dev, h.now);
            CHECK(dev->goState == 0 && w.mobs_[g].t - h.now > 24u * 3600u * 1000u,
                  "with Lashlayer dead it does not rearm (%u ms)", w.mobs_[g].t - h.now);
            w.instData_[469][2] = 0;
            w.inst_.map = savedMap;
            w.removeAurasOf(*w.player(), 22247, h.now);
            if (Entity* d2 = w.entity(g)) d2->despawnMs = h.now + 1;
        }
    }
    {   printf("\n== Scarlet Monastery: Herod's lever toggles his door ==\n");
        CHECK(data.gameObject(101855) != nullptr && data.gameObject(101854) != nullptr,
              "Herod's lever and door are in the pack");
        Entity* lever = w.summonObject(101855, p->x + 3, p->y + 3, p->z, 0, 600000, h.now);
        Entity* door = w.summonObject(101854, p->x + 6, p->y + 3, p->z, 0, 600000, h.now);
        CHECK(lever && door, "lever and door stand");
        if (lever && door) {
            door->goState = 1; door->goLootState = 0;   // shut and ready, as spawned
            w.setPosition(*w.player(), lever->x + 1, lever->y, lever->z, 0);
            CHECK(w.useGameObject(*lever, h.now) == World::GoToggled && door->goState == 0,
                  "the lever opens Herod's door");
            h.run(200); keepAlive();
            CHECK(w.useGameObject(*lever, h.now) == World::GoToggled && door->goState == 1,
                  "the lever again shuts it");
            h.run(200); keepAlive();
            CHECK(door->goLootState == 0, "the door is ready again after the reset");
            CHECK(w.useGameObject(*lever, h.now) == World::GoToggled && door->goState == 0,
                  "and the lever opens it once more");
            // Herod's death opens it too (ekObjectState): the lever then toggles from there
            door->goState = 0; door->goLootState = 0;
            h.run(200); keepAlive();
            CHECK(w.useGameObject(*lever, h.now) == World::GoToggled && door->goState == 1,
                  "after Herod's death opened it, the lever still toggles it");
            lever->despawnMs = h.now + 1; door->despawnMs = h.now + 1;
        }
    }
    {   printf("\n== Uldaman: Annora waits invisible for her scorpions ==\n");
        CHECK(data.creature(11073) != nullptr && data.creature(7078) != nullptr,
              "Annora and her scorpions are in the pack");
        // her walk ends at (-164.3657, 210.7687, -49.572): stand her and the player near it
        w.setPosition(*w.player(), -170.0f, 205.0f, -49.572f, 0);
        Entity* ann = w.summonCreature(11073, -172.0f, 203.0f, -49.572f, 0, 0, h.now);
        Entity* sc1 = w.summonCreature(7078, -175.0f, 200.0f, -49.572f, 0, 0, h.now);
        Entity* sc2 = w.summonCreature(7078, -160.0f, 215.0f, -49.572f, 0, 0, h.now);
        CHECK(ann && sc1 && sc2, "Annora and two scorpions stand");
        if (ann && sc1 && sc2) {
            const uint64_t g = ann->guid;
            h.run(500); keepAlive();
            ann = w.entity(g);
            CHECK(ann && ann->hidden && (ann->unitFlags & 0x300u) == 0x300u,
                  "she is invisible and immune while scorpions live");
            sc1->hp = 0; sc1->dead = true;
            h.run(500); keepAlive();
            ann = w.entity(g);
            CHECK(ann && ann->hidden, "one scorpion left within 30 yd: still hidden");
            sc2->hp = 0; sc2->dead = true;
            h.run(500); keepAlive();
            ann = w.entity(g);
            CHECK(ann && !ann->hidden, "the scorpions dead, she shows herself");
            CHECK(ann && (ann->unitFlags & 0x300u) == 0x300u, "the immune flags stay, as upstream");
            bool arrived = false;
            for (int t = 0; t < 200 && !arrived; ++t) {
                h.run(100); keepAlive();
                ann = w.entity(g);
                arrived = ann && std::hypot(ann->x - -164.3657f, ann->y - 210.7687f) < 1.5f;
            }
            CHECK(arrived, "she walks out to her spot (%.1f, %.1f)", ann ? ann->x : 0, ann ? ann->y : 0);
            if (ann) ann->despawnMs = h.now + 1;
            sc1->despawnMs = h.now + 1; sc2->despawnMs = h.now + 1;
        }
    }
    {   printf("\n== round 3: Mission: Possible ==\n");
        for (uint32_t e : {9500u, 9503u, 7288u, 7307u, 7308u, 7310u})
            CHECK(data.creature(e) != nullptr, "creature %u is in the pack", e);
        for (uint32_t sp : {14928u, 15064u, 10265u, 10266u, 10267u, 10268u})
            CHECK(data.spellInfo(sp) != nullptr, "spell %u is in the pack", sp);
        for (uint32_t t : {5000u, 5001u, 5002u, 5003u}) CHECK(data.texts.count(t) != 0, "text %u is in the pack", t);

        // Mission: Possible But Not Probable: a rogue's Garrote / Ambush / Rupture / Eviscerate gives the mob its extra spell
        struct Mp { uint32_t mob, rogue, extra; };
        for (const Mp& m : {Mp{7310, 703, 10265}, Mp{7310, 8676, 10265}, Mp{7308, 1943, 10266}, Mp{7307, 2098, 10267}, Mp{7288, 8676, 10268}}) {
            Entity* mob = w.summonCreature(m.mob, p->x + 12, p->y, p->z, 0, 0, h.now);
            const SpellInfo* rs = data.spellInfo(m.rogue);
            if (!mob || !rs) { CHECK(false, "mob %u / rogue spell %u exist", m.mob, m.rogue); continue; }
            const uint64_t g = mob->guid;
            w.mobsSpellHit(*mob, *w.player(), m.rogue, h.now);
            h.run(200); keepAlive();
            mob = w.entity(g);
            const bool casting = mob && ((w.hasAuraFrom(*mob, m.extra)) || (w.spellStateIf(*mob) && w.spellStateIf(*mob)->castSpell == m.extra) || mob->hp < mob->maxHp);
            CHECK(casting, "mob %u answers rogue spell %u with spell %u", m.mob, m.rogue, m.extra);
            if (mob) mob->despawnMs = h.now + 1;
        }
        {   Entity* mob = w.summonCreature(7307, p->x + 12, p->y, p->z, 0, 0, h.now);
            if (mob) {   // Garrote does nothing to the Lookout
                const uint64_t g = mob->guid;
                w.mobsSpellHit(*mob, *w.player(), 703, h.now);
                h.run(200); keepAlive();
                mob = w.entity(g);
                CHECK(mob && !w.hasAuraFrom(*mob, 10267) && !(w.spellStateIf(*mob) && w.spellStateIf(*mob)->castSpell == 10267), "the Lookout does not answer a Garrote");
                if (mob) mob->despawnMs = h.now + 1;
            }
        }
    }
    {   printf("\n== round 3: Nagmara and Rocknot ==\n");
        removeSave("/tmp/w3d_offline_spells/mobs_b.w3d");
        Entity* pp = w.player();
        const float sx = pp->x, sy = pp->y, sz = pp->z;
        pp->x = 885.0f; pp->y = -190.0f; pp->z = -43.4f;
        Entity* nag = w.summonCreature(9500, 880.0f, -186.0f, -43.4f, 0, 0, h.now);
        Entity* rock = w.summonCreature(9503, 891.198f, -197.924f, -43.62f, 0, 0, h.now);
        CHECK(nag && rock, "Nagmara and Rocknot");
        if (nag && rock) {
            const uint64_t gn = nag->guid, gr = rock->guid;
            nag->npcFlags |= 3; rock->npcFlags |= 2;
            CHECK(w.mobsGossipText(*nag) == nullptr, "no potion gossip before quest 4201");
            w.questsDone_.push_back(4201); std::sort(w.questsDone_.begin(), w.questsDone_.end());
            CHECK(w.mobsGossipText(*nag) != nullptr, "after quest 4201 Nagmara offers the potion");
            CHECK(w.mobsGossipSelect(*nag, h.now), "choosing it starts the event");
            nag = w.entity(gn); rock = w.entity(gr);
            CHECK(nag && !(nag->npcFlags & 3) && rock && !(rock->npcFlags & 2), "her gossip and quest flags and his quest flag are off");
            CHECK(w.nagmara_.phase == 1, "phase 1: she goes to him");
            CHECK(w.mobsGossipText(*nag) == nullptr, "no second start");
            h.run(20000); keepAlive();
            CHECK(w.nagmara_.phase >= 3 || w.nagmara_.walking || w.nagmara_.done, "she reached him, spoke and gave the potion (phase %d)", (int)w.nagmara_.phase);
            h.run(120000); keepAlive();
            nag = w.entity(gn); rock = w.entity(gr);
            CHECK(w.nagmara_.done && w.nagmara_.phase == 5, "they walked to the stair and kiss (phase %d, done %d)", (int)w.nagmara_.phase, (int)w.nagmara_.done);
            if (rock) CHECK(std::hypot(rock->x - 880.825f, rock->y + 221.389f) < 3.0f, "Rocknot stands under the stair (%.1f %.1f)", rock->x, rock->y);
            if (nag) CHECK(std::hypot(nag->x - 878.18f, nag->y + 222.07f) < 3.0f, "and Nagmara beside him (%.1f %.1f)", nag->x, nag->y);
            if (nag) nag->despawnMs = h.now + 1;
            if (rock) rock->despawnMs = h.now + 1;
        }
        w.setPosition(*w.player(), sx, sy, sz, 0);
    }
    {   printf("\n== Blackrock Depths: TYPE_NAGMARA in the instance save ==\n");
        // the event above finished: instance_blackrock_depths keeps TYPE_NAGMARA (32) in
        // its saved encounter slots, and only DONE is written out upstream
        CHECK(w.instData_[230][32] == 3, "TYPE_NAGMARA is DONE in the instance data (%u)", w.instData_[230][32]);
        w.instanceResetAt_[230] = h.now + 1800000;
        const auto saved = w.exportInstances(h.now, 2000000000);
        bool carried = false;
        for (const SavedInstance& si : saved) if (si.map == 230)
            for (const auto& [t, v] : si.data) carried = carried || (t == 32 && v == 3);
        CHECK(carried, "the exported instance save carries TYPE_NAGMARA DONE");
        // a fresh session loading that save: the bar door stands open again
        w.instData_.erase(230);
        w.nagmara_ = World::NagmaraEvent();
        Entity* door = w.summonObject(170571, 887.6f, -222.4f, -49.2f, 0, 600000, h.now);
        CHECK(door != nullptr, "the bar door stands");
        if (door) {
            const uint64_t gd = door->guid;
            door->goState = 1;   // closed
            w.importInstances(saved, h.now, 2000000000, 0);
            h.run(400); keepAlive();
            door = w.entity(gd);
            CHECK(door && door->goState == 0, "a restored TYPE_NAGMARA DONE re-opens the bar door");
            door->despawnMs = h.now + 1;
        }
        // Load: an IN_PROGRESS slot comes back NOT_STARTED
        w.instData_[230][32] = 1;
        w.nagmara_ = World::NagmaraEvent();
        h.run(400); keepAlive();
        CHECK(w.instData_[230][32] == 0, "a loaded IN_PROGRESS TYPE_NAGMARA resets to NOT_STARTED (%u)", w.instData_[230][32]);
        // SPECIAL survives a load and Rocknot starts the walk from it
        Entity* pp0 = w.player();
        const float px0 = pp0->x, py0 = pp0->y, pz0 = pp0->z;
        pp0->x = 885.0f; pp0->y = -190.0f; pp0->z = -43.4f;
        Entity* nag = w.summonCreature(9500, 880.0f, -186.0f, -43.4f, 0, 0, h.now);
        Entity* rock = w.summonCreature(9503, 891.198f, -197.924f, -43.62f, 0, 0, h.now);
        if (nag) nag->keepFar = true;
        if (rock) rock->keepFar = true;
        CHECK(nag && rock, "Nagmara and Rocknot again");
        if (nag && rock) {
            const uint64_t gn = nag->guid, gr = rock->guid;
            w.instData_[230][32] = 4;   // SPECIAL
            h.run(600); keepAlive();
            CHECK(w.nagmara_.walking && w.instData_[230][32] == 1,
                  "a loaded SPECIAL starts Rocknot's walk and turns IN_PROGRESS (walking %d, data %u)",
                  (int)w.nagmara_.walking, w.instData_[230][32]);
            if (Entity* e2 = w.entity(gn)) e2->despawnMs = h.now + 1;
            if (Entity* e2 = w.entity(gr)) e2->despawnMs = h.now + 1;
            h.run(300); keepAlive();
        }
        w.nagmara_ = World::NagmaraEvent();
        w.instData_[230][32] = 0;   // leave a fresh bar for the barrel-walk checks below
        w.setPosition(*w.player(), px0, py0, pz0, 0);
    }
    {   printf("\n== Azshara: Maws (mob_maws) ==\n");
        CHECK(data.creature(15571) != nullptr, "Maws is in the pack");
        for (uint32_t sp : {19812u, 25743u, 25744u})
            CHECK(data.spellInfo(sp) != nullptr, "Maws spell %u is in the pack", sp);
        CHECK(data.texts.count(11160) != 0, "his death broadcast 11160 is in the pack");
        Entity* pp = w.player();
        const float sx = pp->x, sy = pp->y, sz = pp->z;
        pp->x = 3540.0f; pp->y = -6647.0f; pp->z = -7.5f;
        Entity* maws = w.summonCreature(15571, 3561.725f, -6647.204f, -7.5f, 0, 0, h.now);   // ronde point 1
        CHECK(maws != nullptr, "Maws stands at the maelstrom");
        if (maws) {
            const uint64_t g = maws->guid;
            maws->reactState = 0;   // passive for the patrol leg: nobody pulls him yet
            maws->keepFar = true;
            h.run(400); keepAlive();
            maws = w.entity(g);
            CHECK(maws && w.maws_[g].init && w.maws_[g].lastWp == 2 &&
                  std::fabs(w.brain(*maws, h.now).scriptX - 3569.491f) < 0.1f,
                  "Reset sends him to ronde point 2 (wp %d)", w.maws_[g].lastWp);
            bool advanced = false;
            for (int t = 0; t < 400 && !advanced; ++t) {
                h.run(100); keepAlive();
                advanced = w.maws_[g].lastWp >= 3;
            }
            CHECK(advanced, "the patrol ronde advances point to point (wp %d)", w.maws_[g].lastWp);
            maws = w.entity(g);
            // the pull: the patrol gives way, the script timers run (monster faction, as
            // after ronde point 14 - his template faction is not hostile to the player)
            maws->reactState = 2;
            maws->faction = 14;
            pp = w.player(); pp->x = maws->x - 12.0f; pp->y = maws->y; pp->z = maws->z;
            w.sendAt(*maws, *pp);
            h.run(400); keepAlive();
            maws = w.entity(g);
            CHECK(maws && w.maws_[g].inCombat && w.brain(*maws, h.now).scriptMove == 0,
                  "a victim puts him in combat and ends the patrol point");
            CHECK(w.maws_[g].frenzyAt > h.now + 20000 && w.maws_[g].rampageAt >= h.now + 19000,
                  "the timers were frozen on patrol: Frenzy 25 s and Rampage urand(20, 120) s from the pull");
            // Frenzy on its timer, not the extracted list's
            w.maws_[g].frenzyAt = h.now; w.maws_[g].rampageAt = h.now + 600000; w.maws_[g].darkWaterAt = h.now + 600000;
            h.run(600); keepAlive();
            maws = w.entity(g);
            CHECK(maws && (w.hasAuraFrom(*maws, 19812) ||
                  (w.spellStateIf(*maws) && w.spellStateIf(*maws)->castSpell == 19812)),
                  "Frenzy lands on the script timer");
            CHECK(w.maws_[g].frenzyAt > h.now + 20000 && w.maws_[g].frenzyAt <= h.now + 25000,
                  "and rearms at 25 s");
            // Rampage at his victim
            pp = w.player(); pp->maxHp = 2000000000; pp->hp = 2000000000;
            maws = w.entity(g);
            pp->x = maws->x - 15.0f; pp->y = maws->y; pp->z = maws->z;
            const int32_t hpBefore = pp->hp;
            w.maws_[g].rampageAt = h.now; w.maws_[g].frenzyAt = h.now + 600000;
            for (int t = 0; t < 6; ++t) {
                h.run(200);   // no keepAlive: it would refill the player's health and hide the hit
            }
            maws = w.entity(g); pp = w.player();
            CHECK(pp->hp < hpBefore || (maws && std::hypot(maws->x - pp->x, maws->y - pp->y) < 6.0f),
                  "Rampage charges his victim (hp %d -> %d, dist %.1f, cast %u)", hpBefore, pp->hp,
                  maws ? std::hypot(maws->x - pp->x, maws->y - pp->y) : -1.0f,
                  maws && w.spellStateIf(*maws) ? w.spellStateIf(*maws)->castSpell : 0);
            CHECK(w.maws_[g].rampageAt >= h.now + 19000, "Rampage rearms at urand(20, 120) s");
            // under 20 %: phase two, Dark Water every 15 s, Frenzy every 15 s
            maws = w.entity(g);
            maws->hp = (int32_t)(maws->maxHp / 10);
            pp = w.player(); pp->x = maws->x - 15.0f; pp->y = maws->y; pp->z = maws->z;
            pp->dead = false; pp->hp = 2000000000;   // Rampage may have killed him outright
            w.maws_[g].rampageAt = h.now + 600000; w.maws_[g].frenzyAt = h.now + 600000;
            h.run(400); keepAlive();
            maws = w.entity(g);
            CHECK(w.maws_[g].phaseTwo, "under 20 %% he is in phase two (hp %d/%u, inCombat %d, victim %llu)",
                  maws ? maws->hp : -1, maws ? maws->maxHp : 0, (int)w.maws_[g].inCombat,
                  (unsigned long long)(maws ? maws->victim : 0));
            CHECK(w.maws_[g].darkWaterAt > h.now + 10000 && w.maws_[g].darkWaterAt <= h.now + 15000,
                  "Dark Water's 15 s only starts counting in phase two");
            CHECK(w.maws_[g].frenzyMax == 15000 && w.maws_[g].rampageMax == 12000,
                  "phase two timers: Frenzy 15 s, Rampage 12 s");
            // Dark Water itself: close in (his melee is lethal at this range, so a death
            // with the cast going off is evidence too) and let the timer fire
            maws = w.entity(g);
            pp = w.player(); pp->x = maws->x - 5.0f; pp->y = maws->y; pp->z = maws->z;
            pp->dead = false; pp->hp = 2000000000;
            const int32_t hp2 = pp->hp;
            w.maws_[g].darkWaterAt = h.now;
            h.run(800);   // no keepAlive: it would refill the player's health and hide the hit
            maws = w.entity(g); pp = w.player();
            CHECK(pp->hp < hp2 || pp->dead || (maws && w.spellStateIf(*maws) && w.spellStateIf(*maws)->castSpell == 25743),
                  "Dark Water goes off in phase two (hp %d -> %d, dead %d, dist %.1f, cast %u)", hp2, pp->hp, (int)pp->dead,
                  maws ? std::hypot(maws->x - pp->x, maws->y - pp->y) : -1.0f,
                  maws && w.spellStateIf(*maws) ? w.spellStateIf(*maws)->castSpell : 0);
            pp->dead = false; pp->hp = 2000000000;
            // 30 s without taking damage: he leaves combat and resumes the ronde
            maws = w.entity(g);
            maws->reactState = 0;
            pp = w.player(); pp->x = maws->x - 80.0f; pp->y = maws->y;
            w.maws_[g].lastHp = maws->hp;
            w.maws_[g].leaveAt = h.now;
            h.run(400); keepAlive();
            maws = w.entity(g);
            CHECK(maws && !w.maws_[g].inCombat && !maws->victim && w.brain(*maws, h.now).scriptMove == 1,
                  "30 s untouched, he resets and resumes the patrol");
            // JustDied: the broadcast, and his state is gone
            maws = w.entity(g);
            maws->hp = 0; w.onDeath(*maws, *w.player(), h.now);
            CHECK(w.maws_.count(g) == 0, "his death clears the script state (broadcast 11160 sent)");
        }
        w.setPosition(*w.player(), sx, sy, sz, 0);
    }

    {   printf("\n== Blackrock Depths: Rocknot's barrel walk and Phalanx ==\n");
        for (uint32_t t : {5166u, 5167u, 5168u, 5169u, 5172u, 5263u, 5264u, 5265u, 5281u, 5300u, 5389u, 5390u})
            CHECK(data.texts.count(t) != 0, "bar text %u is in the pack", t);
        for (uint32_t sp : {14872u, 15588u, 15285u, 14099u})
            CHECK(data.spellInfo(sp) != nullptr, "bar spell %u is in the pack", sp);
        Entity* pp = w.player();
        const float sx = pp->x, sy = pp->y, sz = pp->z;
        pp->x = 885.0f; pp->y = -190.0f; pp->z = -43.4f;
        Entity* rock = w.summonCreature(9503, 891.198f, -197.924f, -43.62f, 0, 0, h.now);
        Entity* ph = w.summonCreature(9502, 847.8f, -230.1f, -43.6f, 0, 0, h.now);
        Entity* patron = w.summonCreature(9545, 850.0f, -196.0f, -43.7f, 0, 0, h.now);
        Entity* keg = w.summonObject(170607, 848.3f, -197.2f, -43.7f, 0, 0, h.now);
        Entity* trap = w.summonObject(171941, 848.1f, -194.9f, -43.7f, 0, 0, h.now);
        Entity* door = w.summonObject(170571, 870.7f, -228.9f, -43.8f, 0, 0, h.now);
        CHECK(rock && ph && patron && keg && trap && door, "the bar stands");
        if (rock && ph && keg && trap && door) {
            const uint64_t gr = rock->guid, gp = ph->guid, gk = keg->guid, gt = trap->guid, gd = door->guid;
            door->goState = 1;
            w.mobsQuestRewarded(4295, rock, h.now);
            CHECK(w.bar_.ale == 1 && !w.bar_.walking, "first beer counted, no walk");
            h.run(2000); keepAlive();
            CHECK(!w.bar_.walking, "he only cheers");
            rock = w.entity(gr);
            w.mobsQuestRewarded(4295, rock, h.now);
            h.run(2000); keepAlive();
            CHECK(w.bar_.ale == 2 && !w.bar_.walking, "second beer: still no walk");
            rock = w.entity(gr);
            w.mobsQuestRewarded(4295, rock, h.now);
            h.run(2000); keepAlive();
            CHECK(w.bar_.ale == 3 && w.bar_.walking, "third beer: the barrel walk starts");
            // run the walk out: points, waits, keg, door, reaction
            for (int t = 0; t < 240 && w.instData_[230][2] != 3; ++t) { h.run(1000); keepAlive(); }
            CHECK(w.instData_[230][2] == 3, "TYPE_ROCKNOT done after the bar reacts");
            Entity* k2 = nullptr; for (Entity& g : w.goPool_) if (g.used && g.guid == gk) k2 = &g;
            Entity* t2 = nullptr; for (Entity& g : w.goPool_) if (g.used && g.guid == gt) t2 = &g;
            Entity* d2 = nullptr; for (Entity& g : w.goPool_) if (g.used && g.guid == gd) d2 = &g;
            CHECK(k2 && k2->goState == 0, "the keg is broken open");
            CHECK(t2 && t2->goState == 0, "the keg trap is sprung");
            CHECK(d2 && d2->goState == 2, "the bar door went to its alternative state (%u)", d2 ? d2->goState : 99);
            ph = w.entity(gp);
            CHECK(w.bar_.phalanxActive && ph && ph->faction == 14, "Phalanx is awake and hostile-factioned");
            for (int t = 0; t < 180 && w.bar_.walking; ++t) { h.run(1000); keepAlive(); }
            rock = w.entity(gr);
            CHECK(rock && std::hypot(rock->x - 891.198f, rock->y + 197.924f) < 3.0f,
                  "Rocknot walked home (%.1f %.1f)", rock ? rock->x : 0, rock ? rock->y : 0);
            if (rock) rock->despawnMs = h.now + 1;
            if (ph) ph->despawnMs = h.now + 1;
            if (patron) patron->despawnMs = h.now + 1;
        }
        w.setPosition(*w.player(), sx, sy, sz, 0);
    }
    {   printf("\n== Blackrock Depths: Plugger's death calls the patrol ==\n");
        Entity* pp = w.player();
        const float sx = pp->x, sy = pp->y, sz = pp->z;
        pp->x = 870.0f; pp->y = -200.0f; pp->z = -43.4f;
        w.bar_ = World::BarEvent();
        w.instData_[230].clear();
        Entity* rock = w.summonCreature(9503, 891.198f, -197.924f, -43.62f, 0, 0, h.now);
        Entity* nag = w.summonCreature(9500, 867.1f, -201.3f, -43.7f, 0, 0, h.now);
        Entity* ph = w.summonCreature(9502, 847.8f, -230.1f, -43.6f, 0, 0, h.now);
        Entity* patron = w.summonCreature(9547, 860.0f, -200.0f, -43.7f, 0, 0, h.now);
        CHECK(rock && nag && ph && patron, "the bar stands again");
        if (rock && nag && ph && patron) {
            const uint64_t gr = rock->guid, gn = nag->guid, gpat = patron->guid;
            w.pluggerDiedBar(h.now);
            CHECK(w.instData_[230][34] == 3, "TYPE_PLUGGER done once Phalanx is called");
            CHECK(w.bar_.phalanxActive && w.bar_.patrolAt != 0, "Phalanx active, patrol on its 10 s timer");
            patron = w.entity(gpat);
            CHECK(patron && patron->faction == 54, "the patrons turned Dark Iron");
            h.run(3000); keepAlive();
            CHECK(!w.entity(gr) || w.entity(gr)->despawnMs != 0, "Rocknot left");
            CHECK(!w.entity(gn) || w.entity(gn)->despawnMs != 0, "Nagmara left");
            for (int t = 0; t < 120 && w.instData_[230][31] != 3; ++t) { h.run(1000); keepAlive(); }
            int patrol = 0;
            for (Entity& e : w.pool_) if (e.used && e.objType == 3 && e.alive() && (e.entry == 8911 || e.entry == 8895)) ++patrol;
            CHECK(patrol == 3, "the patrol came in: a destroyer and two officers (%d)", patrol);
            CHECK(w.instData_[230][31] == 3, "TYPE_PATROL done after the yells");
            for (Entity& e : w.pool_) if (e.used && (e.entry == 8911 || e.entry == 8895 || e.entry == 9502 || e.entry == 9547)) e.despawnMs = h.now + 1;
        }
        w.setPosition(*w.player(), sx, sy, sz, 0);
    }
    {   printf("\n== Bay of Storms: the storm object cycles its animations ==\n");
        CHECK(data.gameObject(180670) != nullptr, "the Bay of Storms template is in the pack");
        CHECK(data.texts.count(11160) != 0, "Maws' death text is in the pack");
        Entity* pp = w.player();
        Entity* storm = w.summonObject(180670, pp->x + 5, pp->y, pp->z, 0, 0, h.now);
        CHECK(storm != nullptr, "the storm can be summoned (event script 9542's object)");
        if (storm) {
            const uint64_t gs = storm->guid;
            h.run(1500); keepAlive();
            auto aux = w.mobs_.find(gs);
            CHECK(aux != w.mobs_.end() && aux->second.stage == 1 && aux->second.t2 == 1,
                  "first custom animation (0) after 1 s, next is 1");
            storm->despawnMs = h.now + 1;
        }
    }
    printf("\n%s\n", fails ? "FAILURES" : "all mobs checks passed");
    return fails ? 1 : 0;
}
