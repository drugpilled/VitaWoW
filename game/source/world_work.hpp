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
    std::vector<uint32_t> floor, trees, emitters;
    template<class Instances> void build(const Instances& v) {
        floor.clear(); trees.clear(); emitters.clear();
        for (uint32_t i=0; i<v.size(); ++i) {
            const auto& in=v[i];
            const auto* m=in.model;
            if (!m) continue;
            if (m->fx) emitters.push_back(i);
            if (m->building) floor.push_back(i);
            if (!m->building && m->cutout && m->h &&
                (m->h->bmax[2]-m->h->bmin[2])*in.scale>=2.5f) trees.push_back(i);
        }
    }
};
}
