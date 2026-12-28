// Read-side validation of pack blob headers (collision inputs, and the model /
// water / texture blobs beside them). No allocations, and checked before the
// streamer publishes any pointers or builds a heightfield.
#pragma once
#include "w3d_ground.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace w3d_integrity {
enum class Error : uint8_t { None, Header, Tile, Transform, Layout, Index, Grid, Flags };

inline bool finiteHeight(double z) { return std::isfinite(z) && std::abs(z) <= 1000000.0; }
inline bool tileOrigin(uint32_t x, uint32_t y, const float* origin, uint32_t expected) {
    constexpr float ts = W3D_GROUND_TILE_SIZE;
    return x < 64 && y < 64 && w3d_tile_id(x,y) == expected &&
           std::isfinite(origin[0]) && std::isfinite(origin[1]) &&
           std::abs(origin[0] - (32.0f - y - 1.0f) * ts) <= 0.05f &&
           std::abs(origin[1] - (32.0f - x - 1.0f) * ts) <= 0.05f;
}
struct Range { uint64_t begin, end; };
inline bool section(uint32_t offset, uint64_t count, size_t unit, size_t alignment, size_t header, size_t size, Range& r) {
    if (offset < header || offset % alignment || offset > size || count > (size - offset) / unit) return false;
    r = {offset, offset + count * unit};
    return true;
}
inline bool overlaps(Range a, Range b) {
    return a.begin != a.end && b.begin != b.end && a.begin < b.end && b.begin < a.end;
}
inline bool aligned(const uint8_t* b) {
    return b && reinterpret_cast<uintptr_t>(b) % alignof(uint32_t) == 0;
}

