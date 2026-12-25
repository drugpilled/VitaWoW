// WMO (buildings) -> W3D models + placements.
//
// Stage 5.0 scope: every group becomes its own static model (MODL), with
// vertices relative to the group's centre so the 3DS gets a tight bounding
// sphere per group (culling and draw distance work per room/section). Portals
// (6.42) go into each group's model: the client draws an interior group only when
// the walk through the portals from the camera's room reaches it. The WMO's
// doodads (doodad set 0 + the placement's set) become ordinary doodad
// placements. Placement maths follows WoWee terrain_manager.cpp:
//   wmoMatrix = T(pos) * Rz * Ry * Rx (placementEuler), doodad = wmoMatrix * T * R(quat) * S.
#include "conv.h"
#include "wmo_light.hpp"
#include "wmo_colors.hpp"
#include "wmo_lights.hpp"
#include "w3d_collision.h"

#include "pipeline/m2_loader.hpp"
#include "pipeline/wmo_group_path.hpp"
#include "pipeline/wmo_loader.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <array>
#include <cstring>
#include <map>
#include <set>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <exception>
#include <map>

namespace w3d {

namespace {

struct WmoAsset {
    bool ok = false;
    struct Group { uint32_t modelId; glm::vec3 center; uint32_t sourceGroup; };
    std::vector<RawWmoLight> rawLights;
    std::vector<std::vector<uint16_t>> lightRefs;
    std::vector<uint8_t> lightRefsValid;
    std::vector<Group> groups;
    std::vector<glm::vec3> coll;               // collision triangles (WMO space), 3 vertices each
    std::vector<uint32_t> collMeta;            // packed source metadata per coll triangle (stage 2a; 0 = unknown)
    std::vector<uint16_t> collSrcFlags;        // per coll triangle: W3D_COLL_FLOOR_ONLY for detail floors (stage 2b), else 0
    struct Doodad { std::string path; glm::mat4 local; glm::vec4 authoredLight; uint32_t sourceIndex; bool indoorLight; glm::vec3 ambient; };
    std::vector<std::vector<Doodad>> sets;     // per doodad set
    // Liquids (stage 5.26): wet MLIQ cells of every group, WMO space, corners in order, with their kind.
    struct LiquidCell { glm::vec3 p[4]; uint8_t kind; };
    std::vector<LiquidCell> liquid;
    // 6.29: the far shell (buildFarShell), when the building is large enough
    bool hasShell = false;
    ConvStats::FarShellSrc shell;
};

// ---------------------------------------------------------------- floor-collision stages 2a/2b
// WoWee's floor query is unfiltered and its wall query selective. Stage 2a preserved each kept face's
// source metadata and counted what the wall union (MOPY 0x08 || (0x20 && !0x04)) dropped: on real data
// 63.73% of walkable-slope faces, all detail-flagged. Stage 2b therefore bakes EVERY walkable-slope
// face outside the union as floor-only (W3D_COLL_FLOOR_ONLY) - no coverage selection, only exact
// duplicates are removed at emit. Steep faces outside the union stay dropped (stage 3b territory):
// they are not floors, and baking them as walls would create invisible walls from decoration.
// MOPY (flags byte + material byte per face) and MOBR (u16 BSP face references) are read from the raw
// group file here; WoWee's loader keeps only the flags byte and never parses the BSP.
struct GroupCollSource {
    std::vector<uint8_t> mopyFlags;      // per face, aligned with the loader's triFlags when sizes match
    std::vector<uint8_t> mopyMaterial;   // per face (0xFF = collision-only, in no render batch)
    std::vector<char> bsp;               // per face: referenced by MOBR (empty when the group has no MOBR)
    bool hasMobr = false;
};
GroupCollSource groupCollSource(const std::vector<uint8_t>& b) {
    GroupCollSource s;
    for (size_t p = 0; p + 8 <= b.size();) {
        uint32_t len;
        std::memcpy(&len, &b[p + 4], 4);
        const bool isGroup = !std::memcmp(&b[p], "PGOM", 4);
        if (len > b.size() - p - 8) {
            if (!isGroup) return s;
            len = uint32_t(b.size() - p - 8);   // clamped MOGP (Undercity group 144), as the other readers
        }
        if (isGroup) {
            if (len < 68) return s;
            const size_t end = p + 8 + len;
            std::vector<uint16_t> mobr;
            for (size_t q = p + 8 + 68; q + 8 <= end;) {
                uint32_t n;
                std::memcpy(&n, &b[q + 4], 4);
                if (n > end - q - 8) break;     // truncated tail: keep what was read whole
                if (!std::memcmp(&b[q], "YPOM", 4) && !(n % 2)) {
                    s.mopyFlags.resize(n / 2);
                    s.mopyMaterial.resize(n / 2);
                    for (size_t i = 0; i < n / 2; ++i) {
                        s.mopyFlags[i] = b[q + 8 + i * 2];
                        s.mopyMaterial[i] = b[q + 8 + i * 2 + 1];
                    }
                } else if (!std::memcmp(&b[q], "RBOM", 4) && !(n % 2)) {
                    s.hasMobr = true;
                    mobr.resize(n / 2);
                    for (size_t i = 0; i < n / 2; ++i)
                        mobr[i] = uint16_t(b[q + 8 + i * 2]) | (uint16_t(b[q + 8 + i * 2 + 1]) << 8);
                }
                q += 8 + n;
            }
            if (s.hasMobr && !s.mopyFlags.empty()) {
                s.bsp.assign(s.mopyFlags.size(), 0);
                for (uint16_t f : mobr)
                    if (f < s.bsp.size()) s.bsp[f] = 1;
            }
            return s;
        }
        p += 8 + len;
    }
    return s;
}

// Counts for one building (or one group): current inclusion vs floor-permissive inclusion.
struct CollAudit {
    size_t tris = 0, keptFloor = 0, keptWall = 0, droppedFloor = 0, droppedFloorDetail = 0, droppedWall = 0;
    size_t collisionOnly = 0, droppedFloorCollisionOnly = 0, bspKept = 0, bspDroppedFloor = 0;
    size_t degenerate = 0;
    size_t droppedFloorByFlags[256] = {};
    void add(const CollAudit& o) {
        tris += o.tris; keptFloor += o.keptFloor; keptWall += o.keptWall; droppedFloor += o.droppedFloor;
        droppedFloorDetail += o.droppedFloorDetail; droppedWall += o.droppedWall;
        collisionOnly += o.collisionOnly; droppedFloorCollisionOnly += o.droppedFloorCollisionOnly;
        bspKept += o.bspKept; bspDroppedFloor += o.bspDroppedFloor; degenerate += o.degenerate;
        for (int i = 0; i < 256; ++i) droppedFloorByFlags[i] += o.droppedFloorByFlags[i];
    }
};
// Classifies every face of one loaded group. src may be empty/misaligned (raw MOPY unreadable): flags then
// come from the loader and material/BSP are unknown, counted as such by the caller via metaOk.
CollAudit auditGroupFaces(const wowee::pipeline::WMOGroup& g, const GroupCollSource& src, bool* metaOk) {
    CollAudit a;
    const size_t nTri = std::min(g.triFlags.size(), g.indices.size() / 3);
    const bool aligned = src.mopyFlags.size() == g.triFlags.size();
    if (metaOk) *metaOk = aligned;
    for (size_t t = 0; t < nTri; ++t) {
        const uint8_t f = g.triFlags[t];
        const uint16_t i0 = g.indices[t * 3], i1 = g.indices[t * 3 + 1], i2 = g.indices[t * 3 + 2];
        if (i0 >= g.vertices.size() || i1 >= g.vertices.size() || i2 >= g.vertices.size()) continue;
        ++a.tris;
        const glm::vec3& v0 = g.vertices[i0].position;
        const glm::vec3 n = glm::cross(g.vertices[i1].position - v0, g.vertices[i2].position - v0);
        const float len = glm::length(n);
        if (!(len > 1e-6f)) { ++a.degenerate; continue; }
        const bool floorCand = std::fabs(n.z) / len >= W3D_WALK_MIN_NZ;
        const bool collidable = (f & 0x08) || ((f & 0x20) && !(f & 0x04));
        const bool matFF = aligned && src.mopyMaterial[t] == 0xFF;
        const bool inBsp = t < src.bsp.size() && src.bsp[t];
        if (matFF) ++a.collisionOnly;
        if (collidable) {
            if (floorCand) ++a.keptFloor; else ++a.keptWall;
            if (inBsp) ++a.bspKept;
        } else if (floorCand) {
            ++a.droppedFloor;
            ++a.droppedFloorByFlags[f];
            if (f & 0x04) ++a.droppedFloorDetail;
            if (matFF) ++a.droppedFloorCollisionOnly;
            if (inBsp) ++a.bspDroppedFloor;
        } else {
            ++a.droppedWall;
        }
    }
    return a;
}

// Root MOHD fields the WoWee loader does not keep: flags (u16 at +60) and the WMO id (u32 at +32).
void rootHeader(const std::vector<uint8_t>& b, uint32_t* flags, uint32_t* id) {
    *flags = 0; *id = 0;
    for (size_t p = 0; p + 8 <= b.size();) {
        uint32_t len;
        std::memcpy(&len, &b[p + 4], 4);
        if (!std::memcmp(&b[p], "DHOM", 4) && len >= 62 && p + 8 + 62 <= b.size()) {
            uint16_t f;
            std::memcpy(&f, &b[p + 8 + 60], 2);
            std::memcpy(id, &b[p + 8 + 32], 4);
            *flags = f;
            return;
        }
        if (len > b.size() - p - 8) return;
        p += 8 + len;
    }
}

// The root file's fogs (MFOG, 48 bytes each: flags - 1 everywhere -, position, inner and outer radius, end, start as a share of the
// end, colour BGRA, then the same three for under water, which the liquids' own look covers). Kept in the file's order (the groups
// name them by index); an entry without any reach, the file's stand-in for "none", keeps outer = 0 and is not written.
std::vector<W3dRoomFog> rootFogs(const std::vector<uint8_t>& b) {
    std::vector<W3dRoomFog> r;
    for (size_t p = 0; p + 8 <= b.size();) {
        uint32_t len;
        std::memcpy(&len, &b[p + 4], 4);
        if (len > b.size() - p - 8) break;
        if (!std::memcmp(&b[p], "GOFM", 4))
            for (uint32_t i = 0; i + 48 <= len; i += 48) {
                const uint8_t* d = &b[p + 8 + i];
                uint32_t flags;
                float v[7];
                std::memcpy(&flags, d, 4);
                std::memcpy(v, d + 4, sizeof v);
                W3dRoomFog f{};
                bool ok = true;
                for (float x : v) ok = ok && std::isfinite(x);
                if (ok && v[5] > 0.0f) {
                    for (int k = 0; k < 3; ++k) { f.pos[k] = v[k]; f.rgb[k] = d[32 + 2 - k]; }
                    f.inner = std::max(v[3], 0.0f);
                    f.outer = std::max(v[4], f.inner);
                    f.end = v[5];
                    f.start = v[5] * std::clamp(v[6], -1.0f, 0.99f);
                    f.flags = (flags & 1) ? W3D_ROOMFOG_ALL : 0;
                }
                r.push_back(f);
            }
        p += 8 + (size_t)len;
    }
    return r;
}

// 6.42: the root file's portals: MOPV (vertices, 12 bytes), MOPT (portal: first vertex u16, count u16, plane normal + distance,
// 20 bytes), MOPR (reference: portal u16, group u16 on the other side, side i16, filler u16; 8 bytes). Group g's references are
// MOPR[portalStart .. +portalCount] (its MOGP header).
struct RootPortals {
    struct P { uint16_t first, count; glm::vec3 n; float d; };
    struct Ref { uint16_t portal, group; int16_t side; };
    std::vector<glm::vec3> verts;
    std::vector<P> portals;
    std::vector<Ref> refs;
};
RootPortals rootPortals(const std::vector<uint8_t>& b) {
    RootPortals r;
    for (size_t p = 0; p + 8 <= b.size();) {
        uint32_t len;
        std::memcpy(&len, &b[p + 4], 4);
        if (len > b.size() - p - 8) break;
        const uint8_t* d = &b[p + 8];
        if (!std::memcmp(&b[p], "VPOM", 4)) {
            for (uint32_t i = 0; i + 12 <= len; i += 12) {
                glm::vec3 v;
                std::memcpy(&v, d + i, 12);
                r.verts.push_back(v);
            }
        } else if (!std::memcmp(&b[p], "TPOM", 4)) {
            for (uint32_t i = 0; i + 20 <= len; i += 20) {
                RootPortals::P q;
                std::memcpy(&q.first, d + i, 2);
                std::memcpy(&q.count, d + i + 2, 2);
                std::memcpy(&q.n, d + i + 4, 12);
                std::memcpy(&q.d, d + i + 16, 4);
                r.portals.push_back(q);
            }
        } else if (!std::memcmp(&b[p], "RPOM", 4)) {
            for (uint32_t i = 0; i + 8 <= len; i += 8) {
                RootPortals::Ref q;
                std::memcpy(&q.portal, d + i, 2);
                std::memcpy(&q.group, d + i + 2, 2);
                std::memcpy(&q.side, d + i + 4, 2);
                r.refs.push_back(q);
            }
        }
        p += 8 + len;
    }
    return r;
}

std::map<std::string, WmoAsset> g_wmoCache;    // normalized path -> converted asset

uint8_t mapWmoBlend(uint32_t b) {
    switch (b) {
        case 0: return W3D_BLEND_OPAQUE;
        case 1: return W3D_BLEND_ALPHAKEY;
        case 2: return W3D_BLEND_ALPHA;
        case 3: return W3D_BLEND_ADD;
        default: return W3D_BLEND_ALPHA;
    }
}

}  // namespace

// Rotation part of m (uniform scale removed) as W3D Euler angles:
// R = Rz(out[2]) * Ry(out[1]) * Rx(out[0]). Returns the scale.
float matrixToPlacement(const float m4[16], float outRot[3]) {
    // column-major like glm: m4[col*4 + row]
    auto M = [&](int r, int c) { return m4[c * 4 + r]; };
    float s = std::sqrt(M(0, 0) * M(0, 0) + M(1, 0) * M(1, 0) + M(2, 0) * M(2, 0));
    if (s < 1e-8f) s = 1;
    float r00 = M(0, 0) / s, r10 = M(1, 0) / s, r20 = M(2, 0) / s;
    float r01 = M(0, 1) / s, r11 = M(1, 1) / s;
    float r21 = M(2, 1) / s, r22 = M(2, 2) / s;
    // b from atan2 (stable near +-90 deg); a and c from the remaining entries unless cos(b) ~ 0.
    float cb = std::sqrt(r00 * r00 + r10 * r10);
    float b = std::atan2(-r20, cb);
    float a, c;
    if (cb > 1e-6f) {
        a = std::atan2(r21, r22);
        c = std::atan2(r10, r00);
    } else {   // gimbal lock: only a -+ c is defined; put it all into c
        a = 0;
        c = std::atan2(-r01, r11);
    }
    outRot[0] = a;
    outRot[1] = b;
    outRot[2] = c;
    return s;
}

void resetWmoCache() { g_wmoCache.clear(); }

static const WmoAsset& loadWmoImpl(PackWriter& pack, const DataDir& data, const std::string& path, const Options& o,
                                   ConvStats& st);

// A building that cannot be converted (a C++ exception: out of memory, a length error from a broken table, ...) is skipped
// with a line in the log instead of ending a run that has been going for hours. (Access violations are not exceptions:
// those are reported by the crash guard, and the data that caused the known ones is now sanitised.)
static const WmoAsset& loadWmo(PackWriter& pack, const DataDir& data, const std::string& path, const Options& o,
                               ConvStats& st) {
    const std::string key = DataDir::normalize(path);
    auto it = g_wmoCache.find(key);
    if (it != g_wmoCache.end()) return it->second;
    trace("WMO %s", path.c_str());
    try {
        return loadWmoImpl(pack, data, path, o, st);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "  WMO FAILED, skipped: %s (%s)\n", path.c_str(), e.what());
        WmoAsset& a = g_wmoCache[key];
        a = WmoAsset{};
        ++st.wmoFailed;
        return a;
    }
}

