// offline_debug.cpp - the test mode: ".dbg ..." typed in the chat box (offline only). It reaches places, items and spells fast so
// every part of the single-player game can be tried without playing up to it. Listed in docs/DEBUG.md.
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <sstream>

#include "offline_server.hpp"

namespace w3n {
namespace offline {

namespace {
std::string lower(std::string s) { for (char& c : s) c = (char)std::tolower((unsigned char)c); return s; }
bool isNumber(const std::string& s) { return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) { return std::isdigit(c); }); }
}

namespace {
struct Place { const char* name; uint32_t map; float x, y, z; };
// .dbg tele <name>: the cities, the first towns of each zone and the dungeon doors (map, x, y, z)
const Place kPlaces[] = {
    {"stormwind", 0, -8913.2f, 554.6f, 94.8f},      {"ironforge", 0, -4981.3f, -881.5f, 502.7f},   {"undercity", 0, 1584.1f, 242.0f, -51.1f},
    {"orgrimmar", 1, 1629.4f, -4373.4f, 32.3f},     {"darnassus", 1, 9947.5f, 2482.7f, 1317.2f},   {"thunderbluff", 1, -1277.4f, 124.8f, 132.3f},
    {"goldshire", 0, -9464.1f, 62.7f, 57.4f},       {"sentinelhill", 0, -10513.0f, 1033.0f, 61.0f}, {"menethil", 0, -3790.0f, -831.0f, 11.0f},
    {"southshore", 0, -851.0f, -574.0f, 12.0f},     {"tarrenmill", 0, -23.4f, -899.0f, 56.0f},     {"bootybay", 0, -14281.9f, 552.6f, 9.9f},
    {"ratchet", 1, -988.0f, -3834.0f, 6.0f},        {"gadgetzan", 1, -7173.0f, -3785.0f, 9.4f},    {"everlook", 1, 6721.0f, -4650.0f, 722.0f},
    {"deadmines", 0, -11208.0f, 1672.0f, 25.7f},    {"wailingcaverns", 1, -740.0f, -2214.0f, 17.0f}, {"blackrock", 0, -7179.3f, -921.2f, 166.8f},
};
}  // namespace

