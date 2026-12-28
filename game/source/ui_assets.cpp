#include "ui_assets.hpp"

#include <stdio.h>
#include <string.h>

#include <algorithm>

#include "ui_font_builtin.h"
#include "w3d_format.h"   // PINF game-version tag (W3dPackInfo, w3d_tag_matches_version)
#include "w3d_pack_reader.hpp"   // w3dSeek64 / w3dFileSize64 (pack offsets past 2 GiB)

namespace ui {

namespace {
Assets g_assets;

void setErr(char* err, size_t n, const char* msg) {
    if (err && n) snprintf(err, n, "%s", msg);
}

// The pack's PINF game-version tag matches the running version? No PINF = legacy = classic.
// Exactly one PINF, id 0: a second one (first-wins before) is a corrupt or hand-edited
// pack, and which tag to believe would be a guess.
bool packVersionOk(FILE* f, const std::vector<W3dEntry>& idx, uint32_t expected) {
    bool seen = false;
    uint32_t tag = W3D_GAME_LEGACY;
    for (const W3dEntry& e : idx) {
        if (e.type != W3D_ENTRY_PACKINFO) continue;
        W3dPackInfo info{};
        if (seen || e.id != 0 || e.size < sizeof info || !w3dSeek64(f, e.offset) ||
            fread(&info, sizeof info, 1, f) != 1)
            return false;   // a PINF that cannot be read is not a pack to trust
        seen = true;
        tag = info.reserved[1];
    }
    return w3d_tag_matches_version(tag, expected) != 0;
}

// The pack header and index, validated before the count allocates anything: the index
// must fit in the file, every entry must lie before it, and no (type, id) may repeat
// (the writer refuses duplicates; first/last-wins would pick a blob by accident).
bool readUiIndex(FILE* f, std::vector<W3dEntry>& idx) {
    W3dPackHeader ph{};
    if (fread(&ph, sizeof ph, 1, f) != 1 || ph.magic != W3DP_MAGIC || ph.entryCount >= 100000)
        return false;
    uint64_t length = 0;
    if (!w3dFileSize64(f, length)) return false;
    if (ph.indexOffset < sizeof(W3dPackHeader) ||
        uint64_t(ph.indexOffset) + uint64_t(ph.entryCount) * sizeof(W3dEntry) > length)
        return false;
    idx.resize(ph.entryCount);
    if (!w3dSeek64(f, ph.indexOffset) ||
        fread(idx.data(), sizeof(W3dEntry), idx.size(), f) != idx.size())
        return false;
    std::vector<uint64_t> keys;
    keys.reserve(idx.size());
    for (const W3dEntry& e : idx) {
        if (e.offset < sizeof(W3dPackHeader) || uint64_t(e.offset) + e.size > ph.indexOffset)
            return false;
        keys.push_back((uint64_t(e.type) << 32) | e.id);
    }
    std::sort(keys.begin(), keys.end());
    for (size_t i = 1; i < keys.size(); ++i)
        if (keys[i] == keys[i - 1]) return false;
    return true;
}

template <class T>
bool copyTable(const std::vector<uint8_t>& b, uint32_t off, uint32_t count, std::vector<T>& out) {
    out.clear();
    if (!count) return true;
    if ((uint64_t)off + (uint64_t)count * sizeof(T) > b.size()) return false;
    out.resize(count);
    memcpy(out.data(), b.data() + off, (size_t)count * sizeof(T));
    return true;
}
}  // namespace

Assets& assets() { return g_assets; }

uint32_t nextCodepoint(const std::string& s, size_t& i) {
    const unsigned char c = (unsigned char)s[i++];
    if (c < 0x80) return c;
    int extra = (c & 0xE0) == 0xC0 ? 1 : (c & 0xF0) == 0xE0 ? 2 : (c & 0xF8) == 0xF0 ? 3 : -1;
    if (extra < 0) return 0xFFFD;
    uint32_t cp = c & (0x3F >> extra);
    for (int k = 0; k < extra; ++k) {
        if (i >= s.size() || ((unsigned char)s[i] & 0xC0) != 0x80) return 0xFFFD;
        cp = (cp << 6) | ((unsigned char)s[i++] & 0x3F);
    }
    return cp;
}

bool Assets::texIsHdFont(uint16_t id) const {
    for (const FontView& f : fonts_)
        if (f.tex == id && f.scale > 1) return true;
    return false;
}

const W3dUiGlyph* FontView::find(uint32_t cp) const {
    const W3dUiGlyph* b = glyphs;
    const W3dUiGlyph* e = glyphs + count;
    const W3dUiGlyph* it = std::lower_bound(b, e, cp, [](const W3dUiGlyph& g, uint32_t c) { return g.cp < c; });
    return it != e && it->cp == cp ? it : nullptr;
}

bool MapView::toUv(float x, float y, float* u, float* v) const {
    if (!m || m->left == m->right || m->top == m->bottom) return false;
    *u = (m->left - y) / (m->left - m->right);
    *v = (m->top - x) / (m->top - m->bottom);
    return *u >= 0 && *u <= 1 && *v >= 0 && *v <= 1;
}

const FontView& Assets::builtinFont(Font f) const {
    static FontView v[3];
    static bool made = false;
    if (!made) {
        for (int i = 0; i < 3; ++i) {
            const W3dUiFont& bf = kUiFontBuiltin[i];
            v[i].tex = kTexBuiltinFont;
            v[i].pixelSize = bf.pixelSize;
            v[i].lineHeight = bf.lineHeight;
            v[i].ascent = bf.ascent;
            v[i].glyphs = kUiGlyphBuiltin + bf.firstGlyph;
            v[i].count = bf.glyphCount;
        }
        made = true;
    }
    return v[(int)f % 3];
}

void Assets::builtinFonts() {
    for (int i = 0; i < 3; ++i) {
        const W3dUiFont& f = kUiFontBuiltin[i];
        FontView& v = fonts_[i];
        v.tex = kTexBuiltinFont;
        v.scale = 1;
        v.pixelSize = f.pixelSize;
        v.lineHeight = f.lineHeight;
        v.ascent = f.ascent;
        v.glyphs = kUiGlyphBuiltin + f.firstGlyph;
        v.count = f.glyphCount;
    }
}

bool Assets::openMaps(const char* path, uint32_t expectedGameVersion) {
    if (!loaded_) return false;
    FILE* f = fopen(path, "rb");
    if (!f) return false;
    std::vector<W3dEntry> idx;
    bool ok = readUiIndex(f, idx);
    if (ok && !packVersionOk(f, idx, expectedGameVersion)) ok = false;   // other version's maps
    const W3dEntry* dirE = nullptr;
    if (ok)
        for (const W3dEntry& e : idx)
            if (e.type == W3D_ENTRY_UI_DIR && e.id == 0) dirE = &e;
    std::vector<uint8_t> d;
    if (ok && dirE && dirE->size >= sizeof(W3dUiDir) && dirE->size < (8u << 20)) {
        d.resize(dirE->size);
        ok = w3dSeek64(f, dirE->offset) && fread(d.data(), 1, d.size(), f) == d.size();
    } else {
        ok = false;
    }
    fclose(f);
    if (!ok) return false;
    W3dUiDir h{};
    memcpy(&h, d.data(), sizeof h);
    if (h.magic != W3DU_MAGIC || h.version != W3DU_VERSION) return false;
    std::vector<W3dUiTex> tex;
    std::vector<W3dUiMap> maps;
    std::vector<W3dUiLoading> loading;
    ok = copyTable(d, h.offTex, h.texCount, tex) && copyTable(d, h.offMaps, h.mapCount, maps) &&
         (h.loadCount == 0 || copyTable(d, h.offLoading, h.loadCount, loading)) && (uint64_t)h.offStrings + h.strSize <= d.size();
    if (!ok || maps.empty()) return false;
    const uint16_t base = (uint16_t)tex_.size();
    const uint32_t strBase = (uint32_t)strings_.size();
    for (const W3dUiTex& t : tex) tex_.push_back(t);
    texLoc_.resize(tex_.size());
    for (const W3dEntry& e : idx)
        if (e.type == W3D_ENTRY_UI_TEX && e.id < tex.size()) texLoc_[base + e.id] = {e.offset, e.size, 1};
    strings_.append((const char*)d.data() + h.offStrings, h.strSize);
    for (W3dUiMap& m : maps) { m.tex = (uint16_t)(m.tex + base); m.nameOff += strBase; }
    for (W3dUiLoading& l : loading) l.tex = (uint16_t)(l.tex + base);
    maps_ = maps;
    if (!loading.empty()) loading_ = loading;
    mapsPath_ = path;
    return true;
}

void Assets::close() {
    loaded_ = false;
    path_.clear();
    mapsPath_.clear();
    dir_.clear();
    tex_.clear();
    texLoc_.clear();
    sprites_.clear();
    icons_.clear();
    maps_.clear();
    loading_.clear();
    glyphs_.clear();
    strings_.clear();
    hdr_ = W3dUiDir{};
    builtinFonts();
}

bool Assets::open(const char* path, char* err, size_t errLen, uint32_t expectedGameVersion) {
    close();
    FILE* f = fopen(path, "rb");
    if (!f) { setErr(err, errLen, "no ui.w3dp (stub skin)"); return false; }
    std::vector<W3dEntry> idx;
    bool ok = readUiIndex(f, idx);
    if (ok && !packVersionOk(f, idx, expectedGameVersion)) {
        setErr(err, errLen, "ui.w3dp: converted from the other game version (stub skin)");
        fclose(f);
        return false;
    }
    const W3dEntry* dirE = nullptr;
    if (ok)
        for (const W3dEntry& e : idx)
            if (e.type == W3D_ENTRY_UI_DIR && e.id == 0) dirE = &e;
    if (ok && dirE && dirE->size >= sizeof(W3dUiDir) && dirE->size < (8u << 20)) {
        dir_.resize(dirE->size);
        ok = w3dSeek64(f, dirE->offset) && fread(dir_.data(), 1, dir_.size(), f) == dir_.size();
    } else {
        ok = false;
    }
    fclose(f);
    if (!ok) { setErr(err, errLen, "ui.w3dp: not an interface pack"); dir_.clear(); return false; }
    memcpy(&hdr_, dir_.data(), sizeof hdr_);
    if (hdr_.magic != W3DU_MAGIC || hdr_.version != W3DU_VERSION) {
        setErr(err, errLen, "ui.w3dp: wrong version (convert it again)");
        dir_.clear();
        return false;
    }
    std::vector<W3dUiFont> fonts;
    ok = copyTable(dir_, hdr_.offTex, hdr_.texCount, tex_) && copyTable(dir_, hdr_.offFonts, hdr_.fontCount, fonts) &&
         copyTable(dir_, hdr_.offGlyphs, hdr_.glyphCount, glyphs_) && copyTable(dir_, hdr_.offSprites, hdr_.spriteCount, sprites_) &&
         copyTable(dir_, hdr_.offIcons, hdr_.iconCount, icons_) && copyTable(dir_, hdr_.offMaps, hdr_.mapCount, maps_) &&
         (hdr_.loadCount == 0 || copyTable(dir_, hdr_.offLoading, hdr_.loadCount, loading_)) &&
         (uint64_t)hdr_.offStrings + hdr_.strSize <= dir_.size();
    if (!ok) { setErr(err, errLen, "ui.w3dp: broken tables"); close(); return false; }
    strings_.assign((const char*)dir_.data() + hdr_.offStrings, hdr_.strSize);
    texLoc_.assign(tex_.size(), TexLoc());
    for (const W3dEntry& e : idx)
        if (e.type == W3D_ENTRY_UI_TEX && e.id < texLoc_.size()) texLoc_[e.id] = {e.offset, e.size};
    // fonts: a size class the pack has replaces the built-in one
    for (uint32_t i = 0; i < fonts.size() && i < 3; ++i) {
        const W3dUiFont& uf = fonts[i];
        if (!uf.glyphCount || (uint64_t)uf.firstGlyph + uf.glyphCount > glyphs_.size() || uf.tex >= tex_.size()) continue;
        FontView& v = fonts_[i];
        v.tex = (uint16_t)(kTexPack0 + uf.tex);
        v.pixelSize = uf.pixelSize;
        v.lineHeight = uf.lineHeight;
        v.ascent = uf.ascent;
        v.scale = W3D_UIFONT_SCALE(uf);
        v.glyphs = glyphs_.data() + uf.firstGlyph;
        v.count = uf.glyphCount;
    }
    std::sort(sprites_.begin(), sprites_.end(), [](const W3dUiSprite& a, const W3dUiSprite& b) { return a.key < b.key; });
    std::sort(icons_.begin(), icons_.end(), [](const W3dUiIcon& a, const W3dUiIcon& b) { return a.key < b.key; });
    dir_.clear();
    dir_.shrink_to_fit();
    path_ = path;
    loaded_ = true;
    setErr(err, errLen, "");
    return true;
}

Image Assets::sprite(const char* name) const {
    const uint32_t key = w3dUiHash(name);
    auto it = std::lower_bound(sprites_.begin(), sprites_.end(), key, [](const W3dUiSprite& s, uint32_t k) { return s.key < k; });
    Image im;
    if (it == sprites_.end() || it->key != key || it->tex >= tex_.size()) return im;
    im.tex = (uint16_t)(kTexPack0 + it->tex);
    im.x = it->x; im.y = it->y; im.w = it->w; im.h = it->h;
    im.l = it->l; im.t = it->t; im.r = it->r; im.b = it->b;
    return im;
}

Image Assets::icon(uint32_t key) const {
    auto it = std::lower_bound(icons_.begin(), icons_.end(), key, [](const W3dUiIcon& s, uint32_t k) { return s.key < k; });
    Image im;
    if (it == icons_.end() || it->key != key || it->page >= tex_.size() || !hdr_.iconsPerRow) return im;
    const int cell = hdr_.iconCell, border = (hdr_.iconCell - hdr_.iconSize) / 2;
    im.tex = (uint16_t)(kTexPack0 + it->page);
    im.x = (uint16_t)((it->cell % hdr_.iconsPerRow) * cell + border);
    im.y = (uint16_t)((it->cell / hdr_.iconsPerRow) * cell + border);
    im.w = im.h = hdr_.iconSize;
    return im;
}

MapView Assets::view(const W3dUiMap& m) const {
    MapView v;
    v.m = &m;
    if (m.tex < tex_.size()) {
        v.image.tex = (uint16_t)(kTexPack0 + m.tex);
        v.image.w = m.w;
        v.image.h = m.h;
    }
    if (m.nameOff < strings_.size()) v.name = strings_.c_str() + m.nameOff;
    return v;
}

MapView Assets::zoneAt(uint32_t mapId, float x, float y, uint32_t zone) const {
    const int i = w3dUiPickZoneMap(maps_.data(), maps_.size(), mapId, zone, x, y);
    return i >= 0 ? view(maps_[(size_t)i]) : continent(mapId);
}

Image Assets::loadingScreen(uint32_t mapId) const {
    Image im;
    for (const W3dUiLoading& l : loading_)
        if (l.mapId == mapId && l.tex < tex_.size()) {
            im.tex = (uint16_t)(kTexPack0 + l.tex);
            im.w = l.w;
            im.h = l.h;
            return im;
        }
    return im;
}

MapView Assets::zoneByArea(uint32_t areaId) const {
    if (!areaId) return MapView();
    for (const W3dUiMap& m : maps_)
        if (m.areaId == areaId && m.mapId != 0xFFFFFFFFu) return view(m);
    return MapView();
}

MapView Assets::world() const {
    for (const W3dUiMap& m : maps_)
        if (m.mapId == 0xFFFFFFFFu) return view(m);
    return MapView();
}

MapView Assets::continent(uint32_t mapId) const {
    for (const W3dUiMap& m : maps_)
        if (m.mapId == mapId && !m.areaId) return view(m);
    return MapView();
}

bool Assets::texInfo(uint16_t id, int* w, int* h, uint8_t* format, uint8_t* kind) const {
    if (id == kTexBuiltinFont) {
        *w = UI_FONT_BUILTIN_W; *h = UI_FONT_BUILTIN_H; *format = W3D_TEX_A8; *kind = W3D_UITEX_FONT;
        return true;
    }
    if (id < kTexPack0 || id - kTexPack0 >= (int)tex_.size()) return false;
    const W3dUiTex& t = tex_[id - kTexPack0];
    *w = t.w; *h = t.h; *format = t.format; *kind = t.kind;
    return true;
}

bool Assets::readTexture(uint16_t id, std::vector<uint8_t>& blob) const {
    IoBuffer b;
    const bool ok = readTexture(id, b);
    blob.assign(b.data(), b.data() + b.size());
    return ok;
}

bool Assets::readTexture(uint16_t id, IoBuffer& blob, bool* noMemory) const {
    if (noMemory) *noMemory = false;
    if (!loaded_ || id < kTexPack0 || id - kTexPack0 >= (int)texLoc_.size()) return false;
    const TexLoc& l = texLoc_[id - kTexPack0];
    if (!l.size || l.size > (4u << 20)) return false;
    FILE* f = fopen((l.file ? mapsPath_ : path_).c_str(), "rb");
    if (!f) return false;
    if (!blob.allocate(l.size)) {
        fclose(f);
        if (noMemory) *noMemory = true;
        return false;
    }
    bool ok = w3dSeek64(f, l.offset) && fread(blob.data(), 1, blob.size(), f) == blob.size();
    fclose(f);
    if (ok && blob.size() >= W3D_TEX_DATA_OFFSET) {
        W3dTexHeader th;
        memcpy(&th, blob.data(), sizeof th);
        ok = th.width == tex_[id - kTexPack0].w && th.height == tex_[id - kTexPack0].h && W3D_TEX_DATA_OFFSET + th.dataSize <= blob.size();
    }
    return ok;
}

void Assets::builtinFontA8(std::vector<uint8_t>& out, int* w, int* h) {
    *w = UI_FONT_BUILTIN_W;
    *h = UI_FONT_BUILTIN_H;
    out.resize((size_t)UI_FONT_BUILTIN_W * UI_FONT_BUILTIN_H);
    for (size_t p = 0; p < out.size(); ++p) {
        uint8_t a = (p & 1) ? (kUiFontBuiltinA4[p >> 1] >> 4) : (kUiFontBuiltinA4[p >> 1] & 15);
        out[p] = (uint8_t)(a * 17);
    }
}

namespace {
struct Init { Init() { g_assets.close(); } } g_init;   // built-in fonts before anything draws text
}

}  // namespace ui
