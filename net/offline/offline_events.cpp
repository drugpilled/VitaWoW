// offline_events.cpp — WoWVita: the holidays' calendar (vMaNGOS GameEventMgr::CheckOneGameEvent, HardcodedEvents.cpp)
// from the console's own clock. See offline_events.hpp.
#include "offline_events.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>

#if defined(__vita__)
#include <psp2/rtc.h>
#endif

namespace w3n {
namespace offline {

namespace {
bool g_testClockSet = false;
LocalTime g_testClock;
}  // namespace

void setGameEventClockForTest(const LocalTime* t) {
    g_testClockSet = t != nullptr;
    if (t) g_testClock = *t;
}

LocalTime deviceLocalTime() {
    if (g_testClockSet) return g_testClock;
    LocalTime t;
#if defined(__vita__)
    // (the system settings' date, time, time zone and summer time - newlib's localtime may not know the time zone)
    SceDateTime dt;
    if (sceRtcGetCurrentClockLocalTime(&dt) >= 0) {
        t.year = dt.year; t.month = dt.month; t.day = dt.day;
        t.hour = dt.hour; t.minute = dt.minute; t.second = dt.second;
        t.wday = weekdayOf(t.year, t.month, t.day);
        return t;
    }
#endif
    const std::time_t now = std::time(nullptr);
    if (const std::tm* lt = std::localtime(&now)) {
        t.year = lt->tm_year + 1900; t.month = lt->tm_mon + 1; t.day = lt->tm_mday;
        t.hour = lt->tm_hour; t.minute = lt->tm_min; t.second = lt->tm_sec;
        t.wday = lt->tm_wday;
    }
    return t;
}

// (Howard Hinnant's days_from_civil)
int64_t daysFromCivil(int y, int m, int d) {
    y -= m <= 2;
    const int64_t era = (y >= 0 ? y : y - 399) / 400;
    const int64_t yoe = y - era * 400;
    const int64_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    const int64_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

int weekdayOf(int y, int m, int d) {
    const int64_t z = daysFromCivil(y, m, d);   // 1970-01-01 was a Thursday
    return (int)(((z % 7) + 11) % 7);
}

namespace {

int daysInMonth(int y, int m) {
    static const int k[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    if (m == 2) return (y % 4 == 0 && (y % 100 != 0 || y % 400 == 0)) ? 29 : 28;
    return k[(m - 1) % 12];
}

// Seconds on the local wall clock (no time zone: both the database's dates and the console's are local).
int64_t wallSeconds(int y, int m, int d, int hh, int mm, int ss = 0) {
    return daysFromCivil(y, m, std::min(d, daysInMonth(y, m))) * 86400 + hh * 3600 + mm * 60 + ss;
}
int64_t wallSeconds(const LocalTime& t) { return wallSeconds(t.year, t.month, t.day, t.hour, t.minute, t.second); }

bool has(const std::vector<uint16_t>& v, uint16_t id) { return std::find(v.begin(), v.end(), id) != v.end(); }

// A window of `lengthMin` from a start this year or last (a yearly event that runs over New Year).
template <class StartOf>
bool yearlyWindow(const LocalTime& now, uint32_t lengthMin, StartOf startOf) {
    const int64_t t = wallSeconds(now);
    for (int y = now.year - 1; y <= now.year; ++y) {
        int64_t st = 0;
        if (!startOf(y, st)) continue;
        if (st <= t && t < st + (int64_t)lengthMin * 60) return true;
    }
    return false;
}

}  // namespace

bool chineseNewYear(int year, int& month, int& day) {
    // (month * 100 + day), 2000..2050
    static const uint16_t k[] = {205, 124, 212, 201, 122, 209, 129, 218, 207, 126,   // 2000..2009
                                 214, 203, 123, 210, 131, 219, 208, 128, 216, 205,   // 2010..2019
                                 125, 212, 201, 122, 210, 129, 217, 206, 126, 213,   // 2020..2029
                                 203, 123, 211, 131, 219, 208, 128, 215, 204, 124,   // 2030..2039
                                 212, 201, 122, 210, 130, 217, 206, 126, 214, 202,   // 2040..2049
                                 123};                                               // 2050
    if (year < 2000 || year > 2050) return false;
    month = k[year - 2000] / 100;
    day = k[year - 2000] % 100;
    return true;
}

void easterSunday(int year, int& month, int& day) {
    // (the anonymous Gregorian algorithm, Meeus / Jones / Butcher)
    const int a = year % 19, b = year / 100, c = year % 100, d = b / 4, e = b % 4;
    const int f = (b + 8) / 25, g = (b - f + 1) / 3, h = (19 * a + b - d - g + 15) % 30;
    const int i = c / 4, k = c % 4, l = (32 + 2 * e + 2 * i - h - k) % 7, m = (a + 11 * h + 22 * l) / 451;
    month = (h + l - 7 * m + 114) / 31;
    day = (h + l - 7 * m + 114) % 31 + 1;
}

bool gameEventRunsAt(const GameEventDef& e, const LocalTime& now, const std::vector<uint16_t>& active) {
    if (!e.lengthMin) return false;
    switch (e.kind) {
        case EventKind::Periodic: {   // CheckOneGameEvent: (now - start) % occurrence < length, from its start on
            if (!e.occurrenceMin || !e.year) return false;
            const int64_t start = wallSeconds(e.year, e.month, e.day, e.hour, e.minute);
            const int64_t t = wallSeconds(now);
            if (t < start) return false;
            return (t - start) % ((int64_t)e.occurrenceMin * 60) < (int64_t)e.lengthMin * 60;
        }
        case EventKind::Yearly:   // a yearly event on the same date every year (vMaNGOS: 365 days + the leap days)
            return yearlyWindow(now, e.lengthMin, [&](int y, int64_t& st) {
                st = wallSeconds(y, e.month, e.day, e.hour, e.minute);
                return true;
            });
        case EventKind::Lunar: {   // the database's start keeps its distance to that year's Chinese New Year
            int am = 0, ad = 0;
            const bool anchored = chineseNewYear(e.year, am, ad);
            const int64_t offset = anchored ? (daysFromCivil(e.year, e.month, e.day) - daysFromCivil(e.year, am, ad)) * 86400 : 0;
            return yearlyWindow(now, e.lengthMin, [&](int y, int64_t& st) {
                int cm = 0, cd = 0;
                if (anchored && chineseNewYear(y, cm, cd)) st = wallSeconds(y, cm, cd, e.hour, e.minute) + offset;
                else st = wallSeconds(y, e.month, e.day, e.hour, e.minute);   // (outside the table: the database's date)
                return true;
            });
        }
        case EventKind::Easter:   // Noblegarden: from Easter Sunday
            return yearlyWindow(now, e.lengthMin, [&](int y, int64_t& st) {
                int m = 0, d = 0;
                easterSunday(y, m, d);
                st = wallSeconds(y, m, d, e.hour, e.minute);
                return true;
            });
        case EventKind::Darkmoon: {   // HardcodedEvents DarkmoonFaire::GetDarkmoonState
            const bool faireAlly = ((now.month - 1) % 2) != 0;   // (tm_mon % 2: Elwynn in February, April ...)
            const int firstDayType = (36 - now.day + now.wday) % 7;
            const int firstMonday = (8 - firstDayType) % 7 + 1;
            int state = -1;   // 0 Elwynn, 1 Mulgore, 2 / 3 being built
            if (now.day + 3 < firstMonday) state = -1;
            else if (now.day < firstMonday) state = faireAlly ? 2 : 3;
            else if (now.day < firstMonday + 7) state = faireAlly ? 0 : 1;
            return state >= 0 && state == e.day;
        }
        case EventKind::Scripted:   // (a script starts and stops it: World::startScriptedEvent)
            return false;
        case EventKind::Fireworks:   // FireworksShow: the first 10 minutes of each hour from 6 PM to 6 AM, while a celebration runs
        case EventKind::Goblets: {   // ToastingGoblets: minutes 10..20 of those hours, New Year's Eve and the Chinese New Year
            const bool celebration = e.kind == EventKind::Fireworks
                ? (has(active, 34) || has(active, 38) || has(active, 41) || has(active, 42))
                : (has(active, 34) || has(active, 38));
            if (!celebration || (now.hour > 6 && now.hour < 18)) return false;
            return e.kind == EventKind::Fireworks ? now.minute < 10 : (now.minute >= 10 && now.minute <= 20);
        }
    }
    return false;
}

std::vector<uint16_t> activeGameEvents(const std::vector<GameEventDef>& events, const LocalTime& now) {
    std::vector<uint16_t> on;
    for (int pass = 0; pass < 2; ++pass)   // (the fireworks and the goblets go by the others)
        for (const GameEventDef& e : events) {
            const bool dependent = e.kind == EventKind::Fireworks || e.kind == EventKind::Goblets;
            if (dependent != (pass == 1)) continue;
            if (gameEventRunsAt(e, now, on)) on.push_back(e.id);
        }
    std::sort(on.begin(), on.end());
    on.erase(std::unique(on.begin(), on.end()), on.end());
    return on;
}

// ---------------------------------------------------------------- the world's side (vMaNGOS GameEventMgr Apply / UnApply)
bool World::holidayActive(uint16_t holidayId) const {
    if (!data_ || !holidayId) return false;
    for (const GameEventDef& e : data_->gameEvents)
        if (e.holiday == holidayId && gameEventActive(e.id)) return true;
    return false;
}

bool World::spawnEventOpen(uint32_t spawnIdx) const {
    if (data_ && spawnIdx < data_->spawns.size()) {   // event 66: while the dragons are away their spawns stay empty
        const uint32_t e = data_->spawns[spawnIdx].entry;
        if (e >= 14887 && e <= 14890 && !dragonEventActiveAt((int64_t)std::time(nullptr))) return false;
    }
    return !data_ || spawnIdx >= data_->spawnEvent.size() || eventGateOpen(data_->spawnEvent[spawnIdx]);
}

bool World::goSpawnEventOpen(uint32_t goIdx) const {
    return !data_ || goIdx >= data_->goSpawnEvent.size() || eventGateOpen(data_->goSpawnEvent[goIdx]);
}

bool World::questEventOpen(uint32_t quest) const {
    if (quest >= 9260 && quest <= 9265) return false;   // the Scourge Invasion's low-level quests: cut, never offered
    if (!data_ || data_->questEvent.empty()) return true;
    const auto it = data_->questEvent.find(quest);
    return it == data_->questEvent.end() || gameEventActive(it->second);   // (Quest::IsActive: game_event_quest)
}

const GameEventCreatureChange* World::eventChangeFor(uint32_t spawnIdx) const {
    if (!data_ || data_->eventCreatureChanges.empty()) return nullptr;
    const auto it = data_->eventCreatureChanges.find(spawnIdx);
    if (it == data_->eventCreatureChanges.end()) return nullptr;
    for (const GameEventCreatureChange& c : it->second)
        if (gameEventActive(c.event)) return &c;   // (GetCreatureUpdateDataForActiveEvent: the first running one)
    return nullptr;
}

// Creature::UpdateEntry: another template - name, model, faction, gossip flags and its weapons
void World::updateCreatureEntry(Entity& e, uint32_t entry) {
    const CreatureTemplate* t = data_ ? data_->creature(entry) : nullptr;
    if (!t) return;
    // parity audit N4: Creature::UpdateEntry re-initializes the whole template (level, stats, damage,
    // armor, speed, rank), preserving health and power percent - not just name/model/faction.
    const float hpPct = e.maxHp ? (float)e.hp / (float)e.maxHp : 1.0f;
    const float pwPct = e.maxPower ? (float)e.power / (float)e.maxPower : 1.0f;
    e.entry = t->entry;
    e.displayId = t->displayId;
    e.faction = t->faction;
    e.npcFlags = t->npcFlags;
    e.rank = t->rank;
    e.creatureType = t->creatureType;
    e.scale = t->scale;
    e.speed = t->speed;
    e.combatReach = t->combatReach;
    e.boundingRadius = t->boundingRadius;
    e.dmgMin = t->dmgMin;
    e.dmgMax = t->dmgMax;
    e.attackMs = t->attackMs;
    e.armor = t->armor;
    e.level = (uint8_t)std::max<uint16_t>(1, t->minLevel);
    e.maxHp = t->hp;
    e.powerType = t->powerType;
    e.maxPower = t->power;
    initCreatureLevelStats(e, *t);
    e.hp = std::max<int32_t>(e.dead ? 0 : 1, (int32_t)std::lround((float)e.maxHp * hpPct));
    e.power = (e.powerType == 1 || e.powerType == 3) ? 0 : (int32_t)std::lround((float)e.maxPower * pwPct);
    if (auto it = spellState_.find(e.guid); it != spellState_.end()) it->second.baseKnown = false;   // recalc snapshots the new template
    emit(SimEvent::UnitField, e.guid, 0, 3, (int32_t)e.entry, 0, 0);       // OBJECT_FIELD_ENTRY (the client asks for the new name)
    emit(SimEvent::UnitField, e.guid, 0, 131, (int32_t)e.displayId, 0, 0); // UNIT_FIELD_DISPLAYID
    emit(SimEvent::UnitField, e.guid, 0, 35, (int32_t)e.faction, 0, 0);    // UNIT_FIELD_FACTIONTEMPLATE
    emit(SimEvent::UnitField, e.guid, 0, 147, (int32_t)e.npcFlags, 0, 0);  // UNIT_NPC_FLAGS
    loadDefaultEquipment(e, e.summoned ? -1 : (int)(e.guid & 0xFFFFFF) - 1);
    sendVirtualItems(e);
}

// GameEventUpdateCreatureDataInMapsWorker / Creature::UpdateEntry(entry, eventData) / ApplyGameEventSpells: `now` the change of a
// running event (nullptr: none any more), `before` the one it replaces
void World::applyEventChange(Entity& e, uint32_t spawnIdx, const GameEventCreatureChange* now, const GameEventCreatureChange* before, uint32_t nowMs) {
    if (!data_ || spawnIdx >= data_->spawns.size()) return;
    const uint32_t original = data_->spawns[spawnIdx].entry;
    if (before && before != now) {   // ApplyGameEventSpells(false): its start spell's aura off, its end spell cast
        if (before->spellStart) removeAurasOf(e, before->spellStart, nowMs);
        if (before->spellEnd && e.alive() && data_->spellInfo(before->spellEnd)) castSpell(e, before->spellEnd, e.guid, nullptr, nowMs, true);
    }
    const uint32_t entry = now && now->entry && data_->creature(now->entry) ? now->entry : original;
    const bool reentered = entry != e.entry;
    if (reentered) updateCreatureEntry(e, entry);
    // (back as itself: the spawn's own model, creature_addon.display_id, over the template's)
    uint32_t own = 0;
    if (entry == original && spawnIdx < data_->spawnExtra.size())
        if (auto ad = data_->addonDisplay.find(data_->spawnExtra[spawnIdx].guid); ad != data_->addonDisplay.end()) own = ad->second;
    if (now && now->display) { e.displayId = now->display; emit(SimEvent::UnitField, e.guid, 0, 131, (int32_t)e.displayId, 0, 0); }
    else if ((!now && before && before->display) || (reentered && own)) {
        if (const CreatureTemplate* t = data_->creature(e.entry)) { e.displayId = own ? own : t->displayId; emit(SimEvent::UnitField, e.guid, 0, 131, (int32_t)e.displayId, 0, 0); }
    }
    if (now && now->equipment) { loadEquipment(e, now->equipment); sendVirtualItems(e); }
    else if (!now && before && before->equipment) { loadDefaultEquipment(e, (int)spawnIdx); sendVirtualItems(e); }
    if (now && now != before) {   // ApplyGameEventSpells(true)
        if (now->spellEnd) removeAurasOf(e, now->spellEnd, nowMs);
        if (now->spellStart && e.alive() && data_->spellInfo(now->spellStart)) castSpell(e, now->spellStart, e.guid, nullptr, nowMs, true);
    }
}

// npc_pats_firework_guy: the rocket's entry, its burst spells (a cluster: five, each a little higher), cluster / large
namespace {
struct FireworkDef { uint32_t entry; uint32_t spell[5]; bool cluster, large; };
constexpr FireworkDef kFireworks[] = {
    {15872, {26357, 26303, 26302, 26300, 26301}, true, false}, {15873, {26360, 26308, 26307, 26306, 26305}, true, false},
    {15874, {26358, 26312, 26311, 26310, 26309}, true, false}, {15875, {26359, 26316, 26315, 26314, 26313}, true, false},
    {15876, {26361, 26320, 26319, 26318, 26317}, true, false}, {15877, {26362, 26324, 26323, 26322, 26321}, true, false},
    {15879, {26344, 0, 0, 0, 0}, false, false}, {15880, {26345, 0, 0, 0, 0}, false, false}, {15881, {26346, 0, 0, 0, 0}, false, false},
    {15882, {26347, 0, 0, 0, 0}, false, false}, {15883, {26349, 0, 0, 0, 0}, false, false}, {15884, {26348, 0, 0, 0, 0}, false, false},
    {15885, {26351, 0, 0, 0, 0}, false, true}, {15886, {26352, 0, 0, 0, 0}, false, true}, {15887, {26353, 0, 0, 0, 0}, false, true},
    {15888, {26354, 0, 0, 0, 0}, false, true}, {15889, {26355, 0, 0, 0, 0}, false, true}, {15890, {26356, 0, 0, 0, 0}, false, true},
    {15911, {26487, 26486, 26485, 26484, 26483}, true, true}, {15912, {26495, 26494, 26493, 26492, 26491}, true, true},
    {15913, {26500, 26499, 26498, 26497, 26496}, true, true}, {15914, {26505, 26504, 26503, 26502, 26501}, true, true},
    {15915, {26510, 26509, 26508, 26507, 26506}, true, true}, {15916, {26515, 26514, 26513, 26512, 26511}, true, true},
    {15918, {26487, 26509, 26508, 26484, 26483}, true, true},   // Lucky Rocket Cluster (Lunar Fortune 3 s later)
};
constexpr uint32_t kFireworkCredit = 15893, kClusterCredit = 15894, kLuckyCluster = 15918, kLunarFortune = 26522;
// where each burst of a cluster goes off (x, y, z from the launch point)
constexpr float kBurstLarge[5][3] = {{0, 0, 3}, {0, 3, 7.5f}, {5.25f, -1.5f, 7.5f}, {-5.25f, -1.5f, 7.5f}, {0, 0, 12}};
constexpr float kBurstSmall[5][3] = {{0, 0, 8}, {3.5f, -1, 5}, {0, 2, 5}, {0, 0, 2}, {-3.5f, -1, 5}};
}  // namespace

bool World::launchFirework(Entity& caster, uint32_t entry, const Entity* at, uint32_t nowMs) {
    const FireworkDef* fw = nullptr;
    for (const FireworkDef& f : kFireworks) if (f.entry == entry) { fw = &f; break; }
    if (!fw) return false;
    // the launch point: the launcher the spell aimed at, else just in front of the caster
    float x = caster.x + std::cos(caster.o) * 2.0f, y = caster.y + std::sin(caster.o) * 2.0f, z = caster.z;
    if (at) { x = at->x; y = at->y; z = at->z; }
    Entity* r = summonCreature(entry, x, y, z, 0.0f, entry == kLuckyCluster ? 5000 : 3000, nowMs);
    if (!r) return true;
    r->summoner = caster.guid;
    r->faction = caster.faction;
    r->reactState = 0;
    for (int i = 0; i < (fw->cluster ? 5 : 1); ++i) {
        const float* o = fw->cluster ? (fw->large ? kBurstLarge[i] : kBurstSmall[i]) : nullptr;
        r->x = x + (o ? o[0] : 0.0f); r->y = y + (o ? o[1] : 0.0f); r->z = z + (o ? o[2] : 3.0f);   // (a rocket: always 3 yd up)
        if (fw->spell[i] && data_ && data_->spellInfo(fw->spell[i])) castSpell(*r, fw->spell[i], r->guid, nullptr, nowMs, true);
    }
    r->x = x; r->y = y; r->z = z;
    if (entry == kLuckyCluster && data_ && data_->spellInfo(kLunarFortune)) castSpell(*r, kLunarFortune, r->guid, nullptr, nowMs, true);   // (3 s later in vMaNGOS)
    if (caster.self) questCredit(fw->cluster ? kClusterCredit : kFireworkCredit, 0);   // KilledMonster: the Lunar Fireworks quest
    for (const Entity& g : goPool_)   // a launch at Omen's launcher (GO_OMEN_CLUSTER_LAUNCHER, within INTERACTION_DISTANCE)
        if (g.used && g.entry == 180874 && std::hypot(g.x - x, g.y - y) <= 5.0f && std::fabs(g.z - z) <= 5.0f) { omenFireworkLaunch(caster, nowMs); break; }
    return true;
}

// ---------------------------------------------------------------- boss_omen (Moonglade, the Lunar Festival)
namespace {
constexpr uint32_t kOmen = 15467, kOmensMoonlight = 26392;
constexpr uint16_t kMinionsOfOmen = 43;
constexpr float kOmenSummon[4] = {7560.01f, -2838.36f, 449.575f, 4.01426f};
constexpr float kOmenHome[4] = {7542.5f, -2870.67f, 459.498f, 1.13905f};
}  // namespace

void World::omenFireworkLaunch(Entity& summoner, uint32_t nowMs) {
    if (omen_.alive) return;
    ++omen_.fireworks;
    if (omen_.fireworks >= 3 && !gameEventActive(kMinionsOfOmen)) startScriptedEvent(kMinionsOfOmen, nowMs);
    if (omen_.fireworks < 20) return;
    if (omen_.nextRespawnUnix >= (int64_t)std::time(nullptr)) return;
    (void)summoner;
    Entity* o = summonCreature(kOmen, kOmenSummon[0], kOmenSummon[1], kOmenSummon[2], kOmenSummon[3], 2 * 3600 * 1000, nowMs);   // (2 hours, or until he dies)
    if (!o) return;
    omen_.fireworks = 0;
    omen_.alive = true;
    omen_.deathDone = false;
    omen_.guid = o->guid;
    o->homeX = kOmenHome[0]; o->homeY = kOmenHome[1]; o->homeZ = kOmenHome[2]; o->homeO = kOmenHome[3];
}

void World::tickOmen(uint32_t nowMs) {
    Entity* o = entity(omen_.guid);
    if (!o) {   // OnRemoveFromWorld: the Minions of Omen go with him
        omen_.guid = 0;
        omen_.alive = false;
        if (gameEventActive(kMinionsOfOmen)) stopScriptedEvent(kMinionsOfOmen, nowMs);
        return;
    }
    if (o->alive() || omen_.deathDone) return;
    omen_.deathDone = true;   // JustDied: Omen's Moonlight, back in 15 minutes at the earliest, the body gone in 5
    // (npc_omen JustDied casts it from the corpse, triggered; this engine refuses a dead caster: its three effects here -
    // the Giant Spotlight and Elune's Blessing, the trap that blesses and the one that completes Elune's Blessing (8868))
    if (const SpellInfo* ml = data_ ? data_->spellInfo(kOmensMoonlight) : nullptr) {
        const int32_t dur = data_->durationMs(*ml, o->level);
        const uint32_t life = dur > 0 ? (uint32_t)dur : 300000u;
        for (int k = 0; k < 3; ++k) {
            if (ml->effect[k] == 41 && ml->miscValue[k] > 0) summonCreature((uint32_t)ml->miscValue[k], o->x, o->y, o->z, o->o, life, nowMs);
            if (ml->effect[k] == 76 && ml->miscValue[k] > 0) summonObject((uint32_t)ml->miscValue[k], o->x, o->y, o->z, o->o, life, nowMs);
        }
    }
    omen_.nextRespawnUnix = (int64_t)std::time(nullptr) + 15 * 60;
    omen_.alive = false;
    o->despawnMs = nowMs + 5 * 60 * 1000;
}

void World::presetGameEvents(std::vector<uint16_t> calendar) {
    std::sort(calendar.begin(), calendar.end());
    calendar.erase(std::unique(calendar.begin(), calendar.end()), calendar.end());
    calendarEvents_ = calendar;
    scriptedEvents_.clear();   // (a new session: no script has started one, Omen is not up)
    omen_ = OmenState();
    activeEvents_ = std::move(calendar);
}

void World::setActiveGameEvents(const std::vector<uint16_t>& calendar, uint32_t nowMs) {
    calendarEvents_ = calendar;
    std::vector<uint16_t> on = calendar;
    on.insert(on.end(), scriptedEvents_.begin(), scriptedEvents_.end());
    applyActiveEvents(std::move(on), nowMs);
}

void World::startScriptedEvent(uint16_t id, uint32_t nowMs) {
    if (std::find(scriptedEvents_.begin(), scriptedEvents_.end(), id) == scriptedEvents_.end()) scriptedEvents_.push_back(id);
    setActiveGameEvents(calendarEvents_, nowMs);
}

void World::stopScriptedEvent(uint16_t id, uint32_t nowMs) {
    scriptedEvents_.erase(std::remove(scriptedEvents_.begin(), scriptedEvents_.end(), id), scriptedEvents_.end());
    setActiveGameEvents(calendarEvents_, nowMs);
}

void World::applyActiveEvents(std::vector<uint16_t> on, uint32_t nowMs) {
    std::sort(on.begin(), on.end());
    on.erase(std::unique(on.begin(), on.end()), on.end());
    if (on == activeEvents_) return;
    // the creatures standing there now whose change comes or goes (UpdateCreatureData)
    std::vector<std::pair<Entity*, const GameEventCreatureChange*>> before;
    if (data_ && !data_->eventCreatureChanges.empty())
        for (Entity& e : pool_) {
            if (!e.used || e.objType != 3 || e.summoned || e.bot) continue;
            const uint32_t idx = (uint32_t)(e.guid & 0xFFFFFF);
            if (idx < 1 || idx > data_->spawns.size()) continue;
            before.push_back({&e, eventChangeFor(idx - 1)});
        }
    activeEvents_ = std::move(on);
    for (auto& [e, was] : before) {
        const uint32_t idx = (uint32_t)(e->guid & 0xFFFFFF) - 1;
        const GameEventCreatureChange* now = eventChangeFor(idx);
        if (now != was) applyEventChange(*e, idx, now, was, nowMs);
    }
    nextActivationMs_ = 0;   // (the next pass brings the event's spawns and takes the ended ones away)
}

}  // namespace offline
}  // namespace w3n
