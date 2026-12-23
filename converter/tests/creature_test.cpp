// creature_test — checks the CMDL path end to end without game data:
//   random M2Model (WoWee structs: bone hierarchy, linear tracks per sequence, a global
//   sequence, 4 weights per vertex, several geosets/materials)
//   -> buildCreatureBlob -> w3d_anim_pose + palette skinning (what the 3DS does)
//   vs. reference: WoWee computeBoneMatrices formula on WoWee's own track sampler.
// Reports: bone pose error at the baked samples and between them, skinned vertex error
// (2 strongest weights vs the original 4), palette/weight invariants, and the pack validator.
#include "conv.h"
#include "creature_model.h"
#include "rendering/m2_track_sampler.hpp"
#include "w3d_anim.h"

#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtx/quaternion.hpp>

#include <algorithm>

#include <cstdio>
#include <random>

using namespace wowee::pipeline;

static std::mt19937 rng(20261025);
static float U(float a, float b) { return std::uniform_real_distribution<float>(a, b)(rng); }
static int I(int a, int b) { return std::uniform_int_distribution<int>(a, b)(rng); }

static glm::quat randQuat(float maxAngle) {
    glm::vec3 ax = glm::normalize(glm::vec3(U(-1, 1), U(-1, 1), U(-1, 1)) + glm::vec3(1e-3f));
    return glm::angleAxis(U(-maxAngle, maxAngle), ax);
}

