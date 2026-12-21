#pragma once
#include "w3d_format.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace work {
// Stable counting sort for the tile's 16 placement cells. Evaluate the
// world-to-cell mapping once and keep the source order within each cell.
template<class Item, class Cell>
void groupCells(std::vector<Item>& v, Cell cell) {
    size_t next[16]{};
    std::vector<uint8_t> keys(v.size());
    bool sorted=true;
    for (size_t i=0; i<v.size(); ++i) {
        keys[i]=uint8_t(cell(v[i]));
        ++next[keys[i]];
        if (i && keys[i]<keys[i-1]) sorted=false;
    }
    if (sorted) return;
    size_t start=0;
    for (auto& x:next) { size_t n=x; x=start; start+=n; }
    std::vector<Item> out(v.size());
    for (size_t i=0; i<v.size(); ++i) out[next[keys[i]]++]=v[i];
    v.swap(out);
}

// Only fully streamed tiles have immutable model classifications. Retain
// placement order for weighted sums and the shadow caster limit.
struct TileLists {
    std::vector<uint32_t> room, floor, trees, emitters;
    template<class Instances> void build(const Instances& v) {
        room.clear(); floor.clear(); trees.clear(); emitters.clear();
        for (uint32_t i=0; i<v.size(); ++i) {
            const auto& in=v[i];
            const auto* m=in.model;
            if (!m) continue;
            if (m->fx) emitters.push_back(i);
            if (in.hasAuthoredLight && !m->vertexColors) room.push_back(i);
            if (m->building && m->vertexColors) floor.push_back(i);
            if (!m->building && m->cutout && m->h &&
                (m->h->bmax[2]-m->h->bmin[2])*in.scale>=2.5f) trees.push_back(i);
        }
    }
};

// Bounds of consecutive floor vertices in model space. Skip whole runs
// outside the search prism without reordering the colour accumulation.
struct FloorBlock {
    static constexpr unsigned length=64;
    float lo[3],hi[3];
    bool outside(const float* p,float r,float below,float above) const {
        return lo[0]-p[0]>r || hi[0]-p[0]<-r || lo[1]-p[1]>r || hi[1]-p[1]<-r ||
               lo[2]-p[2]>above || hi[2]-p[2]<below;
    }
    static void build(std::vector<FloorBlock>& out,const W3dModelVertex* v,const W3dModelHeader& h) {
        out.resize((h.vertexCount+length-1)/length);
        for (unsigned i=0;i<h.vertexCount;++i) {
            auto& b=out[i/length];
            const float a[3]={v[i].x*h.posScale[0]+h.posOffset[0],v[i].y*h.posScale[1]+h.posOffset[1],v[i].z*h.posScale[2]+h.posOffset[2]};
            for (int k=0;k<3;++k) {
                if (i%length==0) b.lo[k]=b.hi[k]=a[k];
                else { b.lo[k]=std::min(b.lo[k],a[k]); b.hi[k]=std::max(b.hi[k],a[k]); }
            }
        }
    }
};
}
