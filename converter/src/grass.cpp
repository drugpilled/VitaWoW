// grass.cpp — WoWVita: the ground effects (grass clumps, flowers, pebbles) of a tile. The original client does not read them from
// the map: every ground texture names an entry of GroundEffectTexture.dbc (MCLY: effectId), that names up to four models of
// GroundEffectDoodad.dbc with weights and an amount; each 8x8 cell of a terrain chunk takes the effect of its strongest texture layer
// (the alpha maps of MCAL) unless the chunk's noEffectDoodad bit for it is set. This writes, per tile, the table of the effects the tile
// uses and, per chunk and cell, which one - the game scatters the clumps itself, near the camera (a GRAS entry, w3d_grass.h).
#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <map>
#include <string>

#include "conv.h"
#include "grass_filter.hpp"
#include "ground_effects.hpp"
#include "w3d_grass.h"
#include "pipeline/m2_loader.hpp"

namespace w3d {

namespace {

struct EffectDef {
    uint32_t models[4] = {0, 0, 0, 0};   // MODL ids in the pool (0 = none)
    uint8_t weight[4] = {0, 0, 0, 0};
    uint8_t amount = 0;
};

struct Tables {
    bool tried = false, ok = false;
    std::map<uint32_t, std::array<std::string, 4>> names;   // GroundEffectTexture id -> model names
    std::map<uint32_t, std::array<uint8_t, 4>> weights;
    std::map<uint32_t, uint8_t> amount;
    std::map<uint32_t, EffectDef> built;                     // grassfilter::effectKey(id, filtered) -> models in the pool
    std::map<uint32_t, uint32_t> areaParent;                 // AreaTable id -> parent area id (zone resolution)
};

uint32_t rd32(const std::vector<uint8_t>& b, size_t p) {
    return p + 4 <= b.size() ? (uint32_t)b[p] | ((uint32_t)b[p + 1] << 8) | ((uint32_t)b[p + 2] << 16) | ((uint32_t)b[p + 3] << 24) : 0u;
}

}  // namespace

void emitGrass(const Options& o, const DataDir& data, const std::vector<uint8_t>& b, PackWriter& pack, ConvStats& st) {
    static Tables T;
    if (!T.tried) {
        T.tried = true;
        DbcTable gt, gd;
        if (gt.load(data, "GroundEffectTexture.dbc") && gd.load(data, "GroundEffectDoodad.dbc") && gt.fields >= 6) {   // 1.12.1: ID, doodad[4], amount, terrain (7 fields, no weights); later clients add weights[4] (11)
            std::map<uint32_t, std::string> doodad;
            // Which column holds the model file name: the one whose strings start at a string boundary and end in .mdl/.mdx/.m2 (the log of a
            // real client showed names cut at the front: column 1 was not the string offset there).
            auto isModel = [](const std::string& n) {
                std::string l;
                for (char c : n) l += (char)std::tolower((unsigned char)c);
                auto ends = [&](const char* e) { const size_t k = std::strlen(e); return l.size() > k && l.compare(l.size() - k, k, e) == 0; };
                return ends(".mdl") || ends(".mdx") || ends(".m2");
            };
            uint32_t col = 1;
            size_t bestHits = 0;
            for (uint32_t c = 0; c < gd.fields; ++c) {
                size_t hits = 0;
                for (uint32_t r = 0; r < gd.records; ++r) {
                    const uint32_t off = gd.u32(r, c);
                    if (!off || off >= gd.strSize) continue;
                    const size_t base = 20 + (size_t)gd.records * gd.recSize;
                    if (gd.b[base + off - 1] != 0) continue;   // not the start of a string
                    if (isModel(gd.str(r, c))) ++hits;
                }
                std::printf("  GroundEffectDoodad column %u: %zu of %u rows are model names\n", c, hits, gd.records);
                if (hits > bestHits) { bestHits = hits; col = c; }
            }
            for (uint32_t r = 0; r < gd.records && r < 6; ++r) {
                std::printf("  GroundEffectDoodad row %u (recSize %u):", r, gd.recSize);
                for (uint32_t c = 0; c < gd.fields; ++c) std::printf(" %u", gd.u32(r, c));
                std::printf("  -> '%s'\n", gd.str(r, col).c_str());
            }
            const uint32_t keyCol = groundfx::keyColumn(col);
            for (uint32_t r = 0; r < gd.records; ++r) doodad[gd.u32(r, keyCol)] = gd.str(r, col);
            std::printf("  GroundEffectDoodad: plants looked up by column %u\n", keyCol);
            size_t zeroPlants = 0, zeroEmpty = 0;
            for (uint32_t r = 0; r < gt.records; ++r) {
                const uint32_t id = gt.u32(r, 0);
                std::array<std::string, 4> n;
                std::array<uint8_t, 4> w{};
                auto slot = [&](int k) {
                    auto it = doodad.find(gt.u32(r, 1 + k));
                    if (it != doodad.end()) n[(size_t)k] = it->second;
                    w[(size_t)k] = gt.fields >= 9 ? (uint8_t)std::min<uint32_t>(gt.u32(r, 5 + k), 255) : (it != doodad.end() ? 1 : 0);
                };
                bool zeros = false;
                for (int k = 0; k < 4; ++k) {
                    if (keyCol && gt.u32(r, 1 + k) == 0) zeros = true;
                    else slot(k);
                }
                if (zeros) {
                    const bool plant = groundfx::zeroIsAPlant(n);
                    ++(plant ? zeroPlants : zeroEmpty);
                    if (plant) for (int k = 0; k < 4; ++k) if (gt.u32(r, 1 + k) == 0) slot(k);
                }
                T.names[id] = n;
                T.weights[id] = w;
                T.amount[id] = gt.fields > 9 ? (uint8_t)std::min<uint32_t>(gt.u32(r, 9), 255) : gt.fields >= 6 ? (uint8_t)std::min<uint32_t>(gt.u32(r, 5), 255) : 8;
            }
            if (keyCol) std::printf("  GroundEffectTexture: number 0 is a plant in %zu effects, an empty slot in %zu\n", zeroPlants, zeroEmpty);
            T.ok = !T.names.empty();
        }
        std::printf("  ground effects: GroundEffectTexture %u rows x %u fields, GroundEffectDoodad %u rows%s\n", gt.records, gt.fields, gd.records,
                    T.ok ? "" : " - not usable (no grass)");
        DbcTable area;
        if (area.load(data, "AreaTable.dbc") && area.fields >= 3)   // 1.12.1: ID, MapID, ParentArea, ...
            for (uint32_t r = 0; r < area.records; ++r) T.areaParent[area.u32(r, 0)] = area.u32(r, 2);
        std::printf("  ground effects: AreaTable %zu areas for zone filtering%s\n", T.areaParent.size(),
                    T.areaParent.empty() ? " (missing: tile-range fallback)" : "");
    }
    if (!T.ok) return;

    Options so = o;
    so.itemModelTris = 120;   // a clump is a few quads
    so.itemTex = std::min(o.itemTex, 128);
    so.verbose = true;   // (a missing grass model is reported: a pack without any grass models has no grass)
    auto effectOf = [&](uint32_t id, bool filtered) -> const EffectDef* {
        const uint32_t key = grassfilter::effectKey(id, filtered);
        auto it = T.built.find(key);
        if (it != T.built.end()) return it->second.models[0] || it->second.models[1] || it->second.models[2] || it->second.models[3] ? &it->second : nullptr;
        EffectDef d;
        bool any = false;
        auto n = T.names.find(id);
        if (n != T.names.end()) {
            for (int k = 0; k < 4; ++k)
                if (!n->second[(size_t)k].empty()) {
                    // The DBC gives the name, sometimes bare ("ElwGra01.mdl"), the files lie in World\NoDXT\Detail\.
                    const std::string raw = n->second[(size_t)k];
                    size_t cut = raw.find_last_of("\\/");
                    const std::string base = cut == std::string::npos ? raw : raw.substr(cut + 1);
                    // Silverpine Forest: the original client does not use Elwynn-style bright grass there.
                    // 'filtered' is decided per chunk by its area id (see grass_filter.hpp for why the
                    // original tile-range test never matched Silverpine).
                    if (filtered && grassfilter::isBrightGrassModel(base)) {
                        static int skippedShown = 0;
                        if (skippedShown < 40) { ++skippedShown; std::printf("  grass effect %u: skipping bright model '%s' in Silverpine\n", id, base.c_str()); }
                        continue;
                    }
                    const std::string tries[3] = {raw, "World\\NoDXT\\Detail\\" + base, "World\\Detail\\" + base};
                    std::vector<uint8_t> probe;
                    std::string use = raw;
                    for (const std::string& t : tries)
                        if (data.read(wowee::pipeline::modelPathToM2(t), probe)) { use = t; break; }
                    d.models[k] = addItemModel(pack, data, use, "", so, st);
                    any = any || d.models[k];
                    static int shown = 0;
                    if (shown < 40) { ++shown; std::printf("  grass effect %u model %d '%s' (read as '%s') -> %s\n", id, k, n->second[(size_t)k].c_str(), use.c_str(), d.models[k] ? "added" : "NOT ADDED"); }
                }
            d.amount = T.amount[id];
            for (int k = 0; k < 4; ++k) d.weight[k] = T.weights[id][(size_t)k];
        }
        T.built[key] = d;
        return any ? &T.built[key] : nullptr;   // an effect without a single model draws nothing: no cells for it
    };

    // the cells: [chunk y * 16 + x][cell y * 8 + x] = 1 + index into 'defs', 0 = none
    std::vector<uint8_t> cells(256 * 64, 0);
    std::vector<uint32_t> defIds;   // tile-local effect index -> effectKey(id, filtered)
    size_t used = 0;
    size_t p = 0;
    while (p + 8 <= b.size()) {
        const uint32_t id = rd32(b, p), sz = rd32(b, p + 4);
        if (sz > b.size()) break;
        if (id == 0x4D434E4Bu /* 'MCNK' */ && p + 8 + 128 <= b.size()) {
            const size_t c = p + 8;
            const uint32_t ix = rd32(b, c + 4), iy = rd32(b, c + 8), nLayers = rd32(b, c + 12), ofsLayer = rd32(b, c + 28), ofsAlpha = rd32(b, c + 36);
            if (ix < 16 && iy < 16 && nLayers >= 1 && nLayers <= 4 && ofsLayer && p + ofsLayer + 8 + nLayers * 16 <= b.size()) {
                // MCLY (offsets from the MCNK chunk's start, past an 8-byte sub-chunk header)
                const size_t ly = p + ofsLayer + 8;
                uint32_t effect[4] = {0}, flags[4] = {0}, aofs[4] = {0};
                for (uint32_t k = 0; k < nLayers; ++k) {
                    flags[k] = rd32(b, ly + k * 16 + 4);
                    aofs[k] = rd32(b, ly + k * 16 + 8);
                    effect[k] = rd32(b, ly + k * 16 + 12);
                }
                const size_t al = ofsAlpha ? p + ofsAlpha + 8 : 0;
                // Zone of this chunk (MCNK areaid at +52): Silverpine chunks drop bright Elwynn/Westfall
                // grass models. Area data wins; the corrected tile rectangle is only a fallback.
                const uint32_t areaId = rd32(b, c + 52);
                const bool filtered = grassfilter::isAzerothMap(o.map) &&
                                      (!T.areaParent.empty() && areaId
                                           ? grassfilter::areaIsSilverpine(areaId, T.areaParent)
                                           : grassfilter::silverpineTileFallback(o.tileX, o.tileY));
                const uint64_t off = (uint64_t)rd32(b, c + 80) | ((uint64_t)rd32(b, c + 84) << 32);   // noEffectDoodad: 1 = no effect in this cell
                const uint32_t holes = c + 62 <= b.size() ? (uint32_t)b[c + 60] | ((uint32_t)b[c + 61] << 8) : 0;   // MCNK hole mask (0x3C): no terrain, no grass
                auto alphaAt = [&](uint32_t k, int x, int y) -> int {   // 0..255; layers 1.. have 4-bit 64 x 64 maps
                    if (k == 0) return 0;
                    if (!(flags[k] & 0x100) || !al) return 0;
                    const size_t q = al + aofs[k] + (size_t)(y * 64 + x) / 2;
                    if (q >= b.size()) return 0;
                    const int v = (y * 64 + x) & 1 ? b[q] >> 4 : b[q] & 15;
                    return v * 17;
                };
                for (int cy = 0; cy < 8; ++cy)
                    for (int cx = 0; cx < 8; ++cx) {
                        if ((off >> (cy * 8 + cx)) & 1) continue;
                        if ((holes >> ((cy / 2) * 4 + cx / 2)) & 1) continue;   // in a terrain hole (a building interior): no ground effect
                        int w[4] = {0, 0, 0, 0}, sum = 0;
                        for (uint32_t k = 1; k < nLayers; ++k) { w[k] = alphaAt(k, cx * 8 + 4, cy * 8 + 4); sum += w[k]; }
                        w[0] = std::max(0, 255 - sum);
                        uint32_t best = 0;
                        for (uint32_t k = 1; k < nLayers; ++k) if (w[k] > w[best]) best = k;
                        const uint32_t eff = effect[best];
                        if (eff == 0 || eff == 0xFFFFFFFFu || eff > 0xFFFF) continue;
                        const EffectDef* d = effectOf(eff, filtered);
                        if (!d) continue;
                        const uint32_t key = grassfilter::effectKey(eff, filtered);
                        size_t idx = 0;
                        while (idx < defIds.size() && defIds[idx] != key) ++idx;
                        if (idx == defIds.size()) {
                            if (defIds.size() >= 255) continue;
                            defIds.push_back(key);
                        }
                        cells[(size_t)(iy * 16 + ix) * 64 + (size_t)(cy * 8 + cx)] = (uint8_t)(idx + 1);
                        ++used;
                    }
            }
        }
        p += 8 + (size_t)sz;
    }
    if (!used) return;
    Blob out;
    W3dGrassHeader h{};
    h.magic = W3D_GRASS_MAGIC;
    h.effectCount = (uint16_t)defIds.size();
    out.put(h);
    for (uint32_t id : defIds) {
        const EffectDef& d = T.built[id];
        W3dGrassEffect e{};
        for (int k = 0; k < 4; ++k) { e.model[k] = d.models[k]; e.weight[k] = d.weight[k]; }
        e.amount = d.amount;
        out.put(e);
    }
    out.putArray(cells);
    pack.add(W3D_ENTRY_GRASS, w3d_tile_id((uint32_t)o.tileX, (uint32_t)o.tileY), std::move(out.data));
    st.grassCells += used;
}

}  // namespace w3d
