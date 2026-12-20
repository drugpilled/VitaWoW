#pragma once
#include "w3d_format.h"
#include <algorithm>
#include <cstring>

namespace skin {
// Keep the last valid hand/head and first two shoulders, just as the
// per-frame attachment scan did. Indices are relative to this model only.
struct Points {
    enum { Right, Left, Head, Shoulder0, Shoulder1, Count };
    uint32_t index[Count]{};
    void build(const W3dAttach* a, uint32_t count, uint32_t bones) {
        *this = {};
        for (uint32_t i=0; i<count; ++i) {
            if (a[i].bone<0 || uint32_t(a[i].bone)>=bones) continue;
            switch (a[i].id) {
                case W3D_ATT_RHAND: index[Right]=i+1; break;
                case W3D_ATT_LHAND: index[Left]=i+1; break;
                case W3D_ATT_HELM: index[Head]=i+1; break;
                case W3D_ATT_RSHOULDER: case W3D_ATT_LSHOULDER:
                    if (!index[Shoulder0]) index[Shoulder0]=i+1;
                    else if (!index[Shoulder1]) index[Shoulder1]=i+1;
                    break;
            }
        }
    }
};

// Compose a row-major 3x4 bone and local attachment offset directly into
// model-view space, retaining the original multiplication and addition order.
template<class Matrix>
void attach(Matrix& dst, const Matrix& mv, const float* m, const float* pos) {
    for (unsigned r=0; r<4; ++r) {
        const auto& v=mv.r[r];
        auto& d=dst.r[r];
        d.x=v.x*m[0]+v.y*m[4]+v.z*m[8];
        d.y=v.x*m[1]+v.y*m[5]+v.z*m[9];
        d.z=v.x*m[2]+v.y*m[6]+v.z*m[10];
        const float w=v.x*m[3]+v.y*m[7]+v.z*m[11]+v.w;
        d.w=d.x*pos[0]+d.y*pos[1]+d.z*pos[2]+w;
    }
}

// The Vita compatibility registers store each row as w,z,y,x. Reverse
// four lanes at once without assuming alignment of the source pose.
template<class Row>
inline void pack(Row* dst, const float* src) {
    for (int r=0; r<3; ++r, src+=4) {
#if (defined(__vita__) && defined(__ARM_NEON)) || defined(W3D_TEST_VECTOR_POSE)
        using Four = float __attribute__((vector_size(16)));
        static_assert(sizeof(Row)==sizeof(Four));
        Four row;
        std::memcpy(&row,src,sizeof row);
        row=Four{row[3],row[2],row[1],row[0]};
        std::memcpy(dst+r,&row,sizeof row);
#else
        dst[r].x=src[0]; dst[r].y=src[1]; dst[r].z=src[2]; dst[r].w=src[3];
#endif
    }
}

// One drawCreatures call owns the shader bone registers. Only reuse slots
// while their source pose is immutable. A shorter palette leaves the tail
// in the registers, but we conservatively forget it.
struct Palette {
    const void* pose = nullptr;
    unsigned count = 0;
    uint16_t slots[W3D_PALETTE_BONES]{};
    template<class Write>
    unsigned update(const void* source, const W3dBonePalette& p, unsigned bones, Write write) {
        const unsigned n=std::min<unsigned>(p.count,W3D_PALETTE_BONES);
        if (!bones || !n) { count=0; return 0; }
        const unsigned common=pose==source ? std::min(n,count) : 0;
        unsigned first=0, end=n;
        while (first<common && slots[first]==p.bones[first]) ++first;
        while (end>first && end<=common && slots[end-1]==p.bones[end-1]) --end;
        pose=source;
        count=n;
        if (first==end) return 0;
        std::memcpy(slots+first,p.bones+first,(end-first)*sizeof(uint16_t));
        write(first,end);
        return end-first;
    }
};
}
