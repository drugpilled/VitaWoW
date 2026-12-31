// Paths for offline creatures over the converted walking map (w3d_nav.h), queried as the vanilla server queries its
// movement maps (vMaNGOS PathFinder: nearest polygons, polygon path, smoothed points 2 yd apart).
#pragma once
#include <cstdint>
#include <utility>
#include <vector>

namespace navwalk {

// The NAVM entries in memory just now (the streamer's, valid until the next call): squares of tiles that are gone are
// dropped, new tiles become available. Squares are unpacked only when a path crosses them.
struct TileBlob {
    uint32_t id;
    const uint8_t* data;
    uint32_t size;
};
void setTiles(const TileBlob* tiles, size_t n);
void clear();

struct Point {
    float x, y, z;
};
// The way from 'from' to 'to' (world coordinates). False: no walking map here (not converted, not loaded yet, or an end
// off the map); the caller moves as it did without one. True with 'complete' false: the way ends short of 'to'.
bool findPath(const Point& from, const Point& to, std::vector<Point>& out, bool* complete);

size_t squaresLoaded();   // tests

}   // namespace navwalk
