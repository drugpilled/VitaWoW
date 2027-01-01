// Small-reconvert update overlays: an applicable overlay's entries replace the pool's and its
// revision counts as installed, under the exact-revision / own-slot / pair / whitelist contract;
// anything else is ignored whole and named. Synthetic packs, real PackIndex::open.
#include "../source/world.h"
#include "../../common/w3d_pack_reader.hpp"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

void pcTestIoDelay(int, uint32_t, uint32_t) {}

static int checks = 0, failures = 0;
static void check(const char* label, bool ok) {
    ++checks;
    if (!ok) { ++failures; std::printf("FAIL %s\n", label); }
}

// The overlay under test brings the previous Classic revision up to the current one, so a
// data-revision bump moves the whole scenario instead of leaving it asserting that last
// revision's data needs no reconvert. (The minimum rises with the current revision, per
// the release rules, so the previous revision alone still gets the reconvert notice.)
static constexpr uint32_t kCurrentRev = W3D_CLASSIC_DATA_REVISION;
static constexpr uint32_t kPreviousRev = kCurrentRev - 1;
static constexpr uint32_t kOlderRev = kCurrentRev - 2;
static constexpr uint32_t kNewerRev = kCurrentRev + 1;

// The grass step (25 -> 26) is behind the current revision: credited, but the notice for the later steps stays.
static constexpr bool kGrassStepIsOld = W3D_UPDATE_GRASS_TO_REVISION < W3D_CLASSIC_MIN_DATA_REVISION;

struct Blob { uint32_t type, id; std::string bytes; };
static void writePack(const std::string& path, const W3dPackInfo& info, const std::vector<Blob>& blobs) {
    FILE* f = std::fopen(path.c_str(), "wb");
    W3dPackHeader h{};
    std::fwrite(&h, sizeof h, 1, f);
    std::vector<W3dEntry> index;
    auto put = [&](uint32_t type, uint32_t id, const void* data, size_t n) {
        long at = std::ftell(f);
        while (at % 4) { std::fputc(0, f); ++at; }
        index.push_back(W3dEntry{type, id, (uint32_t)at, (uint32_t)n});
        std::fwrite(data, 1, n, f);
    };
    put(W3D_ENTRY_PACKINFO, 0, &info, sizeof info);
    for (const Blob& b : blobs) put(b.type, b.id, b.bytes.data(), b.bytes.size());
    long at = std::ftell(f);
    while (at % 4) { std::fputc(0, f); ++at; }
    std::fwrite(index.data(), sizeof(W3dEntry), index.size(), f);
    h.magic = W3DP_MAGIC; h.version = W3DP_VERSION;
    h.entryCount = (uint32_t)index.size(); h.indexOffset = (uint32_t)at;
    std::fseek(f, 0, SEEK_SET);
    std::fwrite(&h, sizeof h, 1, f);
    std::fclose(f);
}

static W3dPackInfo info(uint16_t kind, uint32_t revision, uint32_t fromRevision = 0) {
    W3dPackInfo i{};
    i.buildId = 7;
    i.kind = kind;
    i.partCount = kind == W3D_PACK_POOL ? 1 : 0;
    i.dataRevision = revision;
    i.reserved[0] = fromRevision;
    return i;
}

// The current small-reconvert overlay: previous revision -> current revision.
static W3dPackInfo currentUpdate() { return info(W3D_PACK_UPDATE, kCurrentRev, kPreviousRev); }

// One conversion at baseRevision (map + pool, creature model 42 = "old"), plus optionally a commonu.w3dp
// update overlay to the current revision made from the previous one (creature model 42 = "new!").
static void writeSet(const std::string& dir, uint32_t baseRevision, bool withUpdate) {
    writePack(dir + "/map0.w3dp", info(W3D_PACK_MAP, baseRevision),
              {{W3D_ENTRY_TERRAIN, w3d_tile_id(32, 32), std::string(64, 't')}});
    writePack(dir + "/common.w3dp", info(W3D_PACK_POOL, baseRevision),
              {{W3D_ENTRY_CREATURE, 42, "old"}});
    if (withUpdate)
        writePack(dir + "/commonu.w3dp", currentUpdate(),
                  {{W3D_ENTRY_CREATURE, 42, "new!"}});
    else
        std::remove((dir + "/commonu.w3dp").c_str());
}

static bool creatureIsNew(const PackIndex& index) {
    const W3dEntry* e = index.find(W3D_ENTRY_CREATURE, 42);
    return e && e->size == 4 && std::strstr(index.files[index.fileIndex(e)], "commonu") != nullptr;
}

