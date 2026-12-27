// w3d_anim.h — skeleton pose of a CMDL creature model at a given time
// (shared by the 3DS client, the converter's preview and the tests).
//
// Bone matrices are 3x4 row-major (rows = x, y, z), mapping bind-pose model
// space to animated model space, exactly like WoWee computeBoneMatrices():
//   M_bone = M_parent * T(pivot) * T(t) * R(q) * S(s) * T(-pivot)
// Samples are linearly interpolated (rotations normalised-lerped), which is
// what WoWee does between keys (it slerps; at W3D_ANIM_FPS the difference is
// far below a pixel).
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "w3d_format.h"

typedef struct {
    float m[12];
} W3dMat34;

static inline const W3dCreatureHeader* w3d_creature(const uint8_t* blob) { return (const W3dCreatureHeader*)blob; }

// Sequence index with this animation id, or -1.
static inline int w3d_find_seq(const uint8_t* blob, uint16_t animId) {
    const W3dCreatureHeader* h = w3d_creature(blob);
    const W3dAnimSeq* s = (const W3dAnimSeq*)(blob + h->offSeqs);
    for (uint32_t i = 0; i < h->seqCount; ++i)
        if (s[i].animId == animId) return (int)i;
    return -1;
}

// Issue #50: a variation of the animation of sequence seq, chosen by roll (0..1): a variant sequence (animId | W3D_ANIM_VARIANT)
// takes roll while it falls within its chance (moveSpeed), else seq itself. seq < 0: -1.
static inline int w3d_pick_variant(const uint8_t* blob, int seq, float roll) {
    const W3dCreatureHeader* h = w3d_creature(blob);
    if (seq < 0 || (uint32_t)seq >= h->seqCount) return seq;
    const W3dAnimSeq* s = (const W3dAnimSeq*)(blob + h->offSeqs);
    const uint16_t want = (uint16_t)(s[seq].animId | W3D_ANIM_VARIANT);
    if (s[seq].animId & W3D_ANIM_VARIANT) return seq;
    float acc = 0.0f;
    for (uint32_t i = 0; i < h->seqCount; ++i) {
        if (s[i].animId != want || !(s[i].moveSpeed > 0.0f)) continue;
        acc += s[i].moveSpeed;
        if (roll < acc) return (int)i;
    }
    return seq;
}

// 6.36: does the sequence move anything? (more than one frame, and at least one bone channel with keys over time) - a still pose
// is a model that stands like a statue however long it "plays" (diagnostics: perf_events.txt "ANIM MODEL")
static inline int w3d_seq_animated(const uint8_t* blob, int seq) {
    const W3dCreatureHeader* h = w3d_creature(blob);
    if (seq < 0 || (uint32_t)seq >= h->seqCount) return 0;
    const W3dAnimSeq* sq = (const W3dAnimSeq*)(blob + h->offSeqs) + seq;
    if (sq->frames < 2 || sq->durationMs == 0) return 0;
    const uint32_t* ch = (const uint32_t*)(blob + sq->offChannels);
    for (uint32_t b = 0; b < h->boneCount * 3u; ++b)
        if (ch[b] != W3D_CHAN_NONE && (ch[b] & W3D_CHAN_ANIM)) return 1;
    return 0;
}

// 6.43: how many bones the sequence poses at all (any channel other than W3D_CHAN_NONE). A sequence the converter got no keys for
// (the M2's track ranges missed it) poses none or almost none: played, the model stands in its bind pose - the T-pose of the wind
// riders kneeling at Orgrimmar's flight master (stand state 8 -> KneelLoop).
static inline uint32_t w3d_seq_posed_bones(const uint8_t* blob, int seq) {
    const W3dCreatureHeader* h = w3d_creature(blob);
    if (seq < 0 || (uint32_t)seq >= h->seqCount) return 0;
    const W3dAnimSeq* sq = (const W3dAnimSeq*)(blob + h->offSeqs) + seq;
    const uint32_t* ch = (const uint32_t*)(blob + sq->offChannels);
    uint32_t n = 0;
    for (uint32_t b = 0; b < h->boneCount; ++b)
        n += ch[b * 3] != W3D_CHAN_NONE || ch[b * 3 + 1] != W3D_CHAN_NONE || ch[b * 3 + 2] != W3D_CHAN_NONE;
    return n;
}
// A sequence that poses fewer than half the bones Stand poses is taken for a broken one (bind pose); Stand itself always counts.
static inline int w3d_seq_broken(const uint8_t* blob, int seq) {
    const int stand = w3d_find_seq(blob, W3D_ANIM_STAND);
    if (seq < 0 || seq == stand || stand < 0) return 0;
    const uint32_t ref = w3d_seq_posed_bones(blob, stand);
    return ref >= 4 && w3d_seq_posed_bones(blob, seq) * 2 < ref;
}

