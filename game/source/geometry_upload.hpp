#pragma once
// Explicit static vertex/index ranges: the compatibility backend may upload
// them once instead of growing one VBO and creating one IBO per draw.
#include <cstdint>
#include <cstddef>
#if defined(W3D_COMPAT)
extern "C" void compatDeclareGeometry(const void*, uint32_t bytes, uint8_t indexWidth);
extern "C" void compatRetireGeometry(const void*, uint32_t bytes);
inline void declareGeometry(const void* p, uint64_t bytes, uint8_t width = 0) {
    if (p && bytes && bytes <= UINT32_MAX) compatDeclareGeometry(p, (uint32_t)bytes, width);
}
inline void retireGeometry(const void* p, uint32_t bytes) { compatRetireGeometry(p, bytes); }
#else
inline void declareGeometry(const void*, uint64_t, uint8_t = 0) {}
inline void retireGeometry(const void*, uint32_t) {}
#endif
inline void declareGeometryRange(const uint8_t* blob, uint32_t size, uint32_t offset,
                                 uint32_t count, uint32_t stride, uint8_t width = 0) {
    const uint64_t bytes = uint64_t(count) * stride;
    if (blob && offset <= size && bytes <= size - offset) declareGeometry(blob + offset, bytes, width);
}
template<class Vertex, class Header>
inline void declareMeshGeometry(const uint8_t* blob, uint32_t size, const Header* h) {
    declareGeometryRange(blob, size, h->offVertices, h->vertexCount, sizeof(Vertex));
    declareGeometryRange(blob, size, h->offIndices, h->indexCount, sizeof(uint16_t), 2);
}
