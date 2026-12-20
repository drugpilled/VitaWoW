// Link scalar and vector builds together to compare the whole pose hierarchy.
#include "w3d_anim.h"
#include <cassert>
#include <cstddef>
#include <cstdio>
#include <random>

#ifdef W3D_TEST_VECTOR_POSE
void vectorPose(const uint8_t* blob, int seq, float ms, int loop, W3dMat34* out) {
    w3d_anim_pose(blob, seq, ms, loop, out);
}
#else
void vectorPose(const uint8_t*, int, float, int, W3dMat34*);
constexpr unsigned N = 128;
struct Fixture {
    W3dCreatureHeader h{};
    W3dBone bones[N]{};
    W3dAnimSeq seq{};
    uint32_t channels[3*N]{};
    int16_t keys[N*3*4*4]{};
};

int main() {
    std::mt19937 rng(1025);
    Fixture f;
    f.h.offBones = offsetof(Fixture,bones);
    f.h.offSeqs = offsetof(Fixture,seq);
    f.h.offKeys = offsetof(Fixture,keys);
    f.h.boneCount = N;
    f.h.seqCount = 1;
    f.h.transScale = 0.0001f;
    f.seq.offChannels = offsetof(Fixture,channels);
    f.seq.durationMs = 1000;
    const auto* data = reinterpret_cast<const uint8_t*>(&f);
    struct Output { float guard; W3dMat34 m[N]; };
    alignas(16) Output a{}, b{}; // deliberately not 16-byte aligned matrices
    unsigned checked = 0;
    for (int trial=0; trial<128; ++trial) {
        f.seq.frames = 1 + trial%4;
        unsigned offset = 0;
        for (unsigned i=0; i<N; ++i) {
            auto& bone = f.bones[i];
            bone.parent = !i ? -1 : int(rng()%i);
            if (i == 5) bone.parent = 6; // forward references use the local transform
            for (float& p : bone.pivot) p = (int(rng()%100)-50)*0.125f;
            for (unsigned c=0; c<3; ++c) {
                auto& channel = f.channels[3*i+c];
                if (i%4==0 || rng()%3==0) { channel = W3D_CHAN_NONE; continue; }
                bool animated = rng()%2;
                channel = offset | (animated ? W3D_CHAN_ANIM : 0);
                unsigned count = (animated ? f.seq.frames : 1u) * (c ? 3u : 4u);
                for (unsigned k=0; k<count; ++k)
                    f.keys[offset++] = c==2 ? int(rng()%1200)-100 : (trial==0 ? 0 : int(rng()%65536)-32768);
            }
        }
        for (float t : {-1250.5f,0.f,41.25f,333.f,999.99f,1000.f,5321.75f})
            for (int loop : {0,1}) for (int seq : {-1,0}) {
                w3d_anim_pose(data,seq,t,loop,a.m);
                vectorPose(data,seq,t,loop,b.m);
                for (unsigned i=0; i<N; ++i) for (int j=0; j<12; ++j) {
                    assert(a.m[i].m[j] == b.m[i].m[j]);
                    ++checked;
                }
            }
    }
    printf("Vector pose: %u matrix components match scalar animation\n",checked);
}
#endif