static inline void w3d_quat_to_mat(float x, float y, float z, float w, float r[9]) {
    float xx = x * x, yy = y * y, zz = z * z, xy = x * y, xz = x * z, yz = y * z, wx = w * x, wy = w * y, wz = w * z;
    r[0] = 1 - 2 * (yy + zz); r[1] = 2 * (xy - wz);     r[2] = 2 * (xz + wy);
    r[3] = 2 * (xy + wz);     r[4] = 1 - 2 * (xx + zz); r[5] = 2 * (yz - wx);
    r[6] = 2 * (xz - wy);     r[7] = 2 * (yz + wx);     r[8] = 1 - 2 * (xx + yy);
}

// Four matrix columns at once on Vita (Cortex-A9 NEON). The host regression
// builds this same vector code and the scalar reference in separate TUs.
// Packed model blobs and pose pools guarantee only float alignment.
#if (defined(__vita__) && defined(__ARM_NEON)) || defined(W3D_TEST_VECTOR_POSE)
#define W3D_VECTOR_POSE 1
typedef float W3dPose4 __attribute__((vector_size(16)));
static inline void w3d_pose_compose(const float* parent, const float* local, float* dst) {
    W3dPose4 x, y, z;
    memcpy(&x, local, 16);
    memcpy(&y, local+4, 16);
    memcpy(&z, local+8, 16);
    for (int r = 0; r < 3; ++r) {
        const float* p = parent + r*4;
        W3dPose4 row = p[0]*x + p[1]*y + p[2]*z;
        const W3dPose4 offset = {0, 0, 0, p[3]};
        row += offset;
        memcpy(dst + r*4, &row, 16);
    }
}
#endif

// M2 bone flags 0x1/0x2/0x4: ignore the parent's translation / scale /
// rotation. The flags are stored in the blob; honouring them matters for
// models whose trunk/leg bones opt out of the root bone's idle sway -
// applying the full parent matrix drags the whole model sunk and
// off-centre at a standstill while the walk cycle (root near origin)
// looks normal.
//
// The rebuilt basis is taken from the model root, not from the model axes
// (traced from the real 1.12 client): posing here is model-space, and the
// root bone's own animated basis is not always identity - a root with
// rotation/scale keys turns the whole model. So, with R the root basis
// (the chain root's posed matrix; the model root in single-root models,
// which is the norm) and P the parent's:
//   0x4 alone: R's axis directions at P's axis lengths (parent scale kept,
//              parent rotation replaced by the root's);
//   0x6:       R outright (root rotation and root scale);
//   0x2 alone: P's columns normalised (parent rotation, no scale).
// Assuming R = identity (the old diag(parent lengths) / identity) is only
// right when the root carries no rotation or scale keys.
//
// The translation is not simply the parent's column kept or dropped
// (#189 round 2, traced from the real client): when the basis is rebuilt
// (0x2/0x4) the child keeps its pivot where the parent put it, so
// translation = P*pivot - basis*pivot. Keeping the parent's column
// instead left the pivot behind by (P - basis)*pivot: a mount's seat
// bone is flags 0x6 under a spine that pitches with the stride, so the
// saddle (skinned to the spine) moved correctly while the rider, seated
// from the seat bone, slid fore and aft against it. Only 0x1 drops the
// translation outright: the pivot then sits at the root origin.
static inline const float* w3d_parent_for(const float* P, const float* R, uint16_t flags, const float* pivot, float* buf) {
    if (!(flags & 0x7)) return P;
    memcpy(buf, P, 12 * sizeof(float));
    float n[3];
    for (int c = 0; c < 3; ++c) {
        n[c] = sqrtf(P[c] * P[c] + P[4 + c] * P[4 + c] + P[8 + c] * P[8 + c]);
        if (n[c] < 1e-6f) n[c] = 1.0f;
    }
    if (flags & 0x4) {
        for (int c = 0; c < 3; ++c) {
            float rn = sqrtf(R[c] * R[c] + R[4 + c] * R[4 + c] + R[8 + c] * R[8 + c]);
            const float k = (flags & 0x2) ? (rn > 1e-6f ? 1.0f : 0.0f)          // 0x6: root basis outright
                                          : (rn > 1e-6f ? n[c] / rn : 0.0f);    // 0x4: root directions, parent lengths
            buf[c] = R[c] * k; buf[4 + c] = R[4 + c] * k; buf[8 + c] = R[8 + c] * k;
            if (rn <= 1e-6f) buf[c * 4 + c] = (flags & 0x2) ? 1.0f : n[c];   // degenerate root axis: the model axis
        }
    } else if (flags & 0x2) {   // ignore parent scale: normalise the columns
        for (int c = 0; c < 3; ++c) { buf[c] /= n[c]; buf[4 + c] /= n[c]; buf[8 + c] /= n[c]; }
    }
    if (flags & 0x1) {
        buf[3] = buf[7] = buf[11] = 0.0f;   // ignore parent translation: root origin
    } else if (flags & 0x6) {   // rebuilt basis: the pivot rides the parent, the basis does not
        for (int row = 0; row < 3; ++row) {
            const float* p = P + row * 4;
            const float* b = buf + row * 4;
            buf[row * 4 + 3] = (p[0] * pivot[0] + p[1] * pivot[1] + p[2] * pivot[2] + p[3]) -
                               (b[0] * pivot[0] + b[1] * pivot[1] + b[2] * pivot[2]);
        }
    }
    return buf;
}

