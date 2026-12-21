#include "fx_order.hpp"
#include <algorithm>
#include <cassert>
#include <cstdio>
#include <random>

int main() {
    std::mt19937 random(123);
    int textures[8]{};
    fx::DrawOrder<720> order;
    std::vector<fx::Quad> quads;
    for (unsigned frame=0; frame<3000; ++frame) {
        quads.clear();
        const unsigned count=frame%751;
        for (unsigned i=0; i<count; ++i) {
            fx::Quad q{};
            q.color=i;
            q.tex=random()%4 ? &textures[random()%8] : nullptr;
            q.blend=(frame%5==0 || (frame%5!=1 && random()%2)) ? W3D_BLEND_ALPHA : W3D_BLEND_ADD;
            q.c[2]=frame%3 ? -float(random()%24) : float(int(random()%200001)-100000)/7.0f;
            if (i%17==0) q.c[2]=i%2 ? -0.0f : 0.0f;
            quads.push_back(q);
        }
        auto reference=quads;
        if (reference.size()>720) reference.resize(720);
        std::stable_sort(reference.begin(),reference.end(),[](const auto& a,const auto& b){
            if (a.blend!=b.blend) return a.blend==W3D_BLEND_ALPHA;
            if (a.blend==W3D_BLEND_ALPHA) return a.c[2]<b.c[2];
            return a.tex<b.tex;
        });
        order.build(quads);
        assert(quads.size()==reference.size());
        for (unsigned i=0;i<reference.size();++i) {
            assert(order.index[i]<quads.size());
            assert(quads[order.index[i]].color==reference[i].color);
        }
    }
    puts("3000 particle frames matched stable draw order");
}
