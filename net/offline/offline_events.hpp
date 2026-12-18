// offline_events.hpp — WoWVita: the holidays (vMaNGOS GameEventMgr / HardcodedEvents) run from the console's own clock.
//
// The pack's GEVT section names each holiday, its start in the database and how it repeats; which spawns it brings or takes
// away, the quests it offers and the creatures it changes. Which holidays run now is worked out from the console's local
// date and time (the server's wall clock in vMaNGOS), so the Winter Veil trees go up in December on the Vita too.
#pragma once

#include <cstdint>
#include <vector>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

// A local date and time (the console's settings: its time zone and daylight saving).
struct LocalTime {
    int year = 2000, month = 1, day = 1;   // month 1..12, day 1..31
    int hour = 0, minute = 0, second = 0;
    int wday = 6;                         // 0 = Sunday (vMaNGOS tm_wday)
};

// The console's clock now (the Vita: sceRtcGetCurrentClockLocalTime; elsewhere localtime).
LocalTime deviceLocalTime();
// Tests: a fixed clock instead of the console's (nullptr: the console's again).
void setGameEventClockForTest(const LocalTime* t);

// Days since 1970-01-01 of a calendar date (proleptic Gregorian) and its weekday.
int64_t daysFromCivil(int y, int m, int d);
int weekdayOf(int y, int m, int d);
// The Chinese New Year of `year` (the Lunar Festival follows it), false outside the table (2000..2050).
bool chineseNewYear(int year, int& month, int& day);
// Easter Sunday of `year` (Gregorian; Noblegarden).
void easterSunday(int year, int& month, int& day);

// Whether event `e` runs at `now`. `active` holds the events already decided (the fireworks and the toasting goblets go by
// New Year's Eve, the Chinese New Year, July 4th and Peon Day).
bool gameEventRunsAt(const GameEventDef& e, const LocalTime& now, const std::vector<uint16_t>& active);
// Every event of `events` that runs at `now`, ascending (holidays off: none).
std::vector<uint16_t> activeGameEvents(const std::vector<GameEventDef>& events, const LocalTime& now);

}  // namespace offline
}  // namespace w3n