static M2Model makeModel(int seed) {
    rng.seed(seed);
    M2Model m{};
    m.version = 256;
    const int nb = I(3, 60);
    m.globalSequenceDurations = {1700};
    const uint32_t ids[] = {0, 4, 5, 1, 17, 150, 0};   // 150 (Destroy) = not kept; second 0 = variation 1
    for (int s = 0; s < 7; ++s) {
        M2Sequence q{};
        q.id = ids[s];
        q.variationIndex = s == 6 ? 1 : 0;
        q.duration = (uint32_t)I(600, 3000);   // real loops: walk ~1 s, run ~0.7 s, stand 1-3 s
        q.movingSpeed = U(0, 8);
        q.boundRadius = U(1, 3);
        m.sequences.push_back(q);
    }
    for (int b = 0; b < nb; ++b) {
        M2Bone bo{};
        bo.keyBoneId = -1;
        bo.parentBone = (int16_t)(b == 0 ? -1 : I(std::max(-1, b - 4), b - 1));
        bo.pivot = glm::vec3(U(-1, 1), U(-1, 1), U(0, 2));
        auto fill = [&](M2AnimationTrack& tr, int kind) {
            int mode = I(0, 3);   // 0 none, 1 animated, 2 constant, 3 global sequence
            if (mode == 0) return;
            tr.interpolationType = 1;
            tr.globalSequence = mode == 3 ? 0 : -1;
            size_t nseq = mode == 3 ? 1 : m.sequences.size();
            tr.sequences.resize(nseq);
            for (size_t s = 0; s < nseq; ++s) {
                uint32_t dur = mode == 3 ? 1700 : m.sequences[s].duration;
                // smooth motion keyed every 33 ms like real exports: a few sine harmonics per axis
                int nk = mode == 2 ? 1 : (int)(dur / 33) + 1;
                auto& k = tr.sequences[s];
                float ph[3] = {U(0, 6.28f), U(0, 6.28f), U(0, 6.28f)}, am[3] = {U(0.2f, 1), U(0.2f, 1), U(0.2f, 1)};
                glm::vec3 ax = glm::normalize(glm::vec3(U(-1, 1), U(-1, 1), U(-1, 1)) + glm::vec3(1e-3f));
                for (int i = 0; i < nk; ++i) {
                    uint32_t ts = nk == 1 ? 0 : (uint32_t)((uint64_t)dur * i / (nk - 1));
                    float u = nk == 1 ? 0 : (float)i / (nk - 1) * 6.2831853f;   // one loop per sequence
                    k.timestamps.push_back(ts);
                    glm::vec3 w(am[0] * std::sin(u + ph[0]), am[1] * std::sin(2 * u + ph[1]), am[2] * std::sin(u + ph[2]));
                    if (kind == 0) k.vec3Values.push_back(0.3f * w);
                    if (kind == 1) k.quatValues.push_back(glm::angleAxis(0.8f * w.x, ax) * glm::angleAxis(0.4f * w.y, glm::vec3(0, 0, 1)));
                    if (kind == 2) k.vec3Values.push_back(glm::vec3(1.0f) + 0.2f * w);
                }
            }
        };
        fill(bo.translation, 0);
        fill(bo.rotation, 1);
        if (I(0, 3) == 0) fill(bo.scale, 2);
        m.bones.push_back(bo);
    }
    const int nv = I(30, 1500);
    for (int i = 0; i < nv; ++i) {
        M2Vertex v{};
        v.position = glm::vec3(U(-1, 1), U(-1, 1), U(0, 2)) + glm::vec3(i * 1e-4f, 0, 0);   // unique positions
        v.normal = glm::normalize(glm::vec3(U(-1, 1), U(-1, 1), U(-1, 1)) + glm::vec3(1e-3f));
        v.texCoords[0] = glm::vec2(U(0, 1), U(0, 1));
        int nInf = I(1, 4), left = 255;
        for (int k = 0; k < 4; ++k) {
            v.boneIndices[k] = (uint8_t)I(0, nb - 1);
            int w = k + 1 == nInf ? left : (k < nInf ? I(0, left) : 0);
            v.boneWeights[k] = (uint8_t)w;
            left -= w;
        }
        m.vertices.push_back(v);
    }
    const int nt = I(10, 2000);
    for (int t = 0; t < nt * 3; ++t) m.indices.push_back((uint16_t)I(0, nv - 1));
    m.textures = {{11, 0, ""}, {0, 0, "creature\\test\\eye.blp"}, {1, 0, ""}};
    m.textureLookup = {0, 1, 2};
    m.materials = {{0, 0}, {4, 1}, {0, 2}};
    uint32_t start = 0;
    for (int b = 0; b < 3; ++b) {
        M2Batch ba{};
        ba.submeshId = (uint16_t)(b == 2 ? 101 : b);
        ba.materialIndex = (uint16_t)b;
        ba.textureIndex = (uint16_t)b;
        ba.indexStart = start;
        ba.indexCount = (uint32_t)((b == 2 ? nt - (int)start / 3 : nt / 3) * 3);
        start += ba.indexCount;
        m.batches.push_back(ba);
    }
    return m;
}

// WoWee computeBoneMatrices (no billboards), on WoWee's sampler.
static void refPose(const M2Model& m, int seq, float t, std::vector<glm::mat4>& out) {
    using namespace wowee::rendering::m2_track;
    out.resize(m.bones.size());
    for (size_t i = 0; i < m.bones.size(); ++i) {
        const auto& b = m.bones[i];
        glm::vec3 tr = sampleVec3(b.translation, seq, t, t, m.globalSequenceDurations, glm::vec3(0.0f));
        glm::quat q = sampleQuat(b.rotation, seq, t, t, m.globalSequenceDurations);
        glm::vec3 s = sampleVec3(b.scale, seq, t, t, m.globalSequenceDurations, glm::vec3(1.0f));
        if (s.x < 0.001f) s.x = 1; if (s.y < 0.001f) s.y = 1; if (s.z < 0.001f) s.z = 1;
        glm::mat4 l = glm::translate(glm::mat4(1.0f), b.pivot);
        l = glm::translate(l, tr);
        l *= glm::toMat4(q);
        l = glm::scale(l, s);
        l = glm::translate(l, -b.pivot);
        out[i] = (b.parentBone >= 0 && (size_t)b.parentBone < i) ? out[b.parentBone] * l : l;
    }
}

