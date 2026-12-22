// companion_keys.hpp — WoWVita: the companion hotkey sets on the rear touchpad (L2 = its left half, R2 = its right half,
// both = the third set), like the L1 / R1 hotbar sets but holding companion orders. Pure logic (no GL, no platform), so the
// PC test drives it.
//
// Addressing matches the hotbar's buttons: slot = (set - 1) * 8 + button, set 1 L2, 2 R2, 3 L2+R2; button 0..3 = D-pad up,
// right, down, left; 4..7 = face X (top), A (right), B (bottom), Y (left). Every one of the 24 slots is bindable (the
// companion sets have no fixed actions). Saved per character as companion_keys_<charKey>.txt (char_key.hpp), one "slot cmd filter" line each.
#pragma once
#include <stdint.h>

#include <string>

constexpr int kCompKeySets = 3, kCompKeyButtons = 8, kCompKeySlots = kCompKeySets * kCompKeyButtons;
constexpr int kCompCmdCount = 21;      // the companions page's ".z" orders (companionCommand)
constexpr int kCompFilterCount = 5;    // the page's "Who" row: all, tank, healer, melee, ranged
// The Chat > More > Emotes page's emotes are bindable too: cmd kCompCmdCount + index into
// companionEmoteId's list (same file format, so old saves load unchanged and an old build
// simply drops emote slots it does not know).
constexpr int kCompEmoteCount = 12;
constexpr int kCompKeyCmdCount = kCompCmdCount + kCompEmoteCount;

struct CompanionKey {
    int8_t cmd = -1;                   // order index, or kCompCmdCount + emote index; -1 = empty
    uint8_t filter = 0;                // the "Who" filter at the time it was bound (only orders 4..9 use it)
    bool empty() const { return cmd < 0; }
    bool emote() const { return cmd >= kCompCmdCount && cmd < kCompKeyCmdCount; }
};

// The emote a key performs: a TextEmotes.dbc id, or 1000 sit / 1003 sleep (stand-state toggles,
// the Emotes page's ids). 0 when the key is not an emote. Index form for the binding UI.
int companionEmoteId(int emoteIndex);
int companionEmoteIndexForId(int emoteId);   // -1: not on the Emotes page
const char* companionEmoteName(int emoteIndex);

// The ".z" chat line of an order (the server's / single player's companions read it); "" when out of range.
std::string companionCommand(int cmd, int filter, bool offline = true);
// Short names for the bars and hints ("Attack", "Come", "Focus it"); filtered orders add the role ("Come: Healer").
const char* companionCommandName(int cmd);
std::string companionKeyLabel(const CompanionKey& k);
// "L2", "R2", "L2+R2" for set 1..3; "" otherwise.
const char* companionSetName(int set);
// The rear touchpad's halves -> the set they hold (0 none, 1 L2, 2 R2, 3 both).
inline int companionSetOf(bool rearL, bool rearR) { return (rearL ? 1 : 0) | (rearR ? 2 : 0); }

class CompanionKeys {
public:
    CompanionKeys() { clear(); }
    void clear();
    bool empty() const;
    const CompanionKey& at(int slot) const;
    void bind(int slot, CompanionKey k);   // k.cmd < 0 clears the slot
    bool load(const char* path);
    bool save(const char* path) const;
    std::string text() const;               // what save() writes

private:
    CompanionKey slots_[kCompKeySlots];
};
