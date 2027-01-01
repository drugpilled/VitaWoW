#include "water_color.hpp"
#include "character_legs.hpp"
#include "../../common/game_version.h"
#ifndef W3D_PC_TEST
#include "perflog.hpp"
#endif
#include "w3d_pack_reader.hpp"
// streamer.cpp — background tile streaming.
//
// Threads:
//  * main thread: decides what to load, allocates every buffer (the libctru
//    linear/VRAM allocators are not thread-safe), parses finished blobs,
//    uploads textures under a per-frame time budget, frees memory with a
//    two-frame delay so the GPU never reads freed memory;
//  * IO worker (core 2 on New 3DS): only fread()s into buffers it was handed
//    and builds the tile height field, then reports the job as done.
//
// Memory: terrain blobs live in one contiguous pool of equal slots (no
// fragmentation from the largest, most frequently recycled allocations);
// models, water and texture staging use the linear heap; textures go to VRAM
// first and fall back to linear memory.
#include "world.h"
#include "read_queue.hpp"
#include "heap_watch.hpp"
#include "io_buffer.hpp"
#include "geometry_upload.hpp"
#include "local_lights.hpp"
#include "hlod.hpp"
#include "vram_guard.hpp"
#include "w3d_collision.h"
#include "w3d_collision_integrity.h"
#include "collision_retry.hpp"
#include "collision_reserve.hpp"
#include "terrain_guard.hpp"
#include "terrain_sweep.hpp"
#include "w3d_doodad_light.h"
#include "w3d_ground.h"
#include "w3d_grass.h"
#include "w3d_liquid.h"
#include "w3d_farlod.h"
#include "w3d_farobj.h"
#include "crash.hpp"

#include <fcntl.h>
#include <cstdio>
#include <malloc.h>
#include <math.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>

#include <algorithm>
#include <cmath>
#include <atomic>
#include <new>
#include <memory>
#include <deque>
#include <unordered_map>

#include "furniture_light.hpp"
#include "helper_models.hpp"
#include "objcoll.hpp"
#include "wmo_portals.hpp"

extern "C" {
extern u32 __ctru_heap_size;   // (global scope: inside the anonymous namespace GCC took it for a namespace member - 7r link error)
}
#ifdef W3D_PC_TEST
void pcTestIoDelay(int file, uint32_t offset, uint32_t size);   // tests/streamer_pc.cpp: an SD card's speed (SD_KBPS)
#endif

// ================================================================== index
namespace {
// One file's header, index and PINF (absent: a standalone pack, info.kind 0, buildId 0).

}  // namespace

// The game version the running profile chose at startup (main.cpp records it once the data is
// detected; declared there and in the PC test). PackIndex::open refuses a known-but-wrong
// version against it: a standalone dungeon/test pack carries no pool, so the mixed-set checks
// below never see it, and without this a Wrath pack dropped in the classic folder would open
// and run under Classic (or the reverse). 0 = no running profile yet (PC tests and tools
// opening a pack directly), which keeps the old open-and-identify behaviour there.
static uint32_t g_expectedGameVersion = 0;
void packIndexSetExpectedGameVersion(uint32_t version) { g_expectedGameVersion = version; }

uint32_t PackIndex::minDataRevision() const {
    const gamever::Profile* prof = gamever::profile(gameVersion);
    return prof ? prof->minDataRevision : W3D_MIN_DATA_REVISION;
}
bool PackIndex::needsReconversion() const { return dataRevision < minDataRevision(); }

bool PackIndex::open(const char* p, char* err, size_t errLen) {
    snprintf(path, sizeof path, "%s", p);
    entries.clear();
    fileOf.clear();
    fileCount = 0;
    buildId = 0;
    poolParts = 0;
    dataRevision = 0;
    gameVersion = W3D_GAME_CLASSIC;
    warnings.clear();
    maxTerrainSize = 0;
    minTileX = minTileY = 99;
    maxTileX = maxTileY = -1;
    W3dPackInfo info;
    std::vector<W3dEntry> own;
    if (!readPackIndex(p, own, &info, err, errLen)) return false;
    dataRevision = info.dataRevision;
    gameVersion = w3d_pack_game_version(&info);
    if (!w3d_game_version_known(gameVersion)) {
        snprintf(err, errLen, "%s is converted from a game version this build does not know (tag %u); update the game or reconvert",
                 p, (unsigned)gameVersion);
        return false;
    }
    if (g_expectedGameVersion && gameVersion != g_expectedGameVersion) {
        // Versions first, path last: the map-problem dialog truncates this line.
        snprintf(err, errLen, "wrong game version: %s data but %s is running; keep each version's files in its own folder (classic/ or wrath/) (%s)",
                 gamever::preferenceText(gameVersion), gamever::preferenceText(g_expectedGameVersion), p);
        return false;
    }
    if (dataRevision > w3d_data_revision_for(gameVersion)) {
        // Converted by a newer converter than this build: entry formats may have changed
        // since, so name it and refuse instead of running it silently.
        snprintf(err, errLen,
                 "%s is data revision %u, newer than this build understands (%u): update the game, "
                 "or reconvert with the converter that matches this build",
                 p, (unsigned)dataRevision, (unsigned)w3d_data_revision_for(gameVersion));
        return false;
    }
    auto warn = [&](const std::string& line) {
        if (!warnings.empty()) warnings += "\n";
        warnings += line;
#ifndef W3D_PC_TEST
        perf::event("pack warning: %s", line.c_str());
#endif
    };
    if (info.kind == W3D_PACK_MAP) {
        // A map pack's PINF names its map; a file renamed over another map's pack (map1
        // content in map0.w3dp) would otherwise open and render the wrong continent.
        const char* base = strrchr(p, '/');
        base = base ? base + 1 : p;
        unsigned named = 0;
        int consumed = 0;
        if (sscanf(base, "map%u.w3dp%n", &named, &consumed) == 1 && base[consumed] == 0 &&
            named != info.mapId) {
            snprintf(err, errLen, "%s holds map %u data, not map %u: copy the complete conversion again",
                     p, (unsigned)info.mapId, named);
            return false;
        }
    }
    snprintf(files[fileCount++], sizeof files[0], "%s", p);
    struct Tagged { W3dEntry e; uint8_t file; };
    std::vector<Tagged> all;
    all.reserve(own.size());
    for (const W3dEntry& e : own) all.push_back({e, 0});
    if (info.kind == W3D_PACK_MAP) {   // its assets: the pool next to it, every part of the same conversion
        buildId = info.buildId;
        char dir[108];   // room for "common<k>.w3dp" in a 128-byte path
        if (snprintf(dir, sizeof dir, "%s", p) >= (int)sizeof dir) { snprintf(err, errLen, "path too long: %s", p); return false; }
        char* slash = strrchr(dir, '/');
        if (slash) slash[1] = 0; else dir[0] = 0;
        int parts = 1;
        for (int k = 0; k < parts; ++k) {
            char cp[128];
            if (snprintf(cp, sizeof cp, k ? "%scommon%d.w3dp" : "%scommon.w3dp", dir, k) >= (int)sizeof cp) {
                snprintf(err, errLen, "path too long: %s", p);
                return false;
            }
            std::vector<W3dEntry> part;
            W3dPackInfo pi;
            if (!readPackIndex(cp, part, &pi, err, errLen)) {
                snprintf(err, errLen, "%s needs %s (copy every common*.w3dp of the same conversion)", p, cp);
                return false;
            }
            if (pi.kind != W3D_PACK_POOL || pi.buildId != buildId) {
                if (w3d_pack_game_version(&pi) != gameVersion)
                    snprintf(err, errLen, "mixed game versions: %s is %s data but %s is %s; keep each version's files in its own folder (classic/ or wrath/)",
                             p, w3d_game_version_name(gameVersion), cp, w3d_game_version_name(w3d_pack_game_version(&pi)));
                else
                    snprintf(err, errLen, "%s is from another conversion than %s: copy all files of one w3dconv --all run", cp, p);
                return false;
            }
            if (!w3dMatchingPool(info, pi)) {
                if (w3d_pack_game_version(&pi) != gameVersion)
                    snprintf(err, errLen, "mixed game versions: %s is %s data but %s is %s; keep each version's files in its own folder (classic/ or wrath/)",
                             p, w3d_game_version_name(gameVersion), cp, w3d_game_version_name(w3d_pack_game_version(&pi)));
                else
                    snprintf(err, errLen, "%s: data revision %u differs from map revision %u; copy one complete conversion", cp, (unsigned)pi.dataRevision, (unsigned)dataRevision);
                return false;
            }
            // The parts must be the set they claim: part k in common<k>.w3dp, one agreed
            // partCount, within the file table (map + parts + both overlays + both
            // extras). A duplicated or swapped part, or a count that disagrees between
            // parts, otherwise opens with entries silently missing.
            if (pi.part != k || pi.partCount < 1 || pi.partCount > 10 ||
                (k > 0 && pi.partCount != parts)) {
                snprintf(err, errLen,
                         "%s says it is part %u of %u, but it sits where part %d of %d belongs: "
                         "copy every common*.w3dp of one conversion",
                         cp, (unsigned)pi.part, (unsigned)pi.partCount, k, k == 0 ? (int)pi.partCount : parts);
                return false;
            }
            if (k == 0) parts = pi.partCount;
            const uint8_t fi = (uint8_t)fileCount;
            snprintf(files[fileCount++], sizeof files[0], "%s", cp);
            for (const W3dEntry& e : part)
                if (e.type != W3D_ENTRY_PACKINFO) all.push_back({e, fi});
        }
        poolParts = parts;
        {   // A part beyond the claimed count is a leftover from another conversion:
            // ignoring it silently would hide a mixed folder.
            char cp[128];
            if (snprintf(cp, sizeof cp, "%scommon%d.w3dp", dir, parts) >= (int)sizeof cp) cp[sizeof cp - 1] = 0;
            if (FILE* extra = fopen(cp, "rb")) {
                fclose(extra);
                snprintf(err, errLen,
                         "%s is there but the pool says it has %d part(s): mixed conversions in one "
                         "folder; copy one complete conversion",
                         cp, parts);
                return false;
            }
        }
        // Small-reconvert update overlays: one data category re-made by an update script instead of a full
        // reconvert. Each category has its own slot (commonu-creatures.w3dp; the grass pair
        // commonu-grass.w3dp + map<ID>u-grass.w3dp; the plants set
        // commonu-plants.w3dp + a map<ID>u-plants.w3dp per map; commonu-water.w3dp; commonu-spells.w3dp; map<ID>u-nav.w3dp), so sequential updates compose instead of overwriting
        // each other; the pre-category slots (commonu.w3dp / map<ID>u.w3dp) are still read, categorised by
        // their entry types. Unlike extras below, an applicable overlay's entries WIN ties and its revision
        // counts as installed -- but only under the whole contract: it applies on exactly its from-revision
        // and credits exactly the next (w3dUpdateApplies), a pair applies only whole, a map overlay's PINF
        // must name this map, and only the category's own entry types may replace entries. Anything else is
        // ignored whole and named, so a stale, swapped, incomplete or hostile file can neither regress the
        // data nor suppress the reconvert notice.
        {
            struct Slot { std::string path; uint32_t category; bool mapSlot; bool legacy; };
            std::vector<Slot> slots;
            const std::string mapBase = std::string(p).substr(0, strlen(p) - 5);   // ".../map<ID>"
            if (strlen(p) > 5 && !strcmp(p + strlen(p) - 5, ".w3dp")) {
                slots.push_back({mapBase + "u-nav.w3dp", W3D_UPDATE_NAV, true, false});
                slots.push_back({mapBase + "u-grass.w3dp", W3D_UPDATE_GRASS, true, false});
                slots.push_back({std::string(dir) + "commonu-grass.w3dp", W3D_UPDATE_GRASS, false, false});
                slots.push_back({mapBase + "u-plants.w3dp", W3D_UPDATE_PLANTS, true, false});
                slots.push_back({std::string(dir) + "commonu-plants.w3dp", W3D_UPDATE_PLANTS, false, false});
                slots.push_back({std::string(dir) + "commonu-spells.w3dp", W3D_UPDATE_SPELLS, false, false});
                slots.push_back({std::string(dir) + "commonu-transports.w3dp", W3D_UPDATE_TRANSPORTS, false, false});
                slots.push_back({std::string(dir) + "commonu-water.w3dp", W3D_UPDATE_WATER, false, false});
                slots.push_back({std::string(dir) + "commonu-creatures.w3dp", W3D_UPDATE_CREATURES, false, false});
                slots.push_back({mapBase + "u.w3dp", W3D_UPDATE_NONE, true, true});
                slots.push_back({std::string(dir) + "commonu.w3dp", W3D_UPDATE_NONE, false, true});
            }
            struct Cand {
                Slot slot;
                W3dPackInfo pi{};
                std::vector<W3dEntry> entries;
                uint32_t category = W3D_UPDATE_NONE;
                bool valid = false;
            };
            std::vector<Cand> cands;
            for (const Slot& slot : slots) {
                FILE* present = fopen(slot.path.c_str(), "rb");
                if (!present) continue;   // no overlay in this slot: the normal case, silent
                fclose(present);
                Cand c{slot};
                char e2[160];
                if (!readPackIndex(slot.path.c_str(), c.entries, &c.pi, e2, sizeof e2)) {
                    // A corrupt (or over-claiming: a span wider than one revision) overlay must not vanish
                    // silently: the data it was meant to update is still old, and the player should hear why.
                    warn("The update file " + slot.path + " cannot be used (" + e2 +
                         ") and was ignored; replace it or delete it.");
                    continue;
                }
                if (c.pi.kind != W3D_PACK_UPDATE) {
                    warn("The update file " + slot.path + " is not an update overlay and was ignored; "
                         "replace it or delete it.");
                    continue;
                }
                if (!w3dUpdateBuildOk(buildId, c.pi)) {
                    warn("The update file " + slot.path + " belongs to another conversion and was ignored; "
                         "replace it or delete it.");
                    continue;
                }
                if (w3d_pack_game_version(&c.pi) != gameVersion &&
                    w3dUpdateApplies(info.dataRevision, c.pi)) {
                    // An update file for the other game version, sitting where this version's
                    // update belongs: say so instead of silently ignoring or applying it. (One
                    // whose revisions do not apply anyway is just stale and stays ignored.)
                    snprintf(err, errLen, "mixed game versions: %s is a %s update but the data here is %s; move it to that version's folder or delete it",
                             slot.path.c_str(), w3d_game_version_name(w3d_pack_game_version(&c.pi)), w3d_game_version_name(gameVersion));
                    return false;
                }
                if (w3d_pack_game_version(&c.pi) != gameVersion) continue;   // stale other-version file
                if (!w3dRevisionKnown(gameVersion, c.pi.dataRevision)) {
                    warn("The update file " + slot.path + " brings data revision " +
                         std::to_string(c.pi.dataRevision) + ", newer than this build understands (" +
                         std::to_string(w3d_data_revision_for(gameVersion)) +
                         "), and was ignored; update the game or delete it.");
                    continue;
                }
                // Category: stamped in PINF part, or inferred for a pre-category file from the
                // entry types it carries. It must match the slot it sits in.
                uint32_t inferred = W3D_UPDATE_NONE;
                bool inferOk = true, anyEntry = false;
                for (const W3dEntry& e : c.entries) {
                    if (e.type == W3D_ENTRY_PACKINFO) continue;
                    anyEntry = true;
                    const uint32_t cat = e.type == W3D_ENTRY_CREATURE ? W3D_UPDATE_CREATURES
                                       : (e.type == W3D_ENTRY_GRASS || e.type == W3D_ENTRY_MODEL ||
                                          e.type == W3D_ENTRY_TEXTURE) ? W3D_UPDATE_GRASS
                                       : e.type == W3D_ENTRY_WATER_LIGHT ? W3D_UPDATE_WATER
                                       : W3D_UPDATE_NONE;
                    if (cat == W3D_UPDATE_NONE || (inferred != W3D_UPDATE_NONE && inferred != cat))
                        inferOk = false;
                    inferred = cat;
                }
                c.category = c.pi.part != W3D_UPDATE_NONE ? c.pi.part : inferred;
                const bool slotOk = slot.legacy
                    ? (slot.mapSlot ? c.category == W3D_UPDATE_GRASS
                                    : c.category == W3D_UPDATE_CREATURES || c.category == W3D_UPDATE_GRASS)
                    : c.category == slot.category;
                const bool mapOk = slot.mapSlot ? c.pi.mapId == info.mapId
                                    : c.category == W3D_UPDATE_GRASS || c.pi.mapId == 0;
                bool entriesOk = c.pi.part != W3D_UPDATE_NONE || (inferOk && anyEntry);
                for (const W3dEntry& e : c.entries)
                    if (e.type != W3D_ENTRY_PACKINFO &&
                        !w3dUpdateEntryAllowed(c.category, slot.mapSlot, e.type))
                        entriesOk = false;
                if (!slotOk || !mapOk || !entriesOk || c.category == W3D_UPDATE_NONE) {
                    warn("The update file " + slot.path +
                         " does not match the update it claims to be (wrong category, map or entry types) "
                         "and was ignored; replace it or delete it.");
                    continue;
                }
                c.valid = true;
                cands.push_back(std::move(c));
            }
            // One set per category: the category's own slots win over a legacy-slot copy of the
            // same update. A pair (grass) is complete only with both halves at the same revision
            // step from the same conversion; half a pair applies and credits nothing.
            struct Group { uint32_t category; std::vector<const Cand*> files; uint32_t from, to; };
            std::vector<Group> groups;
            for (uint32_t category : {W3D_UPDATE_TRANSPORTS, W3D_UPDATE_NAV, W3D_UPDATE_SPELLS, W3D_UPDATE_WATER, W3D_UPDATE_PLANTS, W3D_UPDATE_GRASS, W3D_UPDATE_CREATURES}) {
                std::vector<const Cand*> chosen;
                for (bool mapSlot : {true, false}) {
                    const Cand* best = nullptr;
                    for (const Cand& c : cands)
                        if (c.valid && c.category == category && c.slot.mapSlot == mapSlot &&
                            (!best || (best->slot.legacy && !c.slot.legacy)))
                            best = &c;
                    if (best) chosen.push_back(best);
                }
                if (chosen.empty()) continue;
                const uint32_t want = w3dUpdateSetSize(category);
                bool whole = chosen.size() == want;
                for (const Cand* c : chosen)
                    whole = whole && c->pi.reserved[0] == chosen[0]->pi.reserved[0] &&
                            c->pi.dataRevision == chosen[0]->pi.dataRevision &&
                            c->pi.buildId == chosen[0]->pi.buildId;
                // The plants update has a half for every map with grass: a map without any (a dungeon) has
                // nothing to replace, so the common half alone brings it up to date.
                if (!whole && category == W3D_UPDATE_PLANTS && chosen.size() == 1 && !chosen[0]->slot.mapSlot &&
                    std::none_of(own.begin(), own.end(), [](const W3dEntry& e) { return e.type == W3D_ENTRY_GRASS; }))
                    whole = true;
                if (!whole && category == W3D_UPDATE_GRASS && chosen.size() == 1 &&
                    !chosen[0]->slot.mapSlot && chosen[0]->pi.mapId != info.mapId) {
                    // Opening another map first: the pair's map half belongs to the map the
                    // common half names, so completeness is checked against that file beside
                    // the packs (its entries are that map's, never used here). Half a pair
                    // installed still credits nothing, whichever map is opened first.
                    for (const std::string& paired :
                         {std::string(dir) + "map" + std::to_string(chosen[0]->pi.mapId) + "u-grass.w3dp",
                          std::string(dir) + "map" + std::to_string(chosen[0]->pi.mapId) + "u.w3dp"}) {
                        std::vector<W3dEntry> entries;
                        W3dPackInfo pi;
                        char e2[160];
                        if (!readPackIndex(paired.c_str(), entries, &pi, e2, sizeof e2)) continue;
                        bool ok = pi.kind == W3D_PACK_UPDATE && w3dUpdateBuildOk(buildId, pi) &&
                                  w3d_pack_game_version(&pi) == gameVersion &&
                                  (pi.part == W3D_UPDATE_GRASS || pi.part == W3D_UPDATE_NONE) &&
                                  pi.mapId == chosen[0]->pi.mapId &&
                                  pi.reserved[0] == chosen[0]->pi.reserved[0] &&
                                  pi.dataRevision == chosen[0]->pi.dataRevision &&
                                  pi.buildId == chosen[0]->pi.buildId;
                        for (const W3dEntry& e : entries)
                            if (e.type != W3D_ENTRY_PACKINFO &&
                                !w3dUpdateEntryAllowed(W3D_UPDATE_GRASS, true, e.type))
                                ok = false;
                        if (ok) { whole = true; break; }
                    }
                }
                if (!whole) {
                    // Named only when it would otherwise apply: a stale half left after a full
                    // reconvert stays silent, like any stale overlay.
                    if (chosen[0]->pi.reserved[0] >= info.dataRevision)
                        warn("The update file " + chosen[0]->slot.path +
                             " is only part of its update (the other half is missing or does not match) "
                             "and was ignored; copy both halves or delete it.");
                    continue;
                }
                groups.push_back({category, chosen, chosen[0]->pi.reserved[0], chosen[0]->pi.dataRevision});
            }
            // Chain the sets in revision order: a set applies when the installed revision (base,
            // plus every set already chained) is exactly its from-revision. Sets behind the base
            // are stale and silent; a set ahead of it names the revision it needs first.
            std::vector<const Group*> applied;
            uint32_t effective = info.dataRevision;
            for (bool progress = true; progress;) {
                progress = false;
                for (const Group& g : groups) {
                    if (g.from != effective) continue;
                    if (std::find(applied.begin(), applied.end(), &g) != applied.end()) continue;
                    applied.push_back(&g);
                    effective = g.to;
                    progress = true;
                }
            }
            for (const Group& g : groups)
                if (g.from > effective &&
                    std::find(applied.begin(), applied.end(), &g) == applied.end())
                    warn("The update file " + g.files[0]->slot.path + " needs revision " +
                         std::to_string(g.from) + " data first (installed: " + std::to_string(effective) +
                         ") and was ignored; reconvert or apply the earlier update first.");
            // Later revisions win ties over earlier ones, map half over common half, and every
            // update entry over map and pool (first in the list wins the stable sort below).
            std::sort(applied.begin(), applied.end(),
                      [](const Group* a, const Group* b) { return a->to > b->to; });
            std::vector<Tagged> updateEntries;
            for (const Group* g : applied) {
                for (const Cand* c : g->files) {
                    if (fileCount >= kMaxFiles) break;
                    const uint8_t fi = (uint8_t)fileCount;
                    snprintf(files[fileCount++], sizeof files[0], "%s", c->slot.path.c_str());
                    for (const W3dEntry& e : c->entries)
                        if (e.type != W3D_ENTRY_PACKINFO) updateEntries.push_back({e, fi});
                }
            }
            dataRevision = effective;
            all.insert(all.begin(), updateEntries.begin(), updateEntries.end());
        }
        // w3dconv --extras: what the pack was made without (grass, animated skies), laid over it; every entry the pack has wins a tie.
        // The map's own overlay (map0.w3dp -> map0x.w3dp) and the shared one (commonx.w3dp); both optional, neither checked
        // against the build. A wrong-version extras file is ignored and logged, like a stale update overlay: extras only
        // ADD entries the pack lacks, so ignoring one loses grass/skies, while refusing it would brick startup over a
        // leftover file. (An applicable wrong-version UPDATE overlay above still refuses: it replaces entries and
        // claims a revision, so silently ignoring or applying it would both mislead.)
        {
            char xp[128];
            const size_t n = strlen(p);
            std::vector<std::string> extra;
            if (n > 5 && n + 2 < sizeof xp && !strcmp(p + n - 5, ".w3dp")) { snprintf(xp, sizeof xp, "%.*sx.w3dp", (int)(n - 5), p); extra.push_back(xp); }
            snprintf(xp, sizeof xp, "%scommonx.w3dp", dir);
            extra.push_back(xp);
            for (const std::string& ex : extra) {
                if (fileCount >= kMaxFiles) break;
                FILE* present = fopen(ex.c_str(), "rb");
                if (!present) continue;
                fclose(present);
                std::vector<W3dEntry> part;
                W3dPackInfo pi;
                char e2[160];
                if (!readPackIndex(ex.c_str(), part, &pi, e2, sizeof e2)) {
                    warn("The extras file " + ex + " cannot be read (" + e2 +
                         ") and was ignored; replace it or delete it.");
                    continue;
                }
                // Extras are pool/map-kind packs; a legacy extras file with no PINF at
                // all (all-zero info) still counts, as it always has.
                const bool noPinf = pi.kind == W3D_PACK_STANDALONE && pi.buildId == 0 &&
                                    pi.dataRevision == 0 && pi.reserved[0] == 0 && pi.reserved[1] == 0;
                if (pi.kind == W3D_PACK_UPDATE || (pi.kind == W3D_PACK_STANDALONE && !noPinf)) {
                    warn("The extras file " + ex + " is not an extras overlay and was ignored; "
                         "replace it or delete it.");
                    continue;
                }
                if (pi.kind == W3D_PACK_MAP && pi.mapId != info.mapId) {
                    warn("The extras file " + ex + " holds map " + std::to_string(pi.mapId) +
                         " data, not map " + std::to_string(info.mapId) + ", and was ignored.");
                    continue;
                }
                if (w3d_pack_game_version(&pi) != gameVersion) {
                    warn("The extras file " + ex + " is " +
                         w3d_game_version_name(w3d_pack_game_version(&pi)) + " data but the data here is " +
                         w3d_game_version_name(gameVersion) +
                         ", so it was ignored; move it to that version's folder or delete it.");
                    continue;
                }
                const uint8_t fi = (uint8_t)fileCount;
                snprintf(files[fileCount++], sizeof files[0], "%s", ex.c_str());
                for (const W3dEntry& e : part)
                    if (e.type != W3D_ENTRY_PACKINFO) all.push_back({e, fi});
            }
        }
    }
    // sorted by (type, id); the first entry wins a tie (update overlay, then map pack, then pool, then extras)
    std::stable_sort(all.begin(), all.end(), [](const Tagged& a, const Tagged& b) {
        return a.e.type != b.e.type ? a.e.type < b.e.type : a.e.id < b.e.id;
    });
    entries.reserve(all.size());
    fileOf.reserve(all.size());
    for (size_t i = 0; i < all.size(); ++i) {
        if (i && all[i].e.type == all[i - 1].e.type && all[i].e.id == all[i - 1].e.id) continue;
        entries.push_back(all[i].e);
        fileOf.push_back(all[i].file);
    }
    for (const W3dEntry& e : entries) {
        if (e.type != W3D_ENTRY_TERRAIN) continue;
        maxTerrainSize = std::max(maxTerrainSize, e.size);
        int tx = (int)(e.id / 64), ty = (int)(e.id % 64);
        minTileX = std::min(minTileX, tx); maxTileX = std::max(maxTileX, tx);
        minTileY = std::min(minTileY, ty); maxTileY = std::max(maxTileY, ty);
    }
    if (!maxTerrainSize) { snprintf(err, errLen, "pack has no terrain"); return false; }
    return true;
}

const W3dEntry* PackIndex::find(uint32_t type, uint32_t id) const {
    W3dEntry key{type, id, 0, 0};
    auto it = std::lower_bound(entries.begin(), entries.end(), key, [](const W3dEntry& a, const W3dEntry& b) {
        return a.type != b.type ? a.type < b.type : a.id < b.id;
    });
    return (it != entries.end() && it->type == type && it->id == id) ? &*it : nullptr;
}

bool CreatureDisplay::ready() const {
    if (failed || state != AssetState::Ready || !model || model->state != AssetState::Ready || !model->h) return false;
    for (GpuTex* t : tex)
        if (t && t->state != AssetState::Ready) return false;
    for (GpuTex* t : model->slotTex)
        if (t && t->state != AssetState::Ready) return false;
    return true;
}

bool CreatureDisplay::broken() const {
    return failed || (state == AssetState::Ready && model && model->state == AssetState::Ready && !model->h);
}

bool CreatureModel::fxReady() const {
    for (const GpuTex* t : fxTex) if (t && t->state != AssetState::Ready) return false;
    return true;
}

bool Model::texturesReady() const {
    for (GpuTex* t : tex)
        if (t->state != AssetState::Ready) return false;
    return true;
}