static const WmoAsset& loadWmoImpl(PackWriter& pack, const DataDir& data, const std::string& path, const Options& o,
                                   ConvStats& st) {
    std::string key = DataDir::normalize(path);
    auto it = g_wmoCache.find(key);
    if (it != g_wmoCache.end()) return it->second;
    WmoAsset& a = g_wmoCache[key];
    {
        size_t k = path.find_last_of("\\/");
        progress(true, "tile %d_%d: building %s (%zu so far)", o.tileX, o.tileY,
                 path.substr(k == std::string::npos ? 0 : k + 1).c_str(), st.wmoOk);
    }

    std::vector<uint8_t> bytes;
    if (!data.read(path, bytes)) {
        if (o.verbose) std::fprintf(stderr, "  WMO missing: %s\n", path.c_str());
        ++st.wmoFailed;
        return a;
    }
    std::vector<RawWmoLight> rawLights;
    const bool lightsValid=rootLights(bytes,rawLights);
    if(o.verbose) {
        std::fprintf(stderr,"  MOLT %s: valid=%d count=%zu\n",path.c_str(),int(lightsValid),rawLights.size());
        for(size_t i=0;i<rawLights.size();++i) {
            const auto& l=rawLights[i]; const auto rgba=l.rgba();
            std::fprintf(stderr,"    light %zu type=%u flags=%02x/%02x/%02x RGBA=%u/%u/%u/%u xyz=%g,%g,%g intensity=%g attenuation=%g,%g\n",
                i,unsigned(l.type()),unsigned(l.raw[1]),unsigned(l.raw[2]),unsigned(l.raw[3]),
                unsigned(rgba[0]),unsigned(rgba[1]),unsigned(rgba[2]),unsigned(rgba[3]),
                l.value(8),l.value(12),l.value(16),l.value(20),l.attenStart(),l.attenEnd());
        }
    }
    wowee::pipeline::WMOModel w = wowee::pipeline::WMOLoader::load(bytes);
    if (w.nGroups == 0) { ++st.wmoFailed; return a; }
    a.rawLights=std::move(rawLights);
    a.lightRefs.resize(w.nGroups);
    a.lightRefsValid.resize(w.nGroups);
    std::vector<std::vector<std::array<uint8_t, 4>>> groupColors(w.nGroups);
    std::vector<wmolight::BatchRuns> groupRuns(w.nGroups);
    std::vector<GroupCollSource> groupColl(w.nGroups);   // stage 2a: raw MOPY/MOBR per group
    std::vector<uint8_t> membership(w.doodads.size(), 0);
    bool membershipComplete = true;
    for (uint32_t gi = 0; gi < w.nGroups; ++gi) {
        bool parsed = false;
        const char* why = "group file not found in any archive";
        std::string groupDesc;
        for (const std::string& gp : wowee::pipeline::wmoGroupCandidates(path, gi)) {
            std::vector<uint8_t> gb;
            if (!data.read(gp, gb)) continue;
            why = nullptr;
            if (const size_t added = repairCutGroup(gb)) {
                ++st.mdGroupsRepaired;
                std::printf("  WMO group readers: %s group %u: its file lacked %zu byte(s) of its declared size; padded so the group loads\n", path.c_str(), gi, added);
            }
            parsed = addDoodadMembership(gb, membership, &why);
            if (!parsed) groupDesc = describeGroupChunks(gb);
            std::vector<uint16_t> refs;
            const bool refsValid=lightsValid && groupLightRefs(gb,a.rawLights.size(),refs);
            if(o.verbose) {
                std::fprintf(stderr,"    MOLR %s group=%u valid=%d refs=",path.c_str(),gi,int(refsValid));
                for(auto id:refs) std::fprintf(stderr," %u",unsigned(id));
                std::fprintf(stderr,"\n");
            }
            a.lightRefsValid[gi]=refsValid;
            if(refsValid) a.lightRefs[gi]=std::move(refs);
            if (!wowee::pipeline::WMOLoader::loadGroup(gb, w, gi)) {
                ++st.mdLoaderRejected;
                std::printf("  WMO group readers: %s group %u: the geometry loader rejected this group (it will not be drawn); %s\n", path.c_str(), gi, describeGroupChunks(gb).c_str());
            }
            if (gi < w.groups.size())
                groupColors[gi] = groupVertexColors(gb, w.groups[gi].vertices.size());
            wmolight::batchRuns(gb, &groupRuns[gi]);
            groupColl[gi] = groupCollSource(gb);
            ++st.mdGroups;
            if ((groupFlagsOf(gb) & 0x4) && (gi >= groupColors.size() || groupColors[gi].empty())) {
                ++st.mdColorsLost;
                std::printf("  WMO group readers: %s group %u is flagged with vertex colours but none could be read; %s\n", path.c_str(), gi, describeGroupChunks(gb).c_str());
            }
            if (lightsValid && !refsValid) {
                ++st.mdRefsLost;
                std::printf("  WMO group readers: %s group %u: its lamp references could not be read (the root has %zu lights); %s\n",
                            path.c_str(), gi, a.rawLights.size(), describeGroupChunks(gb).c_str());
            }
            break;
        }

        if (why && !std::strcmp(why, "group file not found in any archive")) ++st.mdGroupsNoFile;
        if (!parsed) {   // lighting audit: which root and why (its doodads cannot be classified indoor)
            std::printf("  WMO doodad lighting: %s group %u unreadable (%s): no doodad of this building can get authored indoor light%s%s\n",
                        path.c_str(), gi, why ? why : "unknown", groupDesc.empty() ? "" : "; ", groupDesc.c_str());
        }
        membershipComplete &= parsed;
    }

    const bool tramAudit = o.verbose && DataDir::normalize(path).find("az_subway") != std::string::npos;
    auto textureName = [&](uint32_t offset) -> const char* {
        auto it = w.textureOffsetToIndex.find(offset);
        return it != w.textureOffsetToIndex.end() && it->second < w.textures.size()
            ? w.textures[it->second].c_str() : "<unresolved>";
    };
    // Raw Vanilla MOMT records: retain secondary offsets in the audit even though
    // the current single-texture material conversion does not consume them.
    if (tramAudit) {
        for (size_t p = 0; p + 8 <= bytes.size();) {
            uint32_t len;
            std::memcpy(&len, &bytes[p+4], 4);
            if (len > bytes.size()-p-8) break;
            if (!std::memcmp(&bytes[p], "TMOM", 4)) {
                for (size_t k = 0; k + 64 <= len; k += 64) {
                    uint32_t m[16];
                    std::memcpy(m, &bytes[p+8+k], sizeof m);
                    std::printf("TRAM MOMT %zu flags=%x shader=%u blend=%u tex1=%u (%s) tex2=%u (%s) tex3=%u (%s)\n",
                        k/64, m[0], m[1], m[2], m[3], textureName(m[3]), m[6], textureName(m[6]), m[9], textureName(m[9]));
                }
            }
            p += 8 + len;
        }
    }
    size_t untextured = 0, untexLogged = 0;
    // Textures used by this WMO: MOTX offset -> TEX id (per blend capability).
    std::map<std::pair<uint32_t, bool>, uint32_t> texCache;
    auto texFor = [&](uint32_t motxOffset, bool alpha) -> uint32_t {
        auto key2 = std::make_pair(motxOffset, alpha);
        auto f = texCache.find(key2);
        if (f != texCache.end()) return f->second;
        uint32_t id = 0;
        auto ti = w.textureOffsetToIndex.find(motxOffset);
        if (ti != w.textureOffsetToIndex.end() && ti->second < w.textures.size()) {
            (void)alpha;   // (Lite hotfix: kept whatever the first use - one entry per BLP serves every material; model.cpp)
            id = addTextureFromGame(pack, data, w.textures[ti->second], o.wmoTex, o.texFormat, true, o.verbose);
            if (id) ++st.texturesOk; else ++st.texturesFailed;
        }
        texCache[key2] = id;
        return id;
    };

    // Collision faces (MOPY, wowdev): wall-collidable = F_COLLISION (0x08) or a render face
    // (F_RENDER 0x20 without F_DETAIL 0x04). Collision-only faces are in MOVI but in no batch.
    // Stage 2b: every other walkable-slope face bakes as floor-only; steep non-collidable faces drop.
    // Slope is judged here in WMO space and again after placement in addCollisionTris (a rotated
    // building can steepen a face; a floor-only face that ends up steep is dropped, never walled).
    {
        CollAudit root;
        size_t detailOnlyGroups = 0, zeroBlockingGroups = 0, zeroKeptFloorGroups = 0;
        for (uint32_t gi = 0; gi < w.groups.size(); ++gi) {
            const auto& g = w.groups[gi];
            static const GroupCollSource kNoSource;
            const GroupCollSource& src = gi < groupColl.size() ? groupColl[gi] : kNoSource;
            bool metaOk = false;
            const CollAudit ga = auditGroupFaces(g, src, &metaOk);
            root.add(ga);
            ++st.caGroups;
            if (!src.hasMobr) ++st.caGroupsNoMobr;
            if (!metaOk && ga.tris) ++st.caMetaMismatchGroups;
            const bool detailOnly = ga.tris && !ga.keptFloor && !ga.keptWall && ga.droppedFloorDetail == ga.droppedFloor && ga.droppedFloor;
            if (detailOnly) { ++detailOnlyGroups; ++st.caDetailOnlyGroups; }
            if (ga.tris && !ga.keptFloor && !ga.keptWall) { ++zeroBlockingGroups; ++st.caZeroBlockingGroups; }
            if (ga.droppedFloor && !ga.keptFloor) { ++zeroKeptFloorGroups; ++st.caZeroKeptFloorGroups; }
            const uint32_t metaFlags = ((g.flags & 0x2000) ? W3D_COLL_META_INTERIOR : 0u) |
                                       ((g.flags & 0x8) ? W3D_COLL_META_EXTERIOR : 0u);
            size_t nTri = std::min(g.triFlags.size(), g.indices.size() / 3);
            for (size_t t = 0; t < nTri; ++t) {
                uint8_t f = g.triFlags[t];
                bool collidable = (f & 0x08) || ((f & 0x20) && !(f & 0x04));
                uint16_t i0 = g.indices[t * 3], i1 = g.indices[t * 3 + 1], i2 = g.indices[t * 3 + 2];
                if (i0 >= g.vertices.size() || i1 >= g.vertices.size() || i2 >= g.vertices.size()) continue;
                bool floorOnly = false;
                if (!collidable) {
                    const glm::vec3& v0 = g.vertices[i0].position;
                    const glm::vec3 n = glm::cross(g.vertices[i1].position - v0, g.vertices[i2].position - v0);
                    const float len = glm::length(n);
                    if (!(len > 1e-6f) || std::fabs(n.z) / len < W3D_WALK_MIN_NZ) continue;   // steep detail: dropped
                    floorOnly = true;
                }
                a.coll.push_back(g.vertices[i0].position);
                a.coll.push_back(g.vertices[i1].position);
                a.coll.push_back(g.vertices[i2].position);
                a.collSrcFlags.push_back(floorOnly ? (uint16_t)W3D_COLL_FLOOR_ONLY : (uint16_t)0);
                // Metadata only when the raw MOPY lines up with the loader's faces; a mismatch is counted
                // above and the triangle carries no metadata rather than a guessed one.
                a.collMeta.push_back(metaOk ? w3d_coll_meta_pack(f, src.mopyMaterial[t], gi,
                                                                 metaFlags | ((t < src.bsp.size() && src.bsp[t]) ? W3D_COLL_META_BSP : 0u))
                                            : 0u);
            }
        }
        st.caTris += root.tris; st.caKeptFloor += root.keptFloor; st.caKeptWall += root.keptWall;
        st.caDroppedFloor += root.droppedFloor; st.caDroppedFloorDetail += root.droppedFloorDetail;
        st.caDroppedWall += root.droppedWall; st.caCollisionOnly += root.collisionOnly;
        st.caDroppedFloorCollisionOnly += root.droppedFloorCollisionOnly;
        st.caBspKept += root.bspKept; st.caBspDroppedFloor += root.bspDroppedFloor;
        if (zeroKeptFloorGroups || detailOnlyGroups) {
            ++st.caRootsWarned;
            std::printf("  collision audit: %s: %zu walkable-slope faces baked floor-only (%zu detail-flagged), "
                        "%zu groups whose only floors are floor-only, %zu detail-only groups, %zu groups with no "
                        "wall-collidable faces at all\n",
                        path.c_str(), root.droppedFloor, root.droppedFloorDetail, zeroKeptFloorGroups,
                        detailOnlyGroups, zeroBlockingGroups);
        } else if (o.verbose && root.droppedFloor) {
            std::printf("  collision audit: %s: %zu walkable-slope faces baked floor-only (%zu detail-flagged) "
                        "beside %zu regular floors\n", path.c_str(), root.droppedFloor, root.droppedFloorDetail, root.keptFloor);
        }
    }

    // Liquids of the groups (canals, fountains, dungeon pools): MLIQ = xVerts x yVerts heights from basePosition in steps
    // of W3D_LIQ_CELL, a flag byte per cell ((flags & 0x0F) == 0x0F: dry), kind as the server's extractor resolves it.
    if (!o.noWmoWater) {
        uint32_t rootFlags = 0, rootId = 0;
        rootHeader(bytes, &rootFlags, &rootId);
        for (const auto& g : w.groups) {
            const auto& L = g.liquid;
            if (!L.hasLiquid() || L.xTiles == 0 || L.yTiles == 0 || L.xTiles > 1024 || L.yTiles > 1024) continue;
            if (L.heights.size() < (size_t)L.xVerts * L.yVerts || L.flags.size() < (size_t)L.xTiles * L.yTiles) continue;
            if (L.xVerts < L.xTiles + 1 || L.yVerts < L.yTiles + 1) continue;
            int kind = wmoLiquidKind(rootFlags, rootId, g.flags, g.liquidType, L.flags.data(), L.flags.size());
            if (kind < 0) continue;
            size_t before = a.liquid.size();
            for (uint32_t ty = 0; ty < L.yTiles; ++ty)
                for (uint32_t tx = 0; tx < L.xTiles; ++tx) {
                    if ((L.flags[ty * L.xTiles + tx] & 0x0F) == 0x0F) continue;
                    WmoAsset::LiquidCell c;
                    c.kind = (uint8_t)kind;
                    const uint32_t vx[4] = {tx, tx + 1, tx + 1, tx}, vy[4] = {ty, ty, ty + 1, ty + 1};
                    for (int k = 0; k < 4; ++k) {
                        float h = L.heights[vy[k] * L.xVerts + vx[k]];
                        if (!std::isfinite(h) || std::fabs(h - L.basePosition.z) > 2000.0f) h = L.basePosition.z;
                        c.p[k] = glm::vec3(L.basePosition.x + vx[k] * W3D_LIQ_CELL, L.basePosition.y + vy[k] * W3D_LIQ_CELL, h);
                    }
                    a.liquid.push_back(c);
                }
            if (a.liquid.size() > before) ++st.liquidWmoGroups;
            if (o.verbose && a.liquid.size() > before)
                std::printf("    liquid in group %s: %u x %u cells, kind %d, %zu wet\n", g.name.c_str(), (unsigned)L.xTiles,
                            (unsigned)L.yTiles, kind, a.liquid.size() - before);
        }
    }

    // 6.42: the portals between the groups. A group's centre is the middle of the vertices its render batches use (below); the
    // neighbour's is needed to tell which side of a portal it lies on and to carry the portal's polygon over to the group's frame.
    const RootPortals allPortals = rootPortals(bytes);   // (the doorways' light needs them whatever --no-portals says)
    const RootPortals rp = o.noPortals ? RootPortals{} : allPortals;
    auto centerOfGroup = [&](const wowee::pipeline::WMOGroup& g, glm::vec3* out) {
        glm::vec3 lo(1e30f), hi(-1e30f);
        for (const auto& b : g.batches) {
            if (b.materialId == 0xFF) continue;
            for (uint32_t k = b.startIndex; k < b.startIndex + b.indexCount && k < g.indices.size(); ++k) {
                uint16_t vi = g.indices[k];
                if (vi >= g.vertices.size()) continue;
                lo = glm::min(lo, g.vertices[vi].position);
                hi = glm::max(hi, g.vertices[vi].position);
            }
        }
        if (lo.x > hi.x) return false;
        *out = 0.5f * (lo + hi);
        return true;
    };
    const std::vector<W3dRoomFog> fogs = rootFogs(bytes);
    auto fogsOfGroup = [&](uint32_t gi, const glm::vec3& center) {
        std::vector<W3dRoomFog> out;
        std::set<uint32_t> seen;
        for (uint32_t id : w.groups[gi].fogIndices) {
            if (id >= fogs.size() || !seen.insert(id).second) continue;
            W3dRoomFog f = fogs[id];
            if (!(f.flags & W3D_ROOMFOG_ALL) && !(f.outer > 0.0f)) continue;
            for (int k = 0; k < 3; ++k) f.pos[k] -= center[k];
            out.push_back(f);
        }
        return out;
    };
    auto portalsOfGroup = [&](uint32_t gi, const glm::vec3& center) {
        std::vector<W3dPortal> out;
        const auto& g = w.groups[gi];
        for (uint32_t k = g.portalStart; k < (uint32_t)g.portalStart + g.portalCount && k < rp.refs.size() && out.size() < W3D_PORTAL_MAX; ++k) {
            const RootPortals::Ref& ref = rp.refs[k];
            if (ref.portal >= rp.portals.size() || ref.group >= w.groups.size() || ref.group == gi) continue;
            const RootPortals::P& pt = rp.portals[ref.portal];
            if (pt.count < 3 || (size_t)pt.first + pt.count > rp.verts.size()) continue;
            const auto& og = w.groups[ref.group];
            if (og.vertices.empty() || og.indices.empty()) continue;
            glm::vec3 oc;
            if (!centerOfGroup(og, &oc)) continue;
            // the polygon's plane (Newell) and bounding sphere
            glm::vec3 n(0.0f), mid(0.0f);
            for (uint32_t i = 0; i < pt.count; ++i) {
                const glm::vec3& a = rp.verts[pt.first + i];
                const glm::vec3& b2 = rp.verts[pt.first + (i + 1) % pt.count];
                n.x += (a.y - b2.y) * (a.z + b2.z);
                n.y += (a.z - b2.z) * (a.x + b2.x);
                n.z += (a.x - b2.x) * (a.y + b2.y);
                mid += a;
            }
            mid /= (float)pt.count;
            float nl = glm::length(n);
            if (!(nl > 1e-6f)) { n = pt.n; nl = glm::length(n); }
            if (!(nl > 1e-6f)) continue;
            n /= nl;
            float rad = 0;
            for (uint32_t i = 0; i < pt.count; ++i) rad = std::max(rad, glm::length(rp.verts[pt.first + i] - mid));
            // out of this group, into the other: this group's centre is on the negative side, the other's on the positive
            const float d = glm::dot(n, mid);
            const float sThis = glm::dot(n, center) - d, sOther = glm::dot(n, oc) - d;
            uint32_t flags = 0;
            if (sThis > 0 && sOther < 0) { n = -n; }
            else if (!(sThis < 0 && sOther > 0)) flags |= W3D_PORTAL_NOFACE;   // both centres on one side: the plane says nothing
            W3dPortal wp{};
            char idKey[600];
            std::snprintf(idKey, sizeof idKey, "%s#%u", key.c_str(), (unsigned)ref.group);
            wp.toModel = pack.keyId(W3D_ENTRY_MODEL, idKey);
            const glm::vec3 dl = oc - center, cl = mid - center;
            wp.delta[0] = dl.x; wp.delta[1] = dl.y; wp.delta[2] = dl.z;
            wp.plane[0] = n.x; wp.plane[1] = n.y; wp.plane[2] = n.z;
            wp.plane[3] = glm::dot(n, mid - center);
            wp.center[0] = cl.x; wp.center[1] = cl.y; wp.center[2] = cl.z;
            wp.radius = rad;
            wp.flags = flags;
            out.push_back(wp);
        }
        return out;
    };

    // the portals of a group as the doorway light needs them (wmo_light.hpp), WMO space
    auto lightPortals = [&](uint32_t gi, const glm::vec3& center) {
        std::vector<wmolight::Portal> out;
        const auto& g = w.groups[gi];
        for (uint32_t k = g.portalStart; k < (uint32_t)g.portalStart + g.portalCount && k < allPortals.refs.size(); ++k) {
            const RootPortals::Ref& ref = allPortals.refs[k];
            if (ref.portal >= allPortals.portals.size() || ref.group >= w.groups.size()) continue;
            const RootPortals::P& pt = allPortals.portals[ref.portal];
            const float nl = glm::length(pt.n);
            if (pt.count < 3 || (size_t)pt.first + pt.count > allPortals.verts.size() || !(nl > 1e-6f)) continue;
            wmolight::Portal q;
            for (uint32_t i = 0; i < pt.count; ++i) {
                const glm::vec3& v = allPortals.verts[pt.first + i];
                q.poly.push_back({v.x, v.y, v.z});
            }
            q.n = {pt.n.x / nl, pt.n.y / nl, pt.n.z / nl};
            q.d = -wmolight::dot(q.n, q.poly[0]);
            // the file's side is believed when the group's middle agrees: taken the wrong way round, a whole room would be outdoors
            const float mid = wmolight::dot(q.n, {center.x, center.y, center.z}) + q.d;
            if ((ref.side > 0 && mid > 0) || (ref.side < 0 && mid < 0)) q.side = ref.side > 0 ? 1 : -1;
            q.outdoors = (w.groups[ref.group].flags & (wmolight::kGroupExterior | wmolight::kGroupExteriorLit)) != 0;
            out.push_back(std::move(q));
        }
        return out;
    };

    std::set<uint32_t> portalTarget;   // 6.48: groups some portal leads to (their model id must stay one model)
    for (const auto& ref : rp.refs) portalTarget.insert(ref.group);
    size_t groupsOk = 0;
    for (uint32_t gi = 0; gi < w.groups.size(); ++gi) {
        const auto& g = w.groups[gi];
        if (g.vertices.empty() || g.indices.empty()) continue;
        trace("WMO %s group %u/%u (%zu vertices, %zu indices, %zu batches)", path.c_str(), gi, (unsigned)w.groups.size(),
              g.vertices.size(), g.indices.size(), g.batches.size());
        if (o.wmoExteriorOnly && (g.flags & 0x2000) && !(g.flags & 0x8)) { ++st.wmoGroupsSkipped; continue; }
        // Group centre = centre of the vertices actually used by render batches.
        glm::vec3 lo(1e30f), hi(-1e30f);
        for (const auto& b : g.batches) {
            if (b.materialId == 0xFF) continue;
            for (uint32_t k = b.startIndex; k < b.startIndex + b.indexCount && k < g.indices.size(); ++k) {
                uint16_t vi = g.indices[k];
                if (vi >= g.vertices.size()) continue;
                lo = glm::min(lo, g.vertices[vi].position);
                hi = glm::max(hi, g.vertices[vi].position);
            }
        }
        if (lo.x > hi.x) continue;
        glm::vec3 center = 0.5f * (lo + hi);

        ModelSource src;
        const bool baked = gi < groupColors.size() && !groupColors[gi].empty();   // the group has baked colours (MOCV)
        // which light each batch takes; colours are written when any surface is not plainly outdoors, or glows at night
        std::vector<wmolight::Class> batchCls(g.batches.size(), wmolight::Ext);
        std::vector<uint8_t> batchGlow(g.batches.size(), 0);
        for (size_t bi = 0; bi < g.batches.size(); ++bi) {
            const auto& b = g.batches[bi];
            if (b.materialId == 0xFF || b.indexCount < 3) continue;
            const uint32_t mf = b.materialId < w.materials.size() ? w.materials[b.materialId].flags : 0;
            batchCls[bi] = wmolight::batchClass(groupRuns[gi], bi, g.batches.size(), g.flags, mf, baked);
            batchGlow[bi] = batchCls[bi] == wmolight::Ext && (mf & wmolight::kMatNightGlow) && !(mf & wmolight::kMatUnlit) &&
                            (w.materials[b.materialId].color1 & 0xFFFFFFu);
            if (batchCls[bi] != wmolight::Ext || batchGlow[bi]) src.hasVertexColors = true;
            ++(batchCls[bi] == wmolight::Trans ? st.wmoBatchesDoor : batchCls[bi] == wmolight::Int ? st.wmoBatchesRoom : st.wmoBatchesOutdoor);
            st.wmoBatchesGlow += batchGlow[bi];
        }
        if (baked)
            trace("WMO %s group %u: %zu authored vertex colors", path.c_str(), gi, groupColors[gi].size());
        src.verts.resize(g.vertices.size());
        for (size_t i = 0; i < g.vertices.size(); ++i) {
            const auto& v = g.vertices[i];
            auto& d = src.verts[i];
            d.p[0] = v.position.x - center.x; d.p[1] = v.position.y - center.y; d.p[2] = v.position.z - center.z;
            d.n[0] = v.normal.x; d.n[1] = v.normal.y; d.n[2] = v.normal.z;
            d.uv[0] = v.texCoord.x; d.uv[1] = v.texCoord.y;
        }
        // A vertex belongs to one kind of light; one that batches of two kinds share is written once for each.
        // key: the class, and the glow's colour for a glowing surface
        std::vector<uint32_t> vertKey(src.verts.size(), 0);
        std::map<std::pair<uint32_t, uint32_t>, uint32_t> twins;
        std::vector<wmolight::Portal> doors;
        bool doorsRead = false;
        auto litVertex = [&](uint32_t i, wmolight::Class cls, uint32_t glow) -> uint32_t {
            const uint32_t key2 = 0x80000000u | (uint32_t)cls << 24 | glow;
            uint32_t at = i;
            if (vertKey[i] && vertKey[i] != key2) {
                auto [it, fresh] = twins.emplace(std::make_pair(i, key2), (uint32_t)src.verts.size());
                if (!fresh) return it->second;
                const ModelSource::V copy = src.verts[i];
                src.verts.push_back(copy);
                at = it->second;
            } else if (vertKey[i]) return i;
            else vertKey[i] = key2;
            auto& d = src.verts[at];
            if (cls == wmolight::Ext) {
                for (int k = 0; k < 3; ++k) d.rgba[k] = glow ? (float)((glow >> (16 - 8 * k)) & 255) / 255.0f : 1.0f;   // (MOMT colours are BGRA)
                d.rgba[3] = 1.0f;
                return at;
            }
            for (int k = 0; k < 3; ++k) d.rgba[k] = groupColors[gi][i][k] / 255.0f;
            d.rgba[3] = 0.0f;
            if (cls == wmolight::Trans) {
                if (!doorsRead) { doors = lightPortals(gi, center); doorsRead = true; }
                const auto& p = g.vertices[i].position;
                d.rgba[3] = wmolight::outdoorShare({p.x, p.y, p.z}, doors);
            }
            return at;
        };
        std::map<uint32_t, uint32_t> slot;   // TEX id -> slot in this model's table
        for (size_t bi = 0; bi < g.batches.size(); ++bi) {
            const auto& b = g.batches[bi];
            if (b.materialId == 0xFF || b.indexCount < 3) continue;
            if ((size_t)b.startIndex + b.indexCount > g.indices.size()) continue;
            // (an index count that is not a multiple of 3 is trimmed by buildModelBlob)
            ModelSource::Sub s;
            s.texId = UINT32_MAX;
            s.blend = W3D_BLEND_OPAQUE;
            s.flags = W3D_SUBF_BUILDING | (((g.flags & 0x2000) && !(g.flags & 0x8)) ? W3D_SUBF_INTERIOR : 0) |
                      ((baked && !(g.flags & (wmolight::kGroupExterior | wmolight::kGroupExteriorLit))) ? W3D_SUBF_ROOM_LIT : 0) |
                      (batchGlow[bi] ? W3D_SUBF_NIGHTGLOW : 0);
            if (b.materialId < w.materials.size()) {
                const auto& m = w.materials[b.materialId];
                s.blend = mapWmoBlend(m.blendMode);
                s.flags |= (uint8_t)(((m.flags & 0x4) ? W3D_SUBF_TWO_SIDED : 0) | ((m.flags & 0x1) ? W3D_SUBF_UNLIT : 0) | ((m.flags & 0x2) ? W3D_SUBF_NOFOG : 0));
                uint32_t tid = texFor(m.texture1, s.blend != W3D_BLEND_OPAQUE);
                if (tramAudit)
                    std::printf("TRAM BATCH group=%u groupFlags=%x material=%u indices=%u texture=%s id=%u vertexColors=%d\n",
                        gi, (unsigned)g.flags, (unsigned)b.materialId, (unsigned)b.indexCount,
                        textureName(m.texture1), tid, (int)src.hasVertexColors);
                if (!tid) {   // the batch is drawn untextured (flat grey): say why
                    ++untextured;
                    if (o.verbose && untexLogged++ < 12) {
                        auto ti = w.textureOffsetToIndex.find(m.texture1);
                        std::printf("    UNTEXTURED batch in group %u: material %u texture1 offset %u (%s), flags 0x%x, shader %u, blend %u\n", gi,
                                    (unsigned)b.materialId, (unsigned)m.texture1,
                                    ti == w.textureOffsetToIndex.end() ? "offset not in the texture table" :
                                    ti->second >= w.textures.size() ? "index out of range" : w.textures[ti->second].c_str(),
                                    (unsigned)m.flags, (unsigned)m.shader, (unsigned)m.blendMode);
                    }
                }
                if (tid) {
                    auto [si, fresh] = slot.emplace(tid, (uint32_t)src.texIds.size());
                    if (fresh) src.texIds.push_back(tid);
                    s.texId = si->second;
                }
            }
            s.idx.assign(g.indices.begin() + b.startIndex, g.indices.begin() + b.startIndex + b.indexCount);
            const uint32_t glow = batchGlow[bi] ? w.materials[b.materialId].color1 & 0xFFFFFFu : 0;
            for (uint32_t& i : s.idx) {
                if (i >= g.vertices.size()) i = 0;
                if (src.hasVertexColors) i = litVertex(i, batchCls[bi], glow);
            }
            src.subs.push_back(std::move(s));
        }
        if (src.subs.empty()) continue;
        size_t tris = 0;
        if (!rp.refs.empty()) { src.portals = portalsOfGroup(gi, center); st.wmoPortals += src.portals.size(); if (!src.portals.empty()) ++st.wmoPortalGroups; }
        if ((g.flags & 0x2000) && !(g.flags & 0x8)) { src.roomFogs = fogsOfGroup(gi, center); if (!src.roomFogs.empty()) ++st.wmoFogGroups; }
        if (!o.dumpWmo.empty()) {   // 6.47d
            char dk[600];
            std::snprintf(dk, sizeof dk, "%s#%u", key.c_str(), gi);
            if (dumpWmoWanted(o.dumpWmo, dk)) {
                std::string dir = o.out;
                const size_t sl = dir.find_last_of("/\\");
                if (dir.size() > 5 && dir.compare(dir.size() - 5, 5, ".w3dp") == 0) dir = sl == std::string::npos ? "." : dir.substr(0, sl);
                dumpWmoGroup(src, dk, dir + "/wmo_dump");
            }
        }
        // 6.48: a big outside group (Stormwind #46: 260 x 340 yd in one mesh, whole triangles - nothing to simplify) is cut into
        // pieces of about o.wmoChunk yards, each its own model and placement: what is out of view / out of range is not drawn and
        // a piece far from the camera takes its LOD by its own distance. Not a group with portals (they name the group's model),
        // not an interior one; piece 0 keeps the group's id (far objects find the building by it).
        const bool outside = !(g.flags & 0x2000) || (g.flags & 0x8);
        const bool canCut = o.wmoChunk > 0 && outside && src.portals.empty() && !portalTarget.count(gi) && src.uvTracks.empty();
        std::vector<ModelChunk> chunks;
        size_t cutIn = 0;   // (the group's triangles before its budget pass, for the report)
        if (canCut && std::max(hi.x - lo.x, hi.y - lo.y) > 1.5f * o.wmoChunk) {
            // the whole group simplified first (pieces simplified alone kept more: their cut edges locked), then cut
            for (const auto& sb : src.subs) cutIn += sb.idx.size() / 3;
            simplifyModelSource(src, o.wmoGroupTris, o.drawMaxError, o.drawWallError);
            chunks = splitModelSource(src, o.wmoChunk, (size_t)o.wmoChunkMinTris);
            if (chunks.size() <= 1) chunks.clear();
        }
        if (chunks.empty()) chunks.push_back({std::move(src), {0, 0, 0}});
        size_t srcTris = 0;
        for (const auto& c : chunks) for (const auto& sb : c.src.subs) srcTris += sb.idx.size() / 3;
        if (chunks.size() > 1) { ++st.wmoGroupsCut; st.wmoChunks += chunks.size(); }
        size_t groupTris = 0, lod1 = 0, lod2 = 0;
        for (size_t ci = 0; ci < chunks.size(); ++ci) {
            ModelSource& cs = chunks[ci].src;
            size_t ctris = 0;
            for (const auto& sb : cs.subs) ctris += sb.idx.size() / 3;
            // (the group's budget shared by triangle count: cutting does not make a group heavier)
            const int budget = chunks.size() == 1 ? o.wmoGroupTris : 0;   // (a cut group had its budget pass whole)
            (void)ctris;
            size_t ptris = 0;
            int pflipped = 0;
            auto blob = buildModelBlob(cs, budget, &ptris, &pflipped, o.drawMaxError, o.drawWallError,
                                       o.wmoLodError[0] > 0 ? o.wmoLodError : nullptr, o.wmoLodLockBorder);
            st.wmoSubsFlipped += pflipped;
            if (cs.dropped && o.verbose)
                std::printf("    group %u of %s: %zu bad indices dropped (partial triangle or index out of range)\n", gi, path.c_str(),
                            cs.dropped);
            if (blob.empty()) { ++st.wmoGroupsFailed; continue; }
            char idKey[600];
            if (ci == 0) std::snprintf(idKey, sizeof idKey, "%s#%u", key.c_str(), gi);
            else std::snprintf(idKey, sizeof idKey, "%s#%u.%zu", key.c_str(), gi, ci);
            uint32_t id = pack.keyId(W3D_ENTRY_MODEL, idKey);
            pack.add(W3D_ENTRY_MODEL, id, std::move(blob));
            const glm::vec3 pc = center + glm::vec3(chunks[ci].offset[0], chunks[ci].offset[1], chunks[ci].offset[2]);
            a.groups.push_back({id, pc, gi});
            groupTris += ptris;
            lod1 += cs.statLod[0]; lod2 += cs.statLod[1];
            if (chunks.size() == 1 && outside) noteHeavyGroup(idKey, cs.statIn, ptris, cs.statLod[0], cs.statLod[1]);   // 6.47: report
        }
        if (chunks.size() > 1 && outside) {   // (a cut group listed whole under its own name)
            char gk[600];
            std::snprintf(gk, sizeof gk, "%s#%u (%zu pieces)", key.c_str(), gi, chunks.size());
            noteHeavyGroup(gk, cutIn, groupTris, lod1, lod2);
        }
        tris = groupTris;
        st.wmoTris += tris;
        ++st.wmoGroups;
        ++groupsOk;
        if (o.verbose)
            std::printf("    group %2u %-28.28s %5zu tris %s\n", gi, g.name.c_str(), tris,
                        (g.flags & 0x2000) ? "interior" : "exterior");
    }

    // 6.29: the far shell - the outside groups' drawn triangles (no interiors, no additive glows), each with the mean colour
    // of its material's texture
    if (!o.noFarObjects && groupsOk) {
        std::vector<float> tris, rgb;
        std::map<uint32_t, std::array<float, 3>> matRgb;
        for (const auto& g : w.groups) {
            if ((g.flags & 0x2000) && !(g.flags & 0x8)) continue;
            for (const auto& b : g.batches) {
                if (b.materialId == 0xFF || b.materialId >= w.materials.size()) continue;
                const auto& m = w.materials[b.materialId];
                if (m.blendMode >= 3) continue;
                auto mc = matRgb.find(b.materialId);
                if (mc == matRgb.end()) {
                    std::array<float, 3> c{0.55f, 0.52f, 0.47f};
                    auto ti = w.textureOffsetToIndex.find(m.texture1);
                    if (ti != w.textureOffsetToIndex.end() && ti->second < w.textures.size()) farMeanColour(&data, w.textures[ti->second], c.data());
                    mc = matRgb.emplace(b.materialId, c).first;
                }
                for (uint32_t k = b.startIndex; k + 2 < b.startIndex + b.indexCount && k + 2 < g.indices.size(); k += 3) {
                    const uint16_t i0 = g.indices[k], i1 = g.indices[k + 1], i2 = g.indices[k + 2];
                    if (i0 >= g.vertices.size() || i1 >= g.vertices.size() || i2 >= g.vertices.size()) continue;
                    for (uint16_t vi : {i0, i1, i2}) {
                        const auto& p = g.vertices[vi].position;
                        tris.insert(tris.end(), {p.x, p.y, p.z});
                    }
                    rgb.insert(rgb.end(), mc->second.begin(), mc->second.end());
                }
            }
        }
        a.hasShell = buildFarShell(tris, rgb, o.farObjMin, o.farObjTris, a.shell);
        if (a.hasShell && o.verbose)
            std::printf("    far shell: %zu triangles -> %zu, %zu vertices, radius %.0f yd\n", tris.size() / 9, a.shell.idx.size() / 3,
                        a.shell.pos.size() / 3, a.shell.radius);
    }

    if (untextured && o.verbose) std::printf("  WMO %s: %zu batches drawn untextured\n", path.c_str(), untextured);
    st.wmoBatchesUntextured += untextured;

    // Doodad sets: local transforms (WMO space).
    a.sets.resize(w.doodadSets.size());
    for (size_t si = 0; si < w.doodadSets.size(); ++si) {
        const auto& set = w.doodadSets[si];
        for (uint32_t k = 0; k < set.count; ++k) {
            uint32_t di = set.startIndex + k;
            if (di >= w.doodads.size()) break;
            const auto& d = w.doodads[di];
            auto nm = w.doodadNames.find(d.nameIndex);
            if (tramAudit && nm != w.doodadNames.end())
                std::printf("TRAM DOODAD set=%zu index=%u path=%s pos=%.2f,%.2f,%.2f\n",
                    si, di, nm->second.c_str(), d.position.x, d.position.y, d.position.z);
            if (nm == w.doodadNames.end() || nm->second.empty()) continue;
            glm::quat q(d.rotation.w, d.rotation.x, d.rotation.y, d.rotation.z);
            glm::mat4 local(1.0f);
            local = glm::translate(local, d.position);
            local *= glm::mat4_cast(q);
            local = glm::scale(local, glm::vec3(d.scale));
            // Preserve normalized RGBA from MODD; alpha is metadata, not mesh opacity.
            a.sets[si].push_back({wowee::pipeline::modelPathToM2(nm->second), local, d.color, di, indoorDoodad(membership[di], membershipComplete), w.ambientColor});
        }
    }
    if (w.doodads.size() >= 100) {   // the big buildings (cities, inns, dungeons): how their doodads were classified
        size_t ci = 0, ce = 0, cm = 0, cu = 0;
        for (uint8_t mb : membership) { if (!mb) ++cu; else if (mb == 1 && membershipComplete) ++ci; else if (mb == 2) ++ce; else ++cm; }
        std::printf("  WMO doodad lighting: %s: %zu doodads: %zu indoor-only, %zu exterior-only, %zu shared/undecided, %zu unreferenced%s\n",
                    path.c_str(), w.doodads.size(), ci, ce, cm, cu, membershipComplete ? "" : " (a group was unreadable)");
    }
    ++st.mdRoots;
    if (!membershipComplete) ++st.mdRootsIncomplete;
    for (uint8_t mb : membership) {   // every doodad of the root, whatever its set
        if (mb == 0) ++st.mdUnreferenced;
        else if (mb == 1) membershipComplete ? ++st.mdIndoor : ++st.mdMixed;
        else if (mb == 2) ++st.mdExterior;
        else ++st.mdMixed;
    }
    a.ok = groupsOk > 0;
    if (a.ok) ++st.wmoOk; else ++st.wmoFailed;
    if (o.verbose)
        std::printf("  WMO %-56s %zu/%u groups, %zu doodad sets\n", path.c_str(), groupsOk, w.nGroups, a.sets.size());
    return a;
}

