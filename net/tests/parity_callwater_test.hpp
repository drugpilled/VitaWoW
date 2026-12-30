// WoWVita: Call of Water (2986), Trek to Ashenvale (990) and the shaman totem quest chains (ONLY_CALLWATER=1).
// Included by offline_spells_test.cpp after its Harness / CHECK helpers.
#pragma once
#include <memory>
#define CW_HARNESS(h) auto h##_box = std::make_unique<Harness>(); Harness& h = *h##_box

static int parity_callwater_tests(const WorldData& data) {
    std::string err;
    auto has = [](const std::vector<uint32_t>& v, uint32_t q) { return std::find(v.begin(), v.end(), q) != v.end(); };
    {   // Call of Water 2986: vMaNGOS gives it a giver (Narm Skychaser) and nothing that ends it
        printf("\n== Call of Water (2986): offered by Narm Skychaser, ended by nothing - as on vMaNGOS ==\n");
        removeSave("/tmp/w3d_offline_spells/callwater_a.w3d");
        CW_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Narmfan"; ci.race = 2; ci.cls = 7;
        if (!h.start(data, "/tmp/w3d_offline_spells/callwater_a.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(800);
        Entity* p = w.player(); p->level = 20; w.recalcStats(*p);
        const QuestDef* q = data.quest(2986);
        CHECK(q != nullptr, "2986 is in the pack");
        if (q) {
            CHECK(has(q->givers, 3066) && q->enders.empty() && q->goGivers.empty() && q->goEnders.empty(), "giver 3066 only (%zu givers, %zu enders, %zu object enders)", q->givers.size(), q->enders.size(), q->goEnders.size());
            CHECK(q->classes == 64 && q->minLevel == 20, "shamans of level 20 (classes %u, level %u)", q->classes, q->minLevel);
            CHECK(has(w.questsOfferedBy(3066, false), 2986), "Narm Skychaser offers it");
            CHECK(has(w.questsOfferedBy(5901, false), 1530) || !data.quest(1530), "Islen Waterseer offers Call of Water (1530) before");
            uint8_t why = 0;
            CHECK(w.acceptQuest(2986, h.now, &why), "taken (%u)", why);
            h.run(300);
            CHECK(w.questInLog(2986) && w.questComplete(2986), "in the log, with no objective: complete");
            // nothing ends it: no creature or object of the pack lists it
            int enders = 0;
            for (const CreatureTemplate& c : data.creatures) if (has(w.questsEndedBy(c.entry, false), 2986) || has(w.questsEndedBy(c.entry, true), 2986)) ++enders;
            for (const GoTemplate& g : data.goTemplates) if (has(w.questsEndedByObject(g.entry), 2986)) ++enders;
            CHECK(enders == 0, "no creature or object can take it back (%d)", enders);
            CHECK(w.turnInQuest(2986, 0, h.now) != 0 && !w.questDone(2986), "it cannot be handed in");
            // Player::SatisfyQuestDependentBreadcrumbQuests: holding the breadcrumb blocks the quest it leads to
            CHECK(!has(w.questsOfferedBy(5901, false), 1530), "while it is held, Islen does not offer Call of Water (1530)");
            int slot = -1;
            for (const QuestLogEntry& e : w.questLog()) if (e.id == 2986) slot = e.slot;
            CHECK(slot >= 0 && w.abandonQuest(slot) && !w.questInLog(2986), "abandoned (slot %d)", slot);
            CHECK(has(w.questsOfferedBy(5901, false), 1530), "then Islen offers 1530 again");
        }
    }
    {   // Trek to Ashenvale 990: Selarin is summoned by Terenthis when Escape Through Force / Stealth is handed in
        printf("\n== Trek to Ashenvale (990): Sentinel Selarin after Escape Through Force ==\n");
        removeSave("/tmp/w3d_offline_spells/callwater_b.w3d");
        CW_HARNESS(h); h.party = false;
        CharCreateInfo ci; ci.name = "Sentinelfan"; ci.race = 4; ci.cls = 11;
        if (!h.start(data, "/tmp/w3d_offline_spells/callwater_b.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(800);
        Entity* p = w.player(); p->level = 20; w.recalcStats(*p);
        const QuestDef* q = data.quest(990);
        CHECK(q != nullptr && data.creature(3694) != nullptr, "990 and Selarin's template are in the pack");
        auto find = [&](uint32_t e) -> Entity* { for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) return x; } return nullptr; };
        auto count = [&](uint32_t e) { int n = 0; for (int i = 0; i < kMaxEntities; ++i) { Entity* x = w.byIndex(i); if (x && x->used && x->alive() && x->entry == e) ++n; } return n; };
        if (q && data.creature(3694)) {
            CHECK(has(q->givers, 3694) && has(q->enders, 3691), "Selarin gives it, Raene Wolfrunner takes it");
            auto wp = data.waypointsByEntry.find(3694);
            CHECK(wp != data.waypointsByEntry.end() && wp->second.size() == 5, "his path is the five points of creature_movement_template");
            bool spawned = false;
            for (const Spawn& s : data.spawns) if (s.entry == 3694) spawned = true;
            CHECK(!spawned, "he has no spawn of his own");
            w.setPosition(*p, 6430.0f, 372.0f, 13.9f, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); h.run(1200);
            p = w.player();
            Entity* ter = data.creature(3693) ? w.summonCreature(3693, 6434.59f, 362.807f, 13.9f, 0, 900000, h.now) : nullptr;
            CHECK(ter != nullptr, "Terenthis stands there");
            if (ter) {
                CHECK(find(3694) == nullptr, "no Selarin yet");
                CHECK(!has(w.questsOfferedBy(3694, false), 990), "and 990 is not offered before Escape Through Force");
                CHECK(w.acceptQuest(994, h.now, nullptr, true), "Escape Through Force taken");
                w.forceQuestCompleteForTest(994); h.run(100);
                const int r = w.turnInQuest(994, 0, h.now);
                CHECK(r == 0 && w.questDone(994), "handed in to Terenthis (%d)", r);
                if (r == 0) w.questRewarded(994, ter->guid, h.now);
                h.run(500);
                Entity* sel = find(3694);
                CHECK(sel != nullptr, "Selarin is summoned");
                if (sel) {
                    CHECK(sel->summoner == ter->guid, "by Terenthis");
                    CHECK(std::fabs(sel->x - 6409.01f) < 40.0f && std::fabs(sel->y - 381.6f) < 40.0f, "at the Terenthis camp (%.0f %.0f)", sel->x, sel->y);
                    h.run(40000);
                    sel = find(3694);
                    CHECK(sel && std::fabs(sel->x - 6436.4f) < 6.0f && std::fabs(sel->y - 362.3f) < 6.0f, "the script walks him to the end of his path (%.0f %.0f)", sel ? sel->x : 0.0f, sel ? sel->y : 0.0f);
                    CHECK(sel && (sel->npcFlags & 2u), "a quest giver");
                    CHECK(has(w.questsOfferedBy(3694, false), 990), "he offers Trek to Ashenvale");
                    CHECK(w.acceptQuest(990, h.now), "taken");
                    CHECK(has(w.questsEndedBy(3691, false), 990), "Raene Wolfrunner takes it");
                    CHECK(w.turnInQuest(990, 0, h.now) == 0 && w.questDone(990), "handed in");
                }
                // Escape Through Stealth, with one already near: no second Selarin (his database script is skipped too)
                CHECK(w.acceptQuest(995, h.now, nullptr, true), "Escape Through Stealth taken (test mode)");
                w.forceQuestCompleteForTest(995);
                if (w.turnInQuest(995, 0, h.now) == 0) w.questRewarded(995, ter->guid, h.now);
                h.run(500);
                CHECK(count(3694) <= 1, "one Selarin only (%d)", count(3694));
                h.run(125000);
                CHECK(find(3694) == nullptr, "he is gone after his two minutes");
            }
        }
    }
    {   // the shaman totem chains: each quest taken at its giver, its items met, handed in at its ender, in order
        printf("\n== Shaman totem quests (Earth, Fire, Water, Air) ==\n");
        struct Chain { const char* name; uint8_t race; std::vector<uint32_t> quests; };
        const Chain chains[] = {
            {"Call of Earth (orc)", 2, {1516, 1517, 1518}},
            {"Call of Earth (tauren)", 6, {1519, 1520, 1521}},
            {"Call of Fire", 2, {1522, 1524, 1525, 1526, 1527}},
            {"Call of Water", 2, {1528, 1530, 1535, 1536, 1534, 220, 63, 100, 96}},
            {"Call of Air", 2, {1531}},
        };
        // items nothing in a loot table carries: the quest gives them at the start, or an object / spell makes them
        int n = 0;
        for (const Chain& ch : chains) {
            char save[96];
            snprintf(save, sizeof(save), "/tmp/w3d_offline_spells/callwater_c%d.w3d", n++);
            removeSave(save);
            CW_HARNESS(h); h.party = false;
            CharCreateInfo ci; ci.name = "Totemfan"; ci.race = ch.race; ci.cls = 7;
            if (!h.start(data, save, err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
            World& w = h.session.world(); h.run(800);
            Entity* p = w.player(); p->level = 40; w.recalcStats(*p);
            for (uint32_t id : ch.quests) {
                const QuestDef* q = data.quest(id);
                CHECK(q != nullptr, "%s: %u is in the pack", ch.name, id);
                if (!q) break;
                // giver: a creature (or an object) that offers it now
                bool offered = false;
                uint32_t giver = 0;
                for (uint32_t g : q->givers) if (has(w.questsOfferedBy(g, false), id)) { offered = true; giver = g; }
                for (uint32_t g : q->goGivers) if (has(w.questsOfferedByObject(g), id)) offered = true;
                CHECK(offered, "%s: %u '%s' is offered now (giver %u)", ch.name, id, q->title.c_str(), giver);
                uint8_t why = 0;
                const bool took = w.acceptQuest(id, h.now, &why);
                CHECK(took, "%s: %u taken (%u)", ch.name, id, why);
                if (!took) break;
                h.run(200);
                for (int k = 0; k < 4; ++k) {   // what it asks for: the start item counts; the rest are drops, met here by hand
                    if (!q->reqItem[k]) continue;
                    const uint32_t have = w.countPlayerItem(q->reqItem[k]);
                    if (have < q->reqItemCount[k]) {
                        CHECK(data.item(q->reqItem[k]) != nullptr, "%s: %u needs item %u, in the pack", ch.name, id, q->reqItem[k]);
                        w.addItemToPlayerForTest(q->reqItem[k], (uint16_t)(q->reqItemCount[k] - have), h.now);
                    }
                }
                h.run(200);
                CHECK(w.questComplete(id), "%s: %u complete", ch.name, id);
                bool ends = false;
                uint32_t endEntry = 0;
                for (uint32_t e : q->enders) if (has(w.questsEndedBy(e, false), id)) { ends = true; endEntry = e; }
                for (uint32_t e : q->goEnders) if (has(w.questsEndedByObject(e), id)) ends = true;
                CHECK(ends, "%s: %u is taken back by its ender (%u)", ch.name, id, endEntry);
                const int r = w.turnInQuest(id, 0, h.now);
                CHECK(r == 0 && w.questDone(id), "%s: %u handed in (%d)", ch.name, id, r);
                if (r == 0 && endEntry) {
                    Entity* e = w.summonCreature(endEntry, p->x + 2, p->y, p->z, 0, 60000, h.now);
                    if (e) w.questRewarded(id, e->guid, h.now);
                }
                h.run(300);
            }
        }
    }
    printf(fails ? "\nCALLWATER TEST: %d FAILED\n" : "\nCALLWATER TEST PASSED\n", fails);
    return fails ? 1 : 0;
}