// ================================================================== internals
namespace {

enum class JobKind : uint8_t { Terrain, Water, Placement, Collision, Model, Texture, Display, Creature, CharInfo, CharImg, Item, Liquid, Ground, Grass, Nav };

struct Job {
    JobKind kind;
    uint8_t file;                    // PackIndex::files (0: the map pack, 1..: the pool parts)
    uint32_t offset, size;
    uint8_t* dst;
    void* owner;
    bool ok = false;
    // stage 5.30: what the read is for and where (the queue is ordered by readKey every frame)
    float anchor[3] = {0, 0, 0};
    uint8_t cls = 0;
    float key = 0;
    bool critical = false;
    // perf log (stage 6): the IO thread's time on it - the read from the SD card, then the cache flush / height field
    uint32_t readUs = 0, cpuUs = 0;
    uint32_t tileId = 0;
    bool attempted = false;
    w3d_integrity::Error integrity = w3d_integrity::Error::None;
};

// Stage 5.30: the read order. Every queued read carries the spot it is needed at and a class; each frame the queue is
// sorted by distance from the camera weighted by the class and by whether the spot is in front of the camera, reads of
// equal rank in file order (the SD card reads faster forwards). Reads whose owner was let go meanwhile are dropped.
enum : uint8_t {
    kClsUnit = 0,        // creatures, players, worn items, the login scenes: wanted now, near the camera
    kClsTile = 1,        // terrain, water, liquids, placements of a tile (small, everything else waits for them)
    kClsColl = 2,        // floors and walls near the camera
    kClsTerrainTex = 3,  // the ground's textures: the tile is drawn when they are in
    kClsObject = 4,      // a placed model (building or doodad: not known before it is read)
    kClsBuilding = 5,    // a building's textures
    kClsDoodad = 6,      // a doodad's textures
    kClsBldModel = 7,    // stage 6.11: a placed model that is probably a building (its placement shares its transform with another)
};
struct Anchor { float p[3]; uint8_t cls; };
Anchor g_anchor{{0, 0, 0}, kClsUnit};   // what submit() / acquire*() record; set around the calls that know better
struct AnchorScope {
    Anchor saved;
    AnchorScope(const float p[3], uint8_t cls) : saved(g_anchor) { g_anchor = Anchor{{p[0], p[1], p[2]}, cls}; }
    ~AnchorScope() { g_anchor = saved; }
};
// Tuning of the read order (the PC test can try other values: W3D_BAND, W3D_GROW, W3D_TILEW, W3D_TILES).
float tunable(const char* name, float def) {
#ifdef W3D_PC_TEST
    if (const char* v = getenv(name)) return (float)atof(v);
#else
    (void)name;
#endif
    return def;
}
float g_cam[3] = {0, 0, 0};
float g_fwd[2] = {0, 0};
bool g_haveFwd = false, g_boost = false;
bool g_worldWanted = true;   // 6.37: streamerSetWorldWanted
// Independent physics interest, bounded to at most four touching tiles.
// Load before feet reach a seam, retain a wider band to avoid thrashing.
constexpr float kPhysicsLoad = 48.0f, kPhysicsKeep = 72.0f;
float g_physicsFeet[3]{};
bool g_havePhysicsFeet = false;
bool nearPhysics(int tx, int ty, float radius) {
    if (!g_havePhysicsFeet || !g_worldWanted) return false;
    const float x0 = (32.0f - ty - 1.0f) * kTileSize, y0 = (32.0f - tx - 1.0f) * kTileSize;
    return g_physicsFeet[0] >= x0-radius && g_physicsFeet[0] <= x0+kTileSize+radius &&
           g_physicsFeet[1] >= y0-radius && g_physicsFeet[1] <= y0+kTileSize+radius;
}
bool physicsJob(const Job* j) {
    return (j->kind==JobKind::Terrain || j->kind==JobKind::Ground ||
            j->kind==JobKind::Collision || j->kind==JobKind::Liquid) &&
            nearPhysics(j->tileId/64,j->tileId%64,kPhysicsLoad);
}
bool groundClass(uint8_t cls) { return cls == kClsTile || cls == kClsColl || cls == kClsTerrainTex; }
float readKey(const float a[3], uint8_t cls) {
    if (cls == kClsUnit) return 0.0f;
    if (cls == kClsTile || cls == kClsTerrainTex) {
        // anchored at the tile's centre: the distance to the tile itself (0 for the one under the camera; its centre can be
        // 370 yd away, which put the ground under the player behind the doodads of the next tile - report: ground 3.4 s)
        const float h = kTileSize * 0.5f;
        const float dx = fmaxf(fabsf(a[0] - g_cam[0]) - h, 0.0f), dy = fmaxf(fabsf(a[1] - g_cam[1]) - h, 0.0f);
        // x2: a neighbour tile's ground does not overtake the models standing near the camera (tests/run_streaming.sh:
        // at a tile corner the first ground 1.0 s instead of 1.4 s, in the middle of a tile as before)
        static const float w = tunable("W3D_TILEW", 2.0f);
        return sqrtf(dx * dx + dy * dy) * w;
    }
    const float dx = a[0] - g_cam[0], dy = a[1] - g_cam[1], dz = a[2] - g_cam[2];
    const float d = sqrtf(dx * dx + dy * dy + dz * dz);
    float front = 1.0f;
    if (g_haveFwd && d > 40.0f) {   // behind the camera: later
        const float c = (dx * g_fwd[0] + dy * g_fwd[1]) / d;
        front = c > 0.4f ? 1.0f : c > -0.3f ? 1.35f : 1.8f;
    }
    switch (cls) {
        case kClsColl: return d * 0.4f;
        // stage 6.11: buildings first (their model, then their textures), small models after both
        case kClsBldModel: return 4.0f + d * front * 0.85f;
        case kClsBuilding: return 8.0f + d * front * 0.9f;
        case kClsObject: return 14.0f + d * front * 1.1f;
        default: return 40.0f + d * front * 1.6f;
    }
}

struct CollLoad;
static bool g_navWanted = false;   // the offline world is being entered or played: tiles bring their walking map
static LocalLightCatalog g_localLights;
struct TileExt : Tile {
    // The pack index stays immutable until all tile jobs are drained.
    const W3dEntry *groundEntry = nullptr, *liquidEntry = nullptr, *collisionEntry = nullptr;
    std::vector<uint32_t> localLightIds;
    bool doomed = false;             // released while jobs were in flight
    uint32_t waterSize = 0;
    // COLL (floors + walls) is loaded only for tiles near the camera, not with the tile: a city tile
    // can hold 5 MB of it (Stormwind), and only the ground under the walker needs it.
    CollLoad* collLoad = nullptr;    // read in flight
    bool collLinear = false;         // t->coll came from the linear heap (the normal heap was full)
    uint8_t* grndRead = nullptr;     // unpublished worker buffer; never exposed by tile queries
    uint8_t* liqRead = nullptr;
    uint8_t* nav = nullptr;           // the walking map (NAVM), for the offline world's creatures
    uint32_t navSize = 0;
    bool navReady = false;
};
// One COLL read; outlives a tile released while it is in flight (tile = nullptr then).
struct CollLoad {
    TileExt* tile;
    uint8_t* buf;
    uint32_t size;
    bool linear;
};
constexpr float kCollLoadDist = 200.0f, kCollDropDist = 320.0f;   // yards from the camera to the tile's edge
// 6.31: the normal heap's reserves (see StreamStats::heapFree)
constexpr u32 kCollHeapReserve = 6u << 20;   // COLL goes to the heap only if this much stays free after it (else linear memory)
constexpr u32 kHeapLow = 3u << 20;           // under this the wanted ring shrinks to 3 x 3 tiles
constexpr u32 kHeapOk = 5u << 20;            // ... and grows back above this
static u32 heapFreeNow() {
#ifdef W3D_PC_TEST
    static const u32 fake = (u32)tunable("W3D_HEAP_FREE_MB", 64.0f) << 20;   // (tests: the heap left, as asked)
    return fake;
#else
    static HeapWatch watch;   // main thread only
    return watch.freeNow(__ctru_heap_size, (u32)osGetTime(), [] { return (uintptr_t)sbrk(0); },
                         [](u32& arena, u32& used) {
                             const struct mallinfo mi = mallinfo();
                             arena = (u32)mi.arena;
                             used = (u32)mi.uordblks;
                         });
#endif
}

terrain_guard::CollisionReserve g_collisionReserve;
uint8_t* g_collisionReserveBacking = nullptr;
void freeColl(uint8_t* p, bool linear);

PackIndex* g_index = nullptr;
static std::unordered_map<uint32_t, uint8_t> g_displayRaces;
static std::vector<W3dCharHeader> g_raceModels;
static bool g_raceModelsLoaded = false;
// One descriptor per pack file, used by the IO thread only. Stage 6.11: plain open()/lseek()/read(), no stdio. newlib's
// buffered fread after an fseek refills its whole buffer from an aligned offset (a 10 KB texture cost a 64-128 KB read
// from the card); the sdmc device's read() is one FSFILE_Read of exactly the size asked.
// WoWVita: two IO workers (kWorkers) and glued reads (takeNeighbours), W3D_IO_FAST builds.
// The workers SHARE one descriptor per pack file (as the PSP port of WoWee does): each lseek + read pair runs under
// g_ioLock, in pieces of at most kIoChunk, so neither worker waits for the whole of the other's glued read and the card
// sees no second set of open files. The gain of the second worker is the CPU work after a read (a tile's height field,
// ~200 ms) overlapping the next read, not two reads at once (the card serves one at a time anyway).
// ux0:data/wowvita/io_safe.txt (any content) turns both off at run time: one worker, one read per job, as before.
#if defined(W3D_COMPAT) && defined(W3D_IO_FAST)
constexpr int kWorkers = 2;
#else
constexpr int kWorkers = 1;
#endif
int g_ioFiles[PackIndex::kMaxFiles] = {};   // -1: not open (see streamerInit)
LightLock g_ioLock;
constexpr uint32_t kIoChunk = 256 * 1024;
int g_ioWorkers = kWorkers;   // run time (io_safe.txt: 1)
bool g_ioGlue = kWorkers > 1;
std::atomic<uint32_t> g_ioReads{0}, g_ioGluedJobs{0};   // card reads, jobs that shared one (perf_events)
#if defined(W3D_COMPAT)
// PC test: a memory card's speed (W3D_SD_MS per read + W3D_SD_KBPS; the Vita's measured ~2.5 ms and ~11000 KB/s)
void compatIoDelay(uint32_t size) {
    static const double ms = getenv("W3D_SD_MS") ? atof(getenv("W3D_SD_MS")) : 0.0;
    static const double kbps = getenv("W3D_SD_KBPS") ? atof(getenv("W3D_SD_KBPS")) : 0.0;
    double t = ms + (kbps > 0 ? size / 1024.0 / kbps * 1000.0 : 0.0);
    if (t > 0) svcSleepThread((s64)(t * 1e6));
}
#endif
bool readExact(int fd, uint32_t offset, uint8_t* dst, uint32_t size) {
#if defined(W3D_COMPAT)
    compatIoDelay(size);
#endif
    if (fd < 0) return false;
    // Pool parts pass 2 GiB by design: where off_t cannot name the offset,
    // refuse plainly instead of letting the cast wrap to a wrong position.
    if (uint64_t(offset) > uint64_t(std::numeric_limits<off_t>::max())) return false;
    g_ioReads.fetch_add(1, std::memory_order_relaxed);
    while (size) {
        uint32_t want = size < kIoChunk ? size : kIoChunk;
        LightLock_Lock(&g_ioLock);
        bool ok = lseek(fd, (off_t)offset, SEEK_SET) == (off_t)offset;
        while (ok && want) {
            const ssize_t n = read(fd, dst, want);
            if (n <= 0) { ok = false; break; }
            dst += n;
            offset += (uint32_t)n;
            size -= (uint32_t)n;
            want -= (uint32_t)n;
        }
        LightLock_Unlock(&g_ioLock);
        if (!ok) return false;
    }
    return true;
}

Thread g_thread = nullptr;
Thread g_thread2 = nullptr;   // WoWVita: the second IO worker (kWorkers)
std::atomic<bool> g_quit{false};
LightLock g_lock;
LightEvent g_wake;
LightEvent g_wake2;
void wakeWorkers() {
    LightEvent_Signal(&g_wake);
    if (g_thread2) LightEvent_Signal(&g_wake2);
}
std::vector<Job*> g_requests;   // guarded by g_lock; sorted so that the worker takes the back (the most wanted)
std::deque<Job*> g_done;          // guarded by g_lock
std::vector<Job*> g_incoming;     // main thread: submitted since the last sort

std::unordered_map<uint32_t, GpuTex*> g_tex;
std::unordered_map<uint32_t, Model*> g_models;
std::unordered_map<uint32_t, CreatureDisplay*> g_displays;
std::unordered_map<uint32_t, CreatureModel*> g_cmodels;

// Players (stage 5.5). CHRS entries stay resident once read (<= 16, small); CIMG layers are
// refcounted CPU data, dropped as soon as the body texture is composited.
struct CharInfo { uint32_t id = 0; uint8_t* blob = nullptr; uint32_t size = 0; AssetState state = AssetState::Loading; bool ok = false; };
struct CharImg { uint32_t id = 0; int refs = 0; uint8_t* data = nullptr; uint32_t size = 0; AssetState state = AssetState::Loading; bool ok = false; };
std::unordered_map<uint32_t, CharInfo*> g_chars;
std::unordered_map<uint32_t, CharImg*> g_charImgs;
std::unordered_map<uint32_t, ItemDisplay*> g_items;   // worn items (ITEM entries, small, refcounted)
std::unordered_map<uint64_t, CreatureDisplay*> g_playerDisplays;
std::vector<CreatureDisplay*> g_pendingPlayers;
uint8_t g_charRgb[W3D_CHAR_ATLAS * W3D_CHAR_ATLAS * 3];   // composite scratch
std::vector<TileExt*> g_tiles;
// Main-thread index only. A slot follows the live request, never an older
// tile still awaiting worker completion. Unpublished heights stay private.
TileExt* g_liveTiles[64 * 64]{};
uint64_t g_terrainRows[64]{};
bool missingTile(int x, int y) {
    return unsigned(x) < 64 && unsigned(y) < 64 &&
           (g_terrainRows[x] & (uint64_t(1) << y)) && !g_liveTiles[w3d_tile_id(x,y)];
}
void unindexTile(TileExt* t) {
    auto& slot = g_liveTiles[w3d_tile_id(t->tx,t->ty)];
    if (slot == t) slot = nullptr;
}
std::vector<Tile*> g_ready;
std::deque<GpuTex*> g_uploads;
bool g_uploadOrderDirty = true;     // new arrivals require immediate near-first reprioritization
u32 g_uploadLastSort = 0;           // camera movement still refreshes a pending queue every four frames
std::vector<GpuTex*> g_retry;   // textures that found no memory: white now, loaded when some frees

uint8_t* g_pool = nullptr;
uint32_t g_slotSize = 0;
std::vector<int> g_freeSlots;
int g_slotCount = 0;

enum class FreeKind : uint8_t { Linear, Slot, Texture, ModelStruct, CreatureStruct, DisplayStruct, TexData, VramBlock };   // VramBlock: 6.52 (the GPU test's reserve)   // TexData: a C3D_Tex (heap copy) whose memory goes (6.50)
struct Deferred { FreeKind kind; void* p; int slot; u32 frame; };
void gtvForget(const void* p);   // 6.52 (below): a buffer with a VRAM copy is being freed
void gtvPump();                  // 6.52 (below): inside the frame, after the uploads: the copies asked for
std::vector<Deferred> g_deferred;
u32 g_frame = 0;

GpuTex g_white;
StreamStats g_stats;
// Fault state is indexed by entry kind and tile, not the lifetime of a
// resident TileExt. Eviction cannot accidentally reset a malformed entry.
std::unordered_map<uint64_t, terrain_guard::Retry> g_collisionRetry;
#ifdef W3D_PC_TEST
// Only the PC regression harness can schedule these deterministic faults.
// Atomics allow a worker to consume a read fault without touching main-thread state.
std::atomic<uint32_t> g_testReadKind{0}, g_testAllocKind{0};
std::atomic<unsigned> g_testReadCount{0}, g_testAllocCount{0};
bool g_testNormalAllocFail = false;
bool takeTestFault(std::atomic<unsigned>& count) {
    unsigned n = count.load();
    while (n && !count.compare_exchange_weak(n,n-1)) {}
    return n != 0;
}
#endif
bool collisionTestAllocFault(JobKind kind) {
#ifdef W3D_PC_TEST
    return g_testAllocKind.load() == uint32_t(kind) && takeTestFault(g_testAllocCount);
#else
    (void)kind;
    return false;
#endif
}
void freeColl(uint8_t* p, bool linear) {
    if (g_collisionReserve.release(p)) {
        g_stats.physicsReserveUsed = g_collisionReserve.used();
        return;
    }
    if (linear) linearFree(p);
    else free(p);
}
uint32_t physicsPrimaryTile() {
    if (!g_havePhysicsFeet || !g_worldWanted) return UINT32_MAX;
    const int tx=int(floorf(32.0f-g_physicsFeet[1]/kTileSize)), ty=int(floorf(32.0f-g_physicsFeet[0]/kTileSize));
    return tx>=0 && tx<64 && ty>=0 && ty<64 ? w3d_tile_id(tx,ty) : UINT32_MAX;
}
// Prefetch must not eat the reservation for the actual tile underfoot
// while its TERR is still being read (COLL is requested after publication).
uint64_t primaryPayloadNeeded() {
    const uint32_t id=physicsPrimaryTile();
    if (id==UINT32_MAX || !g_index) return 0;
    const TileExt* tile = g_liveTiles[id];
    uint64_t bytes=0;
    auto need=[&](uint32_t type) {
        if (const W3dEntry* e=g_index->find(type,id)) bytes+=terrain_guard::CollisionReserve::round(e->size);
    };
    if (!tile || (!tile->grnd && !tile->grndRead)) need(W3D_ENTRY_GROUND);
    if (!tile || (!tile->liq && !tile->liqRead)) need(W3D_ENTRY_LIQUID);
    if (!tile || (!tile->coll && !tile->collLoad)) need(W3D_ENTRY_COLLISION);
    return bytes;
}
uint8_t* allocateCollisionPayload(JobKind kind, uint32_t bytes, uint32_t tile, bool pinned, bool& linear) {
    linear = false;
    if (collisionTestAllocFault(kind)) return nullptr; // test full allocation failure, including reserve
    uint8_t* buf = nullptr;
#ifdef W3D_PC_TEST
    if (!g_testNormalAllocFail)
#endif
    {
        if (kind != JobKind::Collision) buf = (uint8_t*)malloc(bytes);
        else {
            const uint32_t freeHeap = heapFreeNow();
            if (bytes <= freeHeap && freeHeap - bytes > kCollHeapReserve) buf = (uint8_t*)malloc(bytes);
            if (!buf) { buf = (uint8_t*)linearAlloc(bytes); linear = true; ++g_stats.collHeapMiss; }
        }
    }
    if (!buf && pinned) {
        const uint64_t protectedBytes=tile==physicsPrimaryTile() ? 0 : primaryPayloadNeeded();
        if (uint64_t(g_collisionReserve.capacity()-g_collisionReserve.used()) >=
            protectedBytes + terrain_guard::CollisionReserve::round(bytes))
            buf = g_collisionReserve.acquire(bytes);
        if (buf) {
            linear = true; // backed by the linear heap; freeColl recognizes the suballocation
            ++g_stats.physicsReserveHits;
            g_stats.physicsReserveUsed = g_collisionReserve.used();
        } else ++g_stats.physicsReserveMisses;
    }
    return buf;
}

uint64_t collisionRetryKey(JobKind kind, uint32_t tile) {
    return (uint64_t(kind) << 32) | tile;
}
bool collisionRetryAllowed(JobKind kind, uint32_t tile, uint32_t now) {
    const auto it = g_collisionRetry.find(collisionRetryKey(kind, tile));
    return it == g_collisionRetry.end() || it->second.allowed(now);
}
void collisionFailed(JobKind kind, uint32_t tile, w3d_integrity::Error error, bool allocation = false) {
    const bool malformed = error != w3d_integrity::Error::None;
    g_collisionRetry[collisionRetryKey(kind, tile)].fail(streamerNowMs(), malformed);
    if (malformed) ++g_stats.integrityRejected;
    else if (allocation) ++g_stats.integrityAllocFailed;
    else ++g_stats.integrityReadFailed;
    g_stats.integrityLastTile = tile;
    g_stats.integrityLastKind = static_cast<uint32_t>(kind);
    g_stats.integrityLastError = static_cast<uint32_t>(error);
}
void collisionPublished(JobKind kind, uint32_t tile) {
    g_collisionRetry.erase(collisionRetryKey(kind, tile));
}
void collisionComplete(const Job* j) {
    if (j->ok) collisionPublished(j->kind, j->tileId);
    else if (j->attempted) collisionFailed(j->kind, j->tileId, j->integrity);
}

// ------------------------------------------------------------------ IO side
void buildHeightField(Tile* t) {
    const W3dTerrainHeader* th = (const W3dTerrainHeader*)t->terr;
    t->height.assign(kHeightN * kHeightN, -1e9f);
    const W3dTerrainVertex* v = (const W3dTerrainVertex*)(t->terr + th->offVertices);
    for (u32 i = 0; i < th->vertexCount; ++i) {
        float x = v[i].x * th->posScale[0] + th->posOffset[0];
        float y = v[i].y * th->posScale[1] + th->posOffset[1];
        float z = v[i].z * th->posScale[2] + th->posOffset[2];
        int cx = (int)lroundf(x / kTileSize * (kHeightN - 1)), cy = (int)lroundf(y / kTileSize * (kHeightN - 1));
        cx = std::clamp(cx, 0, kHeightN - 1);
        cy = std::clamp(cy, 0, kHeightN - 1);
        float& h = t->height[cy * kHeightN + cx];
        h = std::max(h, z);
    }
    // Coarser grids / holes leave gaps: fill from neighbours.
    for (int pass = 0; pass < 8; ++pass) {
        bool gaps = false;
        for (int y = 0; y < kHeightN; ++y)
            for (int x = 0; x < kHeightN; ++x) {
                float& h = t->height[y * kHeightN + x];
                if (h > -1e8f) continue;
                gaps = true;
                static const int d[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
                for (auto& o : d) {
                    int nx = x + o[0], ny = y + o[1];
                    if (nx >= 0 && ny >= 0 && nx < kHeightN && ny < kHeightN && t->height[ny * kHeightN + nx] > -1e8f) {
                        h = t->height[ny * kHeightN + nx];
                        break;
                    }
                }
            }
        if (!gaps) break;
    }
    // 6.17: which sample points the drawn ground (LOD 0) covers; the rest are in holes
    t->covered.assign(kHeightN * kHeightN, 0);
    const W3dTerrainBatch* b = (const W3dTerrainBatch*)(t->terr + th->offBatches);
    const uint16_t* idx = (const uint16_t*)(t->terr + th->offIndices);
    const float sc = (kHeightN - 1) / kTileSize;
    for (u32 bi = 0; bi < th->batchCount; ++bi)
        for (u32 k = b[bi].firstIndex[0]; k + 2 < b[bi].firstIndex[0] + b[bi].indexCount[0]; k += 3) {
            float px[3], py[3];
            bool bad = false;
            for (int c = 0; c < 3; ++c) {
                const u32 vi = idx[k + c];
                if (vi >= th->vertexCount) { bad = true; break; }
                px[c] = (v[vi].x * th->posScale[0] + th->posOffset[0]) * sc;
                py[c] = (v[vi].y * th->posScale[1] + th->posOffset[1]) * sc;
            }
            if (bad) continue;
            const float den = (py[1] - py[2]) * (px[0] - px[2]) + (px[2] - px[1]) * (py[0] - py[2]);
            if (fabsf(den) < 1e-6f) continue;   // a vertical skirt
            const int x0 = std::max(0, (int)floorf(std::min({px[0], px[1], px[2]}) - 0.01f));
            const int x1 = std::min(kHeightN - 1, (int)ceilf(std::max({px[0], px[1], px[2]}) + 0.01f));
            const int y0 = std::max(0, (int)floorf(std::min({py[0], py[1], py[2]}) - 0.01f));
            const int y1 = std::min(kHeightN - 1, (int)ceilf(std::max({py[0], py[1], py[2]}) + 0.01f));
            for (int y = y0; y <= y1; ++y)
                for (int x = x0; x <= x1; ++x) {
                    const float w0 = ((py[1] - py[2]) * (x - px[2]) + (px[2] - px[1]) * (y - py[2])) / den;
                    const float w1 = ((py[2] - py[0]) * (x - px[2]) + (px[0] - px[2]) * (y - py[2])) / den;
                    const float eps = -0.02f;   // (edges and corners count: neighbouring triangles leave no cracks)
                    if (w0 >= eps && w1 >= eps && 1.0f - w0 - w1 >= eps) t->covered[y * kHeightN + x] = 1;
                }
        }
}

// Stage 6.13: a terrain batch's LOD 2 may cover less ground than its LOD 1 (older packs: a 16-yd block touching a hole was
// dropped whole): such a batch is drawn no coarser than the finer level. 6.30: and the regions the LOD is picked by.
void terrainLodCaps(Tile* t) {
    const W3dTerrainHeader* th = (const W3dTerrainHeader*)t->terr;
    t->batchMaxLod.assign(th->batchCount, W3D_TERRAIN_LODS - 1);
    t->batchRegion.assign(th->batchCount, 0);
    w3d_terrain_batch_max_lod(t->terr, t->batchMaxLod.data());
    w3d_terrain_regions(t->terr, t->batchMaxLod.data(), t->batchRegion.data(), t->regions);
}

void finishJob(Job* j, u64 t1);
void runJob(Job* j, int worker = 0) {
    (void)worker;
    const int f = j->file < PackIndex::kMaxFiles ? g_ioFiles[j->file] : -1;
    const u64 t0 = svcGetSystemTick();
    j->ok = readExact(f, j->offset, j->dst, j->size);
#ifdef W3D_PC_TEST
    pcTestIoDelay(j->file, j->offset, j->size);
#endif
    const u64 t1 = svcGetSystemTick();
    j->readUs = (uint32_t)(ticksToMs(t1 - t0) * 1000.0);
    finishJob(j, t1);
}

// The part of a job after its read: cache flush, the terrain's height field.
void finishJob(Job* j, u64 t1) {
    j->attempted = true;
#ifdef W3D_PC_TEST
    if (j->ok && g_testReadKind.load() == uint32_t(j->kind) && takeTestFault(g_testReadCount)) j->ok = false;
#endif
    // Both individual and glued reads take this path, before any consumer
    // can dereference the blob. Worker only uses immutable job metadata.
    if (j->ok) {
        if (j->kind == JobKind::Terrain) j->integrity = w3d_integrity::terrain(j->dst,j->size,j->tileId);
        else if (j->kind == JobKind::Ground) j->integrity = w3d_integrity::ground(j->dst,j->size,j->tileId);
        else if (j->kind == JobKind::Liquid) j->integrity = w3d_integrity::liquid(j->dst,j->size,j->tileId);
        else if (j->kind == JobKind::Collision) j->integrity = w3d_integrity::collision(j->dst,j->size,j->tileId);
        else if (j->kind == JobKind::Model) j->integrity = w3d_integrity::model(j->dst,j->size);
        else if (j->kind == JobKind::Water) j->integrity = w3d_integrity::water(j->dst,j->size,j->tileId);
        else if (j->kind == JobKind::Texture) j->integrity = w3d_integrity::texture(j->dst,j->size);
        if (j->integrity != w3d_integrity::Error::None) j->ok = false;
    }
    if (j->ok && j->kind != JobKind::Placement && j->kind != JobKind::Collision && j->kind != JobKind::Display &&
        j->kind != JobKind::CharInfo && j->kind != JobKind::CharImg && j->kind != JobKind::Item &&
        j->kind != JobKind::Liquid && j->kind != JobKind::Ground && j->kind != JobKind::Grass && j->kind != JobKind::Nav) {   // CPU-only data needs no flush
        // Write the data back from THIS core's L1 cache: ARM11 MPCore cache
        // maintenance is per-core, and the GPU/GX engine read memory directly,
        // so a flush issued later on the main core may not see these lines.
        svcFlushProcessDataCache(CUR_PROCESS_HANDLE, (u32)(uintptr_t)j->dst, j->size);
    }
    if (j->ok && j->kind == JobKind::Terrain) {
        buildHeightField((Tile*)j->owner);
        terrainLodCaps((Tile*)j->owner);
    }
    j->cpuUs = (uint32_t)(ticksToMs(svcGetSystemTick() - t1) * 1000.0);
}

// WoWVita: reads that lie close together in one file go as one read. A memory card pays ~2.5 ms a read and reads
// ~11 MB/s, and the queue holds hundreds of 5-40 KB reads (textures, models of a tile next to each other in the pack):
// one read of their span costs a little more data for far fewer requests. g_lock held. j: the most wanted job, taken.
constexpr uint32_t kGlueGap = 48 * 1024, kGlueSpan = 1024 * 1024;
void takeNeighbours(Job* j, std::vector<Job*>& batch) {
    batch.clear();
    batch.push_back(j);
#if defined(W3D_COMPAT) && defined(W3D_IO_FAST)
    if (!g_ioGlue) return;
    reads::neighbours(j,g_requests,batch,kGlueGap,kGlueSpan);
#endif
}

void runBatch(std::vector<Job*>& batch, int worker) {
    if (batch.size() == 1) { runJob(batch[0], worker); return; }
    uint32_t lo = UINT32_MAX, hi = 0;
    for (Job* j : batch) { lo = std::min(lo, j->offset); hi = std::max(hi, j->offset + j->size); }
    static IoBuffer bufs[kWorkers];   // (one per worker; no thread_local on the Vita)
    IoBuffer& buf = bufs[worker];
    if (!buf.allocate(hi - lo)) {   // no memory for the one big read: the small ones go straight to their places
        for (Job* j : batch) runJob(j, worker);
        return;
    }
    const int file = batch[0]->file;
    const int f = file < PackIndex::kMaxFiles ? g_ioFiles[file] : -1;
    const u64 t0 = svcGetSystemTick();
    const bool ok = readExact(f, lo, buf.data(), hi - lo);
    const u64 t1 = svcGetSystemTick();
    const uint32_t us = (uint32_t)(ticksToMs(t1 - t0) * 1000.0 / batch.size());
    g_ioGluedJobs.fetch_add((uint32_t)batch.size(), std::memory_order_relaxed);
    for (Job* j : batch) {
        j->ok = ok;
        if (ok) memcpy(j->dst, buf.data() + (j->offset - lo), j->size);
        j->readUs = us;
        finishJob(j, svcGetSystemTick());
    }
    if (buf.capacity() > 4 * kGlueSpan) buf.release();
}

void workerLoop(int worker, LightEvent* wake) {
#ifndef W3D_PC_TEST
    crashInstall();   // 6.31: crash.txt if this thread crashes
#endif
    std::vector<Job*> batch;
    while (!g_quit) {
        LightEvent_Wait(wake);
        for (;;) {
            LightLock_Lock(&g_lock);
            Job* j = nullptr;
            if (!g_requests.empty()) { j = g_requests.back(); g_requests.pop_back(); }
            if (j && !g_quit) takeNeighbours(j, batch);
            LightLock_Unlock(&g_lock);
            if (!j) break;
            if (g_quit) {   // hand it back unrun so shutdown can free it
                LightLock_Lock(&g_lock);
                g_done.push_back(j);
                LightLock_Unlock(&g_lock);
                break;
            }
            runBatch(batch, worker);
            LightLock_Lock(&g_lock);
            for (Job* k : batch) g_done.push_back(k);
            LightLock_Unlock(&g_lock);
        }
    }
}
void workerMain(void*) { workerLoop(0, &g_wake); }
void workerMain2(void*) { workerLoop(1, &g_wake2); }

// 'e' must be an entry of g_index (its file comes from its position there); sizeOverride reads less than the entry holds.
void submit(JobKind kind, const W3dEntry* e, uint8_t* dst, void* owner, uint32_t sizeOverride = 0) {
    Job* j = new Job{kind, (uint8_t)g_index->fileIndex(e), e->offset, sizeOverride ? sizeOverride : e->size, dst, owner};
    j->tileId = e->id;
    memcpy(j->anchor, g_anchor.p, sizeof j->anchor);
    j->cls = g_anchor.cls;
    j->key = readKey(j->anchor, j->cls);
    // an idle worker starts at once; otherwise the read joins the queue at the next sort (scheduleJobs)
    LightLock_Lock(&g_lock);
    const bool idle = g_requests.empty();
    if (idle) g_requests.push_back(j);
    LightLock_Unlock(&g_lock);
    if (!idle) { g_incoming.push_back(j); return; }
    if (g_thread) wakeWorkers();
}

void deferFree(FreeKind k, void* p, int slot = -1) { g_deferred.push_back({k, p, slot, g_frame}); }

// perf log: an allocation that failed - what was asked and how much linear memory was free then (much free and still a
// failure = the heap is fragmented)
void noteOom(uint32_t& counter, uint32_t size) {
    ++counter;
    g_stats.oomLastSize = size;
    g_stats.oomLastFree = linearSpaceFree();
}

// ------------------------------------------------------------------ assets
GpuTex* acquireTex(uint32_t id) {
    auto it = g_tex.find(id);
    if (it != g_tex.end()) {
        GpuTex* t = it->second;
        t->refs++;
        if (readKey(g_anchor.p, g_anchor.cls) < readKey(t->anchor, t->cls)) {   // a nearer user: uploaded sooner
            memcpy(t->anchor, g_anchor.p, sizeof t->anchor);
            t->cls = g_anchor.cls;
        }
        return t;
    }
    const W3dEntry* e = g_index->find(W3D_ENTRY_TEXTURE, id);
    if (!e) { ++g_stats.texNotInPack; return &g_white; }
    // The largest texture the converter writes (2048x2048, every mip) is
    // under 12 MB; a bigger entry is not a texture, and allocating it would
    // only fail and retry forever. White for good.
    if (e->size > (16u << 20)) { ++g_stats.badTextures; return &g_white; }
    GpuTex* t = new GpuTex;
    t->id = id;
    t->refs = 1;
    memcpy(t->anchor, g_anchor.p, sizeof t->anchor);
    t->cls = g_anchor.cls;
    t->stagingSize = e->size;
    g_tex[id] = t;
    t->staging = (uint8_t*)linearAlloc(e->size);
    if (!t->staging) {   // no linear memory now: white until a retry finds some (never white for good)
        noteOom(g_stats.oomStaging, e->size);
        t->tex = g_white.tex;
        t->bytes = 0;
        t->state = AssetState::Ready;
        t->retry = true;
        g_retry.push_back(t);
        ++g_stats.texOomTotal;
        return t;
    }
    submit(JobKind::Texture, e, t->staging, t);
    return t;
}

void destroyTexNow(GpuTex* t) {
    if (t->retry) {
        g_retry.erase(std::remove(g_retry.begin(), g_retry.end(), t), g_retry.end());
        t->retry = false;
    }
    if (t->staging) linearFree(t->staging);
    t->staging = nullptr;
    if (t->state == AssetState::Ready) {
        (t->vram ? g_stats.texVram : g_stats.texLinear) -= t->bytes;
        deferFree(FreeKind::Texture, t);   // GPU may still sample it this frame
    } else {
        delete t;
    }
}

void releaseTex(GpuTex* t) {
    if (t == &g_white) return;
    if (--t->refs > 0) return;
    g_tex.erase(t->id);
    if (t->state == AssetState::Loading) return;   // freed when its job completes
    if (t->state == AssetState::Uploading) {
        g_uploads.erase(std::remove(g_uploads.begin(), g_uploads.end(), t), g_uploads.end());
    }
    destroyTexNow(t);
}

Model* acquireModel(uint32_t id) {
    auto it = g_models.find(id);
    if (it != g_models.end()) {
        Model* m = it->second;
        m->refs++;
        if (readKey(g_anchor.p, g_anchor.cls) < readKey(m->anchor, m->cls)) {   // a nearer placement
            memcpy(m->anchor, g_anchor.p, sizeof m->anchor);
            m->cls = g_anchor.cls;
        }
        return m;
    }
    const W3dEntry* e = g_index->find(W3D_ENTRY_MODEL, id);
    if (!e) return nullptr;
    Model* m = new Model;
    m->id = id;
    m->refs = 1;
    memcpy(m->anchor, g_anchor.p, sizeof m->anchor);
    m->cls = g_anchor.cls;
    m->size = e->size;
    m->blob = (uint8_t*)linearAlloc(e->size);
    if (!m->blob) { noteOom(g_stats.oomModel, e->size); delete m; return nullptr; }   // (not retried: missing until the tile reloads)
    g_models[id] = m;
    submit(JobKind::Model, e, m->blob, m);
    return m;
}

std::vector<Model*> g_waitingModels;   // read, textures not all in yet (stage 5.30: drawn once they are)

void destroyModelNow(Model* m) {
    if (m->fx) fxForgetModel(m);   // its particles point into the blob and at its textures
    if (!m->drawable) g_waitingModels.erase(std::remove(g_waitingModels.begin(), g_waitingModels.end(), m), g_waitingModels.end());
    for (GpuTex* t : m->tex) releaseTex(t);
    m->tex.clear();
    g_stats.geomBytes -= m->size;
    gtvForget(m->blob);   // 6.52
    deferFree(FreeKind::Linear, m->blob);
    deferFree(FreeKind::ModelStruct, m);
}

void releaseModel(Model* m) {
    if (--m->refs > 0) return;
    g_models.erase(m->id);
    if (m->state == AssetState::Loading) return;   // freed when its job completes
    destroyModelNow(m);
}

// ------------------------------------------------------------------ creatures
CreatureModel* acquireCreatureModel(uint32_t id) {
    auto it = g_cmodels.find(id);
    if (it != g_cmodels.end()) {
        if (it->second->state != AssetState::Ready || it->second->h) { it->second->refs++; return it->second; }
        g_cmodels.erase(it);   // its read failed: read anew (the old one goes with its last user)
    }
    const W3dEntry* e = g_index->find(W3D_ENTRY_CREATURE, id);
    if (!e) return nullptr;
    CreatureModel* m = new CreatureModel;
    static uint64_t serial = 0;  // model acquisition is on the main thread
    m->loadSerial = ++serial;
    m->id = id;
    m->refs = 1;
    m->size = e->size;
    m->blob = (uint8_t*)linearAlloc(e->size);
    if (!m->blob) { noteOom(g_stats.oomCreature, e->size); delete m; return nullptr; }
    g_cmodels[id] = m;
    submit(JobKind::Creature, e, m->blob, m);
    return m;
}

void destroyCreatureModelNow(CreatureModel* m) {
    if (m->fx) fxForgetModel(m);   // (6.13) its particles point into the blob and at its textures
    for (GpuTex* t : m->fxTex) if (t) releaseTex(t);
    m->fxTex.clear();
    for (GpuTex* t : m->slotTex) if (t) releaseTex(t);
    m->slotTex.clear();
    g_stats.geomBytes -= m->size;
    deferFree(FreeKind::Linear, m->blob);
    deferFree(FreeKind::CreatureStruct, m);
}

void releaseCreatureModel(CreatureModel* m) {
    if (--m->refs > 0) return;
    if (auto it = g_cmodels.find(m->id); it != g_cmodels.end() && it->second == m) g_cmodels.erase(it);
    if (m->state == AssetState::Loading) return;   // freed when its job completes
    destroyCreatureModelNow(m);
}

void destroyDisplayNow(CreatureDisplay* d) {
    for (int k = 0; k < 6; ++k) {
        GpuTex*& t = d->tex[k];
        if (!t) continue;
        if (d->look && k == 3 && t != &g_white) destroyTexNow(t);   // composited body: owned by this display
        else releaseTex(t);
        t = nullptr;
    }
    if (d->model) releaseCreatureModel(d->model);
    d->model = nullptr;
    deferFree(FreeKind::DisplayStruct, d);   // the renderer may still hold it this frame
}

// ------------------------------------------------------------------ players
}  // namespace
struct PlayerBuild {
    W3dLook look;
    CharInfo* chr = nullptr;
    bool resolved = false;
    CharImg* layers[7] = {};
    uint16_t scalp = 1, f100 = 101, f200 = 201, f300 = 301;   // geoset choices (applied once the model is in)
    // worn armour (stage 5.19): the ITEM entries of the body slots, then their texture layers and geosets
    ItemDisplay* items[W3D_BODY_EQ] = {};
    bool itemsResolved = false;
    W3dEquipGeo eqGeo{};
    std::vector<CharImg*> eqLayers;
};
namespace {

CharInfo* acquireCharInfo(uint32_t id) {
    auto it = g_chars.find(id);
    if (it != g_chars.end()) return it->second;
    const W3dEntry* e = g_index->find(W3D_ENTRY_CHARACTER, id);
    if (!e) return nullptr;
    CharInfo* c = new CharInfo;
    c->id = id;
    c->size = e->size;
    c->blob = (uint8_t*)malloc(e->size);
    if (!c->blob) { delete c; return nullptr; }
    g_chars[id] = c;
    submit(JobKind::CharInfo, e, c->blob, c);
    return c;
}

CharImg* acquireCharImg(uint32_t id) {
    auto it = g_charImgs.find(id);
    if (it != g_charImgs.end()) { it->second->refs++; return it->second; }
    const W3dEntry* e = g_index->find(W3D_ENTRY_CHARIMG, id);
    if (!e) return nullptr;
    CharImg* c = new CharImg;
    c->id = id;
    c->refs = 1;
    c->size = e->size;
    c->data = (uint8_t*)malloc(e->size);
    if (!c->data) { delete c; return nullptr; }
    g_charImgs[id] = c;
    submit(JobKind::CharImg, e, c->data, c);
    return c;
}

void releaseCharImg(CharImg* c) {
    if (--c->refs > 0) return;
    g_charImgs.erase(c->id);
    if (c->state == AssetState::Loading) return;   // freed when its job completes
    free(c->data);
    delete c;
}

ItemDisplay* acquireItem(uint32_t id) {
    if (!id) return nullptr;
    auto it = g_items.find(id);
    if (it != g_items.end()) { it->second->refs++; return it->second; }
    const W3dEntry* e = g_index->find(W3D_ENTRY_ITEM, id);
    if (!e || !w3d_item_valid(nullptr, e->size)) return nullptr;
    ItemDisplay* d = new ItemDisplay;
    d->id = id;
    d->refs = 1;
    memset(&d->d, 0, sizeof d->d);
    g_items[id] = d;
    // (a copy of the entry would lose its file: the pool parts are other files than the map pack)
    submit(JobKind::Item, e, (uint8_t*)&d->d, d, sizeof(W3dItemDisplay));   // later versions may append fields
    return d;
}

void releaseItem(ItemDisplay* d) {
    if (!d || --d->refs > 0) return;
    g_items.erase(d->id);
    if (d->state == AssetState::Loading) return;   // freed when its job completes
    delete d;
}

void dropBuild(CreatureDisplay* d) {
    if (!d->build) return;
    for (CharImg*& l : d->build->layers) if (l) { releaseCharImg(l); l = nullptr; }
    for (CharImg*& l : d->build->eqLayers) if (l) { releaseCharImg(l); l = nullptr; }
    for (ItemDisplay*& it : d->build->items) if (it) { releaseItem(it); it = nullptr; }
    delete d->build;
    d->build = nullptr;
    g_pendingPlayers.erase(std::remove(g_pendingPlayers.begin(), g_pendingPlayers.end(), d), g_pendingPlayers.end());
}

void failPlayer(CreatureDisplay* d) {
    d->failed = true;
    d->state = AssetState::Ready;
    dropBuild(d);
}

// Body texture of one player: composite the layers, upload as a 128x128 RGB565 texture.
GpuTex* compositeBody(const PlayerBuild* b) {
    const int A = W3D_CHAR_ATLAS;
    const uint8_t* L[7 + W3D_MAX_EQ_LAYERS];
    int n = 0;
    for (int k = 0; k < 7; ++k) L[n++] = (b->layers[k] && b->layers[k]->ok) ? b->layers[k]->data : nullptr;
    for (const CharImg* c : b->eqLayers)
        if (c && c->ok && n < 7 + W3D_MAX_EQ_LAYERS) L[n++] = c->data;
    uint16_t* staging = (uint16_t*)linearAlloc(A * A * 2);
    if (!staging) { noteOom(g_stats.oomStaging, A * A * 2); return &g_white; }
    w3d_char_composite(L, n, g_charRgb, staging);
    GSPGPU_FlushDataCache(staging, A * A * 2);
    GpuTex* t = new GpuTex;
    t->refs = 1;
    C3D_TexInitParams p{};
    p.width = A;
    p.height = A;
    p.maxLevel = 0;
    p.format = GPU_RGB565;
    p.type = GPU_TEX_2D;
    p.onVram = vramRoomFor(A * A * 2);   // 6.43: never the last bytes of VRAM (vram_guard.hpp)
    t->vram = p.onVram && C3D_TexInitWithParams(&t->tex, NULL, p);
    bool ok = t->vram;
    if (!ok) { p.onVram = false; ok = C3D_TexInitWithParams(&t->tex, NULL, p); }
    if (!ok) noteOom(g_stats.oomUpload, A * A * 2);
    else if (!t->vram) { ++g_stats.texVramMiss; g_stats.texVramMissBytes += A * A * 2; }
    if (ok) {
        C3D_TexLoadImage(&t->tex, staging, GPU_TEXFACE_2D, 0);
        C3D_TexFlush(&t->tex);   // in linear memory the copy is a memcpy: still in the CPU cache (see tryUpload)
        #if defined(W3D_COMPAT)
    C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR);
#else
    C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_NEAREST);
#endif
        C3D_TexSetWrap(&t->tex, GPU_REPEAT, GPU_REPEAT);
        t->bytes = A * A * 2;
        (t->vram ? g_stats.texVram : g_stats.texLinear) += t->bytes;
    } else {
        t->tex = g_white.tex;
        t->bytes = 0;
    }
    deferFree(FreeKind::Linear, staging);   // (inside a frame the GX copy runs later)
    t->state = AssetState::Ready;
    return t;
}

