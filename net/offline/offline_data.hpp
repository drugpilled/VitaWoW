// offline_data.hpp — loader for the versioned, indexable .w3do offline world pack.
//
// The pack is produced on the PC by tools/offline_data/export_offline_data.py (see
// docs/OFFLINE_DATA_FORMAT.md). It holds only immutable, server-authoritative data: creature
// templates, spawns, loot, items, a small spell subset, quests, faction hostility and the four
// PartyBot templates. Mutable progression lives in the save file (offline_save.hpp).
//
// The loader is defensive: every count is bounded, the section table is validated, strings are
// length-capped and the total unpacked size is limited, so a corrupt SD-card file cannot make the
// 3DS allocate or read out of bounds.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "offline_core.hpp"

namespace w3n {
namespace offline {

constexpr uint32_t kWorldDataMaxBytes = 64u << 20;   // one section unpacked (the shipped LTXT is ~39 MB)
// All sections unpacked together. The shipped pack totals ~79 MB unpacked, so this leaves
// headroom for growth while still bounding the total inflate work and retained bodies a
// damaged or hostile pack can force, however its sections are arranged or aliased.
constexpr uint32_t kWorldDataMaxUnpackedBytes = 128u << 20;
constexpr uint16_t kWorldDataVersion = 1;

// Loads 'path'. On failure returns false and fills 'err'; 'out' is left empty. Of the pack's translations only those of
// 'textLang' are kept (0 English: none; < 0: all): the five languages together are 56 MB of the Vita's 280 MB heap.
bool loadWorldData(const char* path, WorldData& out, std::string& err, int textLang = -1);
// WoWVita: spellidx.txt (the converter's, from the game's own DBCs): cast times, durations, ranges, radii
bool loadSpellIndex(const char* path, WorldData& w);
// remainders 22 (I4): spells.txt "@randprop id name" lines - the suffix of a random-property item's
// name, for the auction search (Item::GetLocalizedNameWithSuffix). Older conversions: none, base name only.
bool loadRandPropNames(const char* path, WorldData& w);
bool loadWorldDataBuffer(const uint8_t* data, size_t size, WorldData& out, std::string& err, int textLang = -1);
// Bundled open-source offline translations (converter package payload, zlib LTXT):
// merges the rows of language 'lang' (all of them when lang < 0) over the pack's texts;
// absent/corrupt = English. Returns how many were merged, so a file holding only other
// languages does not block the caller's fallback copy.
size_t loadLocalizedTextsFile(const char* path, WorldData& w, int lang = -1);

// A built-in fallback used by tests and by `Offline` when no pack is on the SD card yet: the same
// data the sample exporter writes, in C++. It keeps M1..M5 playable without a PC conversion.
bool buildSampleWorldData(WorldData& out);

}  // namespace offline
}  // namespace w3n
