// The walking map of a tile (w3d_nav.h), built from converted data.
#pragma once
#include <cstdint>
#include <vector>

namespace w3d {

struct NavSource {
    const uint8_t* coll = nullptr;     // a validated COLL entry
    const uint8_t* ground = nullptr;   // a validated GRND entry
};

// The NAVM entry of the tile whose min corner is (originX, originY). 'around' is the tile and its neighbours
// (their geometry reaches over the edges). continent: map 0 or 1, which the server builds with a smaller agent.
// Empty: nothing walkable.
std::vector<uint8_t> buildNavTile(const std::vector<NavSource>& around, float originX, float originY, bool continent,
                                  unsigned threads);

}   // namespace w3d
