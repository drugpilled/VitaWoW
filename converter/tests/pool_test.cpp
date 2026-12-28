// Stage 5.27: PackWriter::keyId - two names with the same 32-bit FNV-1a hash get different ids, the same name always the
// same id, and a map writer hands its assets (not its tiles) to the pool.   pool_test
#include "conv.h"

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <unordered_map>

using namespace w3d;

int main() {
    // find a colliding pair by brute force (birthday search over short paths)
    std::unordered_map<uint32_t, std::string> seen;
    std::string a, b;
    for (uint32_t i = 0; i < 3000000 && a.empty(); ++i) {
        std::string s = "world/generic/test" + std::to_string(i) + ".blp@64/1";
        uint32_t h = w3d_fnv1a(s.c_str());
        auto [it, fresh] = seen.emplace(h, s);
        if (!fresh) { a = it->second; b = s; }
    }
    int bad = 0;
    if (a.empty()) { std::puts("FAIL no collision found"); return 1; }
    std::printf("colliding names: %s / %s -> %08x\n", a.c_str(), b.c_str(), w3d_fnv1a(a.c_str()));
    PackWriter pool, map;
    map.setPool(&pool);
    const uint32_t ia = map.keyId(W3D_ENTRY_TEXTURE, a), ib = pool.keyId(W3D_ENTRY_TEXTURE, b);
    if (ia == ib) { std::puts("FAIL the two names share an id"); ++bad; }
    if (map.keyId(W3D_ENTRY_TEXTURE, a) != ia || pool.keyId(W3D_ENTRY_TEXTURE, b) != ib) { std::puts("FAIL ids not stable"); ++bad; }
    if (pool.keyCollisions() != 1 || map.keyCollisions() != 1) { std::puts("FAIL collision count"); ++bad; }
    if (pool.keyId(W3D_ENTRY_MODEL, b) != w3d_fnv1a(b.c_str())) { std::puts("FAIL other types are separate names"); ++bad; }
    map.add(W3D_ENTRY_TEXTURE, ia, {1, 2, 3});
    map.add(W3D_ENTRY_TERRAIN, 7, {4});
    if (!pool.has(W3D_ENTRY_TEXTURE, ia) || pool.count(W3D_ENTRY_TEXTURE) != 1 || map.count(W3D_ENTRY_TEXTURE) != 0) { std::puts("FAIL asset not in the pool"); ++bad; }
    if (pool.has(W3D_ENTRY_TERRAIN, 7) || !map.has(W3D_ENTRY_TERRAIN, 7) || !map.has(W3D_ENTRY_TEXTURE, ia)) { std::puts("FAIL tile routing"); ++bad; }
    if (map.add(W3D_ENTRY_TEXTURE, ia, {9})) { std::puts("FAIL duplicate accepted"); ++bad; }
    // ---- G04: atomic output, the entry cap, stale/failed pool parts
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / "w3d_pool_test_g04";
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::create_directories(dir, ec);
    auto slurp = [&](const fs::path& p) {
        std::ifstream f(p, std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
    };
    // writeFileAtomic replaces a complete file and leaves no temp behind; a failed write
    // (no such folder) creates nothing.
    const fs::path side = dir / "spells.txt";
    if (!writeFileAtomic(side.string(), "old", 3) || !writeFileAtomic(side.string(), "newer", 5) ||
        slurp(side) != "newer" || fs::exists(side.string() + ".w3dtmp")) { std::puts("FAIL atomic side file"); ++bad; }
    if (writeFileAtomic((dir / "nope" / "x.txt").string(), "x", 1)) { std::puts("FAIL atomic write into a missing folder"); ++bad; }
    // A pack write over an existing pack replaces it whole (temp + verify + rename).
    {
        PackWriter w;
        w.add(W3D_ENTRY_TEXTURE, 42, {1, 2, 3, 4});
        const fs::path pack = dir / "common.w3dp";
        { std::ofstream f(pack); f << "previous conversion"; }
        if (!w.write(pack.string()) || slurp(pack) == "previous conversion" || fs::exists(pack.string() + ".w3dtmp")) {
            std::puts("FAIL pack replace"); ++bad;
        }
    }
    // Over the client's 2,000,000-entry cap the pack is refused and the destination is untouched.
    {
        PackWriter w;
        for (uint32_t i = 1; i <= 2000001; ++i) w.add(W3D_ENTRY_TEXTURE, i, {1});
        const fs::path pack = dir / "huge.w3dp";
        { std::ofstream f(pack); f << "keep me"; }
        if (w.write(pack.string()) || slurp(pack) != "keep me") { std::puts("FAIL entry cap"); ++bad; }
    }
    // Stale higher-numbered pool parts of a previous set are removed by a successful writeParts.
    {
        PackWriter w;
        w.add(W3D_ENTRY_TEXTURE, 7, {9, 9, 9});
        for (const char* n : {"common1.w3dp", "common2.w3dp", "commonu.w3dp"}) { std::ofstream f(dir / n); f << "stale"; }
        if (w.writeParts((dir / "common.w3dp").string(), 1 << 20) != 1 || fs::exists(dir / "common1.w3dp") ||
            fs::exists(dir / "common2.w3dp") || !fs::exists(dir / "commonu.w3dp")) {   // the overlay is not a pool part
            std::puts("FAIL stale pool parts"); ++bad;
        }
    }
    // A part that cannot be put in place (a folder sits where common1.w3dp belongs) fails the
    // set and takes back the part already written, instead of leaving a set that looks complete.
    {
        PackWriter w;
        for (uint32_t i = 0; i < 3; ++i) w.add(W3D_ENTRY_TEXTURE, 100 + i, std::vector<uint8_t>(10000, (uint8_t)i));
        fs::create_directories(dir / "common1.w3dp", ec);
        if (w.writeParts((dir / "common.w3dp").string(), 16384) != 0 || fs::exists(dir / "common.w3dp")) {
            std::puts("FAIL partial pool set left behind"); ++bad;
        }
        fs::remove_all(dir / "common1.w3dp", ec);
    }
    fs::remove_all(dir, ec);
    std::printf("POOL IDS: %s\n", bad ? "FAIL" : "PASS");
    return bad;
}