// Sutherland-Hodgman clip of a triangle (x, y, z) to the rectangle [x0,x1] x [y0,y1];
// z is interpolated linearly (exact for planar faces). Returns the polygon.
static std::vector<glm::vec3> clipToRect(const glm::vec3* tri, float x0, float y0, float x1, float y1) {
    std::vector<glm::vec3> poly(tri, tri + 3), out;
    for (int edge = 0; edge < 4; ++edge) {
        out.clear();
        auto inside = [&](const glm::vec3& p) {
            switch (edge) {
                case 0: return p.x >= x0;
                case 1: return p.x <= x1;
                case 2: return p.y >= y0;
                default: return p.y <= y1;
            }
        };
        auto cut = [&](const glm::vec3& a, const glm::vec3& b) {
            float t;
            switch (edge) {
                case 0: t = (x0 - a.x) / (b.x - a.x); break;
                case 1: t = (x1 - a.x) / (b.x - a.x); break;
                case 2: t = (y0 - a.y) / (b.y - a.y); break;
                default: t = (y1 - a.y) / (b.y - a.y); break;
            }
            return a + (b - a) * t;
        };
        for (size_t i = 0; i < poly.size(); ++i) {
            const glm::vec3& cur = poly[i];
            const glm::vec3& prev = poly[(i + poly.size() - 1) % poly.size()];
            bool ci = inside(cur), pi = inside(prev);
            if (ci) {
                if (!pi) out.push_back(cut(prev, cur));
                out.push_back(cur);
            } else if (pi) {
                out.push_back(cut(prev, cur));
            }
        }
        poly.swap(out);
        if (poly.empty()) break;
    }
    return poly;
}

