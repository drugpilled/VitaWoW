// Small-reconvert update overlays (commonu.w3dp): an applicable overlay's entries replace the pool's and its
// revision counts as installed; an overlay made from a newer base, or left behind after a newer full
// conversion, is ignored whole. Synthetic packs, real PackIndex::open.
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

// One conversion at baseRevision (map + pool, creature model 42 = "old"), plus optionally a commonu.w3dp
// update overlay to revision 24 made from revision 23 (creature model 42 = "new!").
static void writeSet(const std::string& dir, uint32_t baseRevision, bool withUpdate) {
    writePack(dir + "/map0.w3dp", info(W3D_PACK_MAP, baseRevision),
              {{W3D_ENTRY_TERRAIN, w3d_tile_id(32, 32), std::string(64, 't')}});
    writePack(dir + "/common.w3dp", info(W3D_PACK_POOL, baseRevision),
              {{W3D_ENTRY_CREATURE, 42, "old"}});
    if (withUpdate)
        writePack(dir + "/commonu.w3dp", info(W3D_PACK_UPDATE, 24, 23),
                  {{W3D_ENTRY_CREATURE, 42, "new!"}});
    else
        std::remove((dir + "/commonu.w3dp").c_str());
}

static bool creatureIsNew(const PackIndex& index) {
    const W3dEntry* e = index.find(W3D_ENTRY_CREATURE, 42);
    return e && e->size == 4 && std::strstr(index.files[index.fileIndex(e)], "commonu.w3dp") != nullptr;
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : ".";
    char err[160];

    // Pure applicability: base at the from-revision applies; older base and newer base do not.
    check("applies on its base revision", w3dUpdateApplies(23, info(W3D_PACK_UPDATE, 24, 23)));
    check("older base does not apply", !w3dUpdateApplies(22, info(W3D_PACK_UPDATE, 24, 23)));
    check("newer base does not apply", !w3dUpdateApplies(25, info(W3D_PACK_UPDATE, 24, 23)));
    check("pool is not an update", !w3dUpdateApplies(23, info(W3D_PACK_POOL, 24, 23)));
    check("effective revision credited", w3dEffectiveRevision(23, info(W3D_PACK_UPDATE, 24, 23)) == 24);
    check("effective revision not credited when inapplicable",
          w3dEffectiveRevision(22, info(W3D_PACK_UPDATE, 24, 23)) == 22);

    {   // revision 23 data + revision 24 creature update: entries replace, no reconvert notice
        writeSet(dir, 23, true);
        PackIndex index;
        check("rev23 + update opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("update entry wins", creatureIsNew(index));
        check("installed revision is 24", index.dataRevision == 24);
        check("no reconvert notice", !index.needsReconversion());
    }
    {   // revision 22 data + the same update: ignored whole, notice stays (no skipping revision 23)
        writeSet(dir, 22, true);
        PackIndex index;
        check("rev22 + update opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("inapplicable update ignored", !creatureIsNew(index));
        check("installed revision stays 22", index.dataRevision == 22);
        check("reconvert notice stays", index.needsReconversion());
    }
    {   // stale update left behind after a newer full conversion: ignored, never regresses
        writeSet(dir, 25, true);
        PackIndex index;
        check("rev25 + stale update opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("stale update ignored", !creatureIsNew(index));
        check("installed revision stays 25", index.dataRevision == 25);
    }
    {   // no update file: exactly the old behaviour
        writeSet(dir, 23, false);
        PackIndex index;
        check("rev23 alone opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("pool entry used", !creatureIsNew(index));
        check("reconvert notice without update", index.needsReconversion());
    }


    // Overlay trust bounds: equal-revision stale overlay, reserved[0]==0, absurd
    // revisions, and a bound buildId from another conversion never apply; the update
    // script's unbound overlay (buildId 0, revision 23 base -> 24) still does.
    check("equal revision does not re-apply", !w3dUpdateApplies(24, info(W3D_PACK_UPDATE, 24, 23)));
    check("reserved0 zero never applies", !w3dUpdateApplies(23, info(W3D_PACK_UPDATE, 24, 0)));
    check("huge overlay revision never applies",
          !w3dUpdateApplies(23, info(W3D_PACK_UPDATE, 0xFFFFFFFFu, 23)));
    check("huge base revision never applies", !w3dUpdateApplies(0xFFFFFFFFu, info(W3D_PACK_UPDATE, 24, 23)));
    {
        W3dPackInfo unbound = info(W3D_PACK_UPDATE, 24, 23);
        unbound.buildId = 0;   // what convertUpdateCreatures writes
        check("unbound overlay build ok", w3dUpdateBuildOk(7, unbound));
        W3dPackInfo bound = info(W3D_PACK_UPDATE, 24, 23);   // buildId 7
        check("bound overlay same build ok", w3dUpdateBuildOk(7, bound));
        check("bound overlay other build refused", !w3dUpdateBuildOk(8, bound));
    }
    {   // full reconvert to 24 left the rev24 overlay behind: base entries win
        writeSet(dir, 24, true);
        PackIndex index;
        check("rev24 + stale rev24 overlay opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("stale equal-revision overlay ignored", !creatureIsNew(index));
        check("installed revision stays 24", index.dataRevision == 24);
    }
    {   // overlay bound to another conversion: ignored and named in warnings
        writeSet(dir, 23, false);
        W3dPackInfo alien = info(W3D_PACK_UPDATE, 24, 23);
        alien.buildId = 99;
        writePack(dir + "/commonu.w3dp", alien, {{W3D_ENTRY_CREATURE, 42, "new!"}});
        PackIndex index;
        check("alien-build overlay opens base", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("alien-build overlay ignored", !creatureIsNew(index) && index.dataRevision == 23);
        check("alien-build overlay named", index.warnings.find("commonu.w3dp") != std::string::npos);
        std::remove((dir + "/commonu.w3dp").c_str());
    }
    {   // the script's overlay exactly: buildId 0 over a revision 23 base
        writeSet(dir, 23, false);
        W3dPackInfo script = info(W3D_PACK_UPDATE, 24, 23);
        script.buildId = 0;
        writePack(dir + "/commonu.w3dp", script, {{W3D_ENTRY_CREATURE, 42, "new!"}});
        PackIndex index;
        check("script overlay opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("script overlay applies", creatureIsNew(index) && index.dataRevision == 24);
        std::remove((dir + "/commonu.w3dp").c_str());
    }

    {   // The map's own overlay (map0u.w3dp) follows the same rules as commonu, and
        // when both apply the map overlay's entry wins the tie (it is read first).
        writeSet(dir, 23, false);
        W3dPackInfo mapUpd = info(W3D_PACK_UPDATE, 24, 23);
        mapUpd.buildId = 0;
        writePack(dir + "/map0u.w3dp", mapUpd, {{W3D_ENTRY_CREATURE, 42, "map!"}});
        PackIndex index;
        check("map overlay opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        const W3dEntry* e = index.find(W3D_ENTRY_CREATURE, 42);
        check("map overlay entry wins", e && std::strstr(index.files[index.fileIndex(e)], "map0u.w3dp") != nullptr);
        check("map overlay credits revision 24", index.dataRevision == 24 && !index.needsReconversion());
        W3dPackInfo commonUpd = info(W3D_PACK_UPDATE, 24, 23);
        commonUpd.buildId = 0;
        writePack(dir + "/commonu.w3dp", commonUpd, {{W3D_ENTRY_CREATURE, 42, "new!"}});
        check("both overlays open", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        e = index.find(W3D_ENTRY_CREATURE, 42);
        check("map overlay wins over common overlay", e && std::strstr(index.files[index.fileIndex(e)], "map0u.w3dp") != nullptr);
        std::remove((dir + "/commonu.w3dp").c_str());
        // Stale map overlay after a full reconvert to 24: ignored, never regresses.
        writeSet(dir, 24, false);
        check("rev24 + stale map overlay opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("stale map overlay ignored", !creatureIsNew(index) && index.dataRevision == 24);
        e = index.find(W3D_ENTRY_CREATURE, 42);
        check("stale map overlay entry not used",
              e && std::strstr(index.files[index.fileIndex(e)], "map0u.w3dp") == nullptr);
        // Corrupt map overlay: ignored and named, base data still opens.
        writeSet(dir, 23, false);
        { FILE* f = std::fopen((dir + "/map0u.w3dp").c_str(), "wb"); std::fputs("junk", f); std::fclose(f); }
        check("corrupt map overlay does not brick open", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("corrupt map overlay named", index.warnings.find("map0u.w3dp") != std::string::npos);
        check("corrupt map overlay credits nothing", index.dataRevision == 23 && index.needsReconversion());
        std::remove((dir + "/map0u.w3dp").c_str());
        // An overlay file that is not an overlay (pool kind in the update slot):
        // ignored and named, never applied.
        writePack(dir + "/commonu.w3dp", info(W3D_PACK_POOL, 24), {{W3D_ENTRY_CREATURE, 42, "new!"}});
        check("non-overlay in update slot opens base", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("non-overlay ignored and named", !creatureIsNew(index) &&
              index.warnings.find("commonu.w3dp") != std::string::npos);
        std::remove((dir + "/commonu.w3dp").c_str());
    }

    std::printf("update_overlay_test: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
