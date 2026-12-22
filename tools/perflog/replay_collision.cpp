// Replay a static collision tile saved by .dbg collisiondump.
// Build: c++ -std=c++20 -O2 tools/perflog/replay_collision.cpp -o replay_collision
// Use: replay_collision collision_probe.w3dp feetX feetY feetZ wantedX wantedY
// Coordinates are the render-space values from perf_events.txt.
#include "../../common/w3d_collision.h"
#include "../../common/w3d_collision_integrity.h"
#include "../../common/w3d_pack_reader.hpp"
#include "../../game/source/terrain_sweep.hpp"
#include <cstdlib>

int main(int argc,char** argv) {
    if(argc!=7) {
        std::fprintf(stderr,"usage: %s capture.w3dp x y z targetX targetY\n",argv[0]);
        return 2;
    }
    float a[5]{};
    for(int i=0;i<5;++i) {
        char* end=nullptr;
        a[i]=std::strtof(argv[i+2],&end);
        if(end==argv[i+2]||*end||!std::isfinite(a[i])) return 2;
    }
    std::vector<W3dEntry> entries;
    W3dPackInfo info{};char err[256]{};
    if(!readPackIndex(argv[1],entries,&info,err,sizeof err)) {
        std::fprintf(stderr,"%s\n",err);return 2;
    }
    std::vector<uint8_t> coll,ground;
    auto closeFile=[](FILE* file){std::fclose(file);};
    std::unique_ptr<FILE,decltype(closeFile)> f(std::fopen(argv[1],"rb"),closeFile);
    if(!f)return 2;
    uint32_t tile=UINT32_MAX;
    for(const auto& e:entries) {
        auto* bytes=e.type==W3D_ENTRY_COLLISION?&coll:e.type==W3D_ENTRY_GROUND?&ground:nullptr;
        if(!bytes)continue;
        if(!bytes->empty()||e.size>64u*1024u*1024u||(tile!=UINT32_MAX&&tile!=e.id))return 2;
        tile=e.id;bytes->resize(e.size);
        if(std::fseek(f.get(),e.offset,SEEK_SET)||std::fread(bytes->data(),1,e.size,f.get())!=e.size)return 2;
        auto error=e.type==W3D_ENTRY_COLLISION?w3d_integrity::collision(bytes->data(),e.size,e.id):
            w3d_integrity::ground(bytes->data(),e.size,e.id);
        if(error!=w3d_integrity::Error::None){std::fprintf(stderr,"invalid geometry: %u\n",unsigned(error));return 2;}
    }
    if(coll.empty())return 2;
    const auto* c=coll.data();const auto* g=ground.empty()?nullptr:ground.data();
    const auto& h=*reinterpret_cast<const W3dCollHeader*>(c);
    for(int i:{0,3})if(a[i]-h.origin[0]<0||a[i]-h.origin[0]>W3D_GROUND_TILE_SIZE||
                      a[i+1]-h.origin[1]<0||a[i+1]-h.origin[1]>W3D_GROUND_TILE_SIZE) {
        std::fprintf(stderr,"request leaves captured tile\n");return 2;
    }
    if(std::hypot(a[3]-a[0],a[4]-a[1])>8)return 2;
    float x=a[3],y=a[4];W3dWallMoveTrace trace;
    const bool wall=w3d_collide_move(&c,1,a[0],a[1],a[2],&x,&y,0.35f,0,&trace)!=0;
    std::printf("wall=%d endpoint %.4f %.4f candidates=%u expanded=%d exhausted=%d\n",
                wall,x,y,trace.candidates,trace.expanded,trace.exhausted);
    float bz=0,az=0;
    for(int i=0;i<=8;++i){
        const float t=i/8.0f,px=a[0]+(a[3]-a[0])*t,py=a[1]+(a[4]-a[1])*t;
        const int hits=w3d_coll_query(c,px,py,a[2]+1.5f,&bz,&az);
        W3dGroundHit gh{};bool terrain=g&&w3d_ground_at(g,px,py,&gh);
        std::printf("t=%.3f %.4f %.4f below=%d %.4f above=%d %.4f terrain=%d %.4f hole=%d\n",
                    t,px,py,!!(hits&1),bz,!!(hits&2),az,terrain,gh.z,gh.hole);
    }
    using namespace terrain_sweep;
    Point p{a[0],a[1],a[2]+1.5f},q{a[3],a[4],a[2]+1.5f};
    Coverage coverage;unsigned work=0;
    auto visit=[&](Point u,Point v,Point w,bool,bool){support(p,q,u,v,w,coverage);};
    const bool complete=(!g||visitGround(g,p,q,work,visit))&&visitColl(c,p,q,work,visit)&&coverage.complete;
    std::printf("exact static floor corridor=%s (%u faces examined)\n",!complete?"unavailable":coverage.covered()?"covered":"gap",work);
    return 0;
}