// Classifies collision triangles (local space, 3 vertices each) placed by W as floors or
// walls and clips them into every tile of the region they touch.
static void addCollisionTris(const Options& o, ConvStats& st, const glm::vec3* src, size_t vertCount,
                             const glm::mat4& W, bool fromM2, const uint32_t* meta = nullptr,
                             const uint16_t* srcFlags = nullptr) {
    const float TS = 533.33333f;
    for (size_t i = 0; i + 2 < vertCount; i += 3) {
        glm::vec3 v[3];
        for (int k = 0; k < 3; ++k) v[k] = glm::vec3(W * glm::vec4(src[i + k], 1.0f));
        (fromM2 ? st.m2CollSource : st.collSource)++;
        glm::vec3 n = glm::cross(v[1] - v[0], v[2] - v[0]);
        float len = glm::length(n);
        if (!(len > 1e-6f)) continue;                     // degenerate (or NaN from a broken model)
        bool wall = std::fabs(n.z) / len < W3D_WALK_MIN_NZ;   // steeper than the walkable slope (w3d_collision.h, 6.18c)
        const bool floorOnly = srcFlags && (srcFlags[i / 3] & W3D_COLL_FLOOR_ONLY);
        // Stage 2b: a detail floor steepened by the placement rotation is dropped, never turned
        // into a wall - decoration must not block horizontal movement.
        if (floorOnly && wall) continue;
        if (wall && o.noWalls) continue;
        if (wall) (fromM2 ? st.m2CollWalls : st.collWalls)++;
        else (fromM2 ? st.m2CollWalkable : st.collWalkable)++;
        if (floorOnly) ++st.collFloorOnly;
        uint16_t flags = (uint16_t)((wall ? W3D_COLL_WALL : 0u) | (fromM2 ? W3D_COLL_M2 : 0u) |
                                    (floorOnly ? W3D_COLL_FLOOR_ONLY : 0u));
        float minX = std::min({v[0].x, v[1].x, v[2].x}), maxX = std::max({v[0].x, v[1].x, v[2].x});
        float minY = std::min({v[0].y, v[1].y, v[2].y}), maxY = std::max({v[0].y, v[1].y, v[2].y});
        // tiles overlapped: tileY from x, tileX from y (tile min corner = (32 - t - 1) * TS)
        // The float -> int conversion is clamped: a vertex far outside the world (a broken model, 1e30) made it undefined, and
        // the loops below then ran for ~2^31 steps (a hang). Only the tiles of the region are visited.
        auto tileOf = [](float v) { return !(v > -1e6f) ? -1000000 : v > 1e6f ? 1000000 : (int)std::floor(v); };
        int ty0 = std::max(tileOf(32.0f - maxX / TS), o.tileY0), ty1 = std::min(tileOf(32.0f - minX / TS), o.tileY1);
        int tx0 = std::max(tileOf(32.0f - maxY / TS), o.tileX0), tx1 = std::min(tileOf(32.0f - minY / TS), o.tileX1);
        for (int tx = tx0; tx <= tx1; ++tx)
            for (int ty = ty0; ty <= ty1; ++ty) {
                float rx0 = (32.0f - ty - 1.0f) * TS, ry0 = (32.0f - tx - 1.0f) * TS;
                std::vector<glm::vec3> poly = clipToRect(v, rx0, ry0, rx0 + TS, ry0 + TS);
                if (poly.size() < 3) continue;
                auto& dst = st.collTris[w3d_tile_id(tx, ty)];
                for (size_t k = 1; k + 1 < poly.size(); ++k) {
                    ConvStats::CollTri t = {{poly[0].x, poly[0].y, poly[0].z, poly[k].x, poly[k].y, poly[k].z,
                                             poly[k + 1].x, poly[k + 1].y, poly[k + 1].z}, flags,
                                            meta ? meta[i / 3] : 0u};
                    dst.push_back(t);
                    ++st.collPieces;
                    if (floorOnly) ++st.collFloorOnlyPieces;
                }
            }
    }
}

