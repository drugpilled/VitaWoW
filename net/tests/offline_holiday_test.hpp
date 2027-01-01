// WoWVita: the holidays (vMaNGOS game_event, net/offline/offline_events.cpp) - ONLY_HOLIDAYS=1. Included by
// offline_spells_test.cpp after its Harness / CHECK helpers.
#pragma once
#include <memory>
#include "offline/offline_events.hpp"

static LocalTime holidayClock(int y, int mo, int d, int h, int mi) {
    LocalTime t;
    t.year = y; t.month = mo; t.day = d; t.hour = h; t.minute = mi;
    t.wday = weekdayOf(y, mo, d);
    return t;
}

static bool holidayRuns(const WorldData& data, uint16_t id, const LocalTime& t) {
    const auto on = activeGameEvents(data.gameEvents, t);
    return std::find(on.begin(), on.end(), id) != on.end();
}

static int holidayTests(const WorldData& data) {
    printf("\n== Holidays: the calendar ==\n");
    // the date arithmetic
    CHECK(daysFromCivil(1970, 1, 1) == 0 && daysFromCivil(2000, 3, 1) == 11017, "days from 1970");
    CHECK(weekdayOf(2026, 12, 17) == 4 && weekdayOf(2026, 12, 20) == 0 && weekdayOf(2027, 1, 1) == 5, "weekdays (Thursday, Sunday, Friday)");
    int m = 0, d = 0;
    easterSunday(2024, m, d); CHECK(m == 3 && d == 31, "Easter 2024: March 31 (%d/%d)", m, d);
    easterSunday(2026, m, d); CHECK(m == 4 && d == 5, "Easter 2026: April 5 (%d/%d)", m, d);
    easterSunday(2027, m, d); CHECK(m == 3 && d == 28, "Easter 2027: March 28 (%d/%d)", m, d);
    CHECK(chineseNewYear(2026, m, d) && m == 2 && d == 17, "Chinese New Year 2026: February 17");
    CHECK(chineseNewYear(2027, m, d) && m == 2 && d == 6, "Chinese New Year 2027: February 6");
    CHECK(!chineseNewYear(1999, m, d), "outside the table: no date");

    // the pack's calendar
    CHECK(data.gameEvents.size() >= 15, "the pack has the holidays (%zu events)", data.gameEvents.size());
    if (data.gameEvents.empty()) { printf("  (no GEVT in this pack: the rest skipped)\n"); return fails ? 1 : 0; }
    CHECK(holidayRuns(data, 2, holidayClock(2026, 12, 17, 12, 0)), "Winter Veil runs on December 17");
    CHECK(holidayRuns(data, 2, holidayClock(2027, 1, 2, 12, 0)), "... and over New Year (January 2)");
    CHECK(!holidayRuns(data, 2, holidayClock(2027, 1, 5, 12, 0)), "... not on January 5");
    CHECK(!holidayRuns(data, 2, holidayClock(2026, 12, 15, 12, 0)), "... nor December 15");
    CHECK(holidayRuns(data, 21, holidayClock(2026, 12, 25, 8, 0)) && !holidayRuns(data, 21, holidayClock(2026, 12, 24, 8, 0)),
          "the Winter Veil gifts from Christmas Day");
    CHECK(holidayRuns(data, 12, holidayClock(2026, 10, 25, 12, 0)) && !holidayRuns(data, 12, holidayClock(2026, 11, 3, 12, 0)),
          "Hallow's End: October 25 yes, November 3 no");
    CHECK(holidayRuns(data, 7, holidayClock(2027, 2, 10, 12, 0)), "Lunar Festival 2027 by the Chinese New Year (February 10)");
    CHECK(!holidayRuns(data, 7, holidayClock(2027, 1, 25, 12, 0)), "... not on the database's fixed date (January 25)");
    CHECK(holidayRuns(data, 28, holidayClock(2026, 4, 5, 12, 0)) && holidayRuns(data, 28, holidayClock(2026, 4, 6, 12, 0)) &&
          !holidayRuns(data, 28, holidayClock(2026, 4, 8, 12, 0)), "Noblegarden: Easter Sunday and Monday");
    CHECK(holidayRuns(data, 41, holidayClock(2027, 7, 4, 22, 5)), "July 4th on the 4th of July (the database said June)");
    // the Darkmoon Faire (vMaNGOS: built Friday to Sunday before the month's first Monday, then a week; Elwynn in odd months)
    CHECK(holidayRuns(data, 23, holidayClock(2026, 12, 5, 12, 0)), "December 2026: the Faire is being built in Elwynn on the 5th");
    CHECK(holidayRuns(data, 4, holidayClock(2026, 12, 7, 12, 0)) && holidayRuns(data, 4, holidayClock(2026, 12, 13, 23, 0)),
          "... and runs from Monday the 7th to Sunday the 13th");
    CHECK(!holidayRuns(data, 4, holidayClock(2026, 12, 14, 12, 0)) && !holidayRuns(data, 5, holidayClock(2026, 12, 9, 12, 0)),
          "... over on the 14th; not in Mulgore");
    CHECK(holidayRuns(data, 5, holidayClock(2027, 1, 6, 12, 0)), "January 2027: Mulgore (first Monday the 4th)");
    // the fireworks and the goblets: New Year's Eve evening
    CHECK(holidayRuns(data, 34, holidayClock(2026, 12, 31, 23, 5)), "New Year's Eve");
    CHECK(holidayRuns(data, 6, holidayClock(2026, 12, 31, 23, 5)) && !holidayRuns(data, 6, holidayClock(2026, 12, 31, 23, 15)),
          "fireworks the first 10 minutes of the hour");
    CHECK(holidayRuns(data, 39, holidayClock(2026, 12, 31, 23, 15)) && !holidayRuns(data, 39, holidayClock(2026, 12, 31, 23, 5)),
          "the toasting goblets after them");
    CHECK(!holidayRuns(data, 6, holidayClock(2026, 12, 31, 12, 5)), "no fireworks at noon");
    CHECK(!holidayRuns(data, 6, holidayClock(2026, 11, 20, 23, 5)), "nor without a celebration");
    // the weekly Stranglethorn Fishing Extravaganza (Sundays 2 - 4 PM)
    CHECK(holidayRuns(data, 15, holidayClock(2026, 12, 20, 15, 0)) && !holidayRuns(data, 15, holidayClock(2026, 12, 19, 15, 0)) &&
          !holidayRuns(data, 15, holidayClock(2026, 12, 20, 17, 0)), "the fishing tournament: Sunday 3 PM yes; Saturday, 5 PM no");

    printf("\n== Holidays: what they gate ==\n");
    size_t gatedC = 0, gatedG = 0, negC = 0;
    for (int16_t e : data.spawnEvent) { gatedC += e > 0; negC += e < 0; }
    for (int16_t e : data.goSpawnEvent) gatedG += e > 0;
    CHECK(gatedC > 300 && gatedG > 5000, "holiday spawns (%zu creatures, %zu objects; %zu creatures away while one runs)", gatedC, gatedG, negC);
    CHECK(!data.questEvent.empty(), "holiday quests (%zu by game_event_quest)", data.questEvent.size());

    std::string err;
    removeSave("/tmp/w3d_offline_spells/holidays.w3d");
    auto hbox = std::make_unique<Harness>(); Harness& h = *hbox; h.party = false;
    LocalTime veil = holidayClock(2026, 12, 20, 22, 0);   // (Winter Veil; no fireworks, no Faire)
    setGameEventClockForTest(&veil);
    CharCreateInfo ci; ci.name = "Merrymaker"; ci.race = 1; ci.cls = 1;
    if (!h.start(data, "/tmp/w3d_offline_spells/holidays.w3d", err, -1, &ci)) { printf("start: %s\n", err.c_str()); setGameEventClockForTest(nullptr); return 1; }
    World& w = h.session.world(); h.run(1500);
    CHECK(w.gameEventActive(2) && w.holidayActive(141), "logged in on December 20: Winter Veil runs (holiday 141)");
    CHECK(!w.gameEventActive(12), "... Hallow's End does not");
    // a quest only the event offers
    uint32_t veilQuest = 0, otherQuest = 0;
    for (const auto& [q, ev] : data.questEvent) {
        if (ev == 21 && !veilQuest && data.quest(q)) veilQuest = q;
        if (ev == 12 && !otherQuest && data.quest(q)) otherQuest = q;
    }
    if (otherQuest) CHECK(!w.questEventOpen(otherQuest) && w.questBlock(*data.quest(otherQuest)) != World::QuestOk,
                          "a Hallow's End quest (%u) is not offered in December", otherQuest);
    // a Winter Veil creature on the player's continent: there while it runs, gone once it ends
    uint32_t idx = UINT32_MAX;
    for (uint32_t i = 0; i < data.spawns.size() && i < data.spawnEvent.size(); ++i) {
        const Spawn& sp = data.spawns[i];
        if (data.spawnEvent[i] == 2 && (sp.map == 0xFFFF ? data.mapId : sp.map) == w.currentMap() && !sp.hidden && !sp.disabled && data.creature(sp.entry)) { idx = i; break; }
    }
    CHECK(idx != UINT32_MAX, "a Winter Veil creature on this continent");
    if (idx != UINT32_MAX) {
        const Spawn& sp = data.spawns[idx];
        Entity* p = w.player();
        p->x = sp.x - 3; p->y = sp.y; p->z = sp.z; p->o = 0;
        h.gs.mover.reset(p->x, p->y, p->z, p->o, h.now);
        h.run(3000);
        const uint64_t guid = 0xF130000000000000ull | ((uint64_t)(data.creature(sp.entry)->entry & 0xFFFFFF) << 24) | (uint64_t)(idx + 1);
        CHECK(w.entity(guid) != nullptr, "Winter Veil: %s (%u) stands there", data.creature(sp.entry)->name.c_str(), sp.entry);
        size_t veilObjects = 0;
        for (const Entity& g : w.goPool_)
            if (g.used && g.goSpawn >= 0 && (size_t)g.goSpawn < data.goSpawnEvent.size() && data.goSpawnEvent[(size_t)g.goSpawn] == 2) ++veilObjects;
        CHECK(veilObjects > 0, "... with the decorations around it (%zu objects)", veilObjects);
        LocalTime feb = holidayClock(2027, 2, 1, 12, 0);   // (nothing runs)
        setGameEventClockForTest(&feb);
        h.run(31000);
        CHECK(!w.gameEventActive(2), "February 1: Winter Veil is over");
        CHECK(w.entity(guid) == nullptr, "... and its creature is gone");
        size_t left = 0;
        for (const Entity& g : w.goPool_)
            if (g.used && g.goSpawn >= 0 && (size_t)g.goSpawn < data.goSpawnEvent.size() && data.goSpawnEvent[(size_t)g.goSpawn] == 2) ++left;
        CHECK(left == 0, "... and its decorations (%zu left)", left);
        if (veilQuest) CHECK(!w.questEventOpen(veilQuest), "... and the gift quest (%u) is no longer offered", veilQuest);
        g_realm.holidays = false;
        setGameEventClockForTest(&veil);
        h.run(31000);
        CHECK(!w.gameEventActive(2) && w.entity(guid) == nullptr, "Holidays off: no Winter Veil even in December");
        g_realm.holidays = true;
        h.run(31000);
        CHECK(w.gameEventActive(2) && w.entity(guid) != nullptr, "Holidays on again: it is back");
    }
    {   // the Lunar Festival: a rocket gives the Lunar Fireworks credit; fireworks at Omen's launcher bring the minions, then Omen
        printf("\n== Holidays: Lunar Festival fireworks and Omen ==\n");
        Entity* p = w.player();
        auto progress = [&](uint32_t q, int k) { for (const auto& e : w.questLog_) if (e.id == q) return (int)e.kills[k]; return -1; };
        const QuestDef* lf = data.quest(8867);
        CHECK(lf != nullptr, "Lunar Fireworks (8867) is in the pack");
        if (lf) {
            w.forceQuestForTest(8867);
            for (int i = 0; i < 8; ++i) CHECK(w.launchFirework(*p, 15879, nullptr, h.now), "a Small Blue Rocket goes up (%d)", i + 1);
            CHECK(progress(8867, 0) == 8, "eight firework credits (%d)", progress(8867, 0));
            w.launchFirework(*p, 15872, nullptr, h.now); w.launchFirework(*p, 15911, nullptr, h.now);
            CHECK(progress(8867, 1) == 2 && w.questComplete(8867), "two cluster credits: the quest is complete");
        }
        CHECK(!w.launchFirework(*p, 68, nullptr, h.now), "a guard is no firework");
        CHECK(data.creature(15467) != nullptr, "Omen's template is in the pack");
        h.run(4000);
        for (int i = 0; i < 2; ++i) w.omenFireworkLaunch(*p, h.now);
        CHECK(!w.gameEventActive(43), "two fireworks at his launcher: nothing yet");
        w.omenFireworkLaunch(*p, h.now);
        CHECK(w.gameEventActive(43), "the third: the Minions of Omen come");
        h.run(31000);
        CHECK(w.gameEventActive(43), "... and stay when the calendar is looked at again");
        for (int i = 3; i < 20; ++i) w.omenFireworkLaunch(*p, h.now);
        Entity* omen = w.omen_.guid ? w.entity(w.omen_.guid) : nullptr;
        CHECK(omen && omen->entry == 15467 && omen->alive() && w.omen_.alive, "the twentieth: Omen rises");
        if (omen) {   // (he rises in Moonglade; this character stands elsewhere: brought beside it, or the far creature leaves the pool)
            const uint64_t og = omen->guid;
            omen->x = omen->homeX = p->x + 5; omen->y = omen->homeY = p->y; omen->z = omen->homeZ = p->z;
            omen->reactState = 0;
            const bool blessing = data.quest(8868) != nullptr;
            CHECK(blessing, "Elune's Blessing (8868) is in the pack");
            if (blessing) w.forceQuestForTest(8868);
            omen->hp = 0; omen->dead = true;
            h.run(500);
            for (int i = 0; i < 30 && blessing && !w.questComplete(8868); ++i) { p->hp = (int32_t)p->maxHp; h.run(500); }
            if (blessing) CHECK(w.questComplete(8868), "Omen's Moonlight: standing in Elune's Blessing completes the quest");
            CHECK(w.omen_.deathDone && !w.omen_.alive && w.omen_.nextRespawnUnix > (int64_t)std::time(nullptr) + 800, "Omen dies: back in 15 minutes at the earliest");
            for (int i = 0; i < 25; ++i) w.omenFireworkLaunch(*p, h.now);
            CHECK(w.omen_.guid == og && w.entity(og) == omen, "... not before (more fireworks call no second Omen)");
            omen->despawnMs = h.now + 100;
            h.run(3000);
            CHECK(!w.gameEventActive(43) && w.omen_.guid == 0 && !w.entity(og), "his body gone: the Minions of Omen go with him");
        }
    }
    {   // the holidays' item spells (vMaNGOS Spell::EffectDummy / EffectScriptEffect)
        printf("\n== Holidays: item spells ==\n");
        Entity* p = w.player();
        if (data.spellInfo(24930)) {
            std::set<uint32_t> seen;
            for (int i = 0; i < 40; ++i) {
                w.castSpell(*p, 24930, p->guid, nullptr, h.now, true, 0); h.run(50);
                for (uint32_t c : {24924u, 24925u, 24926u, 24927u}) if (w.hasAura(*p, c)) { seen.insert(c); w.removeAurasOf(*p, c, h.now); }
            }
            CHECK(seen.size() >= 3, "Hallow's End Candy: one of the four candies each time (%zu kinds seen)", seen.size());
        }
        if (data.spellInfo(27657) && data.spellInfo(27741)) {
            w.castSpell(*p, 27741, p->guid, nullptr, h.now, true, 0); h.run(50);
            const bool had = w.hasAura(*p, 27741);
            w.castSpell(*p, 27657, p->guid, nullptr, h.now, true, 0); h.run(50);
            CHECK(had && !w.hasAura(*p, 27741), "Check end, Valentine: Love is in the Air is over, its aura goes");
        }
    }
    {   // SPELL_AURA_TRANSFORM (56): the Winter Revelers wear a race's look, costumes and Polymorph change the model, and put it back
        printf("\n== Holidays: transforms ==\n");
        Entity* p = w.player();
        auto transformOf = [&](uint32_t spell) -> uint32_t {   // (the display the aura's creature template has)
            const SpellInfo* s = data.spellInfo(spell);
            if (!s) return 0;
            for (int k = 0; k < 3; ++k)
                if (s->aura[k] == 56 && s->miscValue[k] > 0)
                    if (const CreatureTemplate* t = data.creature((uint32_t)s->miscValue[k])) return t->displayId;
            return 0;
        };
        // a Winter Reveler (15760): its creature_addon aura makes it a human / dwarf / ... reveler
        uint32_t rIdx = UINT32_MAX, rAura = 0;
        for (uint32_t i = 0; i < data.spawns.size() && rIdx == UINT32_MAX; ++i) {
            const Spawn& sp = data.spawns[i];
            if (sp.entry != 15760 || (sp.map == 0xFFFF ? data.mapId : sp.map) != w.currentMap() || i >= data.spawnExtra.size()) continue;
            auto ad = data.addons.find(data.spawnExtra[i].guid);
            if (ad == data.addons.end()) continue;
            for (uint32_t a : ad->second.auras) if (transformOf(a)) { rIdx = i; rAura = a; break; }
        }
        CHECK(rIdx != UINT32_MAX, "a Winter Reveler with its look aura on this continent");
        if (rIdx != UINT32_MAX) {
            const Spawn& sp = data.spawns[rIdx];
            p->x = sp.x - 3; p->y = sp.y; p->z = sp.z;
            h.gs.mover.reset(p->x, p->y, p->z, p->o, h.now);
            h.run(3000);
            const uint64_t guid = 0xF130000000000000ull | ((uint64_t)15760 << 24) | (uint64_t)(rIdx + 1);
            Entity* r = w.entity(guid);
            CHECK(r && r->displayId == transformOf(rAura) && r->displayId != data.creature(15760)->displayId,
                  "the Reveler wears its aura's (%u) model %u, not the white placeholder (%u)", rAura, r ? r->displayId : 0, transformOf(rAura));
            const WorldObject* cu = h.gs.objects.find(guid);
            CHECK(cu && cu->displayId() == transformOf(rAura), "... and the client has that model (%u)", cu ? cu->displayId() : 0);
        }
        // creature_addon.display_id (CADI): a spawn's own model (the Lunar Festival Revelers ...), not its template's
        CHECK(!data.addonDisplay.empty(), "the pack has the spawns' own models (%zu)", data.addonDisplay.size());
        {
            uint32_t ai = UINT32_MAX;
            for (uint32_t i = 0; i < data.spawns.size() && i < data.spawnExtra.size() && ai == UINT32_MAX; ++i) {
                const Spawn& sp = data.spawns[i];
                const CreatureTemplate* ct = data.creature(sp.entry);
                if (!ct || sp.disabled || (sp.map == 0xFFFF ? data.mapId : sp.map) != w.currentMap() || (i < data.spawnEvent.size() && data.spawnEvent[i] < 0)) continue;
                if (i < data.spawnEvent.size() && data.spawnEvent[i] > 0 && !w.gameEventActive((uint16_t)data.spawnEvent[i])) continue;
                auto ad = data.addonDisplay.find(data.spawnExtra[i].guid);
                if (ad != data.addonDisplay.end() && ad->second != ct->displayId) ai = i;
            }
            if (ai != UINT32_MAX) {
                const Spawn& sp = data.spawns[ai];
                p->x = sp.x - 3; p->y = sp.y; p->z = sp.z;
                h.gs.mover.reset(p->x, p->y, p->z, p->o, h.now);
                for (int i = 0; i < 15; ++i) { p->hp = (int32_t)p->maxHp; h.run(200); }
                const uint64_t guid = 0xF130000000000000ull | ((uint64_t)(sp.entry & 0xFFFFFF) << 24) | (uint64_t)(ai + 1);
                const Entity* c = w.entity(guid);
                const uint32_t want = data.addonDisplay.at(data.spawnExtra[ai].guid);
                CHECK(c && c->displayId == want, "creature %u (guid %u) wears its own model %u (%u)", sp.entry, data.spawnExtra[ai].guid, want, c ? c->displayId : 0);
            } else printf("  (no spawn with its own model on this continent now)\n");
        }
        // the player: a Ninja Costume (Hallow's End wand) over the native model; it goes, the model comes back
        const uint32_t native = p->displayId;
        if (const uint32_t nd = transformOf(24710)) {
            w.castSpell(*p, 24710, p->guid, nullptr, h.now, true, 0); h.run(800);
            CHECK(w.hasAura(*p, 24710) && p->displayId == nd, "Ninja Costume: the player's model is the ninja (%u)", p->displayId);
            CHECK(h.gs.selfObject() && h.gs.selfObject()->displayId() == nd, "... the client sees it");
            w.removeAurasOf(*p, 24710, h.now); h.run(800);
            CHECK(p->displayId == native && h.gs.selfObject() && h.gs.selfObject()->displayId() == native, "... and the native model when it goes (%u)", p->displayId);
        } else CHECK(false, "Ninja Costume (24710) and its creature are in the pack");
        // the Hallowed Wands: the wand's script spell picks the costume for the target's gender (a human male here)
        for (const auto& [wand, costume] : std::vector<std::pair<uint32_t, uint32_t>>{{24718, 24711}, {24717, 24708}, {24719, 24712}, {24737, 24735}}) {
            CHECK(data.spellInfo(wand) && data.spellInfo(costume) && transformOf(costume), "wand spell %u and its costume %u are in the pack", wand, costume);
            w.castSpell(*p, wand, p->guid, nullptr, h.now, true, 0); h.run(300);
            CHECK(w.hasAura(*p, costume) && p->displayId == transformOf(costume), "wand %u: the male costume %u (model %u)", wand, costume, p->displayId);
            w.removeAurasOf(*p, costume, h.now); h.run(300);
        }
        {
            std::set<uint32_t> looks;
            for (int i = 0; i < 30; ++i) {
                w.castSpell(*p, 24720, p->guid, nullptr, h.now, true, 0); h.run(200);
                if (p->displayId != native) looks.insert(p->displayId);
                for (uint32_t a : {24708u, 24711u, 24712u, 24735u, 24723u, 24732u, 24740u}) w.removeAurasOf(*p, a, h.now);
                h.run(100);
            }
            CHECK(looks.size() >= 4 && p->displayId == native, "Random Costume: a different costume each time (%zu looks)", looks.size());
        }
        // Polymorph (118) on a creature: the sheep, then the creature's own model again
        if (const uint32_t sheep = transformOf(118)) {
            Entity* c = w.summonCreature(38, p->x + 4, p->y, p->z, 0, 60000, h.now);   // (a Defias Thug: a hostile humanoid)
            CHECK(c != nullptr, "a Defias Thug to polymorph");
            if (c) {
                c->reactState = 0;
                const uint32_t own = c->displayId;
                // (Polymorph can be resisted, as upstream: cast until it lands, then prove the model)
                for (int t = 0; t < 20 && !w.hasAura(*c, 118); ++t) { w.castSpell(*p, 118, c->guid, nullptr, h.now, true, 0); h.run(300); }
                CHECK(w.hasAura(*c, 118) && c->displayId == sheep, "Polymorph: creature %u is a sheep (%u)", c->entry, c->displayId);
                w.removeAurasOf(*c, 118, h.now); h.run(300);
                CHECK(c->displayId == own, "... and itself again (%u)", c->displayId);
                c->despawnMs = h.now + 100;
            }
        }
    }
    {   // the Holly Preserver (180715): The Hero of the Day (8763) ends at it, Deeprock Salt and 5 gold for 5 Preserved Holly
        printf("\n== Holidays: the Holly Preserver ==\n");
        Entity* p = w.player();
        const QuestDef* q = data.quest(8763);
        CHECK(q != nullptr && data.gameObject(180715) != nullptr, "The Hero of the Day and the Holly Preserver are in the pack");
        if (q) {
            std::vector<uint32_t> sk = w.skillsBlob();
            sk.push_back(185u | (300u << 16)); sk.push_back(300u);
            w.setSkills(sk);
            w.forceQuestForTest(8763);
            w.addItemToPlayerForTest(8150, 1, h.now);
            p->money += 60000;
            w.setPosition(*p, -8801.03f, 643.395f, 94.2f, 0);
            h.gs.mover.reset(p->x, p->y, p->z, p->o, h.now);
            h.run(3000);
            const Entity* gp = nullptr;
            for (const Entity& g : w.goPool_) if (g.used && g.entry == 180715 && w.distance(*p, g) < 30) { gp = &g; break; }
            CHECK(gp != nullptr, "the Holly Preserver stands in Stormwind in Winter Veil");
            if (gp) {
                w.setPosition(*p, gp->x - 1.5f, gp->y, gp->z, 0);
                h.gs.mover.reset(p->x, p->y, p->z, p->o, h.now);
                h.run(500);
                const float pos[3] = {p->x, p->y, p->z};
                const std::string why = h.gs.interact(gp->guid, pos, h.now);
                h.run(800);
                CHECK(h.gs.questDialog.open() && h.gs.questDialog.quest == 8763, "using it opens The Hero of the Day ('%s', kind %d)", why.c_str(), (int)h.gs.questDialog.kind);
                if (h.gs.questDialog.kind == w3n::QuestDialog::Kind::RequestItems) {
                    CHECK(h.gs.questDialog.completable, "... the salt and the gold are there: Continue");
                    h.gs.continueQuest(h.now); h.run(500);
                }
                CHECK(h.gs.questDialog.kind == w3n::QuestDialog::Kind::OfferReward, "the reward window");
                const uint32_t m0 = p->money;
                h.gs.completeQuest(0, h.now); h.run(800);
                CHECK(w.questDone(8763) && !w.questInLog(8763), "The Hero of the Day handed in");
                CHECK(w.hasItemInBags(21213) && !w.hasItemInBags(8150) && p->money + 50000 == m0, "the Preserved Holly for the salt and 5 gold");
            }
            // with nothing for it, the preserver says so (vMaNGOS: its gossip window) rather than nothing at all
            if (gp) {
                h.gs.questDialog = w3n::QuestDialog();
                const float pos[3] = {p->x, p->y, p->z};
                h.gs.interact(gp->guid, pos, h.now); h.run(800);
                CHECK(!h.gs.questDialog.open() && !h.gs.gossip.open, "a second use: no person's greeting window (a line only)");
            }
        }
    }
    {   // Hallow's End, Honoring a Hero (8149): Uther's Tribute at his tomb places the human wreath and completes the quest
        printf("\n== Holidays: Honoring a Hero ==\n");
        LocalTime oct = holidayClock(2026, 10, 25, 12, 0);
        setGameEventClockForTest(&oct);
        h.run(31000);
        Entity* p = w.player();
        CHECK(data.quest(8149) != nullptr && data.spellInfo(24194) && data.spellInfo(24105), "Honoring a Hero and Uther's Tribute are in the pack");
        if (data.quest(8149) && data.spellInfo(24194)) {
            w.forceQuestForTest(8149);
            w.setPosition(*p, 968.684f - 3.0f, -1826.15f, 77.01f, 0);
            h.gs.mover.reset(p->x, p->y, p->z, p->o, h.now);
            for (int i = 0; i < 15; ++i) { p->hp = (int32_t)p->maxHp; h.run(200); }
            w.addItemToPlayerForTest(19850, 1, h.now);   // Uther's Tribute
            int idx = -1;
            for (int i = 0; i < w.playerProfile().bagCount; ++i) if (w.playerProfile().bag[i].entry == 19850) idx = i;
            const auto cr = idx >= 0 ? w.useItem(idx, p->guid, h.now) : 255;
            CHECK(cr == 0, "Uther's Tribute is used at the tomb (%d)", (int)cr);
            for (int i = 0; i < 25; ++i) { p->hp = (int32_t)p->maxHp; h.run(200); }
            CHECK(w.questComplete(8149), "the wreath is laid: Honoring a Hero is complete");
            bool wreath = false;
            for (const Entity& g : w.goPool_) if (g.used && g.entry == 180210 && w.distance(*p, g) < 20) wreath = true;
            CHECK(wreath, "... and Uther's human wreath lies there");
        }
        setGameEventClockForTest(&veil);
        h.run(31000);
    }
    {   // the Midsummer Fire Festival: a capital's / a land's flame is an object (a goober) whose use is the quest's objective
        printf("\n== Holidays: Midsummer flames ==\n");
        LocalTime june = holidayClock(2027, 6, 25, 12, 0);
        setGameEventClockForTest(&june);
        h.run(31000);
        CHECK(w.gameEventActive(1), "June 25: the Midsummer Fire Festival runs");
        Entity* p = w.player();
        const QuestDef* q = data.quest(9323);
        CHECK(q != nullptr, "Wild Fires in the Eastern Kingdoms (9323) is in the pack");
        if (q) {
            w.forceQuestForTest(9323);
            auto progress = [&](int k) { for (const auto& e : w.questLog_) if (e.id == 9323) return (int)e.kills[k]; return -1; };
            const float spots[4][3] = {{-11268.3f, -3052.75f, -0.23f}, {1923.93f, -4411.43f, 73.95f}, {97.24f, -3965.84f, 138.74f}, {-7186.76f, -1057.36f, 240.44f}};
            const uint32_t flames[4] = {181344, 181338, 181345, 181341};   // Blasted Lands, Plaguelands, Hinterlands, Searing Gorge
            auto safeRun = [&](uint32_t ms) { for (uint32_t t = 0; t < ms; t += 200) { p->hp = (int32_t)p->maxHp; h.run(200); } };   // (nothing kills the tester)
            for (int i = 0; i < 4; ++i) {
                w.setPosition(*p, spots[i][0] - 1.5f, spots[i][1], spots[i][2], 0);
                h.gs.mover.reset(p->x, p->y, p->z, p->o, h.now);
                safeRun(3000);
                const Entity* gp = nullptr;
                for (const Entity& g : w.goPool_) if (g.used && g.entry == flames[i] && w.distance(*p, g) < 15) { gp = &g; break; }
                CHECK(gp != nullptr, "the flame %u burns there", flames[i]);
                if (!gp) continue;
                const float pos[3] = {p->x, p->y, p->z};
                const std::string why = h.gs.interact(gp->guid, pos, h.now);
                safeRun(6000);
                CHECK(progress(i) == 1, "using it counts for the quest ('%s', progress %d)", why.c_str(), progress(i));
            }
            CHECK(w.questComplete(9323), "the four flames: the quest is complete");
        }
        setGameEventClockForTest(&veil);
        h.run(31000);
    }
    setGameEventClockForTest(nullptr);
    return fails ? 1 : 0;
}
