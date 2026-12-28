// all.cpp — w3dconv --all (stage 5.27): the interface, the sound and every map of Map.dbc in one run, with one shared
// asset pool. Map packs (map<ID>.w3dp) hold their tiles only; textures, models, buildings, creatures, players and
// items are written once into common.w3dp (+ common1.w3dp ... when the pool passes the FAT32 limit). The files share
// a buildId (PINF entries): the 3DS refuses a map pack whose pool is from another conversion.
#include "conv.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <thread>
#include <cstdio>
#include <cstring>
#include <random>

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
    exportSky(data, folder + "sky.txt", o.verbose);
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
int convertUpdateGrass(const Options& oIn, const DataDir& data, const AllOptions& ao, uint32_t fromRevision) {
    std::string folder = ao.folder.empty() ? std::string(".") : ao.folder;
    if (folder.back() != '/' && folder.back() != '\\') folder += '/';
    Options o = oIn;
    PackWriter pool;
    W3dPackInfo pinfo{};
    pinfo.kind = W3D_PACK_UPDATE;
    pinfo.part = W3D_UPDATE_GRASS;
    pinfo.partCount = 2;
    pinfo.dataRevision = W3D_UPDATE_GRASS_TO_REVISION;
    pinfo.reserved[0] = fromRevision;
    pinfo.reserved[1] = o.gameVersion;
    pool.setInfo(pinfo);
    ConvStats st;
    DbcTable maps;
    if (!maps.load(data, "Map.dbc") || maps.fields < 2) { std::fputs("--update-grass: Map.dbc not found\n", stderr); return 2; }
    size_t files = 0, cells = 0;
    for (uint32_t r = 0; r < maps.records; ++r) {
        const uint32_t id = maps.u32(r, 0);
        const std::string dir = maps.str(r, 1);
        std::string lower = dir;
        for (char& c : lower) c = (char)std::tolower((unsigned char)c);
        if (lower != "azeroth") continue;   // Silverpine is on Azeroth; every other map's grass is unchanged
        const std::vector<std::pair<int, int>> tiles = mapTiles(data, dir);
        if (tiles.empty()) continue;
        PackWriter mp;
        mp.setPool(&pool);
        W3dPackInfo mi{};
        mi.kind = W3D_PACK_UPDATE;
        mi.part = W3D_UPDATE_GRASS;
        mi.partCount = 2;
        mi.mapId = id;
        mi.dataRevision = W3D_UPDATE_GRASS_TO_REVISION;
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
        pinfo.mapId = id;   // the common half names the map its pair half belongs to
        pool.setInfo(pinfo);
        const std::string file = folder + "map" + std::to_string(id) + "u-grass.w3dp";
        if (!mp.write(file)) { std::fprintf(stderr, "cannot write %s\n", file.c_str()); return 3; }
        std::printf("  map %u (%s): %zu grass cells -> %s\n", id, dir.c_str(), st.grassCells - before, file.c_str());
        ++files;
        cells += st.grassCells - before;
    }
    if (!files) { std::fputs("--update-grass: no Azeroth grass was made (is this a full client?)\n", stderr); return 4; }
    if (!pool.write(folder + "commonu-grass.w3dp")) { std::fprintf(stderr, "cannot write %scommonu-grass.w3dp\n", folder.c_str()); return 3; }
    std::printf("update-grass: %zu map overlay(s) with %zu grass cells, %zu models and %zu textures in commonu-grass.w3dp; "
                "updates revision %u data to revision %u (copy BOTH map*u-grass.w3dp and commonu-grass.w3dp next to common.w3dp)\n",
                files, cells, pool.count(W3D_ENTRY_MODEL), pool.count(W3D_ENTRY_TEXTURE), fromRevision,
                (unsigned)W3D_UPDATE_GRASS_TO_REVISION);
    return 0;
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

int convertAll(const Options& oIn, const DataDir& data, const AllOptions& ao, UiOptions uo, SoundOptions so) {
    auto t0 = std::chrono::steady_clock::now();
    std::string folder = ao.folder.empty() ? std::string(".") : ao.folder;
    if (folder.back() != '/' && folder.back() != '\\') folder += '/';
    Options o = oIn;
    o.creatures = o.players = o.transports = true;
    o.dungeons = false;
    int problems = 0;

    // ---- 1. interface pack and the text files
    if (ao.ui) {
        std::printf("== interface (ui.w3dp) and texts\n");
        uo.out = folder + "ui.w3dp";
        uo.gameVersion = o.gameVersion;
        if (!convertUi(uo, data, o.verbose)) ++problems;
    }
    {
        if (!exportSpellNames(data, folder + "spells.txt", o.verbose)) ++problems;
        exportEnchants(data, folder + "spells.txt", o.verbose);
        exportRandProps(data, folder + "spells.txt", o.verbose);
        exportSpellDescriptions(data, folder + "spelldesc.bin", o.verbose);
        if (!exportFactions(data, folder + "factions.txt", o.verbose)) ++problems;
        exportTalents(data, folder + "talents.txt", o.verbose);
        exportSkills(data, folder + "skills.txt", o.verbose);
        exportRecipes(data, folder + "recipes.txt", o.verbose);
        exportTaxi(data, folder + "taxi.txt", o.verbose);
        exportLocks(data, folder + "locks.txt", o.verbose);
        exportSpellIndex(data, folder + "spellidx.txt", o.verbose);
        exportAreaTriggers(data, folder + "areatriggers.txt", o.verbose);
        exportSafeLocs(data, folder + "safelocs.txt", o.verbose);
        exportEmotes(data, folder + "emotes.txt", o.verbose);
        if (!exportSky(data, folder + "sky.txt", o.verbose)) ++problems;
        if (!exportGlueTexts(data, folder + "glue.txt", o.verbose)) ++problems;
        if (!exportGlobalStrings(data, folder + "globalstrings.txt", o.verbose)) ++problems;
    }
    // ---- 2. sound
    if (ao.sound) {
        std::printf("== sound\n");
        so.outDir = folder + "sound";
        if (!convertSound(so, data, o.verbose)) ++problems;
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
                failedMaps.push_back({id, dir}); ++problems; continue;
            }
        } else {
            std::vector<std::pair<int, int>> tiles = mapTiles(data, dir);
            if (tiles.empty()) {
                // 35 (the Vault) and 44 (unused Monastery) are known-empty in 1.12: a warning, not a failure.
                // Any other expected map with no tiles means missing client files: fail loudly.
                const bool knownEmpty = id == 35 || id == 44;
                std::printf("  map %u (%s): no tiles in this client, %s\n", id, dir.c_str(),
                            knownEmpty ? "skipped (known empty)" : "FAILED, not shipped");
                if (!knownEmpty) { failedMaps.push_back({id, dir}); ++problems; }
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
                if (!convertTile(m, data, mp, st)) ++problems;
            }
        }
        trace("map %u (%s): collision", id, dir.c_str());
        emitCollision(m, mp, st);
        trace("map %u (%s): liquids", id, dir.c_str());
        emitLiquids(m, &data, mp, st);
        trace("map %u (%s): far ground", id, dir.c_str());
        emitFarLod(m, &data, mp, st);
        emitFarObjects(m, mp, st);
        emitLocalLights(mp, st);   // lighting phase 4 (was missing from --all: packs had no LLIT)
        trace("map %u (%s): writing", id, dir.c_str());
        if (st.tiles == tilesBefore) {
            std::printf("  map %u (%s): nothing converted, FAILED, not shipped\n", id, dir.c_str());
            failedMaps.push_back({id, dir}); ++problems;
            continue;
        }
        if (!mp.write(file)) {
            std::fprintf(stderr, "cannot write %s\n", file.c_str());
            failedMaps.push_back({id, dir}); ++problems;
            continue;
        }
        FILE* f = std::fopen(file.c_str(), "rb");
        uint64_t sz = 0;
        if (f) { std::fseek(f, 0, SEEK_END); sz = (uint64_t)std::ftell(f); std::fclose(f); }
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
    convertCreatures(o, data, pool, st);
    convertGlueScenes(o, data, pool, st);   // stage 5.29: login / character screen scenes
    if (o.spellFx) convertSpellEffects(o, data, pool, st);   // stage 5.33: what spells look like
    convertSkyboxes(o, data, pool, st);   // 6.61: the zones' sky models
    exportTransports(data, folder + "transports.txt", o.verbose);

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
    {   // The output folder is named for the game version: one drop-in folder per version.
        const char* versionFolder = oIn.gameVersion == W3D_GAME_WRATH ? "wrath" : "classic";
        std::string base = folder;
        while (!base.empty() && (base.back() == '/' || base.back() == '\\')) base.pop_back();
        const size_t slash = base.find_last_of("/\\");
        if (slash != std::string::npos) base = base.substr(slash + 1);
        if (problems)
            std::printf("  NOT done: %d problem(s) above; do not copy this output to the Vita\n", problems);
        else if (base == versionFolder)
            std::printf("  done: copy the %s folder itself into ux0:data/wowvita/ on the Vita (one folder per game version; map0.w3dp is the Eastern Kingdoms, map1.w3dp Kalimdor)\n",
                        folder.c_str());
        else
            std::printf("  done: copy everything in %s into ux0:data/wowvita/%s/ on the Vita (map0.w3dp is the Eastern Kingdoms, map1.w3dp Kalimdor)\n",
                        folder.c_str(), versionFolder);
    }
    std::printf("  note: if the Vita folder already has update overlays from a small update (commonu*.w3dp, map*u*.w3dp), delete them after copying: they are stale over a full reconvert\n");
    std::printf("== checking the packs\n");
    for (const Done& d : done) {
        progress(true, "checking %s ...", d.file.c_str());
        problems += printPackInfo(d.file) != 0;
    }   // checks their references into the pool too
    return problems ? 4 : 0;
}

}  // namespace w3d
