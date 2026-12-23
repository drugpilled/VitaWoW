#include "../source/character_legs.hpp"
#include "../source/npc_grounding.hpp"
#include "../../net/offline/companion_formation.hpp"
#include <cstdio>
#include <cstddef>
struct Fixture {
    W3dCreatureHeader h{};
    W3dCreatureTex tex{W3D_CTEX_BODY,0,0,0};
    W3dSkinSubmesh sub[2]{};
    W3dSkinVertex v[6]{};
    uint16_t ix[12]{0,1,2,3,4,5,0,1,2,3,4,5};
    Fixture(){
        h.offTex=offsetof(Fixture,tex);h.offSubmeshes=offsetof(Fixture,sub);
        h.offVertices=offsetof(Fixture,v);h.offIndices=offsetof(Fixture,ix);
        h.texCount=1;h.submeshCount=2;h.vertexCount=6;h.indexCount=12;
        h.posScale[0]=h.posScale[1]=h.posScale[2]=0.01f;
        sub[0].geoset=1101;sub[0].indexCount=6;
        sub[1].geoset=1301;sub[1].firstIndex=6;sub[1].indexCount=0;
        for(int i=0;i<6;++i){v[i].u=3072;v[i].v=2048;v[i].y=i<3?-20:20;}
        v[1].x=v[4].x=20;v[2].z=v[5].z=30;
    }
};
int main(){
    unsigned count=0,failed=0;
    auto check=[&](bool ok,const char* msg){++count;if(!ok){++failed;std::printf("FAIL %s\n",msg);}};
    Fixture f;W3dEquipGeo eq{};
    auto repair=[&](uint16_t* ids,uint16_t& n){return character_legs::repair(f.h,reinterpret_cast<const uint8_t*>(&f),eq,ids,n,24);};
    uint16_t ids[24]={0,501,1301};uint16_t n=3;
    check(repair(ids,n)==1101&&n==3&&ids[2]==1101,"empty selected group 13 replaced by real upper-leg group 11");
    ids[2]=1301;f.sub[1].indexCount=6;
    check(repair(ids,n)==1101&&ids[2]==1101,"group 11 trousers win deterministically; no overlapping pants");
    ids[2]=1301;f.sub[1].indexCount=0;eq.robe=1;
    check(repair(ids,n)==1101&&n==4,"empty robe kilt gains trousers underneath");
    n=3;ids[2]=1301;f.sub[1].indexCount=6;
    check(repair(ids,n)==0&&n==3,"robe kilt with geometry is not overridden");
    f.sub[1].indexCount=0;
    eq.robe=0;f.sub[0].indexCount=3;
    check(repair(ids,n)==0,"one-sided mesh is not a full leg replacement");
    f.sub[0].indexCount=6;n=2;
    check(repair(ids,n)==1101&&n==3,"model without group 13 recovers upper legs");
    float z=0;
    check(npc_grounding::target(12,10,true,true,z)&&z==10,"floating stationary spawn grounds");
    check(npc_grounding::target(16,10,true,true,z)&&z==10,"bounded larger mismatch grounds");
    check(!npc_grounding::target(17,10,true,true,z),"distant floor does not pull NPC down a storey");
    check(!npc_grounding::target(10,11,true,true,z),"overhead floor remains excluded");
    check(!npc_grounding::target(12,10,false,true,z),"unverified support is not used");
    check(npc_grounding::target(20,10,true,false,z)&&z==10,"walking NPC follows slope");
    // Still rescue: server Z under the terrain, narrow query found a lower floor.
    check(npc_grounding::stillRescue(10,7,true,11,true,false,z)&&z==11,"terrain above server Z rescues sunk stationary guard");
    check(npc_grounding::stillRescue(10,0,false,11.5f,true,false,z)&&z==11.5f,"missing low floor still rescues to terrain");
    check(npc_grounding::stillRescue(10,7,true,11,true,true,z)&&z==11,"deck above server Z rescues over far-below floor");
    check(!npc_grounding::stillRescue(10,9,true,11,true,false,z),"nearby low floor is the real ground, no rescue");
    check(!npc_grounding::stillRescue(10,7,true,12,true,false,z),"terrain a storey up does not rescue");
    check(!npc_grounding::stillRescue(10,7,true,10.5f,true,false,z),"terrain inside the narrow query needs no rescue");
    check(!npc_grounding::stillRescue(10,7,true,11,false,false,z),"unverified terrain does not rescue");
    float back=0,side=0;
    w3n::offline::tankFollowOffsets(false,back,side);
    check(back==0&&side==-4.5f,"idle tank to the right");
    w3n::offline::tankFollowOffsets(true,back,side);
    check(back==-4.5f&&side==0,"moving tank leads");
    check(w3n::offline::tankFollowChanged(true,false,0,0),"stopping invalidates formation even without displacement");
    check(w3n::offline::tankFollowChanged(false,true,0,0),"moving again invalidates idle formation");
    check(w3n::offline::tankFollowChanged(false,false,0,1.0f),"stationary turn reanchors right slot");
    check(!w3n::offline::tankFollowChanged(false,false,0,0.1f),"small turns do not cause jitter");
    // Mounted NPCs ground like unmounted ones (mountDisplay is not an input):
    // only airborne/transport/seated states are excluded.
    check(npc_grounding::eligible(false,false,false,false,false,false,0),"mounted NPC is grounded");
    check(npc_grounding::eligible(false,false,false,false,false,false,1),"sitting rider is grounded");
    check(!npc_grounding::eligible(true,false,false,false,false,false,0),"carried unit excluded");
    check(!npc_grounding::eligible(false,true,false,false,false,false,0),"taxi flight excluded");
    check(!npc_grounding::eligible(false,false,true,false,false,false,0),"flying/hover/transport flags excluded");
    check(!npc_grounding::eligible(false,false,false,true,false,false,0),"smooth spline path excluded");
    check(!npc_grounding::eligible(false,false,false,false,true,false,0),"swimming excluded");
    check(!npc_grounding::eligible(false,false,false,false,false,true,0),"flying excluded");
    check(!npc_grounding::eligible(false,false,false,false,false,false,3),"sleeping stand state excluded");
    check(npc_grounding::eligible(false,false,false,false,false,false,7),"dead stand state grounds like a corpse");
    std::printf("Character grounding: %u checks, %u failures\n",count,failed);
    return failed!=0;
}
