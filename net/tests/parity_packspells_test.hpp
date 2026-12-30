// WoWVita: regressions for the spells / creature templates the engine wants and the shipped pack lacked
// (ONLY_PACKSPELLS=1). Needs the pack patched with tools/offline_data/add_spells.py and add_creatures.py.
#pragma once
#include <memory>

static int parity_packspells_tests(const WorldData& data) {
    int fails = 0;
    std::string err;
    printf("\n== packspells: spells and templates the engine casts or summons by number ==\n");
    struct Sp { uint32_t id; const char* name; };
    const Sp spells[] = {{2313, "True Fulfillment"}, {26525, "True Fulfillment"}, {26526, "True Fulfillment"},
                         {18163, "Strength of Arko'narin"}, {22814, "Gordok Ogre Suit"}, {22816, "Gordok Ogre Suit"},
                         {8221, "Yaaarrrr"}, {22856, "Ice Lock"}, {23117, "Ritual Bell Aura"}, {23120, "Black March Blessing"},
                         {23312, "Time Lapse"}};
    for (const Sp& s : spells) {
        const SpellInfo* si = data.spellInfo(s.id);
        CHECK(si != nullptr, "spell %u (%s) is in the pack", s.id, s.name);
        if (si) CHECK(si->name == s.name, "spell %u is named '%s' (is '%s')", s.id, s.name, si->name.c_str());
    }
    const CreatureTemplate* trey = data.creature(11141);
    const CreatureTemplate* arko = data.creature(11018);
    CHECK(trey && arko, "Spirit of Trey Lightforge (11141) and Arko'narin (11018) have templates");
    if (trey) CHECK(trey->name == "Spirit of Trey Lightforge" && trey->minLevel == 53 && trey->faction == 90, "11141: level 53, faction 90 (%s %u %u)", trey->name.c_str(), trey->minLevel, trey->faction);
    if (arko) CHECK(arko->name == "Arko'narin" && arko->minLevel == 48 && arko->faction == 250 && (arko->npcFlags & 2u), "11018: level 48, faction 250, quest giver");

    removeSave("/tmp/w3d_offline_spells/packspells_a.w3d");
    auto hb = std::make_unique<Harness>(); Harness& h = *hb; h.party = false;
    CharCreateInfo ci; ci.name = "Suited"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/packspells_a.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); h.run(1000);
    Entity* p = w.player();
    p->level = 60; p->maxHp = p->hp = 1000000;

    // Knot's teach option casts the learn spell on the player (triggered): the suit recipes follow
    CHECK(!w.knowsWholeSpell(22815) && !w.knowsWholeSpell(22813), "no Gordok Ogre Suit recipe yet");
    CHECK(w.castSpell(*p, 22816, p->guid, nullptr, h.now, true) == 0, "the learn spell 22816 casts");
    h.run(300);
    CHECK(w.knowsWholeSpell(22815), "and teaches the leatherworking suit (22815)");
    CHECK(w.castSpell(*p, 22814, p->guid, nullptr, h.now, true) == 0, "the learn spell 22814 casts");
    h.run(300);
    CHECK(w.knowsWholeSpell(22813), "and teaches the tailoring suit (22813)");

    // Skeram's True Fulfillment companions: the real spells apply their auras
    for (uint32_t id : {2313u, 26525u, 26526u}) {
        const uint8_t r = w.castSpell(*p, id, p->guid, nullptr, h.now, true);
        h.run(100);
        CHECK(r == 0 && w.engineHasAuraForTest(*p, id), "True Fulfillment aura %u applies (cast %u)", id, r);
    }
    // Arko'narin's Strength (the escort's waypoint 39)
    {
        const uint8_t r = w.castSpell(*p, 18163, p->guid, nullptr, h.now, true);
        h.run(100);
        CHECK(r == 0, "Strength of Arko'narin casts (%u)", r);
    }
    // the creatures summon
    if (trey && arko) {
        Entity* t = w.summonCreature(11141, p->x + 4, p->y, p->z, 0, 60000, h.now);
        Entity* a = w.summonCreature(11018, p->x - 4, p->y, p->z, 0, 60000, h.now);
        CHECK(t && t->entry == 11141 && t->level == 53, "Spirit of Trey summons at level 53");
        CHECK(a && a->entry == 11018 && a->level == 48, "Arko'narin summons at level 48");
    }
    return fails;
}
