// all.cpp — w3dconv --all (stage 5.27): the interface, the sound and every map of Map.dbc in one run, with one shared
// asset pool. Map packs (map<ID>.w3dp) hold their tiles only; textures, models, buildings, creatures, players and
// items are written once into common.w3dp (+ common1.w3dp ... when the pool passes the FAT32 limit). The files share
// a buildId (PINF entries): the 3DS refuses a map pack whose pool is from another conversion.
#include "navmesh.h"
#include "w3d_collision_integrity.h"
#include "w3d_ground.h"
#include "w3d_pack_reader.hpp"
#include "conv.h"
#include "w3d_pack_reader.hpp"   // w3dFileSize64 (packs pass 2 GiB)

#include <functional>
#include <thread>
#include <algorithm>
#include <cctype>
#include <chrono>
#include <thread>
#include <cstdio>
#include <cstring>
#include <random>
#include <filesystem>
#include <set>

namespace w3d {

namespace {

// ADT tiles of a map: the WDT's MAIN table (flag 1 = the tile exists), checked against the files themselves.
std::vector<std::pair<int, int>> mapTiles(const DataDir& data, const std::string& dir) {
    std::vector<std::pair<int, int>> out;
    std::vector<uint8_t> wdt;
    std::vector<bool> cand(64 * 64, false);
    bool haveMain = false;
    if (data.read("World\\Maps\\" + dir + "\\" + dir + ".wdt", wdt)) {
        for (size_t p = 0; p + 8 <= wdt.size();) {
            uint32_t len;
            std::memcpy(&len, &wdt[p + 4], 4);
            if (len > wdt.size() - p - 8) break;
            if (!std::memcmp(&wdt[p], "NIAM", 4) && len >= 64 * 64 * 8) {
                haveMain = true;
                for (int i = 0; i < 64 * 64; ++i) {
                    uint32_t f;
                    std::memcpy(&f, &wdt[p + 8 + (size_t)i * 8], 4);
                    if (f & 1) { cand[i] = true; cand[(i % 64) * 64 + i / 64] = true; }   // either axis order: the files decide
                }
            }
            p += 8 + len;
        }
    }
    std::vector<uint8_t> tmp;
    for (int tx = 0; tx < 64; ++tx)
        for (int ty = 0; ty < 64; ++ty) {
            if (haveMain && !cand[ty * 64 + tx]) continue;
            char path[256];
            std::snprintf(path, sizeof path, "World\\Maps\\%s\\%s_%d_%d.adt", dir.c_str(), dir.c_str(), tx, ty);
            if (data.read(path, tmp)) out.push_back({tx, ty});
        }
    return out;
}

void resetMapState(ConvStats& st) {
    st.seenDoodadUid.clear();
    st.seenWmoUid.clear();
    st.collTris.clear();
    st.liquids.clear();
    st.farObjs.clear();   // (a dungeon's building is not a far object: nothing is left over for the next map)
    st.farShells.clear();
    st.localLights.clear();   // lighting phase 4: lights belong to one map's LLIT catalog
}

}  // namespace

// w3dconv --extras: what a pack made BEFORE ground effects / animated skies lacks, and nothing else - the grass and flower clumps of every
// ground tile (map<ID>x.w3dp, tiles only) and the sky models with their animation (commonx.w3dp), plus sky.txt. A minute or two, a few MB.
// The game lays these over the pack it already has (the entries of the old pack win; see PackIndex::open).
int convertExtras(const Options& oIn, const DataDir& data, const AllOptions& ao) {
    std::string folder = ao.folder.empty() ? std::string(".") : ao.folder;
    if (folder.back() != '/' && folder.back() != '\\') folder += '/';
    Options o = oIn;
    if (!exportSky(data, folder + "sky.txt", o.verbose)) return 4;
    PackWriter pool;
    W3dPackInfo pinfo{};
    pinfo.kind = W3D_PACK_POOL;
    pinfo.dataRevision = w3d_data_revision_for(o.gameVersion);
    pinfo.reserved[1] = o.gameVersion;
    pool.setInfo(pinfo);
    ConvStats st;
    DbcTable maps;
    if (!maps.load(data, "Map.dbc") || maps.fields < 2) { std::fputs("--extras: Map.dbc not found\n", stderr); return 2; }
    size_t files = 0, cells = 0;
    size_t planTotal = 0, planDone = 0;   // the progress bar of the GUI: "@progress done total" lines, one per tile
    for (uint32_t r = 0; r < maps.records; ++r) {
        const uint32_t id = maps.u32(r, 0);
        const std::string dir = maps.str(r, 1);
        if (dir.empty() || (!ao.maps.empty() && !ao.maps.count(id)) || (ao.maps.empty() && ao.skip.count(id)) || isDungeonMap(data, dir)) continue;
        planTotal += mapTiles(data, dir).size();
    }
    for (uint32_t r = 0; r < maps.records; ++r) {
        const uint32_t id = maps.u32(r, 0);
        const std::string dir = maps.str(r, 1);
        if (dir.empty()) continue;
        if (!ao.maps.empty() && !ao.maps.count(id)) continue;
        if (ao.maps.empty() && ao.skip.count(id)) continue;
        if (isDungeonMap(data, dir)) continue;
        const std::vector<std::pair<int, int>> tiles = mapTiles(data, dir);
        if (tiles.empty()) continue;
        PackWriter mp;
        mp.setPool(&pool);
        W3dPackInfo mi{};
        mi.kind = W3D_PACK_MAP;
        mi.mapId = id;
        mi.dataRevision = w3d_data_revision_for(o.gameVersion);
        mi.reserved[1] = o.gameVersion;
        mp.setInfo(mi);
        Options m = o;
        m.map = dir;
        const size_t before = st.grassCells;
        size_t k = 0;
        for (auto [tx, ty] : tiles) {
            m.tileX = tx;
            m.tileY = ty;
            ++k;
            std::printf("@progress %zu %zu\n", ++planDone, planTotal); std::fflush(stdout);
            progress(true, "extras: map %u %s, tile %zu/%zu", id, dir.c_str(), k, tiles.size());
            char adtPath[256];
            std::snprintf(adtPath, sizeof adtPath, "World\\Maps\\%s\\%s_%d_%d.adt", dir.c_str(), dir.c_str(), tx, ty);
            std::vector<uint8_t> bytes;
            if (data.read(adtPath, bytes)) emitGrass(m, data, bytes, mp, st);
        }
        if (st.grassCells == before) continue;
        const std::string file = folder + "map" + std::to_string(id) + "x.w3dp";
        if (!mp.write(file)) { std::fprintf(stderr, "cannot write %s\n", file.c_str()); return 3; }
        std::printf("  map %u (%s): %zu grass cells -> %s\n", id, dir.c_str(), st.grassCells - before, file.c_str());
        ++files;
        cells += st.grassCells - before;
    }
    Options so = o;
    convertSkyboxes(so, data, pool, st);
    if (!pool.write(folder + "commonx.w3dp")) { std::fprintf(stderr, "cannot write %scommonx.w3dp\n", folder.c_str()); return 3; }
    std::printf("extras: %zu map files with %zu grass cells, %zu models and %zu textures in commonx.w3dp, sky.txt\n", files, cells,
                pool.count(W3D_ENTRY_MODEL), pool.count(W3D_ENTRY_TEXTURE));
    return 0;
}

// w3dconv --update-grass: the small reconvert for revision 26 (Silverpine keeps bright Elwynn/Westfall detail
// models out; the filter now matches the DBC's abbreviated Elw*/Wes* names). Only Azeroth's grass changes, so
// only that map's GRAS entries are re-made, as a map<ID>u-grass.w3dp update overlay whose entries WIN over the map
// pack's - the --extras files (map<ID>x.w3dp) cannot do this job: extras only add what a pack lacks and lose
// ties, so a pack that already has grass would keep the old, unfiltered entries, and extras do not count
// toward the data revision either. The grass models and textures go into commonu-grass.w3dp, also an update
// overlay: it carries the revision claim for every map (a player entering Kalimdor first is not told to
// reconvert), and its entries win ties, so the GRAS model ids resolve even if a hash collision had salted
// one differently in the player's pool. The two halves are a pair in their own slots (never the creature
// update's slot): neither applies or credits revision 26 without the other. The overlays say the exact base
// revision they apply on top of (reserved[0] = 25, stamped revision 26 whatever the current revision is);
// any other base still gets the reconvert notice.
// (Both grass updates are made here; they differ in the revision step, the slot and the maps.)
struct GrassUpdate {
    const char* option;      // "update-grass"
    const char* slot;        // the files' suffix: map<ID>u-<slot>.w3dp + commonu-<slot>.w3dp
    uint32_t category, toRevision;
    bool azerothOnly;
};
static int convertGrassOverlays(const GrassUpdate& u, const Options& oIn, const DataDir& data, const AllOptions& ao, uint32_t fromRevision) {
    std::string folder = ao.folder.empty() ? std::string(".") : ao.folder;
    if (folder.back() != '/' && folder.back() != '\\') folder += '/';
    Options o = oIn;
    PackWriter pool;
    W3dPackInfo pinfo{};
    pinfo.kind = W3D_PACK_UPDATE;
    pinfo.part = u.category;
    pinfo.partCount = 2;
    pinfo.dataRevision = u.toRevision;
    pinfo.reserved[0] = fromRevision;
    pinfo.reserved[1] = o.gameVersion;
    pool.setInfo(pinfo);
    ConvStats st;
    DbcTable maps;
    if (!maps.load(data, "Map.dbc") || maps.fields < 2) { std::fprintf(stderr, "--%s: Map.dbc not found\n", u.option); return 2; }
    size_t files = 0, cells = 0;
    for (uint32_t r = 0; r < maps.records; ++r) {
        const uint32_t id = maps.u32(r, 0);
        const std::string dir = maps.str(r, 1);
        std::string lower = dir;
        for (char& c : lower) c = (char)std::tolower((unsigned char)c);
        if (u.azerothOnly && lower != "azeroth") continue;   // Silverpine is on Azeroth; every other map's grass is unchanged
        if (!u.azerothOnly && (ao.skip.count(id) || (!ao.maps.empty() && !ao.maps.count(id)))) continue;
        const std::vector<std::pair<int, int>> tiles = mapTiles(data, dir);
        if (tiles.empty()) continue;
        PackWriter mp;
        mp.setPool(&pool);
        W3dPackInfo mi{};
        mi.kind = W3D_PACK_UPDATE;
        mi.part = u.category;
        mi.partCount = 2;
        mi.mapId = id;
        mi.dataRevision = u.toRevision;
        mi.reserved[0] = fromRevision;
        mi.reserved[1] = o.gameVersion;
        mp.setInfo(mi);
        Options m = o;
        m.map = dir;
        const size_t before = st.grassCells;
        for (auto [tx, ty] : tiles) {
            m.tileX = tx;
            m.tileY = ty;
            char adtPath[256];
            std::snprintf(adtPath, sizeof adtPath, "World\\Maps\\%s\\%s_%d_%d.adt", dir.c_str(), dir.c_str(), tx, ty);
            std::vector<uint8_t> bytes;
            if (data.read(adtPath, bytes)) emitGrass(m, data, bytes, mp, st);
        }
        if (st.grassCells == before) continue;
        if (u.azerothOnly) pinfo.mapId = id;   // the common half names the map its pair half belongs to
        pool.setInfo(pinfo);
        const std::string file = folder + "map" + std::to_string(id) + "u-" + u.slot + ".w3dp";
        if (!mp.write(file)) { std::fprintf(stderr, "cannot write %s\n", file.c_str()); return 3; }
        std::printf("  map %u (%s): %zu grass cells -> %s\n", id, dir.c_str(), st.grassCells - before, file.c_str());
        ++files;
        cells += st.grassCells - before;
    }
    if (!files) { std::fprintf(stderr, "--%s: no grass was made (is this a full client?)\n", u.option); return 4; }
    const std::string common = std::string("commonu-") + u.slot + ".w3dp";
    if (!pool.write(folder + common)) { std::fprintf(stderr, "cannot write %s%s\n", folder.c_str(), common.c_str()); return 3; }
    std::printf("%s: %zu map overlay(s) with %zu grass cells, %zu models and %zu textures in %s; "
                "updates revision %u data to revision %u (copy ALL map*u-%s.w3dp files and %s next to common.w3dp)\n",
                u.option, files, cells, pool.count(W3D_ENTRY_MODEL), pool.count(W3D_ENTRY_TEXTURE), common.c_str(), fromRevision,
                (unsigned)u.toRevision, u.slot, common.c_str());
    return 0;
}
int convertUpdateGrass(const Options& o, const DataDir& data, const AllOptions& ao, uint32_t fromRevision) {
    return convertGrassOverlays({"update-grass", "grass", W3D_UPDATE_GRASS, W3D_UPDATE_GRASS_TO_REVISION, true}, o, data, ao, fromRevision);
}
// w3dconv --update-plants: the small reconvert for revision 27 (the right plant for every ground effect, see
// ground_effects.hpp). Every map's grass changes, so every map with grass gets its own half, in slots of their own:
// the revision 26 grass files stay and this set lies over them.
int convertUpdatePlants(const Options& o, const DataDir& data, const AllOptions& ao, uint32_t fromRevision) {
    return convertGrassOverlays({"update-plants", "plants", W3D_UPDATE_PLANTS, W3D_UPDATE_PLANTS_TO_REVISION, false}, o, data, ao, fromRevision);
}

// ---------------------------------------------------------------- the walking map (w3d_nav.h)
using TileRead = std::function<bool(uint32_t type, uint32_t id, std::vector<uint8_t>& out)>;

// Every tile's NAVM from the collision and ground of the tile and its neighbours, into 'out'. Returns the tiles made.
static size_t emitNav(const std::vector<uint32_t>& ids, const TileRead& read, uint32_t mapId, const char* name, PackWriter& out) {
    auto checked = [&](uint32_t type, uint32_t id, std::vector<uint8_t>& blob) {
        if (!read(type, id, blob)) return false;
        const bool ok = type == W3D_ENTRY_GROUND ? w3d_ground_valid(blob.data(), (uint32_t)blob.size())
                                                 : w3d_integrity::collision(blob.data(), blob.size(), id) == w3d_integrity::Error::None;
        if (!ok) blob.clear();
        return ok;
    };
    struct Tile { uint32_t id; float x, y; };
    std::map<std::pair<long, long>, Tile> grid;
    for (uint32_t id : ids) {
        std::vector<uint8_t> blob;
        float x = 0, y = 0;
        if (checked(W3D_ENTRY_GROUND, id, blob)) {
            const auto* h = reinterpret_cast<const W3dGroundHeader*>(blob.data());
            x = h->origin[0]; y = h->origin[1];
        } else if (checked(W3D_ENTRY_COLLISION, id, blob)) {
            const auto* h = reinterpret_cast<const W3dCollHeader*>(blob.data());
            x = h->origin[0]; y = h->origin[1];
        } else continue;
        grid[{std::lround(x / W3D_GROUND_TILE_SIZE), std::lround(y / W3D_GROUND_TILE_SIZE)}] = {id, x, y};
    }
    const unsigned threads = std::max(1u, std::thread::hardware_concurrency());
    size_t made = 0, k = 0;
    for (const auto& [at, tile] : grid) {
        progress(true, "walking map: map %u %s, tile %zu/%zu", mapId, name, ++k, grid.size());
        std::vector<std::vector<uint8_t>> blobs;
        std::vector<NavSource> around;
        blobs.reserve(18);
        for (long dy = -1; dy <= 1; ++dy)
            for (long dx = -1; dx <= 1; ++dx) {
                const auto it = grid.find({at.first + dx, at.second + dy});
                if (it == grid.end()) continue;
                NavSource src;
                std::vector<uint8_t> coll, ground;
                if (checked(W3D_ENTRY_COLLISION, it->second.id, coll)) { blobs.push_back(std::move(coll)); src.coll = blobs.back().data(); }
                if (checked(W3D_ENTRY_GROUND, it->second.id, ground)) { blobs.push_back(std::move(ground)); src.ground = blobs.back().data(); }
                around.push_back(src);
            }
        std::vector<uint8_t> nav = buildNavTile(around, tile.x, tile.y, mapId <= 1, threads);
        if (!nav.empty() && out.add(W3D_ENTRY_NAV, tile.id, std::move(nav))) ++made;
    }
    return made;
}

// w3dconv --update-nav: the small reconvert for revision 30. The walking map is made from the converted map packs
// themselves (their ground and collision), so it matches them exactly and needs no game client: one
// map<ID>u-nav.w3dp a map, laid over that map's pack.
int convertUpdateNav(const std::string& packs, const AllOptions& ao, uint32_t fromRevision) {
    std::string folder = ao.folder.empty() ? std::string(".") : ao.folder;
    if (folder.back() != '/' && folder.back() != '\\') folder += '/';
    std::string in = packs.empty() ? std::string(".") : packs;
    if (in.back() != '/' && in.back() != '\\') in += '/';
    size_t files = 0, tiles = 0;
    for (uint32_t id = 0; id < 1000; ++id) {
        if (ao.skip.count(id) || (!ao.maps.empty() && !ao.maps.count(id))) continue;
        const std::string path = in + "map" + std::to_string(id) + ".w3dp";
        if (!std::filesystem::exists(path)) continue;
        std::vector<W3dEntry> index;
        W3dPackInfo pi{};
        char err[256]{};
        if (!readPackIndex(path.c_str(), index, &pi, err, sizeof err)) { std::fprintf(stderr, "--update-nav: %s\n", err); return 2; }
        if (pi.kind != W3D_PACK_MAP || w3d_pack_game_version(&pi) != W3D_GAME_CLASSIC) continue;
        if (pi.dataRevision >= W3D_UPDATE_NAV_TO_REVISION) {
            std::printf("  map %u: already has its walking map, skipped\n", id);
            continue;
        }
        FILE* f = std::fopen(path.c_str(), "rb");
        if (!f) { std::fprintf(stderr, "--update-nav: cannot open %s\n", path.c_str()); return 2; }
        std::map<std::pair<uint32_t, uint32_t>, W3dEntry> entries;
        std::vector<uint32_t> ids;
        for (const W3dEntry& e : index) {
            if (e.type != W3D_ENTRY_GROUND && e.type != W3D_ENTRY_COLLISION) continue;
            if (!entries.count({W3D_ENTRY_GROUND, e.id}) && !entries.count({W3D_ENTRY_COLLISION, e.id})) ids.push_back(e.id);
            entries[{e.type, e.id}] = e;
        }
        PackWriter mp;
        W3dPackInfo mi{};
        mi.buildId = pi.buildId;
        mi.kind = W3D_PACK_UPDATE;
        mi.part = W3D_UPDATE_NAV;
        mi.partCount = 1;
        mi.mapId = id;
        mi.dataRevision = W3D_UPDATE_NAV_TO_REVISION;
        mi.reserved[0] = fromRevision;
        mi.reserved[1] = W3D_GAME_CLASSIC;
        mp.setInfo(mi);
        const std::string file = folder + "map" + std::to_string(id) + "u-nav.w3dp";
        if (!mp.setSpillPath(file + ".spill")) std::fprintf(stderr, "note: cannot create %s.spill\n", file.c_str());
        const size_t made = emitNav(ids, [&](uint32_t type, uint32_t tile, std::vector<uint8_t>& out) {
            const auto it = entries.find({type, tile});
            if (it == entries.end()) return false;
            out.resize(it->second.size);
            return w3dSeek64(f, it->second.offset) && std::fread(out.data(), 1, out.size(), f) == out.size();
        }, id, "", mp);
        std::fclose(f);
        if (!made) continue;
        if (!mp.write(file)) { std::fprintf(stderr, "cannot write %s\n", file.c_str()); return 3; }
        std::printf("  map %u: walking map of %zu tiles -> %s\n", id, made, file.c_str());
        ++files;
        tiles += made;
    }
    if (!files) { std::fprintf(stderr, "--update-nav: no converted map packs (map<ID>.w3dp) in %s\n", in.c_str()); return 4; }
    std::printf("update-nav: %zu file(s), %zu tiles; updates revision %u data to revision %u (copy ALL map*u-nav.w3dp files next to common.w3dp)\n",
                files, tiles, fromRevision, (unsigned)W3D_UPDATE_NAV_TO_REVISION);
    return 0;
}

// A small reconvert that is one file for every map: commonu-<slot>.w3dp, stamped with its category and its one revision step.
template <class Fill>
static int convertCommonOverlay(const char* slot, uint32_t category, uint32_t fromRevision, uint32_t toRevision, const Options& o,
                                const AllOptions& ao, Fill&& fill) {
    std::string folder = ao.folder.empty() ? std::string(".") : ao.folder;
    if (folder.back() != '/' && folder.back() != '\\') folder += '/';
    PackWriter pool;
    W3dPackInfo info{};
    info.kind = W3D_PACK_UPDATE;
    info.part = (uint16_t)category;
    info.partCount = 1;
    info.dataRevision = toRevision;
    info.reserved[0] = fromRevision;
    info.reserved[1] = o.gameVersion;
    pool.setInfo(info);
    if (!fill(pool)) return 4;
    const std::string name = std::string("commonu-") + slot + ".w3dp", file = folder + name;
    if (!pool.write(file)) { std::fprintf(stderr, "cannot write %s\n", file.c_str()); return 3; }
    std::printf("update-%s: %s updates revision %u data to revision %u (copy it next to common.w3dp)\n", slot, name.c_str(), fromRevision,
                toRevision);
    return 0;
}
// w3dconv --update-water: the small reconvert for revision 28 (the water's colours over the day and its opacities): one entry,
// the same for every map.
int convertUpdateWater(const Options& o, const DataDir& data, const AllOptions& ao, uint32_t fromRevision) {
    return convertCommonOverlay("water", W3D_UPDATE_WATER, fromRevision, W3D_UPDATE_WATER_TO_REVISION, o, ao,
                                [&](PackWriter& pool) { return convertWaterLight(o, data, pool); });
}
// w3dconv --update-spells: the small reconvert for revision 29 (#369, the effects of particles or glows alone): the whole spell
// effect table with its models and textures, as --all puts them into the pool.
int convertUpdateSpells(const Options& o, const DataDir& data, const AllOptions& ao, uint32_t fromRevision) {
    return convertCommonOverlay("spells", W3D_UPDATE_SPELLS, fromRevision, W3D_UPDATE_SPELLS_TO_REVISION, o, ao, [&](PackWriter& pool) {
        ConvStats st;
        return convertSpellEffects(o, data, pool, st);
    });
}

// w3dconv --update-creatures: the small reconvert for revision 24 (creature animation variation by frequency).
// Only the creature/character/transport/game-object models whose baked variation actually changed go into
// commonu-creatures.w3dp (its own slot, never the grass update's), an update overlay the client lays over
// the player's existing pool (its entries win; see W3D_PACK_UPDATE in w3d_format.h). Everything else in the
// pool is byte-identical to revision 23's, so a player on revision 23 updates in the time creatures take to
// convert, not the whole game. The overlay is stamped revision 24 from exactly revision 23, whatever the
// current revision has moved on to: it contains only the revision-24 change, so it must never credit a
// later revision. Any other base still gets the reconvert notice.
int convertUpdateCreatures(const Options& oIn, const DataDir& data, const AllOptions& ao, uint32_t fromRevision) {
    std::string folder = ao.folder.empty() ? std::string(".") : ao.folder;
    if (folder.back() != '/' && folder.back() != '\\') folder += '/';
    Options o = oIn;
    o.creatures = o.players = o.transports = true;   // the same creature set --all puts in the pool
    o.dungeons = false;
    PackWriter pool;
    if (!pool.setSpillPath(folder + "commonu-creatures.spill")) {
        std::fprintf(stderr, "cannot create %scommonu-creatures.spill\n", folder.c_str());
        return 3;
    }
    W3dPackInfo info{};
    info.kind = W3D_PACK_UPDATE;
    info.part = W3D_UPDATE_CREATURES;
    info.partCount = 1;
    info.dataRevision = W3D_UPDATE_CREATURES_TO_REVISION;
    info.reserved[0] = fromRevision;
    info.reserved[1] = o.gameVersion;
    pool.setInfo(info);
    ConvStats st;
    if (!convertCreatures(o, data, pool, st)) return 4;
    const std::string file = folder + "commonu-creatures.w3dp";
    if (!pool.writeOnly(file, W3D_ENTRY_CREATURE, st.variationChangedModels)) {
        std::fprintf(stderr, "cannot write %s\n", file.c_str());
        return 3;
    }
    std::printf("update-creatures: %zu of %zu creature models changed their baked animation variation; "
                "commonu-creatures.w3dp updates revision %u data to revision %u (copy it next to common.w3dp)\n",
                st.variationChangedModels.size(), st.creatureModelsOk, fromRevision,
                (unsigned)W3D_UPDATE_CREATURES_TO_REVISION);
    return 0;
}

namespace {

// ---- staging for --all (G04): the whole set is built in a sibling "<folder>.staging" and only
// moved over the output folder once every step succeeded and the packs check out. A failed,
// cancelled or interrupted reconversion therefore leaves the previous usable conversion intact
// (the staging folder is discarded, or left beside it after a hard kill for the next run to
// clear). The commit itself is one rename per file (packs last), so logs, lang/ and anything
// else the player keeps in the output folder are never touched. Building beside the old set
// needs room for both on disk while it runs.
namespace fs = std::filesystem;
const char* kStagingMarker = ".w3dconv-staging";

struct Staging {
    std::string out;    // the output folder, no trailing slash
    std::string stage;  // the staging folder beside it, no trailing slash
    bool keep = false;  // committed, or kept for manual recovery after a failed commit
    ~Staging() {
        if (!keep && !stage.empty()) {
            std::error_code ec;
            fs::remove_all(stage, ec);
        }
    }
};

bool prepareStaging(const std::string& folderIn, Staging& st) {
    std::string out = folderIn.empty() ? std::string(".") : folderIn;
    while (out.size() > 1 && (out.back() == '/' || out.back() == '\\')) out.pop_back();
    st.out = out;
    st.stage = out == "." ? std::string(".w3dconv-staging") : out + ".staging";
    std::error_code ec;
    if (fs::exists(st.stage, ec)) {
        // Only ever clear a staging folder of our own (an interrupted run's); anything else
        // with that name is the player's and must not be deleted.
        if (!fs::exists(fs::path(st.stage) / kStagingMarker, ec)) {
            std::fprintf(stderr, "%s already exists and is not a converter staging folder: move it away and run again\n",
                         st.stage.c_str());
            st.stage.clear();
            return false;
        }
        fs::remove_all(st.stage, ec);
        if (ec) {
            std::fprintf(stderr, "cannot clear the old staging folder %s\n", st.stage.c_str());
            return false;
        }
    }
    fs::create_directories(st.stage, ec);
    if (ec || !fs::is_directory(st.stage, ec)) {
        std::fprintf(stderr, "cannot create the staging folder %s\n", st.stage.c_str());
        return false;
    }
    if (!writeFileAtomic((fs::path(st.stage) / kStagingMarker).string(), "staging\n", 8)) return false;
    if (out != ".") fs::create_directories(out, ec);
    // exportTransports keeps explicit server-period overrides (and deck lines it cannot
    // recompute) from the transports.txt that is already there: seed the staging copy.
    const fs::path oldTransports = fs::path(out) / "transports.txt";
    if (fs::exists(oldTransports, ec)) {
        std::vector<uint8_t> bytes;
        if (!readFileFast(oldTransports.string(), bytes) ||
            !writeFileAtomic((fs::path(st.stage) / "transports.txt").string(), bytes.data(), bytes.size())) {
            std::fprintf(stderr, "cannot carry %s into the staging folder\n", oldTransports.string().c_str());
            return false;   // the guard discards the staging folder
        }
    }
    std::printf("== staging in %s: %s is only replaced once the whole conversion succeeds\n", st.stage.c_str(), out.c_str());
    return true;
}

bool isStalePackName(const std::string& name) {
    // map<ID>.w3dp / map<ID>u.w3dp / map<ID>u-<category>.w3dp / map<ID>x.w3dp /
    // common[N].w3dp / commonu.w3dp / commonu-<category>.w3dp / commonx.w3dp
    if (name.size() < 6 || name.compare(name.size() - 5, 5, ".w3dp") != 0) return false;
    const std::string stem = name.substr(0, name.size() - 5);
    auto digits = [](const std::string& v) {
        return !v.empty() && v.find_first_not_of("0123456789") == std::string::npos;
    };
    if (stem.rfind("map", 0) == 0) {
        std::string rest = stem.substr(3);
        const size_t dash = rest.find("u-");
        if (dash != std::string::npos) rest = rest.substr(0, dash);
        else if (!rest.empty() && (rest.back() == 'u' || rest.back() == 'x')) rest.pop_back();
        return digits(rest);
    }
    if (stem.rfind("common", 0) == 0) {
        const std::string rest = stem.substr(6);
        return rest.empty() || rest == "u" || rest == "x" || digits(rest) ||
               rest.rfind("u-", 0) == 0;
    }
    return false;
}

// 0 = committed, 1 = a rename failed (staging kept for manual recovery), 2 = stale cleanup failed.
int commitStaging(Staging& st, bool fullSet) {
    std::error_code ec;
    std::vector<fs::path> rels;
    for (fs::recursive_directory_iterator it(st.stage, ec), end; !ec && it != end; it.increment(ec)) {
        const auto& e = *it;
        if (!e.is_regular_file(ec)) continue;
        const fs::path rel = fs::relative(e.path(), st.stage, ec);
        const std::string name = rel.filename().string();
        if (name == kStagingMarker) continue;
        if (name.size() > 6 && name.compare(name.size() - 6, 6, ".spill") == 0) continue;
        if (name.size() > 7 && name.compare(name.size() - 7, 7, ".w3dtmp") == 0) continue;
        rels.push_back(rel);
    }
    if (ec) {
        std::fprintf(stderr, "cannot list the staging folder %s\n", st.stage.c_str());
        return 1;
    }
    auto rank = [](const fs::path& rel) {
        const std::string name = rel.filename().string();
        if (name.rfind("common", 0) == 0 && name.size() > 5 && name.compare(name.size() - 5, 5, ".w3dp") == 0) return 2;
        if (name.size() > 5 && name.compare(name.size() - 5, 5, ".w3dp") == 0) return 1;
        return 0;
    };
    std::stable_sort(rels.begin(), rels.end(), [&](const fs::path& a, const fs::path& b) { return rank(a) < rank(b); });
    std::set<std::string> committedTop;
    for (const fs::path& rel : rels) {
        const fs::path dest = fs::path(st.out) / rel;
        if (dest.has_parent_path()) fs::create_directories(dest.parent_path(), ec);
        if (!renameOverFile((fs::path(st.stage) / rel).string(), dest.string())) {
            std::fprintf(stderr, "cannot move %s into place (is it open in another program?)\n", dest.string().c_str());
            return 1;
        }
        committedTop.insert(rel.begin()->string());
    }
    if (fullSet) {
        // Packs and update overlays/extras of the previous set that this conversion did not
        // remake are stale over it (mixed buildIds, overlays winning over fresh entries).
        for (fs::directory_iterator it(st.out, ec), end; !ec && it != end; it.increment(ec)) {
            const auto& e = *it;
            const std::string name = e.path().filename().string();
            if (!isStalePackName(name) || committedTop.count(name)) continue;
            if (!fs::remove(e.path(), ec)) {
                std::fprintf(stderr, "cannot remove the stale pack %s: delete it by hand\n", e.path().string().c_str());
                return 2;
            }
        }
        if (ec) return 2;
    }
    fs::remove_all(st.stage, ec);
    st.keep = true;   // nothing left to discard
    return 0;
}

}  // namespace

int convertAll(const Options& oIn, const DataDir& data, const AllOptions& ao, UiOptions uo, SoundOptions so) {
    auto t0 = std::chrono::steady_clock::now();
    Staging staging;   // declared first: discarded last, after the pool's spill file is closed
    if (!prepareStaging(ao.folder, staging)) return 3;
    const std::string folder = staging.stage + "/";        // everything is built here...
    const std::string outFolder = staging.out + "/";       // ...and only moved here on success
    Options o = oIn;
    o.creatures = o.players = o.transports = true;
    o.dungeons = false;
    int problems = 0;
    std::vector<std::string> problemList;   // what each problem was, printed again at the very end (the log's last lines)
    std::vector<std::string> warnings;      // client data that is absent or unreadable: the rest still ships
    auto problem = [&](const std::string& what) { ++problems; problemList.push_back(what); };

    // ---- 1. interface pack and the text files
    if (ao.ui) {
        std::printf("== interface (ui.w3dp) and texts\n");
        uo.out = folder + "ui.w3dp";
        uo.gameVersion = o.gameVersion;
        if (!convertUi(uo, data, o.verbose)) problem("convertUi");
    }
    {
        // Every export gates the run: a missing table or an unwritable file is a problem, never
        // a "successful" set with a stale or absent table left in the folder.
        if (!exportSpellNames(data, folder + "spells.txt", o.verbose)) problem("exportSpellNames");
        if (!exportEnchants(data, folder + "spells.txt", o.verbose)) problem("exportEnchants");
        if (!exportRandProps(data, folder + "spells.txt", o.verbose)) problem("exportRandProps");
        if (!exportSpellDescriptions(data, folder + "spelldesc.bin", o.verbose)) problem("exportSpellDescriptions");
        if (!exportFactions(data, folder + "factions.txt", o.verbose)) problem("exportFactions");
        if (!exportTalents(data, folder + "talents.txt", o.verbose)) problem("exportTalents");
        if (!exportSkills(data, folder + "skills.txt", o.verbose)) problem("exportSkills");
        if (!exportRecipes(data, folder + "recipes.txt", o.verbose)) problem("exportRecipes");
        if (!exportTaxi(data, folder + "taxi.txt", o.verbose)) problem("exportTaxi");
        if (!exportLocks(data, folder + "locks.txt", o.verbose)) problem("exportLocks");
        if (!exportSpellIndex(data, folder + "spellidx.txt", o.verbose)) problem("exportSpellIndex");
        if (!exportAreaTriggers(data, folder + "areatriggers.txt", o.verbose)) problem("exportAreaTriggers");
        if (!exportSafeLocs(data, folder + "safelocs.txt", o.verbose)) problem("exportSafeLocs");
        if (!exportEmotes(data, folder + "emotes.txt", o.verbose)) problem("exportEmotes");
        if (!exportSky(data, folder + "sky.txt", o.verbose)) problem("exportSky");
        if (!exportGlueTexts(data, folder + "glue.txt", o.verbose)) problem("exportGlueTexts");
        if (!exportGlobalStrings(data, folder + "globalstrings.txt", o.verbose)) problem("exportGlobalStrings");
    }
    // ---- 2. sound
    if (ao.sound) {
        std::printf("== sound\n");
        so.outDir = folder + "sound";
        if (!convertSound(so, data, o.verbose)) problem("convertSound");
    }

    // ---- 3. the maps, their assets into the pool
    PackWriter pool;
    if (!pool.setSpillPath(folder + "common.spill")) {
        std::fprintf(stderr, "cannot create %scommon.spill\n", folder.c_str());
        return 3;
    }
    std::random_device rd;
    const uint32_t buildId = ((uint32_t)rd() ^ (uint32_t)std::chrono::system_clock::now().time_since_epoch().count()) | 1u;
    W3dPackInfo pinfo{};
    pinfo.buildId = buildId;
    pinfo.dataRevision = w3d_data_revision_for(o.gameVersion);
    pinfo.kind = W3D_PACK_POOL;
    pinfo.reserved[1] = o.gameVersion;
    pool.setInfo(pinfo);
    ConvStats st;
    struct Done { uint32_t id; std::string dir, file; size_t tiles; uint64_t bytes; };
    std::vector<Done> done;
    std::vector<std::pair<uint32_t, std::string>> failedMaps;   // expected but not shipped: a problem, never silent
    DbcTable maps;
    if (!maps.load(data, "Map.dbc") || maps.fields < 2) {
        std::fputs("--all: Map.dbc not found\n", stderr);
        return 2;
    }
    std::vector<std::pair<uint32_t, std::string>> list;
    for (uint32_t r = 0; r < maps.records; ++r) {
        const uint32_t id = maps.u32(r, 0);
        std::string dir = maps.str(r, 1);
        if (dir.empty()) continue;
        if (!ao.maps.empty() && !ao.maps.count(id)) continue;
        if (ao.maps.empty() && ao.skip.count(id)) {
            std::printf("  map %u (%s): skipped (test / development map; --maps lists the maps to take)\n", id, dir.c_str());
            continue;
        }
        list.push_back({id, dir});
    }
    std::stable_sort(list.begin(), list.end(), [](const auto& a, const auto& b) {   // the continents first
        auto rank = [](uint32_t id) { return id == 0 ? 0 : id == 1 ? 1 : 2; };
        return rank(a.first) != rank(b.first) ? rank(a.first) < rank(b.first) : a.first < b.first;
    });
    size_t tilesLost = 0;
    size_t planTotal = 0, planDone = 0;   // the progress bar of the GUI: "@progress done total", one line per tile (an instance counts as one)
    for (const auto& [id, dir] : list) planTotal += isDungeonMap(data, dir) ? 1 : std::max<size_t>(1, mapTiles(data, dir).size());
    for (const auto& [id, dir] : list) {
        trace("map %u (%s)", id, dir.c_str());
        Options m = o;
        m.map = dir;
        m.tileX0 = m.tileY0 = 0;
        m.tileX1 = m.tileY1 = 63;
        resetMapState(st);
        PackWriter mp;
        mp.setPool(&pool);
        const std::string file = folder + "map" + std::to_string(id) + ".w3dp";
        if (!mp.setSpillPath(file + ".spill")) std::fprintf(stderr, "note: cannot create %s.spill\n", file.c_str());
        W3dPackInfo mi{};
        mi.buildId = buildId;
        mi.dataRevision = w3d_data_revision_for(o.gameVersion);
        mi.kind = W3D_PACK_MAP;
        mi.mapId = id;
        mi.reserved[1] = o.gameVersion;
        mp.setInfo(mi);
        const size_t tilesBefore = st.tiles;
        const auto mapStart = std::chrono::steady_clock::now();
        if (isDungeonMap(data, dir)) {
            std::printf("== map %u (%s): an instance (one building)\n", id, dir.c_str());
            std::printf("@progress %zu %zu\n", ++planDone, planTotal); std::fflush(stdout);
            if (!convertDungeon(m, data, mp, st)) {
                std::printf("  map %u (%s): FAILED to convert, not shipped\n", id, dir.c_str());
                failedMaps.push_back({id, dir}); problem("map " + std::to_string(id) + " (" + dir + "): its instance building did not convert"); continue;
            }
        } else {
            std::vector<std::pair<int, int>> tiles = mapTiles(data, dir);
            if (tiles.empty()) {
                // 35 (the Vault) and 44 (unused Monastery) are known-empty in 1.12: a warning, not a failure.
                // Any other expected map with no tiles means missing client files: fail loudly.
                const bool knownEmpty = id == 35 || id == 44;
                std::printf("  map %u (%s): no tiles in this client, %s\n", id, dir.c_str(),
                            knownEmpty ? "skipped (known empty)" : "FAILED, not shipped");
                if (!knownEmpty) {   // this client has no files for the map (a trimmed or modified client): the rest still ships
                    failedMaps.push_back({id, dir});
                    warnings.push_back("map " + std::to_string(id) + " (" + dir + "): no map files in this client");
                }
                continue;
            }
            std::printf("== map %u (%s): %zu tiles\n", id, dir.c_str(), tiles.size());
            size_t k = 0;
            for (auto [tx, ty] : tiles) {
                m.tileX = tx;
                m.tileY = ty;
                ++k;
                std::printf("@progress %zu %zu\n", ++planDone, planTotal); std::fflush(stdout);
                progress(true, "map %u %s: tile %zu/%zu (%d_%d), %zu models, %zu buildings, %zu textures so far", id, dir.c_str(), k,
                         tiles.size(), tx, ty, st.modelsOk, st.wmoOk, st.texturesOk);
                if (!convertTile(m, data, mp, st)) problem("convertTile");
            }
        }
        trace("map %u (%s): collision", id, dir.c_str());
        emitCollision(m, mp, st);
        if (o.gameVersion == W3D_GAME_CLASSIC) {
            trace("map %u (%s): walking map", id, dir.c_str());
            std::vector<uint32_t> ids = mp.ids(W3D_ENTRY_COLLISION);
            for (uint32_t t : mp.ids(W3D_ENTRY_GROUND))
                if (std::find(ids.begin(), ids.end(), t) == ids.end()) ids.push_back(t);
            const size_t made = emitNav(ids, [&](uint32_t type, uint32_t tile, std::vector<uint8_t>& out) { return mp.get(type, tile, out); },
                                        id, dir.c_str(), mp);
            std::printf("  map %u (%s): walking map of %zu tiles\n", id, dir.c_str(), made);
        }
        trace("map %u (%s): liquids", id, dir.c_str());
        emitLiquids(m, &data, mp, st);
        trace("map %u (%s): far ground", id, dir.c_str());
        emitFarLod(m, &data, mp, st);
        emitFarObjects(m, mp, st);
        emitLocalLights(mp, st);   // lighting phase 4 (was missing from --all: packs had no LLIT)
        trace("map %u (%s): writing", id, dir.c_str());
        if (st.tiles == tilesBefore) {
            std::printf("  map %u (%s): nothing converted, FAILED, not shipped\n", id, dir.c_str());
            failedMaps.push_back({id, dir}); problem("map " + std::to_string(id) + " (" + dir + "): nothing converted");
            continue;
        }
        if (!mp.write(file)) {
            std::fprintf(stderr, "cannot write %s\n", file.c_str());
            failedMaps.push_back({id, dir}); problem("cannot write " + file);
            continue;
        }
        FILE* f = std::fopen(file.c_str(), "rb");
        uint64_t sz = 0;
        if (f) { w3dFileSize64(f, sz); std::fclose(f); }
        done.push_back({id, dir, file, st.tiles - tilesBefore, sz});
        std::printf("  map %u (%s) took %.0f s\n", id, dir.c_str(),
                    std::chrono::duration<double>(std::chrono::steady_clock::now() - mapStart).count());
        progressDone("map %u (%s): %zu tiles, %.1f MB; pool so far %.1f MB", id, dir.c_str(), st.tiles - tilesBefore,
                     sz / 1048576.0, pool.storedBytes() / 1048576.0);
    }
    if (done.empty()) {
        std::fputs("--all: no map converted\n", stderr);
        return 2;
    }

    // ---- 4. creatures, players and their items, ships, game objects: once, into the pool
    std::printf("== creatures, players, items, ships, game objects\n");
    trace("creatures, players, items, ships, game objects");
    resetMapState(st);
    if (!convertCreatures(o, data, pool, st)) problem("convertCreatures");
    convertGlueScenes(o, data, pool, st);   // stage 5.29: login / character screen scenes (plain backgrounds if absent)
    if (o.spellFx && !convertSpellEffects(o, data, pool, st)) problem("convertSpellEffects");   // stage 5.33: what spells look like
    convertSkyboxes(o, data, pool, st);   // 6.61: the zones' sky models
    if (!convertWaterLight(o, data, pool)) problem("convertWaterLight");
    if (!exportTransports(data, folder + "transports.txt", o.verbose)) problem("exportTransports");

    // ---- 5. the pool
    trace("writing the pool");
    progress(true, "writing the pool (%.1f MB) ...", pool.storedBytes() / 1048576.0);
    const int parts = pool.writeParts(folder + "common.w3dp", ao.partBytes);
    if (!parts) {
        std::fprintf(stderr, "cannot write the pool %scommon.w3dp\n", folder.c_str());
        return 3;
    }
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    uint64_t mapBytes = 0;
    for (const Done& d : done) mapBytes += d.bytes;
    progressDone("all: %zu maps, pool %.1f MB in %d part(s), maps %.1f MB, in %d min %02d s", done.size(), pool.storedBytes() / 1048576.0,
                 parts, mapBytes / 1048576.0, (int)secs / 60, (int)secs % 60);
    std::printf("all: build %08x, %zu of %zu expected maps shipped\n", buildId, done.size(), list.size());
    for (const auto& [fid, fdir] : failedMaps)
        std::printf("  MISSING map %u (%s): not shipped, the game will refuse that door\n", fid, fdir.c_str());
    {   // 5.35h: where the time went (texture encoding runs on a pool of threads: its CPU seconds overlap the rest)
        const TexTiming& tt = textureTiming();
        std::printf("  timing: %.0f s total; game textures %zu: read+decode %.0f s, encode %.0f s of CPU (on %u threads); creature models %.0f s\n",
                    secs, tt.count, tt.readDecodeSec, tt.encodeSec, std::thread::hardware_concurrency(), st.creatureSec);
    }
    for (const Done& d : done)
        std::printf("  map%-4u %-24s %5zu tiles %9.1f MB\n", d.id, d.dir.c_str(), d.tiles, d.bytes / 1048576.0);
    std::printf("  pool: %zu textures, %zu models, %zu creature models, %zu displays; %.1f MB; %zu name collisions resolved\n",
                pool.count(W3D_ENTRY_TEXTURE), pool.count(W3D_ENTRY_MODEL), pool.count(W3D_ENTRY_CREATURE),
                pool.count(W3D_ENTRY_DISPLAY), pool.storedBytes() / 1048576.0, pool.keyCollisions());
    std::printf("  ground shadows: %zu chunks with the ADT's baked shadows (MCSH) in their light (--ground-shadows %.2f)\n", st.groundShadowChunks,
                (double)oIn.groundShadows);   // WoWVita
    std::printf("  draw error (6.19b): %zu models kept more triangles than their budget to stay on their collision\n", g_errorBoundModels);
    std::printf("  posed doodads (6.45): %zu models with a skeleton stand in their Stand pose (roosts' gryphons / wind riders)\n", st.doodadsPosed);
    std::printf("  flying doodads (#23): %zu models whose parts fly about (birds circling) are animated\n", st.doodadsFlying);
    std::printf("  M2 key ranges (6.43): %zu bone tracks of 1.12 models read again (held poses / closing keys WoWee dropped)\n",
                (size_t)g_m2TracksFixed);
    std::printf("  model LODs (6.12): %zu submeshes, level 1 for %zu (%zu of %zu tris), level 2 for %zu (%zu tris), %zu levels refused (a part would vanish)\n", (size_t)g_lodStats.subs,
                (size_t)g_lodStats.lod1, (size_t)g_lodStats.tris1, (size_t)g_lodStats.tris0, (size_t)g_lodStats.lod2, (size_t)g_lodStats.tris2, (size_t)g_lodStats.rejected);
    std::printf("  wall error (6.47): %.2f yd; building LOD errors %.2f / %.2f yd, borders %s\n", oIn.drawWallError, oIn.wmoLodError[0],
                oIn.wmoLodError[1], oIn.wmoLodLockBorder ? "locked" : "free (6.47b)");
    std::printf("  WMO doodad lighting (3.xx audit): %zu WMO roots, %zu with an unreadable group (no doodad of them can be indoor); doodads by their groups: %zu indoor-only (authored indoor light), %zu exterior-only, %zu shared / ambiguous / undecided, %zu referenced by no group\n",
                st.mdRoots, st.mdRootsIncomplete, st.mdIndoor, st.mdExterior, st.mdMixed, st.mdUnreferenced);
    std::printf("  WMO group readers: %zu group files read; %zu groups without a file, %zu flagged vertex colours unread, %zu lamp-reference lists unread\n",
                st.mdGroups, st.mdGroupsNoFile, st.mdColorsLost, st.mdRefsLost);
    std::printf("  WMO group readers: %zu group files padded to their declared size, %zu groups rejected by the geometry loader\n", st.mdGroupsRepaired, st.mdLoaderRejected);
    std::printf("  big WMO groups (6.48): %zu outside groups cut into %zu pieces of about %.0f yd\n", st.wmoGroupsCut, st.wmoChunks, oIn.wmoChunk);
    printSimplifyReport();
    printHeavyGroups(20);
    std::printf("== checking the packs\n");
    for (const Done& d : done) {
        progress(true, "checking %s ...", d.file.c_str());
        if (printPackInfo(d.file) != 0) problem("pack check failed: " + d.file);
    }   // checks their references into the pool too, still in the staging folder
    auto printWarnings = [&] {
        if (warnings.empty() && !tilesLost) return;
        std::printf("  WARNING: this client lacks some data, so the following is LEFT OUT of the conversion (everything else was converted):\n");
        for (const std::string& w : warnings) std::printf("  WARNING: %s\n", w.c_str());
        if (tilesLost > 20) std::printf("  WARNING: and %zu more unreadable tiles (%zu in all)\n", tilesLost - 20, tilesLost);
        std::printf("  WARNING: use an unmodified 1.12.1 client Data folder to get those maps; the game refuses to enter a map it has no pack for\n");
    };
    printWarnings();
    if (problems) {
        std::printf("  NOT done: %d problem(s) above; the previous conversion in %s was left untouched and the staging folder was discarded\n",
                    problems, staging.out.c_str());
        for (const std::string& w : problemList) std::printf("  PROBLEM: %s\n", w.c_str());
        for (const std::string& w : warnings) std::printf("  (also: %s)\n", w.c_str());
        std::printf("  Send this log (the log_all.txt in the output folder) with a bug report; the PROBLEM lines above say what stopped it.\n");
        return 4;
    }
    const int committed = commitStaging(staging, ao.maps.empty());
    if (committed == 1) {
        staging.keep = true;
        std::fprintf(stderr, "the conversion itself succeeded but could not be moved into %s: it is kept in %s - copy its contents over by hand\n",
                     staging.out.c_str(), staging.stage.c_str());
        return 3;
    }
    if (committed != 0) return 3;
    {   // The output folder is named for the game version: one drop-in folder per version.
        const char* versionFolder = oIn.gameVersion == W3D_GAME_WRATH ? "wrath" : "classic";
        std::string base = outFolder;
        while (!base.empty() && (base.back() == '/' || base.back() == '\\')) base.pop_back();
        const size_t slash = base.find_last_of("/\\");
        if (slash != std::string::npos) base = base.substr(slash + 1);
        if (base == versionFolder)
            std::printf("  done: copy the %s folder itself into ux0:data/wowvita/ on the Vita (one folder per game version; map0.w3dp is the Eastern Kingdoms, map1.w3dp Kalimdor)\n",
                        outFolder.c_str());
        else
            std::printf("  done: copy everything in %s into ux0:data/wowvita/%s/ on the Vita (map0.w3dp is the Eastern Kingdoms, map1.w3dp Kalimdor)\n",
                        outFolder.c_str(), versionFolder);
    }
    printWarnings();   // last lines of the log
    if (!ao.maps.empty())
        std::printf("  note: a partial --maps conversion: delete stale commonu*.w3dp or map*u*.w3dp update overlays next to the packs, they are stale over a reconvert\n");
    else
        std::printf("  note: stale commonu*.w3dp / map*u*.w3dp update overlays in %s were removed; delete them on the Vita too after copying\n",
                    staging.out.c_str());
    return 0;
}

}  // namespace w3d
