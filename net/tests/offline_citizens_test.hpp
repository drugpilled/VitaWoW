// WoWVita: citizens (offline_citizens.cpp), ONLY_CITIZENS=1. Included by offline_spells_test.cpp after its helpers.
#pragma once
#include <memory>

static int citizensTests(const WorldData& data) {
    std::string err;
    const float keep = g_realm.cityCitizens;
    CHECK(keep == 0.0f, "citizens are off by default");
    struct Place { const char* name; uint32_t zone; uint8_t race; };
    auto list = [](World& w) {
        std::vector<Entity*> v;
        for (int i = 0; i < kMaxEntities; ++i) { Entity* e = w.byIndex(i); if (e && e->used && e->citizen) v.push_back(e); }
        return v;
    };
    // the vendor with the most vendors about: the busiest spot of the city, or (quiet) the busiest with room for more people
    auto centre = [&](float x0, float y0, float r, bool quiet) {
        std::vector<const Spawn*> v, all;
        for (const Spawn& s : data.spawns) {
            const CreatureTemplate* t = data.creature(s.entry);
            if (!t || s.hidden || s.disabled || (s.map != 0 && s.map != 0xFFFF) || std::hypot(s.x - x0, s.y - y0) > r) continue;
            all.push_back(&s);
            if ((t->npcFlags & 0x14u) && (t->creatureType == 7 || t->creatureType == 6)) v.push_back(&s);
        }
        auto about = [](const std::vector<const Spawn*>& l, const Spawn* s, float d) { int n = 0; for (const Spawn* o : l) n += std::hypot(s->x - o->x, s->y - o->y) < d; return n; };
        const Spawn* best = nullptr; int most = 0;
        for (const Spawn* s : v) {
            if (quiet && about(all, s, 65) > 20) continue;
            const int n = about(v, s, 90);
            if (n > most) { most = n; best = s; }
        }
        return best;
    };
    for (const Place& pl : {Place{"Stormwind", 1519, 1}, Place{"Ironforge", 1537, 1}, Place{"Undercity", 1497, 5}}) {
        printf("\n== citizens: %s ==\n", pl.name);
        const Spawn* c = pl.zone == 1519 ? centre(-8800, 640, 400, true) : pl.zone == 1537 ? centre(-4850, -1000, 300, true) : centre(1590, 240, 300, true);
        CHECK(c, "%s has vendors in the pack", pl.name);
        if (!c) continue;
        const char* save = "/tmp/w3d_offline_spells/citizens.w3d";
        removeSave(save);
        auto hb = std::make_unique<Harness>(); Harness& h = *hb; h.party = false;
        CharCreateInfo ci; ci.name = "Watcher"; ci.race = pl.race; ci.cls = 1;
        g_realm.cityCitizens = 0;
        if (!h.start(data, save, err, -1, &ci)) { CHECK(false, "start: %s", err.c_str()); continue; }
        World& w = h.session.world();
        int looks = 0, walls = 0;
        w.losFn = [&](float, float, float, float, float, float) { ++looks; return true; };
        w.wallFn = [&](float, float, float, float*, float*) { ++walls; return false; };
        auto put = [&](float x, float y, float z) { Entity* p = w.player(); p->x = x; p->y = y; p->z = z; p->hp = p->maxHp; h.gs.mover.reset(x, y, z, 0, h.now); };
        put(c->x + 2, c->y, c->z);
        w.zoneId = pl.zone; h.run(20000); w.zoneId = pl.zone;
        CHECK(list(w).empty(), "off: none appear");
        looks = walls = 0; h.run(20000);
        const int looks0 = looks, walls0 = walls;
        g_realm.cityCitizens = 4; w.zoneId = pl.zone; h.run(40000);
        CHECK(list(w).size() == 4, "at most 4: %d", (int)list(w).size());
        g_realm.cityCitizens = 12;
        looks = walls = 0; h.run(40000);
        auto v = list(w);
        CHECK(v.size() > 4 && v.size() <= 12, "at most 12: %d", (int)v.size());
        CHECK(looks - 2 * looks0 < 200, "a line of sight is looked up only as one appears: %d in 40 s (off: %d)", looks, 2 * looks0);
        looks = walls = 0; h.run(20000);
        CHECK(looks - looks0 < 80, "settled: %d looks in 20 s (off: %d), %d wall checks (off: %d)", looks, looks0, walls, walls0);

        bool plain = true, named = true, apart = true; int walkers = 0;
        std::set<uint32_t> entries;
        for (Entity* e : v) {
            plain &= e->objType == 3 && !e->bot && !e->npcFlags && (e->unitFlags & 0x302u) == 0x302u && e->entry >= kCitizenEntry && !data.creature(e->entry);
            entries.insert(e->entry);
            walkers += e->citizenWalks;
            for (Entity* o : v) apart &= o == e || std::hypot(o->homeX - e->homeX, o->homeY - e->homeY) >= 4.9f;
            const auto* obj = h.gs.objects.find(e->guid);
            named &= obj && !w.citizenName(e->entry).empty();
        }
        CHECK(plain, "plain creatures: no companion, no services, not attackable");
        CHECK(named && entries.size() == v.size(), "the client has them all, each under its own entry");
        CHECK(apart, "no two at one stall");
        CHECK(walkers > 0 && walkers < (int)v.size(), "some walk, some browse: %d of %d walk", walkers, (int)v.size());

        // the player stands still for a minute: the walkers walk
        std::map<uint64_t, std::pair<float, float>> last;
        float moved = 0;
        for (int t = 0; t < 60; ++t) {
            h.run(1008);
            for (Entity* e : list(w)) {
                if (last.count(e->guid)) moved += std::hypot(e->x - last[e->guid].first, e->y - last[e->guid].second);
                last[e->guid] = {e->x, e->y};
            }
        }
        CHECK(moved > 10, "the walkers do walk: %.0f yd between them in a minute", moved);

        // the player walks off, right through them: nobody follows, nobody leaves its own line
        std::map<uint64_t, float> strayed;
        int closest = 0, samples = 0, beside = 0;
        const float sx = w.player()->x, sy = w.player()->y, sz = w.player()->z;
        for (int s = 0; s < 600; ++s) {
            const float a = s * 0.02f;
            put(sx + std::cos(a) * 40 - 40, sy + std::sin(a) * 40, sz);
            w.zoneId = pl.zone; h.run(208);
            int near = 0;
            for (Entity* e : list(w)) {
                const float hx = e->homeX, hy = e->homeY, bx = e->citizenWalks ? e->citizenX : hx, by = e->citizenWalks ? e->citizenY : hy;
                const float len2 = (bx - hx) * (bx - hx) + (by - hy) * (by - hy);
                const float k = len2 > 0 ? std::clamp(((e->x - hx) * (bx - hx) + (e->y - hy) * (by - hy)) / len2, 0.0f, 1.0f) : 0.0f;
                strayed[e->guid] = std::max(strayed[e->guid], std::hypot(e->x - hx - (bx - hx) * k, e->y - hy - (by - hy) * k));
                near += std::hypot(e->x - w.player()->x, e->y - w.player()->y) < 8.0f;
            }
            closest = std::max(closest, near); beside += near; ++samples;
        }
        float worst = 0; for (auto& [g, d] : strayed) worst = std::max(worst, d);
        CHECK(worst < 1.5f, "none ever leaves its own line: %.2f yd at worst", worst);
        CHECK(closest <= 3 && beside < samples, "no crowd round the player: %d at once within 8 yd, %.2f on average", closest, (float)beside / samples);

        put(sx, sy, sz); w.zoneId = pl.zone; h.run(3000);
        g_realm.cityCitizens = 0; h.run(2500);
        CHECK(list(w).empty(), "switched off: gone at once");
        g_realm.cityCitizens = 12; w.zoneId = 12; h.run(10000);
        CHECK(list(w).empty(), "none outside the capitals");
        w.zoneId = pl.zone; h.run(20000);
        const size_t before = list(w).size();
        if (const Spawn* busy = pl.zone == 1497 ? centre(1590, 240, 300, false) : nullptr) {   // (some 40 people already)
            g_realm.cityCitizens = 0; h.run(2500);
            put(busy->x + 2, busy->y, busy->z); w.zoneId = pl.zone; h.run(3000);
            g_realm.cityCitizens = 12; h.run(15000);
            CHECK(list(w).empty(), "none where the client has its hands full already");
        }
        put(sx + 600, sy, sz); h.run(2500);
        bool left = true; for (Entity* e : list(w)) left &= std::hypot(e->x - w.player()->x, e->y - w.player()->y) < 131.0f;
        CHECK(before > 0 && left, "left behind when you go: %d there, %d after", (int)before, (int)list(w).size());
        const_cast<CharacterProfile&>(w.playerProfileMutable()).race = pl.race == 1 ? 2 : 1;
        put(sx, sy, sz); w.zoneId = pl.zone; h.run(8000);
        CHECK(list(w).empty(), "none in the other side's capital");
    }
    g_realm.cityCitizens = keep;
    printf("\ncitizens: %d failed\n", fails);
    return fails ? 1 : 0;
}