static glm::vec3 apply(const W3dMat34& M, const glm::vec3& p) {
    const float* a = M.m;
    return {a[0] * p.x + a[1] * p.y + a[2] * p.z + a[3], a[4] * p.x + a[5] * p.y + a[6] * p.z + a[7],
            a[8] * p.x + a[9] * p.y + a[10] * p.z + a[11]};
}

static bool playerJumpVariations() {
    M2Model m=makeModel(1);
    const uint32_t ids[]={37,37,38,38,39,39,0};
    for (size_t i=0;i<m.sequences.size();++i) {
        auto& s=m.sequences[i];
        s.id=ids[i];s.variationIndex=(i<6 && i%2==0)?1:0;
        s.flags=0;s.frequency=(i<6 && i%2==0)?8192:24575;
    }
    w3d::CreatureBuildInfo info;
    auto blob=w3d::buildCreatureBlob(m,0,[](const std::string&,bool){return 0u;},info,1,true);
    if (blob.empty()) return false;
    const auto* h=w3d_creature(blob.data());
    const auto* seq=(const W3dAnimSeq*)(blob.data()+h->offSeqs);
    if (h->seqCount!=m.sequences.size()) return false;
    for (uint16_t id:{uint16_t(37),uint16_t(38),uint16_t(39)}) {
        int base=w3d_find_seq(blob.data(),id);
        int alt=w3d_pick_variant(blob.data(),base,0.1f);
        if (base<0 || alt<0 || alt==base || seq[alt].animId!=(id|W3D_ANIM_VARIANT) ||
            std::fabs(seq[alt].moveSpeed-0.25f)>0.001f ||
            w3d_pick_variant(blob.data(),base,0.3f)!=base) return false;
    }
    return true;
}

// A retained player model: lookup by id must land on the primary variation even when the M2 lists a
// variation (or an alias) first - e.g. LoadBow, whose wrong variation read as a bag swap on device.
static bool playerPrimaryVariations() {
    M2Model m=makeModel(1);
    const uint32_t ids[]={105,105,105,109,0};
    m.sequences.resize(5);
    for (size_t i=0;i<m.sequences.size();++i) {
        auto& s=m.sequences[i];
        s.id=ids[i];s.duration=1000;s.flags=0;s.frequency=16384;
    }
    m.sequences[0].variationIndex=1;                 // a variation listed first
    m.sequences[1].variationIndex=0;                 // the primary
    m.sequences[2].variationIndex=0;                 // an alias of the primary (no keys)
    m.sequences[2].flags=0x40;
    m.sequences[3].variationIndex=0;
    m.sequences[4].variationIndex=0;
    w3d::CreatureBuildInfo info;
    auto blob=w3d::buildCreatureBlob(m,0,[](const std::string&,bool){return 0u;},info,1,true);
    if (blob.empty()) return false;
    const auto* h=w3d_creature(blob.data());
    const auto* seq=(const W3dAnimSeq*)(blob.data()+h->offSeqs);
    int base=w3d_find_seq(blob.data(),105);
    if (base<0 || seq[base].animId!=105) return false;
    int plain=0, tagged=0;
    for (uint32_t i=0;i<h->seqCount;++i) {
        if (seq[i].animId==105) ++plain;
        if (seq[i].animId==(105|W3D_ANIM_VARIANT)) ++tagged;
    }
    return plain==1 && tagged==2 && w3d_find_seq(blob.data(),109)>=0;
}

