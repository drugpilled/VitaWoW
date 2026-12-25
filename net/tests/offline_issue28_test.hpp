// WoWVita: regressions for issue #28 items 2, 4 and 5 (ONLY_ISSUE28=1). Included by offline_spells_test.cpp after its
// Harness / CHECK helpers. (Item 1 is the client's indoor check, item 3 converter/tests/char_test.cpp.)
#pragma once
#include <memory>

static int issue28Tests(const WorldData& data) {
    std::string err;
    {   // item 2: a paladin has one aura up (vMaNGOS SPELL_SPECIFIC_AURA, IsSingleFromSpellSpecificPerCaster)
        printf("\n== issue 28 item 2: one paladin aura at a time ==\n");
        removeSave("/tmp/w3d_offline_spells/i28_aura.w3d");
        auto hb = std::make_unique<Harness>(); Harness& h = *hb;
        CharCreateInfo ci; ci.name = "Auras"; ci.race = 1; ci.cls = 2;
        if (!h.start(data, "/tmp/w3d_offline_spells/i28_aura.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world();
        h.run(800);
        Entity* p = w.player();
        p->level = 60; w.recalcStats(*p);
        Entity* mate = nullptr;
        for (int i = 0; i < kMaxParty && !mate; ++i) if (Entity* b = w.bot(i); b && b->alive()) mate = b;
        // Same level as the paladin: a much lower-level member now receives the aura rank that
        // fits their level (SelectAuraRankForLevel, remainders 12), not the caster's exact rank.
        if (mate) { mate->level = 60; w.recalcStats(*mate); mate->x = p->x + 2; mate->y = p->y; mate->z = p->z; mate->moving = false; }
        const uint32_t devotion = 10293, retribution = 10301, concentration = 19746, devotionLow = 465;
        CHECK(data.spellInfo(devotion) && data.spellInfo(retribution) && data.spellInfo(concentration), "the aura spells are in the pack");
        if (data.spellInfo(devotion) && data.spellInfo(retribution) && data.spellInfo(concentration)) {
            w.castSpell(*p, devotion, p->guid, nullptr, h.now, true, 0); h.run(1100);   // (the party gets it on the next area aura update)
            CHECK(w.hasAuraFrom(*p, devotion), "Devotion Aura is up on the paladin");
            if (mate) CHECK(w.hasAuraFrom(*mate, devotion), "and on the party member in range");
            w.castSpell(*p, retribution, p->guid, nullptr, h.now, true, 0); h.run(1100);
            CHECK(w.hasAuraFrom(*p, retribution) && !w.hasAuraFrom(*p, devotion), "Retribution Aura replaces Devotion Aura on the paladin");
            if (mate) CHECK(w.hasAuraFrom(*mate, retribution) && !w.hasAuraFrom(*mate, devotion), "and on the party member");
            w.castSpell(*p, concentration, p->guid, nullptr, h.now, true, 0); h.run(100);
            int auras = 0;
            for (uint32_t s : {devotion, retribution, concentration}) auras += w.hasAuraFrom(*p, s) ? 1 : 0;
            CHECK(auras == 1 && w.hasAuraFrom(*p, concentration), "Concentration Aura leaves exactly one aura (%d)", auras);
            if (mate) {   // out of the aura's radius it leaves the party member
                mate->x = p->x + 60; h.run(1100);
                CHECK(!w.hasAuraFrom(*mate, concentration), "out of range the party member loses the aura");
                mate->x = p->x + 2; h.run(1100);
                CHECK(w.hasAuraFrom(*mate, concentration), "back in range it has it again");
            }
            if (data.spellInfo(devotionLow)) {
                w.castSpell(*p, devotionLow, p->guid, nullptr, h.now, true, 0); h.run(100);
                CHECK(w.hasAuraFrom(*p, devotionLow) && !w.hasAuraFrom(*p, concentration), "a low-rank Devotion Aura replaces it too");
            }
            if (mate && data.spellInfo(1243)) {   // other buffs from the paladin's party are untouched
                w.castSpell(*mate, 1243, p->guid, nullptr, h.now, true, 0); h.run(100);
                w.castSpell(*p, retribution, p->guid, nullptr, h.now, true, 0); h.run(100);
                CHECK(w.hasAuraFrom(*p, 1243), "a non-aura buff stays when the aura changes");
            }
        }
    }
    {   // item 4: the Darkmoon fortune chests and the reach of a game object's model
        printf("\n== issue 28 item 4: object reach, fortune chests ==\n");
        CHECK(World::fortuneChestQuest(180024) == 7938 && World::fortuneChestQuest(180055) == 7944 && !World::fortuneChestQuest(75293),
              "the Deadmines / Wailing Caverns fortune chests belong to Your Fortune Awaits You...");
        removeSave("/tmp/w3d_offline_spells/i28_obj.w3d");
        auto hb = std::make_unique<Harness>(); Harness& h = *hb; h.party = false;
        if (!h.start(data, "/tmp/w3d_offline_spells/i28_obj.w3d", err)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world();
        h.run(800);
        CHECK(w.fortuneChestHidden(180024) && !w.fortuneChestHidden(75293), "without the quest the fortune chest is hidden");
        const WorldObject* go = nullptr;
        for (auto& [g, o] : h.gs.objects.all()) if (o.type == ObjType::GameObject && o.hasPos) { go = &o; break; }
        CHECK(go, "the client sees a game object");
        if (go) {
            float c[3], yaw = 0;
            go->positionAt(h.now, c, &yaw);   // (7 yd out along the object's own x axis)
            const float far[3] = {c[0] + 7.0f * std::cos(yaw), c[1] + 7.0f * std::sin(yaw), c[2]}, near[3] = {c[0], c[1], c[2] + 1.0f};
            h.gs.objectBounds = nullptr;
            CHECK(std::fabs(h.gs.objectReach(*go, far, h.now) - 7.0f) < 0.01f, "without a model the origin distance counts (%.2f)", h.gs.objectReach(*go, far, h.now));
            h.gs.objectBounds = [&](uint64_t g, float bmin[3], float bmax[3]) {
                if (g != go->guid) return false;
                for (int i = 0; i < 3; ++i) { bmin[i] = i == 2 ? 0.0f : -3.0f; bmax[i] = 3.0f; }
                return true;
            };
            float sc = go->fieldF(UF::OBJECT_SCALE_X);
            if (!(sc > 0.05f && sc < 20.0f)) sc = 1.0f;
            const float want = std::max(0.0f, 7.0f - 3.0f * sc);
            CHECK(std::fabs(h.gs.objectReach(*go, far, h.now) - want) < 0.05f,
                  "with a model the distance is to its box (%.2f, want %.2f)", h.gs.objectReach(*go, far, h.now), want);
            CHECK(h.gs.objectReach(*go, near, h.now) < 0.01f, "inside the box it is 0");
            h.gs.objectBounds = nullptr;
        }
    }
    {   // item 5: Power Word: Fortitude on a companion: its health regenerates to the new maximum
        printf("\n== issue 28 item 5: Fortitude on a companion ==\n");
        removeSave("/tmp/w3d_offline_spells/i28_fort.w3d");
        auto hb = std::make_unique<Harness>(); Harness& h = *hb;
        CharCreateInfo ci; ci.name = "Fort"; ci.race = 1; ci.cls = 5;
        if (!h.start(data, "/tmp/w3d_offline_spells/i28_fort.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world();
        h.run(800);
        Entity* p = w.player();
        p->level = 60; w.recalcStats(*p);
        int slot = -1;
        for (int i = 0; i < kMaxParty && slot < 0; ++i) if (Entity* b = w.bot(i); b && b->alive()) slot = i;
        CHECK(slot >= 0, "a companion to buff");
        const uint32_t fort = 10938;   // Power Word: Fortitude rank 6, +54 stamina
        if (slot >= 0 && data.spellInfo(fort)) {
            Entity* b = w.bot(slot);
            b->x = p->x + 2; b->y = p->y; b->z = p->z;
            h.run(1000);
            const uint32_t before = b->maxHp;
            CHECK(b->hp == (int32_t)before, "the companion starts at full health (%d / %u)", b->hp, before);
            w.castSpell(*p, fort, b->guid, nullptr, h.now, true, 0);
            h.run(200);
            CHECK(w.hasAuraFrom(*b, fort), "the companion has Fortitude");
            CHECK(b->maxHp > before, "its maximum health rose (%u -> %u)", before, b->maxHp);
            // (the host pack gives every spell 30 s: watch 20 s of it; on the Vita Fortitude lasts 30 min)
            for (int t = 0; t < 20; ++t) {
                h.run(1000);
                b = w.bot(slot);
                if (getenv("I28_VERBOSE") && b) printf("  t=%ds hp %d / %u\n", t + 1, b->hp, b->maxHp);
            }
            b = w.bot(slot);
            CHECK(b && w.hasAuraFrom(*b, fort) && b->hp > (int32_t)before,
                  "out of combat it regenerates past its unbuffed maximum (%d / %u, unbuffed %u)", b ? b->hp : -1, b ? b->maxHp : 0, before);
            h.run(300);   // (the companions' fields go out every 250 ms)
            b = w.bot(slot);
            if (b) {   // what the party frame shows (GameSession::memberView: the object's fields)
                PartyMember pm; pm.guid = b->guid;
                const PartyMember v = h.gs.memberView(pm);
                CHECK(v.statsKnown && v.hp == (uint32_t)b->hp && v.maxHp == b->maxHp, "the client shows the regenerated health (%u / %u)", v.hp, v.maxHp);
                b->hp = (int32_t)b->maxHp; h.run(600);
                const PartyMember full = h.gs.memberView(pm);
                CHECK(full.hp == b->maxHp, "and the full buffed health (%u / %u)", full.hp, full.maxHp);
            }
        }
    }
    printf("\nissue 28: %d failure(s)\n", fails);
    return fails ? 1 : 0;
}
