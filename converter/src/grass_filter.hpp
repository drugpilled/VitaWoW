#pragma once
// Silverpine ground-effect filtering (#95, fixed): Classic Silverpine Forest does not use the bright
// yellow-green Elwynn/Westfall grass models. Two defects kept the original fix from ever applying:
//   1. The tile range it checked (x 33-42, y 19-28) is not Silverpine. With minX = (31 - tileY) * 533
//      and minY = (31 - tileX) * 533 that rectangle sits at world x 1600..6933, y -5866..-533
//      (Redridge/Duskwood latitudes, far east) - Silverpine (Fenris Isle: world 935.9, 686.4) is
//      around tiles x 29-32, y 27-32.
//   2. Built effects were cached by effect id alone, across all tiles, so whichever tile converted
//      first decided the models for every later tile - the filter could not apply per zone at all.
// The zone test is now per terrain chunk, from the chunk's MCNK area id resolved through AreaTable
// parents to Silverpine (130); the corrected tile rectangle is only a fallback when area data is
// missing. The effect cache key carries the filtered flag so both variants can exist.
#include <cctype>
#include <cstdint>
#include <map>
#include <string>

namespace w3d {
namespace grassfilter {

inline std::string lower(std::string s) {
    for (char& c : s) c = (char)std::tolower((unsigned char)c);
    return s;
}

// Bright Elwynn/Westfall grass models, by file name (bare or pathed). GroundEffectDoodad.dbc
// names them with the abbreviated zone prefixes Elw* / Wes* (ElwGra01.mdl, ElwFlo01.mdl,
// WesGra01.mdl, WesBus01.mdl, WesWea01.mdl) - never the full "Elwynn"/"Westfall", which is why
// the original substring test matched nothing in real client data and the filter never fired.
inline bool isBrightGrassModel(const std::string& name) {
    const size_t cut = name.find_last_of("\\/");
    const std::string base = lower(cut == std::string::npos ? name : name.substr(cut + 1));
    return base.rfind("elw", 0) == 0 || base.rfind("wes", 0) == 0 ||
           base.find("elwynn") != std::string::npos || base.find("westfall") != std::string::npos;
}

inline bool isAzerothMap(const std::string& map) { return map.empty() || lower(map) == "azeroth"; }

// Fallback only (no AreaTable / unknown area id): tiles covering Silverpine and its immediate
// borders. Fenris Isle (935.9, 686.4) lands in tile x 29-30, y 29-30 by the origin formula above.
inline bool silverpineTileFallback(int tileX, int tileY) {
    return tileX >= 29 && tileX <= 32 && tileY >= 27 && tileY <= 32;
}

constexpr uint32_t kSilverpineAreaId = 130;

// True when areaId is Silverpine or a subzone of it (parent chain, cycle-safe).
inline bool areaIsSilverpine(uint32_t areaId, const std::map<uint32_t, uint32_t>& parentOf) {
    for (int depth = 0; areaId && depth < 16; ++depth) {
        if (areaId == kSilverpineAreaId) return true;
        const auto it = parentOf.find(areaId);
        if (it == parentOf.end() || it->second == areaId) return false;
        areaId = it->second;
    }
    return false;
}

// Cache/def key: the same effect id exists in a filtered (Silverpine) and unfiltered variant.
inline uint32_t effectKey(uint32_t effectId, bool filtered) { return (effectId << 1) | (filtered ? 1u : 0u); }

}  // namespace grassfilter
}  // namespace w3d
