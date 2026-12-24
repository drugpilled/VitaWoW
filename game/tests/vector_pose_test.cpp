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
            bone.flags = (rng()%3==0) ? (uint16_t)(rng()%8) : 0;   // ignore-parent flags: scalar and vector must agree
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
    // Ignore-parent semantics: a root bone translated down/sideways in the
    // sequence must not drag a child that ignores parent translation (the
    // idle treant sunk/off-centre), while an unflagged child follows it.
    {
        Fixture g{};
        g.h.offBones = offsetof(Fixture,bones);
        g.h.offSeqs = offsetof(Fixture,seq);
        g.h.offKeys = offsetof(Fixture,keys);
        g.h.boneCount = 3;
        g.h.seqCount = 1;
        g.h.transScale = 0.001f;
        g.seq.offChannels = offsetof(Fixture,channels);
        g.seq.durationMs = 1000;
        g.seq.frames = 1;
        for (auto& c : g.channels) c = W3D_CHAN_NONE;
        g.bones[0].parent = -1;
        g.bones[1].parent = 0; g.bones[1].flags = 0x1;   // ignores parent translation
        g.bones[2].parent = 0;                            // follows the root
        // Root translation channel: keys at offset 0, (2, -1, -3) yd.
        g.channels[1] = 0;
        g.keys[0] = 2000; g.keys[1] = -1000; g.keys[2] = -3000;
        W3dMat34 out[3];
        w3d_anim_pose(reinterpret_cast<const uint8_t*>(&g), 0, 0, 1, out);
        assert(fabsf(out[0].m[3] - 2.0f) < 1e-4f && fabsf(out[0].m[7] + 1.0f) < 1e-4f && fabsf(out[0].m[11] + 3.0f) < 1e-4f);
        assert(out[1].m[3] == 0.0f && out[1].m[7] == 0.0f && out[1].m[11] == 0.0f);
        assert(fabsf(out[2].m[3] - 2.0f) < 1e-4f && fabsf(out[2].m[7] + 1.0f) < 1e-4f && fabsf(out[2].m[11] + 3.0f) < 1e-4f);
    }
    // #189 round 2: a seat bone (flags 0x6) under a pitching spine. The basis is
    // rebuilt from the model root (identity here: the root carries no keys, as on
    // a mount), but the pivot must ride the spine to where the parent puts it -
    // keeping the parent's translation column left it ~0.55 yd behind in X at 20
    // degrees, so the rider slid fore and aft against the saddle at stride
    // frequency. Table over the ignore-parent flags, spine pitched both ways and
    // scaled x2 in X so the 0x2 (drop scale) and 0x4 (drop rotation) bases differ.
    for (int sign : {1, -1}) {
        Fixture g{};
        g.h.offBones = offsetof(Fixture,bones);
        g.h.offSeqs = offsetof(Fixture,seq);
        g.h.offKeys = offsetof(Fixture,keys);
        g.h.boneCount = 7;
        g.h.seqCount = 1;
        g.h.transScale = 0.001f;
        g.seq.offChannels = offsetof(Fixture,channels);
        g.seq.durationMs = 1000;
        g.seq.frames = 1;
        for (auto& c : g.channels) c = W3D_CHAN_NONE;
        const float seat[3] = {0.2f, 0.0f, 1.6f};
        g.bones[0].parent = -1;       // model root, no keys: identity basis
        g.bones[1].parent = 0;        // spine
        g.bones[1].pivot[2] = 1.0f;   // spine pivot
        const uint16_t flags[5] = {0x1, 0x2, 0x4, 0x6, 0x7};
        for (int i = 0; i < 5; ++i) {
            g.bones[i + 2].parent = 1;
            g.bones[i + 2].flags = flags[i];
            for (int j = 0; j < 3; ++j) g.bones[i + 2].pivot[j] = seat[j];
        }
        // Spine rotation: pitch 20 degrees about Y, quaternion (0, sin10, 0, cos10).
        g.channels[3] = 0;
        g.keys[0] = 0; g.keys[1] = (int16_t)(sign * 5690); g.keys[2] = 0; g.keys[3] = 32270;
        // Spine scale: (2, 1, 1), keys at offset 4, * W3D_SCALE_KEY.
        g.channels[5] = 4;
        g.keys[4] = 8192; g.keys[5] = 4096; g.keys[6] = 4096;
        W3dMat34 out[7];
        w3d_anim_pose(reinterpret_cast<const uint8_t*>(&g), 0, 0, 1, out);
        const float* P = out[1].m;
        auto apply = [](const float* m, const float* v, float* r) {
            for (int row = 0; row < 3; ++row)
                r[row] = m[row*4]*v[0] + m[row*4+1]*v[1] + m[row*4+2]*v[2] + m[row*4+3];
        };
        float rides[3];
        apply(P, seat, rides);   // where the spine puts the seat pivot
        // Sanity: the spine really pitched the pivot away from its bind spot.
        assert(fabsf(rides[0] - seat[0]) + fabsf(rides[2] - seat[2]) > 0.1f);
        for (int i = 0; i < 5; ++i) {
            const float* M = out[i + 2].m;
            float got[3];
            apply(M, seat, got);
            if (flags[i] == 0x1) {          // parent basis, translation dropped
                for (int row = 0; row < 3; ++row) {
                    assert(M[row*4+3] == 0.0f);
                    for (int col = 0; col < 3; ++col) assert(fabsf(M[row*4+col] - P[row*4+col]) < 1e-5f);
                }
            } else if (flags[i] == 0x7) {   // identity basis at the root origin: pivot unmoved
                for (int j = 0; j < 3; ++j) assert(fabsf(got[j] - seat[j]) < 1e-5f);
            } else {                        // 0x2 / 0x4 / 0x6: pivot rides the spine
                for (int j = 0; j < 3; ++j) assert(fabsf(got[j] - rides[j]) < 1e-4f);
            }
            if (flags[i] == 0x6 || flags[i] == 0x7)   // no parent rotation or scale: identity basis
                for (int row = 0; row < 3; ++row)
                    for (int col = 0; col < 3; ++col)
                        assert(fabsf(M[row*4+col] - (row == col ? 1.0f : 0.0f)) < 1e-5f);
            if (flags[i] == 0x4)   // rotation dropped, scale kept: diag(2, 1, 1)
                assert(fabsf(M[0] - 2.0f) < 1e-4f && fabsf(M[5] - 1.0f) < 1e-4f && fabsf(M[10] - 1.0f) < 1e-4f &&
                       fabsf(M[1]) < 1e-5f && fabsf(M[4]) < 1e-5f);
            if (flags[i] == 0x2)   // scale dropped, rotation kept: unit columns, still pitched
                assert(fabsf(M[0]*M[0] + M[4]*M[4] + M[8]*M[8] - 1.0f) < 1e-4f && fabsf(M[2]) > 0.3f);
        }
    }
    // The rebuilt basis comes from the model root, not the model axes (real
    // 1.12): with a root that itself pitches and scales, 0x4 is the root's
    // axis directions at the parent's axis lengths and 0x6 is the root basis
    // outright - neither is the identity/diagonal the old code assumed.
    {
        Fixture g{};
        g.h.offBones = offsetof(Fixture,bones);
        g.h.offSeqs = offsetof(Fixture,seq);
        g.h.offKeys = offsetof(Fixture,keys);
        g.h.boneCount = 7;
        g.h.seqCount = 1;
        g.h.transScale = 0.001f;
        g.seq.offChannels = offsetof(Fixture,channels);
        g.seq.durationMs = 1000;
        g.seq.frames = 1;
        for (auto& c : g.channels) c = W3D_CHAN_NONE;
        const float seat[3] = {0.2f, 0.3f, 1.6f};
        g.bones[0].parent = -1;       // root: pitches 20 degrees, scale (2, 0.5, 1)
        g.bones[1].parent = 0;        // spine: pitches -30 degrees, scale (1, 2, 1)
        g.bones[1].pivot[2] = 1.0f;
        const uint16_t flags[5] = {0x1, 0x2, 0x4, 0x6, 0x7};
        for (int i = 0; i < 5; ++i) {
            g.bones[i + 2].parent = 1;
            g.bones[i + 2].flags = flags[i];
            for (int j = 0; j < 3; ++j) g.bones[i + 2].pivot[j] = seat[j];
        }
        g.channels[0] = 0;            // root rotation keys at 0, scale at 4
        g.keys[0] = 0; g.keys[1] = 5690; g.keys[2] = 0; g.keys[3] = 32270;
        g.channels[2] = 4;
        g.keys[4] = 8192; g.keys[5] = 2048; g.keys[6] = 4096;
        g.channels[3] = 7;            // spine rotation keys at 7, scale at 11
        g.keys[7] = 0; g.keys[8] = -8481; g.keys[9] = 0; g.keys[10] = 31650;
        g.channels[5] = 11;
        g.keys[11] = 4096; g.keys[12] = 8192; g.keys[13] = 4096;
        W3dMat34 out[7];
        w3d_anim_pose(reinterpret_cast<const uint8_t*>(&g), 0, 0, 1, out);
        const float* R = out[0].m;    // root basis (non-identity)
        const float* P = out[1].m;    // parent (spine) basis
        assert(fabsf(R[2]) > 0.3f && fabsf(R[0] - 1.0f) > 0.5f);   // the root really is turned and scaled
        auto apply = [](const float* m, const float* v, float* r) {
            for (int row = 0; row < 3; ++row)
                r[row] = m[row*4]*v[0] + m[row*4+1]*v[1] + m[row*4+2]*v[2] + m[row*4+3];
        };
        auto colLen = [](const float* m, int c) {
            return sqrtf(m[c]*m[c] + m[4+c]*m[4+c] + m[8+c]*m[8+c]);
        };
        float rides[3];
        apply(P, seat, rides);
        for (int i = 0; i < 5; ++i) {
            const float* M = out[i + 2].m;
            float got[3];
            apply(M, seat, got);
            for (int c = 0; c < 3; ++c) {
                float want[3];
                if (flags[i] == 0x1) {          // parent basis outright
                    want[0] = P[c]; want[1] = P[4+c]; want[2] = P[8+c];
                } else if (flags[i] == 0x2) {   // parent columns normalised
                    const float n = colLen(P, c);
                    want[0] = P[c]/n; want[1] = P[4+c]/n; want[2] = P[8+c]/n;
                } else if (flags[i] == 0x4) {   // root directions at parent lengths
                    const float k = colLen(P, c) / colLen(R, c);
                    want[0] = R[c]*k; want[1] = R[4+c]*k; want[2] = R[8+c]*k;
                } else {                        // 0x6 / 0x7: root basis outright
                    want[0] = R[c]; want[1] = R[4+c]; want[2] = R[8+c];
                }
                assert(fabsf(M[c] - want[0]) < 1e-4f && fabsf(M[4+c] - want[1]) < 1e-4f &&
                       fabsf(M[8+c] - want[2]) < 1e-4f);
            }
            if (flags[i] == 0x1 || flags[i] == 0x7)   // translation dropped to the root origin
                assert(M[3] == 0.0f && M[7] == 0.0f && M[11] == 0.0f);
            else                                      // rebuilt basis: the pivot rides the parent
                for (int j = 0; j < 3; ++j) assert(fabsf(got[j] - rides[j]) < 1e-4f);
            if (flags[i] == 0x6)   // not identity: the old assumption would fail here
                assert(fabsf(M[2]) > 0.3f);
            if (flags[i] == 0x4)   // not diagonal either
                assert(fabsf(M[2]) > 0.1f && fabsf(M[8]) > 0.1f);
        }
    }
    printf("Vector pose: %u matrix components match scalar animation\n",checked);
}
#endif
