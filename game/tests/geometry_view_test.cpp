#include <chrono>
// Exercise the actual GL compatibility view manager against a recording GL
// backend: no GPU or proprietary game data needed.
#include "../../platform/src/c3d_gl.cpp"
#include <cassert>
#include <array>
#include <cstdio>

namespace {
GLuint nextBuffer = 1, bound[2]{};
std::map<GLuint, std::vector<uint8_t>> gpu;
unsigned uploads = 0, partials = 0;
int slot(GLenum t) { return t == GL_ARRAY_BUFFER ? 0 : 1; }
}
extern "C" {
void glGenBuffers(GLsizei n, GLuint* ids) { while (n--) *ids++ = nextBuffer++; }
void glBindBuffer(GLenum t, GLuint id) { bound[slot(t)] = id; }
void glBufferData(GLenum t, GLsizeiptr n, const void* p, GLenum) {
    const auto* bytes = static_cast<const uint8_t*>(p);
    gpu[bound[slot(t)]].assign(bytes, bytes + n);
    ++uploads;
}
void glBufferSubData(GLenum t, GLintptr offset, GLsizeiptr n, const void* p) {
    auto& buf = gpu.at(bound[slot(t)]);
    assert(offset >= 0 && size_t(offset + n) <= buf.size());
    memcpy(buf.data() + offset, p, n);
    ++partials;
}
}
namespace {
struct Pointer { int n; GLenum type; int stride; uintptr_t offset; } pointers[16]{};
unsigned pointerCalls = 0;
}
extern "C" void glVertexAttribPointer(GLuint reg, GLint n, GLenum type, GLboolean, GLsizei stride, const void* p) {
    pointers[reg] = {n, type, stride, (uintptr_t)p};
    ++pointerCalls;
}

static void checkLayout() {
    C3D_AttrInfo ai{};
    ai.flags[0] = (GPU_BYTE | (2u << 2)) | ((GPU_FLOAT | (1u << 2)) << 4);
    ai.permutation = 0x31;
    C3D_BufCfg bc{};
    bc.flags[0] = 0x1c0; // byte3, four bytes of padding, float2
    bc.flags[1] = (3u << 28) | (16u << 16);
    assert(bindLayout(ai, bc, 9, 16) == 10);
    assert(pointerCalls == 2 && pointers[1].n == 3 && pointers[1].type == GL_BYTE);
    assert(pointers[3].offset == 8 && pointers[3].type == GL_FLOAT && pointers[3].n == 2);
    for (int i = 0; i < 10000; ++i) assert(bindLayout(ai, bc, 9, 16) == 10);
    assert(pointerCalls == 2);
    bindLayout(ai, bc, 10, 16);
    assert(pointerCalls == 4);
    forgetAttribPtrs();
    bindLayout(ai, bc, 10, 16);
    assert(pointerCalls == 6);
    unsigned char client[32]{};
    bc.ptr = client;
    bindLayout(ai, bc, 0, 16);
    assert(pointers[3].offset == (uintptr_t)(client + 8));
    bc.ptr = client + 4;
    bindLayout(ai, bc, 0, 16);
    assert(pointers[3].offset == (uintptr_t)(client + 12));
    bindLayout(ai, bc, 10, 16);
    assert(pointerCalls == 12 && pointers[3].offset == 8);
    ai.permutation = 0x42;
    assert(bindLayout(ai, bc, 10, 16) == 20 && pointers[4].offset == 8);
    bc.flags[0] = 0x10;
    bc.flags[1] = (2u << 28) | (12u << 16);
    bindLayout(ai, bc, 10, 12);
    assert(pointers[4].offset == 4 && pointers[4].stride == 12);
    ai.flags[0] = GPU_SHORT;
    bindLayout(ai, bc, 10, 12);
    assert(pointers[2].type == GL_SHORT && pointers[2].n == 1);
    forgetAttribPtrs();
}

// The game's state reaches the drawing side in a draw's record: records one as the game does, and takes it over as the
// drawing thread does (nothing is drawn).
static void handOver() {
    writeDraw(GPU_TRIANGLES, 0, 3, 0, nullptr);
    g_ring.commit(g_open);
    CommandHead* c = g_ring.next();
    assert(c && c->op == kOpDraw);
    takeState(*reinterpret_cast<const DrawCmd*>(c));
    g_ring.finish(c);
    assert(!g_ring.next());
}