static void clearOverlays(const std::string& dir) {
    for (const char* f : {"/commonu.w3dp", "/commonu-creatures.w3dp", "/commonu-grass.w3dp",
                          "/map0u.w3dp", "/map0u-grass.w3dp", "/commonu-plants.w3dp", "/map0u-plants.w3dp", "/commonu-water.w3dp", "/commonu-spells.w3dp", "/commonu-transports.w3dp"})
        std::remove((dir + f).c_str());
}
static W3dPackInfo stamped(uint32_t category, uint32_t from, uint32_t to, uint32_t mapId = 0) {
    W3dPackInfo i = info(W3D_PACK_UPDATE, to, from);
    i.buildId = 0;   // what the update scripts write
    i.part = (uint16_t)category;
    i.partCount = (uint16_t)w3dUpdateSetSize(category);
    i.mapId = mapId;
    return i;
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : ".";
    char err[160];

    // Pure applicability: base at the from-revision applies; older base and newer base do not.
    check("applies on its base revision", w3dUpdateApplies(kPreviousRev, currentUpdate()));
    check("older base does not apply", !w3dUpdateApplies(kOlderRev, currentUpdate()));
    check("newer base does not apply", !w3dUpdateApplies(kNewerRev, currentUpdate()));
    check("pool is not an update", !w3dUpdateApplies(kPreviousRev, info(W3D_PACK_POOL, kCurrentRev, kPreviousRev)));
    check("effective revision credited", w3dEffectiveRevision(kPreviousRev, currentUpdate()) == kCurrentRev);
    check("effective revision not credited when inapplicable",
          w3dEffectiveRevision(kOlderRev, currentUpdate()) == kOlderRev);
    // Exactness: a wider span never applies on any base, and an exact step applies only on
    // its own base -- not one revision later (that base already contains the change).
    check("wide-span overlay never applies",
          !w3dUpdateApplies(kOlderRev, info(W3D_PACK_UPDATE, kCurrentRev, kOlderRev)) &&
          !w3dUpdateApplies(kPreviousRev, info(W3D_PACK_UPDATE, kCurrentRev, kOlderRev)));
    check("exact step does not re-apply a revision later",
          !w3dUpdateApplies(kCurrentRev, info(W3D_PACK_UPDATE, kPreviousRev, kOlderRev)));

    {   // previous-revision data + current creature update: entries replace, no reconvert notice
        writeSet(dir, kPreviousRev, true);
        PackIndex index;
        check("previous revision + update opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("update entry wins", creatureIsNew(index));
        check("installed revision is current", index.dataRevision == kCurrentRev);
        check("no reconvert notice", !index.needsReconversion());
    }
    {   // older data + the same update: ignored whole, notice stays (no skipping a revision)
        writeSet(dir, kOlderRev, true);
        PackIndex index;
        check("older revision + update opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("inapplicable update ignored", !creatureIsNew(index));
        check("installed revision stays older", index.dataRevision == kOlderRev);
        check("reconvert notice stays", index.needsReconversion());
    }
    {   // Data from a newer converter than this build: named and refused, never run silently.
        writeSet(dir, kNewerRev, true);
        PackIndex index;
        check("newer-than-known data refused", !index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("downgrade refusal names both revisions",
              std::strstr(err, "newer than this build understands") != nullptr);
        clearOverlays(dir);
    }
    {   // no update file: exactly the old behaviour
        writeSet(dir, kPreviousRev, false);
        PackIndex index;
        check("previous revision alone opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("pool entry used", !creatureIsNew(index));
        check("reconvert notice without update", index.needsReconversion());
    }


    // Overlay trust bounds: equal-revision stale overlay, reserved[0]==0, absurd
    // revisions, and a bound buildId from another conversion never apply; the update
    // script's unbound overlay (buildId 0, previous-revision base -> current) still does.
    check("equal revision does not re-apply", !w3dUpdateApplies(kCurrentRev, currentUpdate()));
    check("reserved0 zero never applies", !w3dUpdateApplies(kPreviousRev, info(W3D_PACK_UPDATE, kCurrentRev, 0)));
    check("huge overlay revision never applies",
          !w3dUpdateApplies(kPreviousRev, info(W3D_PACK_UPDATE, 0xFFFFFFFFu, kPreviousRev)));
    check("huge base revision never applies", !w3dUpdateApplies(0xFFFFFFFFu, currentUpdate()));
    {
        W3dPackInfo unbound = currentUpdate();
        unbound.buildId = 0;   // what convertUpdateCreatures writes
        check("unbound overlay build ok", w3dUpdateBuildOk(7, unbound));
        W3dPackInfo bound = currentUpdate();   // buildId 7
        check("bound overlay same build ok", w3dUpdateBuildOk(7, bound));
        check("bound overlay other build refused", !w3dUpdateBuildOk(8, bound));
    }
    {   // full reconvert to current left the current overlay behind: base entries win
        writeSet(dir, kCurrentRev, true);
        PackIndex index;
        check("current + stale current overlay opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("stale equal-revision overlay ignored", !creatureIsNew(index));
        check("installed revision stays current", index.dataRevision == kCurrentRev);
    }
    {   // overlay bound to another conversion: ignored and named in warnings
        writeSet(dir, kPreviousRev, false);
        W3dPackInfo alien = currentUpdate();
        alien.buildId = 99;
        writePack(dir + "/commonu.w3dp", alien, {{W3D_ENTRY_CREATURE, 42, "new!"}});
        PackIndex index;
        check("alien-build overlay opens base", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("alien-build overlay ignored", !creatureIsNew(index) && index.dataRevision == kPreviousRev);
        check("alien-build overlay named", index.warnings.find("commonu.w3dp") != std::string::npos);
        std::remove((dir + "/commonu.w3dp").c_str());
    }
    {   // the script's overlay exactly: buildId 0 over a previous-revision base
        writeSet(dir, kPreviousRev, false);
        W3dPackInfo script = currentUpdate();
        script.buildId = 0;
        writePack(dir + "/commonu.w3dp", script, {{W3D_ENTRY_CREATURE, 42, "new!"}});
        PackIndex index;
        check("script overlay opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("script overlay applies", creatureIsNew(index) && index.dataRevision == kCurrentRev);
        std::remove((dir + "/commonu.w3dp").c_str());
    }

    {   // The grass pair in its own slots: both halves together apply and credit; either
        // half alone applies and credits nothing, and is named.
        writeSet(dir, W3D_UPDATE_GRASS_FROM_REVISION, false);
        clearOverlays(dir);
        PackIndex index;
        writePack(dir + "/commonu-grass.w3dp",
                  stamped(W3D_UPDATE_GRASS, W3D_UPDATE_GRASS_FROM_REVISION, W3D_UPDATE_GRASS_TO_REVISION),
                  {{W3D_ENTRY_MODEL, 77, "grass-model"}});
        check("half a grass pair opens base", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("common half alone credits nothing",
              index.dataRevision == W3D_UPDATE_GRASS_FROM_REVISION && index.needsReconversion());
        check("common half alone named incomplete",
              index.warnings.find("commonu-grass.w3dp") != std::string::npos &&
              index.warnings.find("only part of its update") != std::string::npos);
        check("common half alone entry not used", index.find(W3D_ENTRY_MODEL, 77) == nullptr);
        clearOverlays(dir);
        writePack(dir + "/map0u-grass.w3dp",
                  stamped(W3D_UPDATE_GRASS, W3D_UPDATE_GRASS_FROM_REVISION, W3D_UPDATE_GRASS_TO_REVISION, 0),
                  {{W3D_ENTRY_GRASS, w3d_tile_id(32, 32), "grass!"}});
        check("map half alone opens base", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("map half alone credits nothing",
              index.dataRevision == W3D_UPDATE_GRASS_FROM_REVISION && index.needsReconversion());
        check("map half alone named incomplete",
              index.warnings.find("map0u-grass.w3dp") != std::string::npos);
        // Both halves: applies whole, credits the grass revision, no notice.
        writePack(dir + "/commonu-grass.w3dp",
                  stamped(W3D_UPDATE_GRASS, W3D_UPDATE_GRASS_FROM_REVISION, W3D_UPDATE_GRASS_TO_REVISION),
                  {{W3D_ENTRY_MODEL, 77, "grass-model"}, {W3D_ENTRY_TEXTURE, 78, "tex"}});
        check("whole grass pair opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        const W3dEntry* g = index.find(W3D_ENTRY_GRASS, w3d_tile_id(32, 32));
        check("grass pair map entry used",
              g && std::strstr(index.files[index.fileIndex(g)], "map0u-grass.w3dp") != nullptr);
        check("grass pair credits its revision",
              index.dataRevision == W3D_UPDATE_GRASS_TO_REVISION && index.needsReconversion() == kGrassStepIsOld);
        clearOverlays(dir);
    }
    {   // Opening another map first: the grass pair is complete only if the paired map's
        // half is installed beside the packs, even though its entries are not used here.
        clearOverlays(dir);
        W3dPackInfo map1 = info(W3D_PACK_MAP, W3D_UPDATE_GRASS_FROM_REVISION);
        map1.mapId = 1;
        writePack(dir + "/map1.w3dp", map1,
                  {{W3D_ENTRY_TERRAIN, w3d_tile_id(32, 32), std::string(64, 't')}});
        writePack(dir + "/common.w3dp", info(W3D_PACK_POOL, W3D_UPDATE_GRASS_FROM_REVISION),
                  {{W3D_ENTRY_CREATURE, 42, "old"}});
        W3dPackInfo commonGrass =
            stamped(W3D_UPDATE_GRASS, W3D_UPDATE_GRASS_FROM_REVISION, W3D_UPDATE_GRASS_TO_REVISION, 0);
        writePack(dir + "/commonu-grass.w3dp", commonGrass, {{W3D_ENTRY_MODEL, 77, "grass-model"}});
        PackIndex index;
        check("other map + half pair opens", index.open((dir + "/map1.w3dp").c_str(), err, sizeof err));
        check("other map + half pair credits nothing",
              index.dataRevision == W3D_UPDATE_GRASS_FROM_REVISION && index.needsReconversion() &&
              index.warnings.find("only part of its update") != std::string::npos);
        writePack(dir + "/map0u-grass.w3dp",
                  stamped(W3D_UPDATE_GRASS, W3D_UPDATE_GRASS_FROM_REVISION, W3D_UPDATE_GRASS_TO_REVISION, 0),
                  {{W3D_ENTRY_GRASS, w3d_tile_id(32, 32), "grass!"}});
        check("other map + whole pair opens", index.open((dir + "/map1.w3dp").c_str(), err, sizeof err));
        check("other map + whole pair credits, paired entries unused",
              index.dataRevision == W3D_UPDATE_GRASS_TO_REVISION && index.needsReconversion() == kGrassStepIsOld &&
              index.find(W3D_ENTRY_MODEL, 77) != nullptr &&
              index.find(W3D_ENTRY_GRASS, w3d_tile_id(32, 32)) == nullptr);
        std::remove((dir + "/map1.w3dp").c_str());
        clearOverlays(dir);
    }
    {   // Distinct slots compose in order, and neither overwrites the other: revision-23 data
        // with both updates installed takes the creature step to 24 and is told the grass pair
        // needs revision 25 first (the lighting revision between is not skipped).
        writeSet(dir, W3D_UPDATE_CREATURES_FROM_REVISION, false);
        clearOverlays(dir);
        writePack(dir + "/commonu-creatures.w3dp",
                  stamped(W3D_UPDATE_CREATURES, W3D_UPDATE_CREATURES_FROM_REVISION, W3D_UPDATE_CREATURES_TO_REVISION),
                  {{W3D_ENTRY_CREATURE, 42, "new!"}});
        writePack(dir + "/commonu-grass.w3dp",
                  stamped(W3D_UPDATE_GRASS, W3D_UPDATE_GRASS_FROM_REVISION, W3D_UPDATE_GRASS_TO_REVISION),
                  {{W3D_ENTRY_MODEL, 77, "grass-model"}});
        writePack(dir + "/map0u-grass.w3dp",
                  stamped(W3D_UPDATE_GRASS, W3D_UPDATE_GRASS_FROM_REVISION, W3D_UPDATE_GRASS_TO_REVISION, 0),
                  {{W3D_ENTRY_GRASS, w3d_tile_id(32, 32), "grass!"}});
        PackIndex index;
        check("both updates on rev-23 data open", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("creature step applies from its slot", creatureIsNew(index));
        check("creature step credits 24 only",
              index.dataRevision == W3D_UPDATE_CREATURES_TO_REVISION && index.needsReconversion());
        check("grass pair not credited over the gap",
              index.find(W3D_ENTRY_GRASS, w3d_tile_id(32, 32)) == nullptr);
        check("grass pair names the revision it needs",
              index.warnings.find("needs revision 25") != std::string::npos);
        clearOverlays(dir);
    }
    {   // Sequential exact steps chain: older -> previous (creatures slot) -> current (grass pair).
        writeSet(dir, kOlderRev, false);
        clearOverlays(dir);
        writePack(dir + "/commonu-creatures.w3dp", stamped(W3D_UPDATE_CREATURES, kOlderRev, kPreviousRev),
                  {{W3D_ENTRY_CREATURE, 42, "new!"}});
        writePack(dir + "/commonu-grass.w3dp", stamped(W3D_UPDATE_GRASS, kPreviousRev, kCurrentRev),
                  {{W3D_ENTRY_MODEL, 77, "grass-model"}});
        writePack(dir + "/map0u-grass.w3dp", stamped(W3D_UPDATE_GRASS, kPreviousRev, kCurrentRev, 0),
                  {{W3D_ENTRY_GRASS, w3d_tile_id(32, 32), "grass!"}});
        PackIndex index;
        check("chained updates open", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("chained updates credit current", index.dataRevision == kCurrentRev && !index.needsReconversion());
        check("chained creature entry used", creatureIsNew(index));
        clearOverlays(dir);
    }
    {   // The plants step (26 -> 27) sits in slots of its own: it lies over the grass step and wins, a map with grass
        // needs its own half, and a map without any is brought up to date by the common half alone.
        const W3dPackInfo plants = stamped(W3D_UPDATE_PLANTS, W3D_UPDATE_PLANTS_FROM_REVISION, W3D_UPDATE_PLANTS_TO_REVISION);
        const uint32_t tile = w3d_tile_id(32, 32);
        auto writeBase = [&](uint32_t revision, bool grass) {
            writeSet(dir, revision, false);
            std::vector<Blob> own = {{W3D_ENTRY_TERRAIN, tile, std::string(64, 't')}};
            if (grass) own.push_back({W3D_ENTRY_GRASS, tile, "old grass"});
            writePack(dir + "/map0.w3dp", info(W3D_PACK_MAP, revision), own);
        };
        auto fileOf = [](const PackIndex& index, uint32_t type, uint32_t id) {
            const W3dEntry* e = index.find(type, id);
            return std::string(e ? index.files[index.fileIndex(e)] : "");
        };
        const std::string opened = dir + "/map0.w3dp";
        clearOverlays(dir);
        PackIndex index;
        writeBase(W3D_UPDATE_PLANTS_FROM_REVISION, true);
        writePack(dir + "/commonu-plants.w3dp", plants, {{W3D_ENTRY_MODEL, 77, "plant"}});
        check("plants: map with grass, common half alone opens", index.open(opened.c_str(), err, sizeof err));
        check("plants: map with grass needs its own half",
              index.dataRevision == W3D_UPDATE_PLANTS_FROM_REVISION && index.needsReconversion() &&
              index.warnings.find("only part of its update") != std::string::npos);
        writePack(dir + "/map0u-plants.w3dp", plants, {{W3D_ENTRY_GRASS, tile, "plants!"}});
        check("plants: whole set opens", index.open(opened.c_str(), err, sizeof err));
        check("plants: whole set applies and credits its revision",
              index.dataRevision == W3D_UPDATE_PLANTS_TO_REVISION &&
              fileOf(index, W3D_ENTRY_GRASS, tile).find("map0u-plants") != std::string::npos &&
              fileOf(index, W3D_ENTRY_MODEL, 77).find("commonu-plants") != std::string::npos);
        // Over revision-25 data with the grass step installed: both apply, the later one wins.
        writeBase(W3D_UPDATE_GRASS_FROM_REVISION, true);
        const W3dPackInfo grass = stamped(W3D_UPDATE_GRASS, W3D_UPDATE_GRASS_FROM_REVISION, W3D_UPDATE_GRASS_TO_REVISION);
        writePack(dir + "/commonu-grass.w3dp", grass, {{W3D_ENTRY_MODEL, 77, "grass-model"}});
        writePack(dir + "/map0u-grass.w3dp", grass, {{W3D_ENTRY_GRASS, tile, "grass!"}});
        check("plants over grass opens", index.open(opened.c_str(), err, sizeof err));
        check("plants chain after the grass step and win",
              index.dataRevision == W3D_UPDATE_PLANTS_TO_REVISION &&
              fileOf(index, W3D_ENTRY_GRASS, tile).find("map0u-plants") != std::string::npos &&
              fileOf(index, W3D_ENTRY_MODEL, 77).find("commonu-plants") != std::string::npos);
        // Revision-25 data without the grass step: not skipped over.
        clearOverlays(dir);
        writePack(dir + "/commonu-plants.w3dp", plants, {{W3D_ENTRY_MODEL, 77, "plant"}});
        writePack(dir + "/map0u-plants.w3dp", plants, {{W3D_ENTRY_GRASS, tile, "plants!"}});
        check("plants on older data opens", index.open(opened.c_str(), err, sizeof err));
        check("plants on older data ignored and named",
              index.dataRevision == W3D_UPDATE_GRASS_FROM_REVISION && index.needsReconversion() &&
              index.warnings.find("needs revision 26") != std::string::npos);
        // A map without grass (a dungeon).
        clearOverlays(dir);
        writeBase(W3D_UPDATE_PLANTS_FROM_REVISION, false);
        writePack(dir + "/commonu-plants.w3dp", plants, {{W3D_ENTRY_MODEL, 77, "plant"}});
        check("plants: map without grass opens", index.open(opened.c_str(), err, sizeof err));
        check("plants: map without grass needs the common half only",
              index.dataRevision == W3D_UPDATE_PLANTS_TO_REVISION && index.warnings.empty());
        clearOverlays(dir);
    }
    {   // The water step (27 -> 28): one file for every map, only its own entry, and chained after the plants.
        const W3dPackInfo water = stamped(W3D_UPDATE_WATER, W3D_UPDATE_WATER_FROM_REVISION, W3D_UPDATE_WATER_TO_REVISION);
        const std::string opened = dir + "/map0.w3dp";
        PackIndex index;
        clearOverlays(dir);
        writeSet(dir, W3D_UPDATE_WATER_FROM_REVISION, false);
        writePack(dir + "/commonu-water.w3dp", water, {{W3D_ENTRY_WATER_LIGHT, 0, "water"}});
        check("water opens", index.open(opened.c_str(), err, sizeof err));
        check("water applies and credits its revision",
              index.dataRevision == W3D_UPDATE_WATER_TO_REVISION && index.find(W3D_ENTRY_WATER_LIGHT, 0) && index.warnings.empty());
        writePack(dir + "/commonu-water.w3dp", water, {{W3D_ENTRY_WATER_LIGHT, 0, "water"}, {W3D_ENTRY_MODEL, 77, "model"}});
        check("water with a model opens", index.open(opened.c_str(), err, sizeof err));
        check("water may not replace a model",
              index.dataRevision == W3D_UPDATE_WATER_FROM_REVISION && !index.find(W3D_ENTRY_WATER_LIGHT, 0) &&
              index.warnings.find("commonu-water") != std::string::npos);
        writeSet(dir, W3D_UPDATE_PLANTS_FROM_REVISION, false);
        writePack(dir + "/commonu-water.w3dp", water, {{W3D_ENTRY_WATER_LIGHT, 0, "water"}});
        check("water on older data opens", index.open(opened.c_str(), err, sizeof err));
        check("water on older data ignored and named",
              index.dataRevision == W3D_UPDATE_PLANTS_FROM_REVISION && index.needsReconversion() &&
              index.warnings.find("needs revision 27") != std::string::npos);
        writePack(dir + "/commonu-plants.w3dp", stamped(W3D_UPDATE_PLANTS, W3D_UPDATE_PLANTS_FROM_REVISION, W3D_UPDATE_PLANTS_TO_REVISION),
                  {{W3D_ENTRY_MODEL, 77, "plant"}});
        check("water after plants opens", index.open(opened.c_str(), err, sizeof err));
        check("water chains after the plants", index.dataRevision == W3D_UPDATE_WATER_TO_REVISION && index.warnings.empty());
        clearOverlays(dir);
    }
    {   // The spells step (28 -> 29): the table, its models and textures in one file, chained after the water.
        const W3dPackInfo spells = stamped(W3D_UPDATE_SPELLS, W3D_UPDATE_SPELLS_FROM_REVISION, W3D_UPDATE_SPELLS_TO_REVISION);
        const std::vector<Blob> fx = {{W3D_ENTRY_SPELLFX, 0, "table"}, {W3D_ENTRY_MODEL, 77, "model"}, {W3D_ENTRY_TEXTURE, 78, "texture"}};
        const std::string opened = dir + "/map0.w3dp";
        PackIndex index;
        clearOverlays(dir);
        writeSet(dir, W3D_UPDATE_WATER_FROM_REVISION, false);
        writePack(dir + "/commonu-spells.w3dp", spells, fx);
        check("spells on older data opens", index.open(opened.c_str(), err, sizeof err));
        check("spells on older data ignored and named",
              index.dataRevision == W3D_UPDATE_WATER_FROM_REVISION && !index.find(W3D_ENTRY_SPELLFX, 0) &&
              index.warnings.find("needs revision 28") != std::string::npos);
        writePack(dir + "/commonu-water.w3dp", stamped(W3D_UPDATE_WATER, W3D_UPDATE_WATER_FROM_REVISION, W3D_UPDATE_WATER_TO_REVISION),
                  {{W3D_ENTRY_WATER_LIGHT, 0, "water"}});
        check("spells after water opens", index.open(opened.c_str(), err, sizeof err));
        check("spells chain after the water",
              index.dataRevision == W3D_UPDATE_SPELLS_TO_REVISION && index.warnings.empty() && index.find(W3D_ENTRY_SPELLFX, 0) &&
              index.find(W3D_ENTRY_MODEL, 77) && index.find(W3D_ENTRY_TEXTURE, 78) && index.find(W3D_ENTRY_WATER_LIGHT, 0));
        clearOverlays(dir);
    }
    {   // The walking map step (29 -> 30): one map file, no common half, only its own entries.
        W3dPackInfo nav = stamped(W3D_UPDATE_NAV, W3D_UPDATE_NAV_FROM_REVISION, W3D_UPDATE_NAV_TO_REVISION);
        const std::string opened = dir + "/map0.w3dp";
        const uint32_t tile = w3d_tile_id(32, 32);
        PackIndex index;
        clearOverlays(dir);
        std::remove((dir + "/map0u-nav.w3dp").c_str());
        writeSet(dir, W3D_UPDATE_NAV_FROM_REVISION, false);
        writePack(dir + "/map0u-nav.w3dp", nav, {{W3D_ENTRY_NAV, tile, "walk"}});
        check("walking map opens", index.open(opened.c_str(), err, sizeof err));
        check("walking map applies and credits its revision",
              index.dataRevision == W3D_UPDATE_NAV_TO_REVISION && index.find(W3D_ENTRY_NAV, tile) && index.warnings.empty());
        writePack(dir + "/map0u-nav.w3dp", nav, {{W3D_ENTRY_NAV, tile, "walk"}, {W3D_ENTRY_TERRAIN, tile, "ground"}});
        check("walking map with terrain opens", index.open(opened.c_str(), err, sizeof err));
        check("walking map may not replace terrain",
              index.dataRevision == W3D_UPDATE_NAV_FROM_REVISION && !index.find(W3D_ENTRY_NAV, tile) &&
              index.warnings.find("map0u-nav") != std::string::npos);
        nav.mapId = 1;
        writePack(dir + "/map0u-nav.w3dp", nav, {{W3D_ENTRY_NAV, tile, "walk"}});
        check("another map's walking map opens", index.open(opened.c_str(), err, sizeof err));
        check("another map's walking map is ignored",
              index.dataRevision == W3D_UPDATE_NAV_FROM_REVISION && !index.find(W3D_ENTRY_NAV, tile));
        std::remove((dir + "/map0u-nav.w3dp").c_str());
    }
    {   // The transports step (30 -> 31): one common file, OWMO entries only, chained after the walking map.
        const W3dPackInfo tr = stamped(W3D_UPDATE_TRANSPORTS, W3D_UPDATE_TRANSPORTS_FROM_REVISION, W3D_UPDATE_TRANSPORTS_TO_REVISION);
        const uint32_t ship = 0x80000000u | 3015u;
        const std::string opened = dir + "/map0.w3dp";
        PackIndex index;
        clearOverlays(dir);
        writeSet(dir, W3D_UPDATE_TRANSPORTS_FROM_REVISION, false);
        writePack(dir + "/commonu-transports.w3dp", tr, {{W3D_ENTRY_OBJWMO, ship, "ship collision"}});
        check("transports open", index.open(opened.c_str(), err, sizeof err));
        check("transports apply and credit their revision",
              index.dataRevision == W3D_UPDATE_TRANSPORTS_TO_REVISION && index.find(W3D_ENTRY_OBJWMO, ship) && index.warnings.empty());
        writePack(dir + "/commonu-transports.w3dp", tr, {{W3D_ENTRY_OBJWMO, ship, "ship collision"}, {W3D_ENTRY_MODEL, 77, "model"}});
        check("transports with a model open", index.open(opened.c_str(), err, sizeof err));
        check("transports may not replace a model",
              index.dataRevision == W3D_UPDATE_TRANSPORTS_FROM_REVISION && !index.find(W3D_ENTRY_OBJWMO, ship) &&
              index.warnings.find("commonu-transports") != std::string::npos);
        writeSet(dir, W3D_UPDATE_TRANSPORTS_FROM_REVISION - 1, false);
        writePack(dir + "/commonu-transports.w3dp", tr, {{W3D_ENTRY_OBJWMO, ship, "ship collision"}});
        check("transports on older data open", index.open(opened.c_str(), err, sizeof err));
        check("transports on older data are ignored and named, the reconvert notice stays",
              index.dataRevision == W3D_UPDATE_TRANSPORTS_FROM_REVISION - 1 && index.needsReconversion() && !index.find(W3D_ENTRY_OBJWMO, ship) &&
              index.warnings.find("needs revision 30") != std::string::npos);
        clearOverlays(dir);
    }
    {   // The old over-claiming creature file (from 23, stamped current) is refused by name on
        // every base: it must not suppress the notice on revision-25 data either.
        for (uint32_t base : {W3D_UPDATE_CREATURES_FROM_REVISION, W3D_UPDATE_GRASS_FROM_REVISION}) {
            writeSet(dir, base, false);
            clearOverlays(dir);
            W3dPackInfo over = info(W3D_PACK_UPDATE, kCurrentRev, W3D_UPDATE_CREATURES_FROM_REVISION);
            over.buildId = 0;
            writePack(dir + "/commonu.w3dp", over, {{W3D_ENTRY_CREATURE, 42, "new!"}});
            PackIndex index;
            check("over-claiming overlay opens base", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
            check("over-claiming overlay ignored and named",
                  !creatureIsNew(index) && index.dataRevision == base && index.needsReconversion() &&
                  index.warnings.find("commonu.w3dp") != std::string::npos);
        }
        clearOverlays(dir);
    }
    {   // Legacy slots still work under the same rules: a pre-category grass pair
        // (commonu.w3dp + map0u.w3dp, categorised by entry types) applies whole.
        writeSet(dir, W3D_UPDATE_GRASS_FROM_REVISION, false);
        clearOverlays(dir);
        W3dPackInfo common = info(W3D_PACK_UPDATE, W3D_UPDATE_GRASS_TO_REVISION, W3D_UPDATE_GRASS_FROM_REVISION);
        common.buildId = 0;
        writePack(dir + "/commonu.w3dp", common, {{W3D_ENTRY_MODEL, 77, "grass-model"}});
        W3dPackInfo map = common;
        map.mapId = 0;
        writePack(dir + "/map0u.w3dp", map, {{W3D_ENTRY_GRASS, w3d_tile_id(32, 32), "grass!"}});
        PackIndex index;
        check("legacy grass pair opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("legacy grass pair credits its revision",
              index.dataRevision == W3D_UPDATE_GRASS_TO_REVISION && index.needsReconversion() == kGrassStepIsOld);
        clearOverlays(dir);
    }
    {   // Map identity, slot/category match and the entry-type whitelist.
        writeSet(dir, W3D_UPDATE_GRASS_FROM_REVISION, false);
        clearOverlays(dir);
        PackIndex index;
        // Map half stamped for map 1 sitting in map 0's slot: pair cannot complete.
        writePack(dir + "/commonu-grass.w3dp",
                  stamped(W3D_UPDATE_GRASS, W3D_UPDATE_GRASS_FROM_REVISION, W3D_UPDATE_GRASS_TO_REVISION),
                  {{W3D_ENTRY_MODEL, 77, "grass-model"}});
        writePack(dir + "/map0u-grass.w3dp",
                  stamped(W3D_UPDATE_GRASS, W3D_UPDATE_GRASS_FROM_REVISION, W3D_UPDATE_GRASS_TO_REVISION, 1),
                  {{W3D_ENTRY_GRASS, w3d_tile_id(32, 32), "grass!"}});
        check("wrong-map overlay opens base", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("wrong-map overlay credits nothing",
              index.dataRevision == W3D_UPDATE_GRASS_FROM_REVISION && index.needsReconversion() &&
              index.find(W3D_ENTRY_GRASS, w3d_tile_id(32, 32)) == nullptr);
        check("wrong-map overlay named", index.warnings.find("map0u-grass.w3dp") != std::string::npos);
        clearOverlays(dir);
        // A creature update carrying terrain, and a grass update carrying a creature model:
        // outside their category's whitelist, ignored and named.
        writeSet(dir, W3D_UPDATE_CREATURES_FROM_REVISION, false);
        writePack(dir + "/commonu-creatures.w3dp",
                  stamped(W3D_UPDATE_CREATURES, W3D_UPDATE_CREATURES_FROM_REVISION, W3D_UPDATE_CREATURES_TO_REVISION),
                  {{W3D_ENTRY_TERRAIN, w3d_tile_id(32, 32), std::string(64, 'x')}});
        check("whitelist opens base", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("creature overlay with terrain ignored and named",
              index.dataRevision == W3D_UPDATE_CREATURES_FROM_REVISION &&
              index.warnings.find("commonu-creatures.w3dp") != std::string::npos);
        clearOverlays(dir);
        writeSet(dir, W3D_UPDATE_GRASS_FROM_REVISION, false);
        writePack(dir + "/commonu-grass.w3dp",
                  stamped(W3D_UPDATE_GRASS, W3D_UPDATE_GRASS_FROM_REVISION, W3D_UPDATE_GRASS_TO_REVISION),
                  {{W3D_ENTRY_CREATURE, 42, "new!"}});
        writePack(dir + "/map0u-grass.w3dp",
                  stamped(W3D_UPDATE_GRASS, W3D_UPDATE_GRASS_FROM_REVISION, W3D_UPDATE_GRASS_TO_REVISION, 0),
                  {{W3D_ENTRY_GRASS, w3d_tile_id(32, 32), "grass!"}});
        check("grass whitelist opens base", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("grass overlay with creature entry ignored, pair credits nothing",
              !creatureIsNew(index) && index.dataRevision == W3D_UPDATE_GRASS_FROM_REVISION &&
              index.warnings.find("commonu-grass.w3dp") != std::string::npos);
        clearOverlays(dir);
        // A creatures-stamped file in the grass slot: wrong category for the slot.
        writePack(dir + "/commonu-grass.w3dp",
                  stamped(W3D_UPDATE_CREATURES, W3D_UPDATE_GRASS_FROM_REVISION, W3D_UPDATE_GRASS_TO_REVISION),
                  {{W3D_ENTRY_CREATURE, 42, "new!"}});
        check("slot mismatch opens base", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("creatures file in grass slot ignored and named",
              !creatureIsNew(index) && index.dataRevision == W3D_UPDATE_GRASS_FROM_REVISION &&
              index.warnings.find("commonu-grass.w3dp") != std::string::npos);
        clearOverlays(dir);
    }
    {   // An overlay bringing a revision newer than this build understands: ignored and named.
        writeSet(dir, kCurrentRev, false);
        clearOverlays(dir);
        writePack(dir + "/commonu-creatures.w3dp", stamped(W3D_UPDATE_CREATURES, kCurrentRev, kNewerRev),
                  {{W3D_ENTRY_CREATURE, 42, "new!"}});
        PackIndex index;
        check("future overlay opens base", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("future overlay ignored and named",
              !creatureIsNew(index) && index.dataRevision == kCurrentRev &&
              index.warnings.find("newer than this build understands") != std::string::npos);
        clearOverlays(dir);
    }
    {   // Corrupt and non-overlay files in the legacy slots: ignored and named, base opens.
        writeSet(dir, kPreviousRev, false);
        clearOverlays(dir);
        PackIndex index;
        { FILE* f = std::fopen((dir + "/map0u.w3dp").c_str(), "wb"); std::fputs("junk", f); std::fclose(f); }
        check("corrupt map overlay does not brick open", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("corrupt map overlay named", index.warnings.find("map0u.w3dp") != std::string::npos);
        check("corrupt map overlay credits nothing", index.dataRevision == kPreviousRev && index.needsReconversion());
        clearOverlays(dir);
        writePack(dir + "/commonu.w3dp", info(W3D_PACK_POOL, kCurrentRev), {{W3D_ENTRY_CREATURE, 42, "new!"}});
        check("non-overlay in update slot opens base", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("non-overlay ignored and named", !creatureIsNew(index) &&
              index.warnings.find("commonu.w3dp") != std::string::npos);
        clearOverlays(dir);
    }

    std::printf("update_overlay_test: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
