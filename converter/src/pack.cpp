#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
// windows.h defines far/near as empty macros; conv.h has a member named `far` and
// w3d_collision.h a local named `far`, so both macros must go before those headers.
#undef far
#undef near
#endif
#include <cmath>
#include "conv.h"
#include "w3d_collision.h"
#include "w3d_liquid.h"
#include "w3d_ground.h"
#include "w3d_nav.h"
#include "w3d_fx.h"
#include "w3d_water_light.h"
#include <unordered_set>
#include "w3d_ui.h"
#include "w3d_pack_reader.hpp"   // runtime pack reader + 64-bit seeks (--info, verify)
#include "w3d_collision_integrity.h"   // blob validators shared with the client

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace w3d {

// The client's per-pack entry cap (common/w3d_pack_reader.hpp): never emit a pack it refuses.
constexpr size_t kMaxPackEntries = 2000000;

bool renameOverFile(const std::string& from, const std::string& to) {
#ifdef _WIN32
    return MoveFileExA(from.c_str(), to.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    return std::rename(from.c_str(), to.c_str()) == 0;
#endif
}

bool writeFileAtomic(const std::string& path, const void* data, size_t n) {
    const std::string tmp = path + ".w3dtmp";
    FILE* f = std::fopen(tmp.c_str(), "wb");
    if (!f) { std::fprintf(stderr, "cannot write %s\n", path.c_str()); return false; }
    bool ok = n == 0 || std::fwrite(data, 1, n, f) == n;
    if (std::fclose(f) != 0) ok = false;   // a full disk often only shows up here
    if (ok) ok = renameOverFile(tmp, path);
    if (!ok) {
        std::fprintf(stderr, "cannot write %s (disk full?)\n", path.c_str());
        std::remove(tmp.c_str());
    }
    return ok;
}

// ------------------------------------------------------------ PackWriter
PackWriter::PackWriter() = default;

PackWriter::~PackWriter() {
    textureFlush();   // 5.35h: no texture of the pool may still be on its way to this pack
    if (spill_) {
        std::fclose(spill_);
        std::remove(spillPath_.c_str());
    }
}

bool PackWriter::setSpillPath(const std::string& path) {
    if (spill_ || !items_.empty()) return false;
    spill_ = std::fopen(path.c_str(), "w+b");
    if (!spill_) return false;
    std::setvbuf(spill_, nullptr, _IOFBF, 1 << 20);
    spillPath_ = path;
    return true;
}

uint32_t PackWriter::keyId(uint32_t type, const std::string& key) {
    if (pool_) return pool_->keyId(type, key);
    uint32_t id = w3d_fnv1a(key.c_str());
    for (uint32_t salt = 1;; ++salt) {
        if (id == 0) id = 1;   // 0 means "none" in many tables
        auto [it, fresh] = names_.emplace(((uint64_t)type << 32) | id, key);
        if (fresh && salt > 1) ++collisions_;   // a new name that had to move off another's hash
        if (fresh || it->second == key) return id;
        const std::string salted = key + "#" + std::to_string(salt);
        id = w3d_fnv1a(salted.c_str());
    }
}

bool PackWriter::add(uint32_t type, uint32_t id, std::vector<uint8_t> blob) {
    if (blob.size() > 0xFFFFFFFFull) {   // the index stores a 32-bit size: never truncate it silently
        std::fprintf(stderr, "entry type %u id %08x is over 4 GiB and cannot be packed\n", type, id);
        return false;
    }
    if (pool_ && !w3d_is_tile_entry(type)) return pool_->add(type, id, std::move(blob));
    const uint64_t key = ((uint64_t)type << 32) | id;
    if (!keys_.insert(key).second) return false;
    Item it{type, id, pos_, (uint32_t)blob.size()};
    if (spill_) {
        // reads and writes of one stream must be separated by a seek
        if (std::fseek(spill_, 0, SEEK_END) != 0 || (!blob.empty() && std::fwrite(blob.data(), 1, blob.size(), spill_) != blob.size())) {
            std::fprintf(stderr, "cannot write the spill file %s (disk full?)\n", spillPath_.c_str());
            std::exit(5);
        }
    } else {
        mem_.insert(mem_.end(), blob.begin(), blob.end());
    }
    pos_ += blob.size();
    items_.push_back(it);
    return true;
}

std::vector<uint32_t> PackWriter::ids(uint32_t type) const {
    std::vector<uint32_t> out;
    for (const auto& it : items_)
        if (it.type == type) out.push_back(it.id);
    return out;
}

bool PackWriter::get(uint32_t type, uint32_t id, std::vector<uint8_t>& out) const {
    for (const auto& it : items_)
        if (it.type == type && it.id == id) {
            out.resize(it.size);
            return readAt(it.off, out.data(), it.size);
        }
    return false;
}

bool PackWriter::readAt(uint64_t off, void* dst, size_t n) const {
    if (spill_) {
        if (std::fflush(spill_) != 0) return false;
#ifdef _WIN32
        if (_fseeki64(spill_, (long long)off, SEEK_SET) != 0) return false;
#else
        if (fseeko(spill_, (off_t)off, SEEK_SET) != 0) return false;
#endif
        return n == 0 || std::fread(dst, 1, n, spill_) == n;
    }
    if (off + n > mem_.size()) return false;
    if (n) std::memcpy(dst, mem_.data() + off, n);
    return true;
}

size_t PackWriter::totalBytes(uint32_t type) const {
    size_t n = 0;
    for (const auto& it : items_)
        if (it.type == type) n += it.size;
    return n;
}

size_t PackWriter::count(uint32_t type) const {
    size_t n = 0;
    for (const auto& it : items_)
        if (it.type == type) ++n;
    return n;
}

std::vector<const PackWriter::Item*> PackWriter::fileOrder() const {
    // Order: terrain, placements, models, textures — the client reads in file
    // order, so the small structural entries come first.
    std::vector<const Item*> order;
    const uint32_t known[] = {W3D_ENTRY_PACKINFO, W3D_ENTRY_TERRAIN, W3D_ENTRY_PLACEMENT, W3D_ENTRY_WATER, W3D_ENTRY_LIQUID, W3D_ENTRY_GROUND, W3D_ENTRY_COLLISION, W3D_ENTRY_NAV, W3D_ENTRY_MODEL,
                              W3D_ENTRY_DISPLAY, W3D_ENTRY_CHARACTER, W3D_ENTRY_ITEM, W3D_ENTRY_CREATURE, W3D_ENTRY_TEXTURE,
                              W3D_ENTRY_CHARIMG};
    for (uint32_t t : known)
        for (const auto& it : items_)
            if (it.type == t) order.push_back(&it);
    for (const auto& it : items_)   // anything newer than this list still gets written
        if (std::find(std::begin(known), std::end(known), it.type) == std::end(known)) order.push_back(&it);
    return order;
}

bool PackWriter::writeItems(const std::string& path, const std::vector<const Item*>& orderIn, const W3dPackInfo* info) const {
    static const uint8_t pad0[W3D_BLOB_ALIGN] = {};
    if (orderIn.size() + (info ? 1 : 0) > kMaxPackEntries) {
        std::fprintf(stderr, "%s would hold %zu entries, over the client's %zu-entry limit: not written\n", path.c_str(),
                     orderIn.size() + (info ? 1 : 0), kMaxPackEntries);
        return false;
    }
    // Stage beside the destination and rename over it only after the read-back verify passes:
    // an interrupted or failed write leaves the previous pack (and the previous set) intact.
    const std::string tmpPath = path + ".w3dtmp";
    FILE* f = std::fopen(tmpPath.c_str(), "wb");
    if (!f) return false;
    std::setvbuf(f, nullptr, _IOFBF, 1 << 20);
    bool ok = true;
    uint64_t at = 0;
    auto put = [&](const void* p, size_t n) {
        if (n && std::fwrite(p, 1, n, f) != n) ok = false;
        at += n;
    };
    std::vector<W3dEntry> index;
    const std::vector<const Item*>& order = orderIn;
    index.reserve(order.size() + 1);
    W3dPackHeader zero{};
    put(&zero, sizeof zero);
    if (info) {   // PINF first: the client reads it before anything else
        while (at % W3D_BLOB_ALIGN) put(pad0, 1);
        index.push_back(W3dEntry{W3D_ENTRY_PACKINFO, 0, (uint32_t)at, (uint32_t)sizeof(W3dPackInfo)});
        put(info, sizeof *info);
    }
    std::vector<uint8_t> buf(1 << 20);
    const uint8_t pad[W3D_BLOB_ALIGN] = {};
    uint64_t total = 0;
    for (const Item* it : order) {
        if (!ok) break;
        while (at % W3D_BLOB_ALIGN) put(pad, 1);
        if (at + it->size > 0xFFFFFFFFull) {
            std::fprintf(stderr, "the pack passes 4 GB (32-bit offsets, and FAT32 cannot hold more): convert a smaller region "
                                 "or lower --terrain-tex / --model-tex / --creature-tex\n");
            ok = false;
            break;
        }
        index.push_back(W3dEntry{it->type, it->id, (uint32_t)at, it->size});
        for (uint64_t done = 0; done < it->size && ok;) {
            size_t n = (size_t)std::min<uint64_t>(buf.size(), it->size - done);
            if (!readAt(it->off + done, buf.data(), n)) { ok = false; break; }
            put(buf.data(), n);
            done += n;
        }
        total += it->size;
    }
    if (ok) {
        while (at % W3D_BLOB_ALIGN) put(pad, 1);
        const uint64_t indexAt = at;
        if (indexAt + index.size() * sizeof(W3dEntry) > 0xFFFFFFFFull) {
            std::fprintf(stderr, "the pack passes 4 GB\n");
            ok = false;
        } else {
            put(index.data(), index.size() * sizeof(W3dEntry));
            W3dPackHeader h{W3DP_MAGIC, W3DP_VERSION, (uint32_t)index.size(), (uint32_t)indexAt};
            if (ok && std::fseek(f, 0, SEEK_SET) == 0) {
                if (std::fwrite(&h, sizeof h, 1, f) != 1) ok = false;
            } else {
                ok = false;
            }
        }
    }
    if (std::fclose(f) != 0) ok = false;
    (void)total;
    if (ok) {   // read the staged pack back: header, index and every entry we added must be in it
        FILE* r = std::fopen(tmpPath.c_str(), "rb");
        W3dPackHeader h{};
        bool good = r && std::fread(&h, sizeof h, 1, r) == 1 && h.magic == W3DP_MAGIC && h.version == W3DP_VERSION &&
                    h.entryCount == index.size() &&
                    (uint64_t)h.indexOffset + (uint64_t)h.entryCount * sizeof(W3dEntry) <= at;
        if (!good && r) std::fprintf(stderr, "  VERIFY: header of %s does not match\n", path.c_str());
        size_t missing = 0;
        if (good) {
            std::vector<W3dEntry> back(h.entryCount);
            good = w3dSeek64(r, h.indexOffset) &&
                   std::fread(back.data(), sizeof(W3dEntry), back.size(), r) == back.size();
            if (good) {
                std::unordered_set<uint64_t> have;
                for (const W3dEntry& e : back) have.insert(((uint64_t)e.type << 32) | e.id);
                for (const Item* it : order) {
                    const uint64_t k = ((uint64_t)it->type << 32) | it->id;
                    if (!have.count(k)) {
                        if (missing++ < 10) std::fprintf(stderr, "  VERIFY: entry type %u id %08x is not in the written pack\n", (unsigned)(k >> 32), (unsigned)k);
                    }
                }
            }
        }
        if (r) std::fclose(r);
        if (!good || missing) {
            std::fprintf(stderr, "pack verify FAILED (%zu entries missing)\n", missing);
            ok = false;   // a pack that does not read back is a failed conversion, never a success
        } else {
            std::printf("pack verify: %zu entries, every added entry is in the index\n", index.size());
        }
    }
    if (ok) ok = renameOverFile(tmpPath, path);
    if (!ok) std::remove(tmpPath.c_str());   // the destination keeps whatever complete pack it had
    return ok;
}

bool PackWriter::writeOnly(const std::string& path, uint32_t type, const std::unordered_set<uint32_t>& ids) const {
    textureFlush();
    std::vector<const Item*> order;
    for (const Item* it : fileOrder())
        if (it->type == type && ids.count(it->id)) order.push_back(it);
    return writeItems(path, order, haveInfo_ ? &info_ : nullptr);
}

bool PackWriter::write(const std::string& path) const {
    textureFlush();
    if (pool_) {   // a map pack: its tiles only, and the PINF naming the pool
        std::vector<const Item*> order = fileOrder();
        return writeItems(path, order, haveInfo_ ? &info_ : nullptr);
    }
    return writeItems(path, fileOrder(), haveInfo_ ? &info_ : nullptr);
}

int PackWriter::writeParts(const std::string& basePath, uint64_t partBytes) const {
    textureFlush();
    const std::vector<const Item*> order = fileOrder();
    std::vector<std::vector<const Item*>> parts(1);
    uint64_t used = 0;
    const uint64_t limit = std::max<uint64_t>(partBytes, 1 << 14);
    for (const Item* it : order) {
        const uint64_t need = it->size + W3D_BLOB_ALIGN + sizeof(W3dEntry);
        // Split on the client's entry cap too (one slot per part is the PINF): a part of many
        // tiny entries must not pass the limit just because it fits the byte budget.
        if ((used && used + need > limit) || parts.back().size() + 1 >= kMaxPackEntries) { parts.emplace_back(); used = 0; }
        parts.back().push_back(it);
        used += need;
    }
    if (parts.size() > 0xFFFF) {
        std::fprintf(stderr, "the pool would need %zu parts, more than the pack info can name: not written\n", parts.size());
        return 0;
    }
    std::string stem = basePath;
    if (stem.size() > 5 && stem.compare(stem.size() - 5, 5, ".w3dp") == 0) stem.resize(stem.size() - 5);
    std::vector<std::string> written;
    for (size_t k = 0; k < parts.size(); ++k) {
        W3dPackInfo info = info_;
        info.kind = W3D_PACK_POOL;
        info.part = (uint16_t)k;
        info.partCount = (uint16_t)parts.size();
        const std::string p = k ? stem + std::to_string(k) + ".w3dp" : stem + ".w3dp";
        if (!writeItems(p, parts[k], &info)) {
            // A partial set must not be left looking complete (its PINF claims the full count):
            // take back the parts this run already put in place.
            for (const std::string& w : written) std::remove(w.c_str());
            return 0;
        }
        written.push_back(p);
        std::printf("  pool part %zu: %s, %zu entries\n", k, p.c_str(), parts[k].size());
    }
    // Stale higher-numbered parts of a previous, larger pool are not part of this set: remove
    // them, or a later copy could mix them in. Only this stem's own numbered parts are touched.
    {
        std::error_code ec;
        const fs::path dir = fs::path(stem).parent_path();
        const std::string base = fs::path(stem).filename().string();
        for (fs::directory_iterator it(dir.empty() ? fs::path(".") : dir, ec), end; !ec && it != end; it.increment(ec)) {
            const auto& e = *it;
            const std::string name = e.path().filename().string();
            if (name.rfind(base, 0) != 0 || name.size() <= base.size() + 5) continue;
            const std::string mid = name.substr(base.size(), name.size() - base.size() - 5);
            if (name.compare(name.size() - 5, 5, ".w3dp") != 0) continue;
            if (mid.empty() || mid.find_first_not_of("0123456789") != std::string::npos) continue;
            if ((mid.size() > 6 || std::stoul(mid) >= parts.size()) && !fs::remove(e.path(), ec)) {
                std::fprintf(stderr, "cannot remove the stale pool part %s\n", e.path().string().c_str());
                return 0;
            }
        }
        if (ec) {
            std::fprintf(stderr, "cannot list %s to clean stale pool parts\n", dir.string().c_str());
            return 0;
        }
    }
    return (int)parts.size();
}

// ------------------------------------------------------------ DataDir
std::string DataDir::normalize(const std::string& gamePath) {
    std::string s = gamePath;
    for (char& c : s) {
        if (c == '\\') c = '/';
        c = (char)std::tolower((unsigned char)c);
    }
    while (!s.empty() && s[0] == '/') s.erase(0, 1);
    return s;
}

bool DataDir::open(const std::string& root) {
    std::error_code ec;
    if (!fs::is_directory(root, ec)) return false;
    for (auto& e : fs::directory_iterator(root, ec)) {
        std::string ext = e.path().extension().string();
        for (char& c : ext) c = (char)std::tolower((unsigned char)c);
        if (ext == ".mpq") {
            const bool ok = openMpq(root);
            // 6.98: loose files next to the archives (a Turtle WoW client has Data\Interface\...): read when no archive has
            // the file. Only the folders that hold such overrides, not the whole tree.
            for (const char* sub : {"Interface", "interface"}) {
                const fs::path d = fs::path(root) / sub;
                if (!fs::is_directory(d, ec)) continue;
                for (auto it = fs::recursive_directory_iterator(d, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
                    if (ec) break;
                    if (!it->is_regular_file(ec)) continue;
                    std::string rel = fs::relative(it->path(), root, ec).generic_string();
                    files_.emplace(normalize(rel), it->path().string());
                }
                break;
            }
            // 7.14: the same for the selected locale's loose Interface overrides (read() prefers <locale>/<key>).
            const std::string loc = gameLocaleDir();
            if (!loc.empty() && loc != "auto")
                for (const char* sub : {"Interface", "interface"}) {
                    const fs::path d = fs::path(root) / loc / sub;
                    if (!fs::is_directory(d, ec)) continue;
                    for (auto it = fs::recursive_directory_iterator(d, ec); it != fs::recursive_directory_iterator(); it.increment(ec)) {
                        if (ec) break;
                        if (!it->is_regular_file(ec)) continue;
                        std::string rel = fs::relative(it->path(), root, ec).generic_string();
                        files_.emplace(normalize(rel), it->path().string());
                    }
                    break;
                }
            return ok;
        }
    }
    for (auto it = fs::recursive_directory_iterator(root, ec); it != fs::recursive_directory_iterator();
         it.increment(ec)) {
        if (ec) break;
        if (!it->is_regular_file(ec)) continue;
        std::string rel = fs::relative(it->path(), root, ec).generic_string();
        files_[normalize(rel)] = it->path().string();
    }
    return !files_.empty();
}

bool DataDir::read(const std::string& gamePath, std::vector<uint8_t>& out) const {
    if (fdid_) { bool handled = false; const bool ok = readForever(gamePath, out, handled); if (handled) return ok; }
    const std::string key = normalize(gamePath);
    const std::string loc = normalize(gameLocaleDir());
    auto findLoose = [&](const std::string& k) -> const std::string* {
        auto it = files_.find(k);
        return it == files_.end() ? nullptr : &it->second;
    };
    // 7.14: an extracted client keeps DBFilesClient under Data/<locale>/: prefer it over the English / base copy.
    if (!loc.empty() && loc != "auto") {
        const std::string* f = findLoose(loc + "/" + key);
        if (!f) f = findLoose("data/" + loc + "/" + key);
        if (f && readFileFast(*f, out)) return true;
    }
    if (!archives_.empty()) {
        if (readMpq(gamePath, out)) return true;
        if (files_.empty()) return false;
        const std::string* f = findLoose(key);
        return f && readFileFast(*f, out);
    }
    const std::string* f = findLoose(key);
    if (!f) f = findLoose("data/" + key);   // some extractors keep a leading "data/" component
    return f && readFileFast(*f, out);
}

// ------------------------------------------------------------ validator
namespace {
const char* typeName(uint32_t t) {
    switch (t) {
        case W3D_ENTRY_TERRAIN: return "TERR";
        case W3D_ENTRY_TEXTURE: return "TEX ";
        case W3D_ENTRY_MODEL: return "MODL";
        case W3D_ENTRY_PLACEMENT: return "PLCM";
        case W3D_ENTRY_LOCAL_LIGHT: return "LLIT";
        case W3D_ENTRY_WATER: return "WATR";
        case W3D_ENTRY_LIQUID: return "LIQD";
        case W3D_ENTRY_PACKINFO: return "PINF";
        case W3D_ENTRY_COLLISION: return "COLL";
        case W3D_ENTRY_GROUND: return "GRND";
        case W3D_ENTRY_NAV: return "NAVM";
        case W3D_ENTRY_CREATURE: return "CMDL";
        case W3D_ENTRY_DISPLAY: return "CDSP";
        case W3D_ENTRY_CHARACTER: return "CHRS";
        case W3D_ENTRY_CHARIMG: return "CIMG";
        case W3D_ENTRY_ITEM: return "ITEM";
        case W3D_ENTRY_GLUE: return "GLUE";
        case W3D_ENTRY_SPELLFX: return "SVFX";
        case W3D_ENTRY_WATER_LIGHT: return "WLIT";
        case W3D_ENTRY_UI_DIR: return "UIDR";
        case W3D_ENTRY_UI_TEX: return "UITX";
    }
    return "????";
}
const char* fmtName(uint8_t f) {
    static const char* n[] = {"RGB565", "ETC1", "ETC1A4", "RGBA4", "RGBA5551", "A8"};
    if (f == W3D_TEX_DXT1) return "DXT1";   // WoWVita
    if (f == W3D_TEX_DXT3) return "DXT3";
    if (f == W3D_TEX_DXT5) return "DXT5";
    return f < 6 ? n[f] : "?";
}
}  // namespace

bool readFileFast(const std::string& path, std::vector<uint8_t>& out) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return false;
    const std::streamoff size = f.tellg();
    if (size < 0) return false;
    f.seekg(0);
    out.resize((size_t)size);
    return size == 0 || (bool)f.read(reinterpret_cast<char*>(out.data()), size);
}

int printPackInfo(const std::string& path) {
    // The diagnostic validates a pack at least as strictly as the client
    // reader, and streams it: the header/index/PINF go through the runtime
    // reader (entry count capped by file size before allocation, entry
    // ranges, duplicates and PINF sanity refused), companion pool parts the
    // same, and each blob is read on its own - a multi-GB pool part is never
    // held in RAM whole, and no unchecked count sizes an allocation.
    auto fail = [](const char* m) { std::fprintf(stderr, "INVALID: %s\n", m); return 2; };
    std::vector<W3dEntry> index;
    W3dPackInfo pi{};
    char err[256]{};
    if (!readPackIndex(path.c_str(), index, &pi, err, sizeof err)) return fail(err);
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) { std::fprintf(stderr, "cannot open %s\n", path.c_str()); return 1; }
    struct FileGuard { FILE* f; ~FileGuard() { std::fclose(f); } } guard{f};
    uint64_t fileSize = 0;
    if (!w3dFileSize64(f, fileSize)) return fail("cannot size the pack");

    std::map<uint32_t, size_t> bytesBy, countBy;
    struct Ref { const W3dEntry* e; bool local; };
    std::map<std::pair<uint32_t, uint32_t>, Ref> byKey;
    bool haveInfo = false;
    for (const W3dEntry& e : index) {
        if (e.offset % W3D_BLOB_ALIGN) return fail("entry misaligned");
        bytesBy[e.type] += e.size;
        countBy[e.type]++;
        byKey[{e.type, e.id}] = {&e, true};
        haveInfo |= e.type == W3D_ENTRY_PACKINFO;
    }
    // stage 5.27: a map pack or a pool part refers to entries of the other pool parts next to it
    std::vector<std::vector<W3dEntry>> companions;
    if (haveInfo) {
        static const char* kKind[4] = {"standalone", "pool part", "map", "update overlay"};
        std::printf("  PINF: %s, build %08x, part %u of %u, map %u, data revision %u", kKind[pi.kind], pi.buildId, pi.part,
                    pi.partCount, pi.mapId, pi.dataRevision);
        std::printf(", game version %s%s", w3d_game_version_name(w3d_pack_game_version(&pi)),
                    pi.reserved[1] == W3D_GAME_LEGACY ? " (untagged legacy pack)" : "");
        if (pi.kind == W3D_PACK_UPDATE)
            std::printf(" (%s update, applies on exactly revision %u data, credits revision %u)",
                        pi.part == W3D_UPDATE_CREATURES ? "creatures" : pi.part == W3D_UPDATE_GRASS ? "grass" : pi.part == W3D_UPDATE_PLANTS ? "plants" : pi.part == W3D_UPDATE_WATER ? "water" : pi.part == W3D_UPDATE_SPELLS ? "spells" : pi.part == W3D_UPDATE_NAV ? "walking map" : pi.part == W3D_UPDATE_TRANSPORTS ? "transport collision" : "pre-category",
                        pi.reserved[0], pi.dataRevision);
        std::printf("\n");
        if (pi.kind == W3D_PACK_MAP || pi.kind == W3D_PACK_POOL) {
            const fs::path dir = fs::path(path).parent_path();
            int parts = pi.kind == W3D_PACK_POOL ? pi.partCount : 1;
            if (parts < 1 || parts > 64) return fail("pool part count out of range");
            for (int k = 0; k < parts; ++k) {
                if (pi.kind == W3D_PACK_POOL && k == pi.part) continue;
                const fs::path p = dir / (k ? "common" + std::to_string(k) + ".w3dp" : std::string("common.w3dp"));
                std::vector<W3dEntry> idx;
                W3dPackInfo ci{};
                if (!readPackIndex(p.string().c_str(), idx, &ci, err, sizeof err))
                    return fail(("the pool part " + p.string() + " is missing or damaged: " + err).c_str());
                if (ci.kind != W3D_PACK_POOL || ci.buildId != pi.buildId || ci.dataRevision != pi.dataRevision ||
                    w3d_pack_game_version(&ci) != w3d_pack_game_version(&pi) || ci.part != k)
                    return fail(("the pool part " + p.string() + " is from another conversion").c_str());
                if (k == 0 && pi.kind == W3D_PACK_MAP) {
                    parts = ci.partCount;
                    if (parts < 1 || parts > 64) return fail("pool part count out of range");
                } else if (ci.partCount != parts) {
                    return fail(("the pool part " + p.string() + " disagrees on the part count").c_str());
                }
                {   // stage 6.12: do the pool's models carry the LOD table? (a sample: reading them all would take minutes)
                    FILE* g = std::fopen(p.string().c_str(), "rb");
                    size_t seenM = 0, lodM = 0, seenC = 0, lodC = 0;
                    std::vector<uint8_t> blob;
                    if (g) {
                        for (const W3dEntry& x : idx) {
                            const bool model = x.type == W3D_ENTRY_MODEL, cre = x.type == W3D_ENTRY_CREATURE;
                            if ((!model && !cre) || (model ? seenM : seenC) >= 400 || x.size > (8u << 20)) continue;
                            blob.resize(x.size);
                            if (!w3dSeek64(g, x.offset) || std::fread(blob.data(), 1, x.size, g) != x.size) break;
                            if (model) { ++seenM; lodM += w3d_model_lods(blob.data(), x.size) != nullptr; }
                            else { ++seenC; lodC += w3d_creature_lods(blob.data(), x.size) != nullptr; }
                        }
                        std::fclose(g);
                    }
                    std::printf("  %s: LOD table (6.12) in %zu of %zu sampled models, %zu of %zu creature models\n",
                                p.filename().string().c_str(), lodM, seenM, lodC, seenC);
                }
                companions.push_back(std::move(idx));
            }
            size_t n = 0;
            for (auto& c : companions)
                for (const W3dEntry& x : c)
                    if (x.type != W3D_ENTRY_PACKINFO && byKey.emplace(std::make_pair(x.type, x.id), Ref{&x, false}).second) ++n;
            std::printf("  pool: %zu other file(s) of this conversion read, %zu entries\n", companions.size(), n);
        }
    }
    auto texOk = [&](uint32_t id) { return byKey.count({W3D_ENTRY_TEXTURE, id}) != 0; };

    std::printf("%s: %llu bytes, %zu entries\n", path.c_str(), (unsigned long long)fileSize, index.size());
    for (auto& [t, n] : countBy)
        std::printf("  %s x%-4zu %8.1f KB\n", typeName(t), n, bytesBy[t] / 1024.0);

    // One blob at a time, read where it lies. An entry past the cap is not a
    // blob any reader could hold either; refuse it plainly, never allocate it.
    constexpr uint32_t kMaxBlob = 256u << 20;
    std::vector<uint8_t> blob;
    auto readBlob = [&](const W3dEntry& e) -> const uint8_t* {
        if (e.size > kMaxBlob) return nullptr;
        blob.resize(std::max<uint32_t>(e.size, 1));   // never a null blob pointer
        if (!w3dSeek64(f, e.offset) || (e.size && std::fread(blob.data(), 1, e.size, f) != e.size)) return nullptr;
        return blob.data();
    };
    // A header copy that never reads past the blob (legacy blobs end theirs early).
    auto hdr = [](const uint8_t* p, uint32_t size, auto& out) {
        out = {};
        std::memcpy(&out, p, std::min<size_t>(sizeof out, size));
    };

    size_t texGpu = 0, missingTex = 0, totalPlacements = 0, fxModels = 0, fxEmitters = 0, fxGlows = 0, fxAnimated = 0, uvModels = 0, portalModels = 0, portalCount = 0, portalLost = 0, lodModels = 0, lodCreatures = 0, farCreatures = 0;
    std::map<uint8_t, size_t> fmtCount;
    for (const W3dEntry& e : index) {
        const bool inspect = e.type == W3D_ENTRY_TEXTURE || e.type == W3D_ENTRY_UI_TEX || e.type == W3D_ENTRY_TERRAIN ||
                             e.type == W3D_ENTRY_WATER || e.type == W3D_ENTRY_LIQUID || e.type == W3D_ENTRY_MODEL ||
                             e.type == W3D_ENTRY_SPELLFX || e.type == W3D_ENTRY_GROUND || e.type == W3D_ENTRY_COLLISION ||
                             e.type == W3D_ENTRY_CREATURE || e.type == W3D_ENTRY_DISPLAY || e.type == W3D_ENTRY_CHARACTER ||
                             e.type == W3D_ENTRY_CHARIMG || e.type == W3D_ENTRY_ITEM || e.type == W3D_ENTRY_GLUE ||
                             e.type == W3D_ENTRY_LOCAL_LIGHT || e.type == W3D_ENTRY_PLACEMENT || e.type == W3D_ENTRY_WATER_LIGHT || e.type == W3D_ENTRY_NAV;
        if (!inspect) continue;
        const uint8_t* p = readBlob(e);
        if (!p) return fail(e.size > kMaxBlob ? "entry too large to validate" : "entry cannot be read");
        if (e.type == W3D_ENTRY_TEXTURE || e.type == W3D_ENTRY_UI_TEX) {
            if (w3d_integrity::texture(p, e.size, e.type == W3D_ENTRY_UI_TEX) != w3d_integrity::Error::None)
                return fail("texture header / mip chain out of bounds");
            W3dTexHeader t; hdr(p, e.size, t);
            texGpu += t.dataSize;
            fmtCount[t.format]++;
        } else if (e.type == W3D_ENTRY_TERRAIN) {
            if (w3d_integrity::terrain(p, e.size, e.id) != w3d_integrity::Error::None) return fail("terrain layout / index out of bounds");
            W3dTerrainHeader t; hdr(p, e.size, t);
            const W3dTerrainBatch* bt = reinterpret_cast<const W3dTerrainBatch*>(p + t.offBatches);
            uint32_t lod0 = 0, lod1 = 0, lod2 = 0;
            for (uint32_t k = 0; k < t.batchCount; ++k) {
                lod0 += bt[k].indexCount[0]; lod1 += bt[k].indexCount[1]; lod2 += bt[k].indexCount[2];
            }
            const uint32_t* ids = reinterpret_cast<const uint32_t*>(p + t.offTexIds);
            for (uint32_t k = 0; k < t.texCount; ++k) if (!texOk(ids[k])) ++missingTex;
            std::printf("  tile %u_%u grid %u: %u verts, tris LOD0/1/2 %u/%u/%u, %u batches, %u textures\n",
                        t.tileX, t.tileY, t.gridSize, t.vertexCount, lod0 / 3, lod1 / 3, lod2 / 3, t.batchCount, t.texCount);
        } else if (e.type == W3D_ENTRY_WATER) {
            if (w3d_integrity::water(p, e.size, e.id) != w3d_integrity::Error::None) return fail("water layout / index out of bounds");
            W3dWaterHeader t; hdr(p, e.size, t);
            const W3dWaterBatch* bt = reinterpret_cast<const W3dWaterBatch*>(p + t.offBatches);
            uint32_t frames = 0;
            for (uint32_t k = 0; k < t.batchCount; ++k) frames = std::max<uint32_t>(frames, bt[k].frames);
            std::printf("  water %u_%u: %u tris, %u batches, %u textures (%u frames)\n", t.tileX, t.tileY, t.indexCount / 3,
                        t.batchCount, t.texCount, frames);
            const uint32_t* ids = reinterpret_cast<const uint32_t*>(p + t.offTexIds);
            for (uint32_t k = 0; k < t.texCount; ++k) if (!texOk(ids[k])) ++missingTex;
            if (!byKey.count({W3D_ENTRY_TERRAIN, e.id})) return fail("water without terrain tile");
        } else if (e.type == W3D_ENTRY_LIQUID) {
            if (w3d_integrity::liquid(p, e.size, e.id) != w3d_integrity::Error::None) return fail("liquid grid");
            if (!byKey.count({W3D_ENTRY_TERRAIN, e.id})) return fail("liquid without terrain tile");
            W3dLiquidHeader lh; hdr(p, e.size, lh);
            const W3dLiquidChunk* lc = reinterpret_cast<const W3dLiquidChunk*>(p + lh.offChunks);
            size_t cells[4] = {0, 0, 0, 0}, deep = 0, wmo = 0;
            for (uint32_t k = 0; k < lh.chunkCount; ++k)
                for (uint8_t fl : lc[k].cell) {
                    if (fl == W3D_LIQ_DRY) continue;
                    ++cells[fl & W3D_LIQ_KIND];
                    deep += (fl & W3D_LIQ_DEEP) != 0;
                    wmo += (fl & W3D_LIQ_WMO) != 0;
                }
            std::printf("  liquid %u_%u: %u chunks, cells water %zu ocean %zu magma %zu slime %zu (deep %zu, buildings %zu), "
                        "fog %u %u %u / %.0f yd\n", lh.tileX, lh.tileY, lh.chunkCount, cells[0], cells[1], cells[2], cells[3], deep,
                        wmo, lh.look[0].fog[0], lh.look[0].fog[1], lh.look[0].fog[2], lh.look[0].fogEnd);
        } else if (e.type == W3D_ENTRY_MODEL) {
            if (w3d_integrity::model(p, e.size) != w3d_integrity::Error::None) return fail("model layout / index out of bounds");
            W3dModelHeader m; hdr(p, e.size, m);
            const W3dSubmesh* s = reinterpret_cast<const W3dSubmesh*>(p + m.offSubmeshes);
            for (uint32_t k = 0; k < m.submeshCount; ++k)
                if (s[k].tex != W3D_NO_TEXTURE && s[k].tex >= m.texCount) return fail("submesh tex index");
            const uint32_t* ids = reinterpret_cast<const uint32_t*>(p + m.offTexIds);
            for (uint32_t k = 0; k < m.texCount; ++k) if (!texOk(ids[k])) ++missingTex;
            if (m.offTexIds >= W3D_MODEL_HDR_LOD_END && m.lodCount) {   // stage 6.12
                if (!w3d_model_lods(p, e.size)) return fail("model LOD table");
                ++lodModels;
            }
            if (m.offTexIds >= W3D_MODEL_HDR_UVA_END && m.offUvAnim) {   // 6.41: moving textures
                const W3dUvAnimTable* ut = w3d_model_uvanim(p, e.size);
                if (!ut) return fail("model UV animation table");
                const uint16_t* us = reinterpret_cast<const uint16_t*>(p + ut->offSub);
                for (uint32_t k = 0; k < m.submeshCount; ++k)
                    if (us[k] != W3D_UVA_NONE && us[k] >= ut->animCount) return fail("submesh UV animation index");
                ++uvModels;
            }
            if (m.offTexIds >= W3D_MODEL_HDR_PORTAL_END && m.offPortals) {   // 6.42: WMO portals
                const W3dPortalTable* pt = w3d_model_portals(p, e.size);
                if (!pt) return fail("model portal table");
                const W3dPortal* pp = w3d_portals_of(pt);
                for (uint32_t k = 0; k < pt->count; ++k) {
                    const float nl = pp[k].plane[0] * pp[k].plane[0] + pp[k].plane[1] * pp[k].plane[1] + pp[k].plane[2] * pp[k].plane[2];
                    if (!(nl > 0.9f && nl < 1.1f) || !(pp[k].radius >= 0) || !pp[k].toModel) return fail("portal plane / sphere / target");
                    if (!byKey.count({W3D_ENTRY_MODEL, pp[k].toModel})) ++portalLost;   // (a group left out: --wmo-exterior-only, or a failed one)
                }
                ++portalModels;
                portalCount += pt->count;
            }
            if (const W3dFxHeader* fx = w3d_model_fx(p, e.size)) {   // stage 5.32: effects behind the footer
                ++fxModels;
                fxEmitters += fx->emitterCount;
                fxGlows += fx->glowCount;
                const uint32_t* fid = reinterpret_cast<const uint32_t*>(p + fx->offTexIds);
                for (uint32_t k = 0; k < fx->texCount; ++k) if (!texOk(fid[k])) ++missingTex;
                const W3dFxEmitter* em = reinterpret_cast<const W3dFxEmitter*>(p + fx->offEmitters);
                for (uint32_t k = 0; k < fx->emitterCount; ++k)
                    if ((em[k].tex != 0xFFFF && em[k].tex >= fx->texCount) || !em[k].rows || !em[k].cols || !(em[k].life > 0))
                        return fail("fx emitter");
                if (fx->animOff4) {   // stage 5.35: the bone animation must be a valid block that fits the mesh and the fx
                    ++fxAnimated;
                    const W3dFxAnimView av = w3d_fx_anim(p, e.size, fx);
                    if (!av.a || av.a->subCount != m.submeshCount || av.a->emitterCount != fx->emitterCount ||
                        av.a->glowCount != fx->glowCount) return fail("fx animation block");
                    for (uint32_t k = 0; k < av.a->subCount; ++k) if (av.subBone[k] >= av.a->boneCount) return fail("fx animation bone");
                    for (uint32_t k = 0; k < av.a->emitterCount; ++k) if (av.emitterBone[k] >= av.a->boneCount) return fail("fx animation bone");
                    for (uint32_t k = 0; k < av.a->glowCount; ++k) if (av.glowBone[k] >= av.a->boneCount) return fail("fx animation bone");
                    for (uint32_t k = 0; k < (uint32_t)av.a->frames * av.a->boneCount * 12u; ++k)
                        if (!std::isfinite(av.mat[k])) return fail("fx animation matrix");
                }
            }
        } else if (e.type == W3D_ENTRY_WATER_LIGHT) {
            if (!w3d_water_light_valid(p, e.size)) return fail("water light");
        } else if (e.type == W3D_ENTRY_SPELLFX) {   // stage 5.33
            if (e.size < sizeof(W3dSpellFxHeader)) return fail("spell fx size");
            W3dSpellFxHeader h; hdr(p, e.size, h);
            if (h.magic != W3D_SVFX_MAGIC || (h.offEffects & 3) || (h.offVisuals & 3) || (h.offSpells & 3) ||
                h.offEffects + (uint64_t)h.effectCount * sizeof(W3dSpellEffect) > e.size ||
                h.offVisuals + (uint64_t)h.visualCount * sizeof(W3dSpellVisual) > e.size ||
                h.offSpells + (uint64_t)h.spellCount * sizeof(W3dSpellRef) > e.size) return fail("spell fx range");
            const W3dSpellEffect* ef = reinterpret_cast<const W3dSpellEffect*>(p + h.offEffects);
            const W3dSpellVisual* vi = reinterpret_cast<const W3dSpellVisual*>(p + h.offVisuals);
            const W3dSpellRef* sr = reinterpret_cast<const W3dSpellRef*>(p + h.offSpells);
            for (uint32_t k = 0; k < h.effectCount; ++k) if (!byKey.count({W3D_ENTRY_MODEL, ef[k].model})) return fail("spell effect model not packed");
            size_t missiles = 0;
            for (uint32_t k = 0; k < h.visualCount; ++k) {
                if (k && vi[k].id <= vi[k - 1].id) return fail("spell visuals not sorted");
                for (int s = 0; s < W3D_SFX_STAGES; ++s)
                    for (int j = 0; j < 2; ++j)
                        if (vi[k].effect[s][j] != 0xFFFF && vi[k].effect[s][j] >= h.effectCount) return fail("spell visual effect index");
                missiles += vi[k].effect[W3D_SFX_MISSILE][0] != 0xFFFF;
            }
            size_t states = 0, channels = 0;
            for (uint32_t k = 0; k < h.visualCount; ++k) {
                states += vi[k].effect[W3D_SFX_STATE][0] != W3D_SFX_NONE;
                channels += vi[k].effect[W3D_SFX_CHANNEL][0] != W3D_SFX_NONE;
            }
            if ((h.levelUp != W3D_SFX_NONE && h.levelUp >= h.effectCount) || (h.loot != W3D_SFX_NONE && h.loot >= h.effectCount))
                return fail("spell fx special effect index");
            if (h.offEffects >= sizeof h && ((h.arrow != W3D_SFX_NONE && h.arrow >= h.effectCount) || (h.bullet != W3D_SFX_NONE && h.bullet >= h.effectCount)))
                return fail("spell fx ammo effect index");
            size_t withSpeed = 0;
            for (uint32_t k = 0; k < h.spellCount; ++k) {
                if (k && sr[k].spell <= sr[k - 1].spell) return fail("spell refs not sorted");
                if (sr[k].visual >= h.visualCount) return fail("spell ref visual index");
                withSpeed += sr[k].speed > 0;
            }
            std::printf("  spell fx: %u spells (%zu with a missile speed), %u visuals (%zu with a missile), %u effect models\n",
                        h.spellCount, withSpeed, h.visualCount, missiles, h.effectCount);
            {   // 5.35f: a few well-known spells (Fireball, Frostbolt, Smite, Lesser Heal, Wrath, Immolate, Shadow Bolt, Lightning Bolt)
                std::printf("  spell fx known:");
                for (uint32_t id : {133u, 116u, 585u, 2050u, 5176u, 348u, 686u, 403u}) {
                    bool found = false;
                    for (uint32_t k = 0; k < h.spellCount && !found; ++k) found = sr[k].spell == id;
                    std::printf(" %u:%s", id, found ? "yes" : "NO");
                }
                std::printf("\n");
            }
            std::printf("  spell fx: %zu auras, %zu channels, level-up %s, loot sparkle %s\n", states, channels,
                        h.levelUp != W3D_SFX_NONE ? "yes" : "no", h.loot != W3D_SFX_NONE ? "yes" : "no");
        } else if (e.type == W3D_ENTRY_NAV) {
            if (!w3d_nav_valid(p, e.size)) return fail("walking map layout out of bounds");
        } else if (e.type == W3D_ENTRY_GROUND) {
            if (w3d_integrity::ground(p, e.size, e.id) != w3d_integrity::Error::None) return fail("ground range / tile");
            if (!byKey.count({W3D_ENTRY_TERRAIN, e.id})) return fail("ground without terrain tile");
            W3dGroundHeader gh; hdr(p, e.size, gh);
            const W3dGroundChunk* gc = reinterpret_cast<const W3dGroundChunk*>(p + sizeof(W3dGroundHeader));
            uint32_t present = 0, holes = 0;
            for (int k = 0; k < 256; ++k) { present += (gc[k].flags & W3D_GROUND_CHUNK_PRESENT) != 0; holes += gc[k].holes != 0; }
            std::printf("  ground %u_%u: %u of 256 chunks, %u with holes, zScale %.4f\n", gh.tileX, gh.tileY, present, holes, gh.zScale);
        } else if (e.type == W3D_ENTRY_COLLISION) {
            if (w3d_integrity::collision(p, e.size, e.id) != w3d_integrity::Error::None) return fail("collision layout / index out of bounds");
            if (!byKey.count({W3D_ENTRY_TERRAIN, e.id})) return fail("collision without terrain tile");
            W3dCollHeader c; hdr(p, e.size, c);
            const W3dCollTri* ct = reinterpret_cast<const W3dCollTri*>(p + c.offTris);
            uint32_t walls = 0, fromM2 = 0;
            for (uint32_t k = 0; k < c.triCount; ++k) {
                walls += (ct[k].flags & W3D_COLL_WALL) != 0;
                fromM2 += (ct[k].flags & W3D_COLL_M2) != 0;
            }
            const W3dCollMetaCounts mc = w3d_coll_meta_counts(p);
            std::printf("  floors+walls %u_%u: %u triangles (%u walls, %u floor-only, %u from doodads), grid %u, %u cell refs, "
                        "source metadata on %u (%u collision-only, %u BSP, %u interior)\n", c.tileX,
                        c.tileY, c.triCount, walls, mc.floorOnly, fromM2, c.gridN, c.indexCount,
                        mc.withMeta, mc.collisionOnly, mc.bsp, mc.interior);
        } else if (e.type == W3D_ENTRY_CREATURE) {
            if (e.size < sizeof(W3dCreatureHeader) || !w3d_creature_valid(p, e.size)) return fail("creature range");
            W3dCreatureHeader c; hdr(p, e.size, c);
            if ((c.offSubmeshes | c.offPalettes | c.offTex) & 3 || (c.offIndices & 1)) return fail("creature range");
            auto in = [&](uint64_t off, uint64_t n) { return !(off & 3) && off + n <= e.size; };
            if (!in(c.offVertices, c.vertexCount * (uint64_t)sizeof(W3dSkinVertex)) ||
                !in(c.offBones, c.boneCount * (uint64_t)sizeof(W3dBone)) || !in(c.offSeqs, c.seqCount * (uint64_t)sizeof(W3dAnimSeq)) ||
                (c.offKeys & 1) || uint64_t(c.offKeys) + c.keyCount * 2ull > e.size)
                return fail("creature range");
            const uint16_t* idx = reinterpret_cast<const uint16_t*>(p + c.offIndices);
            for (uint32_t k = 0; k < c.indexCount; ++k) if (idx[k] >= c.vertexCount) return fail("creature index");
            if (c.offTex >= sizeof(W3dCreatureHeader) && c.lodCount) {   // stage 6.12
                if (!w3d_creature_lods(p, e.size)) return fail("creature LOD table");
                ++lodCreatures;
            }
            const W3dSkinSubmesh* sm = reinterpret_cast<const W3dSkinSubmesh*>(p + c.offSubmeshes);
            const W3dBonePalette* pal = reinterpret_cast<const W3dBonePalette*>(p + c.offPalettes);
            const W3dSkinVertex* vx = reinterpret_cast<const W3dSkinVertex*>(p + c.offVertices);
            for (uint32_t k = 0; k < c.submeshCount; ++k) {
                if ((uint64_t)sm[k].firstIndex + sm[k].indexCount > c.indexCount) return fail("creature submesh range");
                if (sm[k].palette >= c.paletteCount) return fail("creature palette index");
                if (sm[k].texSlot != W3D_NO_TEXTURE && sm[k].texSlot >= c.texCount) return fail("creature tex slot");
                const W3dBonePalette& pp = pal[sm[k].palette];
                if (pp.count == 0 || pp.count > W3D_PALETTE_BONES) return fail("palette size");
                for (uint32_t q = sm[k].firstIndex; q < sm[k].firstIndex + sm[k].indexCount; ++q) {
                    const W3dSkinVertex& v = vx[idx[q]];
                    for (int j = 0; j < 2; ++j)
                        if (v.bone[j] % 3 || v.bone[j] / 3 >= pp.count) return fail("vertex bone outside its palette");
                    if (v.weight[0] + v.weight[1] != 255) return fail("weights don't sum to 255");
                }
                for (int j = 0; j < pp.count; ++j) if (pp.bones[j] >= c.boneCount) return fail("palette bone index");
            }
            if (c.farPalette) {   // 7.0: every LOD-2 range lies in the far palette
                if (c.farPalette > c.paletteCount || !c.lodCount) return fail("creature far palette");
                const W3dBonePalette& fp = pal[c.farPalette - 1];
                const W3dSubLod* lv = w3d_creature_lods(p, e.size);
                if (!lv) return fail("creature far palette without LODs");
                for (uint32_t k = 0; k < c.submeshCount; ++k)
                    for (uint32_t q = lv[k].firstIndex[W3D_MODEL_LODS - 1]; q < lv[k].firstIndex[W3D_MODEL_LODS - 1] + lv[k].indexCount[W3D_MODEL_LODS - 1]; ++q) {
                        const W3dSkinVertex& v = vx[idx[q]];
                        for (int j = 0; j < 2; ++j)
                            if (v.bone[j] % 3 || v.bone[j] / 3 >= fp.count) return fail("far vertex bone outside the far palette");
                        if (v.weight[0] + v.weight[1] != 255) return fail("far weights don't sum to 255");
                    }
                ++farCreatures;
            }
            const W3dBone* bo = reinterpret_cast<const W3dBone*>(p + c.offBones);
            for (uint32_t k = 0; k < c.boneCount; ++k) if (bo[k].parent >= (int)k) return fail("bone parent order");
            const W3dAnimSeq* sq = reinterpret_cast<const W3dAnimSeq*>(p + c.offSeqs);
            for (uint32_t k = 0; k < c.seqCount; ++k) {
                if (!in(sq[k].offChannels, c.boneCount * 12ull) || sq[k].frames == 0) return fail("sequence range");
                const uint32_t* ch = reinterpret_cast<const uint32_t*>(p + sq[k].offChannels);
                for (uint32_t q = 0; q < c.boneCount * 3; ++q) {
                    if (ch[q] == W3D_CHAN_NONE) continue;
                    uint64_t n = (ch[q] & W3D_CHAN_ANIM) ? sq[k].frames : 1, comps = q % 3 == 0 ? 4 : 3;
                    if ((ch[q] & ~W3D_CHAN_ANIM) + n * comps > c.keyCount) return fail("channel keys out of range");
                }
            }
            const W3dCreatureTex* ct = reinterpret_cast<const W3dCreatureTex*>(p + c.offTex);
            for (uint32_t k = 0; k < c.texCount; ++k) if (ct[k].kind == W3D_CTEX_FIXED && !texOk(ct[k].texId)) ++missingTex;
            if (c.attachCount) {
                if (!in(c.offAttach, (uint64_t)c.attachCount * sizeof(W3dAttach))) return fail("attachment range");
                const W3dAttach* at = reinterpret_cast<const W3dAttach*>(p + c.offAttach);
                for (uint32_t k = 0; k < c.attachCount; ++k) if (at[k].bone < 0 || (uint32_t)at[k].bone >= c.boneCount) return fail("attachment bone");
            }
        } else if (e.type == W3D_ENTRY_DISPLAY) {
            if (e.size < sizeof(W3dDisplay)) return fail("display size");
            W3dDisplay d; hdr(p, e.size, d);
            if (!byKey.count({W3D_ENTRY_CREATURE, d.modelId})) return fail("display without model");
            for (uint32_t t : d.tex) if (t && !texOk(t)) ++missingTex;
            if (d.geosetCount > W3D_DISPLAY_GEOSETS) return fail("display geosets");
        } else if (e.type == W3D_ENTRY_CHARACTER) {
            if (e.size < sizeof(W3dCharHeader)) return fail("character size");
            W3dCharHeader c; hdr(p, e.size, c);
            if ((c.offSections & 3) || (c.offStyles & 3) ||
                c.offSections + (uint64_t)c.sectionCount * sizeof(W3dCharSection) > e.size ||
                c.offStyles + (uint64_t)c.styleCount * sizeof(W3dCharStyle) > e.size) return fail("character range");
            if (!byKey.count({W3D_ENTRY_CREATURE, c.modelId})) return fail("character without model");
            const W3dCharSection* cs = reinterpret_cast<const W3dCharSection*>(p + c.offSections);
            for (uint32_t k = 0; k < c.sectionCount; ++k) {
                if (cs[k].kind == W3D_CSEC_HAIR) { if (cs[k].img[0] && !texOk(cs[k].img[0])) ++missingTex; continue; }
                for (uint32_t im : cs[k].img)
                    if (im && !byKey.count({W3D_ENTRY_CHARIMG, im})) return fail("character layer not packed");
            }
            std::printf("  player race %u sex %u: %u CharSections rows, %u styles, scale %.2f\n", c.race, c.sex,
                        c.sectionCount, c.styleCount, c.scale);
        } else if (e.type == W3D_ENTRY_CHARIMG) {
            if (e.size < sizeof(W3dCharImage)) return fail("character layer size");
            W3dCharImage c; hdr(p, e.size, c);
            if (sizeof c + (uint64_t)c.w * c.h * 2 > e.size) return fail("character layer size");
            if (c.x + c.w > W3D_CHAR_ATLAS || c.y + c.h > W3D_CHAR_ATLAS) return fail("character layer outside the atlas");
        } else if (e.type == W3D_ENTRY_ITEM) {
            if (!w3d_item_valid(p, e.size)) return fail("item size");
            W3dItemDisplay d; hdr(p, e.size, d);
            for (int sx = 0; sx < 2; ++sx) {
                for (uint32_t im : d.img[sx])
                    if (im && !byKey.count({W3D_ENTRY_CHARIMG, im})) return fail("item layer not packed");
                if (d.cape[sx] && !texOk(d.cape[sx])) ++missingTex;
                if (d.model[sx] && !byKey.count({W3D_ENTRY_MODEL, d.model[sx]})) return fail("item model not packed");
            }
            for (uint32_t m : d.helm)
                if (m && !byKey.count({W3D_ENTRY_MODEL, m})) return fail("item helmet model not packed");
        } else if (e.type == W3D_ENTRY_GLUE) {
            if (e.size < sizeof(W3dGlueScene)) return fail("glue scene size");
            W3dGlueScene g; hdr(p, e.size, g);
            if (g.modelId && !byKey.count({W3D_ENTRY_MODEL, g.modelId})) return fail("glue scene model not packed");
            std::printf("  glue scene %u: model %08x, camera %s, stand %s, radius %.1f\n", e.id, g.modelId,
                        (g.flags & W3D_GLUE_HAS_CAMERA) ? "yes" : "no", (g.flags & W3D_GLUE_HAS_STAND) ? "yes" : "no", g.radius);
        } else if (e.type == W3D_ENTRY_LOCAL_LIGHT) {
            if (e.id != 0 || !w3d_local_lights_valid(p, e.size)) return fail("local light catalog");
            W3dLocalLightHeader lh; hdr(p, e.size, lh);
            size_t off = sizeof lh + size_t(lh.lightCount) * sizeof(W3dLocalLight);
            for (uint32_t j = 0; j < lh.groupCount; ++j) {
                W3dLocalLightGroup g; std::memcpy(&g, p + off + j * sizeof g, sizeof g);
                auto it = byKey.find({W3D_ENTRY_PLACEMENT, g.tileId});
                // The placement blob must be read from the file that holds it; a
                // companion's offsets mean nothing in this pack.
                if (it == byKey.end() || !it->second.local || it->second.e->size < sizeof(W3dPlacementHeader))
                    return fail("light group tile");
                W3dPlacementHeader ph;
                if (!w3dSeek64(f, it->second.e->offset) || std::fread(&ph, sizeof ph, 1, f) != 1)
                    return fail("light group tile");
                if (sizeof ph + (uint64_t)ph.count * sizeof(W3dPlacement) > it->second.e->size ||
                    g.placementIndex >= ph.count) return fail("light group placement");
            }
            off += size_t(lh.groupCount) * sizeof(W3dLocalLightGroup);
            for (uint32_t j = 0; j < lh.tileRefCount; ++j) {
                W3dLocalLightTileRef r; std::memcpy(&r, p + off + j * sizeof r, sizeof r);
                if (!byKey.count({W3D_ENTRY_PLACEMENT, r.tileId})) return fail("light reference tile");
            }
        } else if (e.type == W3D_ENTRY_PLACEMENT) {
            if (e.size < sizeof(W3dPlacementHeader)) return fail("placement header");
            W3dPlacementHeader ph; hdr(p, e.size, ph);
            if (ph.pad[0] == W3D_PL_LIGHT_TAG && !w3d_placement_lights(p, e.size, nullptr)) return fail("placement lighting range");
            if (sizeof ph + (uint64_t)ph.count * sizeof(W3dPlacement) > e.size) return fail("placement range");
            const W3dPlacement* pl = reinterpret_cast<const W3dPlacement*>(p + sizeof ph);
            size_t missingModels = 0;
            for (uint32_t k = 0; k < ph.count; ++k) if (!byKey.count({W3D_ENTRY_MODEL, pl[k].modelId})) ++missingModels;
            totalPlacements += ph.count;
            if (missingModels) return fail("placement references missing model");
        }
    }
    std::printf("  placements: %zu\n", totalPlacements);
    std::printf("  moving textures (6.41): %zu models\n", uvModels);
    std::printf("  WMO portals (6.42): %zu groups hold %zu portals (%zu lead to a group that is not in the pack)\n", portalModels, portalCount, portalLost);
    std::printf("  LODs (6.12): %zu models, %zu creature models with lighter versions, %zu with a far skeleton (7.0)\n", lodModels, lodCreatures, farCreatures);
    if (fxModels) std::printf("  effects: %zu models, %zu particle emitters, %zu glow sprites, %zu with bone animation\n", fxModels, fxEmitters, fxGlows, fxAnimated);
    std::printf("  texture GPU memory: %.1f KB (", texGpu / 1024.0);
    for (auto& [fmt, n] : fmtCount) std::printf(" %s:%zu", fmtName(fmt), n);
    std::printf(" )\n");
    if (missingTex) return fail("texture id referenced but not packed");
    std::printf("OK\n");
    return 0;
}

}  // namespace w3d