// The upper-body root (#328, the swim layer's fallback - see w3d_anim_pose_layered): the lowest
// common ancestor of the hand / shoulder / helm attachment bones
// (the chest/spine the arms and head hang from), or -1 when the model carries no such attachments
// or they only meet at the model root (nothing to layer over). Converted blobs store no keyBoneId,
// so the attachments the converter kept are how the torso subtree is found without a reconvert.
static inline int w3d_upper_root(const uint8_t* blob) {
    const W3dCreatureHeader* h = w3d_creature(blob);
    if (!h->attachCount || !h->offAttach || !h->boneCount || h->boneCount > 256) return -1;
    const W3dBone* bones = (const W3dBone*)(blob + h->offBones);
    const W3dAttach* at = (const W3dAttach*)(blob + h->offAttach);
    int meet = -1;
    for (uint32_t k = 0; k < h->attachCount; ++k) {
        const uint16_t id = at[k].id;
        if (id != W3D_ATT_RHAND && id != W3D_ATT_LHAND && id != W3D_ATT_RSHOULDER &&
            id != W3D_ATT_LSHOULDER && id != W3D_ATT_HELM) continue;
        int b = at[k].bone;
        if (b < 0 || (uint32_t)b >= h->boneCount) continue;
        if (meet < 0) { meet = b; continue; }
        // walk meet up until it is an ancestor-or-self of b
        for (;;) {
            int x = b, guard = 0;
            while (x >= 0 && x != meet && guard++ < 300)
                x = (x < (int)h->boneCount) ? bones[x].parent : -1;
            if (x == meet) break;
            if (bones[meet].parent < 0) return -1;
            meet = bones[meet].parent;
        }
    }
    if (meet < 0 || bones[meet].parent < 0) return -1;   // meets only at the root: no torso subtree
    // a "torso" that is nearly the whole skeleton (beasts, attachment oddities) is not a layer
    uint32_t sub = 0;
    for (uint32_t b = 0; b < h->boneCount; ++b) {
        int x = (int)b, guard = 0;
        while (x >= 0 && x != meet && guard++ < 300) x = bones[x].parent;
        if (x == meet) ++sub;
    }
    if (sub * 4 > h->boneCount * 3) return -1;
    return meet;
}

