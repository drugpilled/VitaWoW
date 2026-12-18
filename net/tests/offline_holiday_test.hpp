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
    remove("/tmp/w3d_offline_spells/holidays.w3d");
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
            omen->hp = 0; omen->dead = true;
            h.run(500);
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
    setGameEventClockForTest(nullptr);
    return fails ? 1 : 0;
}