static float captured[3][4*C3D_FVUNIF_COUNT];
static unsigned writes;
extern "C" void glUniform4fv(GLint loc, GLsizei n, const GLfloat* data) {
    assert(loc >= 0 && loc < 3 && n <= C3D_FVUNIF_COUNT);
    memcpy(captured[loc], data, n * 4 * sizeof(float));
    ++writes;
}

static void checkUniforms() {
    Program programs[3]{};
    unsigned seed = 1695;
    auto rnd = [&]() { seed = seed * 1664525u + 1013904223u; return seed >> 8; };
    for (int i = 0; i < 3; ++i) {
        programs[i].numRegs = i == 0 ? 96 : i == 1 ? 12 : 52;
        programs[i].uC = i;
    }
    for (int draw = 0; draw < 20000; ++draw) {
        auto& p = programs[(draw / 13) % 3];
        const unsigned before = writes;
        if (draw % 4) {
            const int start = rnd() % 96;
            const int count = std::min(96-start, draw % 11 ? 1 : 72);
            auto* dest = C3D_FVUnifWritePtr(GPU_VERTEX_SHADER, start, count);
            for (int k = 0; k < count; ++k)
                for (int c = 0; c < 4; ++c) dest[k].c[c] = float(rnd());
        }
        if (draw % 7 == 0) C3D_FVUnifSet(GPU_VERTEX_SHADER, 0, 1, 2, 3, float(draw));
        const bool changed = !p.cValid || memcmp(p.lastC, C3D_FVUnif[GPU_VERTEX_SHADER], sizeof(C3D_FVec)*p.numRegs);
        handOver();
        submitVertexConstants(p);
        assert(writes == before + unsigned(changed));
        for (int i = 0; i < p.numRegs; ++i)
            for (int j = 0; j < 4; ++j)
                assert(captured[p.uC][4*i+j] == C3D_FVUnif[GPU_VERTEX_SHADER][i].c[3-j]);
    }
    packedOwner = nullptr;
    puts("20000 uniform submissions matched full register reference");
}

static void checkStageCache() {
    StageCache cache;
    for (int i=0; i<6; ++i) {
        auto* env = C3D_GetTexEnv(i);
        env->srcRgb ^= 1;
        handOver();
        assert(cache.refresh());
        TevKey reference;
        fillTevKey(reference);
        assert(!memcmp(&reference, &cache.key, sizeof reference));
        assert(!cache.refresh());
        env->color ^= 1;
        handOver();
        cache.refresh();
        assert(!memcmp(&reference, &cache.key, sizeof reference));
        env->srcRgb ^= 1;
        env->color ^= 1;
    }
    handOver();
    cache.refresh();
    C3D_AlphaTest(true, GPU_GREATER, 0);
    handOver();
    assert(cache.refresh() && cache.key.alphaFunc == GPU_GREATER);
    C3D_AlphaTest(false, GPU_GREATER, 0);
    handOver();
    assert(cache.refresh() && cache.key.alphaFunc == GPU_ALWAYS);
    auto* info = C3D_GetBufInfo();
    BufInfo_Init(info);
    for (int i=0; i<12; ++i) assert(BufInfo_Add(info, &cache, 16, 2, 123) == i);
    BufInfo_Init(info);
    assert(BufInfo_Add(info, info, 8, 1, 0) == 0);
    assert(info->bufCount == 1 && info->buffers[0].ptr == info && !info->buffers[0].flags[0]);
    BufInfo_Init(info);
}