// The bone an upper-body overlay hangs from (#333: an instant cast's arms and
// head over the running legs, as the real client layers it), or -1 when the
// model has no usable upper body. The blob keeps no bone names or key-bone
// ids, so the chest is found from the attachment points it does keep: the
// lowest common ancestor of the helm and shoulder attachment bones. It only
// counts when both hand attachment bones (when present) hang under it and it
// is neither the root nor nearly the whole skeleton (a pelvis would take the
// legs with it) - a beast or a model without those attachments gets -1 and
// its casts simply do not layer.
static inline int w3d_upper_body_root(const uint8_t* blob) {
    const W3dCreatureHeader* h = w3d_creature(blob);
    if (!h->attachCount || !h->offAttach || h->boneCount < 8 || h->boneCount > 512) return -1;
    const W3dBone* bones = (const W3dBone*)(blob + h->offBones);
    const W3dAttach* at = (const W3dAttach*)(blob + h->offAttach);
    int helm = -1, shoulder[2] = {-1, -1}, hand[2] = {-1, -1};
    for (uint32_t k = 0; k < h->attachCount; ++k) {
        const int bone = at[k].bone;
        if (bone < 0 || (uint32_t)bone >= h->boneCount) continue;
        if (at[k].id == W3D_ATT_HELM && helm < 0) helm = bone;
        else if (at[k].id == W3D_ATT_RSHOULDER && shoulder[0] < 0) shoulder[0] = bone;
        else if (at[k].id == W3D_ATT_LSHOULDER && shoulder[1] < 0) shoulder[1] = bone;
        else if (at[k].id == W3D_ATT_RHAND && hand[0] < 0) hand[0] = bone;
        else if (at[k].id == W3D_ATT_LHAND && hand[1] < 0) hand[1] = bone;
    }
    if (helm < 0 || shoulder[0] < 0 || shoulder[1] < 0) return -1;
    // Ancestor chains, root first. Parent indices are always below the bone's
    // own (w3d_format.h), so a chain is at most boneCount long and cannot cycle.
    int chain[3][512], depth[3] = {0, 0, 0};
    const int seed[3] = {helm, shoulder[0], shoulder[1]};
    for (int s = 0; s < 3; ++s) {
        int rev[512], n = 0;
        for (int b = seed[s]; b >= 0 && n < 512; b = bones[b].parent) {
            rev[n++] = b;
            if (bones[b].parent < 0 || bones[b].parent >= b) break;
        }
        depth[s] = n;
        for (int i = 0; i < n; ++i) chain[s][i] = rev[n - 1 - i];
    }
    int root = -1;
    for (int i = 0; i < depth[0] && i < depth[1] && i < depth[2]; ++i) {
        if (chain[0][i] != chain[1][i] || chain[0][i] != chain[2][i]) break;
        root = chain[0][i];
    }
    if (root <= 0) return -1;
    uint8_t upper[512] = {0};
    uint32_t upperCount = 0;
    for (uint32_t b = 0; b < h->boneCount; ++b) {
        const int parent = bones[b].parent;
        upper[b] = (int)b == root || (parent >= 0 && (uint32_t)parent < b && upper[parent]);
        upperCount += upper[b];
    }
    if (upperCount < 4 || upperCount * 4 > h->boneCount * 3) return -1;
    if ((hand[0] >= 0 && !upper[hand[0]]) || (hand[1] >= 0 && !upper[hand[1]])) return -1;
    return root;
}

typedef struct {
    const uint32_t* ch;
    int i0, i1;
    float fr;
} W3dSeqSampler;

static inline W3dSeqSampler w3d_seq_sampler(const uint8_t* blob, int seq, float timeMs, int loop) {
    const W3dCreatureHeader* h = w3d_creature(blob);
    const W3dAnimSeq* sq = (seq >= 0 && (uint32_t)seq < h->seqCount) ? (const W3dAnimSeq*)(blob + h->offSeqs) + seq : 0;
    W3dSeqSampler sm;
    sm.ch = sq ? (const uint32_t*)(blob + sq->offChannels) : 0;
    sm.i0 = sm.i1 = 0;
    sm.fr = 0;
    if (sq && sq->frames > 1 && sq->durationMs > 0) {
        float dur = (float)sq->durationMs;
        float t = timeMs;
        if (loop) { t = fmodf(t, dur); if (t < 0) t += dur; }
        else if (t > dur) t = dur;
        if (t < 0) t = 0;
        float pos = t / dur * (float)(sq->frames - 1);
        sm.i0 = (int)pos;
        if (sm.i0 >= sq->frames - 1) { sm.i0 = sq->frames - 1; sm.i1 = sm.i0; sm.fr = 0; }
        else { sm.i1 = sm.i0 + 1; sm.fr = pos - (float)sm.i0; }
    }
    return sm;
}