// Advances pending player displays: CHRS -> resolve the look -> model, hair, layers ->
// geosets + composite (at most one composite per frame: ~16k texels of blending on the CPU).
void pumpPlayers() {
    bool composed = false;
    for (CreatureDisplay* d : std::vector<CreatureDisplay*>(g_pendingPlayers)) {
        PlayerBuild* b = d->build;
        if (!b->chr || b->chr->state != AssetState::Ready) {
            if (!b->chr) failPlayer(d);
            continue;
        }
        if (!b->chr->ok) { failPlayer(d); continue; }
        if (!b->resolved) {
            const W3dCharHeader* h = w3d_char(b->chr->blob);
            W3dCharResolved r;
            w3d_char_resolve(b->chr->blob, &b->look, &r);
            d->d = W3dDisplay{};
            d->d.modelId = h->modelId;
            d->d.scale = h->scale > 0 ? h->scale : 1.0f;
            d->model = acquireCreatureModel(h->modelId);
            if (!d->model) { failPlayer(d); continue; }
            if (r.hairTex) { d->d.tex[4] = r.hairTex; d->tex[4] = acquireTex(r.hairTex); }
            for (int k = 0; k < 7; ++k)
                if (r.layers[k]) b->layers[k] = acquireCharImg(r.layers[k]);
            // geosets need the model's submesh list: chosen once it is resident
            b->scalp = r.scalp; b->f100 = r.f100; b->f200 = r.f200; b->f300 = r.f300;
            for (int k = 0; k < W3D_BODY_EQ; ++k) b->items[k] = acquireItem(d->eq[k]);
            b->resolved = true;
        }
        if (!b->itemsResolved) {   // worn armour: wait for the ITEM entries, then take their layers, geosets, cloak
            bool itemWait = false;
            for (ItemDisplay* it : b->items) itemWait |= it && it->state != AssetState::Ready;
            if (itemWait) continue;
            const W3dItemDisplay* worn[W3D_EQ_SLOTS] = {};
            for (int k = 0; k < W3D_BODY_EQ; ++k)
                if (b->items[k] && b->items[k]->ok) worn[W3D_BODY_EQ_SLOTS[k]] = &b->items[k]->d;
            W3dEquipResolved er;
            w3d_equip_resolve(worn, b->look.sex, &er);
            b->eqGeo = er.geo;
            if (er.hideHair) b->scalp = 1;
            if (er.capeTex) d->tex[5] = acquireTex(er.capeTex);
            for (int k = 0; k < er.layerCount; ++k)
                if (CharImg* c = acquireCharImg(er.layers[k])) b->eqLayers.push_back(c);
            b->itemsResolved = true;
        }
        if (d->model->state != AssetState::Ready) continue;
        bool wait = false;
        for (CharImg* l : b->layers) wait |= l && l->state != AssetState::Ready;
        for (CharImg* l : b->eqLayers) wait |= l->state != AssetState::Ready;
        if (wait || composed) continue;
        if (!d->model->h) { failPlayer(d); continue; }
        const W3dSkinSubmesh* sm = (const W3dSkinSubmesh*)(d->model->blob + d->model->h->offSubmeshes);
        std::vector<uint16_t> all;
        for (u32 i = 0; i < d->model->h->submeshCount; ++i) all.push_back(sm[i].geoset);
        d->d.geosetCount = (uint16_t)w3d_humanoid_geosets(all.data(), (int)all.size(), b->look.race, b->scalp, b->f100,
                                                          b->f200, b->f300, &b->eqGeo, d->d.geosets, W3D_DISPLAY_GEOSETS);
        if (b->look.race==5 && b->look.sex==1) {
            const uint16_t repaired=character_legs::repair(*d->model->h,d->model->blob,b->eqGeo,
                d->d.geosets,d->d.geosetCount,W3D_DISPLAY_GEOSETS);
#ifndef W3D_PC_TEST
            char selected[192]{}, available[256]{};
            size_t sn=0,an=0;
            for(unsigned i=0;i<d->d.geosetCount && sn+8<sizeof selected;++i)
                sn+=std::snprintf(selected+sn,sizeof selected-sn," %u",d->d.geosets[i]);
            std::sort(all.begin(),all.end());all.erase(std::unique(all.begin(),all.end()),all.end());
            for(uint16_t id:all)if(an+8<sizeof available)
                an+=std::snprintf(available+an,sizeof available-an," %u",id);
            perf::event("undead female model %u leg repair %u; selected:%s available:%s",d->model->id,repaired,selected,available);
#else
            (void)repaired;
#endif
        }
        d->tex[3] = compositeBody(b);
        composed = true;
        g_stats.composites++;
        d->state = AssetState::Ready;
        dropBuild(d);
    }
}

// ------------------------------------------------------------------ tiles
void finishTileRelease(TileExt* t) {
    unindexTile(t);
    g_localLights.detach(t->localLightIds);
    g_stats.bldgClosed -= t->bldgsClosed;   // (stage 6.11)
    for (GpuTex* x : t->ttex) releaseTex(x);
    for (GpuTex* x : t->wtex) releaseTex(x);
    for (Model* m : t->models) releaseModel(m);
    if (t->slot >= 0) {
        g_stats.geomBytes -= g_slotSize;
        deferFree(FreeKind::Slot, nullptr, t->slot);
    }
    if (t->water) {
        g_stats.geomBytes -= t->waterSize;
        deferFree(FreeKind::Linear, t->water);
    }
    for (Tile::StaticBatch& b : t->sbatches) {   // 6.44: the merged doodads' buffers (the GPU may still read them this frame)
        gtvForget(b.v);   // 6.52
        gtvForget(b.idx);
        if (b.rgba) deferFree(FreeKind::Linear, b.rgba);
        if (b.v) deferFree(FreeKind::Linear, b.v);
        if (b.idx) deferFree(FreeKind::Linear, b.idx);
    }
    t->sbatches.clear();
    if (t->plcm) free(t->plcm);
    if (t->liq) { freeColl(t->liq,false); t->liq = nullptr; }
    if (t->grnd) { freeColl(t->grnd,false); t->grnd = nullptr; }
    freeColl(t->grndRead,false);
    freeColl(t->liqRead,false);
    if (t->grass) { free(t->grass); t->grass = nullptr; }
    if (t->nav) { free(t->nav); t->nav = nullptr; }
    if (t->coll) { freeColl(t->coll, t->collLinear); g_stats.collBytes -= t->collSize; t->coll = nullptr; }
    if (t->collLoad) t->collLoad->tile = nullptr;   // freed when the read completes
    g_tiles.erase(std::remove(g_tiles.begin(), g_tiles.end(), t), g_tiles.end());
    delete t;
}

void releaseTile(TileExt* t) {
    unindexTile(t);
    g_localLights.detach(t->localLightIds);
    t->doomed = true;
    t->state = TileState::Loading;   // drop out of the render list right away
    if (t->pendingJobs == 0) finishTileRelease(t);
}

void requestGround(TileExt* t, const W3dEntry* e) {
    if (!e || t->grnd || t->grndRead || !collisionRetryAllowed(JobKind::Ground,e->id,streamerNowMs())) return;
    // GRND is fixed-size; reject an invalid index size before allocating.
    if (e->size != w3d_integrity::groundSize) {
        collisionFailed(JobKind::Ground,e->id,w3d_integrity::Error::Header);
        return;
    }
    bool linear = false;
    t->grndRead = allocateCollisionPayload(JobKind::Ground,e->size,e->id,nearPhysics(t->tx,t->ty,kPhysicsKeep),linear);
    if (!t->grndRead) {
        collisionFailed(JobKind::Ground,e->id,w3d_integrity::Error::None,true);
        return;
    }
    t->grndSize = e->size;
    ++t->pendingJobs;
    submit(JobKind::Ground,e,t->grndRead,t);
}
void requestLiquid(TileExt* t,const W3dEntry* e) {
    if (!e || t->liq || t->liqRead || !collisionRetryAllowed(JobKind::Liquid,e->id,streamerNowMs())) return;
    if (e->size < sizeof(W3dLiquidHeader)) {
        collisionFailed(JobKind::Liquid,e->id,w3d_integrity::Error::Header);
        return;
    }
    bool linear = false;
    t->liqRead = allocateCollisionPayload(JobKind::Liquid,e->size,e->id,nearPhysics(t->tx,t->ty,kPhysicsKeep),linear);
    if (!t->liqRead) {
        collisionFailed(JobKind::Liquid,e->id,w3d_integrity::Error::None,true);
        return;
    }
    t->liqSize = e->size;
    ++t->pendingJobs;
    submit(JobKind::Liquid,e,t->liqRead,t);
}

bool requestTile(int tx, int ty) {
    if (g_freeSlots.empty() || !missingTile(tx,ty)) return false;
    const uint32_t id = w3d_tile_id(tx, ty);
    const W3dEntry* te = g_index->find(W3D_ENTRY_TERRAIN, id);
    if (!te || !collisionRetryAllowed(JobKind::Terrain,id,streamerNowMs())) return false;
    if (te->size < offsetof(W3dTerrainHeader,offTex2)) {
        collisionFailed(JobKind::Terrain,id,w3d_integrity::Error::Header);
        return false;
    }
    TileExt* t = new (std::nothrow) TileExt;
    if (!t) {
        collisionFailed(JobKind::Terrain,id,w3d_integrity::Error::None,true);
        return false;
    }
    t->tx = tx;
    t->ty = ty;
    t->groundEntry = g_index->find(W3D_ENTRY_GROUND, id);
    t->liquidEntry = g_index->find(W3D_ENTRY_LIQUID, id);
    t->collisionEntry = g_index->find(W3D_ENTRY_COLLISION, id);
    t->requestTick = svcGetSystemTick();
    t->slot = g_freeSlots.back();
    g_freeSlots.pop_back();
    t->terr = g_pool + (size_t)t->slot * g_slotSize;
    g_stats.geomBytes += g_slotSize;
    const float centre[3] = {(32.0f - ty - 0.5f) * kTileSize, (32.0f - tx - 0.5f) * kTileSize, g_cam[2]};
    AnchorScope as(centre, kClsTile);
    submit(JobKind::Terrain, te, t->terr, t);
    t->pendingJobs++;
    if (const W3dEntry* we = g_index->find(W3D_ENTRY_WATER, id)) {
        t->water = (uint8_t*)linearAlloc(we->size);
        if (!t->water) noteOom(g_stats.oomWater, we->size);
        if (t->water) {
            t->waterSize = we->size;
            g_stats.geomBytes += we->size;
            submit(JobKind::Water, we, t->water, t);
            t->pendingJobs++;
        }
    }
    requestLiquid(t,t->liquidEntry);
    // Exact ground is read with terrain; a transient failure retries near the player.
    requestGround(t,t->groundEntry);
    if (const W3dEntry* ne = g_navWanted ? g_index->find(W3D_ENTRY_NAV, id) : nullptr) {
        t->nav = (uint8_t*)malloc(ne->size);
        if (t->nav) {
            t->navSize = ne->size;
            submit(JobKind::Nav, ne, t->nav, t);
            t->pendingJobs++;
        }
    }
    if (const W3dEntry* gre = g_index->find(W3D_ENTRY_GRASS, id)) {   // WoWVita: the ground effects (grass), CPU-only
        t->grass = (uint8_t*)malloc(gre->size);
        if (t->grass) {
            t->grassSize = gre->size;
            submit(JobKind::Grass, gre, t->grass, t);
            t->pendingJobs++;
        }
    }
    if (const W3dEntry* pe = g_index->find(W3D_ENTRY_PLACEMENT, id)) {
        t->plcm = (uint8_t*)malloc(pe->size);
        if (t->plcm) {
            submit(JobKind::Placement, pe, t->plcm, t);
            t->pendingJobs++;
        }
    }
    g_tiles.push_back(t);
    g_liveTiles[id] = t;
    return true;
}

// Sun direction in model space (inverse of Rz * Ry * Rx).
void lightToModel(const float rot[3], float out[3]) {
    float v[3] = {W3D_SUN_X, W3D_SUN_Y, W3D_SUN_Z};
    float c, s, tmp;
    c = cosf(-rot[2]); s = sinf(-rot[2]);
    tmp = c * v[0] - s * v[1]; v[1] = s * v[0] + c * v[1]; v[0] = tmp;
    c = cosf(-rot[1]); s = sinf(-rot[1]);
    tmp = c * v[0] + s * v[2]; v[2] = -s * v[0] + c * v[2]; v[0] = tmp;
    c = cosf(-rot[0]); s = sinf(-rot[0]);
    tmp = c * v[1] - s * v[2]; v[2] = s * v[1] + c * v[2]; v[1] = tmp;
    out[0] = v[0]; out[1] = v[1]; out[2] = v[2];
}

// perf log: what the IO thread did, counted on the main thread when the read is collected (dropped reads never ran)
double g_ioMaxReadMs = 0;
void countIo(const Job* j) {
    if (!j->readUs && !j->cpuUs && !j->ok) return;   // dropped unread (scheduleJobs) or a read handed back at shutdown
    const int k = std::min((int)j->kind, kStreamJobKinds - 1);
    g_stats.ioReads++;
    g_stats.ioReadsKind[k]++;
    if (j->ok) { g_stats.ioBytes += j->size; g_stats.ioBytesKind[k] += j->size; } else g_stats.ioFails++;
    const double ms = j->readUs / 1000.0;
    g_stats.ioReadMs += ms;
    g_stats.ioReadMsKind[k] += ms;
    g_stats.ioCpuMs += j->cpuUs / 1000.0;
    g_ioMaxReadMs = std::max(g_ioMaxReadMs, ms);
}

// Stage 6.10: the tile's instances into a 4x4 grid by position (the grid spans their bounding box), each cell a contiguous
// range of t->instances with a bounding sphere of the positions; the radii are added by the renderer (Tile::Chunk).
void buildChunks(Tile* t) {
    t->chunks.clear();
    t->reach.clear();
    std::vector<Instance>& v = t->instances;
    if (v.empty()) return;
    constexpr int kN = 4;
    float lo[2] = {v[0].pos[0], v[0].pos[1]}, hi[2] = {lo[0], lo[1]};
    for (const Instance& in : v)
        for (int k = 0; k < 2; ++k) { lo[k] = std::min(lo[k], in.pos[k]); hi[k] = std::max(hi[k], in.pos[k]); }
    auto cell = [&](const Instance& in) {
        int c[2];
        for (int k = 0; k < 2; ++k) {
            const float w = hi[k] - lo[k];
            c[k] = w > 0 ? std::min(kN - 1, std::max(0, (int)((in.pos[k] - lo[k]) / w * kN))) : 0;
        }
        return c[1] * kN + c[0];
    };
    work::groupCells(v,cell);
    for (uint32_t i = 0; i < v.size();) {
        const int c = cell(v[i]);
        Tile::Chunk ch;
        ch.begin = i;
        float a[3] = {v[i].pos[0], v[i].pos[1], v[i].pos[2]}, b[3] = {a[0], a[1], a[2]};
        for (; i < v.size() && cell(v[i]) == c; ++i)
            for (int k = 0; k < 3; ++k) { a[k] = std::min(a[k], v[i].pos[k]); b[k] = std::max(b[k], v[i].pos[k]); }
        ch.end = i;
        float d2 = 0;
        for (int k = 0; k < 3; ++k) { ch.center[k] = (a[k] + b[k]) * 0.5f; d2 += (b[k] - a[k]) * (b[k] - a[k]); }
        ch.half = sqrtf(d2) * 0.5f;
        t->chunks.push_back(ch);
    }
}

// Stage 6.11: the groups of one WMO are written one after another (the converter: placeWmo), each with the WMO's turn and scale
// but its own position (the group's centre in the WMO's frame, bit-identical turns). A run of neighbouring placements with
// bit-equal rot / scale, at most kBldgSpan yards from the run's first, and at least two different models in it is taken for
// a building: probably (the doodads of the ADT might line up that way too; once a model is read, only its WMO groups count -
// updateBuildings). bldgOf[i] = the run's number (1-based), 0 = a lone model.
constexpr float kBldgSpan = 250.0f;
// 6.33: ownerOf[i] = the building whose doodad placement i is (0: none). The converter writes a tile's ADT doodads first, then
// every WMO: its groups, then its doodads (placeWmo) - so a lone placement after a building run is that WMO's doodad. It is
// given to the building run (of those since the first one) whose group centres' box, widened by kOwnerMargin, holds it,
// the latest such run first (a WMO spread over more than kBldgSpan is several runs). Shown only once that building is: before
// 6.33 Stormwind's trees and lamps stood in the air while the city's own floor (WMO groups) was still being read.
constexpr float kOwnerMargin = 40.0f;
void findBuildings(const W3dPlacement* p, uint32_t n, std::vector<uint16_t>& bldgOf, std::vector<uint16_t>& ownerOf, int firstId) {
    bldgOf.assign(n, 0);
    ownerOf.assign(n, 0);
    struct Run { uint16_t id; float lo[3], hi[3]; };
    std::vector<Run> runs;
    int id = firstId;
    for (uint32_t i = 0; i < n;) {
        uint32_t j = i + 1;
        bool distinct = false;
        while (j < n && memcmp(p[i].rot, p[j].rot, 3 * sizeof(float)) == 0 && p[i].scale == p[j].scale) {
            const float dx = p[j].pos[0] - p[i].pos[0], dy = p[j].pos[1] - p[i].pos[1], dz = p[j].pos[2] - p[i].pos[2];
            if (dx * dx + dy * dy + dz * dz > kBldgSpan * kBldgSpan) break;
            if (p[j].modelId != p[i].modelId) distinct = true;
            ++j;
        }
        if (distinct && id < 65535) {
            ++id;
            Run r;
            r.id = (uint16_t)id;
            for (int c = 0; c < 3; ++c) { r.lo[c] = p[i].pos[c]; r.hi[c] = p[i].pos[c]; }
            for (uint32_t k = i; k < j; ++k) {
                bldgOf[k] = (uint16_t)id;
                for (int c = 0; c < 3; ++c) { r.lo[c] = std::min(r.lo[c], p[k].pos[c]); r.hi[c] = std::max(r.hi[c], p[k].pos[c]); }
            }
            runs.push_back(r);
        } else if (!runs.empty()) {   // lone placements after a building: its doodads, probably
            for (uint32_t k = i; k < j; ++k)
                for (size_t q = runs.size(); q-- > 0;) {
                    const Run& r = runs[q];
                    bool in = true;
                    for (int c = 0; c < 3 && in; ++c) in = p[k].pos[c] >= r.lo[c] - kOwnerMargin && p[k].pos[c] <= r.hi[c] + kOwnerMargin;
                    if (in) { ownerOf[k] = r.id; break; }
                }
        }
        i = j;
    }
}

// After buildChunks has put the instances in their final order: the buildings' member lists.
void buildBuildings(Tile* t) {
    t->bldgs.clear();
    t->bldgsClosed = 0;
    uint16_t top = 0;
    for (const Instance& in : t->instances) top = std::max(top, in.bldg);
    t->bldgs.resize(top);
    for (uint32_t i = 0; i < t->instances.size(); ++i)
        if (t->instances[i].bldg) t->bldgs[t->instances[i].bldg - 1].members.push_back(i);
    // ids were handed out in order but a building whose models failed to load may be gone: close the gaps by dropping
    // empty ones (they open at once below)
    for (Tile::Bldg& b : t->bldgs) {
        if (b.members.size() < 2) { b.open = true; continue; }   // one group left (the rest failed): nothing to wait for
        ++t->bldgsClosed;
        ++g_stats.bldgFound;
    }
    g_stats.bldgClosed += t->bldgsClosed;
}

