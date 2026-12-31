// occ_gpu.hpp — w3docc --gpu: the PVS's eyes drawn and tested by the graphics card (OpenGL 4.5), a batch of eyes at a time.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace occgpu {

// One part of a mesh at one detail level, placed in the world.
struct Draw {
    uint32_t indexCount, firstIndex;
    int32_t baseVertex;
    uint32_t place;   // index of its placement (0: identity)
    uint32_t item;    // what is marked when a pixel of it shows
    uint32_t faces;   // bit f: it can reach cube face f (occ_gpu.cpp faces[]); the other faces skip it
};
enum Winding { kModelCulled = 0, kGroundCulled = 1, kTwoSided = 2, kWindings = 3 };
struct Eye {
    float pos[3];
    float farSinLim;                      // -2: no far check for this eye
    std::vector<Draw> occ[kWindings];     // writes depth
    std::vector<Draw> test[kWindings];    // marks its item where it shows
};

struct Setup {
    std::vector<float> verts;             // x y z
    std::vector<uint32_t> indices;
    std::vector<float> places;            // 12 per placement: 3 rows of a 3x4 matrix (the first: identity)
    uint32_t items = 0;
    float modelSign = 1, windSign = 1;    // which winding faces the front
    float farR = 0;
    int res = 256;
};

class Gpu {
public:
    Gpu();
    ~Gpu();
    // false (with why): no usable graphics card here. allowSoftware: also a software OpenGL (tests).
    bool init(const Setup& s, bool allowSoftware, std::string& why);
    const std::string& name() const;
    size_t maxBatch() const;              // eyes per run() that the buffers hold
    // Per eye: the items seen, in ascending order, and whether anything past farR could show.
    // false: the card gave up (driver reset, out of memory); seen and farSeen are then not to be used.
    bool run(const std::vector<Eye>& eyes, std::vector<std::vector<uint32_t>>& seen, std::vector<uint8_t>& farSeen);
private:
    struct Impl;
    Impl* d;
};

}  // namespace occgpu