inline Error collision(const uint8_t* b, size_t size, uint32_t tile) {
    if (!aligned(b) || size < sizeof(W3dCollHeader)) return Error::Header;
    W3dCollHeader h;
    std::memcpy(&h, b, sizeof h);
    if (!tileOrigin(h.tileX, h.tileY, h.origin, tile)) return Error::Tile;
    if (!(h.zScale > 0) || !finiteHeight(h.origin[2] - 32768.0 * h.zScale) ||
        !finiteHeight(h.origin[2] + 32767.0 * h.zScale)) return Error::Transform;
    if (!h.gridN || h.gridN > 256 || !h.triCount || !h.indexCount) return Error::Grid;
    const uint32_t count = h.gridN * h.gridN;
    // Revision 21 appended offMeta/metaVersion to the header (48 -> 56 bytes). A legacy blob's cells start
    // at byte 48, inside the new header: it has no metadata, and the words read as offMeta/metaVersion are
    // cell data. Only a blob whose sections start past the full new header may claim metadata.
    const bool legacyHeader = h.offCells < sizeof h;
    const size_t header = legacyHeader ? sizeof h - 2 * sizeof(uint32_t) : sizeof h;
    const bool hasMeta = !legacyHeader && h.metaVersion == W3D_COLL_META_VERSION;
    if (!legacyHeader && h.metaVersion != 0 && !hasMeta) return Error::Header;
    if (!legacyHeader && !hasMeta && h.offMeta) return Error::Header;
    Range cells, index, tris, meta{};
    if (!section(h.offCells, count + 1, sizeof(uint32_t), alignof(uint32_t), header, size, cells) ||
        !section(h.offIndex, h.indexCount, sizeof(uint32_t), alignof(uint32_t), header, size, index) ||
        !section(h.offTris, h.triCount, sizeof(W3dCollTri), alignof(W3dCollTri), header, size, tris) ||
        (hasMeta && !section(h.offMeta, h.triCount, sizeof(uint32_t), alignof(uint32_t), header, size, meta)) ||
        overlaps(cells,index) || overlaps(cells,tris) || overlaps(index,tris) ||
        (hasMeta && (overlaps(cells,meta) || overlaps(index,meta) || overlaps(tris,meta)))) return Error::Layout;
    const auto* start = reinterpret_cast<const uint32_t*>(b + h.offCells);
    const auto* ix = reinterpret_cast<const uint32_t*>(b + h.offIndex);
    const auto* tri = reinterpret_cast<const W3dCollTri*>(b + h.offTris);
    if (start[0] || start[count] != h.indexCount) return Error::Grid;
    for (uint32_t c = 0; c < count; ++c)
        if (start[c] > start[c+1] || start[c+1] > h.indexCount) return Error::Grid;
    for (uint32_t i = 0; i < h.triCount; ++i) {
        if (tri[i].flags & ~(W3D_COLL_WALL | W3D_COLL_M2 | W3D_COLL_FLOOR_ONLY)) return Error::Flags;
        if ((tri[i].flags & W3D_COLL_FLOOR_ONLY) && (tri[i].flags & (W3D_COLL_WALL | W3D_COLL_M2))) return Error::Flags;
    }
    // Converter appends ascending triangle IDs to each cell; enforce that
    // ordering and reject references outside the triangle's quantised bounds.
    // Two code units of tolerance cover rounding across cell seams.
    auto cell = [&](int q) { return std::clamp(q * int(h.gridN) / 65535, 0, int(h.gridN)-1); };
    auto span = [&](const uint16_t* v, int margin, int& lo, int& hi) {
        lo = cell(int(std::min({v[0],v[1],v[2]})) - margin);
        hi = cell(int(std::max({v[0],v[1],v[2]})) + margin);
    };
    for (uint32_t c = 0; c < count; ++c) {
        for (uint32_t k = start[c]; k < start[c+1]; ++k) {
            if (ix[k] >= h.triCount || (k > start[c] && ix[k] <= ix[k-1])) return Error::Index;
            int x0,x1,y0,y1;
            span(tri[ix[k]].x, 2, x0,x1); span(tri[ix[k]].y, 2, y0,y1);
            const int x = int(c % h.gridN), y = int(c / h.gridN);
            if (x < x0 || x > x1 || y < y0 || y > y1) return Error::Grid;
        }
    }
    // Prove all cells unambiguously covered by the original bounding box
    // have their reference. Near a quantisation seam the old writer may
    // legitimately choose either adjoining cell. In that case still require
    // at least one reference inside the possible bounding box.
    uint64_t mandatory = 0;
    for (uint32_t i = 0; i < h.triCount; ++i) {
        int x0,x1,y0,y1;
        span(tri[i].x, -2, x0,x1); span(tri[i].y, -2, y0,y1);
        mandatory += x1 >= x0 && y1 >= y0 ? uint64_t(x1-x0+1)*(y1-y0+1) : 1;
        if (mandatory > h.indexCount) return Error::Grid;
    }
    for (uint32_t i = 0; i < h.triCount; ++i) {
        int x0,x1,y0,y1;
        span(tri[i].x, -2, x0,x1); span(tri[i].y, -2, y0,y1);
        const bool certain = x0 <= x1 && y0 <= y1;
        if (!certain) { span(tri[i].x, 2, x0,x1); span(tri[i].y, 2, y0,y1); }
        bool found = false;
        for (int y=y0; y<=y1; ++y) {
            for (int x=x0; x<=x1; ++x) {
                uint32_t c = uint32_t(y)*h.gridN+uint32_t(x);
                const bool present = std::binary_search(ix+start[c],ix+start[c+1],i);
                if (certain && !present) return Error::Grid;
                found |= present;
                if (!certain && found) break;
            }
            if (!certain && found) break;
        }
        if (!found) return Error::Grid;
    }
    return Error::None;
}

