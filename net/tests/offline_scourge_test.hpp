// Parity scripts: the Scourge Invasion stages 1-4 and 6 (vMaNGOS HardcodedEvents::ScourgeInvasionEvent +
// scripts/world/scourge_invasion.cpp). ONLY_SCOURGE=1 ./offline_spells_test data/offline_ek.w3do
// Included by offline_spells_test.cpp after its Harness / CHECK helpers.
#pragma once
#include <ctime>
#include <memory>
#define SCO_HARNESS(h) auto h##_box = std::make_unique<Harness>(); Harness& h = *h##_box

static int scourgeTests(const WorldData& data) {
    std::string err;
    printf("\n== the Scourge Invasion: the pack ==\n");
    CHECK(data.scourgeSpawns.size() == 2536, "SCIN carries the zones and the Argent Dawn (%zu)", data.scourgeSpawns.size());
    int perEvent[6] = {0, 0, 0, 0, 0, 0};
    int argentEvent[5] = {0, 0, 0, 0, 0};   // 17 quest set, 96 / 97 / 98 victory tiers, 99 done
    for (const auto& sp : data.scourgeSpawns) {
        if (sp.event >= 90 && sp.event <= 95) ++perEvent[sp.event - 90];
        if (sp.event == 17) ++argentEvent[0];
        if (sp.event >= 96 && sp.event <= 99) ++argentEvent[sp.event - 95];
    }
    CHECK(perEvent[0] == 510 && perEvent[1] == 540 && perEvent[2] == 360 && perEvent[3] == 359 &&
          perEvent[4] == 350 && perEvent[5] == 353,
          "per zone (%d %d %d %d %d %d)", perEvent[0], perEvent[1], perEvent[2], perEvent[3], perEvent[4], perEvent[5]);
    CHECK(argentEvent[0] == 29 && argentEvent[1] == 7 && argentEvent[2] == 7 && argentEvent[3] == 7 &&
          argentEvent[4] == 14,
          "Argent spawns per event (%d %d %d %d %d)", argentEvent[0], argentEvent[1], argentEvent[2],
          argentEvent[3], argentEvent[4]);
    for (const auto& sp : data.scourgeSpawns)
        if (sp.event == 17)
            CHECK(sp.entry == 16241 || sp.entry == 16255 || sp.entry == 16281 || sp.entry == 16285 ||
                  sp.entry == 16359 || sp.entry == 16361 || sp.entry == 16478 || sp.entry == 16494 ||
                  sp.entry == 16786 || sp.entry == 16787,
                  "event 17 carries only the Argent Dawn quest set (%u)", sp.entry);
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

    // stage 4: the Argent Dawn emissaries and champions
    for (uint32_t e : {16285u, 16359u, 16384u, 16395u, 16433u, 16434u, 16435u, 16436u, 16786u, 16787u})
        CHECK(data.creature(e) != nullptr, "creature %u is in the pack", e);
    CHECK(data.gameObject(181256) != nullptr, "the Argent Dawn Banner is in the pack");
    for (uint32_t s : {28319u, 28320u, 28321u, 30088u, 30089u, 30090u})
        CHECK(data.spellInfo(s) != nullptr, "spell %u is in the pack", s);
    for (uint32_t i : {23194u, 23195u, 23196u})
        CHECK(data.item(i) != nullptr, "Mark of the Dawn %u is in the pack", i);
    for (uint32_t t : {12109u, 12176u, 12198u, 12201u, 12203u, 12205u, 12207u, 12398u, 12434u, 12476u, 12477u, 12478u})
        CHECK(data.texts.count(t) != 0, "text %u is in the pack", t);
    for (uint32_t t : {8434u, 8471u, 8480u, 8481u, 8482u, 8483u, 8484u, 8486u, 8525u, 8526u, 8527u,
                       8551u, 8554u, 8555u, 8573u, 8593u, 8594u})
        CHECK(data.npcTexts.count(t) != 0, "npc text %u is in the pack", t);
    {
        // the champions' one DB menu, its three entry-gated options and their scripts, as dumped
        for (uint32_t e : {16384u, 16395u, 16433u, 16434u, 16435u, 16436u}) {
            auto gm = data.gossipMenuOf.find(e);
            CHECK(gm != data.gossipMenuOf.end() && gm->second == 7230, "champion %u's gossip menu is 7230", e);
        }
        auto go = data.gossipOptions.find(7230);
        CHECK(go != data.gossipOptions.end() && go->second.size() == 3, "menu 7230 has its three options");
        if (go != data.gossipOptions.end())
            for (const auto& o : go->second)
                CHECK((o.script == 72301 && o.condition == 7200) || (o.script == 72302 && o.condition == 7201) ||
                      (o.script == 72303 && o.condition == 7202),
                      "option script %u under condition %u", o.script, o.condition);
        for (uint32_t c : {7200u, 7201u, 7202u}) {
            auto cd = data.conditions.find(c);
            CHECK(cd != data.conditions.end() && cd->second.type == 16, "condition %u is source-entry", c);
        }
    }

    // stage 6: the event quests and their Argent Dawn givers/enders
    for (uint32_t e : {16241u, 16255u, 16281u, 16361u, 16478u, 16494u})
        CHECK(data.creature(e) != nullptr, "quest NPC %u is in the pack", e);
    for (uint32_t e : {16241u, 16255u, 16281u, 16361u})
        CHECK(data.creatureEquipment.count(e) != 0, "quest NPC %u carries his equipment", e);
    {
        const uint32_t kQuests[] = {9085, 9094, 9153, 9154, 9247, 9292, 9295, 9299, 9300, 9301, 9302, 9304,
                                    9310, 9317, 9318, 9320, 9321, 9333, 9334, 9335, 9336, 9337, 9341, 9343};
        for (uint32_t q : kQuests)
            CHECK(data.quest(q) != nullptr, "event quest %u is in the pack", q);
        CHECK(data.quest(9303) == nullptr, "quest 9303 has no row in the dump, so it is not invented");
        const QuestDef* under = data.quest(9153);
        CHECK(under && under->givers == std::vector<uint32_t>{16361} &&
              under->enders == std::vector<uint32_t>{16361} && under->reqItem[0] == 22484 &&
              under->reqItemCount[0] == 10 && under->choiceItem[0] == 23123 && under->choiceCount[0] == 2,
              "Under the Shadow: Helleran, ten runes, the oil/stone choice");
        const QuestDef* shadows = data.quest(9085);
        CHECK(shadows && shadows->prev == std::vector<int32_t>{9153} && shadows->killEntry[0] == 16143 &&
              shadows->killCount[0] == 1, "Shadows of Doom follows it and wants a Shadow of Doom");
        const QuestDef* gloves = data.quest(9094);
        CHECK(gloves && (gloves->flags & kQuestRepeatable) && gloves->prev == std::vector<int32_t>{9153} &&
              gloves->givers == std::vector<uint32_t>{16786} && gloves->reqItemCount[0] == 30 &&
              gloves->races == 77, "the gloves turn-in is repeatable, Alliance, thirty runes");
        const QuestDef* tabard = data.quest(9343);
        CHECK(tabard && tabard->givers == std::vector<uint32_t>{16787} && tabard->rewItem[0] == 22999 &&
              tabard->races == 178, "the Horde tabard comes from the Outfitter");
        const QuestDef* chapel = data.quest(9154);
        CHECK(chapel && chapel->enders == std::vector<uint32_t>{16281} && chapel->srcItem == 22595,
              "Light's Hope Chapel ends at the Keeper with its announcement");
        const QuestDef* crystal = data.quest(9292);
        CHECK(crystal && crystal->givers == std::vector<uint32_t>{16431} &&
              crystal->enders == std::vector<uint32_t>{16478}, "the cracked crystal quest runs crystal to Orrin");
        // the letters begin their quests, and the Keeper's answers come by mail
        for (auto [quest, item] : {std::pair{9247u, 22723u}, {9295u, 22977u}, {9299u, 22972u}, {9300u, 22974u},
                                   {9301u, 22970u}, {9302u, 22973u}, {9304u, 22975u}}) {
            auto it = data.questStartItem.find(quest);
            CHECK(it != data.questStartItem.end() && it->second == item,
                  "item %u begins quest %u", item, quest);
            const QuestDef* q = data.quest(quest);
            CHECK(q && q->enders == std::vector<uint32_t>{16281}, "quest %u ends at the Keeper", quest);
        }
        auto mail = data.questMail.find(9154);
        CHECK(mail != data.questMail.end() && mail->second.mailTemplate == 171,
              "Light's Hope Chapel mails the Keeper's letter");
        auto mailLoot = data.mailLoot.find(171);
        CHECK(mailLoot != data.mailLoot.end() && mailLoot->second.size() == 1 &&
              mailLoot->second[0].item == 22723, "and the letter is in that mail");
        for (uint32_t q : {9295u, 9299u, 9300u, 9301u, 9302u, 9304u}) {
            auto m = data.questMail.find(q);
            CHECK(m != data.questMail.end() && m->second.delaySecs == 21600,
                  "quest %u's thank-you letter comes six hours later", q);
        }
        // every reward / required item the quests name is in the pack
        for (uint32_t qid : kQuests) {
            const QuestDef* q = data.quest(qid);
            if (!q) continue;
            for (uint32_t it : q->reqItem) if (it) CHECK(data.item(it) != nullptr, "quest %u item %u", qid, it);
            for (uint32_t it : q->choiceItem) if (it) CHECK(data.item(it) != nullptr, "quest %u choice %u", qid, it);
            for (uint32_t it : q->rewItem) if (it) CHECK(data.item(it) != nullptr, "quest %u reward %u", qid, it);
            if (q->srcItem) CHECK(data.item(q->srcItem) != nullptr, "quest %u source %u", qid, q->srcItem);
        }
        // the front-line letters drop from the camp minions and the Flameshockers alike, at 1%
        for (uint32_t lid : {16141u, 16298u, 16299u, 16383u}) {
            const LootTable* lt = data.lootTable(lid);
            int letters = 0;
            if (lt) for (const LootItem& li : lt->items)
                if (li.item >= 22970 && li.item <= 22977 && li.chance == 100) ++letters;
            CHECK(letters == 6, "loot %u carries the six front-line letters (%d)", lid, letters);
        }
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
    // stage 4: the emissary's gossip, the victory tiers, the end of the invasion
    printf("\n== the Argent Emissary ==\n");
    uint32_t gossipText = 0;
    std::vector<uint32_t> gossipOptIds;
    h.session.setSink([&](uint16_t op, const Bytes& b) {
        if (op == 0x17D && b.size() >= 16) {   // SMSG_GOSSIP_MESSAGE
            gossipText = b[8] | b[9] << 8 | b[10] << 16 | (uint32_t)b[11] << 24;
            gossipOptIds.clear();
            size_t o = 12;
            const uint32_t n = b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24; o += 4;
            for (uint32_t i = 0; i < n && o + 6 <= b.size(); ++i) {
                gossipOptIds.push_back(b[o] | b[o + 1] << 8 | b[o + 2] << 16 | (uint32_t)b[o + 3] << 24);
                o += 6;
                while (o < b.size() && b[o]) ++o;
                ++o;
            }
        }
        h.gs.handle(op, b, h.now);
    });
    auto argentSpawn = [&](int event, uint32_t entry) -> const WorldData::ScourgeSpawn* {
        for (const auto& sp : data.scourgeSpawns)
            if (sp.event == event && sp.entry == entry && !sp.isGo && sp.map == 0) return &sp;
        return nullptr;
    };
    auto goArgent = [&](int event, uint32_t entry) {
        const auto* sp = argentSpawn(event, entry);
        CHECK(sp != nullptr, "an Argent spawn for event %d entry %u on the Eastern Kingdoms", event, entry);
        if (sp) goTo(sp->x + 5.0f, sp->y, sp->z);
        return sp;
    };
    w.savedVariables_[17000] = 49;              // victories: no champion tier yet
    w.savedVariables_[17000 + 90] = 2;          // Winterspring: two necropolises remain
    CHECK(w.scourgeArgentTier() == 0, "at 49 victories no tier stands");
    CHECK(w.scourgeWorldState(2219) == 49 && w.scourgeWorldState(2284) == 2 && w.scourgeWorldState(2282) == 0,
          "the world-state counts (won %u, Winterspring %u, Plaguelands %u)",
          w.scourgeWorldState(2219), w.scourgeWorldState(2284), w.scourgeWorldState(2282));
    goArgent(17, 16285);
    Entity* emissary = find(w, 16285);
    CHECK(emissary != nullptr, "the Argent Emissary stands in the capital");
    if (emissary) {
        const uint64_t eg = emissary->guid;
        h.session.argentHelloForTest(eg);
        h.session.flushForTest();
        CHECK(gossipText == 8434 && gossipOptIds.size() == 4 && gossipOptIds[0] == 34001 &&
              gossipOptIds[3] == 34004, "his hello is text 8434 with the four questions (%u, %zu opts)",
              gossipText, gossipOptIds.size());
        CHECK(h.session.argentSelectForTest(eg, 34001, h.now), "what's happening");
        h.session.flushForTest();
        CHECK(gossipText == 8471 && gossipOptIds.size() == 1 && gossipOptIds[0] == 34005,
              "answered with text 8471 and the way back (%u)", gossipText);
        CHECK(h.session.argentSelectForTest(eg, 34005, h.now), "another question");
        h.session.flushForTest();
        CHECK(gossipText == 8434, "back at the hello (%u)", gossipText);
        CHECK(h.session.argentSelectForTest(eg, 34003, h.now), "where are we battling");
        h.session.flushForTest();
        CHECK(gossipText == 8573 && gossipOptIds.size() == 7 && gossipOptIds[0] == 34010 &&
              gossipOptIds[6] == 34005, "the zone menu, upstream's order (%u, %zu opts)",
              gossipText, gossipOptIds.size());
        CHECK(h.session.argentSelectForTest(eg, 34006, h.now), "Winterspring, still attacked");
        h.session.flushForTest();
        CHECK(gossipText == 8480 && gossipOptIds.size() == 1 && gossipOptIds[0] == 34003,
              "its remaining count is quoted (%u)", gossipText);
        CHECK(h.session.argentSelectForTest(eg, 34011, h.now), "the Eastern Plaguelands, won");
        h.session.flushForTest();
        CHECK(gossipText == 8481, "free of Scourge (%u)", gossipText);
        CHECK(h.session.argentSelectForTest(eg, 34004, h.now), "how many battles have we won");
        h.session.flushForTest();
        CHECK(gossipText == 8551 || gossipText == 8554 || gossipText == 8555,
              "one of the three random answers (%u)", gossipText);
    }
    // level 60 only, like the rest of the event
    w.player()->level = 59;
    h.run(2500);
    CHECK(count(w, 16285) == 0, "at 59 the emissary is not there");
    w.player()->level = 60;
    h.run(2500);
    CHECK(count(w, 16285) >= 1, "at 60 he stands again");

    // stage 6: the Argent Dawn quest set stands while the invasion runs
    printf("\n== the event quests ==\n");
    auto offered = [&](uint32_t entry, uint32_t quest) {
        const auto v = w.questsOfferedBy(entry, false);
        return std::find(v.begin(), v.end(), quest) != v.end();
    };
    goArgent(17, 16361);
    CHECK(count(w, 16361) >= 1, "Commander Helleran stands at Light's Hope");
    goArgent(17, 16281);
    CHECK(count(w, 16281) >= 1, "the Keeper of the Rolls stands beside him");
    goArgent(17, 16241);
    CHECK(count(w, 16241) >= 1, "an Argent Recruiter stands in the capital");
    CHECK(offered(16241, 9154) && offered(16255, 9154), "recruiters and scouts send you to Light's Hope");
    goArgent(17, 16786);
    CHECK(count(w, 16786) >= 1, "the Quartermaster stands while the invasion runs, not only after it");
    CHECK(offered(16361, 9153) && !offered(16361, 9085),
          "Helleran offers Under the Shadow, and Shadows of Doom only after it");
    CHECK(!offered(16786, 9317), "the rune turn-ins wait for Under the Shadow too");
    CHECK(w.acceptQuest(9153, h.now), "Under the Shadow is taken");
    CHECK(!w.questComplete(9153), "and is not complete without the runes");
    w.addItemToPlayerForTest(22484, 10, h.now);
    w.refreshQuestItems();
    CHECK(w.questComplete(9153), "ten Necrotic Runes complete it");
    w.setQuestState({}, {9153});
    CHECK(offered(16361, 9085), "with it done, Helleran offers Shadows of Doom");
    CHECK(offered(16786, 9317) && offered(16786, 9094) && offered(16786, 9341),
          "and the Quartermaster opens his turn-ins");
    CHECK(w.questBlock(*data.quest(9334)) == World::QuestRace,
          "the Outfitter's Horde turn-in is not for a human");
    CHECK(offered(16431, 9292), "the cracked crystal offers its quest");
    CHECK(w.questBlock(*data.quest(9310)) == World::QuestRace,
          "the faint crystal's quest is the Horde's, as dumped");
    w.setQuestState({}, {});

    printf("\n== the champions at 50, 100 and 150 victories ==\n");
    auto championMark = [&](uint32_t entry, uint32_t wantText, uint32_t wantItem, const char* what) {
        Entity* champ = find(w, entry);
        CHECK(champ != nullptr, "%s stands his post", what);
        if (!champ) return;
        const uint64_t cg = champ->guid;
        CHECK(h.session.dbGossipHelloForTest(cg, *champ, h.now), "%s opens his menu", what);
        h.session.flushForTest();
        CHECK(gossipText == wantText && gossipOptIds.size() == 1,
              "%s greets with text %u and one option (%u, %zu)", what, wantText, gossipText, gossipOptIds.size());
        const uint32_t before = w.countPlayerItem(wantItem);
        CHECK(h.session.dbGossipSelectForTest(cg, *champ, 0, h.now), "asking %s for his mark", what);
        h.run(2000);
        CHECK(w.countPlayerItem(wantItem) == before + 3, "%s hands over three of item %u (%u -> %u)",
              what, wantItem, before, w.countPlayerItem(wantItem));
    };
    goArgent(96, 16395);
    CHECK(count(w, 16395) == 0, "at 49 victories no Paladin yet");
    w.savedVariables_[17000] = 50;
    CHECK(w.scourgeArgentTier() == 96, "at 50 the first tier stands");
    h.run(2500);
    championMark(16395, 8526, 23195, "the Argent Dawn Paladin");
    goArgent(96, 16384);
    championMark(16384, 8527, 23194, "the Argent Dawn Initiate");
    w.savedVariables_[17000] = 100;
    CHECK(w.scourgeArgentTier() == 97, "at 100 the second tier stands");
    goArgent(97, 16433);
    CHECK(count(w, 16395) == 0 && count(w, 16384) == 0, "the first tier has left");
    championMark(16433, 8525, 23196, "the Argent Dawn Crusader");
    w.savedVariables_[17000] = 150;
    CHECK(w.scourgeArgentTier() == 98, "at 150 the last tier stands");
    goArgent(98, 16434);
    CHECK(count(w, 16433) == 0, "the second tier has left");
    championMark(16434, 8525, 23196, "the Argent Dawn Champion");
    goArgent(99, 16786);
    CHECK(count(w, 16786) >= 1, "the Argent Quartermaster remains");
    CHECK(countGo(w, 181256) >= 1, "under his Argent Dawn Banner");

    printf("\n== 150 victories: the invasion is done ==\n");
    goArgent(17, 16285);
    CHECK(count(w, 16285) == 0 && count(w, 16359) == 0, "the emissaries have gone home");
    w.scourgeCheck(h.now, unixNow);
    active = 0;
    for (int z = 0; z < 6; ++z) if (w.scourgeZoneActive(z)) ++active;
    CHECK(active == 0, "no zone is attacked any more (%d)", active);
    int left = 0;
    for (int z = 0; z < 6; ++z) left += (int)w.scourgeRemaining(z);
    CHECK(left == 0, "no necropolises remain anywhere (%d)", left);
    w.savedVariables_[171519] = (uint32_t)unixNow - 10;   // Stormwind would be due
    goTo(-8578.15f + 15.0f, 886.382f, 87.3148f);
    h.run(3000);
    CHECK(find(w, 16394) == nullptr && find(w, 16382) == nullptr, "no Pallid Horror comes to Stormwind");
    CHECK(!w.scourgeCityActive(1), "the city attacks are over");
    return fails ? 1 : 0;
}
