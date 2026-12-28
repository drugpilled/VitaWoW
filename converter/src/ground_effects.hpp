#pragma once
// How the 1.12 ground effect tables refer to each other. GroundEffectTexture names up to four plants by a number that
// is NOT GroundEffectDoodad's id: that table has a column of its own for it, numbered from 0 while the ids start at 1
// (row 1: tag 0, ElwFlo01.mdl). Looking the number up among the ids gave every effect the plant of the row before the
// right one, which shows where one zone's rows end and the next one's begin: Silverpine's effects held a Durotar
// plant (DurIbu01), Tirisfal's a Barrens grass (BarGra08), Alterac's an Arathi bush (ArhBus01). Wrath's table has
// dropped the column and is looked up by id.
#include <array>
#include <cctype>
#include <cstdint>
#include <string>

namespace w3d {
namespace groundfx {

// The column to look a plant up by, from the column its model name is in: id, tag, name (1.12) or id, name (Wrath).
inline uint32_t keyColumn(uint32_t nameColumn) { return nameColumn == 2 ? 1u : 0u; }

inline bool isElwynnModel(const std::string& name) {
    const size_t cut = name.find_last_of("\\/");
    const std::string base = cut == std::string::npos ? name : name.substr(cut + 1);
    return base.size() > 3 && std::tolower((unsigned char)base[0]) == 'e' && std::tolower((unsigned char)base[1]) == 'l' &&
           std::tolower((unsigned char)base[2]) == 'w';
}

// Number 0 is ambiguous where plants are looked up by tag: it is a real plant (ElwFlo01, an Elwynn flower) and may
// also be a slot left empty. It counts as the flower only beside another Elwynn plant.
inline bool zeroIsAPlant(const std::array<std::string, 4>& names) {
    for (const std::string& n : names) if (isElwynnModel(n)) return true;
    return false;
}

}  // namespace groundfx
}  // namespace w3d
