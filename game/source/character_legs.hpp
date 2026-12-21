#pragma once
#include "../../common/w3d_character.h"
#include <algorithm>
#include <cmath>

// Legacy and patched Undead female meshes may carry trousers in group 11
// instead of group 13. Select an alternative only when the model itself
// supplies nondegenerate upper-leg atlas triangles missing from the selection.
// Never enable both competing trousers meshes or override an authored robe.
namespace character_legs {
inline uint16_t repair(const W3dCreatureHeader& h, const uint8_t* blob, const W3dEquipGeo& eq,
                       uint16_t* selected, uint16_t& count, unsigned cap) {
    if (eq.robe || !blob) return 0;
    const auto* subs=reinterpret_cast<const W3dSkinSubmesh*>(blob+h.offSubmeshes);
    const auto* verts=reinterpret_cast<const W3dSkinVertex*>(blob+h.offVertices);
    const auto* indices=reinterpret_cast<const uint16_t*>(blob+h.offIndices);
    const auto* textures=reinterpret_cast<const W3dCreatureTex*>(blob+h.offTex);
    // Measure real triangle area in each half of the upper-leg atlas; use
    // LOD0, not IDs alone or vertex counts (which include palette duplicates).
    struct Coverage {float side[2]{};};
    Coverage current{},group11[100]{};
    auto accumulate=[&](Coverage& out,const W3dSkinSubmesh& sm){
        if(sm.texSlot>=h.texCount || textures[sm.texSlot].kind!=W3D_CTEX_BODY) return;
        if(uint64_t(sm.firstIndex)+sm.indexCount>h.indexCount)return;
        for(uint32_t i=0;i+2<sm.indexCount;i+=3) {
            const uint16_t a=indices[sm.firstIndex+i], b=indices[sm.firstIndex+i+1], c=indices[sm.firstIndex+i+2];
            if(a>=h.vertexCount||b>=h.vertexCount||c>=h.vertexCount)continue;
            const auto& u=verts[a];const auto& v=verts[b];const auto& w=verts[c];
            const float tu=(float(u.u)+v.u+w.u)/3*W3D_MODEL_UV_SCALE;
            const float tv=(float(u.v)+v.v+w.v)/3*W3D_MODEL_UV_SCALE;
            if(tu<0.5f||tu>1||tv<0.375f||tv>0.625f)continue;
            const float ax=(float(v.x)-u.x)*h.posScale[0],ay=(float(v.y)-u.y)*h.posScale[1],az=(float(v.z)-u.z)*h.posScale[2];
            const float bx=(float(w.x)-u.x)*h.posScale[0],by=(float(w.y)-u.y)*h.posScale[1],bz=(float(w.z)-u.z)*h.posScale[2];
            const float area=std::hypot(std::hypot(ay*bz-az*by,az*bx-ax*bz),ax*by-ay*bx);
            const float lateral=(float(u.y)+v.y+w.y)/3*h.posScale[1]+h.posOffset[1];
            if(std::isfinite(area))out.side[lateral>=0]+=area;
        }
    };
    for(uint32_t i=0;i<h.submeshCount;++i){
        const auto& sm=subs[i];
        if(w3d_geoset_has(selected,count,sm.geoset))accumulate(current,sm);
        if(sm.geoset/100==11 && sm.geoset%100)accumulate(group11[sm.geoset%100],sm);
    }
    unsigned best=0;
    float bestScore=0;
    for(unsigned i=1;i<100;++i){
        const auto& c=group11[i];
        // Both legs must be represented and at least one must be substantially
        // missing in the chosen mesh; a tiny detail cannot replace trousers.
        if(c.side[0]<0.001f||c.side[1]<0.001f)continue;
        if(current.side[0]>=c.side[0]*0.25f && current.side[1]>=c.side[1]*0.25f)continue;
        const float score=c.side[0]+c.side[1];
        if(i==unsigned(1+eq.legs)){best=i;break;}
        if(score>bestScore){best=i;bestScore=score;}
    }
    if(!best)return 0;
    unsigned n=0;
    for(unsigned i=0;i<count;++i)if(selected[i]/100!=13&&selected[i]/100!=11)selected[n++]=selected[i];
    if(n>=cap)return 0;
    const uint16_t id=uint16_t(1100+best);
    selected[n++]=id;std::sort(selected,selected+n);count=uint16_t(n);
    return id;
}
}
