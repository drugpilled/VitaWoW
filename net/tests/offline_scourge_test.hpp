// Parity scripts: the Scourge Invasion stage 1 (vMaNGOS HardcodedEvents::ScourgeInvasionEvent +
// scripts/world/scourge_invasion.cpp). ONLY_SCOURGE=1 ./offline_spells_test data/offline_ek.w3do
// Included by offline_spells_test.cpp after its Harness / CHECK helpers.
#pragma once
#include <ctime>
#include <memory>
#define SCO_HARNESS(h) auto h##_box = std::make_unique<Harness>(); Harness& h = *h##_box

static int scourgeTests(const WorldData& data) {
    std::string err;
    printf("\n== the Scourge Invasion: the pack ==\n");
    CHECK(data.scourgeSpawns.size() == 2472, "SCIN carries the six attacked zones' spawns (%zu)", data.scourgeSpawns.size());
    int perEvent[6] = {0, 0, 0, 0, 0, 0};
    for (const auto& sp : data.scourgeSpawns) if (sp.event >= 90 && sp.event <= 95) ++perEvent[sp.event - 90];
    CHECK(perEvent[0] == 510 && perEvent[1] == 540 && perEvent[2] == 360 && perEvent[3] == 359 &&
          perEvent[4] == 350 && perEvent[5] == 353,
          "per zone (%d %d %d %d %d %d)", perEvent[0], perEvent[1], perEvent[2], perEvent[3], perEvent[4], perEvent[5]);
    for (uint32_t e : {16995u, 16398u, 16386u, 16401u, 16421u, 16136u, 16172u, 16356u, 16299u, 16141u, 16298u,
                       14697u, 16380u, 16379u})
        CHECK(data.creature(e) != nullptr, "creature %u is in the pack", e);
    for (uint32_t e : {181136u, 181154u, 181173u, 181174u, 181191u, 181215u, 181223u, 181373u, 181374u})
        CHECK(data.gameObject(e) != nullptr, "object %u is in the pack", e);
    for (uint32_t s : {28386u, 28373u, 28367u, 28366u, 28365u, 28326u, 28449u, 28681u, 28197u, 28198u, 28199u,
                       28281u, 28351u, 28032u, 28234u})
        CHECK(data.spellInfo(s) != nullptr, "spell %u is in the pack", s);
    for (uint32_t t : {13121u, 13125u, 13163u, 13164u, 13165u})
        CHECK(data.texts.count(t) != 0, "text %u is in the pack", t);
    for (uint32_t q = 9260; q <= 9265; ++q)
        CHECK(data.quest(q) == nullptr, "the cut low-level quest %u is not in the pack", q);

    auto count = [&](World& w, uint32_t entry) {
        int n = 0;
        for (Entity& e : w.pool_) if (e.used && e.objType == 3 && e.entry == entry && e.alive()) ++n;
        return n;
    };
    auto countGo = [&](World& w, uint32_t entry) {
        int n = 0;
        for (Entity& e : w.goPool_) if (e.used && e.entry == entry) ++n;
        return n;
    };
    auto find = [&](World& w, uint32_t entry) -> Entity* {
        for (Entity& e : w.pool_) if (e.used && e.objType == 3 && e.entry == entry && e.alive()) return &e;
        return nullptr;
    };

    SCO_HARNESS(h); h.party = false;
    removeSave("/tmp/w3d_offline_spells/scourge.w3d");
    CharCreateInfo ci; ci.name = "Watcher"; ci.race = 1; ci.cls = 5;
    if (!h.start(data, "/tmp/w3d_offline_spells/scourge.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); return 1; }
    World& w = h.session.world();
    h.run(1500);
    Entity* p = w.player();
    const int64_t unixNow = (int64_t)std::time(nullptr);
    w.scourgeNextCheckMs_ = 0xFFFFFFFFu;   // the test drives scourgeCheck itself, with its own clock

    printf("\n== level 60 only, the six quests cut ==\n");
    for (uint32_t q = 9260; q <= 9265; ++q)
        CHECK(!w.questEventOpen(q), "quest %u is never offered", q);
    p->level = 59;
    w.scourgeCheck(h.now, unixNow);
    int active = 0;
    for (int z = 0; z < 6; ++z) if (w.scourgeZoneActive(z)) ++active;
    CHECK(active == 0, "at 59 no zone is attacked (%d)", active);
    p->level = 60; p->maxHp = 2000000000; p->hp = 2000000000;
    w.scourgeCheck(h.now, unixNow);
    active = 0;
    for (int z = 0; z < 6; ++z) if (w.scourgeZoneActive(z)) ++active;
    CHECK(active == 6, "at 60 the first enable attacks all six zones (%d)", active);
    CHECK(w.scourgeRemaining(0) == 3 && w.scourgeRemaining(1) == 3 && w.scourgeRemaining(2) == 2 &&
          w.scourgeRemaining(3) == 2 && w.scourgeRemaining(4) == 2 && w.scourgeRemaining(5) == 2,
          "necropolises per zone (%u %u %u %u %u %u)", w.scourgeRemaining(0), w.scourgeRemaining(1),
          w.scourgeRemaining(2), w.scourgeRemaining(3), w.scourgeRemaining(4), w.scourgeRemaining(5));
    CHECK(w.scourgeVictories() == 0, "no victories yet");

    // the Eastern Plaguelands (zone index 4): its camps, from SCIN
    printf("\n== a camp in the Eastern Plaguelands ==\n");
    std::vector<const WorldData::ScourgeSpawn*> circles;
    for (const auto& sp : data.scourgeSpawns) if (sp.event == 94 && sp.isGo && sp.entry == 181136) circles.push_back(&sp);
    CHECK(circles.size() == 6, "six camps in the zone (%zu)", circles.size());
    auto goCamp = [&](const WorldData::ScourgeSpawn* c) {
        Entity* pl = w.player();
        pl->x = c->x + 10.0f; pl->y = c->y; pl->z = c->z; pl->o = 3.14159f;
        pl->maxHp = 2000000000; pl->hp = 2000000000; pl->dead = false;
        h.gs.mover.reset(pl->x, pl->y, pl->z, pl->o, h.now);
        h.run(2500);
    };
    goCamp(circles[0]);
    Entity* shard = find(w, 16136);
    CHECK(shard != nullptr, "the Necrotic Shard stands at its circle");
    CHECK(countGo(w, 181136) >= 1, "the summoning circle is there");
    if (!shard) return 1;
    const uint64_t shardGuid = shard->guid;
    CHECK(w.hasAuraFrom(*shard, 28197) || w.hasAuraFrom(*shard, 28198) || w.hasAuraFrom(*shard, 28199),
          "the camp type is chosen");
    h.run(8000);
    const int minions = count(w, 16299) + count(w, 16141) + count(w, 16298) +
                        count(w, 14697) + count(w, 16380) + count(w, 16379);
    CHECK(minions >= 1, "the shard spawns minions (%d)", minions);
    // only its own faction hurts it
    shard = w.entity(shardGuid);
    const int32_t hpBefore = shard->hp;
    w.applyDamage(*w.player(), *shard, 1000, 0, 0, h.now);
    CHECK(shard->hp == hpBefore, "the player's blow does nothing to the shard (%d)", shard->hp);
    // a dead minion zaps it for 15
    Entity* minion = nullptr;
    for (uint32_t e : {16299u, 16141u, 16298u, 14697u, 16380u, 16379u}) if (!minion) minion = find(w, e);
    CHECK(minion != nullptr, "a minion to kill");
    if (minion) {
        w.onDeath(*minion, *w.player(), h.now);
        h.run(1000);
        shard = w.entity(shardGuid);
        CHECK(shard && shard->hp < hpBefore && shard->hp >= hpBefore - 15, "the dead minion zaps the shard (Zap Crystal 15, less armour: %d -> %d)",
              hpBefore, shard ? shard->hp : -1);
    }

    printf("\n== shard, damaged shard, camp spent ==\n");
    shard = w.entity(shardGuid);
    w.onDeath(*shard, *w.player(), h.now);
    h.run(4000);
    Entity* damaged = find(w, 16172);
    CHECK(damaged != nullptr, "the Damaged Necrotic Shard stands in its place");
    if (!damaged) return 1;
    w.onDeath(*damaged, *w.player(), h.now);
    h.run(2000);
    CHECK(find(w, 16172) == nullptr, "the camp is spent");
    CHECK(w.scourgeRemaining(4) == 2, "one camp of three: the Necropolis still stands (%u)", w.scourgeRemaining(4));

    // the other two camps of the same Necropolis, then the second Necropolis's three: the zone is won
    printf("\n== bringing the zone down ==\n");
    auto killCamp = [&](const WorldData::ScourgeSpawn* c) {
        goCamp(c);
        Entity* s = find(w, 16136);
        if (!s) return false;
        w.onDeath(*s, *w.player(), h.now);
        h.run(4000);
        Entity* d = find(w, 16172);
        if (!d) return false;
        w.onDeath(*d, *w.player(), h.now);
        h.run(2000);
        return true;
    };
    // circles[0..2] are one Necropolis's camps or the other's; killing all five remaining wins either way,
    // and remaining drops exactly when a Necropolis's third camp dies
    int killed = 0;
    for (size_t i = 1; i < circles.size(); ++i) if (killCamp(circles[i])) ++killed;
    CHECK(killed == 5, "the other five camps fall (%d)", killed);
    CHECK(w.scourgeRemaining(4) == 0, "no necropolises left in the zone");
    CHECK(w.scourgeVictories() == 1, "one victory on the board (%u)", w.scourgeVictories());
    CHECK(!w.scourgeZoneActive(4), "the zone is no longer attacked");
    const uint32_t nextAttack = w.savedVariables_[17000 + 139];
    CHECK(nextAttack >= (uint32_t)(unixNow + 45 * 60) && nextAttack <= (uint32_t)(unixNow + 60 * 60 + 120),
          "the next attack is rolled 45-60 minutes out (%u)", nextAttack);
    CHECK(w.savedVariables_[17001] == 139, "the Eastern Plaguelands was the last zone attacked");

    printf("\n== the two-zone cap and resume ==\n");
    for (int z = 0; z < 6; ++z) {
        w.scourgeZones_[z].active = false;
        w.savedVariables_[17000 + (uint32_t[]){618, 440, 16, 4, 139, 46}[z]] = (uint32_t)unixNow - 10;
        w.savedVariables_[17000 + 90 + (uint32_t)z] = 0;
    }
    w.scourgeCheck(h.now, unixNow);
    active = 0;
    for (int z = 0; z < 6; ++z) if (w.scourgeZoneActive(z)) ++active;
    CHECK(active == 2, "with a victory in, at most two zones are attacked (%d)", active);
    CHECK(!w.scourgeZoneActive(4), "the last zone attacked is not attacked again");
    // a zone with necropolises remaining resumes even though its attack time is far off
    for (int z = 0; z < 6; ++z) w.scourgeZones_[z].active = false;
    w.savedVariables_[17000 + 90 + 3] = 1;                 // Blasted Lands: one Necropolis left
    w.savedVariables_[17000 + 4] = (uint32_t)unixNow + 86400;
    for (int z = 0; z < 6; ++z) if (z != 3) w.savedVariables_[17000 + 90 + (uint32_t)z] = 0;
    w.scourgeCheck(h.now, unixNow);
    CHECK(w.scourgeZoneActive(3), "an unfinished attack resumes");
    return fails ? 1 : 0;
}
