// Game-version detection: the tag in each pack (PINF reserved[1]; untagged legacy = classic)
// decides which game the data belongs to. Synthetic packs through real PackIndex::open, plus the
// pure startup choice (common/game_version.h). Mixed sets must fail with a plain message, never
// open and render the other version's assets.
#include "../source/world.h"
#include "../../common/game_version.h"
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

static W3dPackInfo info(uint16_t kind, uint32_t revision, uint32_t gameVersion, uint32_t fromRevision = 0) {
    W3dPackInfo i{};
    i.buildId = 7;
    i.kind = kind;
    i.partCount = kind == W3D_PACK_POOL ? 1 : 0;
    i.dataRevision = revision;
    i.reserved[0] = fromRevision;
    i.reserved[1] = gameVersion;
    return i;
}

// One conversion in dir: map0 + common at the given tags/revision, creature 42 = "old".
static void writeSet(const std::string& dir, uint32_t mapTag, uint32_t poolTag, uint32_t revision) {
    writePack(dir + "/map0.w3dp", info(W3D_PACK_MAP, revision, mapTag),
              {{W3D_ENTRY_TERRAIN, w3d_tile_id(32, 32), std::string(64, 't')}});
    writePack(dir + "/common.w3dp", info(W3D_PACK_POOL, revision, poolTag),
              {{W3D_ENTRY_CREATURE, 42, "old"}});
    std::remove((dir + "/commonu.w3dp").c_str());
    std::remove((dir + "/commonx.w3dp").c_str());
    std::remove((dir + "/map0x.w3dp").c_str());
    std::remove((dir + "/map0u.w3dp").c_str());
}