// Pose of every bone (out[boneCount]). seq < 0 = bind pose. loop: wrap time,
// else clamp to the last frame (death). With an upper sequence, the upper-body
// subtree takes its local transforms from it (at upperTimeMs, wrapping when
// upperLoop - the swim's ranged cycle / cast pose, #328 - else clamped, a
// one-shot cast / swing / shot) and everything else from the base, composed
// through the one hierarchy: the cast's arms ride the run's pelvis (#333) or
// the swim's body (#328) instead of freezing the legs / swim in the cast pose
// while the unit slides. The subtree root is w3d_upper_body_root - the strict
// test the animator also gates land layering on - falling back to
// w3d_upper_root, the swim layer's looser test (a model with hand / helm
// attachments but no shoulder pair still layers in the water, as #328 shipped;
// on land the animator never asks it to). No usable upper body (or no upper
// sequence): the plain base pose.
static inline void w3d_anim_pose_layered(const uint8_t* blob, int seq, float timeMs, int loop,
                                         int upperSeq, float upperTimeMs, int upperLoop, W3dMat34* out) {
    const W3dCreatureHeader* h = w3d_creature(blob);
    const W3dBone* bones = (const W3dBone*)(blob + h->offBones);
    const int16_t* keys = (const int16_t*)(blob + h->offKeys);
    const W3dSeqSampler base = w3d_seq_sampler(blob, seq, timeMs, loop);
    int upperRoot = upperSeq >= 0 ? w3d_upper_body_root(blob) : -1;
    if (upperSeq >= 0 && upperRoot < 0) upperRoot = w3d_upper_root(blob);   // #328 swim fallback
    const W3dSeqSampler over = upperRoot >= 0 ? w3d_seq_sampler(blob, upperSeq, upperTimeMs, upperLoop) : base;
    uint8_t upper[512] = {0};
    if (upperRoot >= 0)
        for (uint32_t b = 0; b < h->boneCount && b < 512; ++b) {
            const int parent = bones[b].parent;
            upper[b] = (int)b == upperRoot || (parent >= 0 && (uint32_t)parent < b && upper[parent]);
        }
    for (uint32_t b = 0; b < h->boneCount; ++b) {
        const W3dSeqSampler* sm = upperRoot >= 0 && b < 512 && upper[b] ? &over : &base;
        const uint32_t* ch = sm->ch;
        const int i0 = sm->i0, i1 = sm->i1;
        const float fr = sm->fr;
#ifdef W3D_VECTOR_POSE
        // No channels means an identity local transform, even at a nonzero pivot.
        // (Not when the bone ignores part of its parent: that filter still applies.)
        if (!(bones[b].flags & 0x7) &&
            (!ch || (ch[b*3] == W3D_CHAN_NONE && ch[b*3+1] == W3D_CHAN_NONE && ch[b*3+2] == W3D_CHAN_NONE))) {
            const int parent = bones[b].parent;
            static const W3dMat34 identity = {{1,0,0,0, 0,1,0,0, 0,0,1,0}};
            out[b] = parent >= 0 && (uint32_t)parent < b ? out[parent] : identity;
            continue;
        }
#endif
        float q[4] = {0, 0, 0, 1}, t[3] = {0, 0, 0}, s[3] = {1, 1, 1};
        if (ch) {
            uint32_t c = ch[b * 3 + 0];
            if (c != W3D_CHAN_NONE) {
                const int16_t* k = keys + (c & ~W3D_CHAN_ANIM);
                if (c & W3D_CHAN_ANIM) {
                    const int16_t *a = k + i0 * 4, *bq = k + i1 * 4;
#ifdef W3D_VECTOR_POSE
                    const W3dPose4 a4 = {(float)a[0], (float)a[1], (float)a[2], (float)a[3]};
                    const W3dPose4 b4 = {(float)bq[0], (float)bq[1], (float)bq[2], (float)bq[3]};
                    const W3dPose4 dots = a4*b4;
                    const float d = dots[0] + dots[1] + dots[2] + dots[3];
                    const W3dPose4 target = d < 0 ? -b4 : b4;
                    const W3dPose4 blend = (a4 + (target-a4)*fr) * (1.0f / 32767.0f);
                    memcpy(q, &blend, sizeof blend);
#else
                    float d = (float)a[0] * bq[0] + (float)a[1] * bq[1] + (float)a[2] * bq[2] + (float)a[3] * bq[3];
                    float sgn = d < 0 ? -1.0f : 1.0f;
                    for (int j = 0; j < 4; ++j) q[j] = (a[j] + (sgn * bq[j] - a[j]) * fr) * (1.0f / 32767.0f);
#endif
                } else {
                    for (int j = 0; j < 4; ++j) q[j] = k[j] * (1.0f / 32767.0f);
                }
                float l = sqrtf(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
                if (l > 1e-6f) for (int j = 0; j < 4; ++j) q[j] /= l;
                else { q[0] = q[1] = q[2] = 0; q[3] = 1; }
            }
            c = ch[b * 3 + 1];
            if (c != W3D_CHAN_NONE) {
                const int16_t* k = keys + (c & ~W3D_CHAN_ANIM);
                if (c & W3D_CHAN_ANIM)
                    for (int j = 0; j < 3; ++j) t[j] = (k[i0 * 3 + j] + (k[i1 * 3 + j] - k[i0 * 3 + j]) * fr) * h->transScale;
                else
                    for (int j = 0; j < 3; ++j) t[j] = k[j] * h->transScale;
            }
            c = ch[b * 3 + 2];
            if (c != W3D_CHAN_NONE) {
                const int16_t* k = keys + (c & ~W3D_CHAN_ANIM);
                if (c & W3D_CHAN_ANIM)
                    for (int j = 0; j < 3; ++j) s[j] = (k[i0 * 3 + j] + (k[i1 * 3 + j] - k[i0 * 3 + j]) * fr) * W3D_SCALE_KEY;
                else
                    for (int j = 0; j < 3; ++j) s[j] = k[j] * W3D_SCALE_KEY;
                for (int j = 0; j < 3; ++j) if (s[j] < 0.001f) s[j] = 1.0f;   // as WoWee
            }
        }
        float r[9];
        w3d_quat_to_mat(q[0], q[1], q[2], q[3], r);
        const float* p = bones[b].pivot;
        // local = [R*S | p + t - R*S*p]
        float L[12];
        for (int row = 0; row < 3; ++row) {
            float a = r[row * 3 + 0] * s[0], bb = r[row * 3 + 1] * s[1], cc = r[row * 3 + 2] * s[2];
            L[row * 4 + 0] = a; L[row * 4 + 1] = bb; L[row * 4 + 2] = cc;
            L[row * 4 + 3] = p[row] + t[row] - (a * p[0] + bb * p[1] + cc * p[2]);
        }
        int par = bones[b].parent;
        if (par >= 0 && (uint32_t)par < b) {
            float pbuf[12];
            // The basis a 0x4 bone rebuilds from is the model root's (see
            // w3d_parent_for): walk to the chain root, already posed above.
            int root = par;
            while (bones[root].parent >= 0 && (uint32_t)bones[root].parent < (uint32_t)root)
                root = bones[root].parent;
            const float* P = w3d_parent_for(out[par].m, out[root].m, bones[b].flags, bones[b].pivot, pbuf);
            float* M = out[b].m;
#ifdef W3D_VECTOR_POSE
            w3d_pose_compose(P, L, M);
#else
            for (int row = 0; row < 3; ++row) {
                for (int col = 0; col < 4; ++col)
                    M[row * 4 + col] = P[row * 4 + 0] * L[0 * 4 + col] + P[row * 4 + 1] * L[1 * 4 + col] + P[row * 4 + 2] * L[2 * 4 + col];
                M[row * 4 + 3] += P[row * 4 + 3];
            }
#endif
        } else {
            memcpy(out[b].m, L, sizeof L);
        }
    }
}

static inline void w3d_anim_pose(const uint8_t* blob, int seq, float timeMs, int loop, W3dMat34* out) {
    w3d_anim_pose_layered(blob, seq, timeMs, loop, -1, 0.0f, 0, out);
}
