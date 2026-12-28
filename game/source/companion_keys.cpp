// companion_keys.cpp — WoWVita: the rear touchpad's companion hotkey sets (see companion_keys.hpp)
#include "companion_keys.hpp"

#include <stdio.h>
#include <string.h>

#include "../../common/save_paths.h"

namespace {
// the companions page's orders (game_ui_tabs.cpp drawCompanions; Act::Companion sends them)
const char* const kCmds[kCompCmdCount] = {".z start", ".z stop", ".z pull", ".z who", ".z come", ".z comestay", ".z stay",
                                          ".z move", ".z pause", ".z unpause", ".z follow", ".z unfollow", ".z toggle aoe",
                                          ".z clear", ".z remove", ".z use", ".z clear focusmark", ".z clear ccmark",
                                          ".z focusmark", ".z ccmark", ".z aoe"};
const char* const kNames[kCompCmdCount] = {"Attack", "Stop", "Pull", "Who", "Come", "Come+stay", "Stay", "Move", "Pause",
                                           "Unpause", "Follow", "Unfollow", "AoE on/off", "Clear marks", "Dismiss",
                                           "Use target", "Clear focus", "Clear CC", "Focus it", "Leave it", "AoE now"};
const char* const kFilter[kCompFilterCount] = {"", " tank", " healer", " mdps", " rdps"};
const char* const kFilterName[kCompFilterCount] = {"", "Tank", "Healer", "Melee", "Ranged"};
// Microbot's online management commands use focus/cc. The offline server retains its
// focusmark/ccmark spellings so saved rear-touch assignments work in either mode.
const char* onlineCommand(int cmd) {
    switch (cmd) {
        case 16: return ".z clear focus";
        case 17: return ".z clear cc";
        case 18: return ".z focus";
        case 19: return ".z cc";
        default: return kCmds[cmd];
    }
}
bool filtered(int cmd) { return cmd >= 4 && cmd <= 9; }   // the orders that take Microbot's role filter
// The Chat > More > Emotes page, in its order (game_ui_tabs.cpp): TextEmotes.dbc ids, sit/sleep as 1000/1003.
const int kEmoteIds[kCompEmoteCount] = {101, 17, 21, 34, 60, 72, 78, 75, 31, 59, 1003, 1000};
const char* const kEmoteNames[kCompEmoteCount] = {"Wave", "Bow", "Cheer", "Dance", "Laugh", "Point",
                                                  "Salute", "Roar", "Cry", "Kneel", "Sleep", "Sit"};
}  // namespace

int companionEmoteId(int emoteIndex) {
    return emoteIndex >= 0 && emoteIndex < kCompEmoteCount ? kEmoteIds[emoteIndex] : 0;
}
int companionEmoteIndexForId(int emoteId) {
    if (emoteId == 999) emoteId = 1000;   // the page's "Stand" button binds Sit (a toggle when pressed)
    for (int i = 0; i < kCompEmoteCount; ++i)
        if (kEmoteIds[i] == emoteId) return i;
    return -1;
}
const char* companionEmoteName(int emoteIndex) {
    return emoteIndex >= 0 && emoteIndex < kCompEmoteCount ? kEmoteNames[emoteIndex] : "";
}

std::string companionCommand(int cmd, int filter, bool offline) {
    if (cmd < 0 || cmd >= kCompCmdCount) return std::string();
    std::string s = offline ? kCmds[cmd] : onlineCommand(cmd);
    if (filtered(cmd) && filter > 0 && filter < kCompFilterCount) s += kFilter[filter];
    // Online marks: filter holds the mark index (0-7) for focus/cc so specific marks can be hotkeyed
    else if (!offline && (cmd == 18 || cmd == 19) && filter > 0 && filter <= 8) {
        static const char* kMarks[8] = {"star", "circle", "diamond", "triangle", "moon", "square", "cross", "skull"};
        s += " ";
        s += kMarks[filter - 1];
    }
    return s;
}

const char* companionCommandName(int cmd) { return cmd >= 0 && cmd < kCompCmdCount ? kNames[cmd] : ""; }