int main(int argc, char** argv) {
    const std::string dir = argc > 1 ? argv[1] : ".";
    char err[256];

    // Tag reading: legacy untagged is classic; known tags pass through; unknown stays raw.
    {
        W3dPackInfo i = info(W3D_PACK_MAP, 24, W3D_GAME_LEGACY);
        check("legacy reads classic", w3d_pack_game_version(&i) == W3D_GAME_CLASSIC);
        i = info(W3D_PACK_MAP, 1, W3D_GAME_WRATH);
        check("wrath reads wrath", w3d_pack_game_version(&i) == W3D_GAME_WRATH);
        i = info(W3D_PACK_MAP, 1, 99);
        check("unknown stays raw", w3d_pack_game_version(&i) == 99 && !w3d_game_version_known(99));
    }
    // Profiles: per-version revision numbering, offline classic-only, wrath recognised not run.
    check("classic profile", gamever::profile(W3D_GAME_CLASSIC)->clientBuild == 5875 &&
          gamever::profile(W3D_GAME_CLASSIC)->offlineSupported &&
          gamever::profile(W3D_GAME_CLASSIC)->supportedInBuild &&
          gamever::profile(W3D_GAME_CLASSIC)->minDataRevision == W3D_MIN_DATA_REVISION);
    check("wrath profile", gamever::profile(W3D_GAME_WRATH)->clientBuild == 12340 &&
          !gamever::profile(W3D_GAME_WRATH)->offlineSupported &&
          !gamever::profile(W3D_GAME_WRATH)->supportedInBuild &&
          gamever::profile(W3D_GAME_WRATH)->minDataRevision == 1);
    check("unknown profile is null", gamever::profile(99) == nullptr);

    // Startup choice: preference wins when present, classic default, wrath alone runs wrath.
    {
        gamever::Found both; both.classic = both.wrath = true;
        check("both: classic by default", gamever::choose(both, nullptr) == W3D_GAME_CLASSIC);
        check("both: preference wrath", gamever::choose(both, "wrath") == W3D_GAME_WRATH);
        check("both: preference classic", gamever::choose(both, "classic") == W3D_GAME_CLASSIC);
        gamever::Found wrathOnly; wrathOnly.wrath = true;
        check("wrath only", gamever::choose(wrathOnly, nullptr) == W3D_GAME_WRATH);
        check("wrath only, stale classic preference", gamever::choose(wrathOnly, "classic") == W3D_GAME_WRATH);
        gamever::Found none;
        check("nothing found", gamever::choose(none, nullptr) == 0);
    }

    // Pool matching across the tag boundary: legacy pool + tagged classic map still match.
    check("legacy pool matches tagged classic map",
          w3dMatchingPool(info(W3D_PACK_MAP, 24, W3D_GAME_CLASSIC), info(W3D_PACK_POOL, 24, W3D_GAME_LEGACY)));
    check("wrath pool does not match classic map",
          !w3dMatchingPool(info(W3D_PACK_MAP, 24, W3D_GAME_CLASSIC), info(W3D_PACK_POOL, 24, W3D_GAME_WRATH)));
    // Update overlays are version-scoped: revision numbers alone must not apply one.
    check("classic update applies to classic",
          w3dUpdateApplies(23, W3D_GAME_CLASSIC, info(W3D_PACK_UPDATE, 24, W3D_GAME_CLASSIC, 23)));
    check("wrath update does not apply to classic",
          !w3dUpdateApplies(23, W3D_GAME_CLASSIC, info(W3D_PACK_UPDATE, 24, W3D_GAME_WRATH, 23)));
    check("legacy update applies to classic",
          w3dUpdateApplies(23, W3D_GAME_CLASSIC, info(W3D_PACK_UPDATE, 24, W3D_GAME_LEGACY, 23)));

    {   // legacy untagged set (every existing install): opens as classic, unchanged behaviour
        writeSet(dir, W3D_GAME_LEGACY, W3D_GAME_LEGACY, 24);
        PackIndex index;
        check("legacy set opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("legacy set is classic", index.gameVersion == W3D_GAME_CLASSIC);
        check("legacy set needs no reconvert", !index.needsReconversion());
    }
    {   // tagged classic set, and legacy pool beside tagged map (partially re-copied install)
        writeSet(dir, W3D_GAME_CLASSIC, W3D_GAME_CLASSIC, 24);
        PackIndex index;
        check("tagged classic opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("tagged classic is classic", index.gameVersion == W3D_GAME_CLASSIC);
        writeSet(dir, W3D_GAME_CLASSIC, W3D_GAME_LEGACY, 24);
        check("tagged map + legacy pool opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
    }
    {   // wrath set: opens and identifies as wrath (main then dispatches on the profile);
        // its revision 1 is current in wrath numbering, not "outdated classic"
        writeSet(dir, W3D_GAME_WRATH, W3D_GAME_WRATH, 1);
        PackIndex index;
        check("wrath set opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("wrath set is wrath", index.gameVersion == W3D_GAME_WRATH);
        check("wrath revision 1 needs no reconvert", !index.needsReconversion());
        check("wrath minimum is its own", index.minDataRevision() == 1);
    }
    {   // mixed: classic map + wrath pool (same filenames, same buildId/revision numbers)
        writeSet(dir, W3D_GAME_CLASSIC, W3D_GAME_WRATH, 24);
        PackIndex index;
        check("classic map + wrath pool refused", !index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("mixed message names both", std::strstr(err, "mixed game versions") != nullptr &&
              std::strstr(err, "classic") != nullptr && std::strstr(err, "Wrath") != nullptr);
    }
    {   // mixed the other way: wrath map + classic pool
        writeSet(dir, W3D_GAME_WRATH, W3D_GAME_CLASSIC, 1);
        PackIndex index;
        check("wrath map + classic pool refused", !index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("mixed message again", std::strstr(err, "mixed game versions") != nullptr);
    }
    {   // unknown future tag: refused by number, never guessed
        writeSet(dir, 99, 99, 1);
        PackIndex index;
        check("unknown tag refused", !index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("unknown message", std::strstr(err, "does not know") != nullptr);
    }
    {   // wrong-version update overlay where this version's update belongs: plain refusal.
        // A stale one (revisions do not apply) stays ignored, as before.
        writeSet(dir, W3D_GAME_CLASSIC, W3D_GAME_CLASSIC, 23);
        writePack(dir + "/commonu.w3dp", info(W3D_PACK_UPDATE, 24, W3D_GAME_WRATH, 23),
                  {{W3D_ENTRY_CREATURE, 42, "new!"}});
        PackIndex index;
        check("wrath update over classic refused", !index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("update mixed message", std::strstr(err, "mixed game versions") != nullptr);
        writePack(dir + "/commonu.w3dp", info(W3D_PACK_UPDATE, 24, W3D_GAME_WRATH, 25),
                  {{W3D_ENTRY_CREATURE, 42, "new!"}});
        check("stale wrong-version update ignored", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("stale update not credited", index.dataRevision == 23);
    }
    {   // wrong-version extras (classic grass over wrath, or the reverse): plain refusal
        writeSet(dir, W3D_GAME_WRATH, W3D_GAME_WRATH, 1);
        writePack(dir + "/commonx.w3dp", info(W3D_PACK_POOL, 0, W3D_GAME_LEGACY),
                  {{W3D_ENTRY_CREATURE, 43, "grass"}});
        PackIndex index;
        check("legacy extras over wrath refused", !index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
        check("extras mixed message", std::strstr(err, "mixed game versions") != nullptr);
        writePack(dir + "/commonx.w3dp", info(W3D_PACK_POOL, 0, W3D_GAME_WRATH),
                  {{W3D_ENTRY_CREATURE, 43, "grass"}});
        check("wrath extras over wrath opens", index.open((dir + "/map0.w3dp").c_str(), err, sizeof err));
    }

    std::printf("game_version_test: %d checks, %d failures\n", checks, failures);
    return failures != 0;
}
