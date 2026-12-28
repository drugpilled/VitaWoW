// WoWVita: what a city costs each second (issue 358), ONLY_CITYSPEED=1. Included by offline_spells_test.cpp after its helpers.
// The host cannot time a Vita, so this counts the work: sight lines, and quest mark questions.
#pragma once
#include <memory>

static int citySpeedTests(const WorldData& data) {
    std::string err;
    const char* save = "/tmp/w3d_offline_spells/cityspeed.w3d";
    printf("\n== city speed: Stormwind with four companions ==\n");
    removeSave(save);
    auto hb = std::make_unique<Harness>(); Harness& h = *hb;
    CharCreateInfo ci; ci.name = "Townie"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, save, err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world();
    int looks = 0, asks = 0;
    // corners everywhere: nothing further than 6 yards is in sight, so companions keep to the player's footsteps
    w.losFn = [&](float x1, float y1, float, float x2, float y2, float) { ++looks; return std::hypot(x2 - x1, y2 - y1) < 6.0f; };
    h.gs.tap = [&](uint32_t, int dir, uint16_t op, const Bytes&) { asks += dir == 1 && op == 0x182; };
    auto put = [&](float a) { Entity* p = w.player(); p->x = -8813 + 25 * std::cos(a); p->y = 640 + 25 * std::sin(a); p->z = 94; p->hp = p->maxHp; h.gs.mover.reset(p->x, p->y, p->z, 0, h.now); };
    int bots = 0;
    auto walk = [&](int seconds) {
        for (int i = 0; i < seconds * 10; ++i) { put((float)i * 0.02f); h.run(100); }
        bots = 0;
        for (int i = 0; i < kMaxEntities; ++i) { const Entity* e = w.byIndex(i); bots += e && e->used && e->bot && !e->self; }
    };
    walk(10);
    looks = asks = 0;
    walk(30);
    CHECK(bots >= 4, "companions along: %d", bots);
    printf("    %d sight lines and %d quest mark questions a second\n", looks / 30, asks / 30);
    CHECK(looks / 30 < 420, "companions look for the way four times a second, not at every step: %d sight lines a second", looks / 30);
    CHECK(asks / 30 < 10, "quest givers are not asked again and again: %d questions in 30 s", asks);
    return fails ? 1 : 0;
}