inline constexpr size_t groundSize = sizeof(W3dGroundHeader) + 256 * sizeof(W3dGroundChunk);
inline Error ground(const uint8_t* b, size_t size, uint32_t tile) {
    if (!aligned(b) || size != groundSize) return Error::Header;
    const auto& h = *reinterpret_cast<const W3dGroundHeader*>(b);
    if (h.chunkCount != 256) return Error::Header;
    if (!tileOrigin(h.tileX,h.tileY,h.origin,tile)) return Error::Tile;
    if (!(h.zScale > 0) || !finiteHeight(h.origin[2]) ||
        !finiteHeight(h.origin[2] + 65535.0 * h.zScale)) return Error::Transform;
    const auto* ch = reinterpret_cast<const W3dGroundChunk*>(b + sizeof h);
    bool any = false;
    for (int i=0;i<256;++i) {
        if (ch[i].flags & ~W3D_GROUND_CHUNK_PRESENT) return Error::Flags;
        any |= (ch[i].flags & W3D_GROUND_CHUNK_PRESENT) != 0;
    }
    return any ? Error::None : Error::Grid;
}

// LIQD participates in swimming, water walking and fall termination, so
// it must also publish independently of its visual water mesh.
inline Error liquid(const uint8_t* b, size_t size, uint32_t tile) {
    if (!aligned(b) || size < sizeof(W3dLiquidHeader)) return Error::Header;
    const auto& h = *reinterpret_cast<const W3dLiquidHeader*>(b);
    const float origin[3] = {h.maxX - W3D_GROUND_TILE_SIZE,h.maxY - W3D_GROUND_TILE_SIZE,0};
    if (!tileOrigin(h.tileX,h.tileY,origin,tile)) return Error::Tile;
    if (!h.chunkCount || h.chunkCount > 256) return Error::Grid;
    Range indices,chunks;
    if (!section(h.offChunkIndex,256,sizeof(uint16_t),alignof(uint16_t),sizeof h,size,indices) ||
        !section(h.offChunks,h.chunkCount,sizeof(W3dLiquidChunk),alignof(W3dLiquidChunk),sizeof h,size,chunks) ||
        overlaps(indices,chunks)) return Error::Layout;
    const auto* ix=reinterpret_cast<const uint16_t*>(b+h.offChunkIndex);
    const auto* ch=reinterpret_cast<const W3dLiquidChunk*>(b+h.offChunks);
    for (unsigned i=0;i<256;++i) if (ix[i]!=0xffff && ix[i]>=h.chunkCount) return Error::Index;
    for (unsigned i=0;i<h.chunkCount;++i) {
        if (!finiteHeight(ch[i].base-1024.0) || !finiteHeight(ch[i].base+1024.0)) return Error::Transform;
        for (auto flags:ch[i].cell) if (flags!=W3D_LIQ_DRY && (flags & ~(W3D_LIQ_KIND|W3D_LIQ_DEEP|W3D_LIQ_WMO))) return Error::Flags;
        if (ch[i].offHeights==W3D_LIQ_FLAT) continue;
        Range heights;
        if (!section(ch[i].offHeights & ~W3D_LIQ_PERCELL,
                     (ch[i].offHeights & W3D_LIQ_PERCELL)?256:81,sizeof(int16_t),alignof(int16_t),sizeof h,size,heights) ||
            overlaps(heights,indices) || overlaps(heights,chunks)) return Error::Layout;
    }
    return Error::None;
}

