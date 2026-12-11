// offline_map_events.cpp - vMaNGOS's scripted map events (Map::ScriptCommand_StartMapEvent ... EditMapEvent, ScriptedEvent::UpdateEvent):
// the quest scripts' escort / defence timers. START_MAP_EVENT (61) opens an event with a time limit and success / failure conditions
// and scripts; ADD_MAP_EVENT_TARGET (63) gives it extra targets with their own; once a second the timer and the conditions are checked, and
// the event ends by a script (62) or by one of them, running the success or failure script. Also START_SCRIPT_FOR_ALL (68).
// SEND_MAP_EVENT (66) and SEND_SCRIPT_EVENT (85) reach the creatures' EventAI EVENT_T_SCRIPT (not their C++ scripts' OnScriptEventHappened).
//
// SPDX-License-Identifier: GPL-2.0-or-later
#include "offline_core.hpp"

#include <algorithm>
#include <cmath>

namespace w3n {
namespace offline {

// true: the step failed (abort the script when its flags ask for that)
bool World::mapEventCommand(const ScriptStep& s, Entity* source, Entity* target, uint32_t nowMs) {
    const uint32_t id = s.datalong[0];
    auto find = [&]() -> MapEvent* { auto it = mapEvents_.find(id); return it == mapEvents_.end() ? nullptr : &it->second; };
    switch (s.command) {
        case 61: {   // START_MAP_EVENT: datalong id, datalong2 time limit (s); dataint success cond / script, dataint3 / 4 failure cond / script
            if (mapEvents_.count(id)) return true;
            MapEvent ev;
            ev.id = id; ev.map = currentMap();
            ev.expireMs = nowMs + s.datalong[1] * 1000u;
            ev.source = source ? source->guid : 0; ev.target = target ? target->guid : 0;
            ev.succCond = (uint32_t)std::max(0, s.dataint[0]); ev.succScript = (uint32_t)std::max(0, s.dataint[1]);
            ev.failCond = (uint32_t)std::max(0, s.dataint[2]); ev.failScript = (uint32_t)std::max(0, s.dataint[3]);
            mapEvents_.emplace(id, std::move(ev));
            return false;
        }
        case 62: {   // END_MAP_EVENT: datalong2 success
            MapEvent* ev = find();
            if (!ev) return true;
            endMapEvent(*ev, s.datalong[1] != 0, nowMs);
            return false;
        }
        case 63: {   // ADD_MAP_EVENT_TARGET: the source joins (or is updated)
            if (!source) return true;
            MapEvent* ev = find();
            if (!ev) return true;
            MapEventTarget t;
            t.guid = source->guid;
            t.succCond = (uint32_t)std::max(0, s.dataint[0]); t.succScript = (uint32_t)std::max(0, s.dataint[1]);
            t.failCond = (uint32_t)std::max(0, s.dataint[2]); t.failScript = (uint32_t)std::max(0, s.dataint[3]);
            for (MapEventTarget& o : ev->targets) if (o.guid == t.guid) { o = t; return false; }
            ev->targets.push_back(t);
            return false;
        }
        case 64: {   // REMOVE_MAP_EVENT_TARGET: datalong2 condition, datalong3 0 self / 1 one that fits / 2 all that fit / 3 all
            MapEvent* ev = find();
            if (!ev) return true;
            auto& v = ev->targets;
            switch (s.datalong[2]) {
                case 0:
                    if (!source) return true;
                    v.erase(std::remove_if(v.begin(), v.end(), [&](const MapEventTarget& t) { return t.guid == source->guid; }), v.end());
                    break;
                case 1: case 2:
                    if (!s.datalong[1]) return true;
                    for (size_t i = 0; i < v.size();) {
                        const Entity* o = entity(v[i].guid);
                        if (o && conditionMet(s.datalong[1], source, o)) {
                            v.erase(v.begin() + (long)i);
                            if (s.datalong[2] == 1) break;
                            continue;
                        }
                        ++i;
                    }
                    break;
                default: v.clear(); break;
            }
            return false;
        }
        case 65: {   // SET_MAP_EVENT_DATA: datalong2 index, datalong3 data, datalong4 0 set / 1 add / 2 subtract
            MapEvent* ev = find();
            if (!ev) return true;
            uint32_t& d = ev->data[s.datalong[1]];
            if (s.datalong[3] == 1) d += s.datalong[2];
            else if (s.datalong[3] == 2) d = d > s.datalong[2] ? d - s.datalong[2] : 0;
            else d = s.datalong[2];
            return false;
        }
        case 66: {   // SEND_MAP_EVENT: datalong2 data, datalong3 0 main targets / 1 extra targets / 2 all: their EventAI's EVENT_T_SCRIPT hears it
            MapEvent* ev = find();
            if (!ev) return true;
            const uint32_t data = s.datalong[1], who = s.datalong[2];
            std::vector<uint64_t> to;
            if (who != 1) { to.push_back(ev->source); to.push_back(ev->target); }
            if (who != 0) for (const MapEventTarget& t : ev->targets) to.push_back(t.guid);
            for (uint64_t gid : to) if (Entity* c = gid ? entity(gid) : nullptr) if (c->alive()) sendScriptEvent(*c, id, data, nullptr, nowMs);
            return false;
        }
        case 69: {   // EDIT_MAP_EVENT: a negative value leaves the field alone
            MapEvent* ev = find();
            if (!ev) return true;
            if (s.dataint[0] >= 0) ev->succCond = (uint32_t)s.dataint[0];
            if (s.dataint[1] >= 0) ev->succScript = (uint32_t)s.dataint[1];
            if (s.dataint[2] >= 0) ev->failCond = (uint32_t)s.dataint[2];
            if (s.dataint[3] >= 0) ev->failScript = (uint32_t)s.dataint[3];
            return false;
        }
        case 68: {   // START_SCRIPT_FOR_ALL: datalong the generic script, datalong2 0 objects / 1 units / 2 creatures / 3 players, datalong3 entry (0 any), datalong4 radius
            if (!source) return true;
            const float r = (float)s.datalong[3];
            std::vector<Entity*> hit;
            auto near = [&](Entity& o) { return &o != source && std::hypot(o.x - source->x, o.y - source->y) <= r && (!s.datalong[2] || o.entry == s.datalong[2]); };
            if (s.datalong[1] != 0)
                for (int i = 0; i < kMaxEntities; ++i) {
                    Entity* o = byIndex(i);
                    if (!o || !o->used) continue;
                    const bool player = o->self || o->objType == 4;
                    const bool ok = s.datalong[1] == 3 ? player : s.datalong[1] == 2 ? (o->objType == 3 && !player) : true;
                    if (ok && near(*o)) hit.push_back(o);
                }
            if (s.datalong[1] == 0)
                for (int i = 0; i < kMaxGameObjects; ++i)
                    if (const Entity* g = gameObjectAt(i)) if (Entity* o = gameObject(g->guid)) if (near(*o)) hit.push_back(o);
            for (Entity* o : hit) runDbScript(1, id, o, target, nowMs);
            return false;
        }
        default: return false;
    }
}

void World::endMapEvent(MapEvent& ev, bool success, uint32_t nowMs) {
    if (ev.ended) return;
    ev.ended = true;
    const uint32_t main = success ? ev.succScript : ev.failScript;
    Entity* src = entity(ev.source);
    Entity* tgt = entity(ev.target);
    if (main && (src || tgt)) runDbScript(1, main, src ? src : tgt, tgt, nowMs);
    for (const MapEventTarget& t : ev.targets) {
        const uint32_t sc = success ? t.succScript : t.failScript;
        if (Entity* o = sc ? entity(t.guid) : nullptr) runDbScript(1, sc, o, tgt, nowMs);
    }
}

void World::tickMapEvents(uint32_t nowMs) {
    if (mapEvents_.empty() || mapEventBusy_) return;
    if (nowMs - mapEventTickMs_ < 1000u && nowMs >= mapEventTickMs_) return;   // (Map::UpdateScriptedEvents: once a second)
    mapEventTickMs_ = nowMs;
    mapEventBusy_ = true;
    const uint32_t here = currentMap();
    for (auto it = mapEvents_.begin(); it != mapEvents_.end();) {
        MapEvent& ev = it->second;
        bool done = ev.ended || ev.map != here;   // (leaving the map drops it: its objects are gone)
        if (!done) {
            if ((int32_t)(nowMs - ev.expireMs) > 0) { endMapEvent(ev, false, nowMs); done = true; }
        }
        if (!done) {
            const Entity* src = entity(ev.source);
            const Entity* tgt = entity(ev.target);
            if (ev.failCond && conditionMet(ev.failCond, tgt, src)) { endMapEvent(ev, false, nowMs); done = true; }
            else if (ev.succCond && conditionMet(ev.succCond, tgt, src)) { endMapEvent(ev, true, nowMs); done = true; }
            for (size_t i = 0; !done && i < ev.targets.size(); ++i) {
                const MapEventTarget t = ev.targets[i];
                const Entity* o = entity(t.guid);
                if (!o) continue;
                if (t.failCond && conditionMet(t.failCond, o, src)) { endMapEvent(ev, false, nowMs); done = true; }
                else if (t.succCond && conditionMet(t.succCond, o, src)) { endMapEvent(ev, true, nowMs); done = true; }
            }
        }
        if (done) it = mapEvents_.erase(it); else ++it;
    }
    mapEventBusy_ = false;
}

}  // namespace offline
}  // namespace w3n