std::string companionKeyLabel(const CompanionKey& k) {
    if (k.empty() || k.kind != 0) return std::string();
    if (k.emote()) return companionEmoteName(k.cmd - kCompCmdCount);
    std::string s = companionCommandName(k.cmd);
    if (filtered(k.cmd) && k.filter > 0 && k.filter < kCompFilterCount) s = s + ": " + kFilterName[k.filter];
    else if ((k.cmd == 18 || k.cmd == 19) && k.filter > 0 && k.filter <= 8) {
        static const char* kMarks[8] = {"star", "circle", "diamond", "triangle", "moon", "square", "cross", "skull"};
        s = s + " " + kMarks[k.filter - 1];
    }
    return s;
}

const char* companionSetName(int set) {
    static const char* const kSet[7] = {"", "L2", "R2", "L2+R2", "L3", "R3", "L3+R3"};
    return set >= 1 && set <= 6 ? kSet[set] : "";
}

void CompanionKeys::clear() {
    for (CompanionKey& k : slots_) k = CompanionKey();
}

bool CompanionKeys::empty() const {
    for (const CompanionKey& k : slots_)
        if (!k.empty()) return false;
    return true;
}

const CompanionKey& CompanionKeys::at(int slot) const {
    static const CompanionKey kNone;
    return slot >= 0 && slot < kCompKeySlots ? slots_[slot] : kNone;
}

void CompanionKeys::bind(int slot, CompanionKey k) {
    if (slot < 0 || slot >= kCompKeySlots) return;
    if (k.kind == 0) {
        if (k.cmd < 0 || k.cmd >= kCompKeyCmdCount) k = CompanionKey();
        else if (!(filtered(k.cmd) || k.cmd == 18 || k.cmd == 19) || k.filter > 8) k.filter = 0;
        k.id = 0;
    } else if (k.kind > 4 || !k.id || (k.kind == 3 && k.id > 6)) {   // 3 = pet command (PetCmdId 1..6)
        k = CompanionKey();
    } else {
        k.cmd = -1;
        k.filter = 0;
    }
    slots_[slot] = k;
}

std::string CompanionKeys::text() const {
    std::string s = "companionkeys 2\n";
    char b[48];
    for (int i = 0; i < kCompKeySlots; ++i) {
        if (slots_[i].empty()) continue;
        const CompanionKey& k = slots_[i];
        snprintf(b, sizeof b, "%d %d %lu %d\n", i, (int)k.kind,
                 (unsigned long)(k.kind == 0 ? (uint32_t)k.cmd : k.id), (int)k.filter);
        s += b;
    }
    return s;
}

bool CompanionKeys::save(const char* path) const {
    return savepaths::writeFileAtomic(path, text());
}

bool CompanionKeys::load(const char* path) {
    savepaths::recoverAtomicWrite(path);   // power died mid-write: the stepped-aside copy is the keys
    clear();
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    char line[128];
    int version = 1;
    savepaths::BoundedLineReader reader(f, 64 * 1024, 4096);
    while (reader.next(line, sizeof line)) {
        int hv = 0;
        if (sscanf(line, "companionkeys %d", &hv) == 1) { version = hv; continue; }
        int slot = -1, a = -1, filter = 0;
        unsigned long long id = 0;
        CompanionKey k;
        if (version >= 2) {   // "slot kind id filter"
            if (sscanf(line, "%d %d %llu %d", &slot, &a, &id, &filter) < 3) continue;
            if (a < 0 || a > 4 || id > 0xFFFFFFFFull) continue;
            k.kind = (uint8_t)a;
            if (k.kind == 0) {
                if (id >= (unsigned long long)kCompKeyCmdCount) continue;
                k.cmd = (int8_t)id;
            } else k.id = (uint32_t)id;
        } else {              // the old "slot cmd filter" (orders/emotes, 24 slots)
            int cmd = -1;
            if (sscanf(line, "%d %d %d", &slot, &cmd, &filter) < 2) continue;
            if (cmd < 0 || cmd >= kCompKeyCmdCount) continue;
            k.cmd = (int8_t)cmd;
        }
        if (slot < 0 || slot >= kCompKeySlots) continue;
        k.filter = (uint8_t)(filter >= 0 && filter <= 8 ? filter : 0);
        bind(slot, k);
    }
    fclose(f);
    return true;
}