// Opens a building when every group in it that is not an interior is drawable, or kBldgWaitMs after the first one was.
void updateBuildings(Tile* t, u64 nowTick, uint32_t nowMs) {
    for (Tile::Bldg& b : t->bldgs) {
        if (b.open) continue;
        int pending = 0, have = 0;
        for (uint32_t i : b.members) {
            const Model* m = t->instances[i].model;
            if (m->state == AssetState::Ready && (!m->h || !m->building || m->interior)) continue;   // failed / a doodad / an interior: not waited for
            if (m->drawable) { ++have; continue; }
            ++pending;   // (still being read: it may turn out to be a doodad; then it stops counting)
        }
        if (pending && have && !b.firstTick) b.firstTick = nowTick;
        const double waited = b.firstTick ? ticksToMs(nowTick - b.firstTick) : 0.0;
        if (pending && waited < kBldgWaitMs) continue;
        b.open = true;
        b.openMs = nowMs;
        --t->bldgsClosed;
        --g_stats.bldgClosed;
        if (pending) ++g_stats.bldgOpenedLate; else ++g_stats.bldgOpenedFull;
        g_stats.bldgWaitMsSum += waited;
        g_stats.bldgWaitMsMax = std::max(g_stats.bldgWaitMsMax, waited);
    }
}

void onJobDone(Job* j) {
    countIo(j);
    switch (j->kind) {
        case JobKind::Texture: {
            GpuTex* t = (GpuTex*)j->owner;
            if (t->refs <= 0) {                     // orphaned while loading
                destroyTexNow(t);
                break;
            }
            if (!j->ok) {                           // read failed / bad header: white stand-in, tile can still finish
                if (j->integrity != w3d_integrity::Error::None) ++g_stats.badTextures;
                else ++g_stats.texReadFailed;
                linearFree(t->staging);
                t->staging = nullptr;
                t->tex = g_white.tex;
                t->bytes = 0;
                t->state = AssetState::Ready;
                break;
            }
            t->state = AssetState::Uploading;
            g_uploads.push_back(t);
            g_uploadOrderDirty = true;
            break;
        }
        case JobKind::Model: {
            Model* m = (Model*)j->owner;
            if (m->refs <= 0) {                     // orphaned while loading
                linearFree(m->blob);
                delete m;
                break;
            }
            m->state = AssetState::Ready;
            g_stats.geomBytes += m->size;
            if (!j->ok) {   // read failed, or a header naming arrays outside the blob: never drawn
                if (j->integrity != w3d_integrity::Error::None) {
                    ++g_stats.badModels;
                    g_stats.lastBadModel = m->id;
                }
                m->h = nullptr;
                break;
            }
            GSPGPU_FlushDataCache(m->blob, m->size);
            m->h = (const W3dModelHeader*)m->blob;
            declareMeshGeometry<W3dModelVertex>(m->blob, m->size, m->h);
            if (const uint8_t* colors = w3d_model_colors(m->blob, m->size))
                declareGeometry(colors, uint64_t(m->h->vertexCount) * 4);
            m->subs = (const W3dSubmesh*)(m->blob + m->h->offSubmeshes);
            // 6.99: a submesh whose texture index is past the model's list read whatever lay after the list's end as a texture
            // pointer - a data abort in C3Di_SetTex (crash on the character screen, render.cpp drawModels). Such a part is drawn
            // untextured; the blob is ours (linear memory), so the index is fixed in place once.
            for (uint32_t k = 0; k < m->h->submeshCount; ++k) {
                W3dSubmesh& sm = const_cast<W3dSubmesh&>(m->subs[k]);
                m->passes.add(k, sm);
                m->cutout |= sm.blend == W3D_BLEND_ALPHAKEY;
                if (sm.tex != W3D_NO_TEXTURE && sm.tex >= m->h->texCount) {
                    sm.tex = W3D_NO_TEXTURE;
                    ++g_stats.badModelTex;
                    g_stats.lastBadModel = m->id;
                }
            }
            m->building = m->h->submeshCount && (m->subs[0].flags & W3D_SUBF_BUILDING);
            m->interior = m->h->submeshCount && (m->subs[0].flags & W3D_SUBF_INTERIOR);
            m->roomLit = m->h->submeshCount && (m->subs[0].flags & W3D_SUBF_ROOM_LIT);
            m->vertexColors = w3d_model_colors(m->blob, m->size);
            m->lods = w3d_model_lods(m->blob, m->size);   // stage 6.12
            m->foliage = false;   // 6.84
            if (m->lods && !m->building && !m->interior)
                for (uint32_t k = 0; k < m->h->submeshCount; ++k)
                    if (m->subs[k].blend == W3D_BLEND_ALPHAKEY && (m->lods[k].indexCount[0] || m->lods[k].indexCount[1])) { m->foliage = true; break; }
            m->lodErr[0] = m->lods ? w3d_model_lod_err(m->h, 1) : 0;   // 6.47
            m->lodErr[1] = m->lods ? w3d_model_lod_err(m->h, 2) : 0;
            m->uva = w3d_model_uvanim(m->blob, m->size);  // 6.41
            m->portals = w3d_model_portals(m->blob, m->size);   // 6.42
            if (m->portals) g_packHasPortals = true;            // 6.57g
            const uint32_t* ids = (const uint32_t*)(m->blob + m->h->offTexIds);
            {   // its textures are read where the model is needed; a building's before a doodad's
                AnchorScope as(m->anchor, m->cls == kClsUnit ? kClsUnit : m->building ? kClsBuilding : kClsDoodad);
                for (u32 i = 0; i < m->h->texCount; ++i) m->tex.push_back(acquireTex(ids[i]));
                m->fx = w3d_model_fx(m->blob, m->size);   // stage 5.32
                m->meshHidden = w3d_emitter_volume(m->fx, m->h->vertexCount, m->h->indexCount, m->h->bmin, m->h->bmax) || helperModel(m->id);
                m->fxAnim = w3d_fx_anim(m->blob, m->size, m->fx);   // stage 5.35
                if (m->building && !m->uva && !m->fxAnim.a && m->h->submeshCount > 1)
                    m->city.build(m->subs, m->lods, m->h->submeshCount);
                if (m->fx) {
                    m->fxTexBase = (uint16_t)m->tex.size();
                    const uint32_t* fids = (const uint32_t*)(m->blob + m->fx->offTexIds);
                    for (u32 i = 0; i < m->fx->texCount; ++i) m->tex.push_back(acquireTex(fids[i]));
                }
            }
            g_waitingModels.push_back(m);
            break;
        }
        case JobKind::Display: {
            CreatureDisplay* d = (CreatureDisplay*)j->owner;
            if (d->refs <= 0) { delete d; break; }   // orphaned while loading
            d->state = AssetState::Ready;
            if (!j->ok) { d->failed = true; break; }
            d->model = acquireCreatureModel(d->d.modelId);
            if (!d->model) { d->failed = true; break; }
            for (int k = 0; k < 5; ++k)
                if (d->d.tex[k]) d->tex[k] = acquireTex(d->d.tex[k]);
            break;
        }
        case JobKind::CharInfo: {
            CharInfo* c = (CharInfo*)j->owner;
            c->state = AssetState::Ready;
            c->ok = j->ok && w3d_char_valid(c->blob, c->size);
            break;
        }
        case JobKind::Item: {
            ItemDisplay* d = (ItemDisplay*)j->owner;
            if (d->refs <= 0) { delete d; break; }   // orphaned while loading
            d->state = AssetState::Ready;
            d->ok = j->ok;
            break;
        }
        case JobKind::CharImg: {
            CharImg* c = (CharImg*)j->owner;
            if (c->refs <= 0) { free(c->data); delete c; break; }   // orphaned while loading
            c->state = AssetState::Ready;
            c->ok = j->ok && w3d_charimg_valid(c->data, c->size);
            break;
        }
        case JobKind::Creature: {
            CreatureModel* m = (CreatureModel*)j->owner;
            if (m->refs <= 0) {                     // orphaned while loading
                linearFree(m->blob);
                delete m;
                break;
            }
            m->state = AssetState::Ready;
            g_stats.geomBytes += m->size;
            if (!j->ok) { m->h = nullptr; break; }
            GSPGPU_FlushDataCache(m->blob, m->size);
            if (!w3d_creature_valid(m->blob, m->size)) {   // 6.35: never drawn (its palettes could write past the uniforms)
                m->h = nullptr;
                ++g_stats.badCreatureModels;
                g_stats.lastBadCreature = m->id;
                break;
            }
            m->h = (const W3dCreatureHeader*)m->blob;
            if (m->h->offAttach && uint64_t(m->h->offAttach) + uint64_t(m->h->attachCount)*sizeof(W3dAttach) <= m->size)
                m->points.build((const W3dAttach*)(m->blob+m->h->offAttach), m->h->attachCount, m->h->boneCount);
            declareMeshGeometry<W3dSkinVertex>(m->blob, m->size, m->h);
            m->lods = w3d_creature_lods(m->blob, m->size);   // stage 6.12
            const W3dCreatureTex* ct = (const W3dCreatureTex*)(m->blob + m->h->offTex);
            for (u32 i = 0; i < m->h->texCount; ++i)
                m->slotTex.push_back(ct[i].kind == W3D_CTEX_FIXED && ct[i].texId ? acquireTex(ct[i].texId) : nullptr);
            m->fx = w3d_model_fx(m->blob, m->size);   // stage 6.13
            m->meshHidden = w3d_emitter_volume(m->fx, m->h->vertexCount, m->h->indexCount, m->h->bmin, m->h->bmax);
            if (m->fx) {
                const uint32_t* fids = (const uint32_t*)(m->blob + m->fx->offTexIds);
                for (u32 i = 0; i < m->fx->texCount; ++i) m->fxTex.push_back(acquireTex(fids[i]));
            }
            break;
        }
        case JobKind::Collision: {
            CollLoad* c = (CollLoad*)j->owner;
            TileExt* t = c->tile;
            if (t && !t->doomed) collisionComplete(j);
            if (!t || t->doomed || !j->ok) {
                freeColl(c->buf, c->linear);
            } else {
                t->coll = c->buf;
                t->collSize = c->size;
                t->collLinear = c->linear;
                g_stats.collBytes += c->size;
            }
            if (t) t->collLoad = nullptr;
            delete c;
            break;
        }
        case JobKind::Terrain:
        case JobKind::Water:
        case JobKind::Liquid:
        case JobKind::Ground:
        case JobKind::Grass:
        case JobKind::Nav:
        case JobKind::Placement: {
            TileExt* t = (TileExt*)j->owner;
            t->pendingJobs--;
            if (!t->doomed && (j->kind == JobKind::Terrain || j->kind == JobKind::Ground || j->kind == JobKind::Liquid)) collisionComplete(j);
            if (!t->doomed && j->ok) {
                if (j->kind == JobKind::Terrain) {
                    GSPGPU_FlushDataCache(t->terr, j->size);
                    t->th = (const W3dTerrainHeader*)t->terr;
                    declareMeshGeometry<W3dTerrainVertex>(t->terr, j->size, t->th);
                    t->batches = (const W3dTerrainBatch*)(t->terr + t->th->offBatches);
                    t->bounds.reserve(t->th->batchCount);
                    for (uint32_t k = 0; k < t->th->batchCount; ++k)
                        t->bounds.emplace_back(t->th->origin, t->batches[k]);
                    const uint32_t* ids = (const uint32_t*)(t->terr + t->th->offTexIds);
                    const float c[3] = {(32.0f - t->ty - 0.5f) * kTileSize, (32.0f - t->tx - 0.5f) * kTileSize, g_cam[2]};
                    AnchorScope as(c, kClsTerrainTex);
                    for (u32 i = 0; i < t->th->texCount; ++i) t->ttex.push_back(acquireTex(ids[i]));
                } else if (j->kind == JobKind::Grass) {
                    const W3dGrassHeader* gh = (const W3dGrassHeader*)t->grass;
                    if (t->grassSize < sizeof(W3dGrassHeader) || gh->magic != W3D_GRASS_MAGIC ||
                        t->grassSize < sizeof(W3dGrassHeader) + gh->effectCount * sizeof(W3dGrassEffect) + 256 * 64) { free(t->grass); t->grass = nullptr; }
                    else {
                        const W3dGrassEffect* ge = (const W3dGrassEffect*)(t->grass + sizeof(W3dGrassHeader));
                        const float c[3] = {(32.0f - t->ty - 0.5f) * kTileSize, (32.0f - t->tx - 0.5f) * kTileSize, g_cam[2]};
                        AnchorScope as(c, kClsObject);
                        t->grassModels.assign((size_t)gh->effectCount * 4, nullptr);
                        for (u32 e = 0; e < gh->effectCount; ++e)
                            for (int k = 0; k < 4; ++k)
                                if (ge[e].model[k] && ge[e].weight[k]) {
                                    Model* m = acquireModel(ge[e].model[k]);
                                    t->grassModels[e * 4 + k] = m;
                                    if (m) t->models.push_back(m);
                                }
                    }
                } else if (j->kind == JobKind::Ground) {
                    t->grnd = t->grndRead;
                    t->grndRead = nullptr;
                } else if (j->kind == JobKind::Liquid) {
                    t->liq = t->liqRead;
                    t->liqRead = nullptr;
                } else if (j->kind == JobKind::Water) {
                    GSPGPU_FlushDataCache(t->water, j->size);
                    t->wh = (const W3dWaterHeader*)t->water;
                    declareMeshGeometry<W3dTerrainVertex>(t->water, j->size, t->wh);
                    t->wbatches = (const W3dWaterBatch*)(t->water + t->wh->offBatches);
                    const uint32_t* ids = (const uint32_t*)(t->water + t->wh->offTexIds);
                    const float c[3] = {(32.0f - t->ty - 0.5f) * kTileSize, (32.0f - t->tx - 0.5f) * kTileSize, g_cam[2]};
                    AnchorScope as(c, kClsTerrainTex);
                    for (u32 i = 0; i < t->wh->texCount; ++i) t->wtex.push_back(acquireTex(ids[i]));
                } else if (j->kind == JobKind::Placement) {
                    W3dPlacementHeader ph;
                    if (j->size < sizeof ph) {
                        free(t->plcm); t->plcm = nullptr;
                        ph = {};
                    } else {
                        memcpy(&ph, t->plcm, sizeof ph);
                        if ((uint64_t)ph.count * sizeof(W3dPlacement) + sizeof ph > j->size) ph = {};
                    }
                    uint32_t lightCount = 0, lightCursor = 0;
                    const auto* lights = w3d_placement_lights(t->plcm, j->size, &lightCount);
                    const W3dPlacement* p = t->plcm ? (const W3dPlacement*)(t->plcm + sizeof ph) : nullptr;
                    t->instances.reserve(ph.count);
                    t->plToInst.assign(ph.count, -1);   // 6.54: the PVS names doodads by their PLCM index
                    std::unordered_map<uint32_t, Model*> local;
                    std::vector<uint16_t> bldgOf, ownerOf;   // stage 6.11: 1 + the building of each placement, 0 = a lone model; 6.33: owners
                    t->bldgs.clear();
                    findBuildings(p, ph.count, bldgOf, ownerOf, (int)t->bldgs.size());
                    for (u32 i = 0; i < ph.count; ++i) {
                        const W3dPlacementLight* light = lightCursor < lightCount && lights[lightCursor].placementIndex == i
                            ? &lights[lightCursor++] : nullptr;
                        if (light && furnitureInDaylight(p[i].modelId, *light)) light = nullptr;
                        Model*& m = local[p[i].modelId];
                        const uint8_t cls = bldgOf[i] ? kClsBldModel : kClsObject;
                        AnchorScope as(p[i].pos, cls);   // read in order of distance from the camera, probable buildings first
                        if (!m) {
                            m = acquireModel(p[i].modelId);
                            if (m) t->models.push_back(m);
                        } else if (readKey(p[i].pos, cls) < readKey(m->anchor, m->cls)) {
                            memcpy(m->anchor, p[i].pos, sizeof m->anchor);   // a nearer copy of it on this tile
                            m->cls = cls;
                        }
                        if (!m) continue;
                        Instance in;
                        in.bldg = bldgOf[i];
                        in.owner = ownerOf[i];
                        in.model = m;
                        memcpy(in.pos, p[i].pos, sizeof in.pos);
                        memcpy(in.rot, p[i].rot, sizeof in.rot);
                        in.scale = p[i].scale;
                        in.radius = 0;   // filled once the model header is known
                        lightToModel(in.rot, in.lightModel);
                        in.pl = i;
                        if (light) { memcpy(in.authoredLight, light->rgba, 4); memcpy(in.ambientLight, light->ambient, 4); in.hasAuthoredLight = true; }
                        t->instances.push_back(in);
                    }
                    free(t->plcm);
                    t->plcm = nullptr;
                    buildChunks(t);
                    for (size_t k = 0; k < t->instances.size(); ++k)   // 6.54: after the reordering
                        if (t->instances[k].pl < t->plToInst.size()) t->plToInst[t->instances[k].pl] = (int32_t)k;
                    buildBuildings(t);
                }
            }
            if (j->kind == JobKind::Terrain && !j->ok) t->th = nullptr;
            if (j->kind == JobKind::Water && j->integrity != w3d_integrity::Error::None) ++g_stats.badWater;
            if (j->kind == JobKind::Liquid) { freeColl(t->liqRead,false); t->liqRead = nullptr; }
            if (j->kind == JobKind::Ground) { freeColl(t->grndRead,false); t->grndRead = nullptr; }
            if (j->kind == JobKind::Grass && !j->ok && t->grass) { free(t->grass); t->grass = nullptr; }
            if (j->kind == JobKind::Nav) {
                if (j->ok && !t->doomed) t->navReady = true;
                else if (t->nav) { free(t->nav); t->nav = nullptr; }
            }
            if (t->pendingJobs == 0) {
                if (t->doomed) finishTileRelease(t);
                else if (!t->th) releaseTile(t); // failed TERR: free the slot; retry only after backoff
                else if (t->state == TileState::Loading) t->state = TileState::WaitingDeps;
                // A GRND retry on an already drawable tile must not reattach lighting
                // or reset its progressive loading state.
            }
            break;
        }
    }
    delete j;
}

bool tileDepsReady(Tile* t) {
    for (GpuTex* x : t->ttex) if (x->state != AssetState::Ready) return false;
    for (GpuTex* x : t->wtex) if (x->state != AssetState::Ready) return false;
    for (Model* m : t->models) {
        if (m->state != AssetState::Ready || !m->texturesReady()) return false;
    }
    return true;
}

#ifdef W3D_PC_TEST
u32 texTotalSize(const C3D_Tex& t) { return t.size; }   // (the stub keeps the whole chain's size)
#else
u32 texTotalSize(const C3D_Tex& t) { return C3D_TexCalcTotalSize(t.size, t.maxLevel); }
#endif
int g_gxCopies = 0;   // GX copies queued by the current upload pass (citro3d's queue holds 32 entries a frame)

// Creates the GPU texture from t->staging. false: no memory anywhere (t is untouched).
bool tryUpload(GpuTex* t) {
    // The read job already validated the header; check again at the sink, so no
    // path to the GPU copy trusts width/height/mips/dataSize against nothing.
    // A bad blob is white for good (true: done, not an OOM retry).
    if (!t->staging || w3d_integrity::texture(t->staging, t->stagingSize) != w3d_integrity::Error::None) {
        ++g_stats.badTextures;
        t->tex = g_white.tex;
        t->bytes = 0;
        return true;
    }
    W3dTexHeader th;
    memcpy(&th, t->staging, sizeof th);
    GSPGPU_FlushDataCache(t->staging, t->stagingSize);
    C3D_TexInitParams p{};
    p.width = th.width;
    p.height = th.height;
    p.maxLevel = (u8)(th.mipCount - 1);
    switch (th.format) {
        case W3D_TEX_ETC1: p.format = GPU_ETC1; break;
        case W3D_TEX_ETC1A4: p.format = GPU_ETC1A4; break;
        case W3D_TEX_RGBA4: p.format = GPU_RGBA4; break;
        case W3D_TEX_RGBA5551: p.format = GPU_RGBA5551; break;
#if defined(W3D_COMPAT)
        case W3D_TEX_DXT1: p.format = GPU_DXT1; break;   // WoWVita: Vita packs (w3dconv --format dxt / --vita)
        case W3D_TEX_DXT3: p.format = GPU_DXT3; break;
        case W3D_TEX_DXT5: p.format = GPU_DXT5; break;
#endif
        default: p.format = GPU_RGB565;
    }
    p.type = GPU_TEX_2D;
    p.onVram = vramRoomFor(th.dataSize);   // 6.43: never the last bytes of VRAM (vram_guard.hpp)
    C3D_Tex tex;
    bool vram = p.onVram && C3D_TexInitWithParams(&tex, NULL, p);
    bool ok = vram;
    if (!ok) { p.onVram = false; ok = C3D_TexInitWithParams(&tex, NULL, p); }
    if (!ok) { noteOom(g_stats.oomUpload, th.dataSize); return false; }
    if (!vram) { ++g_stats.texVramMiss; g_stats.texVramMissBytes += th.dataSize; }   // VRAM full: slower sampling from FCRAM
    t->tex = tex;
    t->vram = vram;
    const uint8_t* data = t->staging + W3D_TEX_DATA_OFFSET;
    const float bright = water::meanBrightness(th.format, data, th.width, th.height);
    t->ripples = bright >= 0 && bright < water::kRipplesOnly;
    u32 total = 0;
    for (u32 l = 0, w = th.width, h = th.height; l < th.mipCount; ++l, w >>= 1, h >>= 1) total += w3d_tex_level_size(w, h, th.format);
    if (vram && total == texTotalSize(t->tex)) {
        // Stage 6: one GX copy for the whole mip chain (the levels follow each other in both). Called inside a frame
        // (streamerUploadTextures after C3D_FrameBegin) citro3d queues it ahead of the frame's drawing and returns at once;
        // outside a frame it first waits for the GPU to finish the previous frame - perf log, tile 31_49: ~15 ms per
        // texture, one texture a frame, 20 FPS for 12 s while 441 textures came in. The staging buffer is read by the copy
        // later: it is freed with the usual two-frame delay (deferFree), never at once.
        C3D_SyncTextureCopy((u32*)data, 0, (u32*)t->tex.data, 0, total, 8);
        ++g_gxCopies;
    } else {   // linear memory: a memcpy per level (or an unexpected layout)
        u32 w = th.width, h = th.height, off = 0;
        for (int l = 0; l < th.mipCount; ++l) {
            C3D_TexLoadImage(&t->tex, data + off, GPU_TEXFACE_2D, l);
            off += w3d_tex_level_size(w, h, th.format);
            if (vram) ++g_gxCopies;
            w >>= 1;
            h >>= 1;
        }
    }
    // A texture that did not fit in VRAM lives in linear memory, where C3D_TexLoadImage is a plain memcpy: without a
    // flush the GPU read whatever was in RAM before - noise on objects and players once VRAM filled up (stage 5.31,
    // the photo after the free camera's longer draw distance). VRAM textures are a DMA copy and need nothing.
    C3D_TexFlush(&t->tex);
    #if defined(W3D_COMPAT)
    C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_LINEAR);
#else
    C3D_TexSetFilter(&t->tex, GPU_LINEAR, GPU_NEAREST);
#endif
    C3D_TexSetFilterMipmap(&t->tex, th.mipCount > 1 ? GPU_LINEAR : GPU_NEAREST);
    C3D_TexSetWrap(&t->tex, GPU_REPEAT, GPU_REPEAT);
    t->bytes = th.dataSize;
    (t->vram ? g_stats.texVram : g_stats.texLinear) += t->bytes;
    return true;
}

// Textures that found no memory are drawn white meanwhile; every ~half second a couple of them try again
// (no staging buffer yet: allocate it and read the entry; filled staging: upload).
// Retries must share first-time texture uploads' deadline and GX copy budget.
void retryTextures(u64 startTick, double budgetMs, int maxCopies) {
    g_stats.texOom = (int)g_retry.size();
    if (g_retry.empty() || (g_frame & 31) != 0) return;
    int attempts = 2;
    for (size_t i = 0; i < g_retry.size() && attempts > 0;) {
        if (ticksToMs(svcGetSystemTick() - startTick) >= budgetMs || g_gxCopies >= maxCopies)
            break;
        GpuTex* t = g_retry[i];
        --attempts;
        if (!t->staging) {
            const W3dEntry* e = g_index->find(W3D_ENTRY_TEXTURE, t->id);
            t->staging = e ? (uint8_t*)linearAlloc(e->size) : nullptr;
            if (!e) { t->retry = false; g_retry.erase(g_retry.begin() + i); continue; }   // not in this pack: white for good
            if (t->staging) {
                t->retry = false;
                g_retry.erase(g_retry.begin() + i);
                t->state = AssetState::Loading;   // the normal path: read job -> upload
                submit(JobKind::Texture, e, t->staging, t);
                continue;
            }
        } else if (tryUpload(t)) {
            deferFree(FreeKind::Linear, t->staging);   // (the GX copy may not have run yet)
            t->staging = nullptr;
            t->retry = false;
            g_retry.erase(g_retry.begin() + i);
            ++g_stats.uploadsLastFrame;
            g_stats.uploadBytesLastFrame += t->bytes;
            continue;
        }
        ++i;
    }
}

// maxCopies: GX copies this pass may queue (inside a frame citro3d's queue takes 32 entries in all, the frame's own
// clears / splits / display transfers included)
void uploadTextures(double budgetMs, int maxCopies) {
    const u64 t0 = svcGetSystemTick();
    g_gxCopies = 0;
    // Avoid resorting a backlog on every frame as uploads drain. Popping from
    // the front and removing a released texture preserve the remaining order.
    // Re-sort immediately for new arrivals, and every four frames to follow
    // camera movement while keeping near-first priority current.
    if (g_uploads.size() > 1 && (g_uploadOrderDirty || (u32)(g_frame - g_uploadLastSort) >= 4)) {
        for (GpuTex* t : g_uploads) t->uploadKey = readKey(t->anchor,t->cls);
        std::stable_sort(g_uploads.begin(), g_uploads.end(), [](const GpuTex* a, const GpuTex* b) {
            return a->uploadKey < b->uploadKey;
        });
        g_uploadLastSort = g_frame;
        g_uploadOrderDirty = false;
    }
    // Keep periodic recovery priority, but count it inside the same deadline.
    // This avoids indefinitely starving already-visible fallback textures.
    retryTextures(t0, budgetMs, maxCopies);
    while (!g_uploads.empty() && ticksToMs(svcGetSystemTick() - t0) < budgetMs && g_gxCopies < maxCopies) {
        GpuTex* t = g_uploads.front();
        g_uploads.pop_front();
        if (tryUpload(t)) {
            deferFree(FreeKind::Linear, t->staging);   // (the GX copy may not have run yet)
            t->staging = nullptr;
            ++g_stats.uploadsLastFrame;
            g_stats.uploadBytesLastFrame += t->bytes;
        } else {   // out of memory: white for now, the staging copy stays for the retry
            t->tex = g_white.tex;
            t->bytes = 0;
            t->retry = true;
            g_retry.push_back(t);
            ++g_stats.texOomTotal;
        }
        t->state = AssetState::Ready;
    }
}

// A queued read nobody needs any more (its tile was let go, its model / texture released): dropped unread.
bool orphaned(const Job* j) {
    switch (j->kind) {
        case JobKind::Texture: return ((const GpuTex*)j->owner)->refs <= 0;
        case JobKind::Model: return ((const Model*)j->owner)->refs <= 0;
        case JobKind::Creature: return ((const CreatureModel*)j->owner)->refs <= 0;
        case JobKind::Display: return ((const CreatureDisplay*)j->owner)->refs <= 0;
        case JobKind::Item: return ((const ItemDisplay*)j->owner)->refs <= 0;
        case JobKind::CharImg: return ((const CharImg*)j->owner)->refs <= 0;
        case JobKind::Terrain: case JobKind::Water: case JobKind::Liquid: case JobKind::Ground: case JobKind::Grass: case JobKind::Nav: case JobKind::Placement:
            return ((const TileExt*)j->owner)->doomed;
        case JobKind::Collision: {
            const CollLoad* c = (const CollLoad*)j->owner;
            return !c->tile || c->tile->doomed;
        }
        default: return false;
    }
}

// The read queue in the order of readKey (stage 5.30): new reads join, dropped ones complete unread (onJobDone frees
// them like any orphan), the most wanted ends at the back where the worker takes it. Reads are ranked in bands that
// widen with the distance (96 yd near the camera, then x2.5 each): near the camera the nearest first, farther away mostly
// in file order, which the SD card reads much faster (tests/run_streamer.sh with SD_KBPS, a synthetic city: the first
// ground in about a third of the time, what stands near in about 60%, every tile's ground a third sooner, the last
// far barrel about 10% later than in plain file order).
void scheduleJobs() {
    static u32 lastSort = 0;
    LightLock_Lock(&g_lock);
    const bool fresh = !g_incoming.empty();
    g_requests.insert(g_requests.end(), g_incoming.begin(), g_incoming.end());
    g_incoming.clear();
    if (fresh || g_frame - lastSort >= 8) {
        lastSort = g_frame;
        size_t w = 0;
        for (size_t i = 0; i < g_requests.size(); ++i) {
            Job* j = g_requests[i];
            if (orphaned(j)) {
                j->ok = false;
                g_done.push_back(j);
                ++g_stats.jobsCancelled;
                continue;
            }
            j->key = readKey(j->anchor, j->cls);
            j->critical = physicsJob(j);
            g_requests[w++] = j;
        }
        g_requests.resize(w);
        static const float kBand = tunable("W3D_BAND", 96.0f), kGrow = tunable("W3D_GROW", 1.5f);
        // bands widen with the distance: what is near is read nearest first, what is far mostly in file order
        auto band = [](float key) { return (int)(logf(1.0f + key / kBand) * (1.0f / logf(1.0f + kGrow))); };
        // the ground (terrain, its textures, collision) before the models of the same band: a district shows its streets first
        static const int kTier = (int)tunable("W3D_GTIER", 1.0f);
        for (Job* j : g_requests) j->key = (float)(kTier ? band(j->key) * 2 + (groundClass(j->cls) ? 0 : 1) : band(j->key));
        static reads::Queue<Job> queue;
        queue.order(g_requests);
    }
    g_stats.maxQueued = std::max(g_stats.maxQueued, (int)g_requests.size());
    const bool any = !g_requests.empty();
    LightLock_Unlock(&g_lock);
    if (any && g_thread) wakeWorkers();
}

void processDeferred() {
    size_t w = 0;
    for (size_t i = 0; i < g_deferred.size(); ++i) {
        Deferred& d = g_deferred[i];
        if (g_frame - d.frame < 2) { g_deferred[w++] = d; continue; }
        switch (d.kind) {
            case FreeKind::Linear: linearFree(d.p); break;
            case FreeKind::Slot:
                retireGeometry(g_pool + (size_t)d.slot * g_slotSize, g_slotSize);
                g_freeSlots.push_back(d.slot);
                break;
            case FreeKind::Texture: {
                GpuTex* t = (GpuTex*)d.p;
                if (t->bytes) C3D_TexDelete(&t->tex);
                delete t;
                break;
            }
            case FreeKind::TexData: {   // 6.50: the linear copy of a texture moved back to VRAM
                C3D_Tex* x = (C3D_Tex*)d.p;
                C3D_TexDelete(x);
                delete x;
                break;
            }
            case FreeKind::ModelStruct: delete (Model*)d.p; break;
            case FreeKind::CreatureStruct: delete (CreatureModel*)d.p; break;
            case FreeKind::DisplayStruct: delete (CreatureDisplay*)d.p; break;
            case FreeKind::VramBlock: vramFree(d.p); break;   // 6.52
        }
    }
    g_deferred.resize(w);
}

}  // namespace