// TERR drives the legacy fallback heightfield even if GRND is present.
// Validate before buildHeightField and terrainLodCaps consume its arrays.
// Older TERR headers ended before offTex2 or shadowKeys.
inline Error terrain(const uint8_t* b, size_t size, uint32_t tile) {
    constexpr size_t minimum = offsetof(W3dTerrainHeader, offTex2);
    if (!aligned(b) || size < minimum) return Error::Header;
    W3dTerrainHeader h{};
    std::memcpy(&h,b,minimum);
    if (!tileOrigin(h.tileX,h.tileY,h.origin,tile)) return Error::Tile;
    size_t header = minimum;
    if (h.offTexIds >= minimum+sizeof(uint32_t)) {
        header = minimum+sizeof(uint32_t);
        if (size < header) return Error::Header;
        std::memcpy(&h.offTex2,b+minimum,sizeof(uint32_t));
    }
    if (h.offTexIds >= sizeof h) {
        header = sizeof h;
        if (size < header) return Error::Header;
        std::memcpy(&h.shadowKeys,b+offsetof(W3dTerrainHeader,shadowKeys),sizeof(uint32_t));
        if (h.shadowKeys != 0 && h.shadowKeys != 3) return Error::Flags;
    }
    if (!finiteHeight(h.origin[2]) || !h.vertexCount || h.vertexCount > 65536) return Error::Transform;
    for (int c=0;c<3;++c)
        if (!(h.posScale[c] > 0) || !finiteHeight(h.posScale[c]) || !finiteHeight(h.posOffset[c])) return Error::Transform;
    Range r[5]{};
    if (!section(h.offTexIds,h.texCount,sizeof(uint32_t),alignof(uint32_t),header,size,r[0]) ||
        !section(h.offBatches,h.batchCount,sizeof(W3dTerrainBatch),alignof(W3dTerrainBatch),header,size,r[1]) ||
        !section(h.offVertices,h.vertexCount,sizeof(W3dTerrainVertex),alignof(W3dTerrainVertex),header,size,r[2]) ||
        !section(h.offIndices,h.indexCount,sizeof(uint16_t),alignof(uint16_t),header,size,r[3]) ||
        (h.offTex2 && !section(h.offTex2,h.batchCount,sizeof(uint16_t),alignof(uint16_t),header,size,r[4]))) return Error::Layout;
    for (int i=0;i<5;++i) for (int j=i+1;j<5;++j) if (overlaps(r[i],r[j])) return Error::Layout;
    const auto* v = reinterpret_cast<const W3dTerrainVertex*>(b+h.offVertices);
    for (uint32_t i=0;i<h.vertexCount;++i) {
        const double x=v[i].x*double(h.posScale[0])+h.posOffset[0], y=v[i].y*double(h.posScale[1])+h.posOffset[1];
        const double z=v[i].z*double(h.posScale[2])+h.posOffset[2]+h.origin[2];
        if (!std::isfinite(x) || !std::isfinite(y) || x < -1 || y < -1 ||
            x > W3D_GROUND_TILE_SIZE+1 || y > W3D_GROUND_TILE_SIZE+1 || !finiteHeight(z)) return Error::Transform;
    }
    const auto* ix=reinterpret_cast<const uint16_t*>(b+h.offIndices);
    for (uint32_t i=0;i<h.indexCount;++i) if (ix[i]>=h.vertexCount) return Error::Index;
    const auto* batches=reinterpret_cast<const W3dTerrainBatch*>(b+h.offBatches);
    const auto* tex2=h.offTex2 ? reinterpret_cast<const uint16_t*>(b+h.offTex2) : nullptr;
    uint64_t total=0;
    for (uint32_t i=0;i<h.batchCount;++i) {
        const auto& a=batches[i];
        if (a.tex0>=h.texCount || a.tex1>=h.texCount || (tex2 && tex2[i]>=h.texCount)) return Error::Index;
        for (int c=0;c<3;++c)
            if (!std::isfinite(a.bmin[c]) || !std::isfinite(a.bmax[c]) || a.bmin[c]>a.bmax[c]) return Error::Transform;
        for (int l=0;l<W3D_TERRAIN_LODS;++l) {
            if (a.firstIndex[l]>h.indexCount || a.indexCount[l]>h.indexCount-a.firstIndex[l] || a.indexCount[l]%3) return Error::Index;
            total+=a.indexCount[l];
            if (total>h.indexCount) return Error::Index;
        }
    }
    return total == h.indexCount ? Error::None : Error::Index;
}