void addPlacementCollision(const Options& o, ConvStats& st, const W3dPlacement& p) {
    if (o.noFloors || o.noDoodadColl) return;
    auto it = st.m2Coll.find(p.modelId);
    if (it == st.m2Coll.end() || it->second.empty()) return;
    glm::mat4 M(1.0f);   // same order as the 3DS renderer: T(pos) * Rz * Ry * Rx * S(scale)
    M = glm::translate(M, glm::vec3(p.pos[0], p.pos[1], p.pos[2]));
    M = glm::rotate(M, p.rot[2], glm::vec3(0, 0, 1));
    M = glm::rotate(M, p.rot[1], glm::vec3(0, 1, 0));
    M = glm::rotate(M, p.rot[0], glm::vec3(1, 0, 0));
    M = glm::scale(M, glm::vec3(p.scale));
    static_assert(sizeof(glm::vec3) == 3 * sizeof(float), "packed vec3");
    addCollisionTris(o, st, reinterpret_cast<const glm::vec3*>(it->second.data()), it->second.size() / 3, M, true);
    ++st.m2CollPlaced;
}

void emitCollision(const Options& o, PackWriter& pack, ConvStats& st) {
    const float TS = 533.33333f;
    for (auto& [tid, tris] : st.collTris) {
        if (tris.empty()) continue;
        // Collision of a building/doodad that overhangs a tile the map has no terrain for: the pack validator rejects it
        // ("collision without terrain tile") and the console never loads a tile without terrain. Skip it.
        if (!pack.has(W3D_ENTRY_TERRAIN, tid)) { ++st.collOrphanTiles; continue; }
        // Finer grid for dense tiles (cities, forests with trunk collision): walls are tested
        // every step, so fewer triangles per cell matter more than the index size.
        const uint32_t N = tris.size() > 6000 ? 64 : 32;
        uint32_t tx = tid / 64, ty = tid % 64;
        float ox = (32.0f - ty - 1.0f) * TS, oy = (32.0f - tx - 1.0f) * TS;
        float zmin = 1e30f, zmax = -1e30f;
        for (auto& t : tris) for (int k = 0; k < 3; ++k) { zmin = std::min(zmin, t.v[k * 3 + 2]); zmax = std::max(zmax, t.v[k * 3 + 2]); }
        W3dCollHeader h{};
        h.tileX = tx; h.tileY = ty;
        h.origin[0] = ox; h.origin[1] = oy; h.origin[2] = 0.5f * (zmin + zmax);
        h.zScale = std::max((zmax - zmin) / 65000.0f, 1.0f / 256.0f);
        h.gridN = N;
        std::vector<W3dCollTri> q(tris.size());
        auto qxy = [&](float v) { return (uint16_t)std::clamp((int)std::lround(v / W3D_COLL_XY_SCALE), 0, 65535); };
        for (size_t i = 0; i < tris.size(); ++i) {
            const auto& t = tris[i];
            for (int k = 0; k < 3; ++k) {
                q[i].x[k] = qxy(t.v[k * 3] - ox);
                q[i].y[k] = qxy(t.v[k * 3 + 1] - oy);
                q[i].z[k] = (int16_t)std::clamp((int)std::lround((t.v[k * 3 + 2] - h.origin[2]) / h.zScale), -32767, 32767);
            }
            q[i].flags = t.flags;
        }
        // Stage 2b: exact-duplicate removal only - same quantised triangle (any vertex order) with
        // the same flags is provably redundant. No coverage selection: every distinct floor stays.
        {
            std::set<std::array<int32_t, 10>> seen;
            std::vector<W3dCollTri> q2;
            std::vector<ConvStats::CollTri> tris2;
            q2.reserve(q.size()); tris2.reserve(tris.size());
            for (size_t i = 0; i < q.size(); ++i) {
                std::array<int32_t, 3> v[3];
                for (int k = 0; k < 3; ++k) v[k] = {(int32_t)q[i].x[k], (int32_t)q[i].y[k], (int32_t)q[i].z[k]};
                std::sort(v, v + 3);
                std::array<int32_t, 10> key = {v[0][0], v[0][1], v[0][2], v[1][0], v[1][1], v[1][2],
                                              v[2][0], v[2][1], v[2][2], (int32_t)q[i].flags};
                if (!seen.insert(key).second) { ++st.collDupRemoved; continue; }
                q2.push_back(q[i]);
                tris2.push_back(tris[i]);
            }
            q.swap(q2);
            tris.swap(tris2);
        }
        h.triCount = (uint32_t)tris.size();
        std::vector<std::vector<uint32_t>> cells(N * N);
        for (size_t i = 0; i < tris.size(); ++i) {
            const auto& t = tris[i];
            float lx[3], ly[3];
            for (int k = 0; k < 3; ++k) { lx[k] = t.v[k * 3] - ox; ly[k] = t.v[k * 3 + 1] - oy; }
            float cs = TS / N;
            int cx0 = std::clamp((int)std::floor(std::min({lx[0], lx[1], lx[2]}) / cs), 0, (int)N - 1);
            int cx1 = std::clamp((int)std::floor(std::max({lx[0], lx[1], lx[2]}) / cs), 0, (int)N - 1);
            int cy0 = std::clamp((int)std::floor(std::min({ly[0], ly[1], ly[2]}) / cs), 0, (int)N - 1);
            int cy1 = std::clamp((int)std::floor(std::max({ly[0], ly[1], ly[2]}) / cs), 0, (int)N - 1);
            for (int cy = cy0; cy <= cy1; ++cy)
                for (int cx = cx0; cx <= cx1; ++cx) cells[cy * N + cx].push_back((uint32_t)i);
        }
        std::vector<uint32_t> start(N * N + 1), index;
        for (uint32_t c = 0; c < N * N; ++c) {
            start[c] = (uint32_t)index.size();
            index.insert(index.end(), cells[c].begin(), cells[c].end());
        }
        start[N * N] = (uint32_t)index.size();
        h.indexCount = (uint32_t)index.size();
        Blob b;
        b.put(h);
        b.align(4);
        size_t offC = b.putArray(start);
        b.align(4);
        size_t offI = b.putArray(index);
        b.align(4);
        size_t offT = b.putArray(q);
        b.align(4);
        // Stage 2a: per-triangle source metadata sidecar (movement never reads it; see w3d_format.h).
        std::vector<uint32_t> meta(tris.size());
        for (size_t i = 0; i < tris.size(); ++i) meta[i] = tris[i].meta;
        size_t offM = b.putArray(meta);
        b.align(4);
        auto* hp = b.at<W3dCollHeader>(0);
        hp->offCells = (uint32_t)offC; hp->offIndex = (uint32_t)offI; hp->offTris = (uint32_t)offT;
        hp->offMeta = (uint32_t)offM; hp->metaVersion = W3D_COLL_META_VERSION;
        st.collBytes += b.data.size();
        st.collMaxTileBytes = std::max(st.collMaxTileBytes, b.data.size());
        size_t walls = 0, floorOnly = 0;
        for (auto& t : tris) { walls += (t.flags & W3D_COLL_WALL) != 0; floorOnly += (t.flags & W3D_COLL_FLOOR_ONLY) != 0; }
        if (o.verbose)
            std::printf("  collision tile %u_%u: %zu triangles (%zu walls, %zu floor-only), grid %u, %.1f KB\n", tx, ty,
                        tris.size(), walls, floorOnly, N, b.data.size() / 1024.0);
        pack.add(W3D_ENTRY_COLLISION, tid, std::move(b.data));
    }
}

