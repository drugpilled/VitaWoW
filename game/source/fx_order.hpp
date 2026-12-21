#pragma once
#include "fx.hpp"
#include "w3d_format.h"
#include <cstring>

namespace fx {
// Keep particle data in place. Partition by blend, then order each range
// by its own key. Stable byte passes preserve emission order on ties.
template<size_t Capacity>
struct DrawOrder {
    static_assert(Capacity <= 65535);
    uint16_t index[Capacity], scratch[Capacity];
    uintptr_t key[Capacity];

    static uint32_t depthKey(float depth) {
        // Map finite IEEE floats to unsigned order, including equal signed zeros.
        uint32_t bits;
        static_assert(sizeof(bits)==sizeof(depth));
        std::memcpy(&bits,&depth,sizeof(bits));
        if ((bits & 0x7fffffffu)==0) bits=0;
        return bits & 0x80000000u ? ~bits : bits ^ 0x80000000u;
    }

    void sort(size_t lo, size_t hi) {
        if (hi-lo<2) return;
        uintptr_t varying=0, prev=key[index[lo]];
        bool sorted=true;
        for (size_t i=lo+1;i<hi;++i) {
            const uintptr_t k=key[index[i]];
            varying |= k ^ prev;
            sorted &= k>=prev;
            prev=k;
        }
        if (sorted) return;
        if (hi-lo<48) {
            for (size_t i=lo+1;i<hi;++i) {
                const uint16_t id=index[i];
                size_t j=i;
                while (j>lo && key[id]<key[index[j-1]]) {
                    index[j]=index[j-1];
                    --j;
                }
                index[j]=id;
            }
            return;
        }
        auto* src=index;
        auto* dst=scratch;
        for (unsigned shift=0;varying;shift+=8,varying>>=8) {
            if (!(varying & 255)) continue;
            uint16_t next[256]{};
            auto digit=[&](uint16_t id) { return uint8_t(key[id]>>shift); };
            for (size_t i=lo;i<hi;++i) ++next[digit(src[i])];
            uint16_t offset=uint16_t(lo);
            for (auto& n:next) {
                const uint16_t count=n;
                n=offset;
                offset+=count;
            }
            for (size_t i=lo;i<hi;++i) dst[next[digit(src[i])]++]=src[i];
            auto* tmp=src; src=dst; dst=tmp;
        }
        if (src!=index) std::memcpy(index+lo,src+lo,(hi-lo)*sizeof(*src));
    }

    void build(std::vector<Quad>& quads) {
        if (quads.size()>Capacity) quads.resize(Capacity);
        size_t alpha=0, add=0;
        for (size_t i=0;i<quads.size();++i) {
            const auto& q=quads[i];
            if (q.blend==W3D_BLEND_ALPHA) {
                index[alpha++]=uint16_t(i);
                key[i]=depthKey(q.c[2]);
            } else {
                scratch[add++]=uint16_t(i);
                key[i]=reinterpret_cast<uintptr_t>(q.tex);
            }
        }
        std::memcpy(index+alpha,scratch,add*sizeof(*index));
        sort(0,alpha);
        sort(alpha,quads.size());
    }
};
}
