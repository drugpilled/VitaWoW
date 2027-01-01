// Parity scripts: the Dragons of Nightmare (vMaNGOS scripts/world/dragons_of_nightmare). ONLY_DRAGONS=1 ./offline_spells_test data/offline_ek.w3do
// Included by offline_spells_test.cpp after its Harness / CHECK helpers.
#pragma once
#include <memory>
#define DRG_HARNESS(h) auto h##_box = std::make_unique<Harness>(); Harness& h = *h##_box

static int dragonTests(const WorldData& data) {
    std::string err;
    const uint32_t kYsondre = 14887, kLethon = 14888, kEmeriss = 14889, kTaerar = 14890;
    printf("\n== the Dragons of Nightmare: the pack ==\n");
    for (uint32_t e : {14887u, 14888u, 14889u, 14890u, 15224u, 15260u, 15261u, 15302u}) CHECK(data.creature(e) != nullptr, "creature %u is in the pack", e);
    for (uint32_t s : {24813u, 24814u, 24818u, 15847u, 25041u, 25042u, 25040u, 25043u, 25044u, 24776u, 24777u, 24906u, 24910u, 24928u, 24811u, 24804u,
                       24834u, 24820u, 24838u, 24857u, 22686u, 24883u, 24839u, 24840u, 24819u, 24795u, 24957u, 24871u})
        CHECK(data.spellInfo(s) != nullptr, "spell %u is in the pack", s);
    for (uint32_t t : {10880u, 10881u, 10882u, 10883u, 10884u, 10885u, 10886u, 10887u}) CHECK(data.texts.count(t) != 0, "text %u is in the pack", t);
    CHECK(data.gameObject(180517) != nullptr, "the Putrid Mushroom is in the pack");

    auto count = [&](World& w, uint32_t entry) { int n = 0; for (Entity& e : w.pool_) if (e.used && e.objType == 3 && e.entry == entry && e.alive()) ++n; return n; };
    // one fight: the dragon 20 yd off, the player strong enough to stand, the dragon on him
    auto fight = [&](Harness& h, World& w, uint32_t entry) -> Entity* {
        Entity* p = w.player();
        p->level = 60; p->maxHp = 2000000000; p->hp = 2000000000;
        Entity* d = w.summonCreature(entry, p->x + 20.0f, p->y, p->z, 3.14159f, 0, h.now);
        if (!d) return nullptr;
        d->maxHp = 2000000; d->hp = (int32_t)d->maxHp;
        d->dmgMin = d->dmgMax = 1;
        w.sendAt(*d, *p);
        return d;
    };
    // h.run, but the player keeps hurting the dragon (a dragon out of its threat area that is not hurt for 12 s evades)
    auto runK = [&](Harness& h, World& w, uint64_t dg, uint32_t ms) {
        for (uint32_t t = 0; t < ms; t += 250) { h.run(std::min<uint32_t>(250, ms - t)); if (Entity* d = w.entity(dg)) d->lastDamageMs = h.now; if (Entity* p = w.player(); p && p->alive()) { p->maxHp = 2000000000; p->hp = 2000000000; } }
    };
    auto setup = [&](Harness& h, const char* path, std::string& err2) {
        removeSave(path);
        CharCreateInfo ci; ci.name = "Dreamer"; ci.race = 1; ci.cls = 5;
        return h.start(data, path, err2, -1, &ci);
    };

    {   // ---- the common part, on Ysondre: the mark, the fogs, the breath, the druids at 75 %
        printf("\n== Ysondre: the pull, the fogs, the breath and the druids ==\n");
        DRG_HARNESS(h); h.party = false;
        if (!setup(h, "/tmp/w3d_offline_spells/dragons_ys.w3d", err)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1500);
        Entity* d = fight(h, w, kYsondre);
        CHECK(d != nullptr, "Ysondre stands");
        if (!d) return 1;
        const uint64_t dg = d->guid;
        h.run(1500);
        d = w.entity(dg); Entity* p = w.player();
        CHECK(w.hasAuraFrom(*d, 25041), "Mark of Nature is on her at the pull");
        runK(h, w, dg, 28000);
        CHECK(count(w, 15224) == 2, "two Dream Fogs from the Seeping Fog (%d)", count(w, 15224));
        CHECK(w.hasAuraFrom(*p, 25042), "the Mark of Nature has reached the player");
        {   // a fog has its aura
            Entity* f = nullptr; for (Entity& e : w.pool_) if (e.used && e.entry == 15224 && e.alive()) f = &e;
            CHECK(f && w.hasAuraFrom(*f, 24777), "a Dream Fog carries the Dream Fog aura");
        }
        d = w.entity(dg);
        d->hp = (int32_t)(d->maxHp * 70 / 100);   // under 75 %
        runK(h, w, dg, 2500);
        const int druids = count(w, 15260);
        CHECK(druids >= 3 && druids <= 15, "Ysondre summons the druids (%d)", druids);
        d = w.entity(dg);
        d->hp = (int32_t)(d->maxHp * 70 / 100);
        runK(h, w, dg, 3000);
        CHECK(count(w, 15260) == druids, "not a second flock at the same stage (%d)", count(w, 15260));
        d->hp = (int32_t)(d->maxHp * 45 / 100);
        runK(h, w, dg, 2500);
        CHECK(w.dragons_[dg].druids.size() > (size_t)druids, "a second flock at 50 %% (%d summoned in all, first %d)", (int)w.dragons_[dg].druids.size(), druids);
        runK(h, w, dg, 8000);
        int curses = 0; for (Entity& e : w.pool_) if (e.used && e.entry == 15260) ++curses;
        CHECK(curses > 0 && (w.hasAuraFrom(*p, 16247) || w.hasAuraFrom(*p, 6726) || p->hp < p->maxHp), "the druids fight (%d)", curses);
        // the player dies: the Mark of Nature leaves the weakness
        p = w.player(); p->maxHp = 100; p->hp = 100;
        h.run(300);
        w.hasAuraFrom(*p, 25042);
        // a wipe: the dragon forgets, the guardians go
        d = w.entity(dg);
        d->threatCount = 0; d->victim = d->target = 0;
        w.player()->x += 600.0f;   // and he is gone from its sight
        p = w.player(); p->maxHp = 2000000000; p->hp = 2000000000; p->dead = false;
        runK(h, w, dg, 40000);
        CHECK(count(w, 15260) == 0 && count(w, 15224) == 0, "after the fight the druids and the fogs are gone (%d %d)", count(w, 15260), count(w, 15224));
    }

    {   // ---- Taerar: Arcane Blast / roar, the banishment at 75 %, three shades
        printf("\n== Taerar: the Shades of Taerar ==\n");
        DRG_HARNESS(h); h.party = false;
        if (!setup(h, "/tmp/w3d_offline_spells/dragons_ta.w3d", err)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1500);
        Entity* d = fight(h, w, kTaerar);
        if (!d) return 1;
        const uint64_t dg = d->guid;
        h.run(1500);
        d = w.entity(dg);
        d->hp = (int32_t)(d->maxHp * 70 / 100);
        h.run(2500);
        d = w.entity(dg);
        CHECK(count(w, 15302) == 3, "three Shades of Taerar (%d)", count(w, 15302));
        CHECK(w.hasAuraFrom(*d, 24883) && (d->unitFlags & 0x02000000u), "Taerar is stunned and cannot be selected");
        runK(h, w, dg, 12000);
        {   // the shades fight
            Entity* sh = nullptr; for (Entity& e : w.pool_) if (e.used && e.entry == 15302 && e.alive()) sh = &e;
            CHECK(sh && (w.hasAuraFrom(*w.player(), 24839) || w.hasAuraFrom(*sh, 24840) || sh->victim), "a shade fights");
        }
        for (Entity& e : w.pool_) if (e.used && e.entry == 15302 && e.alive()) { w.onDeath(e, *w.player(), h.now); }
        h.run(500);
        d = w.entity(dg);
        CHECK(!w.hasAuraFrom(*d, 24883) && !(d->unitFlags & 0x02000000u), "the three shades dead: Taerar is back");
        CHECK(count(w, 15302) == 0, "and the shades are gone");
    }

    {   // ---- Emeriss: the aura, Volatile Infection, Corruption of the Earth, the mushroom under the dead
        printf("\n== Emeriss: the aura, the infection, the mushroom ==\n");
        DRG_HARNESS(h); h.party = false;
        if (!setup(h, "/tmp/w3d_offline_spells/dragons_em.w3d", err)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1500);
        Entity* d = fight(h, w, kEmeriss);
        if (!d) return 1;
        const uint64_t dg = d->guid;
        runK(h, w, dg, 11000);
        Entity* p = w.player();
        CHECK(w.hasAuraFrom(*p, 24906), "Emeriss Aura is on the player");
        runK(h, w, dg, 14000);
        CHECK(w.hasAuraFrom(*p, 24928), "Volatile Infection is on the player");
        d = w.entity(dg); d->hp = (int32_t)(d->maxHp * 70 / 100);
        h.run(1500);
        CHECK(w.hasAuraFrom(*p, 24910), "Corruption of the Earth is on the player");
        // the player dies in the aura: a Putrid Mushroom, and the mark of death
        p = w.player();
        const float px = p->x, py = p->y;
        w.removeAurasOf(*p, 25042, h.now);
        w.castSpell(*d, 25042, p->guid, nullptr, h.now, true, 0);
        w.castSpell(*d, 24906, p->guid, nullptr, h.now, true, 0);
        CHECK(w.hasAuraFrom(*p, 24906) && w.hasAuraFrom(*p, 25042), "marked and under the aura");
        p->maxHp = 100; p->hp = 1;
        w.onDeath(*p, *d, h.now);
        int shrooms = 0;
        for (Entity& g : w.goPool_) if (g.used && g.entry == 180517 && std::hypot(g.x - px, g.y - py) < 3.0f) ++shrooms;
        CHECK(shrooms == 1, "a Putrid Mushroom grows where he fell (%d)", shrooms);
        CHECK(w.hasAuraFrom(*p, 25040), "and he carries the Mark of Nature's weakness");
    }

    {   // ---- Lethon: the whirl, Draw Spirit and the shades that heal him
        printf("\n== Lethon: Draw Spirit and the Spirit Shades ==\n");
        DRG_HARNESS(h); h.party = false;
        if (!setup(h, "/tmp/w3d_offline_spells/dragons_le.w3d", err)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1500);
        Entity* d = fight(h, w, kLethon);
        if (!d) return 1;
        const uint64_t dg = d->guid;
        h.run(1000);
        d = w.entity(dg);
        CHECK(w.hasAuraFrom(*d, 25041), "Mark of Nature is on Lethon");
        d->hp = (int32_t)(d->maxHp * 70 / 100);
        h.run(800);
        CHECK(count(w, 15261) >= 1, "a Spirit Shade for the player (%d)", count(w, 15261));
        d = w.entity(dg);
        const int before = d->hp;
        runK(h, w, dg, 9000);
        d = w.entity(dg);
        CHECK(d->hp > before, "the shade healed him (%d -> %d)", before, d->hp);
        CHECK(count(w, 15261) == 0, "and is gone");
        CHECK(w.player()->hp < w.player()->maxHp, "the whirl and the draw hurt the player");
    }

    {   // ---- Summon Player: the one he cannot reach is drawn in
        printf("\n== a dragon draws in who it cannot reach ==\n");
        DRG_HARNESS(h); h.party = false;
        if (!setup(h, "/tmp/w3d_offline_spells/dragons_sp.w3d", err)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1500);
        Entity* d = fight(h, w, kYsondre);
        if (!d) return 1;
        d->speed = 0.1f;   // (it cannot walk to him)
        h.run(10000);
        d = w.entity(d->guid);
        CHECK(std::hypot(w.player()->x - d->x, w.player()->y - d->y) < 12.0f, "after 6 s the player stands before her (%.1f yd)", std::hypot(w.player()->x - d->x, w.player()->y - d->y));
    }

    {   // ---- event 66: the permutation, the absence, the return
        printf("\n== event 66: the dragons rotate ==\n");
        DRG_HARNESS(h); h.party = false;
        if (!setup(h, "/tmp/w3d_offline_spells/dragons_ev.w3d", err)) { printf("start: %s\n", err.c_str()); return 1; }
        World& w = h.session.world(); h.run(1500);
        CHECK(w.dragonPermutedEntry(kYsondre) == kYsondre, "no permutation saved: each stands as itself");
        w.savedVariables_[30004] = kLethon; w.savedVariables_[30005] = kYsondre;
        w.savedVariables_[30006] = kTaerar; w.savedVariables_[30007] = kEmeriss;
        CHECK(w.dragonPermutedEntry(kYsondre) == kLethon && w.dragonPermutedEntry(kEmeriss) == kTaerar,
              "the saved permutation decides who stands where");
        w.savedVariables_[30007] = kTaerar;   // duplicated: corrupt
        CHECK(w.dragonPermutedEntry(kYsondre) == kYsondre, "a corrupt permutation falls back to the spawn's own dragon");
        w.savedVariables_[30007] = kEmeriss;
        // applied at spawn: a Ysondre-spawn entity wears Lethon
        int ysIdx = -1;
        for (size_t i = 0; i < data.spawns.size(); ++i) if (data.spawns[i].entry == kYsondre) { ysIdx = (int)i; break; }
        CHECK(ysIdx >= 0, "Ysondre's spawn is in the pack");
        Entity* d = w.summonCreature(kYsondre, w.player()->x + 20, w.player()->y, w.player()->z, 0, 0, h.now);
        CHECK(d != nullptr, "a dragon stands");
        if (d && ysIdx >= 0) {
            d->guid = 0xF130000000000000ull | ((uint64_t)kYsondre << 24) | (uint64_t)(ysIdx + 1);
            d->summoned = false;
            w.applyDragonPermutation(*d);
            CHECK(d->entry == kLethon, "the spawn wears its permuted dragon (%u)", d->entry);
            d->hp = 0; d->dead = true; d->despawnMs = h.now + 1;
        }
        // while the respawn time is in the future the spawn stays empty
        w.savedVariables_[30002] = 4000000000u;
        CHECK(ysIdx >= 0 && !w.spawnEventOpen((uint32_t)ysIdx), "away: the dragon spawn is gated shut");
        w.savedVariables_[30002] = 1;
        CHECK(ysIdx >= 0 && w.spawnEventOpen((uint32_t)ysIdx), "back: the dragon spawn is open");
        // all four dead: 20 checks, then away 4-7 days with a fresh permutation
        for (bool& dead : w.dragonEvent_.dead) dead = true;
        w.savedVariables_[30001] = 2;
        const int64_t t0 = 1000000000;
        w.dragonEventCheck(h.now, t0);
        CHECK(w.savedVariables_[30001] == 1 && !w.dragonEvent_.away, "one check left: still here");
        w.dragonEventCheck(h.now, t0);
        const uint32_t resp = w.savedVariables_[30002];
        CHECK(w.dragonEvent_.away && w.savedVariables_[30001] == 20, "the event stops and the counter resets");
        CHECK(resp >= (uint32_t)(t0 + 4 * 86400) && resp <= (uint32_t)(t0 + 7 * 86400),
              "away for a rolled 4-7 days (%u)", resp);
        bool seen[4] = {false, false, false, false};
        for (int i = 0; i < 4; ++i) { const uint32_t e = w.savedVariables_[30004 + i]; if (e >= kYsondre && e <= kTaerar) seen[e - kYsondre] = true; }
        CHECK(seen[0] && seen[1] && seen[2] && seen[3], "the new permutation holds all four dragons");
        CHECK(!w.dragonEventActiveAt((int64_t)resp - 1) && w.dragonEventActiveAt((int64_t)resp + 1), "inactive until the respawn time");
        w.dragonEventCheck(h.now, (int64_t)resp + 1);
        CHECK(!w.dragonEvent_.away && !w.dragonEvent_.dead[0], "when the time passes they return");
    }
    printf("\ndragon tests done\n");
    return fails ? 1 : 0;
}