// ================================================================== API
// ------------------------------------------------------------------ 6.24: the far ground
// The map's FARL entry stays in memory for the whole visit; vertex buffers (linear memory, 4.6 KB) are made for the tiles
// actually drawn and the least recently used are dropped beyond kFarCache.
namespace {
// 6.31: the map-wide blobs live in linear memory (CPU-only data, but the normal heap is the scarce one)
struct LinBlob {
    uint8_t* p = nullptr;
    uint32_t n = 0;
    uint8_t* data() const { return p; }
    bool resize(uint32_t size) { clear(); p = (uint8_t*)linearAlloc(size); n = p ? size : 0; return p != nullptr; }
    void clear() { if (p) linearFree(p); p = nullptr; n = 0; }
};
LinBlob g_farBlob;
const W3dFarHeader* g_farHd = nullptr;
GpuTex* g_farTex = nullptr;
uint16_t* g_farIdx = nullptr;          // linear: the shared index list
struct FarVB { W3dTerrainVertex* v = nullptr; uint32_t used = 0; float zmin = 0, zmax = 0; };
std::unordered_map<int, FarVB> g_farVB;   // [tileY * 64 + tileX]
uint32_t g_farFrame = 0;
constexpr size_t kFarCache = 128;   // (6.34: the horizon at 1200 yd is up to 9 x 9 tiles)

void farLoad() {
    const uint32_t size = streamerEntrySize(W3D_ENTRY_FARLOD, 0);
    if (!size) return;
    if (!g_farBlob.resize(size)) return;
    if (!streamerReadEntry(W3D_ENTRY_FARLOD, 0, g_farBlob.data(), size) || !w3d_far_valid(g_farBlob.data(), size)) {
        g_farBlob.clear();
        return;
    }
    g_farIdx = (uint16_t*)linearAlloc(W3D_FAR_INDICES * sizeof(uint16_t));
    if (!g_farIdx) { g_farBlob.clear(); return; }
    w3d_far_build_indices(g_farIdx);
    GSPGPU_FlushDataCache(g_farIdx, W3D_FAR_INDICES * sizeof(uint16_t));
    g_farHd = (const W3dFarHeader*)g_farBlob.data();
    const float here[3] = {0, 0, 0};
    AnchorScope as(here, kClsTile);   // small, wanted at once (it hides the holes while the rest loads)
    g_farTex = acquireTex(g_farHd->texId);
    g_stats.farTiles = (int)g_farHd->tileCount;
}

// ------------------------------------------------------------------ 6.29: the far buildings
LinBlob g_foBlob;
const W3dFarObjHeader* g_foHd = nullptr;
GpuTex* g_foTex = nullptr;
struct FarObjVB {
    W3dTerrainVertex* v = nullptr;
    uint16_t* i = nullptr;
    uint32_t idxCount = 0;
    std::vector<uint32_t> objStart;   // first index of each object of the tile (+ the end)
    uint32_t used = 0;
    float center[3] = {0, 0, 0}, radius = 0;
};
std::unordered_map<int, FarObjVB> g_foVB;   // [tileY * 64 + tileX]
constexpr size_t kFarObjCache = 160;   // (6.34: to the horizon)

void farObjLoad() {
    const uint32_t size = streamerEntrySize(W3D_ENTRY_FAROBJ, 0);
    if (!size) return;
    if (!g_foBlob.resize(size)) return;
    if (!streamerReadEntry(W3D_ENTRY_FAROBJ, 0, g_foBlob.data(), size) || !w3d_farobj_valid(g_foBlob.data(), size)) {
        g_foBlob.clear();
        return;
    }
    g_foHd = (const W3dFarObjHeader*)g_foBlob.data();
    const float here[3] = {0, 0, 0};
    AnchorScope as(here, kClsTile);
    g_foTex = acquireTex(g_foHd->paletteTexId);
    g_stats.farObjects = (int)g_foHd->objectCount;
}

void farObjFree(FarObjVB& vb, bool now) {
    if (now) { if (vb.v) linearFree(vb.v); if (vb.i) linearFree(vb.i); }
    else { if (vb.v) deferFree(FreeKind::Linear, vb.v); if (vb.i) deferFree(FreeKind::Linear, vb.i); }
    vb.v = nullptr;
    vb.i = nullptr;
}

void farObjUnload() {
    for (auto& [k, vb] : g_foVB) farObjFree(vb, true);
    g_foVB.clear();
    if (g_foTex) releaseTex(g_foTex);
    g_foTex = nullptr;
    g_foBlob.clear();
    g_foHd = nullptr;
    g_stats.farObjects = g_stats.farObjDrawn = g_stats.farObjTiles = 0;
}

void farUnload() {
    for (auto& [k, vb] : g_farVB) if (vb.v) linearFree(vb.v);
    g_farVB.clear();
    if (g_farTex) releaseTex(g_farTex);
    g_farTex = nullptr;
    if (g_farIdx) linearFree(g_farIdx);
    g_farIdx = nullptr;
    g_farBlob.clear();
    g_farHd = nullptr;
    g_stats.farTiles = g_stats.farDrawn = g_stats.farCached = 0;
}
}  // namespace

bool streamerFarDraws(const float cam[3], float maxDist, float detailDist, std::vector<FarDraw>& out, GpuTex** atlas, const uint16_t** indices,
                      float* zScale) {
    out.clear();
    g_stats.farDrawn = 0;
    if (!g_farHd || !g_farTex || g_farTex->state != AssetState::Ready || g_farTex == &g_white) return false;
    ++g_farFrame;
    static bool detailed[64 * 64];
    memset(detailed, 0, sizeof detailed);
    for (const Tile* t : g_ready)
        if (t->tx >= 0 && t->tx < 64 && t->ty >= 0 && t->ty < 64 && !tileBeyond(t->tx, t->ty, cam, detailDist)) detailed[t->ty * 64 + t->tx] = true;
    const float TS = W3D_FAR_TILE_SIZE;
    const int ctx = (int)floorf(32.0f - cam[1] / TS), cty = (int)floorf(32.0f - cam[0] / TS);
    const int r = (int)ceilf(maxDist / TS) + 1;
    for (int ty = std::max(0, cty - r); ty <= std::min(63, cty + r); ++ty)
        for (int tx = std::max(0, ctx - r); tx <= std::min(63, ctx + r); ++tx) {
            if (detailed[ty * 64 + tx]) continue;
            const W3dFarTile* ft = w3d_far_tile(g_farBlob.data(), tx, ty);
            if (!ft) continue;
            float minX, minY;
            w3d_far_tile_origin(tx, ty, &minX, &minY);
            // nearest point of the tile's square to the camera (x / y only: a coarse cut, the frustum test follows)
            const float nx = std::clamp(cam[0], minX, minX + TS) - cam[0], ny = std::clamp(cam[1], minY, minY + TS) - cam[1];
            if (nx * nx + ny * ny > maxDist * maxDist) continue;
            FarVB& vb = g_farVB[ty * 64 + tx];
            if (!vb.v) {
                vb.v = (W3dTerrainVertex*)linearAlloc(W3D_FAR_VERTS * sizeof(W3dTerrainVertex));
                if (!vb.v) { g_farVB.erase(ty * 64 + tx); continue; }
                w3d_far_build_vertices(g_farHd, ft, vb.v);
                GSPGPU_FlushDataCache(vb.v, W3D_FAR_VERTS * sizeof(W3dTerrainVertex));
                int16_t lo = 32767, hi = -32767;
                for (int k = 0; k < W3D_FAR_VERTS; ++k) { lo = std::min(lo, ft->h[k]); hi = std::max(hi, ft->h[k]); }
                vb.zmin = lo * g_farHd->zScale;
                vb.zmax = hi * g_farHd->zScale;
            }
            vb.used = g_farFrame;
            FarDraw d;
            d.verts = vb.v;
            d.origin[0] = minX; d.origin[1] = minY; d.origin[2] = 0;
            d.center[0] = minX + TS * 0.5f; d.center[1] = minY + TS * 0.5f; d.center[2] = 0.5f * (vb.zmin + vb.zmax);
            const float hz = 0.5f * (vb.zmax - vb.zmin);
            d.radius = sqrtf(2.0f * (TS * 0.5f) * (TS * 0.5f) + hz * hz);
            out.push_back(d);
        }
    // drop the least recently used buffers beyond the cap (never one drawn this frame: the GPU reads it)
    while (g_farVB.size() > kFarCache) {
        auto old = g_farVB.end();
        for (auto it = g_farVB.begin(); it != g_farVB.end(); ++it)
            if (it->second.used != g_farFrame && (old == g_farVB.end() || it->second.used < old->second.used)) old = it;
        if (old == g_farVB.end()) break;
        deferFree(FreeKind::Linear, old->second.v);
        g_farVB.erase(old);
    }
    g_stats.farDrawn = (int)out.size();
    g_stats.farCached = (int)g_farVB.size();
    *atlas = g_farTex;
    *indices = g_farIdx;
    *zScale = g_farHd->zScale;
    return !out.empty();
}

bool streamerFarObjectDraws(const float cam[3], float maxDist, float detailDist, std::vector<FarObjDraw>& out, GpuTex** palette, float* zScale) {
    out.clear();
    g_stats.farObjDrawn = 0;
    if (!g_foHd || !g_foTex || g_foTex->state != AssetState::Ready || g_foTex == &g_white) return false;
    const float zs = g_farHd ? g_farHd->zScale : 0.25f;
    static uint32_t frame = 0;
    ++frame;
    static const Tile* loaded[64 * 64];
    memset(loaded, 0, sizeof loaded);
    for (const Tile* t : g_ready)
        if (t->tx >= 0 && t->tx < 64 && t->ty >= 0 && t->ty < 64) loaded[t->ty * 64 + t->tx] = t;
    const W3dFarObject* objs = w3d_farobj_objects(g_foBlob.data());
    const W3dFarShell* shells = w3d_farobj_shells(g_foBlob.data());
    const float TS = W3D_FAR_TILE_SIZE;
    const int ctx = (int)floorf(32.0f - cam[1] / TS), cty = (int)floorf(32.0f - cam[0] / TS);
    const int r = (int)ceilf(maxDist / TS) + 2;   // (a building may stand well beyond its tile)
    int built = 0;
    static std::vector<std::pair<uint32_t, uint32_t>> shown;   // building groups a loaded tile shows: (model id, instance index)
    for (int ty = std::max(0, cty - r); ty <= std::min(63, cty + r); ++ty)
        for (int tx = std::max(0, ctx - r); tx <= std::min(63, ctx + r); ++tx) {
            const int k = ty * 64 + tx;
            const uint32_t first = g_foHd->tileStart[k], count = g_foHd->tileStart[k + 1] - first;
            if (!count) continue;
            auto it = g_foVB.find(k);
            if (it == g_foVB.end() || !it->second.v) {
                if (built >= 2) continue;   // at most two new buffers a frame (a few thousand vertices each)
                uint32_t nv = 0, ni = 0;
                for (uint32_t i = 0; i < count; ++i) { nv += shells[objs[first + i].shell].vertCount; ni += shells[objs[first + i].shell].indexCount; }
                if (!nv || nv > 65535) continue;
                FarObjVB vb;
                vb.v = (W3dTerrainVertex*)linearAlloc(nv * sizeof(W3dTerrainVertex));
                vb.i = (uint16_t*)linearAlloc(ni * sizeof(uint16_t));
                if (!vb.v || !vb.i) { farObjFree(vb, true); continue; }
                vb.objStart.resize(count + 1);
                w3d_farobj_build_tile(g_foBlob.data(), tx, ty, zs, vb.v, nv, vb.i, ni, &vb.idxCount, vb.objStart.data());
                GSPGPU_FlushDataCache(vb.v, nv * sizeof(W3dTerrainVertex));
                GSPGPU_FlushDataCache(vb.i, ni * sizeof(uint16_t));
                // the sphere around the tile's buildings
                float lo[3] = {1e9f, 1e9f, 1e9f}, hi[3] = {-1e9f, -1e9f, -1e9f};
                for (uint32_t i = 0; i < count; ++i) {
                    const W3dFarObject& o = objs[first + i];
                    const float rad = shells[o.shell].radius;
                    for (int q = 0; q < 3; ++q) { lo[q] = std::min(lo[q], o.pos[q] - rad); hi[q] = std::max(hi[q], o.pos[q] + rad); }
                }
                float r2 = 0;
                for (int q = 0; q < 3; ++q) { vb.center[q] = 0.5f * (lo[q] + hi[q]); r2 += 0.25f * (hi[q] - lo[q]) * (hi[q] - lo[q]); }
                vb.radius = sqrtf(r2);
                it = g_foVB.insert_or_assign(k, std::move(vb)).first;
                ++built;
            }
            FarObjVB& vb = it->second;
            // the coarse cut: the buildings' sphere within the draw distance
            const float dx = vb.center[0] - cam[0], dy = vb.center[1] - cam[1];
            if (sqrtf(dx * dx + dy * dy) - vb.radius > maxDist) continue;
            vb.used = frame;
            float minX, minY;
            w3d_far_tile_origin(tx, ty, &minX, &minY);
            FarObjDraw d;
            d.verts = vb.v;
            d.origin[0] = minX; d.origin[1] = minY; d.origin[2] = 0;
            memcpy(d.center, vb.center, sizeof d.center);
            d.radius = vb.radius;
            const Tile* t = loaded[k];
            // 6.34: the whole tile beyond the real buildings' distance (its nearest building centre farther than detailDist)
            // WoWVita: by the shell's nearest side, not its centre - Undercity's shell (the ruins' walls, gate and throne room are part
            // of that one building) has its centre hundreds of yards from the gate, so it was "beyond" and stood in right in front of you
            auto beyondOf = [&](const W3dFarObject& o) {
                const float ox = o.pos[0] - cam[0], oy = o.pos[1] - cam[1], oz = o.pos[2] - cam[2];
                return sqrtf(ox * ox + oy * oy + oz * oz) - shells[o.shell].radius > detailDist;
            };
            bool allBeyond = t != nullptr;
            for (uint32_t i = 0; i < count && allBeyond; ++i) allBeyond = beyondOf(objs[first + i]);
            if (!t || allBeyond) {   // the tile is not there (or all of it is beyond the real buildings): all of its buildings
                if (hlod::coversTile(tx, ty)) continue;   // 6.57: the horizon's meshes stand for them
                d.idx = vb.i;
                d.count = vb.idxCount;
                if (d.count) out.push_back(d);
                g_stats.farObjDrawn += (int)count;
                continue;
            }
            // a loaded tile: the buildings it does not show yet, each found by its first group's placement - shown when that group
            // is: its Tile::Bldg is open, or (a one-group building, no Bldg) its model is drawable
            shown.clear();
            for (uint32_t m = 0; m < t->instances.size(); ++m) {
                const Instance& in = t->instances[m];
                if (!in.model || !in.model->building) continue;
                const bool vis = in.bldg ? (in.bldg <= t->bldgs.size() && t->bldgs[in.bldg - 1].open) : in.model->drawable;
                if (vis) shown.push_back({in.model->id, m});
            }
            uint32_t runStart = 0, runEnd = 0;
            auto flush = [&]() {
                if (runEnd > runStart) { FarObjDraw e = d; e.idx = vb.i + runStart; e.count = runEnd - runStart; out.push_back(e); }
                runStart = runEnd = 0;
            };
            for (uint32_t i = 0; i < count; ++i) {
                const W3dFarObject& o = objs[first + i];
                bool open = false;
                // 6.34: a building whose centre is beyond the real buildings' distance is a shell (overlap rather than a gap)
                const bool beyond = beyondOf(o);
                for (const auto& [mid, m] : shown) {
                    if (beyond) break;
                    if (mid != o.groupModel) continue;
                    const Instance& in = t->instances[m];
                    if (fabsf(in.pos[0] - o.groupPos[0]) < 0.05f && fabsf(in.pos[1] - o.groupPos[1]) < 0.05f &&
                        fabsf(in.pos[2] - o.groupPos[2]) < 0.05f) { open = true; break; }
                }
                const uint32_t a = vb.objStart[i], b = vb.objStart[i + 1];
                if (open || a == b) { flush(); continue; }
                if (runEnd == a && runEnd > runStart) runEnd = b;
                else { flush(); runStart = a; runEnd = b; }
                ++g_stats.farObjDrawn;
            }
            flush();
        }
    // drop the least recently used buffers beyond the cap (never one drawn this frame)
    while (g_foVB.size() > kFarObjCache) {
        auto old = g_foVB.end();
        for (auto it = g_foVB.begin(); it != g_foVB.end(); ++it)
            if (it->second.used != frame && (old == g_foVB.end() || it->second.used < old->second.used)) old = it;
        if (old == g_foVB.end()) break;
        farObjFree(old->second, false);
        g_foVB.erase(old);
    }
    g_stats.farObjTiles = (int)g_foVB.size();
    *palette = g_foTex;
    *zScale = zs;
    return !out.empty();
}

bool g_packHasPortals = false;   // 6.57g: a model with a portal table was loaded: the pack is from 6.42 on (a group without portals then has no opening)

static void localLightsLoad();   // lighting phase 4 (below)
bool streamerInit(PackIndex* index, char* err, size_t errLen) {
    // Reject impossible slot allocations before multiplying size by the
    // minimum slot count (size_t is 32-bit on Vita).
    if (!index || !index->maxTerrainSize || index->maxTerrainSize > UINT32_MAX - 127u ||
        ((index->maxTerrainSize + 127u) & ~127u) > linearSpaceFree() / 9) {
        snprintf(err, errLen, "terrain slot exceeds streaming memory budget");
        return false;
    }
    g_displayRaces.clear();
    g_raceModels.clear();
    g_raceModelsLoaded = false;
    g_index = index;
    for (auto& row : g_terrainRows) row = 0;
    for (const auto& e : index->entries)
        if (e.type == W3D_ENTRY_TERRAIN && e.id < 4096)
            g_terrainRows[e.id / 64] |= uint64_t(1) << (e.id % 64);
    g_collisionRetry.clear(); // after previous map shutdown/drain, not on ordinary tile eviction
    g_havePhysicsFeet = false;
    g_quit = false;   // a map change shuts the streamer down and starts it again on the next pack
    g_freeSlots.clear();
    g_pool = nullptr;
    for (int& f : g_ioFiles) f = -1;
    for (int k = 0; k < index->fileCount; ++k) {
        g_ioFiles[k] = open(index->files[k], O_RDONLY);
        if (g_ioFiles[k] < 0) { snprintf(err, errLen, "cannot reopen %s", index->files[k]); return false; }
    }
    LightLock_Init(&g_ioLock);
    g_ioWorkers = kWorkers;
    g_ioGlue = kWorkers > 1;
    if (FILE* safe = fopen("sdmc:/3ds/w3dproto/io_safe.txt", "rb")) {
        fclose(safe);
        g_ioWorkers = 1;
        g_ioGlue = false;
    }
    g_ioReads = 0;
    g_ioGluedJobs = 0;

    // White 8x8 stand-in texture.
    C3D_TexInit(&g_white.tex, 8, 8, GPU_RGB565);
    u16* px = (u16*)linearAlloc(128);
    for (int i = 0; i < 64; ++i) px[i] = 0xFFFF;
    GSPGPU_FlushDataCache(px, 128);
    C3D_TexUpload(&g_white.tex, px);
    linearFree(px);
    C3D_TexSetWrap(&g_white.tex, GPU_REPEAT, GPU_REPEAT);
    g_white.state = AssetState::Ready;
    g_white.refs = 1 << 30;

    // Terrain slot pool: up to half of the free linear heap, 9..36 slots
    // (36 = a 5x5 load radius plus a ring that is still being released).
    g_slotSize = (index->maxTerrainSize + 127) & ~127u;
    u32 freeLin = linearSpaceFree();
    g_slotCount = std::clamp((int)(freeLin / 2 / g_slotSize), 9, 36);
    while (g_slotCount >= 9 && !(g_pool = (uint8_t*)linearAlloc((size_t)g_slotSize * g_slotCount))) g_slotCount -= 4;
    if (!g_pool) { snprintf(err, errLen, "no linear memory for the terrain pool"); return false; }
    for (int i = g_slotCount - 1; i >= 0; --i) g_freeSlots.push_back(i);
    g_stats.slotsTotal = g_slotCount;

    // A private collision payload reserve sized from the map's largest
    // twelve critical entries (four protected tiles, three payload types).
    // Limit it to 8 MiB and one eighth of remaining linear memory; no visual
    // allocation can consume its backing block. Huge packs can exceed this
    // budget and still use normal allocation / fail-closed retry.
    uint32_t largest[12]{};
    for (const W3dEntry& e : index->entries) {
        if (e.type!=W3D_ENTRY_GROUND && e.type!=W3D_ENTRY_LIQUID && e.type!=W3D_ENTRY_COLLISION) continue;
        uint32_t size=terrain_guard::CollisionReserve::round(e.size);
        for(auto& n:largest) if(size>n) std::swap(size,n);
    }
    uint64_t total=0;
    for(auto n:largest) total+=n;
    const uint32_t reserveBytes=uint32_t(std::min<uint64_t>(total,std::min<uint32_t>(8u<<20,linearSpaceFree()/8))) & ~127u;
    g_collisionReserveBacking=reserveBytes ? (uint8_t*)linearAlloc(reserveBytes) : nullptr;
    g_collisionReserve.reset(g_collisionReserveBacking,reserveBytes);
    g_stats.physicsReserveBytes=g_collisionReserve.capacity();
    g_stats.physicsReserveUsed=0;

    // IO thread: core 2 on New 3DS, else core 1 with a CPU-time grant, else synchronous.
    LightLock_Init(&g_lock);
    LightEvent_Init(&g_wake, RESET_ONESHOT);
    LightEvent_Init(&g_wake2, RESET_ONESHOT);
    s32 prio = 0x30;
    svcGetThreadPriority(&prio, CUR_THREAD_HANDLE);
    bool n3ds = false;
    APT_CheckNew3DS(&n3ds);
    if (n3ds) {
        g_thread = threadCreate(workerMain, NULL, 32 * 1024, prio - 1, 2, false);
        if (g_thread) g_stats.workerCore = 2;
    }
    if (!g_thread && R_SUCCEEDED(APT_SetAppCpuTimeLimit(30))) {
        g_thread = threadCreate(workerMain, NULL, 32 * 1024, prio - 1, 1, false);
        if (g_thread) g_stats.workerCore = 1;
    }
    if (!g_thread) {
        g_thread = threadCreate(workerMain, NULL, 32 * 1024, prio + 1, 0, false);
        if (g_thread) g_stats.workerCore = 0;
    }
#if defined(W3D_COMPAT)
    if (g_thread && g_ioWorkers > 1) g_thread2 = threadCreate(workerMain2, NULL, 64 * 1024, prio - 1, 1, false);
#endif

    farLoad();   // 6.24 (after the worker: the atlas is read like any texture)
    farObjLoad();   // 6.29
    localLightsLoad();
    return true;
}

// Lighting phase 4: the map's optional LLIT catalog. Absent or rejected: no local lights, legacy appearance.
static LocalLightLoad g_localLightStatus = LocalLightLoad::Absent;
static uint32_t g_localLightSerialized = 0, g_localLightPeak = 0;
static constexpr uint32_t kLocalLightCap = 8u * 1024u * 1024u;   // provisional (not measured); see LIGHTING_CHECKLIST 9.06
static void localLightsLoad() {
    g_localLights.clear();
    g_localLightSerialized = g_localLightPeak = 0;
    g_localLightStatus = LocalLightLoad::Absent;
    const uint32_t size = streamerEntrySize(W3D_ENTRY_LOCAL_LIGHT, 0);
    if (!size) return;
    g_localLightSerialized = size;
    if (size > kLocalLightCap) { g_localLightStatus = LocalLightLoad::TooLarge; return; }
    std::vector<uint8_t> b(size);   // transient: freed before the first frame
    if (!streamerReadEntry(W3D_ENTRY_LOCAL_LIGHT, 0, b.data(), size)) { g_localLightStatus = LocalLightLoad::ReadFailed; return; }
    if (!g_localLights.load(b.data(), b.size())) { g_localLightStatus = LocalLightLoad::Invalid; return; }
    g_localLightStatus = LocalLightLoad::Loaded;
    g_localLightPeak = (uint32_t)(b.capacity() + g_localLights.residentBytes());   // the read buffer and the arrays coexist here
}

const char* streamerLocalLightStatusName(LocalLightLoad s) {
    switch (s) {
        case LocalLightLoad::Absent: return "absent (pack has no LLIT)";
        case LocalLightLoad::Loaded: return "loaded";
        case LocalLightLoad::TooLarge: return "rejected: over the 8 MiB cap";
        case LocalLightLoad::ReadFailed: return "rejected: read failed";
        case LocalLightLoad::Invalid: return "rejected: malformed";
    }
    return "?";
}

LocalLightStats streamerLocalLightStats() {
    LocalLightStats st;
    st.status = g_localLightStatus;
    st.total = (uint32_t)g_localLights.size();
    st.active = g_localLights.activeCount();
    st.groups = (uint32_t)g_localLights.groups().size();
    st.tileRefs = (uint32_t)g_localLights.tileRefCount();
    st.serializedBytes = g_localLightSerialized;
    st.residentBytes = (uint32_t)g_localLights.residentBytes();
    st.peakLoadBytes = g_localLightPeak;
    uint32_t tileIds = 0;
    for (TileExt* t : g_tiles) tileIds += (uint32_t)t->localLightIds.capacity();
    st.tileListBytes = tileIds * (uint32_t)sizeof(uint32_t);
    return st;
}

// The building group whose floor is the first thing under p, with p in its model space and the floor's light there; null: none.
static const Instance* floorGroupUnder(const float p[3], float rgba[4], float modelP[3]) {
    constexpr float kBelow = 60.0f;   // (a flyer in a tall hall)
    float bestZ = p[2] - kBelow;
    const Instance* hit = nullptr;
    for (TileExt* t : g_tiles) {
        if (t->doomed || t->state != TileState::Ready) continue;
        const auto& ids = t->lists.floor;
        const size_t count = t->complete ? ids.size() : t->instances.size();
        for (size_t j = 0; j < count; ++j) {
            const Instance& in = t->instances[t->complete ? ids[j] : j];
            Model* m = in.model;
            if (!m || !m->building || !m->h || in.scale <= 0.0f) continue;
            const float d[3] = {p[0] - in.pos[0], p[1] - in.pos[1], p[2] - in.pos[2]};
            const float reach = in.radius + 1.0f;
            if (d[0] * d[0] + d[1] * d[1] > reach * reach || d[2] > reach + kBelow || d[2] < -reach) continue;
            float local[3];
            wmoportal::unrotate(in.rot, d, local);
            for (int k = 0; k < 3; ++k) local[k] /= in.scale;
            const W3dModelHeader& h = *m->h;
            if (local[0] < h.bmin[0] || local[0] > h.bmax[0] || local[1] < h.bmin[1] || local[1] > h.bmax[1] || local[2] < h.bmin[2]) continue;
            if (!m->floorMesh.built) m->floorMesh = charlight::buildFloor(m->blob, m->size);
            float c[4], z;
            if (!charlight::floorUnder(m->blob, m->floorMesh, m->roomLit ? m->vertexColors : nullptr, local, (p[2] - bestZ) / in.scale, c, &z)) continue;
            bestZ = p[2] - (local[2] - z) * in.scale;
            memcpy(rgba, c, sizeof c);
            memcpy(modelP, local, sizeof local);
            hit = &in;
        }
    }
    float ground;
    bool hole = false;
    if (hit && streamerGroundHeightEx(p[0], p[1], &ground, &hole) && !hole && ground <= p[2] && ground > bestZ + 0.05f) return nullptr;   // on the ground over a cellar
    return hit;
}
bool streamerFloorLight(const float p[3], float rgba[4]) {
    float local[3];
    return floorGroupUnder(p, rgba, local) != nullptr;
}
bool streamerRoomFog(const float p[3], RoomFog* out) {
    float c[4], local[3];
    const Instance* in = floorGroupUnder(p, c, local);
    const W3dRoomFogTable* t = in && in->model->interior ? w3d_model_room_fog(in->model->blob, in->model->size) : nullptr;
    if (!t) return false;
    RoomFog r;
    for (uint32_t i = 0; i < t->count; ++i) {
        const W3dRoomFog& f = w3d_room_fogs_of(t)[i];
        const float w = w3d_room_fog_share(&f, local);
        if (w <= 0.0f) continue;
        // over what is there already (the zone's fog counts as the rest of the share)
        const float keep = r.share * (1.0f - w), all = keep + w;
        for (int k = 0; k < 3; ++k) r.rgb[k] = (r.rgb[k] * keep + f.rgb[k] / 255.0f * w) / all;
        r.start = (r.start * keep + f.start * w) / all;
        r.end = (r.end * keep + f.end * w) / all;
        r.share = all;
    }
    *out = r;
    return r.share > 0.0f;
}
size_t streamerDoodadsNear(const float p[3], float radius, DoodadLightView* out, size_t max) {
    size_t n = 0;
    const float r2 = radius * radius;
    for (TileExt* t : g_tiles) {
        if (t->doomed || t->state != TileState::Ready) continue;
        for (const Instance& in : t->instances) {
            if (!in.model) continue;
            const float d[3] = {in.pos[0] - p[0], in.pos[1] - p[1], in.pos[2] - p[2]};
            const float dd = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
            if (dd > r2) continue;
            DoodadLightView v;
            v.modelId = in.model->id;
            memcpy(v.pos, in.pos, sizeof v.pos);
            v.dist = sqrtf(dd);
            v.buildingGroup = in.model->building;
            v.bakedColors = in.model->vertexColors != nullptr;
            v.bakedInterior = v.bakedColors && in.model->interior;
            v.hasAuthoredLight = in.hasAuthoredLight;
            memcpy(v.authoredLight, in.authoredLight, 4);
            memcpy(v.ambientLight, in.ambientLight, 4);
            v.indoorRule = !v.bakedColors && in.hasAuthoredLight;
            v.batched = in.sgroup >= 0;
            v.owner = in.owner;
            if (in.model->h && in.model->subs) {
                v.parts = (uint16_t)in.model->h->submeshCount;
                for (uint32_t k = 0; k < in.model->h->submeshCount; ++k) {
                    const W3dSubmesh& sm = in.model->subs[k];
                    if (k < sizeof v.partMap - 1) {
                        char c = sm.blend == W3D_BLEND_OPAQUE ? 'O' : sm.blend == W3D_BLEND_ALPHAKEY ? 'K' : sm.blend == W3D_BLEND_ALPHA ? 'A' : 'D';
                        if (sm.flags & W3D_SUBF_UNLIT) c = (char)(c + 32);
                        v.partMap[k] = c;
                    }
                    if (sm.flags & W3D_SUBF_UNLIT) ++v.unlitParts;
                    if (sm.blend == W3D_BLEND_ALPHA || sm.blend == W3D_BLEND_ADD) ++v.blendedParts;
                }
            }
            if (n < max) out[n++] = v;
            else if (v.dist < out[n - 1].dist) out[n - 1] = v;
            else continue;
            for (size_t i = n - 1; i > 0 && out[i].dist < out[i - 1].dist; --i) std::swap(out[i], out[i - 1]);
        }
    }
    return n;
}

static void localLightView(uint32_t id, const float p[3], LocalLightView& v) {
    const W3dLocalLight& l = g_localLights.light(id);
    v.id = id;
    memcpy(v.pos, l.pos, sizeof v.pos);
    v.intensity = l.intensity;
    v.attStart = l.attenuationStart;
    v.attEnd = l.attenuationEnd;
    memcpy(v.rgba, l.rgba, 4);
    memcpy(v.control, l.control, 4);
    v.refs = g_localLights.references(id);
    v.groupCount = l.groupCount;
    v.shownGroups = 0;
    const auto& g = g_localLights.groups();
    for (uint32_t i = 0; i < l.groupCount && v.shownGroups < kLocalLightViewGroups; ++i)
        if (l.firstGroup + i < g.size()) v.groups[v.shownGroups++] = g[l.firstGroup + i];
    const float d[3] = {l.pos[0] - p[0], l.pos[1] - p[1], l.pos[2] - p[2]};
    v.dist = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
}

