// Parity scripts: the Scourge Invasion stages 1-3 and 5 (vMaNGOS HardcodedEvents::ScourgeInvasionEvent +
// scripts/world/scourge_invasion.cpp; stage 5 is game event 81's instance bosses).
// ONLY_SCOURGE=1 ./offline_spells_test data/offline_ek.w3do
// Included by offline_spells_test.cpp after its Harness / CHECK helpers.
#pragma once
#include <ctime>
#include <memory>
#define SCO_HARNESS(h) auto h##_box = std::make_unique<Harness>(); Harness& h = *h##_box

static int scourgeTests(const WorldData& data) {
    std::string err;
    printf("\n== the Scourge Invasion: the pack ==\n");
    CHECK(data.scourgeSpawns.size() == 2477, "SCIN carries the six attacked zones' and event 81's spawns (%zu)",
          data.scourgeSpawns.size());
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
    // stage 2: the Cultist Engineers and the Shadow of Doom
    for (uint32_t e : {16230u, 16143u})
        CHECK(data.creature(e) != nullptr, "creature %u is in the pack", e);
    CHECK(data.gameObject(181142) != nullptr, "the Summoner Shield object is in the pack");
    for (uint32_t s : {28078u, 28132u, 28041u, 3617u, 10389u, 28056u, 16568u, 12542u, 31315u})
        CHECK(data.spellInfo(s) != nullptr, "spell %u is in the pack", s);
    for (uint32_t t : {8436u, 12112u, 12420u, 12421u, 12422u, 12243u})
        CHECK(data.texts.count(t) != 0, "text %u is in the pack", t);
    CHECK(data.item(22484) != nullptr, "the Necrotic Rune is in the pack");
    {
        auto gm = data.gossipMenuOf.find(16230);
        CHECK(gm != data.gossipMenuOf.end() && gm->second == 7166, "the cultist's gossip menu is 7166");
        auto go = data.gossipOptions.find(7166);
        CHECK(go != data.gossipOptions.end() && go->second.size() == 1 && go->second[0].script == 7166 &&
              go->second[0].condition == 22484, "its one option runs script 7166 under condition 22484");
        auto cd = data.conditions.find(22484);
        CHECK(cd != data.conditions.end() && cd->second.type == 2 && cd->second.v[0] == 22484 &&
              cd->second.v[1] == 8, "the condition is 8 Necrotic Runes");
        const LootTable* lt = data.lootTable(16143);
        bool runes = false;
        if (lt) for (const LootItem& li : lt->items) if (li.item == 22484 && li.minCount == 30) runes = true;
        CHECK(runes, "the Shadow of Doom drops 30 Necrotic Runes");
    }

    // stage 3: the Pallid Horror city attacks
    for (uint32_t e : {16394u, 16382u, 16383u, 16431u, 16531u})
        CHECK(data.creature(e) != nullptr, "creature %u is in the pack", e);
    for (uint32_t s : {28313u, 28314u, 28323u, 28329u, 28330u, 28364u, 28424u, 28699u, 29826u})
        CHECK(data.spellInfo(s) != nullptr, "spell %u is in the pack", s);
    for (uint32_t t : {12318u, 12325u, 12326u, 12327u, 12328u, 12329u, 12330u, 12331u, 12342u, 12343u})
        CHECK(data.texts.count(t) != 0, "text %u is in the pack", t);
    for (uint32_t path : {149701u, 149702u, 151901u, 151902u}) {
        auto it = data.waypointsSpecial.find(path);
        CHECK(it != data.waypointsSpecial.end() && !it->second.empty(), "special path %u is in the pack", path);
    }

    // stage 5: the instance bosses of event 81 (Scorn's row has no spawn in the dump, upstream's hole)
    {
        const uint32_t bossEntry[5] = {14682, 14686, 14690, 14695, 14684};
        const uint32_t bossMap[5] = {33, 129, 429, 289, 329};   // SFK, RFD, Dire Maul, Scholomance, Stratholme
        int found = 0;
        for (const auto& sp : data.scourgeSpawns) {
            if (sp.event != 81) continue;
            ++found;
            bool known = false;
            for (int i = 0; i < 5; ++i) if (sp.entry == bossEntry[i] && sp.map == bossMap[i] && !sp.isGo) known = true;
            CHECK(known, "event 81 spawn %u is a known boss on its instance map %u", sp.entry, sp.map);
        }
        CHECK(found == 5, "event 81 carries five boss spawns (%d)", found);
        for (int i = 0; i < 5; ++i) {
            const uint32_t e = bossEntry[i];
            CHECK(data.creature(e) != nullptr, "boss %u is in the pack", e);
            const CreatureAIInfo* ai = data.creatureAIInfo(e);
            CHECK(ai && ai->spellList == e * 10, "boss %u carries its spell list (%u)", e, ai ? ai->spellList : 0);
            auto sl = data.spellLists.find(e * 10);
            CHECK(sl != data.spellLists.end() && !sl->second.empty(), "boss %u's spell list has spells", e);
            if (sl != data.spellLists.end())
                for (const AISpellEntry& se : sl->second)
                    CHECK(data.spellInfo(se.spell) != nullptr, "boss %u's spell %u is in the pack", e, se.spell);
            const LootTable* lt = data.lootTable(e);
            CHECK(lt && !lt->items.empty(), "boss %u has a loot table", e);
            if (lt)
                for (const LootItem& li : lt->items)
                    CHECK(data.item(li.item) != nullptr, "boss %u's loot item %u is in the pack", e, li.item);
        }
        for (uint32_t s : {28126u, 28533u, 12556u, 16331u, 12096u, 8269u})
            CHECK(data.spellInfo(s) != nullptr, "boss aura/script spell %u is in the pack", s);
        CHECK(data.texts.count(2384) != 0 && data.texts.count(12429) != 0,
              "Sever's and Lady Falther'ess's EventAI texts are in the pack");
    }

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

    printf("\n== cultist engineers and the Shadow of Doom ==\n");
    h.run(3000);
    CHECK(count(w, 16230) == 4, "four Cultist Engineers channel at the damaged shard (%d)", count(w, 16230));
    CHECK(countGo(w, 181142) == 4, "each with his Summoner Shield (%d)", countGo(w, 181142));
    damaged = find(w, 16172);
    CHECK(damaged && w.hasAuraFrom(*damaged, 28078), "the shard wears the Buttress Channel aura");
    // the ritual: 8 runes, the gossip script, a Shadow, a dead cultist
    w.addItemToPlayerForTest(22484, 8, h.now);
    CHECK(w.countPlayerItem(22484) == 8, "eight Necrotic Runes in the bags");
    Entity* cultist = find(w, 16230);
    const uint64_t cultistGuid = cultist ? cultist->guid : 0;
    const int32_t dmgHpBefore = damaged ? damaged->hp : 0;
    if (cultist) w.runDbScript(kScriptGossip, 7166, cultist, w.player(), h.now);
    h.run(1500);
    Entity* shadow = find(w, 16143);
    CHECK(shadow != nullptr, "the Shadow of Doom is summoned");
    CHECK(w.countPlayerItem(22484) == 0, "the 8 runes are taken");
    CHECK(count(w, 16230) == 3, "the cultist killed himself (%d left)", count(w, 16230));
    CHECK(countGo(w, 181142) == 3, "his shield went with him (%d)", countGo(w, 181142));
    damaged = find(w, 16172);
    CHECK(damaged && damaged->hp < dmgHpBefore && damaged->hp >= dmgHpBefore - 100,
          "the dead cultist hurts the shard (Damage Crystal 100: %d -> %d)", dmgHpBefore, damaged ? damaged->hp : -1);
    CHECK(damaged && !w.hasAuraFrom(*damaged, 28078), "the channel aura ends with the first cultist death");
    (void)cultistGuid;
    if (shadow) {
        CHECK((shadow->unitFlags & 0x100u) != 0, "the Shadow is immune to players at first");
        h.run(6000);   // the 5 s immunity ends; it turns on its summoner and casts
        shadow = find(w, 16143);
        CHECK(shadow && !(shadow->unitFlags & 0x100u), "the immunity ends after 5 s");
        CHECK(shadow && shadow->victim == w.player()->guid, "the Shadow attacks its summoner");
        CHECK(w.hasAuraFrom(*w.player(), 16568) || w.hasAuraFrom(*w.player(), 12542),
              "the Shadow Mind Flays / Fears its victim");
        // its death zaps the shard for a quarter of its maximum health
        damaged = find(w, 16172);
        const int32_t zapBefore = damaged ? damaged->hp : 0;
        const int32_t zapWant = damaged ? (int32_t)(damaged->maxHp / 4) : 0;
        if (shadow) w.onDeath(*shadow, *w.player(), h.now);
        h.run(1500);
        damaged = find(w, 16172);
        CHECK(damaged && damaged->hp <= zapBefore - zapWant + 1 && damaged->hp >= zapBefore - zapWant - 100,
              "the Shadow's death zaps the shard for a quarter of its health (%d -> %d, quarter %d)",
              zapBefore, damaged ? damaged->hp : -1, zapWant);
    }
    // a cultist killed by hand hurts the shard the same way
    goCamp(circles[0]);
    damaged = find(w, 16172);
    if (damaged && count(w, 16230) > 0) {
        const int32_t hpB = damaged->hp;
        if (Entity* c2 = find(w, 16230)) w.onDeath(*c2, *w.player(), h.now);
        h.run(1000);
        damaged = find(w, 16172);
        CHECK(damaged && damaged->hp < hpB, "a slain cultist hurts the shard (%d -> %d)", hpB, damaged ? damaged->hp : -1);
    }
    damaged = find(w, 16172);
    if (!damaged) return 1;
    w.onDeath(*damaged, *w.player(), h.now);
    h.run(2000);
    CHECK(find(w, 16172) == nullptr, "the camp is spent");
    CHECK(count(w, 16230) == 0, "its cultists are dismissed with it (%d)", count(w, 16230));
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

    // stage 3: Stormwind under attack, then Undercity
    printf("\n== the Pallid Horror in Stormwind ==\n");
    auto goTo = [&](float x, float y, float z) {
        Entity* pl = w.player();
        pl->level = 60; pl->x = x; pl->y = y; pl->z = z; pl->o = 0.0f;
        pl->maxHp = 2000000000; pl->hp = 2000000000; pl->dead = false;
        h.gs.mover.reset(pl->x, pl->y, pl->z, pl->o, h.now);
        h.run(2500);
    };
    w.savedVariables_[171519] = (uint32_t)unixNow - 10;   // Stormwind due
    w.savedVariables_[171497] = (uint32_t)unixNow + 86400;   // Undercity not yet
    goTo(-8578.15f + 15.0f, 886.382f, 87.3148f);
    h.run(3000);
    Entity* pallid = find(w, 16394);
    if (!pallid) pallid = find(w, 16382);
    CHECK(pallid != nullptr, "a Pallid Horror / Patchwork Terror stands in Stormwind");
    CHECK(w.scourgeCityActive(1) && !w.scourgeCityActive(0), "Stormwind is attacked, Undercity is not");
    const int ring = count(w, 16383);
    CHECK(ring >= 5 && ring <= 30, "its Flameshockers ring it (%d)", ring);
    if (pallid) {
        CHECK(w.hasAuraFrom(*pallid, 28313), "it wears Aura of Fear");
        const uint64_t pallidGuid = pallid->guid;
        w.onDeath(*pallid, *w.player(), h.now);
        h.run(2000);
        CHECK(find(w, 16431) != nullptr, "a Cracked Necrotic Crystal is left behind");
        CHECK(count(w, 16383) == 0, "its Flameshockers die with it (%d)", count(w, 16383));
        CHECK(!w.scourgeCityActive(1), "the Stormwind attack is over");
        const uint32_t nextSw = w.savedVariables_[171519];
        CHECK(nextSw >= (uint32_t)(unixNow + 45 * 60) && nextSw <= (uint32_t)(unixNow + 60 * 60 + 120),
              "the next Stormwind attack is rolled 45-60 minutes out (%u)", nextSw);
        (void)pallidGuid;
    }
    printf("\n== the Pallid Horror in Undercity ==\n");
    w.savedVariables_[171497] = (uint32_t)unixNow - 10;   // Undercity due now
    goTo(1659.2f + 15.0f, 265.988f, -62.1788f);          // the Trade Quarter spot
    h.run(3000);
    pallid = find(w, 16394);
    if (!pallid) pallid = find(w, 16382);
    CHECK(pallid != nullptr, "a Pallid Horror / Patchwork Terror stands in Undercity");
    CHECK(w.scourgeCityActive(0), "Undercity is attacked");
    if (pallid) {
        w.onDeath(*pallid, *w.player(), h.now);
        h.run(2000);
        CHECK(find(w, 16531) != nullptr, "a Faint Necrotic Crystal is left behind");
        CHECK(count(w, 16383) == 0, "its Flameshockers die with it (%d)", count(w, 16383));
        const uint32_t nextUc = w.savedVariables_[171497];
        CHECK(nextUc >= (uint32_t)(unixNow + 45 * 60) && nextUc <= (uint32_t)(unixNow + 60 * 60 + 120),
              "the next Undercity attack is rolled 45-60 minutes out (%u)", nextUc);
    }

    // stage 5: Sever in Shadowfang Keep, level 60 only, dead for the instance save once killed
    printf("\n== Sever in Shadowfang Keep (event 81) ==\n");
    {
        const WorldData::ScourgeSpawn* severSpawn = nullptr;
        for (const auto& sp : data.scourgeSpawns) if (sp.event == 81 && sp.entry == 14682) severSpawn = &sp;
        CHECK(severSpawn != nullptr, "Sever's spawn is in SCIN");
        if (severSpawn) {
            w.profiles_[0].mapId = 33;
            w.inst_.map = 33;
            goTo(severSpawn->x + 10.0f, severSpawn->y, severSpawn->z);
            h.run(2000);
            Entity* sever = find(w, 14682);
            CHECK(sever != nullptr && w.scourgeBossUp(14682), "Sever stands in Shadowfang Keep at 60");
            if (sever) {
                CHECK(w.hasAuraFrom(*sever, 28126), "he wears his template aura (Spirit Particles)");
                CHECK(sever->level == 25, "he is level 25 as dumped (%u)", sever->level);
            }
            w.player()->level = 59;
            h.run(2500);
            CHECK(find(w, 14682) == nullptr && !w.scourgeBossUp(14682), "at 59 he is not there");
            goTo(severSpawn->x + 10.0f, severSpawn->y, severSpawn->z);   // back to 60
            h.run(2000);
            sever = find(w, 14682);
            CHECK(sever != nullptr, "at 60 again he stands there");
            if (sever) {
                w.onDeath(*sever, *w.player(), h.now);
                h.run(2000);
                CHECK(!w.scourgeBossUp(14682), "killed, he is struck off");
                bool locked = false;
                for (uint32_t e : w.instanceDone_[33]) if (e == 14682) locked = true;
                CHECK(locked, "the kill is recorded for this instance save");
                goTo(severSpawn->x + 400.0f, severSpawn->y, severSpawn->z);
                goTo(severSpawn->x + 10.0f, severSpawn->y, severSpawn->z);
                h.run(2000);
                CHECK(find(w, 14682) == nullptr, "he does not come back in the same instance save");
                w.instanceDone_[33].clear();   // a fresh instance
                h.run(2000);
                CHECK(find(w, 14682) != nullptr, "a fresh instance brings him back");
            }
            // Balzaphon in Stratholme, the same machinery on another map
            const WorldData::ScourgeSpawn* balSpawn = nullptr;
            for (const auto& sp : data.scourgeSpawns) if (sp.event == 81 && sp.entry == 14684) balSpawn = &sp;
            if (balSpawn) {
                w.profiles_[0].mapId = 329;
                w.inst_.map = 329;
                goTo(balSpawn->x + 10.0f, balSpawn->y, balSpawn->z);
                h.run(2000);
                CHECK(find(w, 14684) != nullptr && w.scourgeBossUp(14684), "Balzaphon stands in Stratholme");
                CHECK(find(w, 14682) == nullptr, "Sever is gone with the map change");
            }
            w.profiles_[0].mapId = 0;
            w.inst_.map = 0;
        }
    }
    return fails ? 1 : 0;
}
