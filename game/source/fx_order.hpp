#pragma once
#include "fx.hpp"
#include "w3d_format.h"

namespace fx {
// Keep the simulation output in place. Merge only indices and take the
// left item on ties so alpha and texture runs match a stable sort.
template<size_t Capacity>
struct DrawOrder {
    static_assert(Capacity <= 65535);
    uint16_t index[Capacity], scratch[Capacity];

    static bool before(const Quad& a, const Quad& b) {
        if (a.blend != b.blend) return a.blend == W3D_BLEND_ALPHA;
        return a.blend == W3D_BLEND_ALPHA ? a.c[2] < b.c[2] : a.tex < b.tex;
    }

    void sort(const Quad* q, size_t lo, size_t hi) {
        if (hi-lo <= 12) {
            for (size_t i=lo; i<hi; ++i) {
                size_t j=i;
                while (j>lo && before(q[i],q[index[j-1]])) {
                    index[j]=index[j-1];
                    --j;
                }
                index[j]=uint16_t(i);
            }
            return;
        }
        const size_t mid=(lo+hi)/2;
        sort(q,lo,mid);
        sort(q,mid,hi);
        if (!before(q[index[mid]],q[index[mid-1]])) return;
        // Only the left half needs copying. The unread right suffix stays in place.
        for (size_t i=lo;i<mid;++i) scratch[i]=index[i];
        size_t left=lo, right=mid, dest=lo;
        while (left<mid) {
            if (right<hi && before(q[index[right]],q[scratch[left]]))
                index[dest++]=index[right++];
            else index[dest++]=scratch[left++];
        }
    }
    void build(std::vector<Quad>& quads) {
        if (quads.size()>Capacity) quads.resize(Capacity);
        sort(quads.data(),0,quads.size());
    }
};
}
