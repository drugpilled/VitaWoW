// Pack container bounds (Tier0 G06: S6-C14, S3-B18): the runtime reader the
// client and --info share refuses hostile headers/indexes/PINF before any
// allocation from them, and reads entries past 2 GiB (pool parts default to
// 3900 MB) through 64-bit seeks. Sparse file: the >2 GiB pack costs no disk.
#include "../../common/w3d_pack_reader.hpp"
#include <cstdio>
#include <cstring>
#include <algorithm>
#include <filesystem>
#include <string>
#include <vector>

namespace {
int n = 0, bad = 0;
void check(const char* label, bool ok) {
    ++n;
    if (!ok) { ++bad; std::printf("FAIL %s\n", label); }
}

bool writeAt(FILE* f, uint64_t off, const void* p, size_t bytes) {
    return w3dSeek64(f, off) && std::fwrite(p, 1, bytes, f) == bytes;
}

// A pack with PINF at 16 and one MODL entry at blobOff, index after it.
bool writePack(const std::string& path, uint64_t blobOff, const W3dPackInfo& info,
               const std::vector<W3dEntry>& extra = {}, uint32_t entryCountOverride = 0) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return false;
    const uint32_t blobSize = 64;
    std::vector<W3dEntry> index = {
        {W3D_ENTRY_PACKINFO, 0, 16, sizeof(W3dPackInfo)},
        {W3D_ENTRY_MODEL, 7, uint32_t(blobOff), blobSize},
    };
    index.insert(index.end(), extra.begin(), extra.end());
    uint64_t end = blobOff + blobSize;
    for (const W3dEntry& e : extra)
        if (uint64_t(e.offset) + e.size < (uint64_t(1) << 32)) end = std::max(end, uint64_t(e.offset) + e.size);
    const uint64_t indexOff = (end + 15) & ~uint64_t(15);
    W3dPackHeader h{W3DP_MAGIC, W3DP_VERSION,
                    entryCountOverride ? entryCountOverride : uint32_t(index.size()),
                    uint32_t(indexOff)};
    uint8_t blob[64]{};
    std::memset(blob, 0x5a, sizeof blob);
    bool ok = writeAt(f, 0, &h, sizeof h) && writeAt(f, 16, &info, sizeof info) &&
              writeAt(f, blobOff, blob, sizeof blob) &&
              writeAt(f, indexOff, index.data(), index.size() * sizeof(W3dEntry));
    ok = std::fclose(f) == 0 && ok;
    return ok;
}

bool readOk(const std::string& path) {
    std::vector<W3dEntry> index;
    W3dPackInfo info{};
    char err[128]{};
    return readPackIndex(path.c_str(), index, &info, err, sizeof err);
}
}  // namespace

int main(int argc, char** argv) {
    if (argc != 2) return 2;
    const std::string dir = argv[1];
    std::filesystem::create_directories(dir);
    const std::string pack = dir + "/pack.w3dp";
    W3dPackInfo info{};
    info.buildId = 0x1234;
    info.kind = W3D_PACK_POOL;
    info.part = 0;
    info.partCount = 1;
    info.dataRevision = W3D_CLASSIC_DATA_REVISION;
    info.reserved[1] = W3D_GAME_CLASSIC;

    // Small pack, then the same pack with its model entry past 2 GiB.
    check("write small pack", writePack(pack, 64, info));
    check("small pack reads", readOk(pack));
    constexpr uint64_t kPast2GiB = (uint64_t(2) << 30) + 4096;
    check("write >2GiB pack", writePack(pack, kPast2GiB, info));
    {
        std::vector<W3dEntry> index;
        W3dPackInfo got{};
        char err[128]{};
        check(">2GiB pack index reads",
              readPackIndex(pack.c_str(), index, &got, err, sizeof err) && index.size() == 2 &&
                  got.buildId == info.buildId);
        check(">2GiB entry offset kept", index.size() == 2 && index[1].offset == kPast2GiB);
        FILE* f = std::fopen(pack.c_str(), "rb");
        uint8_t blob[64]{};
        check(">2GiB entry seeks and reads",
              f && w3dSeek64(f, kPast2GiB) && std::fread(blob, 1, sizeof blob, f) == sizeof blob &&
                  blob[0] == 0x5a && blob[63] == 0x5a);
        uint64_t size = 0;
        check(">2GiB file size", f && w3dFileSize64(f, size) && size > kPast2GiB);
        if (f) std::fclose(f);
        W3dPackInfo probed{};
        check(">2GiB pack PINF probe",
              readPackInfo(pack.c_str(), &probed, err, sizeof err) && probed.buildId == info.buildId);
    }

    // Hostile containers: refused plainly, before allocation from the claim.
    check("write entryCount billions", writePack(pack, 64, info, {}, 0xFFFFFFFFu));
    check("entryCount billions refused", !readOk(pack));
    check("write duplicate entry",
          writePack(pack, 64, info, {{W3D_ENTRY_MODEL, 7, 128, 16}}));
    check("duplicate (type,id) refused", !readOk(pack));
    check("write entry past index",
          writePack(pack, 64, info, {{W3D_ENTRY_TEXTURE, 9, 0xFFFFFFF0u, 64}}));
    check("entry range past index refused", !readOk(pack));
    check("write water id past tiles",
          writePack(pack, 64, info, {{W3D_ENTRY_WATER, 4096, 128, 16}}));
    check("water tile id >= 4096 refused", !readOk(pack));
    {
        W3dPackInfo insane = info;
        insane.dataRevision = 0xFFFFFFFFu;
        check("write insane PINF revision", writePack(pack, 64, insane));
        check("insane PINF revision refused", !readOk(pack));
        W3dPackInfo badKind = info;
        badKind.kind = 99;
        check("write bad PINF kind", writePack(pack, 64, badKind));
        check("bad PINF kind refused", !readOk(pack));
        W3dPackInfo overlay = info;
        overlay.kind = W3D_PACK_UPDATE;
        overlay.reserved[0] = 0;   // would lay over any base, however old
        check("write overlay from revision 0", writePack(pack, 64, overlay));
        check("overlay from revision 0 refused", !readOk(pack));
    }
    std::filesystem::remove(pack);
    std::printf("Pack bounds: %d checks, %d failures\n", n, bad);
    return bad != 0;
}