// A creature model keeps ONE sequence per animation id, so the baked one must be the variation the
// game itself would usually play: the highest M2 frequency (tie / all zero: the lowest variation
// index). A rare or never-played variation 0 with an offset root pose (the Ancient Protector idle:
// sunk and off-centre standing still, fine walking) must not become the model's Stand forever.
static bool creatureFrequencyVariations() {
    struct Spec { uint32_t id; int var, freq; uint32_t flags, dur; glm::vec3 root; };
    struct Built { std::vector<uint8_t> blob; w3d::CreatureBuildInfo info; };
    auto build = [](const std::vector<Spec>& specs) {
        M2Model m = makeModel(1);
        m.sequences.clear();
        for (const Spec& sp : specs) {
            M2Sequence q{};
            q.id = sp.id; q.variationIndex = (uint16_t)sp.var; q.frequency = (int16_t)sp.freq;
            q.flags = sp.flags; q.duration = sp.dur; q.boundRadius = 2.0f;
            m.sequences.push_back(q);
        }
        for (auto& bo : m.bones) { bo.translation = M2AnimationTrack{}; bo.rotation = M2AnimationTrack{}; bo.scale = M2AnimationTrack{}; }
        m.bones[0].parentBone = -1;
        m.bones[0].pivot = glm::vec3(0.0f);
        auto& tr = m.bones[0].translation;
        tr.interpolationType = 1; tr.globalSequence = -1;
        tr.sequences.resize(specs.size());
        for (size_t i = 0; i < specs.size(); ++i) {
            tr.sequences[i].timestamps.push_back(0);
            tr.sequences[i].vec3Values.push_back(specs[i].root);
        }
        Built b;
        b.blob = w3d::buildCreatureBlob(m, 0, [](const std::string&, bool) { return 0u; }, b.info);
        return b;
    };
    const glm::vec3 off(2.0f, -1.0f, -3.0f), zero(0.0f);
    auto rootOf = [](const std::vector<uint8_t>& blob, int seq, uint32_t* dur) {
        const auto* h = w3d_creature(blob.data());
        const auto* sq = (const W3dAnimSeq*)(blob.data() + h->offSeqs);
        if (dur) *dur = seq >= 0 ? sq[seq].durationMs : 0;
        std::vector<W3dMat34> pose(h->boneCount);
        w3d_anim_pose(blob.data(), seq, 0.0f, 1, pose.data());
        return glm::vec3(pose[0].m[3], pose[0].m[7], pose[0].m[11]);
    };
    bool ok = true;
    auto stand = [&](const char* what, const std::vector<Spec>& specs, uint32_t wantDur, const glm::vec3& wantRoot) {
        Built b = build(specs);
        uint32_t dur = 0;
        glm::vec3 root = b.blob.empty() ? glm::vec3(99.0f) : rootOf(b.blob, w3d_find_seq(b.blob.data(), W3D_ANIM_STAND), &dur);
        if (b.blob.empty() || dur != wantDur || glm::length(root - wantRoot) > 0.01f) {
            std::printf("creature variation pick (%s): baked Stand %u ms root (%.2f,%.2f,%.2f), want %u ms root (%.2f,%.2f,%.2f)\n",
                        what, dur, root.x, root.y, root.z, wantDur, wantRoot.x, wantRoot.y, wantRoot.z);
            ok = false;
        }
        return b;
    };
    // The defect: variation 0 is never played (frequency 0) and stands offset; variation 1 is the
    // idle the game plays. Listed variation 0 first, so file order cannot save it either.
    {
        Built b = stand("frequent variation wins", {{0, 0, 0, 0, 1111, off}, {0, 1, 24576, 0, 2222, zero}}, 2222, zero);
        // ... and the pick is reported, so the reconvert log can name the model and animation.
        const auto& picks = b.info.variationPicks;
        if (picks.size() != 1 || picks[0].animId != 0 || picks[0].lowestVar != 0 || picks[0].lowestFreq != 0 ||
            picks[0].bakedVar != 1 || picks[0].bakedFreq != 24576) {
            std::printf("creature variation pick not reported (%zu picks)\n", picks.size());
            ok = false;
        }
    }
    // Tie at the top frequency: the lowest variation index among those tied.
    stand("tie keeps lowest variation", {{0, 1, 100, 0, 1111, off}, {0, 0, 100, 0, 2222, zero}}, 2222, zero);
    stand("tie above variation 0", {{0, 2, 200, 0, 3333, off}, {0, 1, 200, 0, 2222, zero}, {0, 0, 0, 0, 1111, off}}, 2222, zero);
    // No frequencies at all: the old behaviour, lowest variation index.
    {
        Built b = stand("all zero frequency", {{0, 1, 0, 0, 1111, off}, {0, 0, 0, 0, 2222, zero}}, 2222, zero);
        if (!b.info.variationPicks.empty()) { std::printf("all-zero frequencies reported a variation pick\n"); ok = false; }
    }
    // An alias (0x40, no keys of its own) never wins, however high its frequency.
    stand("alias never wins", {{0, 0, 30000, 0x40, 1111, off}, {0, 1, 100, 0, 2222, zero}}, 2222, zero);
    // Jump variations: unchanged when variation 0 is the frequent one (variant kept, share of the
    // total frequency), and when variation 1 is frequent it becomes the primary and variation 0
    // is the variant - the primary is never also kept as its own variant.
    for (int flip = 0; flip < 2; ++flip) {
        Built b = build({{0, 0, 24576, 0, 1000, zero},
                         {38, 0, flip ? 8192 : 24576, 0, 1000, zero},
                         {38, 1, flip ? 24576 : 8192, 0, 2000, off}});
        const auto* h = b.blob.empty() ? nullptr : w3d_creature(b.blob.data());
        const auto* sq = h ? (const W3dAnimSeq*)(b.blob.data() + h->offSeqs) : nullptr;
        int plain = b.blob.empty() ? -1 : w3d_find_seq(b.blob.data(), 38), variant = -1, plains = 0;
        for (uint32_t i = 0; h && i < h->seqCount; ++i) {
            if (sq[i].animId == 38) ++plains;
            if (sq[i].animId == (38 | W3D_ANIM_VARIANT)) variant = (int)i;
        }
        uint32_t plainDur = 0, varDur = 0;
        glm::vec3 plainRoot = plain >= 0 ? rootOf(b.blob, plain, &plainDur) : glm::vec3(99.0f);
        glm::vec3 varRoot = variant >= 0 ? rootOf(b.blob, variant, &varDur) : glm::vec3(99.0f);
        const uint32_t wantPlainDur = flip ? 2000 : 1000, wantVarDur = flip ? 1000 : 2000;
        const glm::vec3 wantPlainRoot = flip ? off : zero, wantVarRoot = flip ? zero : off;
        if (!h || h->seqCount != 3 || plains != 1 || variant < 0 || plainDur != wantPlainDur || varDur != wantVarDur ||
            glm::length(plainRoot - wantPlainRoot) > 0.01f || glm::length(varRoot - wantVarRoot) > 0.01f ||
            std::fabs(sq[variant].moveSpeed - 0.25f) > 0.001f) {
            std::printf("creature jump variations (flip %d): %u sequences, plain %u ms, variant %u ms share %.3f\n",
                        flip, h ? h->seqCount : 0u, plainDur, varDur, variant >= 0 ? sq[variant].moveSpeed : -1.0f);
            ok = false;
        }
    }
    return ok;
}

