#include "../../common/w3d_collision_integrity.h"
#include "../source/collision_retry.hpp"
#include <cstdio>
#include <limits>
#include <vector>
#include <cstring>

#include "collision_fixtures.hpp"
int main() {
    int n=0,bad=0;
    auto check=[&](const char* label,bool ok){++n;if(!ok){++bad;std::printf("FAIL %s\n",label);}};
    const auto c=collFixture(),g=groundFixture(),t=terrainFixture(),l=liquidFixture();
    auto C=[&](auto& b){return collision(b.data(),b.size(),id);};
    auto G=[&](auto& b){return ground(b.data(),b.size(),id);};
    auto T=[&](auto& b){return terrain(b.data(),b.size(),id);};
    auto L=[&](auto& b){return liquid(b.data(),b.size(),id);};
    auto corrupt=[&](const char* label,auto fixture,auto validate,auto mutate) {
        mutate(fixture); check(label,validate(fixture)!=Error::None);
    };
    check("valid COLL",C(c)==Error::None); check("valid GRND",G(g)==Error::None); check("valid TERR",T(t)==Error::None);
    auto old=terrainFixture(true); check("legacy TERR header",T(old)==Error::None);
    check("wrong indexed tile",collision(c.data(),c.size(),id+1)==Error::Tile);
    check("null blob",collision(nullptr,c.size(),id)==Error::Header);
    check("unaligned blob",collision(c.data()+1,c.size()-1,id)==Error::Header);
    for(size_t len=0;len<c.size();++len) check("COLL all truncation offsets",collision(c.data(),len,id)!=Error::None);
    for(size_t len=0;len<t.size();++len) check("TERR all truncation offsets",terrain(t.data(),len,id)!=Error::None);
    check("GRND truncated",ground(g.data(),g.size()-1,id)!=Error::None);
    const float inf=std::numeric_limits<float>::infinity(),nan=std::numeric_limits<float>::quiet_NaN();
    corrupt("COLL NaN origin",c,C,[&](auto& b){at<W3dCollHeader>(b).origin[0]=nan;});
    corrupt("COLL inf scale",c,C,[&](auto& b){at<W3dCollHeader>(b).zScale=inf;});
    corrupt("COLL zero scale",c,C,[](auto& b){at<W3dCollHeader>(b).zScale=0;});
    corrupt("COLL zero grid",c,C,[](auto& b){at<W3dCollHeader>(b).gridN=0;});
    corrupt("COLL oversized grid",c,C,[](auto& b){at<W3dCollHeader>(b).gridN=UINT32_MAX;});
    corrupt("COLL overflowing range",c,C,[](auto& b){at<W3dCollHeader>(b).triCount=UINT32_MAX;});
    corrupt("COLL overlapping range",c,C,[](auto& b){auto& h=at<W3dCollHeader>(b);h.offTris=h.offIndex;});
    corrupt("COLL header overlap",c,C,[](auto& b){at<W3dCollHeader>(b).offCells=0;});
    corrupt("COLL unaligned offset",c,C,[](auto& b){++at<W3dCollHeader>(b).offIndex;});
    corrupt("COLL invalid triangle",c,C,[](auto& b){at<uint32_t>(b,at<W3dCollHeader>(b).offIndex)=2;});
    corrupt("COLL bogus first cell",c,C,[](auto& b){at<uint32_t>(b,at<W3dCollHeader>(b).offCells)=1;});
    corrupt("COLL nonmonotonic cells",c,C,[](auto& b){at<uint32_t>(b,at<W3dCollHeader>(b).offCells+8)=0;});
    corrupt("COLL index end",c,C,[](auto& b){at<uint32_t>(b,at<W3dCollHeader>(b).offCells+16)=6;});
    corrupt("COLL duplicate triangle reference",c,C,[](auto& b){at<uint32_t>(b,at<W3dCollHeader>(b).offIndex+4)=0;});
    corrupt("COLL wrong spatial cell",c,C,[](auto& b){at<uint32_t>(b,at<W3dCollHeader>(b).offIndex+16)=0;});
    corrupt("COLL omitted referenced cell",c,C,[](auto& b){auto& h=at<W3dCollHeader>(b);at<uint32_t>(b,h.offCells+8)=2;});
    corrupt("COLL unknown flags",c,C,[](auto& b){at<W3dCollTri>(b,at<W3dCollHeader>(b).offTris).flags=0x8000;});
    {   // stage 2a metadata sidecar + legacy header
        const auto cm=collMetaFixture(), cl=collLegacyFixture();
        check("valid COLL with metadata",C(cm)==Error::None);
        check("legacy COLL header (48 bytes, no metadata)",C(cl)==Error::None);
        check("metadata word 0",w3d_coll_meta_at(cm.data(),0)==w3d_coll_meta_pack(0x08,0xFF,3,W3D_COLL_META_BSP|W3D_COLL_META_INTERIOR));
        check("metadata fields",w3d_coll_meta_mopy(w3d_coll_meta_at(cm.data(),0))==0x08 &&
              w3d_coll_meta_material(w3d_coll_meta_at(cm.data(),0))==0xFF &&
              w3d_coll_meta_group(w3d_coll_meta_at(cm.data(),0))==3);
        check("legacy blob reports no metadata",w3d_coll_meta_at(cl.data(),0)==0 && w3d_coll_meta_at(cl.data(),1)==0);
        check("metadata out of range",w3d_coll_meta_at(cm.data(),2)==0);
        corrupt("COLL metadata version",cm,C,[](auto& b){at<W3dCollHeader>(b).metaVersion=99;});
        corrupt("COLL metadata range",cm,C,[](auto& b){at<W3dCollHeader>(b).offMeta=UINT32_MAX-3;});
        corrupt("COLL metadata overlap",cm,C,[](auto& b){auto& h=at<W3dCollHeader>(b);h.offMeta=h.offTris;});
        corrupt("COLL metadata without version",c,C,[](auto& b){at<W3dCollHeader>(b).offMeta=64;});
        {   // stage 2b floor-only flag: valid alone, never combined with wall/doodad
            auto cf=cm; at<W3dCollTri>(cf,at<W3dCollHeader>(cf).offTris).flags=W3D_COLL_FLOOR_ONLY;
            check("valid COLL with floor-only triangle",C(cf)==Error::None);
            check("floor-only counted",w3d_coll_meta_counts(cf.data()).floorOnly==1);
        }
        corrupt("COLL floor-only wall flag combo",cm,C,[](auto& b){
            at<W3dCollTri>(b,at<W3dCollHeader>(b).offTris).flags=uint16_t(W3D_COLL_WALL|W3D_COLL_FLOOR_ONLY);});
        corrupt("COLL floor-only doodad flag combo",cm,C,[](auto& b){
            at<W3dCollTri>(b,at<W3dCollHeader>(b).offTris).flags=uint16_t(W3D_COLL_M2|W3D_COLL_FLOOR_ONLY);});
    }
    corrupt("GRND wrong tile",g,G,[](auto& b){at<W3dGroundHeader>(b).tileY=30;});
    corrupt("GRND inf scale",g,G,[&](auto& b){at<W3dGroundHeader>(b).zScale=inf;});
    corrupt("GRND NaN height",g,G,[&](auto& b){at<W3dGroundHeader>(b).origin[2]=nan;});
    corrupt("GRND wrong chunk count",g,G,[](auto& b){at<W3dGroundHeader>(b).chunkCount=255;});
    corrupt("GRND empty",g,G,[](auto& b){at<W3dGroundChunk>(b,sizeof(W3dGroundHeader)).flags=0;});
    corrupt("GRND unknown flags",g,G,[](auto& b){at<W3dGroundChunk>(b,sizeof(W3dGroundHeader)).flags=2;});
    auto hole=g; at<W3dGroundChunk>(hole,sizeof(W3dGroundHeader)).holes=0xffff;
    check("GRND authored holes accepted",G(hole)==Error::None);
    check("valid LIQD",L(l)==Error::None);
    corrupt("LIQD wrong tile",l,L,[](auto& b){at<W3dLiquidHeader>(b).tileY=30;});
    corrupt("LIQD corrupt chunk offset",l,L,[](auto& b){at<W3dLiquidHeader>(b).offChunks=UINT32_MAX;});
    corrupt("LIQD invalid chunk reference",l,L,[](auto& b){at<uint16_t>(b,at<W3dLiquidHeader>(b).offChunkIndex)=2;});
    corrupt("LIQD nonfinite surface",l,L,[&](auto& b){at<W3dLiquidChunk>(b,at<W3dLiquidHeader>(b).offChunks).base=inf;});
    corrupt("LIQD bogus height range",l,L,[](auto& b){at<W3dLiquidChunk>(b,at<W3dLiquidHeader>(b).offChunks).offHeights=0x7ffffffe;});
    corrupt("LIQD overlapping height range",l,L,[](auto& b){auto& h=at<W3dLiquidHeader>(b);at<W3dLiquidChunk>(b,h.offChunks).offHeights=h.offChunkIndex;});
    auto before=g; at<W3dGroundHeader>(before).zScale=inf;
    check("reproduced old GRND validator false acceptance",w3d_ground_valid(before.data(),before.size()) && G(before)!=Error::None);
    corrupt("TERR NaN scale",t,T,[&](auto& b){at<W3dTerrainHeader>(b).posScale[0]=nan;});
    corrupt("TERR huge local coordinate",t,T,[](auto& b){at<W3dTerrainHeader>(b).posOffset[0]=1e8f;});
    corrupt("TERR vertex count overflow",t,T,[](auto& b){at<W3dTerrainHeader>(b).vertexCount=UINT32_MAX;});
    corrupt("TERR invalid vertex index",t,T,[](auto& b){at<uint16_t>(b,at<W3dTerrainHeader>(b).offIndices)=4;});
    corrupt("TERR batch range overflow",t,T,[](auto& b){at<W3dTerrainBatch>(b,at<W3dTerrainHeader>(b).offBatches).firstIndex[0]=UINT32_MAX;});
    corrupt("TERR overlapping sections",t,T,[](auto& b){auto& h=at<W3dTerrainHeader>(b);h.offVertices=h.offBatches;});
    corrupt("TERR texture index",t,T,[](auto& b){at<W3dTerrainBatch>(b,at<W3dTerrainHeader>(b).offBatches).tex0=1;});
    corrupt("TERR invalid third texture offset",t,T,[](auto& b){at<W3dTerrainHeader>(b).offTex2=UINT32_MAX;});

    terrain_guard::Retry retry;
    check("initial retry immediately allowed",retry.allowed(100));
    retry.fail(100,false);
    check("allocation failure backoff",!retry.allowed(349)&&retry.allowed(350));
    retry.fail(350,false);
    check("read failure doubles backoff",!retry.allowed(849)&&retry.allowed(850));
    for(int i=0;i<20;++i) retry.fail(1000,false);
    check("retry delay capped at 8 s",!retry.allowed(8999)&&retry.allowed(9000));
    retry.fail(9000,true);
    check("corrupt data quarantined",!retry.allowed(1000000));
    terrain_guard::Retry wrapped;
    wrapped.fail(UINT32_MAX-100,false);
    check("retry clock wraps safely",!wrapped.allowed(148)&&wrapped.allowed(149));
    wrapped={}; check("retry resets on publication/new map",wrapped.allowed(0));
    // Deterministic arbitrary bit corruption: never crash/perform out-of-bounds
    // reads over any validator. Some flips are valid geometry and rightly pass.
    uint32_t rng=0x90217u;
    for (int i=0;i<1500;++i) {
        auto b=(i%4==0?c:i%4==1?g:i%4==2?t:l);
        rng=rng*1664525u+1013904223u;
        b[rng%b.size()]^=uint8_t(1u<<(rng>>29));
        if(i%4==0) (void)C(b); else if(i%4==1) (void)G(b); else if(i%4==2) (void)T(b); else (void)L(b);
    }
    std::printf("Collision integrity: %d checks, %d failures, 1500 deterministic mutations\n",n,bad);
    return bad!=0;
}
