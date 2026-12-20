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
int main() {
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
    const auto initialHits = compatCleanViewHits();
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
    const auto hits = compatCleanViewHits() - initialHits;
    std::printf("clean hits: %u of 1600000\n", hits);
    assert(hits > 1200000);
    for(unsigned j=0;j<meshes;++j) compat::gpuMemRemoved(slots.data()+j*1024);
}