int main() {
    checkStageCache();
    checkUniforms();
    checkLayout();
    alignas(16) std::array<uint8_t, 1024> pool{};
    compat::gpuMemAdded(pool.data(), pool.size());
    auto* verts = pool.data() + 16;
    auto* idx = reinterpret_cast<uint16_t*>(pool.data() + 320);
    // Indices deliberately have very different maxima, including overlapping ranges.
    const uint16_t data[]{1, 4, 2, 20, 3, 5, 7, 6, 9};
    memcpy(idx, data, sizeof data);
    compatDeclareGeometry(verts, 256, 0);
    compatDeclareGeometry(idx, sizeof data, 2);
    auto v = viewFor(verts, 32, GL_ARRAY_BUFFER);
    assert(v && gpu.at(v).size() == 256 && uploads == 1);
    assert(viewFor(verts, 240, GL_ARRAY_BUFFER) == v && uploads == 1);
    uintptr_t offset = 99; u32 maxIndex = 0;
    auto i = viewFor(idx, 6, GL_ELEMENT_ARRAY_BUFFER, 3, true, &maxIndex, &offset);
    assert(i && offset == 0 && maxIndex == 4 && gpu.at(i).size() == sizeof data && uploads == 2);
    assert(viewFor(idx + 3, 6, GL_ELEMENT_ARRAY_BUFFER, 3, true, &maxIndex, &offset) == i);
    assert(offset == 6 && maxIndex == 20 && uploads == 2);
    assert(viewFor(idx + 6, 6, GL_ELEMENT_ARRAY_BUFFER, 3, true, &maxIndex, &offset) == i);
    assert(offset == 12 && maxIndex == 9 && uploads == 2);
    assert(viewFor(idx + 1, 8, GL_ELEMENT_ARRAY_BUFFER, 4, true, &maxIndex, &offset) == i);
    assert(offset == 2 && maxIndex == 20 && uploads == 2);
    // 300 draws (including LOD switches) still use precisely two buffers.
    for (unsigned n = 0; n < 300; ++n) {
        const unsigned first = (n % 3) * 3;
        assert(viewFor(idx + first, 6, GL_ELEMENT_ARRAY_BUFFER, 3, true, &maxIndex, &offset) == i);
        assert(offset == first * 2);
        assert(viewFor(verts, (maxIndex + 1) * 8, GL_ARRAY_BUFFER) == v);
    }
    assert(uploads == 2);
    // A dirty subrange is copied once, and all overlapping cached maxima are refreshed.
    idx[3] = 2;
    GSPGPU_FlushDataCache(idx + 3, 2);
    assert(viewFor(idx + 3, 6, GL_ELEMENT_ARRAY_BUFFER, 3, true, &maxIndex, &offset) == i);
    assert(maxIndex == 5 && partials == 1 && gpu.at(i)[6] == 2);
    assert(viewFor(idx + 1, 8, GL_ELEMENT_ARRAY_BUFFER, 4, true, &maxIndex, &offset) == i);
    assert(maxIndex == 4 && partials == 1);
    // A neighbouring slot and unregistered mutable buffer are unaffected.
    auto* other = pool.data() + 512;
    compatDeclareGeometry(other, 128, 0);
    auto otherId = viewFor(other, 16, GL_ARRAY_BUFFER);
    auto dynamic = viewFor(other + 160, 16, GL_ARRAY_BUFFER);
    assert(otherId && dynamic && gpu.at(dynamic).size() == 16);
    assert(viewFor(other + 160, 32, GL_ARRAY_BUFFER) == dynamic && gpu.at(dynamic).size() == 32);
    compatRetireGeometry(pool.data(), 512);
    assert(g_glBufToDelete.size() == 2);
    assert(viewFor(other, 64, GL_ARRAY_BUFFER) == otherId);
    // Same pointer, different asset: declarations and cached old IDs are gone.
    compatDeclareGeometry(verts, 128, 0);
    const auto newV = viewFor(verts, 64, GL_ARRAY_BUFFER);
    assert(newV != v && gpu.at(newV).size() == 128);
    idx[0] = 31;
    compatDeclareGeometry(idx, 6, 2);
    const auto newI = viewFor(idx, 6, GL_ELEMENT_ARRAY_BUFFER, 3, true, &maxIndex, &offset);
    assert(newI != i && maxIndex == 31 && offset == 0 && gpu.at(newI).size() == 6);
    // Invalid bounds / overlaps cannot become shared ranges.
    compatDeclareGeometry(pool.data() + 1000, 128, 0);
    compatDeclareGeometry(verts + 8, 64, 0);
    const auto al = allocOf((uintptr_t)verts);
    assert(al->second.geometry.size() == 3);
    assert(!compat::fitsRange((uintptr_t)verts, 128, (uintptr_t)verts + 127, 2));
    assert(compat::findSpan(al->second.geometry, (uintptr_t)idx + 2, 6, 2) == al->second.geometry.end());
    assert(compat::findSpan(al->second.geometry, (uintptr_t)idx, 6, 1) == al->second.geometry.end());
    compat::gpuMemRemoved(pool.data());
    compat::gpuMemAdded(pool.data(), pool.size());
    assert(allocOf((uintptr_t)verts)->second.geometry.empty());
    compat::gpuMemRemoved(pool.data());
    // A representative streaming burst: 256 distinct batches, with the highest
    // referenced vertex increasing each draw. Compare old lazy per-draw views
    // with the same requests through registered ranges.
    auto burst = [&](bool shared) {
        std::vector<uint16_t> all(256 * 3);
        std::vector<uint8_t> vertices(256 * 3 * 16);
        for (unsigned j = 0; j < all.size(); ++j) all[j] = j;
        compat::gpuMemAdded(all.data(), all.size() * 2);
        compat::gpuMemAdded(vertices.data(), vertices.size());
        if (shared) {
            compatDeclareGeometry(all.data(), all.size() * 2, 2);
            compatDeclareGeometry(vertices.data(), vertices.size(), 0);
        }
        const unsigned startUploads = uploads;
        const uint64_t startBytes = g_gl.bufferUploadBytes;
        for (unsigned j = 0; j < 256; ++j) {
            assert(viewFor(all.data() + j * 3, 6, GL_ELEMENT_ARRAY_BUFFER, 3, true, &maxIndex, &offset));
            assert(maxIndex == j * 3 + 2);
            assert(offset == (shared ? j * 6 : 0));
            assert(viewFor(vertices.data(), (maxIndex + 1) * 16, GL_ARRAY_BUFFER));
        }
        compat::gpuMemRemoved(all.data());
        compat::gpuMemRemoved(vertices.data());
        return std::make_pair(uploads - startUploads, g_gl.bufferUploadBytes - startBytes);
    };
    const auto legacy = burst(false), shared = burst(true);
    assert(legacy.first == 512 && shared.first == 2);
    assert(shared.second < legacy.second / 100);
    std::printf("256-batch burst: %u -> %u uploads, %llu -> %llu bytes\n",
                legacy.first, shared.first, (unsigned long long)legacy.second, (unsigned long long)shared.second);
    std::puts("geometry views: shared ranges, 300 draws, dirty maxima, fallback, slot recycling and bounds passed");
    // Dense frame replay: 400 meshes, 4 index slices each, with unrelated
    // streaming allocations and one dirty mesh every frame.
    constexpr unsigned meshes=400, frames=500;
    std::vector<uint16_t> slots(meshes*1024);
    for (unsigned j=0;j<meshes;++j) {
        auto* p=slots.data()+j*1024;
        compat::gpuMemAdded(p,2048);
        compatDeclareGeometry(p,1536,0);
        compatDeclareGeometry(p+768,512,2);
        for (unsigned k=0;k<256;++k) p[768+k]=k%96;
    }
    const auto initialHits = g_cleanHits;
    auto start=std::chrono::steady_clock::now();
    for (unsigned f=0;f<frames;++f) {
        compat::gpuMemAdded(pool.data(),pool.size());
        compat::gpuMemRemoved(pool.data());
        auto* changed=slots.data()+(f%meshes)*1024+768;
        changed[0]=uint16_t(64+f%32);
        GSPGPU_FlushDataCache(changed,2);
        for(unsigned j=0;j<meshes;++j){
            auto* p=slots.data()+j*1024;
            for(unsigned k=0;k<4;++k){
                auto* slice=p+768+k*60;
                assert(viewFor(slice,120,GL_ELEMENT_ARRAY_BUFFER,60,true,&maxIndex,&offset));
                assert(offset==k*120);
                assert(maxIndex==(k==0 ? std::max(59u,unsigned(p[768])) : k==2 ? 83u : 95u));
                assert(viewFor(p,(maxIndex+1)*16,GL_ARRAY_BUFFER));
            }
        }
    }
    std::printf("800000 draws in %.2f ms\n",std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
    const auto hits = g_cleanHits - initialHits;
    std::printf("clean hits: %u of 1600000\n", hits);
    assert(hits > 1200000);
    for(unsigned j=0;j<meshes;++j) compat::gpuMemRemoved(slots.data()+j*1024);
}