// Walk active IDs in catalog order so equal distances retain the original tie break.
size_t streamerLocalLightsNear(const float p[3], float radius, LocalLightView* out, size_t max) {
    if (!max) return 0;
    size_t n = 0;
    const float r2 = radius * radius;
    g_localLights.eachActive([&](uint32_t id) {
        const W3dLocalLight* l = g_localLights.active(id);
        if (!l) return;
        const float d[3] = {l->pos[0] - p[0], l->pos[1] - p[1], l->pos[2] - p[2]};
        const float dd = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
        if (dd > r2) return;
        if (n==max && sqrtf(dd)>=out[n-1].dist) return;
        LocalLightView v;
        localLightView(id, p, v);
        if (n < max) out[n++] = v;
        else if (v.dist < out[n - 1].dist) out[n - 1] = v;
        else return;
        for (size_t i = n - 1; i > 0 && out[i].dist < out[i - 1].dist; --i) std::swap(out[i], out[i - 1]);
    });
    return n;
}

static void objWmoClear();   // 6.59 (below)

void streamerShutdown() {
#ifndef W3D_PC_TEST
    // Stage 6: texture copies queued in the last frame read staging buffers and write textures that are freed below at
    // once; they ran at the start of that frame's GPU work, two vertical blanks later they are long done.
    gspWaitForVBlank();
    gspWaitForVBlank();
#endif
    if (g_thread) {
        g_quit = true;
        wakeWorkers();
        threadJoin(g_thread, U64_MAX);
        threadFree(g_thread);
        g_thread = nullptr;
        if (g_thread2) {
            threadJoin(g_thread2, U64_MAX);
            threadFree(g_thread2);
            g_thread2 = nullptr;
        }
    }
    // Complete every outstanding job (unrun ones as failed) through the normal path,
    // so assets orphaned while loading are freed exactly as during play.
    objWmoClear();    // 6.59
    farObjUnload();   // 6.29
    farUnload();   // 6.24: (the atlas is released before the jobs are drained: a read still running frees it on completion)
    // Completions may submit follow-up jobs (display -> model -> textures): loop until drained.
    for (;;) {
        for (Job* j : g_requests) j->ok = false;
        for (Job* j : g_incoming) j->ok = false;
        std::deque<Job*> left;
        left.swap(g_done);
        left.insert(left.end(), g_requests.begin(), g_requests.end());
        left.insert(left.end(), g_incoming.begin(), g_incoming.end());
        g_requests.clear();
        g_incoming.clear();
        if (left.empty()) break;
        for (Job* j : left) onJobDone(j);
    }
    // Displays still held by the caller (normally none): force-release.
    for (auto& [id, d] : std::unordered_map<uint32_t, CreatureDisplay*>(g_displays)) {
        d->refs = 1;
        streamerReleaseDisplay(d);
    }
    for (auto& [key, d] : std::unordered_map<uint64_t, CreatureDisplay*>(g_playerDisplays)) {
        d->refs = 1;
        streamerReleaseDisplay(d);
    }
    for (auto& [id, c] : g_chars) { free(c->blob); delete c; }
    g_chars.clear();
    for (auto& [id, it] : g_items) delete it;   // none left normally
    g_items.clear();
    for (auto& [id, c] : g_charImgs) { free(c->data); delete c; }   // none left normally
    g_charImgs.clear();
    // Drop everything; the GPU is idle at shutdown.
    while (!g_tiles.empty()) {
        TileExt* t = g_tiles.back();
        t->pendingJobs = 0;
        finishTileRelease(t);
    }
    for (auto& d : g_deferred) d.frame = g_frame - 10;
    processDeferred();
    // All worker jobs and tile buffers have been drained above.
    if (g_collisionReserveBacking) linearFree(g_collisionReserveBacking);
    g_collisionReserveBacking=nullptr;
    g_collisionReserve.reset();
    g_stats.physicsReserveBytes=g_stats.physicsReserveUsed=0;
    if (g_pool) linearFree(g_pool);
    g_pool = nullptr;
    g_freeSlots.clear();
    g_deferred.clear();
    g_retry.clear();
    for (int& f : g_ioFiles) {
        if (f >= 0) close(f);
        f = -1;
    }
    g_localLights.clear();
    g_localLightStatus = LocalLightLoad::Absent;
    g_localLightSerialized = g_localLightPeak = 0;
    g_index = nullptr;
    g_collisionRetry.clear();
    g_havePhysicsFeet = false;
    C3D_TexDelete(&g_white.tex);
}

uint32_t streamerNowMs() { return (uint32_t)(uint64_t)ticksToMs(svcGetSystemTick()); }
#ifdef W3D_PC_TEST
void streamerTestCollisionNormalAllocFail(bool fail) { g_testNormalAllocFail=fail; }
void streamerTestCollisionFaults(uint32_t readType, unsigned reads, uint32_t allocType, unsigned allocations) {
    auto kind = [](uint32_t type) {
        return type == W3D_ENTRY_TERRAIN ? JobKind::Terrain : type == W3D_ENTRY_GROUND ? JobKind::Ground :
            type == W3D_ENTRY_LIQUID ? JobKind::Liquid : type == W3D_ENTRY_CREATURE ? JobKind::Creature :
            type == W3D_ENTRY_CHARACTER ? JobKind::CharInfo : type == W3D_ENTRY_DISPLAY ? JobKind::Display : JobKind::Collision;
    };
    g_testReadKind = uint32_t(kind(readType));
    g_testAllocKind = uint32_t(kind(allocType));
    g_testReadCount = reads;
    g_testAllocCount = allocations;
}
#endif

bool streamerHasDisplay(uint32_t displayId) { return g_index && g_index->find(W3D_ENTRY_DISPLAY, displayId); }

void streamerSetView(float yaw) {
    g_fwd[0] = cosf(yaw);
    g_fwd[1] = sinf(yaw);
    g_haveFwd = true;
}

void streamerSetBoost(bool on) { g_boost = on; }
void streamerSetWorldWanted(bool on) { g_worldWanted = on; }
void streamerSetNavWanted(bool on) { g_navWanted = on; }
size_t streamerNavTiles(uint32_t* ids, const uint8_t** blobs, uint32_t* sizes, size_t max) {
    size_t n = 0;
    for (const TileExt* t : g_tiles)
        if (n < max && !t->doomed && t->navReady && t->nav) {
            ids[n] = w3d_tile_id(t->tx, t->ty);
            blobs[n] = t->nav;
            sizes[n++] = t->navSize;
        }
    return n;
}
void streamerSetCollisionAnchor(const float* feet) {
    g_havePhysicsFeet = feet && std::isfinite(feet[0]) && std::isfinite(feet[1]) && std::isfinite(feet[2]) &&
                       std::abs(feet[0]) <= 64.0f*kTileSize && std::abs(feet[1]) <= 64.0f*kTileSize;
    if (g_havePhysicsFeet) memcpy(g_physicsFeet,feet,sizeof g_physicsFeet);
}

// The texture side of the frame: player bodies and texture uploads. Inside a frame the GX copies are queued with the
// frame's GPU work (no wait); outside one each waits for the GPU (loading loops, where it is idle anyway).
// 6.50: textures living in linear memory go back to VRAM once there is room, the most wanted (nearest) first. Before, a texture
// moved out for a render target (3D / 800x240: streamerEvictVram) or uploaded while VRAM was full stayed in the slower memory for the
// rest of the session - perf log: after switching to 800x240 in the world 3582 KB of textures sat in linear memory with 2.7-3.3 MB
// of VRAM free, also back in 400x240. Inside the frame only (the GX copy is queued ahead of the frame's drawing, as uploads are), when
// no upload waits, one texture every other frame, keeping 256 KB of VRAM free for new uploads; the linear copy is freed two frames
// later (the frame's earlier commands may still sample it).
static void promoteTextures() {
#ifndef W3D_PC_TEST
    if (!g_uploads.empty() || (g_frame & 1) || g_gxCopies >= 6) return;
    if (g_stats.texLinear == 0) return;
    constexpr u32 kKeepForUploads = 256 * 1024;
    GpuTex* best = nullptr;
    float bestKey = 0;
    for (const auto& [id, t] : g_tex) {
        if (t->vram || t->state != AssetState::Ready || !t->bytes || t->retry) continue;
        const float k = readKey(t->anchor, t->cls);
        if (!best || k < bestKey) { best = t; bestKey = k; }
    }
    if (!best) return;
    GpuTex* t = best;
    const u32 total = texTotalSize(t->tex);
    if (vramSpaceFree() < total + kKeepForUploads + kVramKeep) return;
    C3D_TexInitParams p{};
    p.width = t->tex.width;
    p.height = t->tex.height;
    p.maxLevel = t->tex.maxLevel;
    p.format = t->tex.fmt;
    p.type = GPU_TEX_2D;
    p.onVram = true;
    C3D_Tex v;
    if (!C3D_TexInitWithParams(&v, NULL, p)) return;   // (no block of that size: fragmented - next time)
    if (texTotalSize(v) != total) { C3D_TexDelete(&v); return; }
    GSPGPU_FlushDataCache(t->tex.data, total);   // (the linear copy was written by the CPU or a GX copy; nothing dirty expected)
    C3D_SyncTextureCopy((u32*)t->tex.data, 0, (u32*)v.data, 0, total, 8);   // (in the frame: queued, returns at once)
    ++g_gxCopies;
    v.param = t->tex.param;
    v.border = t->tex.border;
    v.lodParam = t->tex.lodParam;
    deferFree(FreeKind::TexData, new C3D_Tex(t->tex));
    t->tex = v;
    t->vram = true;
    g_stats.texLinear -= t->bytes;
    g_stats.texVram += t->bytes;
    ++g_stats.texPromoted;
    g_stats.texPromotedBytes += t->bytes;
#endif
}

static void uploadPass(bool inFrame) {
    const u64 a = svcGetSystemTick();
    pumpPlayers();
    const u64 b = svcGetSystemTick();
    g_stats.playersMsLastFrame = ticksToMs(b - a);
    uploadTextures(g_boost ? 14.0 : g_uploads.size() > 24 ? 5.0 : 2.5, !inFrame ? 1 << 30 : g_boost ? 12 : 8);   // (stage 6.3: room for the GPU kicks' entries too)
    if (inFrame) promoteTextures();   // 6.50
    if (inFrame) gtvPump();           // 6.52
    g_stats.uploadMsLastFrame = ticksToMs(svcGetSystemTick() - b);
}

void streamerUploadTextures() {
    g_stats.uploadsLastFrame = 0;
    g_stats.uploadBytesLastFrame = 0;
    uploadPass(true);
    g_stats.uploadsPending = (int)g_uploads.size();
}

void streamerUpdate(const float camPos[3], float drawDist, bool uploadsLater) {
    memcpy(g_cam, camPos, sizeof g_cam);
    const u64 st0 = svcGetSystemTick();
    g_stats.jobsDoneLastFrame = 0;
    g_stats.uploadsLastFrame = 0;
    g_stats.uploadBytesLastFrame = 0;
    // 1. Collect finished IO.
    if (!g_thread) {   // synchronous fallback: a few jobs per frame
        u64 t0 = svcGetSystemTick();
        while (ticksToMs(svcGetSystemTick() - t0) < 4.0) {
            Job* j = nullptr;
            if (!g_requests.empty()) { j = g_requests.back(); g_requests.pop_back(); }
            if (!j) break;
            runJob(j);
            g_done.push_back(j);
        }
    }
    for (;;) {
        LightLock_Lock(&g_lock);
        Job* j = nullptr;
        if (!g_done.empty()) { j = g_done.front(); g_done.pop_front(); }
        LightLock_Unlock(&g_lock);
        if (!j) break;
        onJobDone(j);
        ++g_stats.jobsDoneLastFrame;
    }
    const u64 st1 = svcGetSystemTick();
    g_stats.doneMsLastFrame = ticksToMs(st1 - st0);

    // 2. Player bodies and texture uploads under a frame budget (more while many wait, most of the frame under a loading
    // screen) - here, or in streamerUploadTextures() inside the frame (stage 6: the main loop).
    if (!uploadsLater) uploadPass(false);
    const u64 st3 = svcGetSystemTick();

    // 3. Progressive tiles (stage 5.30): the ground is drawn as soon as it and its textures are in, the water with its
    // textures, each model as soon as it and its textures are (Model::drawable): a city's tile no longer waits for its
    // last barrel before anything of it shows.
    const u64 nowTick = svcGetSystemTick();
    const uint32_t nowMs = (uint32_t)(uint64_t)ticksToMs(nowTick);
    for (size_t i = 0; i < g_waitingModels.size();) {
        Model* m = g_waitingModels[i];
        if (m->texturesReady()) {
            m->drawable = true;
            m->drawableMs = nowMs;
            g_waitingModels[i] = g_waitingModels.back();
            g_waitingModels.pop_back();
        } else {
            ++i;
        }
    }
    g_stats.modelsWaiting = (int)g_waitingModels.size();
    for (TileExt* t : g_tiles) {
        if (t->doomed || !t->th) continue;   // terrain read failed: stays invisible
        if (t->state == TileState::WaitingDeps) {
            bool ground = true;
            for (GpuTex* x : t->ttex) if (x->state != AssetState::Ready) { ground = false; break; }
            if (!ground) continue;
            t->state = TileState::Ready;
            g_localLights.attach(w3d_tile_id(t->tx,t->ty),t->localLightIds);
            t->readyMs = nowMs;
            double ms = ticksToMs(svcGetSystemTick() - t->requestTick);
            g_stats.tileLoads++;
            g_stats.lastTileMs = ms;
            g_stats.maxTileMs = std::max(g_stats.maxTileMs, ms);
            g_stats.sumTileMs += ms;
        }
        if (t->state == TileState::Ready && t->bldgsClosed > 0) updateBuildings(t, nowTick, nowMs);   // stage 6.11
        if (t->state != TileState::Ready || t->complete) continue;
        if (!t->waterReady && t->wh) {
            bool w = true;
            for (GpuTex* x : t->wtex) if (x->state != AssetState::Ready) { w = false; break; }
            t->waterReady = w;
        }
        if (tileDepsReady(t)) {
            t->lists.build(t->instances);
            t->complete = true;
            double ms = ticksToMs(svcGetSystemTick() - t->requestTick);
            g_stats.tileFullLoads++;
            g_stats.lastTileFullMs = ms;
            g_stats.maxTileFullMs = std::max(g_stats.maxTileFullMs, ms);
            g_stats.sumTileFullMs += ms;
        }
    }

    // 3b. Collision around camera and feet. Allocate player-critical collision
    // first; a camera move/look-ahead must not drop support beneath the player.
    // Return reserve-backed published payloads once they leave the protected
    // region, even if their visual tile remains wanted by the camera. An
    // in-flight pointer is never reclaimed until the worker completes.
    for (TileExt* t:g_tiles) if (!t->doomed && !nearPhysics(t->tx,t->ty,kPhysicsKeep)) {
        if (g_collisionReserve.owns(t->grnd)) { freeColl(t->grnd,false); t->grnd=nullptr; }
        if (g_collisionReserve.owns(t->liq)) { freeColl(t->liq,false); t->liq=nullptr; }
        if (g_collisionReserve.owns(t->coll)) {
            freeColl(t->coll,t->collLinear); t->coll=nullptr; g_stats.collBytes-=t->collSize;
        }
    }
    g_stats.physicsPinnedTiles = 0;
    const uint32_t primary=physicsPrimaryTile();
    for (int priority=0; priority<3; ++priority) for (TileExt* t : g_tiles) {
        if (!g_worldWanted) break;   // 6.37: login screens (the tiles are released below)
        if (t->doomed || !t->th) continue;
        const bool pinned = nearPhysics(t->tx,t->ty,kPhysicsKeep);
        const bool underfoot=w3d_tile_id(t->tx,t->ty)==primary;
        if (priority!=(underfoot ? 0 : pinned ? 1 : 2)) continue;
        if (pinned) ++g_stats.physicsPinnedTiles;
        float x0 = (32.0f - t->ty - 1.0f) * kTileSize, y0 = (32.0f - t->tx - 1.0f) * kTileSize;
        float dx = std::max({x0 - camPos[0], 0.0f, camPos[0] - (x0 + kTileSize)});
        float dy = std::max({y0 - camPos[1], 0.0f, camPos[1] - (y0 + kTileSize)});
        float d = sqrtf(dx * dx + dy * dy);
        const uint32_t id = w3d_tile_id(t->tx,t->ty);
        const bool need = d <= kCollLoadDist || nearPhysics(t->tx,t->ty,kPhysicsLoad);
        if (need) {
            const float centre[3] = {x0+kTileSize*0.5f,y0+kTileSize*0.5f,camPos[2]};
            AnchorScope as(centre,kClsColl);
            requestGround(t,t->groundEntry);
            requestLiquid(t,t->liquidEntry);
        }
        if (need && !t->coll && !t->collLoad) {
            const W3dEntry* ce = t->collisionEntry;
            if (!ce || !collisionRetryAllowed(JobKind::Collision,id,nowMs)) continue;
            if (ce->size < sizeof(W3dCollHeader)) {
                collisionFailed(JobKind::Collision,id,w3d_integrity::Error::Header);
                continue;
            }
            bool linear = false;
            uint8_t* buf = allocateCollisionPayload(JobKind::Collision,ce->size,id,pinned,linear);
            if (!buf) {
                noteOom(g_stats.collFailed,ce->size);
                collisionFailed(JobKind::Collision,id,w3d_integrity::Error::None,true);
                continue;
            }
            t->collLoad = new (std::nothrow) CollLoad{t, buf, ce->size, linear};
            if (!t->collLoad) {
                freeColl(buf,linear);
                collisionFailed(JobKind::Collision,id,w3d_integrity::Error::None,true);
                continue;
            }
            const float* interest = pinned ? g_physicsFeet : camPos;
            const float near[3] = {std::clamp(interest[0], x0, x0 + kTileSize), std::clamp(interest[1], y0, y0 + kTileSize), interest[2]};
            AnchorScope as(near, kClsColl);
            submit(JobKind::Collision, ce, buf, t->collLoad);
        } else if (!pinned && d > kCollDropDist && t->coll) {
            freeColl(t->coll, t->collLinear);
            g_stats.collBytes -= t->collSize;
            t->coll = nullptr;
        }
    }

    // 4. Decide the wanted set around the camera.
    int ctx = (int)floorf(32.0f - camPos[1] / kTileSize);
    int cty = (int)floorf(32.0f - camPos[0] / kTileSize);
    int r = drawDist > 450.0f ? 2 : 1;
    if ((2 * r + 1) * (2 * r + 1) > g_slotCount) r = 1;
    // 6.31: the normal heap running dry (tiles' heights, instances, models' tables grow with the ring): back to 3 x 3 and the
    // tiles beyond it are released, until there is room again
    g_stats.heapFree = heapFreeNow();
    if (!g_stats.heapShrunk && g_stats.heapFree < kHeapLow) { g_stats.heapShrunk = true; ++g_stats.heapShrinks; }
    else if (g_stats.heapShrunk && g_stats.heapFree > kHeapOk) g_stats.heapShrunk = false;
    if (g_stats.heapShrunk) r = 1;
    const int keep = g_stats.heapShrunk ? 1 : r + 1;

    // Defer removals until traversal finishes. No snapshot allocation on steady frames.
    static std::vector<TileExt*> retiring;
    retiring.clear();
    for (TileExt* t : g_tiles) {
        if (t->doomed) continue;
        if (!g_worldWanted || (!nearPhysics(t->tx,t->ty,kPhysicsKeep) &&
                              (abs(t->tx - ctx) > keep || abs(t->ty - cty) > keep))) retiring.push_back(t);
    }
    for (TileExt* t : retiring) releaseTile(t);
    retiring.clear();
    if (!g_worldWanted) r = -1;   // 6.37: nothing wanted on the login screens

    struct Want { int tx, ty; float d2; bool ahead; bool physics; };
    static std::vector<Want> want;
    want.clear();
    if (g_worldWanted && g_havePhysicsFeet) {
        const int px = (int)floorf(32.0f-g_physicsFeet[1]/kTileSize);
        const int py = (int)floorf(32.0f-g_physicsFeet[0]/kTileSize);
        for (int tx=px-1; tx<=px+1; ++tx) for (int ty=py-1; ty<=py+1; ++ty) {
            if (tx<0 || tx>=64 || ty<0 || ty>=64 || !nearPhysics(tx,ty,kPhysicsLoad) ||
                !missingTile(tx,ty) ||
                !collisionRetryAllowed(JobKind::Terrain,w3d_tile_id(tx,ty),nowMs)) continue;
            const float dx=(32.0f-ty-0.5f)*kTileSize-g_physicsFeet[0];
            const float dy=(32.0f-tx-0.5f)*kTileSize-g_physicsFeet[1];
            want.push_back({tx,ty,dx*dx+dy*dy,false,true});
        }
    }
    for (int dx = -r; dx <= r; ++dx)
        for (int dy = -r; dy <= r; ++dy) {
            int tx = ctx + dx, ty = cty + dy;
            if (!missingTile(tx, ty) || nearPhysics(tx,ty,kPhysicsLoad) ||
                !collisionRetryAllowed(JobKind::Terrain,w3d_tile_id(tx,ty),nowMs)) continue;
            float cxw = (32.0f - ty - 0.5f) * kTileSize, cyw = (32.0f - tx - 0.5f) * kTileSize;
            float ddx = cxw - camPos[0], ddy = cyw - camPos[1];
            want.push_back({tx, ty, ddx * ddx + ddy * ddy, false, false});
        }
    // 6.24: read ahead - the tiles around the point 300 yards in front of the camera that lie beyond the wanted ring (still
    // within 'keep', so they are not released again): by the time the walker gets there their ground is in. Only into free
    // terrain slots (never evicting for it), after everything of the ring.
    if (g_haveFwd && !g_stats.heapShrunk && g_worldWanted) {
        const float px = camPos[0] + g_fwd[0] * 300.0f, py = camPos[1] + g_fwd[1] * 300.0f;
        const int ptx = (int)floorf(32.0f - py / kTileSize), pty = (int)floorf(32.0f - px / kTileSize);
        for (int dx = -1; dx <= 1; ++dx)
            for (int dy = -1; dy <= 1; ++dy) {
                const int tx = ptx + dx, ty = pty + dy;
                if (std::max(abs(tx - ctx), abs(ty - cty)) != r + 1) continue;   // only the next ring
                if (!missingTile(tx, ty) || nearPhysics(tx,ty,kPhysicsLoad) ||
                !collisionRetryAllowed(JobKind::Terrain,w3d_tile_id(tx,ty),nowMs)) continue;
                const float cxw = (32.0f - ty - 0.5f) * kTileSize, cyw = (32.0f - tx - 0.5f) * kTileSize;
                const float ddx = cxw - camPos[0], ddy = cyw - camPos[1];
                want.push_back({tx, ty, ddx * ddx + ddy * ddy, true, false});
            }
    }
    std::sort(want.begin(), want.end(), [](const Want& a, const Want& b) {
        if (a.physics != b.physics) return a.physics;
        return a.ahead != b.ahead ? !a.ahead : a.d2 < b.d2;
    });

    int loading = 0;
    for (TileExt* t : g_tiles) if (!t->doomed && t->state != TileState::Ready) ++loading;
    for (const Want& w : want) {
        static const int kMaxLoading = (int)tunable("W3D_TILES", 4.0f);
        if (!w.physics && loading >= kMaxLoading) break;   // protected tiles have a bounded (at most four) independent allowance (stage 5.30)
        if (w.ahead && (g_freeSlots.empty() || loading > 0)) break;   // read-ahead: only when the ring is in and a slot is free
        if (g_freeSlots.empty()) {
            // Evict the farthest tile outside the wanted radius.
            TileExt* victim = nullptr;
            int worst = w.physics ? -1 : r;
            for (TileExt* t : g_tiles) {
                if (t->doomed || nearPhysics(t->tx,t->ty,kPhysicsKeep)) continue;
                int d = std::max(abs(t->tx - ctx), abs(t->ty - cty));
                if (d > worst) { worst = d; victim = t; }
            }
            if (victim) releaseTile(victim);
            if (g_freeSlots.empty()) break;   // slot frees after the deferred delay
        }
        if (requestTile(w.tx, w.ty)) ++loading;
    }

    // 5. This frame's reads into the queue, in order.
    const u64 st4 = svcGetSystemTick();
    g_stats.tilesMsLastFrame = ticksToMs(st4 - st3);
    scheduleJobs();
    const u64 st5 = svcGetSystemTick();
    g_stats.scheduleMsLastFrame = ticksToMs(st5 - st4);

    // 6. Ready list + stats.
    g_ready.clear();
    g_stats.tilesLoading = 0;
    for (TileExt* t : g_tiles) {
        if (t->doomed) continue;
        if (t->state == TileState::Ready) g_ready.push_back(t);
        else g_stats.tilesLoading++;
    }
    g_stats.tilesReady = (int)g_ready.size();
    g_stats.slotsUsed = g_slotCount - (int)g_freeSlots.size();
    LightLock_Lock(&g_lock);
    g_stats.jobsQueued = (int)g_requests.size();
    for (int& q : g_stats.queuedByClass) q = 0;
    g_stats.queuedBytes = 0;
    for (const Job* j : g_requests) {
        g_stats.queuedByClass[std::min<int>(j->cls, kStreamClasses - 1)]++;
        g_stats.queuedBytes += j->size;
    }
    g_stats.ioDoneWaiting = (int)g_done.size();
    LightLock_Unlock(&g_lock);
    g_stats.models = (int)g_models.size();
    g_stats.textures = (int)g_tex.size();
    g_stats.uploadsPending = (int)g_uploads.size();
    g_stats.displays = (int)g_displays.size();
    g_stats.players = (int)g_playerDisplays.size();
    g_stats.creatureModels = (int)g_cmodels.size();
    g_stats.retryTextures = (int)g_retry.size();
    g_stats.deferredFrees = (int)g_deferred.size();
    g_stats.updateMsLastFrame = ticksToMs(svcGetSystemTick() - st0);
}

CreatureDisplay* streamerAcquireDisplay(uint32_t displayId) {
    auto it = g_displays.find(displayId);
    if (it != g_displays.end()) {
        if (!it->second->broken()) { it->second->refs++; return it->second; }
        g_displays.erase(it);   // failed: a new one (the old one goes with its last user)
    }
    const W3dEntry* e = g_index->find(W3D_ENTRY_DISPLAY, displayId);
    if (!e || e->size < sizeof(W3dDisplay)) return nullptr;
    CreatureDisplay* d = new CreatureDisplay;
    d->id = displayId;
    d->refs = 1;
    g_displays[displayId] = d;
    submit(JobKind::Display, e, (uint8_t*)&d->d, d, sizeof(W3dDisplay));
    return d;
}

ItemDisplay* streamerAcquireItem(uint32_t displayId) { return acquireItem(displayId); }
void streamerReleaseItem(ItemDisplay* it) { releaseItem(it); }
Model* streamerAcquireItemModel(uint32_t modelId) { return modelId ? acquireModel(modelId) : nullptr; }
void streamerReleaseItemModel(Model* m) { if (m) releaseModel(m); }

int streamerCharInfo(uint32_t race, uint32_t sex, const uint8_t** blob, uint32_t* size) {
    CharInfo* c = acquireCharInfo(w3d_char_id(race, sex));
    if (!c) return -1;
    if (c->state != AssetState::Ready) return 0;
    if (!c->ok) return -1;
    *blob = c->blob;
    *size = c->size;
    return 1;
}

bool streamerReadEntry(uint32_t type, uint32_t id, void* dst, uint32_t size) {
    const W3dEntry* e = g_index ? g_index->find(type, id) : nullptr;
    if (!e || e->size < size) return false;
    FILE* f = fopen(g_index->files[g_index->fileIndex(e)][0] ? g_index->files[g_index->fileIndex(e)] : g_index->path, "rb");
    if (!f) return false;
    const bool ok = w3dSeek64(f, e->offset) && fread(dst, 1, size, f) == size;
    fclose(f);
    return ok;
}

// WoWVita: the IO set-up and its counters, for perf_events.txt
const char* streamerIoStatus() {
    static char b[200];
    snprintf(b, sizeof b, "%d IO worker(s)%s, glued reads %s, one shared descriptor per pack file%s; %u card reads, %u jobs in glued reads",
             g_thread2 ? 2 : (g_thread ? 1 : 0), g_ioWorkers > 1 && g_thread && !g_thread2 ? " (the second did not start)" : "",
             g_ioGlue ? "on" : "off", g_ioWorkers < kWorkers ? " (io_safe.txt)" : "", (unsigned)g_ioReads.load(),
             (unsigned)g_ioGluedJobs.load());
    return b;
}

uint8_t streamerDisplayRace(uint32_t displayId) {
    // Zero is unknown or not ready. Neither consumes an encounter roll.
    if (!g_index || !displayId) return 0;
    auto it = g_displayRaces.find(displayId);
    if (it != g_displayRaces.end()) return it->second;
    if (!g_raceModelsLoaded) {
        bool pending = false;
        g_raceModels.clear();
        for (const auto& e : g_index->entries) {
            if (e.type != W3D_ENTRY_CHARACTER) continue;
            CharInfo* c = acquireCharInfo(e.id);
            if (!c || c->state != AssetState::Ready) { pending = true; continue; }
            if (c->ok) g_raceModels.push_back(*w3d_char(c->blob));
        }
        if (pending) return 0;
        g_raceModelsLoaded = true;
    }
    if (!g_index->find(W3D_ENTRY_DISPLAY, displayId)) {
        g_displayRaces.emplace(displayId, 0);
        return 0;
    }
    // The renderer owns display references. Wait for its existing asynchronous job.
    auto d = g_displays.find(displayId);
    if (d == g_displays.end() || d->second->state != AssetState::Ready) return 0;
    const uint8_t race = d->second->failed ? 0 :
        w3d_model_race(d->second->d.modelId, g_raceModels.data(), (uint32_t)g_raceModels.size());
    g_displayRaces.emplace(displayId, race);
    return race;
}

uint32_t streamerEntrySize(uint32_t type, uint32_t id) {
    const W3dEntry* e = g_index ? g_index->find(type, id) : nullptr;
    return e ? e->size : 0;
}