int main() {
    int bad = 0;
    if (!creatureFrequencyVariations()) {
        std::printf("creature single-bake variation is not frequency-aware\n");
        ++bad;
    }
    if (!playerPrimaryVariations()) {
        std::printf("player primary variations not selected during complete retention\n");
        ++bad;
    }
    if (!playerJumpVariations()) {
        std::printf("player jump variations lost during complete retention\n");
        ++bad;
    }
    if (!w3d::creatureAnimEssential(W3D_ANIM_ATTACK_BOW) || !w3d::creatureAnimEssential(W3D_ANIM_FIRE_BOW)) {
        std::printf("bow draw/release animations are not budget-essential\\n");
        ++bad;
    }
    double worstSample = 0, worstBetween = 0, worstSkin2 = 0, worst4vs2 = 0;
    size_t models = 0, verts = 0, palettes = 0, uploads = 0, pieces = 0, farModels = 0, farVerts = 0;
    for (int seed = 1; seed <= 150; ++seed) {
        M2Model m = makeModel(seed);
        w3d::CreatureBuildInfo info;
        auto blob = w3d::buildCreatureBlob(m, 0, [](const std::string&, bool) { return 0u; }, info);
        if (blob.empty()) { std::printf("seed %d: build failed: %s\n", seed, info.error.c_str()); ++bad; continue; }
        ++models;
        const W3dCreatureHeader* h = w3d_creature(blob.data());
        palettes += h->paletteCount;
        if (h->seqCount != 5) { std::printf("seed %d: %u sequences kept, want 5\n", seed, h->seqCount); ++bad; }
        if (seed <= 20) {   // a 1-byte animation budget keeps the essential animations only (stand, walk, run, death, attack)
            w3d::CreatureBuildInfo i2;
            m.sequences.push_back(m.sequences[0]);
            m.sequences.back().id = 69;   // a dance: not essential
            auto b2 = w3d::buildCreatureBlob(m, 0, [](const std::string&, bool) { return 0u; }, i2, 1);
            m.sequences.pop_back();
            const W3dCreatureHeader* h2 = w3d_creature(b2.data());
            if (h2->seqCount != 5 || i2.droppedSeqs != 1 || w3d_find_seq(b2.data(), 69) >= 0) {
                std::printf("seed %d: budget kept %u sequences, dropped %zu\n", seed, h2->seqCount, i2.droppedSeqs);
                ++bad;
            }
            w3d::CreatureBuildInfo i3;
            auto b3 = w3d::buildCreatureBlob(m, 0, [](const std::string&, bool) { return 0u; }, i3, 1, true);
            const W3dCreatureHeader* h3 = w3d_creature(b3.data());
            if (h3->seqCount != m.sequences.size() || i3.droppedSeqs != 0) {
                std::printf("seed %d: complete player retention kept %u/%zu sequences, dropped %zu\n",
                            seed, h3->seqCount, m.sequences.size(), i3.droppedSeqs);
                ++bad;
            }
        }
        if (h->seatBone >= (int)h->boneCount) { std::printf("seed %d: seat bone %d\n", seed, h->seatBone); ++bad; }
        std::vector<W3dMat34> pose(h->boneCount);
        std::vector<glm::mat4> ref;
        // probe points spread over the model
        std::vector<glm::vec3> probes;
        for (int k = 0; k < 16; ++k) probes.push_back(glm::vec3(U(-1, 1), U(-1, 1), U(0, 2)));
        for (int si = 0; si < (int)m.sequences.size(); ++si) {
            int mine = w3d_find_seq(blob.data(), (uint16_t)m.sequences[si].id);
            if (mine < 0 || m.sequences[si].id == 150 || m.sequences[si].variationIndex) continue;
            const W3dAnimSeq* sq = (const W3dAnimSeq*)(blob.data() + h->offSeqs) + mine;
            for (int k = 0; k <= 40; ++k) {
                bool atSample = k % 2 == 0;
                float t = atSample ? sq->durationMs * (float)(k / 2 % sq->frames) / (float)std::max(1, sq->frames - 1)
                                   : U(0, (float)sq->durationMs);
                w3d_anim_pose(blob.data(), mine, t, 0, pose.data());   // clamp: t may equal the duration
                refPose(m, si, t, ref);
                for (size_t b = 0; b < m.bones.size(); ++b)
                    for (auto& p : probes) {
                        glm::vec3 r = glm::vec3(ref[b] * glm::vec4(p, 1.0f));
                        double e = glm::length(apply(pose[b], p) - r) / (1.0 + glm::length(r));   // relative
                        (atSample ? worstSample : worstBetween) = std::max(atSample ? worstSample : worstBetween, e);
                    }
            }
        }
        // skinning: a mid-animation pose of 'walk', every output vertex
        int seqW = w3d_find_seq(blob.data(), W3D_ANIM_WALK);
        const W3dAnimSeq* sw = (const W3dAnimSeq*)(blob.data() + h->offSeqs) + seqW;
        float tw = sw->durationMs * (float)(sw->frames / 3) / (float)std::max(1, sw->frames - 1);   // a baked sample
        w3d_anim_pose(blob.data(), seqW, tw, 1, pose.data());
        int refSeq = 0;
        for (size_t s = 0; s < m.sequences.size(); ++s) if (m.sequences[s].id == W3D_ANIM_WALK) refSeq = (int)s;
        refPose(m, refSeq, tw, ref);
        const W3dSkinSubmesh* sm = (const W3dSkinSubmesh*)(blob.data() + h->offSubmeshes);
        const W3dBonePalette* pal = (const W3dBonePalette*)(blob.data() + h->offPalettes);
        const W3dSkinVertex* vx = (const W3dSkinVertex*)(blob.data() + h->offVertices);
        const uint16_t* ix = (const uint16_t*)(blob.data() + h->offIndices);
        for (uint32_t s = 0; s < h->submeshCount; ++s) {
            const W3dBonePalette& p = pal[sm[s].palette];
            if (p.count > W3D_PALETTE_BONES) ++bad;
            for (uint32_t q = sm[s].firstIndex; q < sm[s].firstIndex + sm[s].indexCount; ++q) {
                const W3dSkinVertex& v = vx[ix[q]];
                glm::vec3 bind(v.x * h->posScale[0] + h->posOffset[0], v.y * h->posScale[1] + h->posOffset[1],
                               v.z * h->posScale[2] + h->posOffset[2]);
                // what the vertex shader computes
                glm::vec3 got = (v.weight[0] / 255.0f) * apply(pose[p.bones[v.bone[0] / 3]], bind) +
                                (v.weight[1] / 255.0f) * apply(pose[p.bones[v.bone[1] / 3]], bind);
                // the source vertex (positions are unique)
                size_t best = 0;
                float bd = 1e30f;
                for (size_t i = 0; i < m.vertices.size(); ++i) {
                    float d = glm::length(m.vertices[i].position - bind);
                    if (d < bd) { bd = d; best = i; }
                }
                const M2Vertex& sv = m.vertices[best];
                glm::vec3 r4(0.0f);
                int order[4] = {0, 1, 2, 3};
                std::sort(order, order + 4, [&](int a, int b) { return sv.boneWeights[a] > sv.boneWeights[b]; });
                float w01 = (float)sv.boneWeights[order[0]] + sv.boneWeights[order[1]];
                glm::vec3 r2(0.0f);
                for (int k = 0; k < 4; ++k) {
                    glm::vec3 bp = glm::vec3(ref[sv.boneIndices[k]] * glm::vec4(sv.position, 1.0f));
                    r4 += (sv.boneWeights[k] / 255.0f) * bp;
                }
                for (int k = 0; k < 2; ++k) {
                    glm::vec3 bp = glm::vec3(ref[sv.boneIndices[order[k]]] * glm::vec4(sv.position, 1.0f));
                    r2 += (w01 > 0 ? sv.boneWeights[order[k]] / w01 : (k == 0 ? 1.0f : 0.0f)) * bp;
                }
                worstSkin2 = std::max(worstSkin2, (double)glm::length(got - r2));
                worst4vs2 = std::max(worst4vs2, (double)glm::length(r4 - r2));
                ++verts;
            }
        }
        // 7.0: palette uploads when every piece is drawn in order (the renderer skips an unchanged palette)
        {
            int cur = -1;
            for (uint32_t s = 0; s < h->submeshCount; ++s) if (sm[s].palette != cur) { cur = sm[s].palette; ++uploads; }
            pieces += h->submeshCount;
        }
        // 7.0: the far skeleton - every LOD-2 vertex is a copy of a full one whose bones follow a kept ancestor (or themselves)
        if (h->farPalette) {
            ++farModels;
            const W3dSubLod* lv = w3d_creature_lods(blob.data(), (uint32_t)blob.size());
            const W3dBone* bo = (const W3dBone*)(blob.data() + h->offBones);
            const W3dBonePalette& fp = pal[h->farPalette - 1];
            if (!lv || fp.count > W3D_PALETTE_BONES) { std::printf("seed %d: far palette broken\n", seed); ++bad; }
            auto ancestorOrSelf = [&](uint16_t a, uint16_t b) {   // a above (or =) b
                for (int x = b; x >= 0; x = bo[x].parent) if (x == a) return true;
                return false;
            };
            for (uint32_t s = 0; lv && s < h->submeshCount; ++s) {
                const W3dBonePalette& p = pal[sm[s].palette];
                const uint32_t f0 = lv[s].firstIndex[W3D_MODEL_LODS - 1], fn = lv[s].indexCount[W3D_MODEL_LODS - 1];
                if (!fn) { std::printf("seed %d: piece %u has no far copy\n", seed, s); ++bad; continue; }
                for (uint32_t q = f0; q < f0 + fn; ++q) {
                    const W3dSkinVertex& v = vx[ix[q]];
                    // the full vertex it copies: same position and uv among the piece's own
                    const W3dSkinVertex* src = nullptr;
                    for (uint32_t r = sm[s].firstIndex; r < sm[s].firstIndex + sm[s].indexCount && !src; ++r) {
                        const W3dSkinVertex& o = vx[ix[r]];
                        if (o.x == v.x && o.y == v.y && o.z == v.z && o.u == v.u && o.v == v.v) src = &o;
                    }
                    if (!src) {   // (from a lighter level: still one of the piece's vertices, which share its palette)
                        for (uint32_t k = 0; k < W3D_MODEL_LODS - 1 && !src; ++k)
                            for (uint32_t r = lv[s].firstIndex[k]; r < lv[s].firstIndex[k] + lv[s].indexCount[k] && !src; ++r) {
                                const W3dSkinVertex& o = vx[ix[r]];
                                if (o.x == v.x && o.y == v.y && o.z == v.z && o.u == v.u && o.v == v.v) src = &o;
                            }
                    }
                    if (!src) { ++bad; std::printf("seed %d: far vertex without its source\n", seed); break; }
                    for (int j = 0; j < 2; ++j) {
                        if (!src->weight[j] && j) continue;
                        const uint16_t g = p.bones[src->bone[j] / 3];
                        const int jj = v.bone[0] == v.bone[1] ? 0 : j;
                        const uint16_t f = fp.bones[v.bone[jj] / 3];
                        if (!ancestorOrSelf(f, g)) { ++bad; std::printf("seed %d: far bone %u is not above %u\n", seed, f, g); }
                    }
                    ++farVerts;
                }
            }
        }
        // the same blob through the pack validator
        if (seed <= 10) {
            w3d::PackWriter pw;
            pw.add(W3D_ENTRY_CREATURE, 1, blob);
            pw.write("/tmp/creature_test.w3dp");
            if (w3d::printPackInfo("/tmp/creature_test.w3dp") != 0) { std::printf("seed %d: validator failed\n", seed); ++bad; }
        }
    }
    std::printf("%zu models, %zu skinned vertices checked, %zu palettes\n", models, verts, palettes);
    std::printf("7.0: %zu pieces drawn with %zu palette uploads; %zu models with a far skeleton, %zu far vertices checked\n", pieces,
                uploads, farModels, farVerts);
    if (!farModels) { std::printf("no model got a far skeleton\n"); ++bad; }
    std::printf("bone pose error vs WoWee (relative): at baked samples %.6f, between samples %.4f\n", worstSample, worstBetween);
    std::printf("skinned vertex error vs WoWee (2 strongest weights): %.5f yd; 2 vs all 4 weights: %.3f yd\n",
                worstSkin2, worst4vs2);
    // between samples: two piecewise-linear approximations (WoWee keys every 33 ms, ours every
    // 1/30 s) of fast synthetic motion, amplified along bone chains: ~1 degree, not a defect.
    bool ok = bad == 0 && worstSample < 0.005 && worstBetween < 0.12 && worstSkin2 < 0.02;
    std::printf("CREATURES: %s\n", ok ? "PASS" : "FAIL");
    return ok ? 0 : 1;
}
