#include "world_work.hpp"
#include "local_lights.hpp"
#include "spellfx.hpp"
#include "hud.hpp"
#include <random>
#include <cassert>
#include <cstdio>

int main() {
    std::mt19937 rng(111);
    for (int n : {0,1,15,4096}) {
        std::vector<int> items;
        for (int i=0;i<n;++i) items.push_back(i*16+rng()%16);
        auto expected=items;
        std::stable_sort(expected.begin(), expected.end(), [](int a,int b){return a%16<b%16;});
        for (int pass=0;pass<2;++pass) {
            work::groupCells(items,[](int a){return a%16;});
            assert(items==expected);
        }
    }
    W3dModelHeader h{};
    h.bmax[2]=5;
    struct Model { bool building,vertexColors,cutout; W3dModelHeader* h; bool fx=false; };
    Model tree{false,false,true,&h,true}, floor{true,true,false,&h};
    struct Placement { Model* model; bool hasAuthoredLight; float scale; };
    Placement placements[]={{nullptr,false,1},{&tree,true,1},{&floor,true,1},{&tree,false,.49f},{&tree,true,.5f}};
    work::TileLists lists;
    lists.build(std::vector<Placement>(placements,placements+5));
    assert((lists.room==std::vector<uint32_t>{1,4}));
    assert((lists.trees==std::vector<uint32_t>{1,4}));
    assert((lists.floor==std::vector<uint32_t>{2}));

    assert((lists.emitters==std::vector<uint32_t>{1,3,4}));
    lists.build(std::vector<Placement>{placements[2]});
    assert(lists.emitters.empty());

    h.vertexCount=333;
    h.posScale[0]=.25f; h.posScale[1]=-.5f; h.posScale[2]=1;
    h.posOffset[0]=-14;
    std::vector<W3dModelVertex> vertices(h.vertexCount);
    for (unsigned i=0;i<h.vertexCount;++i) {
        auto& v=vertices[i]; v.x=i+rng()%12; v.y=rng()%30; v.z=rng()%12;
    }
    std::vector<work::FloorBlock> blocks;
    work::FloorBlock::build(blocks,vertices.data(),h);
    unsigned skipped=0;
    for (int x=-20;x<100;++x) {
        float p[]={float(x),-8,5};
        for (unsigned i=0;i<h.vertexCount;++i) {
            auto& v=vertices[i];
            if (!blocks[i/64].outside(p,4,-2,3)) continue;
            ++skipped;
            assert(fabsf(.25f*v.x-14-x)>4 || fabsf(-.5f*v.y+8)>4 || v.z<3 || v.z>8);
        }
    }
    assert(skipped>0);
    struct Blob {
        W3dLocalLightHeader h{1,67,0,5};
        W3dLocalLight lights[67]{};
        W3dLocalLightTileRef refs[5]{{1,0},{1,32},{1,66},{2,32},{2,63}};
    } blob;
    LocalLightCatalog catalog;
    assert(catalog.load((const uint8_t*)&blob,sizeof blob));
    auto active=[&] {
        std::vector<uint32_t> ids;
        catalog.eachActive([&](uint32_t id){ids.push_back(id);});
        return ids;
    };
    std::vector<uint32_t> a,b;
    catalog.attach(2,b); catalog.attach(1,a);
    assert((active()==std::vector<uint32_t>{0,32,63,66}));
    catalog.detach(a); assert(active()==b);
    catalog.detach(b); assert(active().empty());

    struct Data { W3dSpellFxHeader h{}; W3dSpellVisual visual{}; W3dSpellRef ref{}; } d;
    d.h.magic=W3D_SVFX_MAGIC;
    d.h.visualCount=d.h.spellCount=1;
    d.h.offVisuals=offsetof(Data,visual); d.h.offSpells=offsetof(Data,ref);
    sfx::Table t;
    for (unsigned id : {42,43}) {
        d.ref.spell=id; d.ref.speed=5;
        assert(t.load((const uint8_t*)&d,sizeof d));
        for (int k=0;k<3;++k) {
            float speed=0;
            assert(t.visualOf(id,&speed) && speed==5);
            assert(!t.visualOf(id^1,nullptr));
        }
    }
    ui::assets().open("/nonexistent");
    for (int limit=1;limit<130;++limit) for (int count : {1,1,2,10}) {
        std::string text="Quest "+std::to_string(count)+"/10", expected=text;
        while (expected.size()>1 && HudList::widthScaled(expected,.82f)>limit) expected.pop_back();
        assert(HudList::fitTracker(text,limit)==HudList::widthScaled(expected,.82f));
        assert(text==expected);
    }
    std::string label="ééé";
    HudList::fitTracker(label,1);
    assert(label=="é");
    printf("World, light, spell and tracker checks passed. %u/39960 vertex visits skipped in fixture.\n",skipped);
}