// 6.59: buildings as game objects (Turtle WoW's houses, towers, ruins). The entry is small (parts + collision): read at once on
// the first ask; the parts' models load as any model does and are drawn once ready.
static std::unordered_map<uint32_t, ObjWmo*> g_objWmo;
struct ObjWmoFailure { terrain_guard::Retry retry; float radius=4096.0f; };
static std::unordered_map<uint32_t, ObjWmoFailure> g_objWmoMissing;
struct UnknownObj { float x,y,radius; };
static std::vector<UnknownObj> g_objUnknown;
bool streamerHasObjWmo(uint32_t displayId) { return g_index && g_index->find(W3D_ENTRY_OBJWMO, displayId) != nullptr; }
const ObjWmo* streamerObjWmo(uint32_t displayId, const float at[3], uint32_t nowMs) {
    auto it = g_objWmo.find(displayId);
    if (it != g_objWmo.end()) { it->second->lastUseMs = nowMs; return it->second; }
    if (!streamerHasObjWmo(displayId)) return nullptr;
    auto& failure=g_objWmoMissing[displayId];
    if (!failure.retry.allowed(nowMs)) return nullptr;
    auto fail=[&](bool malformed,bool allocation=false)->const ObjWmo*{
        failure.retry.fail(nowMs,malformed);
        if(malformed){failure.radius=4096.0f;++g_stats.integrityRejected;}
        else if(allocation)++g_stats.integrityAllocFailed;
        else ++g_stats.integrityReadFailed;
        return nullptr;
    };
    const uint32_t size = streamerEntrySize(W3D_ENTRY_OBJWMO, displayId);
    constexpr uint64_t maxSize=sizeof(W3dObjWmoHeader)+uint64_t(W3D_OBJWMO_MAX_PARTS)*sizeof(W3dPlacement)+uint64_t(W3D_OBJWMO_MAX_COLL)*36;
    if(size<sizeof(W3dObjWmoHeader)||size>maxSize)return fail(true);
    W3dObjWmoHeader header{};
    if(!streamerReadEntry(W3D_ENTRY_OBJWMO,displayId,&header,sizeof header))return fail(false);
    if(std::isfinite(header.radius)&&header.radius>=0&&header.radius<=4096.0f)failure.radius=header.radius;
    // Bound scratch before allocation, and never treat a failed read as a
    // nonexistent deck. Retry transient failures; quarantine malformed assets.
    std::unique_ptr<uint8_t, decltype(&free)> b(static_cast<uint8_t*>(malloc(size)),&free);
    if(!b)return fail(false,true);
    if(!streamerReadEntry(W3D_ENTRY_OBJWMO,displayId,b.get(),size))return fail(false);
    if(!w3d_objwmo_valid(b.get(),size))return fail(true);
    const auto* h=reinterpret_cast<const W3dObjWmoHeader*>(b.get());
    if(!std::isfinite(h->radius)||h->radius<0||h->radius>4096.0f)return fail(true);
    if(h->collTriCount)for(int k=0;k<3;++k)
        if(!std::isfinite(h->bmin[k])||!std::isfinite(h->bmax[k])||h->bmin[k]>h->bmax[k]||
           std::fabs(h->bmin[k])>4096||std::fabs(h->bmax[k])>4096)return fail(true);
    const auto* parts=reinterpret_cast<const W3dPlacement*>(b.get()+sizeof *h);
    for(uint32_t i=0;i<h->partCount;++i){
        if(!std::isfinite(parts[i].scale)||parts[i].scale<=0||parts[i].scale>100)return fail(true);
        for(int k=0;k<3;++k)if(!std::isfinite(parts[i].pos[k])||!std::isfinite(parts[i].rot[k]))return fail(true);
    }
    const float* c=reinterpret_cast<const float*>(parts+h->partCount);
    for(uint32_t i=0;i<h->collTriCount*3;++i){
        const float* v=c+i*3;
        for(int k=0;k<3;++k)if(!std::isfinite(v[k])||v[k]<h->bmin[k]-0.05f||v[k]>h->bmax[k]+0.05f){
            failure.radius=4096;return fail(true);
        }
        if(std::hypot(v[0],v[1])>h->radius+0.05f){failure.radius=4096;return fail(true);}
    }
    std::unique_ptr<ObjWmo> owned(new(std::nothrow) ObjWmo);
    if(!owned)return fail(false,true);
    ObjWmo* o=owned.get();
    o->radius = h->radius;
    memcpy(o->bmin,h->bmin,sizeof o->bmin);
    memcpy(o->bmax,h->bmax,sizeof o->bmax);
    if(h->collTriCount&&!objcoll::build(c,h->collTriCount,o->collBlob))return fail(true);
    const W3dPlacement* p = parts;
    if (h->lightCount) o->lights.assign(w3d_objwmo_lights(b.get()), w3d_objwmo_lights(b.get()) + h->lightCount);
    {
        size_t li = 0;
        AnchorScope as(at, kClsBuilding);
        for (uint32_t i = 0; i < h->partCount; ++i) {
            const W3dPlacementLight* light = li < o->lights.size() && o->lights[li].placementIndex == i ? &o->lights[li++] : nullptr;
            if (light && furnitureInDaylight(p[i].modelId, *light)) light = nullptr;
            Model* m = acquireModel(p[i].modelId);
            if (!m) continue;
            ObjWmoPart part{m, {p[i].pos[0], p[i].pos[1], p[i].pos[2]}, {p[i].rot[0], p[i].rot[1], p[i].rot[2]}, p[i].scale, light};
            o->parts.push_back(part);
        }
    }
    o->lastUseMs = nowMs;
    g_objWmo[displayId] = owned.release();
    g_objWmoMissing.erase(displayId);
    return o;
}
static void objWmoRelease(ObjWmo* o) {
    for (ObjWmoPart& part : o->parts) releaseModel(part.model);
    delete o;
}
static std::vector<objcoll::Placed> g_objPlaced;   // this frame's (streamerObjWmoPlace)
static std::vector<objcoll::Placed> g_objPrevious;
static std::vector<uint64_t> g_objPrevOwner;
static bool g_movingCollision=false;
static std::vector<uint64_t> g_objOwner;           // 7.08: whose each one is (parallel to g_objPlaced)
uint64_t streamerObjFloorOwner(float x, float y, float zFeet) {
    uint64_t best = 0;
    float bestZ = 0;
    for (size_t i = 0; i < g_objPlaced.size(); ++i) {
        float z;
        if (!objcoll::floorAt(g_objPlaced[i], x, y, zFeet, 0.1f, &z) || zFeet - z > 0.1f) continue;   // (under the feet: standing on it)
        if (!best || z > bestZ) { best = g_objOwner[i]; bestZ = z; }
    }
    return best;
}
bool streamerObjFloorOf(uint64_t owner, float x, float y, float zFeet, float below, float* z, float step) {
    for (size_t i = 0; i < g_objPlaced.size(); ++i) {
        if (g_objOwner[i] != owner) continue;
        float fz;
        if (objcoll::floorAt(g_objPlaced[i], x, y, zFeet, step, &fz) && zFeet - fz <= below) { *z = fz; return true; }
    }
    return false;
}
void streamerObjWmoPlace(const ObjWmo* w, const float pos[3], float yaw, float scale, uint64_t owner) {
    if (!w || w->collBlob.empty() || !std::isfinite(pos[0]) || !std::isfinite(pos[1]) ||
        !std::isfinite(pos[2]) || !std::isfinite(yaw) || !std::isfinite(scale) || scale<=0) return;
    objcoll::Placed pl;
    pl.coll = w->collBlob.data();
    memcpy(pl.pos, pos, sizeof pl.pos);
    pl.yaw = yaw;
    pl.scale = scale;
    pl.radius = w->radius * scale;
    pl.zmin=w->bmin[2];pl.zmax=w->bmax[2];
    if(owner)for(size_t i=0;i<g_objPrevOwner.size();++i)if(g_objPrevOwner[i]==owner&&g_objPrevious[i].coll==pl.coll){
        const auto& p=g_objPrevious[i];
        g_movingCollision|=p.pos[0]!=pl.pos[0]||p.pos[1]!=pl.pos[1]||p.pos[2]!=pl.pos[2]||p.yaw!=pl.yaw||p.scale!=pl.scale;
        break;
    }
    g_objPlaced.push_back(pl);
    g_objOwner.push_back(owner);
}
void streamerObjWmoUnavailable(uint32_t displayId,const float pos[3],float scale) {
    auto it=g_objWmoMissing.find(displayId);
    const float radius=it==g_objWmoMissing.end()?4096.0f:it->second.radius;
    if(std::isfinite(pos[0])&&std::isfinite(pos[1])&&std::isfinite(scale)&&scale>0)
        g_objUnknown.push_back({pos[0],pos[1],radius*scale});
}
bool streamerDynamicCorridorReady(float x,float y,float nx,float ny,float radius) {
    if(!std::isfinite(x)||!std::isfinite(y)||!std::isfinite(nx)||!std::isfinite(ny)||!std::isfinite(radius)||radius<0)return false;
    const float dx=nx-x,dy=ny-y,l2=dx*dx+dy*dy;
    for(const auto& o:g_objUnknown){
        const float t=l2>0?std::clamp(((o.x-x)*dx+(o.y-y)*dy)/l2,0.0f,1.0f):0;
        if(std::hypot(x+t*dx-o.x,y+t*dy-o.y)<=radius+o.radius)return false;
    }
    return true;
}
void streamerObjWmoTick(uint32_t nowMs) {
    g_objUnknown.clear();
    g_objPrevious.swap(g_objPlaced);g_objPlaced.clear();
    g_objPrevOwner.swap(g_objOwner);g_objOwner.clear();
    g_movingCollision=false;
    for (auto it = g_objWmo.begin(); it != g_objWmo.end();) {
        if (nowMs - it->second->lastUseMs > 30000) { objWmoRelease(it->second); it = g_objWmo.erase(it); }
        else ++it;
    }
}
static void objWmoClear() {
    g_objPrevious.clear();g_objPrevOwner.clear();g_movingCollision=false;
    g_objUnknown.clear();
    g_objPlaced.clear();
    g_objOwner.clear();
    for (auto& kv : g_objWmo) objWmoRelease(kv.second);
    g_objWmo.clear();
    g_objWmoMissing.clear();
}

CreatureDisplay* streamerAcquirePlayerDisplay(const W3dLook& look, const uint32_t* equip) {
    uint32_t eq[W3D_BODY_EQ] = {};
    uint64_t key = w3d_look_key(&look);
    if (equip) {
        for (int k = 0; k < W3D_BODY_EQ; ++k) eq[k] = equip[W3D_BODY_EQ_SLOTS[k]];
        key = (key ^ w3d_equip_key(equip)) | (1ull << 63);
    }
    auto it = g_playerDisplays.find(key);
    if (it != g_playerDisplays.end()) {
        if (!it->second->broken()) { it->second->refs++; return it->second; }
        g_playerDisplays.erase(it);
    }
    uint32_t cid = w3d_char_id(look.race, look.sex);
    const W3dEntry* ce = g_index->find(W3D_ENTRY_CHARACTER, cid);
    if (!ce) return nullptr;
    CreatureDisplay* d = new CreatureDisplay;
    d->look = key;
    memcpy(d->eq, eq, sizeof eq);
    d->refs = 1;
    d->build = new PlayerBuild;
    d->build->look = look;
    d->build->chr = acquireCharInfo(cid);
    if (CharInfo* c = d->build->chr; c && c->state == AssetState::Ready && !c->ok) {   // its read failed before: again
        c->state = AssetState::Loading;
        submit(JobKind::CharInfo, ce, c->blob, c);
    }
    g_playerDisplays[key] = d;
    g_pendingPlayers.push_back(d);
    return d;
}

void streamerReleaseDisplay(CreatureDisplay* d) {
    if (!d || --d->refs > 0) return;
    if (d->look) {   // player: nothing of its own is in flight, its pieces are refcounted
        if (auto it = g_playerDisplays.find(d->look); it != g_playerDisplays.end() && it->second == d) g_playerDisplays.erase(it);
        dropBuild(d);
        destroyDisplayNow(d);
        return;
    }
    if (auto it = g_displays.find(d->id); it != g_displays.end() && it->second == d) g_displays.erase(it);
    if (d->state == AssetState::Loading) return;   // freed when its job completes
    destroyDisplayNow(d);
}

void streamerEndFrame() {
    ++g_frame;
    const u64 t0 = svcGetSystemTick();
    processDeferred();
    g_stats.deferredMsLastFrame = ticksToMs(svcGetSystemTick() - t0);
}

const std::vector<Tile*>& streamerReadyTiles() { return g_ready; }
const StreamStats& streamerStats() { return g_stats; }

// The blocks fit now: tried with real allocations (VRAM is only allocated on the main thread).
static bool vramBlocksFit(const uint32_t* blocks, int n) {
    void* got[4] = {};
    uint32_t sum = 0;
    for (int i = 0; i < n && i < 4; ++i) sum += blocks[i];
    if (!vramRoomFor(sum)) return false;   // 6.43: probing them must not take the last bytes of VRAM (vram_guard.hpp)
    bool ok = true;
    for (int i = 0; i < n && i < 4 && ok; ++i) ok = (got[i] = vramAlloc(blocks[i])) != nullptr;
    for (int i = 0; i < n && i < 4; ++i) if (got[i]) vramFree(got[i]);
    return ok;
}

uint32_t streamerEvictVram(const uint32_t* blocks, int n) {
#ifdef W3D_PC_TEST
    (void)blocks; (void)n;
    return 0;
#else
    std::vector<GpuTex*> cand;
    for (const auto& [id, t] : g_tex)
        if (t->vram && t->state == AssetState::Ready && t->bytes && !t->retry) cand.push_back(t);
    std::sort(cand.begin(), cand.end(), [](const GpuTex* a, const GpuTex* b) {   // the least wanted (farthest) first
        return readKey(a->anchor, a->cls) > readKey(b->anchor, b->cls);
    });
    // Stage 6.9: until the blocks themselves fit (a render target is two blocks - colour and depth - each in one piece;
    // 6.5 stopped at enough free bytes in all, and three tries in a row still found no 768 KB piece)
    uint32_t moved = 0;
    for (GpuTex* t : cand) {
        if (vramBlocksFit(blocks, n)) break;
        C3D_TexInitParams p{};
        p.width = t->tex.width;
        p.height = t->tex.height;
        p.maxLevel = t->tex.maxLevel;
        p.format = t->tex.fmt;
        p.type = GPU_TEX_2D;
        p.onVram = false;
        C3D_Tex lin;
        if (!C3D_TexInitWithParams(&lin, NULL, p)) break;   // no linear memory either
        const u32 total = texTotalSize(t->tex);
        // 6.28: the new block is cacheable linear memory that may still have dirty lines in the CPU's data cache (whatever
        // used it before). The GPU writes the copy straight into RAM; a dirty line written back later puts the old bytes
        // over it - textures turned to noise after switching to 3D / 800x240 (the photo on the character screen: the
        // world's textures shared with the scene). Write the lines back and drop them before the copy, drop again after.
        GSPGPU_FlushDataCache(lin.data, total);
        // outside a frame this waits for the GPU first (C3Di_SafeTextureCopy): the old copy is no longer read after it
        C3D_SyncTextureCopy((u32*)t->tex.data, 0, (u32*)lin.data, 0, total, 8);
        GSPGPU_InvalidateDataCache(lin.data, total);
        ++g_stats.texEvicted;
        lin.param = t->tex.param;   // filters, wrap and mip settings as they were
        lin.border = t->tex.border;
        lin.lodParam = t->tex.lodParam;
        C3D_TexDelete(&t->tex);
        t->tex = lin;
        t->vram = false;
        g_stats.texVram -= t->bytes;
        g_stats.texLinear += t->bytes;
        moved += t->bytes;
    }
    return moved;
#endif
}

// 6.52: the GPU test's "vertices in VRAM". Every model, building and merged-doodad buffer lives in linear memory (FCRAM);
// whether the GPU's vertex / index fetch from there is part of the ~0.2-0.3 ms per 1000 triangles is not known. The test holds a
// reserve of VRAM (textures moved out for it, farthest first, as for a render target) and, in its second phase, copies the
// buffers the renderer draws into it; the renderer then draws from the copies. The phase before holds the same reserve unused:
// the difference of the two is what VRAM vertices give (the textures moved out cost both the same).
// Not for play: the copies are never moved or compacted (a bump allocator over the reserve), a freed buffer just forgets its copy.
namespace {
struct GtvBlock { uint8_t* p; u32 size, used; };
struct GtvCopy { uint8_t* vram; u32 bytes; u32 readyFrame; bool queued; };
int g_gtvMode = 0;
std::vector<GtvBlock> g_gtvBlocks;
std::unordered_map<const void*, GtvCopy> g_gtvCopies;
std::vector<const void*> g_gtvWant;
GtVramStats g_gtvStats;
constexpr u32 kGtvBlock = 512 * 1024, kGtvBlocks = 3;

void gtvForget(const void* p) {
    if (!p || g_gtvCopies.empty()) return;
    auto it = g_gtvCopies.find(p);
    if (it == g_gtvCopies.end()) return;
    if (it->second.vram) { --g_gtvStats.buffers; g_gtvStats.bytesUsed -= it->second.bytes; }
    g_gtvCopies.erase(it);   // (its bytes in the reserve stay used: the reserve is a bump allocator)
}

uint8_t* gtvAlloc(u32 bytes) {
    bytes = (bytes + 127u) & ~127u;
    for (GtvBlock& b : g_gtvBlocks)
        if (b.size - b.used >= bytes) { uint8_t* p = b.p + b.used; b.used += bytes; return p; }
    return nullptr;
}

void gtvPump() {
    if (g_gtvMode != 2 || g_gtvWant.empty()) { g_gtvWant.clear(); return; }
    int budget = 6;
    for (const void* src : g_gtvWant) {
        if (budget <= 0 || g_gxCopies >= 10) break;
        auto it = g_gtvCopies.find(src);
        if (it == g_gtvCopies.end() || it->second.vram || !it->second.queued) continue;
        GtvCopy& c = it->second;
        c.queued = false;
        const u32 size = (c.bytes + 15u) & ~15u;   // (GX copies move 16-byte units; the source is linear memory, 16-byte aligned)
        uint8_t* dst = gtvAlloc(size);
        if (!dst) { ++g_gtvStats.misses; continue; }   // (stays asked for no more: the reserve is full)
        GSPGPU_FlushDataCache(src, size);
        C3D_SyncTextureCopy((u32*)src, 0, (u32*)dst, 0, size, 8);   // (in the frame: queued ahead of its drawing, like uploads)
        ++g_gxCopies;
        --budget;
        c.vram = dst;
        c.readyFrame = g_frame + 1;   // drawn from the next frame on
        ++g_gtvStats.buffers;
        g_gtvStats.bytesUsed += c.bytes;
        ++g_gtvStats.copiesTotal;
    }
    g_gtvWant.clear();
}
}  // namespace

const uint8_t* streamerGtVramCopy(const void* src, uint32_t bytes) {
    if (g_gtvMode != 2 || !src || !bytes) return nullptr;
    auto it = g_gtvCopies.find(src);
    if (it == g_gtvCopies.end()) {
        if (bytes > kGtvBlock) return nullptr;   // (bigger than a block: never)
        g_gtvCopies.emplace(src, GtvCopy{nullptr, bytes, 0, true});
        g_gtvWant.push_back(src);
        return nullptr;
    }
    const GtvCopy& c = it->second;
    if (!c.vram) {
        if (c.queued && g_gtvWant.size() < 256) g_gtvWant.push_back(src);   // (still waiting for its turn)
        return nullptr;
    }
    return c.readyFrame <= g_frame && c.bytes == bytes ? c.vram : nullptr;
}

void streamerGtVram(int mode) {
    if (mode == g_gtvMode) return;
    if (mode == 0) {   // release: the GPU may still read the copies for two frames
        for (GtvBlock& b : g_gtvBlocks) deferFree(FreeKind::VramBlock, b.p);
        g_gtvBlocks.clear();
        g_gtvCopies.clear();
        g_gtvWant.clear();
        g_gtvMode = 0;
        g_gtvStats.buffers = 0;
        g_gtvStats.bytesUsed = 0;
        return;
    }
    if (g_gtvBlocks.empty()) {   // take the reserve (outside a frame: the eviction waits for the GPU)
        g_gtvStats = GtVramStats();
        for (u32 k = 0; k < kGtvBlocks; ++k) {
            const uint32_t blocks[1] = {kGtvBlock};
            g_gtvStats.movedTexBytes += streamerEvictVram(blocks, 1);
            if (!vramRoomFor(kGtvBlock)) break;
            uint8_t* p = (uint8_t*)vramAlloc(kGtvBlock);
            if (!p) break;
            g_gtvBlocks.push_back({p, kGtvBlock, 0});
            g_gtvStats.reserveBytes += kGtvBlock;
        }
    }
    g_gtvMode = mode;
}

const GtVramStats& streamerGtVramStats() { return g_gtvStats; }

double streamerTakeMaxReadMs() {
    const double m = g_ioMaxReadMs;
    g_ioMaxReadMs = 0;
    return m;
}

const char* streamerJobKindName(int k) {
    static const char* kN[kStreamJobKinds] = {"terr", "water", "plcm", "coll", "model", "tex", "disp", "crt", "chri", "chimg", "item", "liqd", "grnd"};
    return k >= 0 && k < kStreamJobKinds ? kN[k] : "?";
}
const char* streamerClassName(int c) {
    static const char* kN[kStreamClasses] = {"unit", "tile", "coll", "terrtex", "object", "bldtex", "doodtex", "bldmodel"};
    return c >= 0 && c < kStreamClasses ? kN[c] : "?";
}

// Perf log (stage 6): where the streamer's memory is, walked once a second on the main thread.
void streamerMemory(StreamMemory* o) {
    *o = StreamMemory();
    o->poolBytes = g_slotSize * (uint32_t)g_slotCount;
    o->slotSize = g_slotSize;
    o->poolUsedBytes = g_slotSize * (uint32_t)(g_slotCount - (int)g_freeSlots.size());
    for (const TileExt* t : g_tiles) {
        ++o->tiles;
        o->waterBytes += t->water ? t->waterSize : 0;
        if (t->th) o->heightBytes += (uint32_t)(t->height.capacity() * sizeof(float));   // (built by the IO thread before th is set)
        o->instances += (uint32_t)t->instances.size();
        o->instanceBytes += (uint32_t)(t->instances.capacity() * sizeof(Instance) + t->models.capacity() * sizeof(Model*) +
                                       t->chunks.capacity() * sizeof(Tile::Chunk) + t->reach.capacity() * sizeof(float));
        o->liquidBytes += t->liq ? t->liqSize : 0;
        o->groundBytes += t->grnd ? t->grndSize : 0;
        if (t->coll) (t->collLinear ? o->collLinearBytes : o->collHeapBytes) += t->collSize;
        if (t->collLoad) o->collLoadingBytes += t->collLoad->size;
        if (t->doomed) ++o->tilesDoomed;
        if (t->complete) ++o->tilesComplete;
    }
    for (const auto& [id, m] : g_models) {
        ++o->models;
        if (m->state != AssetState::Ready) { ++o->modelsLoading; o->modelLoadingBytes += m->size; continue; }
        if (!m->h) { ++o->modelsFailed; continue; }
        if (m->building) { ++o->buildings; o->buildingBytes += m->size; if (m->interior) ++o->interiors; }
        else if (m->cls == kClsUnit) { ++o->unitModels; o->unitModelBytes += m->size; }   // worn items, spell effects, login scenes
        else { ++o->doodads; o->doodadBytes += m->size; }
        if (m->fx) ++o->fxModels;
        if (m->drawable) ++o->modelsDrawable;
    }
    for (const auto& [id, m] : g_cmodels) {
        ++o->creatureModels;
        o->creatureBytes += m->size;
    }
    for (const auto& [id, t] : g_tex) {
        ++o->textures;
        const int c = std::min<int>(t->cls, kStreamClasses - 1);
        if (t->state == AssetState::Ready && t->bytes) {
            if (t->vram) { o->texVramByClass[c] += t->bytes; ++o->texVramCount; }
            else { o->texLinearByClass[c] += t->bytes; ++o->texLinearCount; }
            o->texCountByClass[c]++;
        }
        if (t->staging) {
            if (t->state == AssetState::Loading) o->stagingReadingBytes += t->stagingSize;
            else if (t->retry) o->stagingRetryBytes += t->stagingSize;
            else o->stagingUploadBytes += t->stagingSize;
        }
        if (t->retry) ++o->texWhiteNow;
    }
    for (const auto& [k, d] : g_playerDisplays)   // composited bodies are owned by their display (not in g_tex)
        if (d->tex[3] && d->tex[3] != &g_white && d->tex[3]->bytes) {
            ++o->bodyTextures;
            (d->tex[3]->vram ? o->bodyVramBytes : o->bodyLinearBytes) += d->tex[3]->bytes;
        }
    o->displays = (uint32_t)g_displays.size();
    o->playerDisplays = (uint32_t)g_playerDisplays.size();
    o->pendingPlayers = (uint32_t)g_pendingPlayers.size();
    for (const auto& [id, c] : g_charImgs) { ++o->charImgs; o->charImgBytes += c->size; }
    for (const auto& [id, c] : g_chars) o->charInfoBytes += c->size;
    o->items = (uint32_t)g_items.size();
    o->deferred = (uint32_t)g_deferred.size();
    o->indexBytes = g_index ? (uint32_t)(g_index->entries.capacity() * sizeof(W3dEntry) + g_index->fileOf.capacity()) : 0;
    o->indexEntries = g_index ? (uint32_t)g_index->entries.size() : 0;
}
GpuTex* streamerWhiteTexture() { return &g_white; }

static TileExt* tileAt(float wx, float wy) {
    if (!std::isfinite(wx) || !std::isfinite(wy) ||
        std::fabs(wx) > 64.0f * kTileSize || std::fabs(wy) > 64.0f * kTileSize) return nullptr;
    int tx = (int)floorf(32.0f - wy / kTileSize), ty = (int)floorf(32.0f - wx / kTileSize);
    if (unsigned(tx) >= 64 || unsigned(ty) >= 64) return nullptr;
    TileExt* t = g_liveTiles[w3d_tile_id(tx, ty)];
    return t && t->th ? t : nullptr;
}

bool streamerCollisionReadyAt(float wx, float wy) {
    TileExt* t = tileAt(wx, wy);
    if (!t || !g_index) return false;
    // A present-but-unavailable exact ground entry is not the same as a legacy
    // pack with no exact ground. Do not silently walk on the fallback heightfield.
    if (!t->grnd && t->groundEntry) return false;
    if (!t->liq && t->liquidEntry) return false;
    return t->coll || !t->collisionEntry;
}

bool streamerDumpCollisionTile(float wx,float wy,const char* path) {
    const Tile* t=tileAt(wx,wy);
    if (!path || !t || !streamerCollisionReadyAt(wx,wy) || !t->coll || !t->collSize) return false;
    // No visual assets, character information or other tiles are copied.
    const uint32_t count=t->grnd && t->grndSize ? 2u : 1u;
    const uint32_t offset=sizeof(W3dPackHeader);
    const uint64_t indexOffset=uint64_t(offset)+t->collSize+(count==2?t->grndSize:0);
    if (indexOffset+count*sizeof(W3dEntry)>UINT32_MAX) return false;
    const W3dPackHeader h{W3DP_MAGIC,W3DP_VERSION,count,uint32_t(indexOffset)};
    const uint32_t id=w3d_tile_id(t->tx,t->ty);
    const W3dEntry entries[]={{W3D_ENTRY_COLLISION,id,offset,t->collSize},
                              {W3D_ENTRY_GROUND,id,offset+t->collSize,t->grndSize}};
    const std::string tmp=std::string(path)+".tmp";
    FILE* f=std::fopen(tmp.c_str(),"wb");
    if (!f) return false;
    const bool ok=std::fwrite(&h,sizeof h,1,f)==1 &&
        std::fwrite(t->coll,t->collSize,1,f)==1 &&
        (count==1 || std::fwrite(t->grnd,t->grndSize,1,f)==1) &&
        std::fwrite(entries,sizeof(W3dEntry),count,f)==count;
    const bool closed=std::fclose(f)==0;
    if (!ok || !closed || std::rename(tmp.c_str(),path)!=0) {
        std::remove(tmp.c_str()); return false;
    }
    return true;
}

bool streamerTileReadyAt(float wx, float wy) {
    Tile* t = tileAt(wx, wy);
    return t && t->state == TileState::Ready;
}

int streamerFloorsAt(float wx, float wy, int max, float* zs, uint16_t* flags) {   // 6.19b diagnostics
    Tile* t = tileAt(wx, wy);
    return t && t->coll ? w3d_coll_floors_at(t->coll, wx, wy, max, zs, flags) : 0;
}

// 7.12b: a building's floor (WMO, not a doodad) near the feet's height within 2.5 yd around (x, y): the walker is inside a building
// or a cave, not fallen through the open world's ground.
static bool buildingFloorNear(const uint8_t* coll, float x, float y, float zFeet) {
    static const float kOff[9][2] = {{0, 0}, {2.5f, 0}, {-2.5f, 0}, {0, 2.5f}, {0, -2.5f}, {1.8f, 1.8f}, {-1.8f, 1.8f}, {1.8f, -1.8f}, {-1.8f, -1.8f}};
    for (const auto& o : kOff) {
        if (w3d_coll_floor_over(coll, x + o[0], y + o[1], zFeet - 3.0f, zFeet + kStepHeight, W3D_COLL_M2)) return true;
    }
    return false;
}

bool streamerFloorHeight(float wx, float wy, float zFeet, float* out, bool* onFloor, bool* held) {
    float terrain = 0;
    bool hole = false;
    bool haveT = streamerGroundHeightEx(wx, wy, &terrain, &hole);
    // 6.17: in an ADT hole the "terrain" is a membrane filled in over the building's opening (Ironforge's gate): never a floor
    // above the feet - walking in through the gate climbed it step by step and carried the character up the mountain.
    TileExt* t = tileAt(wx, wy);
    const uint8_t* coll = t ? t->coll : nullptr;
    // 6.21: nor where a building's floor lies under the membrane: the opening is open, the walker goes down onto that floor
    if (haveT && hole && !w3d_hole_terrain_usable(coll, wx, wy, zFeet, kStepHeight, terrain)) haveT = false;
    if (held) *held = false;
    // 6.59: floors of game objects that are buildings (Turtle WoW's houses): the highest one within a step of the feet
    bool haveObj = false;
    float objZ = 0;
    for (const objcoll::Placed& pl : g_objPlaced) {
        float z;
        if (objcoll::floorAt(pl, wx, wy, zFeet, kStepHeight, &z) && (!haveObj || z > objZ)) { objZ = z; haveObj = true; }
    }
    if (!haveT && !coll) {
        if (!haveObj) return false;
        *out = objZ;
        if (onFloor) *onFloor = true;
        return true;
    }
    int f = 0;
    *out = w3d_walk_height(coll, wx, wy, zFeet, kStepHeight, haveT ? 1 : 0, terrain, &f);
    if (haveObj && (objZ > *out || *out > zFeet + kStepHeight)) { *out = objZ; f = 1; }   // (on the object's floor, not lifted past it)
    if (!haveT && f == 0) return false;   // (no terrain and no floor or ceiling of a building here: nothing at all)
    // 6.16: below every surface we know (w3d_walk_height then gives the lowest one ABOVE the feet): only a little sinking is
    // corrected that way. Deeper than that we are in a place whose floor is not there (a city inside a mountain - Ironforge,
    // the tram exits - while its collision is still loading, or missing): lifting the character onto the mountain's surface
    // put it high up in the sky. It stays at its height instead (where the server put it) until a floor turns up: while the
    // tile's collision is not loaded yet, or when the surface above is a building's (a ceiling) more than 6 yards up.
    // (Only for those cases: under the open world's ground with nothing of a building around - fallen through - the old lift
    // onto the terrain is the right way back; so is a short lift onto a floor just above, sunk through it.)
    const bool collPending = !coll && t && t->collisionEntry;
    // 7.12b: in a cave, a crypt, a building: a gap in its floor (no floor triangle under this one point) lifted the walker onto the
    // lowest surface above - the cave's roof or the hill over it (Teldrassil: thrown up onto the hillside over the Webwood cave,
    // out only by the hearthstone). With a building's floor around at the feet's height the height is kept: the gap is walked over.
    const bool inBuilding = *out > zFeet + kStepHeight + 1.0f && coll && buildingFloorNear(coll, wx, wy, zFeet);
    if (*out > zFeet + kStepHeight + 1.0f && (collPending || inBuilding || (f != 0 && *out > zFeet + 6.0f))) {
        *out = zFeet;
        f = 1;
        if (held) *held = true;
        ++g_stats.floorHolds;
    }
    if (onFloor) *onFloor = f != 0;
    return true;
}