// Furniture of a room: MODD "used in place of global diffuse" (wowdev), the building's MOHD ambient around it.
static W3dPlacementLight furnitureLight(const WmoAsset::Doodad& d, size_t index) {
    const auto byte = [](float v) { return (uint8_t)(glm::clamp(v, 0.f, 1.f) * 255.f + 0.5f); };
    W3dPlacementLight l{};
    l.placementIndex = (uint32_t)index;
    for (int k = 0; k < 4; ++k) l.rgba[k] = byte(d.authoredLight[k]);
    for (int k = 0; k < 3; ++k) l.ambient[k] = byte(d.ambient[k]);
    return l;
}

void placeWmo(PackWriter& pack, const DataDir& data, const std::string& path, const float pos[3],
              const float eulerRad[3], uint16_t doodadSet, const Options& o, ConvStats& st,
              const std::function<uint32_t(const std::string&)>& modelFor, std::vector<W3dPlacement>& out, std::vector<W3dPlacementLight>* lights) {
    const WmoAsset& a = loadWmo(pack, data, path, o, st);
    if (!a.ok) return;
    glm::mat4 W(1.0f);
    W = glm::translate(W, glm::vec3(pos[0], pos[1], pos[2]));
    W = glm::rotate(W, eulerRad[2], glm::vec3(0, 0, 1));
    W = glm::rotate(W, eulerRad[1], glm::vec3(0, 1, 0));
    W = glm::rotate(W, eulerRad[0], glm::vec3(1, 0, 0));
    for (const auto& g : a.groups) {
        glm::vec4 c = W * glm::vec4(g.center, 1.0f);
        W3dPlacement p{};
        p.modelId = g.modelId;
        p.pos[0] = c.x; p.pos[1] = c.y; p.pos[2] = c.z;
        p.rot[0] = eulerRad[0]; p.rot[1] = eulerRad[1]; p.rot[2] = eulerRad[2];
        p.scale = 1.0f;
        out.push_back(p);
        ++st.wmoPlacedGroups;
        if (st.dump)
            std::fprintf(st.dump, "group %s %08x pos %.4f %.4f %.4f rot %.6f %.6f %.6f\n", path.c_str(), g.modelId,
                         p.pos[0], p.pos[1], p.pos[2], p.rot[0], p.rot[1], p.rot[2]);
    }
    ++st.wmoPlacements;
    // Placement-local identities, including every split group.
    if(!a.rawLights.empty()) {
        const size_t first=out.size()-a.groups.size();
        for(size_t i=0;i<a.rawLights.size();++i) {
            const auto p=placedLightPosition(a.rawLights[i],W);
            ConvStats::LocalLightSrc src;
            auto& l=src.light; const auto& raw=a.rawLights[i];
            l.pos[0]=p.x;l.pos[1]=p.y;l.pos[2]=p.z;
            l.intensity=raw.value(20);l.attenuationStart=raw.attenStart();l.attenuationEnd=raw.attenEnd();
            auto rgba=raw.rgba();std::memcpy(l.rgba,rgba.data(),4);std::memcpy(l.control,raw.raw.data(),4);
            if(o.verbose) std::fprintf(stderr,"    placed light %s tile=%d,%d first=%zu id=%zu xyz=%g,%g,%g groups=",path.c_str(),o.tileX,o.tileY,first,i,p.x,p.y,p.z);
            for(size_t j=0;j<a.groups.size();++j) {
                const auto gi=a.groups[j].sourceGroup;
                if(!a.lightRefsValid[gi]) continue;
                const auto& refs=a.lightRefs[gi];
                if(std::find(refs.begin(),refs.end(),i)!=refs.end()) {
                    src.groups.push_back({w3d_tile_id(o.tileX,o.tileY),uint32_t(first+j)});
                    if(o.verbose) std::fprintf(stderr," %zu(source=%u)",first+j,gi);
                }
            }
            if(o.verbose) std::fprintf(stderr,"\n");
            st.localLights.push_back(std::move(src));
        }
    }
    if (a.hasShell && !a.groups.empty()) {   // 6.29: a far object (emitFarObjects)
        const std::string key = DataDir::normalize(path);
        if (!st.farShells.count(key)) st.farShells[key] = a.shell;
        ConvStats::FarObjSrc f;
        f.key = key;
        std::memcpy(f.pos, pos, sizeof f.pos);
        std::memcpy(f.rot, eulerRad, sizeof f.rot);
        f.groupModel = a.groups[0].modelId;
        const glm::vec4 c = W * glm::vec4(a.groups[0].center, 1.0f);
        f.groupPos[0] = c.x; f.groupPos[1] = c.y; f.groupPos[2] = c.z;
        f.tile = o.tileY * 64 + o.tileX;   // the tile being converted writes the groups (also for a building whose origin is outside the region)
        st.farObjs.push_back(f);
    }
    if (!o.noFloors) addCollisionTris(o, st, a.coll.data(), a.coll.size(), W, false,
                                      a.collMeta.size() * 3 == a.coll.size() ? a.collMeta.data() : nullptr,
                                      a.collSrcFlags.size() * 3 == a.coll.size() ? a.collSrcFlags.data() : nullptr);
    // liquids: each cell goes to the tile under its centre (inside the region)
    for (const auto& c : a.liquid) {
        ConvStats::LiquidQuad q;
        glm::vec3 mid(0.0f);
        for (int k = 0; k < 4; ++k) {
            glm::vec3 v = glm::vec3(W * glm::vec4(c.p[k], 1.0f));
            q.p[k][0] = v.x; q.p[k][1] = v.y; q.p[k][2] = v.z;
            mid += 0.25f * v;
        }
        q.kind = c.kind;
        int tx, ty;
        if (!placementOwner(o, mid.x, mid.y, tx, ty)) continue;
        st.liquids[w3d_tile_id(tx, ty)].quads.push_back(q);
        ++st.liquidQuads;
    }
    if (o.noWmoDoodads) return;
    std::vector<size_t> sets = {0};
    if (doodadSet > 0 && doodadSet < a.sets.size()) sets.push_back(doodadSet);
    for (size_t si : sets) {
        if (si >= a.sets.size()) continue;
        for (const auto& d : a.sets[si]) {
            uint32_t mid = modelFor(d.path);
            glm::mat4 M = W * d.local;
            W3dPlacement p{};
            p.modelId = mid;
            p.pos[0] = M[3][0]; p.pos[1] = M[3][1]; p.pos[2] = M[3][2];
            p.scale = matrixToPlacement(&M[0][0], p.rot);
            if (st.dump)
                std::fprintf(st.dump, "doodad %s %s pos %.4f %.4f %.4f rot %.6f %.6f %.6f scale %.5f\n", d.path.c_str(),
                             mid ? "ok" : "missing", p.pos[0], p.pos[1], p.pos[2], p.rot[0], p.rot[1], p.rot[2], p.scale);
            if (!mid) continue;
            if (lights && d.indoorLight) lights->push_back(furnitureLight(d, out.size()));
            out.push_back(p);
            addPlacementCollision(o, st, p);
            ++st.wmoDoodads;
        }
    }
}

