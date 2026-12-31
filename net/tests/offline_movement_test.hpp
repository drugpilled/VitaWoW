// Parity item 16: creature inhabit types (creature_template.inhabit_type, the pack's INHB section; Creature::CanWalk /
// CanSwim / CanFly) in the movement: the shoreline, swimmers, flyers and the vertical pursuit.
// ONLY_MOVEMENT=1 ./offline_spells_test data/offline_ek.w3do
#pragma once
#include <memory>
#define MV_HARNESS(h) auto h##_box = std::make_unique<Harness>(); Harness& h = *h##_box

static int movementTests(const WorldData& data) {
    std::string err;
    printf("\n== creature inhabit types: the pack ==\n");
    CHECK(!data.inhabit.empty(), "the pack carries INHB (%zu creatures off the default)", data.inhabit.size());
    uint32_t landE = 0, waterE = 0, airE = 0, defE = 0;
    for (const CreatureTemplate& t : data.creatures) {
        const uint8_t in = data.inhabitType(t.entry);
        if (in == 1 && !landE && t.rank == 0) landE = t.entry;
        if (in == 2 && !waterE) waterE = t.entry;
        if ((in & 4) && !airE) airE = t.entry;
        if (in == 3 && !defE) defE = t.entry;
    }
    if (data.creature(11368) && data.inhabitType(11368) == 5) airE = 11368;   // (a bat: the first flyer in the pack is a quest NPC that cannot die)
    CHECK(landE && waterE && airE && defE, "a ground-only (%u), a water-only (%u), a flying (%u) and a default (%u) creature", landE, waterE, airE, defE);
    CHECK(data.inhabitType(5185) == 2 && data.inhabitType(11368) == 5 && data.inhabitType(10716) == 4,
          "vMaNGOS values: Hammerhead Shark 2, Bloodseeker Bat 5, Belfry Bat 4 (%u %u %u)", data.inhabitType(5185), data.inhabitType(11368), data.inhabitType(10716));
    if (!landE || !waterE || !airE || !defE) return 1;

    removeSave("/tmp/w3d_offline_spells/movement.w3d");
    MV_HARNESS(h); h.party = false;
    CharCreateInfo ci; ci.name = "Shoreline"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/movement.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world(); Entity* p = w.player(); h.run(800);
    p->level = 60; w.recalcStats(*p); p->hp = (int32_t)p->maxHp;
    p->maxHp = 50000000; p->hp = 50000000;
    // a flat plain at z = gz with a lake east of the shore line x = sx: the surface 5 yd over the floor 5 yd down
    const float sx = p->x + 30.0f, gz = p->z;
    static float s_sx, s_gz;
    s_sx = sx; s_gz = gz;
    w.liquidInfo = [](float x, float, float, float* lv, uint8_t* fl) { if (x < s_sx) return false; *lv = s_gz + 5.0f; *fl = 0; return true; };
    w.setGroundQuery([](float x, float, float, float* out) { *out = x < s_sx ? s_gz : s_gz - 5.0f; return true; });
    auto spawn = [&](uint32_t entry, float x, float y, float z) {
        Entity* e = w.summonCreature(entry, x, y, z, 0, 600000, h.now);
        if (e) { e->level = 1; e->faction = 14; e->groundQx = e->groundQy = -9999.0f; }
        return e;
    };
    auto walkEast = [&](Entity& e, int steps) { for (int i = 0; i < steps; ++i) { e.groundQx = e.groundQy = -9999.0f; w.moveTowardForTest(e, e.x + 3.0f, e.y); } };

    printf("\n== Unit::IsInAccessablePlaceFor ==\n");
    Entity* wolf = spawn(landE, sx - 20, p->y, gz);
    Entity* shark = spawn(waterE, sx + 10, p->y, gz - 3.0f);
    Entity* bat = spawn(airE, sx - 15, p->y + 5, gz + 12.0f);
    Entity* plain = spawn(defE, sx - 18, p->y - 5, gz);
    CHECK(wolf && shark && bat && plain, "the four creatures stand");
    if (!wolf || !shark || !bat || !plain) return 1;
    Entity swimmer = *p, walker = *p;
    swimmer.x = sx + 8; swimmer.z = gz - 3.5f;
    walker.x = sx - 8; walker.z = gz;
    CHECK(w.inaccessibleForTest(*wolf, swimmer), "a ground-only creature cannot get at a target in the water");
    CHECK(!w.inaccessibleForTest(*wolf, walker), "...but can at one on land");
    CHECK(!w.inaccessibleForTest(*shark, swimmer), "a water-only creature gets at a target in the water");
    CHECK(w.inaccessibleForTest(*shark, walker), "...but not at one on land");
    CHECK(!w.inaccessibleForTest(*plain, swimmer) && !w.inaccessibleForTest(*plain, walker), "a ground-and-water creature (the default) gets at both");
    CHECK(w.inaccessibleForTest(*bat, swimmer) == !(data.inhabitType(airE) & 2), "a flyer follows its CanSwim bit for a target in the water");
    CHECK(!w.inaccessibleForTest(*bat, walker), "a flyer gets at a target on land");

    printf("\n== the shoreline ==\n");
    walkEast(*wolf, 150);
    CHECK(wolf->x < sx + 3.5f, "a ground-only creature stops at the shore instead of wading into deep water (x %.1f, shore %.1f)", wolf->x - sx, 0.0f);
    CHECK(wolf->x > sx - 8.0f, "...after walking up to it (x %.1f)", wolf->x - sx);
    walkEast(*plain, 150);
    CHECK(plain->x > sx + 8.0f, "a ground-and-water creature wades in (x %.1f)", plain->x - sx);
    // a creature that already stands in deep water may step out; a fish does not beach
    wolf->x = sx + 10; wolf->z = gz - 5.0f; wolf->groundQx = wolf->groundQy = -9999.0f; wolf->wetQx = -9999.0f;
    const float wx = wolf->x;
    w.moveTowardForTest(*wolf, wolf->x - 3.0f, wolf->y);
    CHECK(wolf->x < wx, "a ground-only creature stuck in the water can still step out (%.2f -> %.2f)", wx - sx, wolf->x - sx);
    walkEast(*shark, 4);
    CHECK(shark->x > sx + 10.5f, "a water-only creature swims on inside the water (x %.1f)", shark->x - sx);
    shark->x = sx + 2.0f; shark->wetQx = -9999.0f;
    for (int i = 0; i < 12; ++i) { shark->groundQx = shark->groundQy = -9999.0f; w.moveTowardForTest(*shark, shark->x - 3.0f, shark->y); }
    CHECK(shark->x >= sx - 0.5f, "a water-only creature does not beach itself (x %.1f)", shark->x - sx);

    printf("\n== swimmers: the vertical pursuit ==\n");
    shark->x = sx + 10; shark->z = gz - 4.0f; shark->wetQx = -9999.0f; shark->groundQx = shark->groundQy = -9999.0f;
    w.applyGroundForTest(*shark);
    CHECK(std::fabs(shark->z - (gz - 4.0f)) < 0.01f, "a swimmer keeps its depth (z %.2f)", shark->z - gz);
    for (int i = 0; i < 80; ++i) w.moveZTowardForTest(*shark, gz + 4.0f);
    CHECK(std::fabs(shark->z - (gz + 5.0f - 1.45f)) < 0.01f, "chasing a target at the surface it rises to the float line, not out of the water (z %.2f)", shark->z - gz);
    for (int i = 0; i < 200; ++i) w.moveZTowardForTest(*shark, gz - 20.0f);
    CHECK(std::fabs(shark->z - (gz - 5.0f)) < 0.01f, "chasing one on the bottom it sinks to the floor, no deeper (z %.2f)", shark->z - gz);

    printf("\n== flyers ==\n");
    CHECK(bat->scriptFly, "a creature that CanFly spawns flying");
    CHECK(std::fabs(bat->z - (gz + 12.0f)) < 0.01f, "...and keeps its height instead of dropping to the ground (z %.2f)", bat->z - gz);
    CHECK(!wolf->scriptFly && !plain->scriptFly && !shark->scriptFly, "walkers and swimmers do not fly");
    const float z0 = bat->z;
    for (int i = 0; i < 400; ++i) w.moveZTowardForTest(*bat, gz + 1.0f);
    CHECK(bat->z < z0 - 5.0f && std::fabs(bat->z - (gz + 1.0f)) < 0.01f, "a flyer pursues the target's height (z %.2f)", bat->z - gz);
    {   // the real chase: hostile, close, the player on the plain
        w.setPosition(*p, sx - 30, p->y, gz + 6.0f, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        bat->x = sx - 30 + 6; bat->y = p->y; bat->z = gz + 18.0f; bat->wetQx = -9999.0f;
        bat->victim = bat->target = p->guid;
        for (int i = 0; i < 100 && std::fabs(bat->z - p->z) > 2.0f; ++i) h.run(100);
        CHECK(std::fabs(bat->z - p->z) <= 2.5f, "the chase brings a flyer down to a target 12 yd below (dz %.2f)", bat->z - p->z);
        bat->victim = bat->target = 0; bat->threatCount = 0;
    }
    {   // a flyer's corpse falls to the ground
        bat->x = sx - 30; bat->z = gz + 15.0f;
        w.applyDamage(*p, *bat, 1000000, 0, 0, h.now);
        h.run(300);
        CHECK(!bat->alive() && std::fabs(bat->z - gz) < 0.5f && !bat->scriptFly, "a flyer that dies falls to the ground (alive %d, fly %d, z %.2f)", bat->alive(), bat->scriptFly, bat->z - gz);
    }

    printf("\n== the chase to the shore ends in an evade ==\n");
    {
        w.setPosition(*p, sx - 12, p->y, gz, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        wolf->x = sx - 20; wolf->y = p->y; wolf->z = gz; wolf->groundQx = wolf->groundQy = -9999.0f; wolf->wetQx = -9999.0f;
        wolf->hp = wolf->maxHp; wolf->dead = false;
        wolf->victim = wolf->target = p->guid;
        h.run(500);
        // the player wades out of reach
        w.setPosition(*p, sx + 12, p->y, gz - 3.5f, 0); h.gs.mover.reset(p->x, p->y, p->z, 0, h.now);
        h.run(6000);
        CHECK(wolf->x <= sx + 1.5f, "the wolf waits at the shore while its target swims (x %.1f)", wolf->x - sx);
        CHECK(w.aiUnreachableEvade(wolf->guid), "...and counts the target as out of reach (evade after the unreachable timer)");
    }
    w.liquidInfo = nullptr;
    w.setGroundQuery(nullptr);
    return fails ? 1 : 0;
}