static bool supportBelowPoint(float wx, float wy, float zMax, float* out, bool* onFloor, bool includeObjects = true,
                              bool skipDoodads = false) {
    if (!std::isfinite(zMax) || !streamerCollisionReadyAt(wx, wy)) return false;
    Tile* t = tileAt(wx, wy);
    bool found = false, building = false;
    float best = 0, z = 0;
    auto add = [&](float candidate, bool isBuilding) {
        const bool better = !found || candidate > best;
        terrain_guard::addSupport(candidate, zMax, found, best);
        if (better && found && best == candidate) building = isBuilding;
    };
    if (t->grnd) {
        W3dGroundHit hit{};
        if (w3d_ground_at(t->grnd, wx, wy, &hit) && !hit.hole) add(hit.z, false);
    } else if (t->th->vertexCount > 4) { // genuine legacy terrain only
        bool hole = false;
        if (streamerGroundHeightEx(wx, wy, &z, &hole) && !hole) add(z, false);
    }
    float above = 0;
    if (t->coll && (w3d_coll_query_filtered(t->coll, wx, wy, zMax, &z, &above, skipDoodads ? W3D_COLL_M2 : 0) & 1)) add(z, true);
    if (includeObjects) for (const objcoll::Placed& obj : g_objPlaced)
        if (objcoll::floorAt(obj, wx, wy, zMax, 0.0f, &z)) add(z, true);
    if (!found) return false;
    *out = best;
    if (onFloor) *onFloor = building;
    return true;
}

// Only packed terrain and WMO collision: no moving or unclassified placed objects.
bool streamerStationarySupport(float wx, float wy, float feet, float* out) {
    if (!std::isfinite(wx) || !std::isfinite(wy) || !std::isfinite(feet) ||
        !streamerCollisionReadyAt(wx,wy)) return false;
    float z=0;
    if (!supportBelowPoint(wx,wy,feet+kStepHeight,&z,nullptr,false) || z<feet-0.6f) return false;
    *out=z;
    return true;
}

bool streamerSupportBelow(float wx, float wy, float zMax, float* out, bool* onFloor) {
    if (!std::isfinite(wx) || !std::isfinite(wy) || !std::isfinite(zMax) ||
        !streamerCollisionReadyAt(wx, wy)) return false;
    float best = 0;
    bool building = false;
    bool found = supportBelowPoint(wx, wy, zMax, &best, &building);
    // Keep the normal case to one point query. Only bridge a microscopic
    // gap at an actual tile boundary with opposing, independently verified
    // support; a unilateral ledge does not become a floor.
    if (!found || zMax - best > 0.15f) {
        constexpr float seam = 0.03f, probe = 0.06f;
        auto pair = [&](float dx, float dy) {
            float a=0,b=0,z=0;
            bool af=false,bf=false;
            const bool haveA=supportBelowPoint(wx-dx,wy-dy,zMax,&a,&af);
            const bool haveB=supportBelowPoint(wx+dx,wy+dy,zMax,&b,&bf);
            if (terrain_guard::seamSupport(a,b,haveA,haveB,af==bf,z) && (!found || z>best)) {
                found=true; best=z; building=af;
            }
        };
        if (std::fabs(wx - std::round(wx/kTileSize)*kTileSize) <= seam) pair(probe,0);
        if (std::fabs(wy - std::round(wy/kTileSize)*kTileSize) <= seam) pair(0,probe);
    }
    if (!found) return false;
    *out=best;
    if (onFloor) *onFloor=building;
    return true;
}

bool streamerArrivalSupport(float wx, float wy, float feet, float* out) {
    float z=0;
    if (!std::isfinite(feet) || !streamerDynamicCorridorReady(wx,wy,wx,wy,kWalkerRadius) || !streamerSupportBelow(wx, wy, feet + kStepHeight, &z) ||
        !terrain_guard::arrivalFloor(feet, z, true, false, false, false, kStepHeight)) return false;
    *out=z;
    return true;
}

// Defined after the shared triangle visitor below.
static bool walkJoint(float x,float y,float feet,float* out,float upper=INFINITY);

bool streamerWalkSupport(float x,float y,float feet,float* out,bool* onFloor) {
    if (!std::isfinite(feet) || !streamerCollisionReadyAt(x,y)) return false;
    float exact=0,joint=0;bool building=false;
    const bool found=streamerSupportBelow(x,y,feet+kStepHeight,&exact,&building);
    if ((!found || exact<feet-terrain_guard::walkJointHeight) && walkJoint(x,y,feet,&joint)) {
        *out=joint;if(onFloor)*onFloor=true;return true;
    }
    // The feet have a radius. A narrow overlap with a building floor can
    // support the walker even when the centre has crossed its edge.
    // Only accept nearby height matches, so a lower floor cannot pull the
    // walker through the edge or an upper storey catch them from below.
    if (!found || exact < feet - 0.15f) {
        constexpr float r = kWalkerRadius * 0.75f;
        const float offsets[8][2]={{r,0},{-r,0},{0,r},{0,-r},
            {r*0.70710678f,r*0.70710678f},{r*0.70710678f,-r*0.70710678f},
            {-r*0.70710678f,r*0.70710678f},{-r*0.70710678f,-r*0.70710678f}};
        float edge=0; bool supported=false;
        for (const auto& off:offsets) {
            float z=0; bool floor=false;
            if (streamerSupportBelow(x+off[0],y+off[1],feet+0.03f,&z,&floor) &&
                floor && z>=feet-0.15f && (!supported || z>edge)) {
                edge=z; supported=true;
            }
        }
        if (supported) { *out=edge; if(onFloor)*onFloor=true; return true; }
    }
    if (!found) return false;
    *out=exact;if(onFloor)*onFloor=building;return true;
}

// Query all intersected terrain tiles and placed object floors. The work
// budget is shared across assets; an incomplete result is never permission.
template<class Visit,class Done>
static bool visitTerrainChord(terrain_sweep::Point a,terrain_sweep::Point b,bool& legacy,Visit visit,Done done,bool objects=true,uint16_t skipFlags=0,bool ground=true,unsigned* filtered=nullptr) {
    if(!terrain_sweep::finite(a)||!terrain_sweep::finite(b)||std::hypot(b.x-a.x,b.y-a.y)>terrain_guard::maxWalkStep||
       !streamerDynamicCorridorReady(a.x,a.y,b.x,b.y,kWalkerRadius))return false;
    const float xs[]={std::min(a.x,b.x)-0.03f,std::max(a.x,b.x)+0.03f};
    const float ys[]={std::min(a.y,b.y)-0.03f,std::max(a.y,b.y)+0.03f};
    Tile* tiles[4]{};unsigned n=0,work=0;
    for(float x:xs)for(float y:ys){
        if(!streamerCollisionReadyAt(x,y))return false;
        Tile* t=tileAt(x,y);
        bool seen=false;for(unsigned i=0;i<n;++i)seen|=tiles[i]==t;
        if(!seen)tiles[n++]=t;
    }
    for(unsigned i=0;i<n;++i){
        const Tile* t=tiles[i];
        if(ground && t->grnd){if(!terrain_sweep::visitGround(t->grnd,a,b,work,visit))return false;}
        else if(t->th->vertexCount>4)legacy=true;
    }
    if(done())return true; // ordinary solid terrain needs no additional COLL scan
    for(unsigned i=0;i<n;++i)if(tiles[i]->coll) {
        if(!terrain_sweep::visitColl(tiles[i]->coll,a,b,work,visit,skipFlags,filtered))return false;
        if(done())return true;
    }
    if(objects)for(const auto& p:g_objPlaced)
        if(!objcoll::visitFloors(p,a,b,work,&visit,[](void* ctx,terrain_sweep::Point u,terrain_sweep::Point v,terrain_sweep::Point w,bool building,bool floorOnly){
            (*static_cast<Visit*>(ctx))(u,v,w,building,floorOnly);
        }))return false;
    return true;
}
// Measure a floor seam from the actual triangle intervals on an extended
// chord. The earlier fixed-radius point probes could miss the opposite floor
// at the edge of a perfectly bridgeable gap. Here every missing interval
// must have a real floor on BOTH sides, within the walker's footprint.
static bool bracketWalkRange(float x,float y,float nx,float ny,float dx,float dy,
                             float reference,float upper,float* jointZ=nullptr) {
    using namespace terrain_sweep;
    constexpr float reach=kWalkerRadius;
    static_assert(terrain_guard::walkJointMaxGap<=reach,"seam must fit the walker footprint");
    const float length=std::hypot(nx-x,ny-y);
    if(!std::isfinite(length)||!std::isfinite(reference)||!std::isfinite(upper)||
       upper<reference||length+2*reach>terrain_guard::maxWalkStep)return false;
    Point a{x-dx*reach,y-dy*reach,upper},b{nx+dx*reach,ny+dy*reach,upper};
    const double extended=std::hypot(b.x-a.x,b.y-a.y);
    if(extended<=0)return false;
    const float lower=reference-kStepHeight;
    Coverage c;bool legacy=false;
    // Doodads and moving/unknown objects must not create synthetic support.
    if(!visitTerrainChord(a,b,legacy,[&](Point u,Point v,Point w,bool,bool){supportBand(a,b,u,v,w,lower,c);},
                         [&]{return c.covered();},false,W3D_COLL_M2)||!c.complete)return false;
    const double ex=double(b.x)-a.x,ey=double(b.y)-a.y;
    auto fraction=[&](float px,float py) {return ((double(px)-a.x)*ex+(double(py)-a.y)*ey)/(ex*ex+ey*ey);};
    const double lo=std::clamp(fraction(x,y),0.0,1.0),hi=std::clamp(fraction(nx,ny),0.0,1.0);
    bool bridged=false;
    float height=reference;
    const bool covered=c.bracketedRange(lo,hi,[&](Span left,Span right) {
        const double width=(right.lo-left.hi)*extended;
        if(width>terrain_guard::walkJointMaxGap+0.001)return false;
        // Query just INSIDE each real interval; not a fixed distance from
        // the gap itself. Tiny intervals are sampled at their midpoint.
        auto existing=[&](Span span,bool end,float& z,bool& building) {
            const double inset=std::min((span.hi-span.lo)*0.5,0.002/extended);
            const double t=end?span.hi-inset:span.lo+inset;
            return supportBelowPoint(float(a.x+(b.x-a.x)*t),float(a.y+(b.y-a.y)*t),
                                     upper,&z,&building,false,true)&&z>=lower;
        };
        float za=0,zb=0,z=0;bool ba=false,bb=false;
        const bool ha=existing(left,true,za,ba),hb=existing(right,false,zb,bb);
        const float heightLimit=terrain_guard::jointHeightLimit(width,kStepHeight);
        if(!terrain_guard::walkJointHeightAt(za,zb,upper,ha,hb,ba,bb,z,heightLimit)||
           z<reference-heightLimit)return false;
        height=bridged?std::min(height,z):z;bridged=true;return true;
    });
    if(!covered)return false;
    if(jointZ){
        // An exact supported point isn't a synthesized seam.
        if(!bridged)return false;
        *jointZ=height;
    }
    return true;
}

static bool walkJoint(float x,float y,float feet,float* out,float upper) {
    constexpr float d=0.70710678f;
    const float axes[4][2]={{1,0},{0,1},{d,d},{d,-d}};
    for(const auto& axis:axes)
        if(bracketWalkRange(x,y,x,y,axis[0],axis[1],feet,std::min(upper,feet+kStepHeight),out))return true;
    return false;
}

bool streamerMovingCollision(){return g_movingCollision;}
static bool sweepTerrainAndObjects(const float from[3],const float to[3],TerrainSweepHit* hit,bool rising) {
    using namespace terrain_sweep;
    Point a{from[0],from[1],from[2]},b{to[0],to[1],to[2]};
    Hit h,fo;bool legacy=false;
    // Stage 2b: floor-only (detail) faces sweep separately and only win when no regular surface
    // is within a step height underneath (resolveFloorOnly); rising, they are ignored entirely -
    // decoration is never a ceiling.
    if(!visitTerrainChord(a,b,legacy,[&](Point u,Point v,Point w,bool building,bool floorOnly){
        if(rising){if(!floorOnly)ascending(a,b,u,v,w,building,h);}
        else descending(a,b,u,v,w,building,floorOnly?fo:h);
    },[]{return false;},false,0,true,&h.filtered))return false;
    if(!rising)h=resolveFloorOnly(h,fo);
    Point contact{a.x+(b.x-a.x)*float(h.t),a.y+(b.y-a.y)*float(h.t),h.z};
    unsigned work=0;
    for(size_t i=0;i<g_objPlaced.size();++i){
        const auto& p=g_objPlaced[i];const objcoll::Placed* prev=&p;
        if(g_objOwner[i])for(size_t j=0;j<g_objPrevOwner.size();++j)
            if(g_objPrevOwner[j]==g_objOwner[i]&&g_objPrevious[j].coll==p.coll){prev=&g_objPrevious[j];break;}
        if(!objcoll::motionSweep(*prev,p,a,b,rising,work,h,contact))return false;
    }
    *hit={h.found,h.building,float(h.t),h.z,contact.x,contact.y,h.considered,h.filtered,h.noSpan,h.underside,h.noCrossing,h.lostArbitration};
    return true;
}
bool streamerFloorSweep(const float from[3],const float to[3],TerrainSweepHit* hit) {
    return sweepTerrainAndObjects(from,to,hit,false);
}
// Sweep the walking footprint across real surfaces. Offset contacts are
// expressed in foot-centre coordinates so the caller never teleports sideways.
bool streamerWalkerFloorSweep(const float from[3],const float to[3],TerrainSweepHit* hit,bool terrainOffsets) {
    if (!streamerFloorSweep(from,to,hit)) return false;
    constexpr float r=kWalkerRadius*0.75f;
    const float offsets[8][2]={{r,0},{-r,0},{0,r},{0,-r},
        {r*0.70710678f,r*0.70710678f},{r*0.70710678f,-r*0.70710678f},
        {-r*0.70710678f,r*0.70710678f},{-r*0.70710678f,-r*0.70710678f}};
    for (const auto& off:offsets) {
        using namespace terrain_sweep;
        const Point a{from[0]+off[0],from[1]+off[1],from[2]};
        const Point b{to[0]+off[0],to[1]+off[1],to[2]};
        Hit h,fo; bool legacy=false;
        // Falling: terrain is already covered by the centre sweep, so probe
        // collision meshes only for the footprint samples. Rising into a
        // slope (terrainOffsets) the footprint must see terrain too: at a
        // hillside's edge the centre can be beside the slope the body enters.
        const bool complete = visitTerrainChord(a,b,legacy,[&](Point u,Point v,Point w,bool building,bool floorOnly){
                if(building||terrainOffsets) descending(a,b,u,v,w,building,floorOnly?fo:h);
            },[]{return false;},false,0,terrainOffsets,&h.filtered);
        h=resolveFloorOnly(h,fo);   // stage 2b: decoration never outranks a real floor on this chord
        // Stage 1 (#170): an incomplete offset sweep fails the whole sweep;
        // the caller holds Z (never XY) instead of falling on partial data.
        Hit merged; merged.found=hit->found; merged.building=hit->building; merged.t=hit->t; merged.z=hit->z;
        merged.considered=hit->considered; merged.filtered=hit->filtered; merged.noSpan=hit->noSpan;
        merged.underside=hit->underside; merged.noCrossing=hit->noCrossing; merged.lostArbitration=hit->lostArbitration;
        const bool mergedOk = mergeOffsetHit(merged, complete, h);
        hit->considered=merged.considered; hit->filtered=merged.filtered; hit->noSpan=merged.noSpan;
        hit->underside=merged.underside; hit->noCrossing=merged.noCrossing; hit->lostArbitration=merged.lostArbitration;
        if (!mergedOk) return false;
        if (merged.found && (!hit->found || merged.t < hit->t)) {
            hit->found=true;hit->building=merged.building;hit->t=float(merged.t);hit->z=merged.z;
            hit->x=from[0]+(to[0]-from[0])*hit->t;
            hit->y=from[1]+(to[1]-from[1])*hit->t;
        }
    }
    return true;
}
bool streamerRisingFloor(const float from[3],const float to[3],float land[3],bool* building,bool* complete) {
    TerrainSweepHit hit;
    const bool swept = streamerWalkerFloorSweep(from,to,&hit,true);
    if (complete) *complete = swept;
    if (!swept || !hit.found) return false;
    // The feet run on up the slope for the rest of the frame, as a step on foot does. The support at the
    // destination must be that slope (at or above where the feet crossed it), never an unrelated floor
    // underneath it: landing on the floor below a bridge while the feet crossed the bridge's ramp is
    // exactly the going-under this exists to stop.
    float z=0;bool onBuilding=false;
    if (streamerSupportBelow(to[0],to[1],hit.z+kStepHeight,&z,&onBuilding) &&
        z>to[2]+terrain_guard::landingTolerance && z>=hit.z-terrain_guard::landingTolerance) {
        land[0]=to[0];land[1]=to[1];land[2]=z;*building=onBuilding;
    } else {
        land[0]=hit.x;land[1]=hit.y;land[2]=hit.z;*building=hit.building;
    }
    return true;
}
bool streamerCeilingSweep(const float from[3],const float to[3],TerrainSweepHit* hit) {
    return sweepTerrainAndObjects(from,to,hit,true);
}
TerrainCoverage streamerTransportSupportCorridor(float x,float y,float nx,float ny,float upper,double deckFrom,double deckTo,bool stationaryOnly,float lower) {
    using namespace terrain_sweep;
    Point a{x,y,upper},b{nx,ny,upper};
    Coverage c;bool legacy=false;
    if(deckFrom>=0 && deckTo<=1 && deckFrom<=deckTo)c.add({deckFrom,deckTo});
    if(!visitTerrainChord(a,b,legacy,[&](Point u,Point v,Point w,bool,bool){if(stationaryOnly)supportBand(a,b,u,v,w,lower,c);else support(a,b,u,v,w,c);},[&]{return c.covered();},!stationaryOnly)||!c.complete)
        return TerrainCoverage::Unavailable;
    if(c.covered())return TerrainCoverage::Covered;
    return legacy?TerrainCoverage::Legacy:TerrainCoverage::Gap;
}

TerrainCoverage streamerSupportCorridor(float x,float y,float nx,float ny,float upper) {
    return streamerTransportSupportCorridor(x,y,nx,ny,upper,1,0,false,0);
}

TerrainCoverage streamerWalkSupportCorridor(float x,float y,float nx,float ny,float feet,bool airborne,float floorReference) {
    using namespace terrain_sweep;
    const float upper=feet+(airborne?terrain_guard::landingTolerance:kStepHeight);
    const float reference=airborne?floorReference:feet;
    Point a{x,y,upper},b{nx,ny,upper};
    Coverage c;bool legacy=false;
    if (!visitTerrainChord(a,b,legacy,[&](Point u,Point v,Point w,bool,bool){support(a,b,u,v,w,c);},
                          [&]{return c.covered();}) || !c.complete) return TerrainCoverage::Unavailable;
    if (c.covered()) return TerrainCoverage::Covered;
    const float length=std::hypot(nx-x,ny-y);
    if(length>1e-5f && bracketWalkRange(x,y,nx,ny,(nx-x)/length,(ny-y)/length,reference,upper))
        return TerrainCoverage::Covered;
    // Grazing a quantized stair edge can make its interval along the
    // movement chord wider than the physical crack. Prove the crack across
    // the path instead, independently at tightly spaced interior points.
    // The actual vertical floor change is still limited by the perpendicular
    // seam width; both ends must be real or independently bracketed.
    if (c.verifyGaps([&](double lo,double hi) {
        const double width=(hi-lo)*length;
        if (width>terrain_guard::walkJointMaxGap) return false;
        const int segments=std::max(2,int(std::ceil(width/terrain_guard::walkQuantizedGap)));
        for(int i=0;i<=segments;++i) {
            const double t=lo+(hi-lo)*i/segments;
            const float px=float(x+(nx-x)*t),py=float(y+(ny-y)*t);
            float z=0;bool building=false;
            if ((i==0||i==segments) && supportBelowPoint(px,py,upper,&z,&building,false,true)&&
                z>=reference-kStepHeight) continue;
            if (!walkJoint(px,py,reference,&z,upper)) return false;
        }
        return true;
    })) return TerrainCoverage::Covered;
    return legacy?TerrainCoverage::Legacy:TerrainCoverage::Gap;
}

bool streamerCollideMove(float fromX, float fromY, float zFeet, float* toX, float* toY, float extraHeight, CollisionMoveTrace* trace) {
    // Walls are clipped per tile: take every ready tile under the move's box (at most 4
    // unless the move is longer than a tile, which only a teleport does).
    const float r = kWalkerRadius;
    // Match the wall broad-phase margin, including a push near the seam.
    float x0 = std::min(fromX, *toX) - 2*r, x1 = std::max(fromX, *toX) + 2*r;
    float y0 = std::min(fromY, *toY) - 2*r, y1 = std::max(fromY, *toY) + 2*r;
    const uint8_t* colls[4];
    int n = 0;
    const float xs[2] = {x0, x1}, ys[2] = {y0, y1};
    for (float px : xs)
        for (float py : ys) {
            Tile* t = tileAt(px, py);
            if (!t || !t->coll) continue;
            bool dup = false;
            for (int i = 0; i < n; ++i) dup |= colls[i] == t->coll;
            if (!dup) colls[n++] = t->coll;
        }
    // Silverpine, Fenris Isle (65.8, 26.1 on the zone map = world x 935.9, y 686.4): the wooden beams along the ramp have a
    // collision box much bigger than their model and shut the way. Doodad walls are ignored around the ramp, floors stay.
    {
        const float ex = fromX - 935.9f, ey = fromY - 686.4f;
        g_w3dWallSkipM2 = (ex * ex + ey * ey < 14.0f * 14.0f) ? 1 : 0;
    }
    W3dWallMoveTrace wallTrace;
    bool changed = n && w3d_collide_move(colls, n, fromX, fromY, zFeet, toX, toY, r,extraHeight,trace?&wallTrace:nullptr) != 0;
    g_w3dWallSkipM2 = 0;
    if (trace) {
        trace->candidates = std::max(trace->candidates,wallTrace.candidates);
        trace->expanded |= wallTrace.expanded;
        trace->exhausted |= wallTrace.exhausted;
        trace->staticHit |= changed;
    }
    for (const objcoll::Placed& pl : g_objPlaced) {  // 6.59: the walls of game objects that are buildings
        const bool hit = objcoll::collideMove(pl, fromX, fromY, zFeet, r, toX, toY,extraHeight);
        if (trace) trace->objectHit |= hit;
        changed |= hit;
    }
    return changed;
}

// No wall of a building between the two points (the collision of the tiles the segment crosses; nothing loaded: true).
bool streamerWallsClear(float x1, float y1, float z1, float x2, float y2, float z2) {
    const float dx = x2 - x1, dy = y2 - y1, len = std::sqrt(dx * dx + dy * dy);
    const float a[3] = {x1, y1, z1}, b[3] = {x2, y2, z2};
    const uint8_t* seen[16];
    int n = 0;
    const int samples = std::max(2, (int)(len / 100.0f) + 2);
    for (int s = 0; s <= samples; ++s) {
        const float f = (float)s / (float)samples;
        Tile* t = tileAt(x1 + dx * f, y1 + dy * f);
        if (!t || !t->coll) continue;
        bool dup = false;
        for (int i = 0; i < n; ++i) dup |= seen[i] == t->coll;
        if (dup || n >= 16) continue;
        seen[n++] = t->coll;
        if (w3d_coll_segment_hits(t->coll, a, b, 1)) return false;
    }
    return true;
}

// WoWVita: line of sight for the offline server, as vMaNGOS has it (Map::isInLineOfSight: the vmaps, which hold buildings
// and objects but not the ground, and M2 doodads left out): a hill between two units does not block. Where nothing is loaded
// the answer is "yes", as a server without vmaps answers.
bool streamerLineOfSight(float x1, float y1, float z1, float x2, float y2, float z2) {
    return streamerWallsClear(x1, y1, z1, x2, y2, z2);
}

bool streamerCeilingAbove(float wx, float wy, float zFrom, float* ceil) {
    Tile* t = tileAt(wx, wy);
    bool any = t && t->coll && w3d_ceiling_above(t->coll, wx, wy, zFrom, ceil) != 0;
    for (const objcoll::Placed& pl : g_objPlaced) {   // 6.59
        float c;
        if (objcoll::ceilingAbove(pl, wx, wy, zFrom, &c) && (!any || c < *ceil)) { *ceil = c; any = true; }
    }
    return any;
}

bool streamerLiquidAt(float wx, float wy, float zRef, LiquidHere* out) {
    Tile* t = tileAt(wx, wy);
    if (!t || !t->liq) return false;
    W3dLiquidHit hit;
    if (!w3d_liquid_at(t->liq, wx, wy, &hit)) return false;
    if (!(hit.flags & W3D_LIQ_WMO)) {   // the terrain's lake does not reach into a cave under it
        float ground;
        if (streamerGroundHeight(wx, wy, &ground) && zRef < ground - 2.0f) return false;
    } else if (t->coll && hit.level > zRef + 2.0f) {
        // WoWVita: the pack keeps one surface per 2-yard cell, the highest - a building's liquids on two levels (Undercity's
        // canals under its upper halls' water) became one, and the lower level swam at the upper one's height. A building
        // floor between the feet and that surface means the water is upstairs: not ours.
        float fz[16];
        uint16_t ff[16];
        const int nf = w3d_coll_floors_at(t->coll, wx, wy, 16, fz, ff);
        for (int i = 0; i < nf; ++i)
            if (!(ff[i] & W3D_COLL_M2) && fz[i] > zRef + 2.0f && fz[i] < hit.level - 0.25f) return false;
    }
    out->level = hit.level;
    out->flags = hit.flags;
    const W3dLiquidHeader* h = (const W3dLiquidHeader*)t->liq;
    out->look = h->look[hit.flags & W3D_LIQ_KIND];
    return true;
}

// 6.14: the terrain of an instance map is a flat stand-in quad 300 yards below the building (the converter's emitDummyTerrain):
// landing on it means the character fell out of the building.
bool streamerGroundIsStandIn(float wx, float wy) {
    Tile* t = tileAt(wx, wy);
    return t && t->th && t->th->vertexCount <= 4;
}

bool streamerGroundHeight(float wx, float wy, float* out) { return streamerGroundHeightEx(wx, wy, out, nullptr); }

// 6.18c: a move over the terrain that goes uphill onto ground steeper than the walkable slope loses its uphill part.
// Hill clipping: this used to also require the feet within 0.25 yd of the source terrain, which switched the limit
// off for most of a jump and again once the feet had sunk into a hill - the walker then moved straight through it.
// The kernel now decides from actual sampled terrain contact; here we only exempt building interiors, where the
// terrain overhead is a roof/hillside over a real floor and must not become an invisible wall (7.12).
bool streamerSlopeMove(float fromX, float fromY, float zFeet, float* toX, float* toY, float step) {
    Tile* tb = tileAt(*toX, *toY);
    Tile* ta = tileAt(fromX, fromY);
    if ((!tb || !tb->grnd) && (!ta || !ta->grnd)) return false;
    auto buildingFloorAtFeet = [&](Tile* t, float x, float y, float maxAbove, bool skipDoodads=true) {
        float floor=0,above=0;
        return t && t->coll &&
            (w3d_coll_query_filtered(t->coll,x,y,zFeet+maxAbove,&floor,&above,skipDoodads?W3D_COLL_M2:0)&1) &&
            floor>zFeet-3.0f && floor<=zFeet+maxAbove;
    };
    // On a building's floor with the terrain overhead at the source (cave, crypt, cellar, embedded interior):
    // the hill is the roof, not a slope to climb. (Only a building's floor: doodad floors half-buried in a
    // hillside must not open steep slopes, hence the M2 skip.)
    W3dGroundHit source{};
    const bool haveSource = ta && ta->grnd && w3d_ground_at(ta->grnd,fromX,fromY,&source) && !source.hole;
    if (haveSource && source.z>zFeet+0.25f && buildingFloorAtFeet(ta,fromX,fromY,0.1f)) return false;
    // Grounded on a floor/deck that is not the terrain (bridge over a hillside): the terrain below is
    // not the support, so its slope must not block walking the deck. Airborne gets no such exemption -
    // jumping from a deck into a hill is exactly the clipping being fixed.
    if (step<=kStepHeight && haveSource && std::fabs(source.z-zFeet)>0.25f &&
        buildingFloorAtFeet(ta,fromX,fromY,0.1f,false)) return false;
    // Same at the destination: terrain rising over a building floor there is the hillside the building is
    // embedded in; its own walls, not the terrain, bound the room. A room joint with no triangle at the
    // exact centre still counts if both sides verify.
    W3dGroundHit dest{};
    if (tb && tb->grnd && w3d_ground_at(tb->grnd,*toX,*toY,&dest) && !dest.hole && dest.z>zFeet+0.25f &&
        (buildingFloorAtFeet(tb,*toX,*toY,kStepHeight) || walkJoint(*toX,*toY,zFeet,&dest.z))) return false;
    return w3d_slope_move(ta ? ta->grnd : nullptr, tb ? tb->grnd : nullptr, fromX, fromY, zFeet,
                          step >= 0 ? step : kStepHeight, toX, toY) != 0;
}

bool streamerGroundHeightEx(float wx, float wy, float* out, bool* inHole) {
    Tile* t = tileAt(wx, wy);
    if (inHole) *inHole = false;
    if (t && t->grnd) {   // 6.18a: the ADT's own triangles
        W3dGroundHit hit;
        if (w3d_ground_at(t->grnd, wx, wy, &hit)) {
            *out = hit.z;
            if (inHole) *inHole = hit.hole != 0;
            return true;
        }
    }
    if (!t || t->height.empty()) return false;
    float fx = (wx - t->th->origin[0]) / kTileSize * (kHeightN - 1);
    float fy = (wy - t->th->origin[1]) / kTileSize * (kHeightN - 1);
    fx = std::clamp(fx, 0.0f, (float)(kHeightN - 1));
    fy = std::clamp(fy, 0.0f, (float)(kHeightN - 1));
    int x0 = std::min((int)fx, kHeightN - 2), y0 = std::min((int)fy, kHeightN - 2);
    float ax = fx - x0, ay = fy - y0;
    const float* H = t->height.data();
    float h00 = H[y0 * kHeightN + x0], h10 = H[y0 * kHeightN + x0 + 1];
    float h01 = H[(y0 + 1) * kHeightN + x0], h11 = H[(y0 + 1) * kHeightN + x0 + 1];
    if (!std::isfinite(h00) || !std::isfinite(h10) || !std::isfinite(h01) || !std::isfinite(h11) ||
        std::min({h00,h10,h01,h11}) <= -1e8f) return false; // unfilled fallback samples are not a floor
    float h = (h00 * (1 - ax) + h10 * ax) * (1 - ay) + (h01 * (1 - ax) + h11 * ax) * ay;
    *out = h + t->th->origin[2];
    if (inHole && t->covered.size() == (size_t)kHeightN * kHeightN) {
        const uint8_t* C = t->covered.data();
        *inHole = !(C[y0 * kHeightN + x0] && C[y0 * kHeightN + x0 + 1] && C[(y0 + 1) * kHeightN + x0] && C[(y0 + 1) * kHeightN + x0 + 1]);
    }
    return true;
}