// MODL: the core arrays the streamer and renderer index without further checks
// (texture ids, submeshes, vertices, indices) lie inside the blob, past the
// header this blob actually carries and clear of each other; every submesh
// range and every index names something real. The optional sections behind
// the core (vertex colours, LODs, UV animation, portals, room fog, the fx
// footer) keep their own checked accessors in w3d_format.h / w3d_fx.h, which
// answer "none" for a broken table instead of refusing the model. A submesh
// naming a texture past the model's list is likewise not refused here: the
// streamer rewrites it to untextured in place (6.99, real packs carry some),
// and that write is inside the blob once the submesh section is proven.
// Older blobs end their header earlier (the sections start right after the
// header the converter knew), so the header's extent is read off the first
// section, exactly as the optional-section accessors infer it.
inline Error model(const uint8_t* b, size_t size) {
    constexpr size_t core = offsetof(W3dModelHeader, uvScale);
    if (!aligned(b) || size < core) return Error::Header;
    W3dModelHeader h{};
    std::memcpy(&h, b, core);
    const uint32_t first = std::min(std::min(h.offTexIds, h.offSubmeshes),
                                    std::min(h.offVertices, h.offIndices));
    size_t header = core;
    for (uint32_t end : {W3D_MODEL_HDR_UV_END, W3D_MODEL_HDR_LOD_END, W3D_MODEL_HDR_UVA_END,
                         W3D_MODEL_HDR_PORTAL_END, W3D_MODEL_HDR_LODERR_END,
                         W3D_MODEL_HDR_COLOR_END, W3D_MODEL_HDR_FOG_END})
        if (first >= end) header = end;
    if (size < header) return Error::Header;
    for (int c = 0; c < 3; ++c)
        if (!(h.posScale[c] > 0) || !std::isfinite(h.posScale[c]) || !std::isfinite(h.posOffset[c]) ||
            !std::isfinite(h.bmin[c]) || !std::isfinite(h.bmax[c])) return Error::Transform;
    if (!std::isfinite(h.radius) || h.radius < 0) return Error::Transform;
    Range r[4]{};
    if (!section(h.offTexIds, h.texCount, sizeof(uint32_t), alignof(uint32_t), header, size, r[0]) ||
        !section(h.offSubmeshes, h.submeshCount, sizeof(W3dSubmesh), alignof(W3dSubmesh), header, size, r[1]) ||
        !section(h.offVertices, h.vertexCount, sizeof(W3dModelVertex), alignof(W3dModelVertex), header, size, r[2]) ||
        !section(h.offIndices, h.indexCount, sizeof(uint16_t), alignof(uint16_t), header, size, r[3]))
        return Error::Layout;
    for (int i = 0; i < 4; ++i) for (int j = i + 1; j < 4; ++j) if (overlaps(r[i], r[j])) return Error::Layout;
    const auto* subs = reinterpret_cast<const W3dSubmesh*>(b + h.offSubmeshes);
    for (uint32_t i = 0; i < h.submeshCount; ++i)
        if (subs[i].firstIndex > h.indexCount || subs[i].indexCount > h.indexCount - subs[i].firstIndex ||
            subs[i].indexCount % 3) return Error::Index;
    const auto* ix = reinterpret_cast<const uint16_t*>(b + h.offIndices);
    for (uint32_t i = 0; i < h.indexCount; ++i) if (ix[i] >= h.vertexCount) return Error::Index;
    return Error::None;
}