// 6.59: a WMO as a game object's model (GameObjectDisplayInfo -> .wmo): its groups and doodad set 0 as placements in the WMO's own
// space (as placeWmo with no turn at the origin), and its collision triangles in the same space. Nothing goes into the tiles (no
// collision cells, liquids or far shells): the client places the parts where the server puts the object.
bool wmoObjectParts(PackWriter& pack, const DataDir& data, const std::string& path, const Options& o, ConvStats& st,
                    const std::function<uint32_t(const std::string&)>& modelFor, std::vector<W3dPlacement>& parts,
                    std::vector<float>& coll, std::vector<W3dPlacementLight>& lights, bool* tooBig) {
    parts.clear();
    lights.clear();
    coll.clear();
    if (tooBig) *tooBig = false;
    {   // 6.59c: the root's box (MOHD +36: min, +48: max) first - a city or a dungeon is refused before its groups are converted
        // (the box may hold doodads or a sky past the walls: a quarter of slack, the collision box decides below)
        std::vector<uint8_t> b;
        if (data.read(path, b))
            for (size_t p = 0; p + 8 <= b.size();) {
                uint32_t len;
                std::memcpy(&len, &b[p + 4], 4);
                if (!std::memcmp(&b[p], "DHOM", 4) && len >= 60 && p + 8 + 60 <= b.size()) {
                    float bb[6];
                    std::memcpy(bb, &b[p + 8 + 36], sizeof bb);
                    const float ex = std::max(bb[3] - bb[0], bb[4] - bb[1]);
                    if (std::isfinite(ex) && ex > 1.25f * W3D_OBJWMO_MAX_EXTENT) {
                        if (tooBig) *tooBig = true;
                        return false;
                    }
                    break;
                }
                p += 8 + (size_t)len;
            }
    }
    const WmoAsset& a = loadWmo(pack, data, path, o, st);
    if (!a.ok || a.groups.empty()) return false;
    for (const auto& g : a.groups) {
        W3dPlacement p{};
        p.modelId = g.modelId;
        p.pos[0] = g.center.x; p.pos[1] = g.center.y; p.pos[2] = g.center.z;
        p.scale = 1.0f;
        parts.push_back(p);
    }
    if (!o.noWmoDoodads && !a.sets.empty())
        for (const auto& d : a.sets[0]) {
            const uint32_t mid = modelFor(d.path);
            if (!mid) continue;
            W3dPlacement p{};
            p.modelId = mid;
            p.pos[0] = d.local[3][0]; p.pos[1] = d.local[3][1]; p.pos[2] = d.local[3][2];
            glm::mat4 M = d.local;
            p.scale = matrixToPlacement(&M[0][0], p.rot);
            if (d.indoorLight) lights.push_back(furnitureLight(d, parts.size()));
            parts.push_back(p);
        }
    coll.reserve(a.coll.size() * 3);
    float mn[2] = {1e30f, 1e30f}, mx[2] = {-1e30f, -1e30f};
    // Stage 2b: floor-only detail faces are excluded from object (OWMO) collision - it has no flag
    // channel, and unflagged they could act as walls/ceilings. Tile COLL carries them; object
    // buildings keep their pre-2b collision (known gap, same shape as the metadata gap).
    for (size_t i = 0; i + 2 < a.coll.size(); i += 3) {
        if (i / 3 < a.collSrcFlags.size() && (a.collSrcFlags[i / 3] & W3D_COLL_FLOOR_ONLY)) continue;
        for (size_t k = i; k < i + 3; ++k) {
            const glm::vec3& v = a.coll[k];
            coll.push_back(v.x); coll.push_back(v.y); coll.push_back(v.z);
            mn[0] = std::min(mn[0], v.x); mx[0] = std::max(mx[0], v.x);
            mn[1] = std::min(mn[1], v.y); mx[1] = std::max(mx[1], v.y);
        }
    }
    // 6.59c: what the client refuses (w3d_objwmo_valid, objcoll::build) is not written
    if (parts.size() > W3D_OBJWMO_MAX_PARTS || coll.size() / 9 > W3D_OBJWMO_MAX_COLL ||
        (!coll.empty() && (mx[0] - mn[0] > W3D_OBJWMO_MAX_EXTENT || mx[1] - mn[1] > W3D_OBJWMO_MAX_EXTENT))) {
        if (tooBig) *tooBig = true;
        parts.clear();
        coll.clear();
        lights.clear();
        return false;
    }
    return true;
}

