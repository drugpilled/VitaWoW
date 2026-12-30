// WoWVita: creature movement capability (INHB, creature_template inhabit_type) - ONLY_INHABIT=1. Included by offline_spells_test.cpp
// after its Harness / CHECK helpers. A made-up lake and hillside stand in for the game's ground and liquid queries.
#pragma once
#include <memory>
#include <cmath>

namespace inhabit_t {
// the world of the test: land at z 100 up to x 50, a lake from x 50 (surface 100, bottom 90: ten yards deep), and from x 70 a
// slope of about 71 degrees when 'steep' is set
static bool steep = false;
static bool groundQ(float x, float, float, float* out) {
    if (x > 50.0f) return false;   // (as the game's query: no ground under deep water)
    *out = (steep && x > 30.0f) ? 100.0f + (x - 30.0f) * 3.0f : 100.0f;
    return true;
}
static bool lakeGround(float x, float, float, float* out) {
    if (x > 50.0f) { *out = 90.0f; return true; }   // (the harness' version: the bottom)
    return groundQ(x, 0, 0, out);
}
}  // namespace inhabit_t

static int parityInhabitTests(const WorldData& data) {
    using namespace inhabit_t;
    std::string err;
    printf("\n== INHB: creature movement capability ==\n");
    removeSave("/tmp/w3d_offline_spells/inhabit_a.w3d");
    auto hb = std::make_unique<Harness>(); Harness& h = *hb; h.party = false;
    CharCreateInfo ci; ci.name = "Shoreline"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/inhabit_a.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); h.run(500);
    Entity* p = w.player();
    // ---- the pack
    CHECK(data.haveInhabit && !data.inhabit.empty(), "the pack carries INHB (%zu creatures with a mask other than 3)", data.inhabit.size());
    uint32_t fishE = 0, batE = 0, landE = 0;
    for (const auto& kv : data.inhabit) {
        const CreatureTemplate* c = data.creature(kv.first);
        if (!c) continue;
        if (kv.second == 2 && !fishE) fishE = kv.first;
        if (kv.second == 4 && !batE) batE = kv.first;
        if (kv.second == 1 && !landE && (data.staticFlags1(kv.first) & 0x100C0000u) == 0) landE = kv.first;
    }
    for (const auto& kv : data.inhabit)
        if (const CreatureTemplate* c = data.creature(kv.first); c && (kv.second & 6) && fishE + batE && (kv.first == fishE || kv.first == batE))
            printf("  %s (%u): mask %u\n", c->name.c_str(), kv.first, kv.second);
    uint32_t murlocE = 0, crocE = 0;
    for (const CreatureTemplate& c : data.creatures) {
        if (!murlocE && c.name.find("Murloc") != std::string::npos) murlocE = c.entry;
        if (!crocE && c.name.find("Crocolisk") != std::string::npos) crocE = c.entry;
    }
    CHECK(fishE && batE && landE, "fish %u, flyer %u, walker %u found in the pack", fishE, batE, landE);
    if (murlocE) printf("  murloc %u mask %u, crocolisk %u mask %u\n", murlocE, data.inhabitType(murlocE), crocE, crocE ? data.inhabitType(crocE) : 0);
    CHECK(!fishE || data.inhabitType(fishE) == 2, "a fish swims only");
    CHECK(!batE || (data.inhabitType(batE) & 4), "a flyer flies");
    CHECK(data.inhabitType(4294967295u) == 3, "a creature with no row keeps the table default (walk + swim)");
    if (!fishE || !batE || !landE) return 1;

    w.liquidInfo = [](float x, float, float, float* lv, uint8_t* fl) { if (x <= 50.0f) return false; *lv = 100.0f; *fl = 0; return true; };
    w.setGroundQuery(lakeGround);
    steep = false;
    uint32_t now = h.now;
    auto walk = [&](Entity* e, float tx, float ty, int steps) { for (int i = 0; i < steps; ++i) { now += 50; w.moveTowardForTest(*e, tx, ty); } };

    // ---- a walker keeps out of deep water; a creature that can swim does not
    p->x = 0; p->y = 500; p->z = 100;
    Entity* wk = w.summonCreature(landE, 40.0f, 0, 100.0f, 0, 600000, now);
    Entity* sw = w.summonCreature(murlocE ? murlocE : landE, 40.0f, 10.0f, 100.0f, 0, 600000, now);   // (a murloc: no INHB row unless the pack gives one)
    if (wk) { walk(wk, 70, 0, 400); CHECK(wk->x > 45.0f && wk->x < 51.0f, "a walk-only creature stops at the shoreline of deep water (x %.1f)", wk->x); }
    const uint8_t swMask = sw ? w.inhabitOf(*sw) : 0;
    if (sw && (swMask & 2) && (swMask & 1)) { walk(sw, 70, 10, 400); CHECK(sw->x > 66.0f, "a creature that can walk and swim wades in (x %.1f, mask %u)", sw->x, swMask); }
    else printf("  (no walk+swim pack creature to wade: skipped)\n");

    // ---- a water-only creature stops at the shoreline
    Entity* fish = w.summonCreature(fishE, 70.0f, 20.0f, 97.0f, 0, 600000, now);
    if (fish) {
        const float z0 = fish->z;
        walk(fish, 20, 20, 600);
        CHECK(fish->x > 49.0f && fish->x < 71.0f && fish->x < 55.0f, "a water-only creature stops where the water ends (x %.1f)", fish->x);
        CHECK(fish->z <= 100.0f && fish->z >= 90.0f, "and keeps to the water column (z %.2f, started %.2f)", fish->z, z0);
    }

    // ---- a flyer keeps its height; vertical pursuit of a target below it, and of one above it
    Entity* bat = w.summonCreature(batE, 20.0f, -20.0f, 120.0f, 0, 600000, now);
    if (bat) {
        walk(bat, 30, -20, 60);
        CHECK(std::fabs(bat->z - 120.0f) < 0.01f, "a flyer is not snapped to the ground as it flies (z %.2f)", bat->z);
        p->x = 33.0f; p->y = -20.0f; p->z = 100.0f; p->flying = false;
        for (int i = 0; i < 400 && std::fabs(bat->z - 100.0f) > 1.0f; ++i) { now += 50; w.chaseTo(*bat, *p, now, 2.0f); }
        CHECK(std::fabs(bat->z - p->z) < 2.5f, "a flyer dives to its target's height (z %.2f, target %.2f)", bat->z, p->z);
        const bool near3 = w.inMeleeRange(*bat, *p);
        bat->z = 112.0f; bat->x = p->x; bat->y = p->y;
        CHECK(!near3 || !w.inMeleeRange(*bat, *p), "a flyer 12 yd overhead is out of reach (3D)");
        bat->z = 101.0f;
        CHECK(w.inMeleeRange(*bat, *p), "and in reach at the target's height");
        if (wk) { wk->x = p->x; wk->y = p->y; wk->z = 112.0f; CHECK(w.inMeleeRange(*wk, *p), "a walker's reach stays horizontal"); }
        // up as well: a target higher than the flyer
        p->z = 125.0f;
        for (int i = 0; i < 400 && std::fabs(bat->z - 125.0f) > 1.0f; ++i) { now += 50; w.chaseTo(*bat, *p, now, 2.0f); }
        CHECK(std::fabs(bat->z - 125.0f) < 2.5f, "and climbs to one above it (z %.2f)", bat->z);
        p->z = 100.0f;
    }

    // ---- vertical pursuit under water: a fish follows a diver down and up
    Entity* fish2 = w.summonCreature(fishE, 70.0f, 40.0f, 98.5f, 0, 600000, now);
    if (fish2) {
        p->x = 76.0f; p->y = 40.0f; p->z = 92.0f;
        for (int i = 0; i < 400 && std::fabs(fish2->z - 92.0f) > 0.5f; ++i) { now += 50; w.chaseTo(*fish2, *p, now, 2.0f); }
        CHECK(std::fabs(fish2->z - 92.0f) < 2.5f && fish2->z >= 90.0f, "a fish follows a diver down (z %.2f)", fish2->z);
        p->z = 98.5f;
        for (int i = 0; i < 400 && std::fabs(fish2->z - 98.5f) > 0.5f; ++i) { now += 50; w.chaseTo(*fish2, *p, now, 2.0f); }
        CHECK(fish2->z > 96.0f && fish2->z <= 100.0f, "and back up under the surface (z %.2f)", fish2->z);
    }

    // ---- who can be fought where (Unit::IsInAccessablePlaceFor)
    {
        Entity dummy = *p;
        dummy.x = 70.0f; dummy.y = 0; dummy.z = 98.0f;   // in the lake
        Entity ground = dummy; ground.x = 30.0f; ground.z = 100.0f;
        if (wk) CHECK(!w.accessibleFor(dummy, *wk) && w.accessibleFor(ground, *wk), "a walker cannot go for a target in the water, can for one on land");
        if (fish) CHECK(w.accessibleFor(dummy, *fish) && !w.accessibleFor(ground, *fish), "a fish goes for a target in the water, not one on land");
        if (bat) CHECK(!w.accessibleFor(dummy, *bat) && w.accessibleFor(ground, *bat), "a flyer likewise stays off a swimmer");
    }

    // ---- slopes: a walker does not climb ground steeper than the walkers' 50 degrees, a flyer is not held
    steep = true; w.setGroundQuery(groundQ); w.liquidInfo = nullptr;
    if (wk && bat) {
        wk->x = 10.0f; wk->y = 100.0f; wk->z = 100.0f; wk->groundQx = wk->groundQy = -1000.0f;
        bat->x = 10.0f; bat->y = 110.0f; bat->z = 100.0f; bat->groundQx = bat->groundQy = -1000.0f;
        walk(wk, 45, 100, 300); walk(bat, 45, 110, 300);
        CHECK(wk->x < 33.0f, "a walker stops at a slope steeper than 50 degrees (x %.1f)", wk->x);
        CHECK(bat->x > 44.0f, "a flyer crosses it (x %.1f)", bat->x);
    }
    // ---- a pack without INHB: every creature keeps walk + swim, nothing is held back
    steep = false; w.setGroundQuery(lakeGround);
    w.liquidInfo = [](float x, float, float, float* lv, uint8_t* fl) { if (x <= 50.0f) return false; *lv = 100.0f; *fl = 0; return true; };
    {
        WorldData& d = const_cast<WorldData&>(data);
        const bool had = d.haveInhabit; d.haveInhabit = false;
        Entity* old = w.summonCreature(landE, 40.0f, 200.0f, 100.0f, 0, 600000, now);
        if (old) { walk(old, 70, 200, 400); CHECK(old->x > 66.0f, "without INHB a creature wades as before (x %.1f)", old->x); }
        d.haveInhabit = had;
    }
    w.liquidInfo = nullptr;
    return fails ? 1 : 0;
}