void OfflineSession::debugCommand(const std::string& args, uint32_t nowMs) {
    Entity* p = world_.player();
    if (!p || !data_) return;
    std::istringstream in(args);
    std::vector<std::string> tok;
    for (std::string t; in >> t;) tok.push_back(t);
    auto say = [&](const std::string& s) { sendChat(0x0A, 0, ".dbg: " + s); };
    auto rest = [&](size_t from) { std::string r; for (size_t i = from; i < tok.size(); ++i) r += (r.empty() ? "" : " ") + tok[i]; return r; };
    const std::string cmd = tok.empty() ? "help" : lower(tok[0]);
    char b[200];
    if (cmd == "help") {
        say("pos | tele <place> | places | speed N | fly | noclip | tele x y z [map] | goto <creature name> | level N | money GOLD | item <id|name> [n] | learn <spell id>");
        say("learnall (every trainer spell of your class for your level) | cd (clear cooldowns) | heal | god (toggle) | spellname <id>");
    } else if (cmd == "pos") {
        snprintf(b, sizeof b, "map %u  x %.1f y %.1f z %.1f o %.2f  level %u", (unsigned)mapId_, p->x, p->y, p->z, p->o, (unsigned)p->level);
        say(b);
    } else if (cmd == "tele" && tok.size() == 2) {   // a named place
        const std::string want = lower(tok[1]);
        const Place* pl = nullptr;
        for (const Place& q : kPlaces) if (want == q.name) pl = &q;
        if (!pl) for (const Place& q : kPlaces) if (std::string(q.name).find(want) == 0) { pl = &q; break; }
        if (!pl) { say("no such place: see .dbg places"); return; }
        transferTo(pl->map, pl->x, pl->y, pl->z, p->o, nowMs, 0, nullptr);
        say(std::string("at ") + pl->name);
    } else if (cmd == "places") {
        std::string l;
        for (const Place& q : kPlaces) { l += q.name; l += " "; if (l.size() > 90) { say(l); l.clear(); } }
        if (!l.empty()) say(l);
    } else if (cmd == "speed") {
        dbgSpeed_ = tok.size() >= 2 ? std::clamp((float)atof(tok[1].c_str()), 1.0f, 30.0f) : 1.0f;
        snprintf(b, sizeof b, "run speed x%.1f (.dbg speed 1 is normal)", dbgSpeed_);
        say(b);
    } else if (cmd == "fly" || cmd == "noclip") {
        say("(fly / noclip are switched in the client: .dbg fly = fly (walls stop you, jump = up, look down + forward = down); .dbg noclip = fly through everything)");
    } else if (cmd == "tele" && tok.size() >= 4) {
        const float x = (float)atof(tok[1].c_str()), y = (float)atof(tok[2].c_str()), z = (float)atof(tok[3].c_str());
        const uint32_t map = tok.size() >= 5 ? (uint32_t)atoi(tok[4].c_str()) : mapId_;
        transferTo(map, x, y, z, p->o, nowMs, 0, nullptr);
        say("teleported");
    } else if (cmd == "goto" && tok.size() >= 2) {
        const std::string want = lower(rest(1));
        const Spawn* best = nullptr;
        size_t bestLen = 1u << 30;
        for (const Spawn& s : data_->spawns) {
            if (s.hidden) continue;
            const CreatureTemplate* c = data_->creature(s.entry);
            if (!c) continue;
            const std::string n = lower(c->name);
            if (n.find(want) == std::string::npos) continue;
            if (n.size() < bestLen) { best = &s; bestLen = n.size(); if (n == want) break; }
        }
        if (!best) { say("no creature named like that"); return; }
        const uint32_t map = best->map == 0xFFFF ? data_->mapId : best->map;
        transferTo(map, best->x + 2.0f, best->y, best->z + 1.0f, p->o, nowMs, 0, nullptr);
        say("at " + data_->creature(best->entry)->name);
    } else if (cmd == "level" && tok.size() >= 2) {
        const int target = std::clamp(atoi(tok[1].c_str()), 1, 60);
        int guard = 0;
        while (p->level < (uint32_t)target && guard++ < 70) world_.addXp(*p, p->nextLevelXp > p->levelXp ? p->nextLevelXp - p->levelXp : 1, nowMs);
        sendSelfFields();
        snprintf(b, sizeof b, "level %u", (unsigned)p->level);
        say(b);
        saveSoon_ = true;
    } else if (cmd == "money" && tok.size() >= 2) {
        world_.addMoneyToPlayer((uint32_t)std::max(0, atoi(tok[1].c_str())) * 10000u, nowMs);
        sendSelfFields();
        say("money added (gold)");
    } else if (cmd == "item" && tok.size() >= 2) {
        uint32_t entry = 0;
        size_t used = 2;
        if (isNumber(tok[1])) entry = (uint32_t)atoi(tok[1].c_str());
        else {
            size_t last = tok.size();
            if (last > 2 && isNumber(tok.back())) --last;
            std::string want;
            for (size_t i = 1; i < last; ++i) want += (want.empty() ? "" : " ") + lower(tok[i]);
            size_t bestLen = 1u << 30;
            for (const ItemTemplate& it : data_->items) {
                const std::string n = lower(it.name);
                if (n.find(want) == std::string::npos || n.size() >= bestLen) continue;
                entry = it.entry; bestLen = n.size();
                if (n == want) break;
            }
            used = last;
        }
        const ItemTemplate* it = entry ? data_->item(entry) : nullptr;
        if (!it) { say("no such item"); return; }
        const uint16_t n = used < tok.size() && isNumber(tok[used]) ? (uint16_t)std::max(1, atoi(tok[used].c_str())) : (tok.size() > 2 && isNumber(tok.back()) && !isNumber(tok[1]) ? (uint16_t)std::max(1, atoi(tok.back().c_str())) : 1);
        world_.addItemToPlayer(entry, n, nowMs);
        snprintf(b, sizeof b, "%u x %s (%u)", (unsigned)n, it->name.c_str(), (unsigned)entry);
        say(b);
        saveSoon_ = true;
    } else if (cmd == "learn" && tok.size() >= 2) {
        const uint32_t id = (uint32_t)atoi(tok[1].c_str());
        const SpellInfo* s = data_->spellInfo(id);
        if (!s) { say("no such spell"); return; }
        if (world_.learnSpell(id, true)) { Writer w; w.u32(id); send(0x12B, w.b); }
        sendSelfFields();
        say("learned " + s->name + (s->rank.empty() ? "" : " (" + s->rank + ")"));
        saveSoon_ = true;
    } else if (cmd == "learnall") {
        const uint8_t cls = world_.profileOf(*p).cls;
        int learnedCount = 0;
        for (bool again = true; again;) {   // (ranks and chains: a pass can open the next one)
            again = false;
            for (const auto& [npc, t] : data_->trainers) {
                if (t.cls != cls || t.lines.empty() || !trainerCanTeach(t)) continue;
                for (const TrainerLine& l : t.lines) {
                    uint32_t learned = 0;
                    if (trainerState(l, &learned) != 0 || !learned) continue;
                    if (world_.learnSpell(learned, false)) { Writer w; w.u32(learned); send(0x12B, w.b); ++learnedCount; again = true; }
                }
            }
        }
        sendSelfFields();
        snprintf(b, sizeof b, "learned %d spells (the class trainers' lines for level %u)", learnedCount, (unsigned)p->level);
        say(b);
        saveSoon_ = true;
    } else if (cmd == "cd") {
        world_.resetCooldownsForTest(*p);
        say("cooldowns cleared (the client's bar updates on the next cast)");
    } else if (cmd == "heal") {
        p->hp = (int32_t)p->maxHp;
        if (p->powerType != 1) p->power = (int32_t)p->maxPower;
        sendSelfFields();
        say("full health and power");
    } else if (cmd == "god") {
        godMode_ = !godMode_;
        say(godMode_ ? "god mode on (health restored every step)" : "god mode off");
    } else if (cmd == "spellname" && tok.size() >= 2) {
        const SpellInfo* s = data_->spellInfo((uint32_t)atoi(tok[1].c_str()));
        say(s ? s->name + (s->rank.empty() ? "" : " (" + s->rank + ")") : std::string("no such spell"));
    } else {
        say("unknown command - .dbg help");
    }
}

}  // namespace offline
}  // namespace w3n