// --audit-wmo: every WMO root of the game files, read the way the converter reads it (doodad membership, vertex colours, lamp
// references), with no conversion. Prints each root whose groups something could not use, then totals.
int auditWmos(const DataDir& data) {
    std::vector<std::string> names = data.listFiles(".wmo");
    std::vector<std::string> roots;
    for (const std::string& n : names) {   // group files end in _NNN.wmo
        const size_t dot = n.size() - 4;
        const bool group = dot >= 4 && n[dot - 4] == '_' && std::isdigit((unsigned char)n[dot - 3]) && std::isdigit((unsigned char)n[dot - 2]) && std::isdigit((unsigned char)n[dot - 1]);
        if (!group) roots.push_back(n);
    }
    std::printf("WMO audit: %zu .wmo names in the archives, %zu of them roots\n", names.size(), roots.size());
    if (roots.empty()) { std::printf("WMO audit: no (listfile) in these archives, nothing to scan\n"); return 1; }
    size_t repaired = 0, loaderBad = 0, rootsRead = 0, rootsBad = 0, groupsRead = 0, noFile = 0, memberBad = 0, colorsBad = 0, refsBad = 0, rootsNoGroups = 0;
    size_t dIndoor = 0, dExterior = 0, dMixed = 0, dUnref = 0, doodads = 0;
    for (const std::string& path : roots) {
        std::vector<uint8_t> bytes;
        if (!data.read(path, bytes)) continue;
        std::vector<RawWmoLight> rawLights;
        const bool lightsValid = rootLights(bytes, rawLights);
        wowee::pipeline::WMOModel w = wowee::pipeline::WMOLoader::load(bytes);
        if (w.nGroups == 0 || w.nGroups > 4096) { ++rootsNoGroups; continue; }   // not a readable root
        ++rootsRead;
        std::vector<uint8_t> membership(w.doodads.size(), 0);
        bool complete = true, bad = false;
        std::vector<char> grpColored(w.nGroups, 0);
        for (uint32_t gi = 0; gi < w.nGroups; ++gi) {
            bool parsed = false;
            const char* why = "group file not found in any archive";
            for (const std::string& gp : wowee::pipeline::wmoGroupCandidates(path, gi)) {
                std::vector<uint8_t> gb;
                if (!data.read(gp, gb)) continue;
                why = nullptr;
                ++groupsRead;
                if (repairCutGroup(gb)) ++repaired;
                parsed = addDoodadMembership(gb, membership, &why);
                std::vector<uint16_t> refs;
                const bool refsValid = lightsValid && groupLightRefs(gb, rawLights.size(), refs);
                if (!wowee::pipeline::WMOLoader::loadGroup(gb, w, gi)) {
                    ++loaderBad; bad = true;
                    std::printf("  AUDIT %s group %u: the geometry loader rejects this group (it would not be drawn); %s\n", path.c_str(), gi, describeGroupChunks(gb).c_str());
                }
                const size_t verts = gi < w.groups.size() ? w.groups[gi].vertices.size() : 0;
                const bool colorsOk = !(groupFlagsOf(gb) & 0x4) || !groupVertexColors(gb, verts).empty();
                grpColored[gi] = (groupFlagsOf(gb) & 0x4) != 0 && colorsOk;
                if (!parsed) {
                    ++memberBad; bad = true;
                    std::printf("  AUDIT %s group %u: doodad list unreadable (%s); %s\n", path.c_str(), gi, why ? why : "unknown", describeGroupChunks(gb).c_str());
                }
                if (!colorsOk) {
                    ++colorsBad; bad = true;
                    std::printf("  AUDIT %s group %u: flagged with vertex colours, none readable; %s\n", path.c_str(), gi, describeGroupChunks(gb).c_str());
                }
                if (lightsValid && !refsValid) {
                    ++refsBad; bad = true;
                    std::printf("  AUDIT %s group %u: lamp references unreadable (root has %zu lights); %s\n", path.c_str(), gi, rawLights.size(), describeGroupChunks(gb).c_str());
                }
                break;
            }
            if (!parsed && why && !std::strcmp(why, "group file not found in any archive")) {
                ++noFile; bad = true;
                std::printf("  AUDIT %s group %u: file not found in any archive\n", path.c_str(), gi);
            }
            complete &= parsed;
        }
        if (bad) ++rootsBad;
        if (w.doodads.size() >= 100) {   // the original data behind the lighting: the building's ambient, its walls' baked colours, its doodads' colours
            double wr = 0, wg = 0, wb = 0, dr = 0, dg = 0, db = 0, ir = 0, ig = 0, ib = 0;
            size_t wn = 0, in = 0;
            float dmin = 1e9f, dmax = -1e9f;
            for (uint32_t gi = 0; gi < w.nGroups && gi < w.groups.size(); ++gi) {
                if (!grpColored[gi]) continue;
                for (const auto& v : w.groups[gi].vertices) { wr += v.color.r; wg += v.color.g; wb += v.color.b; ++wn; }
            }
            for (size_t di = 0; di < w.doodads.size(); ++di) {
                const glm::vec4& c = w.doodads[di].color;
                dr += c.r; dg += c.g; db += c.b;
                const float m = (c.r + c.g + c.b) / 3.0f;
                dmin = std::min(dmin, m); dmax = std::max(dmax, m);
                if (membership[di] == 1) { ir += c.r; ig += c.g; ib += c.b; ++in; }
            }
            const double nd = (double)w.doodads.size();
            std::printf("  LIGHTDATA %s: MOHD ambient %.0f,%.0f,%.0f | walls (MOCV, %zu vertices) mean %.0f,%.0f,%.0f | doodad colours (MODD) mean %.0f,%.0f,%.0f, brightness min %.0f max %.0f | indoor-only doodads (%zu) mean %.0f,%.0f,%.0f\n",
                        path.c_str(), w.ambientColor.r * 255.0f, w.ambientColor.g * 255.0f, w.ambientColor.b * 255.0f, wn,
                        wn ? wr / wn * 255 : 0.0, wn ? wg / wn * 255 : 0.0, wn ? wb / wn * 255 : 0.0,
                        dr / nd * 255, dg / nd * 255, db / nd * 255, dmin * 255.0f, dmax * 255.0f,
                        in, in ? ir / in * 255 : 0.0, in ? ig / in * 255 : 0.0, in ? ib / in * 255 : 0.0);
        }
        size_t ci = 0, ce = 0, cm = 0, cu = 0;
        for (uint8_t mb : membership) { if (!mb) ++cu; else if (mb == 1 && complete) ++ci; else if (mb == 2) ++ce; else ++cm; }
        if (!membership.empty())
            std::printf("  DOODADS %s: %zu: %zu indoor-only, %zu exterior-only, %zu shared/undecided, %zu unreferenced%s\n",
                        path.c_str(), membership.size(), ci, ce, cm, cu, complete ? "" : " (a group was unreadable)");
        doodads += membership.size(); dIndoor += ci; dExterior += ce; dMixed += cm; dUnref += cu;
    }
    std::printf("WMO audit: %zu roots read (%zu without groups skipped), %zu with a problem group; %zu group files read\n", rootsRead, rootsNoGroups, rootsBad, groupsRead);
    std::printf("WMO audit: problems: %zu groups without a file, %zu doodad lists unreadable, %zu vertex-colour groups unreadable, %zu lamp-reference lists unreadable\n", noFile, memberBad, colorsBad, refsBad);
    std::printf("WMO audit: %zu group files padded (a few bytes short of their declared size), %zu groups the geometry loader rejects\n", repaired, loaderBad);
    std::printf("WMO audit: %zu doodads in all: %zu indoor-only, %zu exterior-only, %zu shared / undecided, %zu referenced by no group\n", doodads, dIndoor, dExterior, dMixed, dUnref);
    return 0;
}

// --audit-collision [substring]: reads every WMO root + group (geometry and raw MOPY/MOBR only: no
// textures, models or conversion) and reports the stage-2b inclusion split: regular floors/walls,
// walkable-slope faces baked floor-only, and steep faces still dropped.
int auditCollision(const DataDir& data, const std::string& filter) {
    std::vector<std::string> names = data.listFiles(".wmo");
    std::vector<std::string> roots;
    for (const std::string& n : names) {
        const size_t dot = n.size() - 4;
        const bool group = dot >= 4 && n[dot - 4] == '_' && std::isdigit((unsigned char)n[dot - 3]) && std::isdigit((unsigned char)n[dot - 2]) && std::isdigit((unsigned char)n[dot - 1]);
        if (!group && (filter.empty() || DataDir::normalize(n).find(DataDir::normalize(filter)) != std::string::npos))
            roots.push_back(n);
    }
    std::printf("collision audit: %zu .wmo names in the archives, %zu roots to scan%s%s\n", names.size(), roots.size(),
                filter.empty() ? "" : " matching ", filter.c_str());
    if (roots.empty()) { std::printf("collision audit: nothing to scan (no (listfile), or the filter matches no root)\n"); return 1; }
    CollAudit total;
    size_t rootsRead = 0, rootsBad = 0, groups = 0, groupsNoMobr = 0, detailOnlyGroups = 0,
           zeroBlockingGroups = 0, zeroKeptFloorGroups = 0, metaMismatchGroups = 0;
    std::vector<std::pair<size_t, std::string>> worst;   // floor-only faces, path
    for (const std::string& path : roots) {
        std::vector<uint8_t> bytes;
        if (!data.read(path, bytes)) continue;
        wowee::pipeline::WMOModel w = wowee::pipeline::WMOLoader::load(bytes);
        if (w.nGroups == 0 || w.nGroups > 4096) { ++rootsBad; continue; }
        ++rootsRead;
        CollAudit root;
        size_t rootZeroKept = 0, rootDetailOnly = 0;
        for (uint32_t gi = 0; gi < w.nGroups; ++gi) {
            GroupCollSource src;
            for (const std::string& gp : wowee::pipeline::wmoGroupCandidates(path, gi)) {
                std::vector<uint8_t> gb;
                if (!data.read(gp, gb)) continue;
                repairCutGroup(gb);
                src = groupCollSource(gb);
                wowee::pipeline::WMOLoader::loadGroup(gb, w, gi);
                break;
            }
            if (gi >= w.groups.size()) continue;
            bool metaOk = false;
            const CollAudit ga = auditGroupFaces(w.groups[gi], src, &metaOk);
            if (!ga.tris && w.groups[gi].indices.empty()) continue;
            ++groups;
            if (!src.hasMobr) ++groupsNoMobr;
            if (!metaOk && ga.tris) ++metaMismatchGroups;
            if (ga.tris && !ga.keptFloor && !ga.keptWall && ga.droppedFloor && ga.droppedFloorDetail == ga.droppedFloor)
                { ++detailOnlyGroups; ++rootDetailOnly; }
            if (ga.tris && !ga.keptFloor && !ga.keptWall) ++zeroBlockingGroups;
            if (ga.droppedFloor && !ga.keptFloor) { ++zeroKeptFloorGroups; ++rootZeroKept; }
            root.add(ga);
        }
        total.add(root);
        if (root.droppedFloor) worst.push_back({root.droppedFloor, path});
        if (rootZeroKept || rootDetailOnly)
            std::printf("  COLLISION %s: %zu walkable-slope faces baked floor-only (%zu detail-flagged), %zu regular floors, "
                        "%zu groups whose only floors are floor-only, %zu detail-only groups\n",
                        path.c_str(), root.droppedFloor, root.droppedFloorDetail, root.keptFloor,
                        rootZeroKept, rootDetailOnly);
    }
    std::sort(worst.begin(), worst.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    std::printf("collision audit: %zu roots read (%zu unreadable), %zu groups (%zu without MOBR, %zu raw-MOPY mismatches)\n",
                rootsRead, rootsBad, groups, groupsNoMobr, metaMismatchGroups);
    std::printf("collision audit: %zu faces: regular %zu floors + %zu walls; floor-only %zu walkable-slope (%zu detail-flagged, "
                "%zu material-0xFF); dropped %zu steep; %zu collision-only (material 0xFF) faces in all\n",
                total.tris, total.keptFloor, total.keptWall, total.droppedFloor, total.droppedFloorDetail,
                total.droppedFloorCollisionOnly, total.droppedWall, total.collisionOnly);
    if (total.keptFloor + total.droppedFloor)
        std::printf("collision audit: floor-only share of walkable-slope faces: %.2f%% (%zu of %zu)\n",
                    100.0 * double(total.droppedFloor) / double(total.keptFloor + total.droppedFloor),
                    total.droppedFloor, total.keptFloor + total.droppedFloor);
    std::printf("collision audit: BSP (MOBR) references %zu regular faces and %zu floor-only faces\n",
                total.bspKept, total.bspDroppedFloor);
    std::printf("collision audit: groups: %zu detail-only, %zu with no wall-collidable faces, %zu whose only floors are floor-only\n",
                detailOnlyGroups, zeroBlockingGroups, zeroKeptFloorGroups);
    // Which MOPY flag bytes the floor-only faces carry.
    std::vector<std::pair<size_t, int>> byFlags;
    for (int i = 0; i < 256; ++i) if (total.droppedFloorByFlags[i]) byFlags.push_back({total.droppedFloorByFlags[i], i});
    std::sort(byFlags.begin(), byFlags.end(), [](const auto& a, const auto& b) { return a.first > b.first; });
    if (!byFlags.empty()) {
        std::printf("collision audit: floor-only walkable-slope faces by MOPY flags:");
        for (size_t i = 0; i < byFlags.size() && i < 8; ++i)
            std::printf(" 0x%02x=%zu", byFlags[i].second, byFlags[i].first);
        std::printf("\n");
    }
    if (!worst.empty()) {
        std::printf("collision audit: most floor-only walkable-slope faces:\n");
        for (size_t i = 0; i < worst.size() && i < 25; ++i)
            std::printf("  %8zu  %s\n", worst[i].first, worst[i].second.c_str());
    }
    return 0;
}

}  // namespace w3d
