// WoWVita: regressions for the docs/PARITY_GAPS.md rows (ONLY_GAPS=1). Included by offline_spells_test.cpp after its
// Harness / CHECK helpers.
#pragma once
#include <memory>
// (main's frame already holds dozens of Harnesses: these live on the heap, or the stack overflows)
#define GAP_HARNESS(h) auto h##_box = std::make_unique<Harness>(); Harness& h = *h##_box

static int parityGapTests(const WorldData& data) {
    std::string err;
    {   // npc_chicken_cluck (quest 3861 CLUCK!): a quest giver only after the emote, reset after 20 s
        printf("\n== CLUCK!: the chicken after /chicken and /cheer ==\n");
        remove("/tmp/w3d_offline_spells/gaps_chicken.w3d");
        GAP_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Clucker"; ci.race = 1; ci.cls = 1;
        if (!h.start(data, "/tmp/w3d_offline_spells/gaps_chicken.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1500);
        Entity* p = w.player();
        Entity* c = data.creature(620) ? w.summonCreature(620, p->x + 3, p->y, p->z, 0, 600000, h.now) : nullptr;
        if (!c) printf("  (this pack has no chicken 620: skipped)\n");
        else {
            const uint64_t cg = c->guid;
            CHECK(!(c->npcFlags & 2u), "a fresh chicken is no quest giver");
            int tries = 0;
            while (!(c->npcFlags & 2u) && tries < 400) { w.receiveEmote(*p, 22, cg, h.now); ++tries; }
            CHECK((c->npcFlags & 2u) && c->faction == 35, "a /chicken opens it now and then (%d emotes, faction %u)", tries, c->faction);
            CHECK(tries > 1, "not on the first emote every time (1 in 30)");
            const auto offered = w.questsOfferedBy(620, false);
            const bool has = std::find(offered.begin(), offered.end(), 3861u) != offered.end();
            if (data.quest(3861)) CHECK(has, "and it offers CLUCK! (%zu quests)", offered.size());
            h.run(21000);
            c = w.entity(cg);
            CHECK(c && !(c->npcFlags & 2u) && c->faction == 31, "20 s later it is a plain chicken again");
            if (c && data.quest(3861)) {
                w.forceQuestForTest(3861);
                tries = 0;
                while (!(c->npcFlags & 2u) && tries < 400) { w.receiveEmote(*p, 22, cg, h.now); ++tries; }
                CHECK(!(c->npcFlags & 2u), "with the quest taken a /chicken does nothing");
                w.receiveEmote(*p, 21, cg, h.now);
                CHECK(!(c->npcFlags & 2u), "a /cheer before the quest is complete does nothing");
                w.forceQuestCompleteForTest(3861);
                w.receiveEmote(*p, 21, cg, h.now);
                CHECK((c->npcFlags & 2u) && c->faction == 35, "a /cheer with the quest complete opens it at once");
            }
        }
    }
    printf(fails ? "\nGAPS TEST: %d FAILED\n" : "\nGAPS TEST PASSED\n", fails);
    return fails ? 1 : 0;
}
