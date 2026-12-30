// companion_keys.hpp — WoWVita (#267): the rear touchpad's key sections. The pad's four quadrants are L2 / R2 (top) and
// L3 / R3 (bottom); each section (L2/R2, L3/R3) has three sets (left, right, both), like the L1 / R1 hotbar section.
// Any hotkeyable thing binds to any set: companion orders and emotes (cmd), or a spell / item / pet command / pet spell
// (kind + id, the hotbar's ActionSlot kinds). Pure logic (no GL, no platform), so the PC test drives it.
//
// Addressing matches the hotbar's buttons: slot = (set - 1) * 8 + button, set 1 L2, 2 R2, 3 L2+R2, 4 L3, 5 R3,
// 6 L3+R3; button 0..3 = D-pad up, right, down, left; 4..7 = face X (top), A (right), B (bottom), Y (left). Every one
// of the 48 slots is bindable (the sections have no fixed actions). Saved per character as
// companion_keys_<charKey>.txt (char_key.hpp), one "slot kind id filter" line each (kind 0 = order/emote cmd in id);
// the old "slot cmd filter" lines (24 slots, orders/emotes only) still load unchanged.
#pragma once
#include <stdint.h>

#include <string>

constexpr int kCompKeySets = 6, kCompKeyButtons = 8, kCompKeySlots = kCompKeySets * kCompKeyButtons;
constexpr int kCompCmdCount = 21;      // the companions page's ".z" orders (companionCommand)
constexpr int kCompFilterCount = 5;    // the page's "Who" row: all, tank, healer, melee, ranged
// The Chat > More > Emotes page's emotes are bindable too: cmd kCompCmdCount + index into
// companionEmoteId's list (same file format, so old saves load unchanged and an old build
// simply drops emote slots it does not know).
constexpr int kCompEmoteCount = 12;
constexpr int kCompKeyCmdCount = kCompCmdCount + kCompEmoteCount;

struct CompanionKey {
    // kind 0: cmd is an order index, or kCompCmdCount + emote index. Kinds 1..4 match ActionSlot::Type
    // (1 spell, 2 item, 3 pet command, 4 pet spell) with the spell id / item entry / PetCmdId in id.
    uint8_t kind = 0;
    int8_t cmd = -1;                   // kind 0 only; -1 = empty
    uint32_t id = 0;                   // kinds 1..4 only
    uint8_t filter = 0;                // the "Who" filter at the time it was bound (only orders 4..9 use it)
    bool empty() const { return kind == 0 ? cmd < 0 : id == 0; }
    bool emote() const { return kind == 0 && cmd >= kCompCmdCount && cmd < kCompKeyCmdCount; }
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
std::string companionKeyLabel(const CompanionKey& k);   // orders/emotes; "" for spell/item/pet kinds (named by the caller)
// "L2", "R2", "L2+R2", "L3", "R3", "L3+R3" for set 1..6; "" otherwise.
const char* companionSetName(int set);
// The rear touchpad's quadrants -> the section mask they hold: bits 1 top-left (L2), 2 top-right (R2),
// 4 bottom-left (L3), 8 bottom-right (R3). A section's set is its two bits as 1 left / 2 right / 3 both.
inline int companionQuadrant(bool top, bool left) { return top ? (left ? 1 : 2) : (left ? 4 : 8); }
// A rear-panel touch at normalized (x, y), y down from the top edge -> its quadrant bit. The whole pad is
// four equal quadrants split at the centre lines, with no gaps or dead bands (#391: a grip case's rear
// triggers land in the old grip strips / middle cross and must still count). Every point maps to exactly
// one quadrant: the centre lines themselves belong to the right / bottom half. The one mapping platform
// and tests share: top = L2/R2, bottom = L3/R3.
// Which rear section a set belongs to: 2 = L2/R2 (sets 1-3, purple indicator), 3 = L3/R3 (sets 4-6, cyan).
inline int rearSetSection(int set) { return set >= 4 && set <= 6 ? 3 : set >= 1 && set <= 3 ? 2 : 0; }
inline int rearQuadrantBit(float x, float y) { return companionQuadrant(y < 0.5f, x < 0.5f); }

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