// WATR: the visual water mesh of one tile, held to the terrain's standard -
// the header names the tile the entry claims, its sections lie inside the
// blob clear of each other, and every batch's index range and texture frames
// name something real (the renderer indexes the texture table by them).
// Swimming never reads this blob; that is LIQD, validated above.
inline Error water(const uint8_t* b, size_t size, uint32_t tile) {
    if (!aligned(b) || size < sizeof(W3dWaterHeader)) return Error::Header;
    W3dWaterHeader h;
    std::memcpy(&h, b, sizeof h);
    if (!tileOrigin(h.tileX, h.tileY, h.origin, tile)) return Error::Tile;
    if (!finiteHeight(h.origin[2])) return Error::Transform;
    for (int c = 0; c < 3; ++c)
        if (!(h.posScale[c] > 0) || !std::isfinite(h.posScale[c]) || !std::isfinite(h.posOffset[c]))
            return Error::Transform;
    Range r[4]{};
    if (!section(h.offTexIds, h.texCount, sizeof(uint32_t), alignof(uint32_t), sizeof h, size, r[0]) ||
        !section(h.offBatches, h.batchCount, sizeof(W3dWaterBatch), alignof(W3dWaterBatch), sizeof h, size, r[1]) ||
        !section(h.offVertices, h.vertexCount, sizeof(W3dTerrainVertex), alignof(W3dTerrainVertex), sizeof h, size, r[2]) ||
        !section(h.offIndices, h.indexCount, sizeof(uint16_t), alignof(uint16_t), sizeof h, size, r[3]))
        return Error::Layout;
    for (int i = 0; i < 4; ++i) for (int j = i + 1; j < 4; ++j) if (overlaps(r[i], r[j])) return Error::Layout;
    const auto* ix = reinterpret_cast<const uint16_t*>(b + h.offIndices);
    for (uint32_t i = 0; i < h.indexCount; ++i) if (ix[i] >= h.vertexCount) return Error::Index;
    const auto* batches = reinterpret_cast<const W3dWaterBatch*>(b + h.offBatches);
    for (uint32_t i = 0; i < h.batchCount; ++i) {
        const auto& a = batches[i];
        if (a.liquid > W3D_LIQUID_SLIME || a.frames > 30) return Error::Flags;
        if (a.firstIndex > h.indexCount || a.indexCount > h.indexCount - a.firstIndex || a.indexCount % 3)
            return Error::Index;
        if (uint32_t(a.tex) + std::max<uint32_t>(1, a.frames) > h.texCount) return Error::Index;
        for (int c = 0; c < 3; ++c)
            if (!std::isfinite(a.bmin[c]) || !std::isfinite(a.bmax[c]) || a.bmin[c] > a.bmax[c])
                return Error::Transform;
    }
    return Error::None;
}

// TEX: a texture blob the GPU upload can trust whole - header present, a
// format the upload knows, power-of-two dimensions the converter writes
// (8..2048 - its size options are not all capped at the format's documented
// 1024; UI-pack textures, allowUi, may also be A8), a mip
// chain that never shrinks a side below 8, and dataSize exactly the chain's
// bytes, all of them inside the blob. Anything else is drawn white.
inline Error texture(const uint8_t* b, size_t size, bool allowUi = false) {
    if (!b || size < W3D_TEX_DATA_OFFSET) return Error::Header;
    W3dTexHeader h;
    std::memcpy(&h, b, sizeof h);
    const bool known = h.format <= W3D_TEX_RGBA5551 || W3D_TEX_IS_DXT(h.format) ||
                       (allowUi && h.format == 5);   // W3D_TEX_A8 (w3d_ui.h)
    if (!known || (h.flags & ~W3D_TEXF_HAS_ALPHA)) return Error::Flags;
    const uint32_t maxDim = 2048;
    auto dimOk = [&](uint32_t d) { return d >= 8 && d <= maxDim && !(d & (d - 1)); };
    if (!dimOk(h.width) || !dimOk(h.height) || !h.mipCount || h.mipCount > 8) return Error::Header;
    uint64_t need = 0;
    uint32_t w = h.width, hh = h.height;
    for (uint32_t l = 0; l < h.mipCount; ++l) {
        if (w < 8 || hh < 8) return Error::Header;
        need += w3d_tex_level_size(w, hh, h.format);
        w >>= 1; hh >>= 1;
    }
    if (need != h.dataSize || uint64_t(W3D_TEX_DATA_OFFSET) + h.dataSize > size) return Error::Layout;
    return Error::None;
}
} // namespace w3d_integrity
