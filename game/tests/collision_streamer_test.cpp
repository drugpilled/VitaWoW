#include "../source/npc_grounding.hpp"
// Real streamer worker/publication test: no player save or external assets.
#include "../source/world.h"
#include "../source/terrain_guard.hpp"
#include "../source/hlod.hpp"
#include "../source/io_buffer.hpp"
#include "../../common/w3d_hlod.h"
#include "collision_fixtures.hpp"
#include "../../common/w3d_pack_reader.hpp"
#include <chrono>
#include <thread>
#include <fstream>
#include <string>
#include <cstdio>
#include <cstdlib>
#include <limits>

void pcTestIoDelay(int, uint32_t, uint32_t) {}
size_t stubLinearUsed();
size_t stubTexturesLive();

using namespace std::chrono;
static int checks=0,failures=0;
static void check(const char* label,bool ok) {
    ++checks;
    if (!ok) { ++failures; std::printf("FAIL %s\n",label); }
}
static const float cam[3]={100,100,10}, farCam[3]={2000,2000,10};
static bool ready() { return streamerCollisionReadyAt(cam[0],cam[1]); }
static void frame(const float* p=cam) {
    streamerUpdate(p,300);
    streamerEndFrame();
    std::this_thread::sleep_for(milliseconds(2));
}
template<class Pred> static bool until(Pred pred,int ms=3000) {
    auto end=steady_clock::now()+milliseconds(ms);
    do { frame(); if(pred()) return true; } while(steady_clock::now()<end);
    return false;
}
static void writePack(const std::string& path,uint32_t corrupt=0,bool legacy=false,bool visualTexture=false,bool seams=false,int supportMode=0,int objectMode=0) {
    auto t=terrainFixture(legacy),g=groundFixture(),c=collFixture(),l=liquidFixture();
    // The fallback terrain spans the whole tile, while the exact ground
    // and COLL offer independent support surfaces at 0 and 10 yd.
    auto& h=at<W3dTerrainHeader>(t);
    h.origin[2]=0;
    h.posScale[0]=h.posScale[1]=kTileSize/32767.0f;
    auto* v=&at<W3dTerrainVertex>(t,h.offVertices);
    v[1].x=v[2].x=32767; v[2].y=v[3].y=32767;
    at<W3dGroundHeader>(g).origin[2]=0;
    if (supportMode==5 || supportMode==6 || supportMode==7 || supportMode==8 || supportMode==9) {
        // An underground room: the ADT surface is far above the WMO floor.
        h.origin[2]=100;
        at<W3dGroundHeader>(g).origin[2]=100;
    }
    for(int i=0;i<256;++i) at<W3dGroundChunk>(g,sizeof(W3dGroundHeader)+i*sizeof(W3dGroundChunk)).flags=W3D_GROUND_CHUNK_PRESENT;
    // Overlapping lower and upper building floors: the first triangle covers
    // a small area near (3,3) and is two yards above the larger triangle.
    auto& upper=at<W3dCollTri>(c,at<W3dCollHeader>(c).offTris);
    upper.z[0]=upper.z[1]=upper.z[2]=200;
    if(supportMode==1 || supportMode==4) for(int i=0;i<256;++i) at<W3dGroundChunk>(g,sizeof(W3dGroundHeader)+i*sizeof(W3dGroundChunk)).holes=0xffff;
    if(supportMode==4 || supportMode==6 || supportMode==7 || supportMode==8 || supportMode==9) {
        // Two genuine disconnected floor patches about 4 yd apart,
        // above an authored terrain hole; both endpoint heights are valid.
        auto& second=at<W3dCollTri>(c,at<W3dCollHeader>(c).offTris+sizeof(W3dCollTri));
        upper={}; second={};
        upper.x[1]=246; upper.y[2]=246;
        second.x[0]=492; second.x[1]=738; second.x[2]=492; second.y[2]=246;
        if(supportMode==6 || supportMode==7) {
            // Two independently exported triangles at a room threshold
            // with a small gap between their edges at y=0.05.
            const uint16_t edge=supportMode==7?264:256;
            second.x[0]=edge; second.x[1]=edge+246; second.x[2]=edge;
        }
        if(supportMode==8 || supportMode==9) {
            // Synthetic model of the logged failure: adjacent, quantized
            // floor edges with an ordinary 0.39 yd step down. Mode 9 opens
            // a wider gap to verify that the step exception stays microscopic.
            upper.x[0]=upper.x[1]=246;upper.x[2]=0;
            upper.y[0]=upper.y[2]=0;upper.y[1]=246;
            const uint16_t edge=supportMode==8?247:270;
            second.x[0]=second.x[2]=edge;second.x[1]=edge+246;
            second.z[0]=second.z[1]=second.z[2]=-39;
        }
        // Both patches only overlap the first grid cell.
        auto& h=at<W3dCollHeader>(c);
        h.indexCount=2;
        auto* starts=&at<uint32_t>(c,h.offCells);
        for(int i=1;i<=4;++i) starts[i]=2;
    }
    if(supportMode==10 || supportMode==11) {   // a 45 degree ramp: z = 10 + x over (0,0) (40,0) (0,40)
        upper={};
        upper.x[1]=uint16_t(40/W3D_COLL_XY_SCALE);upper.y[2]=uint16_t(40/W3D_COLL_XY_SCALE);
        upper.z[1]=4000;
    }
    if(supportMode==11) {   // ...over flat terrain at jumping feet height (z 14.18 under the ramp)
        for(int i=0;i<256;++i) {
            auto& ch=at<W3dGroundChunk>(g,sizeof(W3dGroundHeader)+i*sizeof(W3dGroundChunk));
            for(int k=0;k<145;++k) ch.h[k]=1418;
        }
    }
    if(supportMode==2) at<W3dGroundChunk>(g,sizeof(W3dGroundHeader)+255*sizeof(W3dGroundChunk)).flags=0;
    if(corrupt==W3D_ENTRY_COLLISION) at<W3dCollHeader>(c).offIndex=UINT32_MAX;
    if(corrupt==W3D_ENTRY_GROUND) at<W3dGroundHeader>(g).zScale=std::numeric_limits<float>::infinity();
    if(corrupt==W3D_ENTRY_TERRAIN) at<uint16_t>(t,h.offIndices)=65535;
    if(corrupt==W3D_ENTRY_LIQUID) at<W3dLiquidChunk>(l,at<W3dLiquidHeader>(l).offChunks).base=std::numeric_limits<float>::infinity();
    std::vector<uint8_t> b(sizeof(W3dPackHeader));
    std::vector<W3dEntry> index;
    auto add=[&](uint32_t type,const std::vector<uint8_t>& data,uint32_t entryId=id) {
        while(b.size()%4)b.push_back(0);
        index.push_back({type,entryId,uint32_t(b.size()),uint32_t(data.size())});
        b.insert(b.end(),data.begin(),data.end());
    };
    auto addTile=[&](uint32_t tx,uint32_t ty){
        auto tb=t,gb=g,cb=c,lb=l;
        const float x=(32.0f-ty-1.0f)*kTileSize,y=(32.0f-tx-1.0f)*kTileSize;
        auto& th=at<W3dTerrainHeader>(tb);th.tileX=tx;th.tileY=ty;th.origin[0]=x;th.origin[1]=y;
        auto& gh=at<W3dGroundHeader>(gb);gh.tileX=tx;gh.tileY=ty;gh.origin[0]=x;gh.origin[1]=y;
        auto& ch=at<W3dCollHeader>(cb);ch.tileX=tx;ch.tileY=ty;ch.origin[0]=x;ch.origin[1]=y;
        auto& lh=at<W3dLiquidHeader>(lb);lh.tileX=tx;lh.tileY=ty;lh.maxX=x+kTileSize;lh.maxY=y+kTileSize;
        const uint32_t tile=w3d_tile_id(tx,ty);
        add(W3D_ENTRY_TERRAIN,tb,tile);if(supportMode!=3)add(W3D_ENTRY_GROUND,gb,tile);add(W3D_ENTRY_COLLISION,cb,tile);add(W3D_ENTRY_LIQUID,lb,tile);
    };
    addTile(31,31);
    if(seams){addTile(31,32);addTile(32,31);addTile(32,32);addTile(28,28);}
    if(visualTexture) {
        std::vector<uint8_t> tex(W3D_TEX_DATA_OFFSET+128);
        auto& th=at<W3dTexHeader>(tex); th.width=th.height=8; th.format=W3D_TEX_RGB565;
        th.mipCount=1; th.dataSize=128;
        add(W3D_ENTRY_TEXTURE,tex,42);
    }
    if(objectMode){
        W3dObjWmoHeader header{};
        header.radius=2;header.collTriCount=2;
        header.bmin[0]=header.bmin[1]=-1;header.bmax[0]=header.bmax[1]=1;
        float tris[]={-1,-1,0, 1,-1,0, 1,1,0, -1,-1,0, 1,1,0,-1,1,0};
        if(objectMode==2)tris[0]=std::numeric_limits<float>::quiet_NaN();
        if(objectMode==3)header.collTriCount=UINT32_MAX;
        if(objectMode==4)header.radius=0.1f;
        std::vector<uint8_t> obj(sizeof header);
        append(obj,tris,18);at<W3dObjWmoHeader>(obj)=header;
        add(W3D_ENTRY_OBJWMO,obj,0x80000001u);
    }
    uint32_t offset=append(b,index.data(),index.size());
    at<W3dPackHeader>(b)={W3DP_MAGIC,W3DP_VERSION,uint32_t(index.size()),offset};
    std::ofstream f(path,std::ios::binary);
    f.write(reinterpret_cast<const char*>(b.data()),b.size());
}
static bool start(PackIndex& idx,const std::string& path) {
    char err[256]{};
    if(!idx.open(path.c_str(),err,sizeof err)||!streamerInit(&idx,err,sizeof err)) {
        std::fprintf(stderr,"init %s\n",err); return false;
    }
    return true;
}
static void stop() {
    streamerTestCollisionFaults(0,0,0,0);
    streamerTestCollisionNormalAllocFail(false);
    streamerShutdown();
    check("all linear buffers freed",stubLinearUsed()==0);
    check("all textures freed",stubTexturesLive()==0);
}

// Optional replay of a user's local diagnostic capture. Supply the log's
// blocked start and endpoint; never add the captured data to the repository.
static int replayCapture(const char* dir,const char* capture,const float* pos) {
    std::vector<W3dEntry> entries;
    W3dPackInfo info{};char err[256]{};
    if(!readPackIndex(capture,entries,&info,err,sizeof err))return 2;
    std::ifstream input(capture,std::ios::binary);
    std::vector<uint8_t> pack(sizeof(W3dPackHeader));
    std::vector<W3dEntry> index;
    uint32_t tile=UINT32_MAX;
    for(const auto& e:entries) {
        if(e.type!=W3D_ENTRY_COLLISION&&e.type!=W3D_ENTRY_GROUND)continue;
        if(e.size>64u*1024u*1024u||(tile!=UINT32_MAX&&tile!=e.id))return 2;
        tile=e.id;
        std::vector<uint8_t> bytes(e.size);
        input.seekg(e.offset);
        if(!input.read(reinterpret_cast<char*>(bytes.data()),e.size))return 2;
        const uint32_t off=append(pack,bytes.data(),bytes.size());
        index.push_back({e.type,e.id,off,e.size});
    }
    if(tile>=4096)return 2;
    // The renderer needs a TERR entry, but all floor/wall queries use the
    // captured real COLL/GRND. This quad is only a synthetic stream anchor.
    auto t=terrainFixture();
    auto& th=at<W3dTerrainHeader>(t);th.tileX=tile/64;th.tileY=tile%64;
    th.origin[0]=(31.0f-th.tileY)*kTileSize;th.origin[1]=(31.0f-th.tileX)*kTileSize;
    th.origin[2]=pos[2]+100;
    th.posScale[0]=th.posScale[1]=kTileSize/32767.0f;
    auto* v=&at<W3dTerrainVertex>(t,th.offVertices);
    v[1].x=v[2].x=32767;v[2].y=v[3].y=32767;
    uint32_t offset=append(pack,t.data(),t.size());
    index.push_back({W3D_ENTRY_TERRAIN,tile,offset,uint32_t(t.size())});
    const uint32_t indexOffset=append(pack,index.data(),index.size());
    at<W3dPackHeader>(pack)={W3DP_MAGIC,W3DP_VERSION,uint32_t(index.size()),indexOffset};
    const std::string path=std::string(dir)+"/capture-replay-temp.w3dp";
    {std::ofstream f(path,std::ios::binary);if(!f.write(reinterpret_cast<const char*>(pack.data()),pack.size()))return 2;}
    PackIndex idx;if(!start(idx,path))return 2;
    const auto end=steady_clock::now()+milliseconds(5000);
    while(steady_clock::now()<end&&!streamerCollisionReadyAt(pos[0],pos[1]))frame(pos);
    check("captured tile ready",streamerCollisionReadyAt(pos[0],pos[1]));
    float x=pos[3],y=pos[4],za=0,zb=0;bool ba=false,bb=false;
    check("captured movement has no wall",!streamerCollideMove(pos[0],pos[1],pos[2],&x,&y));
    check("captured start has real floor",streamerSupportBelow(pos[0],pos[1],pos[2]+kStepHeight,&za,&ba));
    check("captured endpoint has real floor",streamerSupportBelow(x,y,pos[2]+kStepHeight,&zb,&bb));
    std::printf("captured floor heights %.6f -> %.6f, strict coverage %d\n",za,zb,int(streamerSupportCorridor(pos[0],pos[1],x,y,pos[2]+kStepHeight)));
    const bool loggedAirborne=pos[2]>za+terrain_guard::landingTolerance;
    check("captured exact movement now walkable",streamerWalkSupportCorridor(pos[0],pos[1],x,y,pos[2],loggedAirborne,zb)==TerrainCoverage::Covered);
    check("captured reverse path now walkable",streamerWalkSupportCorridor(x,y,pos[0],pos[1],zb)==TerrainCoverage::Covered);
    check("captured airborne horizontal crossing now walkable",streamerWalkSupportCorridor(pos[0],pos[1],x,y,pos[2]+1,true,zb)==TerrainCoverage::Covered);
    // Walk through in tiny increments as well. A slow frame may finish
    // inside the quantization seam instead of on the far floor.
    float px=pos[0],py=pos[1],feet=za;bool slow=true;
    for(int i=1;i<=64&&slow;++i) {
        const float t=i/64.0f,nx=pos[0]+(x-pos[0])*t,ny=pos[1]+(y-pos[1])*t;
        float next=0;
        slow=streamerWalkSupportCorridor(px,py,nx,ny,feet)==TerrainCoverage::Covered &&
             streamerWalkSupport(nx,ny,feet,&next);
        if(slow){px=nx;py=ny;feet=next;}
    }
    check("captured slow walking crosses every sub-frame",slow);
    stop();std::remove(path.c_str());
    std::printf("Captured collision: %d checks, %d failures\n",checks,failures);
    return failures!=0;
}

// The far scenery finds no memory for its tiles (a Vita crash in build 2426): the game goes on without them, does not read
// the card again every frame, and has them once there is memory. With the heap nearly full it does not ask at all.
static void horizonMemory(const std::string& pack) {
    const std::string path=pack.substr(0,pack.size()-5)+".hlod";
    constexpr uint32_t kTiles=3,kTileBytes=1u<<20;
    W3dHlodHeader h{};
    h.magic=W3D_HLOD_MAGIC; h.version=W3D_HLOD_VERSION;
    h.tileCount=kTiles; h.tileTableOff=sizeof h;
    h.palW=h.palH=256; h.palBytes=256*256*2; h.palOff=sizeof h+kTiles*sizeof(W3dHlodTile);
    std::vector<uint8_t> file(h.palOff+h.palBytes+kTiles*kTileBytes);   // (zeros: a tile without blocks)
    std::memcpy(file.data(),&h,sizeof h);
    for(uint32_t i=0;i<kTiles;++i) {
        const W3dHlodTile t{31,31+(int32_t)i-1,h.palOff+h.palBytes+i*kTileBytes,kTileBytes};
        std::memcpy(file.data()+h.tileTableOff+i*sizeof t,&t,sizeof t);
    }
    std::ofstream(path,std::ios::binary).write((const char*)file.data(),(std::streamsize)file.size());
    check("horizon opens",hlod::load(pack.c_str(),0));
    RenderSettings rs;
    int asked=0;
    auto far=[&](int frames) {
        hlod::FrameInfo fi;
        for(int i=0;i<frames;++i) {
            frame();
            fi=hlod::frame(cam,2000,160,streamerReadyTiles(),rs);
            asked+=fi.read;
        }
        return fi.tiles;
    };
    if(streamerStats().heapFree<(8u<<20)) {
        check("no far tile is asked for with the heap nearly full",far(100)==0&&asked==0);
    } else {
        IoBuffer::refused=0; IoBuffer::noMemory=true;
        const uint32_t in=far(100);
        check("no memory: the far tiles are left out",in==0&&IoBuffer::refused>0);
        check("no memory: not asked again every frame",asked>=1&&asked<=3);
        IoBuffer::noMemory=false;
        check("the far tiles come in once there is memory",far(200)==kTiles);
    }
    hlod::unload();
    std::remove(path.c_str());
}

int main(int argc,char** argv) {
    if(argc==8) {
        float pos[5]{};
        for(int i=0;i<5;++i){char* end=nullptr;pos[i]=std::strtof(argv[i+3],&end);if(*end||!std::isfinite(pos[i]))return 2;}
        return replayCapture(argv[1],argv[2],pos);
    }
    if(argc!=2)return 2;
    std::string path=std::string(argv[1])+"/collision-fixture.w3dp";
    for(int mutation=0;mutation<3;++mutation) {
        writePack(path);
        std::fstream file(path,std::ios::binary|std::ios::in|std::ios::out);
        W3dPackHeader header{};
        file.read(reinterpret_cast<char*>(&header),sizeof header);
        if(mutation==0) {
            header.entryCount=UINT32_MAX;
            file.seekp(0); file.write(reinterpret_cast<char*>(&header),sizeof header);
        } else {
            W3dEntry entry{};
            file.seekg(header.indexOffset); file.read(reinterpret_cast<char*>(&entry),sizeof entry);
            if(mutation==1)entry.offset=UINT32_MAX; else entry.id=4096;
            file.seekp(header.indexOffset); file.write(reinterpret_cast<char*>(&entry),sizeof entry);
        }
        file.close();
        PackIndex invalid;char err[128]{};
        check("malformed pack index rejected before streaming",!invalid.open(path.c_str(),err,sizeof err));
    }
    writePack(path);
    {
        PackIndex idx;if(!start(idx,path))return 2;
        check("unpublished tile not ready",!ready());
        float support=0;bool building=false;
        check("unpublished floor never used for landing",!streamerSupportBelow(3,3,20,&support,&building));
        check("valid pack publishes collision",until(ready));
        horizonMemory(path);
        float z[8];uint16_t flags[8];
        check("validated floor actually queryable",streamerFloorsAt(cam[0],cam[1],8,z,flags)>0);
        check("upper layer selected when descending from above",streamerSupportBelow(3,3,13,&support,&building)&&building&&std::fabs(support-12)<0.02f);
        check("lower layer selected when below upper floor",streamerSupportBelow(3,3,11,&support,&building)&&building&&std::fabs(support-10)<0.02f);
        float grounded=0;
        bool verified=streamerSupportBelow(3,3,14.75f,&support,&building);
        check("floating NPC snaps to real upper floor, not lower storey",npc_grounding::target(14,support,verified,true,grounded)&&std::fabs(grounded-12)<0.02f);
        verified=streamerSupportBelow(3,3,10.75f,&support,&building);
        check("NPC below ceiling stays on lower floor",npc_grounding::target(10,support,verified,true,grounded)&&std::fabs(grounded-10)<0.02f);
        check("station query accepts loaded static floor",streamerStationarySupport(3,3,10,&support)&&std::fabs(support-10)<0.02f);
        check("station query rejects distant floor",!streamerStationarySupport(3,3,20,&support));
        check("exact terrain below both floors selected",streamerSupportBelow(3,3,9,&support,&building)&&!building&&std::fabs(support)<0.02f);
        check("terrain above the descent limit not used",!streamerSupportBelow(3,3,-1,&support,&building));
        check("arrival rejects nonfinite feet",!streamerArrivalSupport(3,3,std::numeric_limits<float>::infinity(),&support));
        check("airborne arrival verifies genuine support without snapping",streamerArrivalSupport(3,3,30,&support)&&std::fabs(support-12)<0.02f);
        check("arrival cannot use surface above step tolerance",!streamerArrivalSupport(3,3,-2,&support));
        check("exact terrain continuous support coverage",streamerSupportCorridor(3,3,4,3,9)==TerrainCoverage::Covered);
        const float a[3]={3,3,20},b[3]={4,3,0};
        TerrainSweepHit hit;
        check("earliest stacked floor crossed by real XYZ sweep",streamerFloorSweep(a,b,&hit)&&hit.found&&hit.building&&std::fabs(hit.z-12)<0.02f);
        check("nonfinite descent limit rejected",!streamerSupportBelow(3,3,std::numeric_limits<float>::infinity(),&support,&building));
        stop();
    }
    for(int supportMode : {1,2,3}) {
        writePack(path,0,false,false,false,supportMode);
        PackIndex idx;if(!start(idx,path))return 2;
        check("damaged support topology can still have valid static payload",until(ready));
        float support=0;bool building=false;
        check("hole, missing exact chunk or dummy terrain is never a landing floor",
              !streamerSupportBelow(3,3,9,&support,&building));
        check("real building floor remains valid despite terrain absence",
              streamerSupportBelow(3,3,11,&support,&building)&&building&&std::fabs(support-10)<0.02f);
        check("arrival rejects absent, hole or dummy support below building",
              !streamerArrivalSupport(3,3,5,&support));
        check("arrival still accepts real building support",
              streamerArrivalSupport(3,3,10,&support)&&std::fabs(support-10)<0.02f);
        if(supportMode==1) {
            bool floor=false,held=false;
            check("reproduced legacy walk-height membrane false positive",
                  streamerFloorHeight(3,3,5,&support,&floor,&held)&&!floor&&!held&&std::fabs(support)<0.02f);
        }
        stop();
    }
    writePack(path,0,false,false,false,5);
    {
        PackIndex idx;if(!start(idx,path))return 2;
        check("underground fixture publishes",until(ready));
        const std::string capture=path+".probe";
        check("debug capture only saves resident geometry",streamerDumpCollisionTile(3,3,capture.c_str()));
        std::vector<W3dEntry> probeEntries;
        W3dPackInfo probeInfo{};char probeError[128]{};
        check("collision capture has valid pack index",readPackIndex(capture.c_str(),probeEntries,&probeInfo,probeError,sizeof probeError));
        check("capture contains only collision and exact ground",probeEntries.size()==2 &&
              probeEntries[0].type==W3D_ENTRY_COLLISION && probeEntries[1].type==W3D_ENTRY_GROUND);
        float z=0;bool building=false,held=false;
        check("underground floor wins over terrain overhead",
              streamerSupportBelow(3,3,11,&z,&building)&&building&&std::fabs(z-10)<0.02f);
        check("underground walk height uses floor",
              streamerFloorHeight(3,3,10,&z,&building,&held)&&building&&!held&&std::fabs(z-10)<0.02f);
        check("underground corridor is continuously supported",
              streamerSupportCorridor(3,3,4,3,11.5f)==TerrainCoverage::Covered);
        float x=4,y=3;
        streamerSlopeMove(3,3,10,&x,&y);
        check("surface slope does not block underground movement",std::fabs(x-4)<0.01f&&std::fabs(y-3)<0.01f);
        stop();
    }
    writePack(path,0,false,false,false,6);
    {
        PackIndex idx;if(!start(idx,path))return 2;
        check("room joint fixture ready",until(ready));
        float z=0;bool building=false;
        check("strict floor has genuine gap",!streamerSupportBelow(2.02f,0.05f,11,&z,&building));
        check("grounded walker straddles narrow room joint",
              streamerWalkSupport(2.02f,0.05f,10,&z,&building)&&building&&std::fabs(z-10)<0.02f);
        check("strict movement coverage exposes room joint",
              streamerSupportCorridor(1.85f,0.05f,2.2f,0.05f,11.5f)==TerrainCoverage::Gap);
        check("room exit passes grounded coverage",
              streamerWalkSupportCorridor(1.85f,0.05f,2.2f,0.05f,10)==TerrainCoverage::Covered);
        check("room entry passes grounded coverage",
              streamerWalkSupportCorridor(2.2f,0.05f,1.85f,0.05f,10)==TerrainCoverage::Covered);
        check("arrival remains strict at room joint",!streamerArrivalSupport(2.02f,0.05f,10,&z));
        stop();
    }
    writePack(path,0,false,false,false,7);
    {
        PackIndex idx;if(!start(idx,path))return 2;
        check("wide room threshold fixture ready",until(ready));
        float z=0;bool building=false;
        check("room threshold start floor is real",streamerSupportBelow(1.94f,0.05f,11,&z,&building)&&building);
        check("room threshold end floor is real",streamerSupportBelow(2.174f,0.05f,11,&z,&building)&&building);
        check("strict coverage sees threshold crack",streamerSupportCorridor(1.94f,0.05f,2.174f,0.05f,11.5f)==TerrainCoverage::Gap);
        check("wall-free grounded 0.234 yd frame crosses bracketed joint",
              streamerWalkSupportCorridor(1.94f,0.05f,2.174f,0.05f,10)==TerrainCoverage::Covered);
        check("reverse frame crosses bracketed joint",
              streamerWalkSupportCorridor(2.174f,0.05f,1.94f,0.05f,10)==TerrainCoverage::Covered);
        check("airborne frame crosses verified short joint",
              streamerWalkSupportCorridor(1.94f,0.05f,2.174f,0.05f,11,true,10)==TerrainCoverage::Covered);
        stop();
    }
    for(int mode:{8,9}) {
        writePack(path,0,false,false,false,mode);
        PackIndex idx;if(!start(idx,path))return 2;
        check("stepped threshold fixture publishes",until(ready));
        const float left=246*W3D_COLL_XY_SCALE, right=(mode==8?247:270)*W3D_COLL_XY_SCALE;
        const float start=left-0.015f,end=right+0.015f;
        float floor=0;
        check("step seam strict query sees uncovered interval",streamerSupportCorridor(start,0.05f,end,0.05f,11.5f)==TerrainCoverage::Gap);
        check("only microscopic stepped seam is traversable downward",
              (streamerWalkSupportCorridor(start,0.05f,end,0.05f,10)==TerrainCoverage::Covered)==(mode==8));
        check("only microscopic stepped seam is traversable upward",
              (streamerWalkSupportCorridor(end,0.05f,start,0.05f,9.61f)==TerrainCoverage::Covered)==(mode==8));
        check("grounded point in microscopic seam maintains verified floor",
              (streamerWalkSupport((left+right)*0.5f,0.05f,10,&floor)&&std::fabs(floor-9.61f)<0.02f)==(mode==8));
        check("grazing step crossing respects physical rather than chord gap width",
              (streamerWalkSupportCorridor(start,0.05f,end,0.25f,10)==TerrainCoverage::Covered)==(mode==8));
        check("grazing step crossing works while airborne but not over wide stepped void",
              (streamerWalkSupportCorridor(start,0.05f,end,0.25f,11,true,10)==TerrainCoverage::Covered)==(mode==8));
        check("arrival remains strict inside microscopic gap",!streamerArrivalSupport((left+right)*0.5f,0.05f,10,&floor));
        stop();
    }
    writePack(path,0,false,false,false,4);
    {
        PackIndex idx;if(!start(idx,path))return 2;
        check("disconnected real floor fixture publishes",until(ready));
        auto support=[](float x,float y) {
            float z=0;bool building=false;
            return streamerSupportBelow(x,y,11,&z,&building)&&building&&std::fabs(z-10)<0.02f;
        };
        check("both ends of disconnected floor path supported",support(1,0.5f)&&support(5,0.5f));
        check("real streamer exposes void between floor patches",!support(3,0.5f));
        float z=0;
        check("actual arrival over disconnected floor void rejected",!streamerArrivalSupport(3,0.5f,10,&z));
        check("real streamer path rejects crossing disconnected floors",
              !terrain_guard::sampleSupportPath(1,0.5f,5,0.5f,support));
        check("continuous real floors reject disconnected chord",streamerSupportCorridor(1,0.5f,5,0.5f,11)==TerrainCoverage::Gap);
        check("walking never bridges wide unsupported gap",streamerWalkSupportCorridor(1,0.5f,5,0.5f,10)==TerrainCoverage::Gap);
        // Missing support stays a vertical concern. The production XY policy
        // must not use that result as permission to move.
        const auto free=terrain_guard::chooseWallStep(1,0.5f,3,0.5f,[&](float& x,float& y){
            streamerCollideMove(1,0.5f,10,&x,&y);return true;
        });
        check("wall-free missing floor cannot block horizontal movement",free.accepted&&free.x==3);
        const auto descent=terrain_guard::resolveDescent(10,0,-1,0.1f,0,false,false);
        check("unsupported destination cannot drop vertically",descent.held&&descent.z==10&&!descent.landed);

        check("one-sided ledge cannot provide phantom floor",!streamerWalkSupport(3,0.5f,10,&z));
        check("deck interval bridges only exact gap between station floors",streamerTransportSupportCorridor(1,0.5f,5,0.5f,11,0.1,0.8,true,9.4f)==TerrainCoverage::Covered);
        check("partial deck interval cannot bridge remaining gap",streamerTransportSupportCorridor(1,0.5f,5,0.5f,11,0.1,0.5,true,9.4f)==TerrainCoverage::Gap);
        check("continuous same floor chord covered",streamerSupportCorridor(0.5f,0.5f,1,0.5f,11)==TerrainCoverage::Covered);
        // The centre misses the edge of the first triangle, but the
        // walker's footprint still overlaps it.
        const float edgeA[3]={1.06f,1.06f,11},edgeB[3]={1.06f,1.06f,9};
        TerrainSweepHit edgeHit;
        check("centre misses the floor edge",streamerFloorSweep(edgeA,edgeB,&edgeHit)&&!edgeHit.found);
        check("footprint catches the floor edge without shifting the centre",
              streamerWalkerFloorSweep(edgeA,edgeB,&edgeHit)&&edgeHit.found&&edgeHit.building&&
              std::fabs(edgeHit.z-10)<0.02f&&std::fabs(edgeHit.x-1.06f)<0.01f&&std::fabs(edgeHit.y-1.06f)<0.01f);
        check("footprint retains nearby floor support",streamerWalkSupport(1.06f,1.06f,10,&z)&&std::fabs(z-10)<0.02f);
        const float a[3]={2.1f,0.5f,12},b[3]={5.5f,0.5f,9};
        TerrainSweepHit hit;
        check("actual floor crossed between XYZ endpoints",streamerFloorSweep(a,b,&hit)&&hit.found&&hit.building&&std::fabs(hit.z-10)<0.02f);
        check("ordinary supported movement on same floor still valid",
              terrain_guard::sampleSupportPath(0.5f,0.5f,1,0.5f,support));
        stop();
    }
    // Undercity's bridges: a ramp of 45 degrees, jumped up at walking and at mount speed.
    writePack(path,0,false,false,false,10);
    {
        PackIndex idx;if(!start(idx,path))return 2;
        check("ramp fixture ready",until(ready));
        float z=0;bool building=false;
        check("ramp floor",streamerSupportBelow(4,2,50,&z,&building)&&building&&std::fabs(z-14)<0.03f);
        for(float speed:{7.0f,11.2f,14.0f}) for(float dt:{1/60.0f,1/30.0f,1/15.0f}) {
            float p[3]={3,2,13},vz=7.9555473f;
            bool landed=false,under=false;
            for(int i=0;i<200&&p[0]<20&&!landed;++i) {
                vz=terrain_guard::applyGravity(vz,dt);
                const float to[3]={p[0]+speed*dt,p[1],p[2]+vz*dt};
                float land[3]={};
                if(vz>=0) landed=streamerRisingFloor(p,to,land,&building);
                else {
                    TerrainSweepHit hit;
                    landed=streamerWalkerFloorSweep(p,to,&hit)&&hit.found;
                    land[0]=hit.x;land[1]=hit.y;land[2]=hit.z;
                }
                std::memcpy(p,landed?land:to,sizeof p);
                under|=p[2]<p[0]+10-0.05f;
            }
            check("a jump up a ramp lands on it",landed&&!under);
        }
        // nothing to land on: straight up, down the ramp, and up beside it
        float land[3];
        const float a[3]={4,2,14},up[3]={4,2,14.2f},down[3]={3.8f,2,14.2f},c1[3]={20,40,14},c2[3]={20.4f,40,14.2f};
        check("a standing jump leaves the ramp",!streamerRisingFloor(a,up,land,&building));
        check("a jump down the ramp leaves it",!streamerRisingFloor(a,down,land,&building));
        check("a jump beside the ramp rises",!streamerRisingFloor(c1,c2,land,&building));
        const float u1[3]={4,2,12},u2[3]={4.4f,2,12.2f};
        check("a jump under the bridge stays under it",!streamerRisingFloor(u1,u2,land,&building));
        // Edge of the ramp: the centre is beside it (y<0), the footprint is on it. A centre-only
        // sweep missed this and the body entered the slope's edge, then dropped through.
        const float e1[3]={19.8f,20.2f,29.9f},e2[3]={20.2f,20.2f,30.1f};
        check("a jump at a ramp's edge lands on the footprint",streamerRisingFloor(e1,e2,land,&building)&&land[2]>=29.85f);
        // An unfinished sweep (here: a chord past the legal step, as at a seam whose collision is
        // still loading) is reported incomplete, never as clear air.
        const float l1[3]={3,2,13},l2[3]={12,2,13.2f};
        bool complete=true;
        check("an unfinished rising sweep says so",!streamerRisingFloor(l1,l2,land,&building,&complete)&&!complete);
        stop();
    }
    // A floor under the ramp's upper end must not become the landing: the feet cross the ramp
    // first, so they land on the ramp at the crossing, not underneath it at the destination.
    writePack(path,0,false,false,false,11);
    {
        PackIndex idx;if(!start(idx,path))return 2;
        check("ramp-over-floor fixture ready",until(ready));
        float land[3];bool building=false;
        const float a[3]={3,2,14},b[3]={6,2,14.2f};
        check("crossing a ramp lands on it, not on the floor under it",
              streamerRisingFloor(a,b,land,&building)&&land[0]<5.0f&&land[2]>=14.0f);
        stop();
    }
    for(int objectMode:{1,2,3,4}) {
        writePack(path,0,false,false,false,1,objectMode);
        PackIndex idx;if(!start(idx,path))return 2;
        check("dynamic fixture terrain publishes",until(ready));
        constexpr uint32_t did=0x80000001u;
        float pos[3]={20,20,15};
        streamerObjWmoTick(1000);
        const auto* w=streamerObjWmo(did,pos,1000);
        if(objectMode==1){
            check("valid OWMO collision loads",w!=nullptr);
            if(w){
                streamerObjWmoPlace(w,pos,0,1,25);
                float z=0;bool building=false;
                check("placed object supports exact floor",streamerSupportBelow(20,20,16,&z,&building)&&building&&std::fabs(z-15)<0.02f);
                check("moving carriage cannot masquerade as stationary support",!streamerStationarySupport(20,20,15,&z));
                check("stationary chord ignores moving object collision",streamerTransportSupportCorridor(19.5f,20,20.5f,20,16,1,0,true,14.4f)==TerrainCoverage::Gap);
                check("placed object provides continuous support",streamerSupportCorridor(19.5f,20,20.5f,20,16)==TerrainCoverage::Covered);
                const float a[3]={18.5f,20,18},b[3]={21.5f,20,12};
                TerrainSweepHit hit;
                check("continuous XYZ descent hits placed platform",streamerFloorSweep(a,b,&hit)&&hit.found&&std::fabs(hit.z-15)<0.02f);
                streamerObjWmoTick(1016);pos[0]=25;pos[2]=18;
                streamerObjWmoPlace(w,pos,1.5707963f,2,25);
                check("old platform pose no longer supports passenger",!streamerObjFloorOf(25,20,20,15,1,&z));
                check("current rotated scaled pose supplies floor",streamerObjFloorOf(25,25,20,18,1,&z)&&std::fabs(z-18)<0.02f);
                const float a2[3]={22,20,21},b2[3]={28,20,15};
                check("uncertain rotation or scale crossing conservatively held",!streamerFloorSweep(a2,b2,&hit));
                streamerObjWmoTick(1032);streamerObjWmoPlace(w,pos,1.5707963f,2,25);
                check("unchanged rotated pose permits exact sweep",streamerFloorSweep(a2,b2,&hit)&&hit.found&&std::fabs(hit.z-18)<0.02f);
                streamerObjWmoTick(1048);
                check("removed platform cannot supply stale floor",!streamerObjFloorOf(25,25,20,18,1,&z));
                float oldPos[3]={18,20,14},newPos[3]={22,20,16};
                streamerObjWmoPlace(w,oldPos,0,1,26);
                streamerObjWmoTick(1064);streamerObjWmoPlace(w,newPos,0,1,26);
                const float a3[3]={20,20,18},b3[3]={20,20,12};
                check("authoritative translation recognized",streamerMovingCollision());
                check("relative XYZ sweep catches translating floor crossed between poses",
                      streamerFloorSweep(a3,b3,&hit)&&hit.found&&std::fabs(hit.t-0.5f)<0.02f&&std::fabs(hit.x-22)<0.02f&&std::fabs(hit.z-16)<0.02f);
                const float a4[3]={20,20,15},b4[3]={20,20,15};
                check("moving platform catches stationary foot crossed by platform",
                      streamerFloorSweep(a4,b4,&hit)&&hit.found&&std::fabs(hit.z-16)<0.02f);
                streamerObjWmoTick(1080);
                check("removed moving platform cannot sweep from stale pose",!streamerMovingCollision()&&streamerFloorSweep(a3,b3,&hit)&&!hit.found);
            }
        }else{
            check("invalid OWMO never publishes",!w);
            streamerObjWmoUnavailable(did,pos,1);
            check("unknown dynamic floor blocks corridor",!streamerDynamicCorridorReady(19,20,21,20,0.35f));
            check("unknown dynamic floor blocks arrival",!streamerArrivalSupport(20,20,15,pos+2));
            check("malformed object quarantined",!streamerObjWmo(did,pos,10000));
            streamerObjWmoTick(10001);
            check("removed unavailable object clears hold",streamerDynamicCorridorReady(19,20,21,20,0.35f));
        }
        stop();
    }
    for(uint32_t kind:{W3D_ENTRY_COLLISION,W3D_ENTRY_GROUND,W3D_ENTRY_TERRAIN,W3D_ENTRY_LIQUID}) {
        writePack(path,kind);
        PackIndex idx;if(!start(idx,path))return 2;
        uint32_t before=streamerStats().integrityRejected;
        check("corruption reaches actual asynchronous rejection",until([&]{return streamerStats().integrityRejected>before;}));
        check("malformed asset cannot grant readiness",!ready());
        if(kind==W3D_ENTRY_COLLISION) {
            float z[8];uint16_t flags[8];
            check("bad COLL never published for query",streamerFloorsAt(cam[0],cam[1],8,z,flags)==0);
        }
        if(kind==W3D_ENTRY_LIQUID) {
            LiquidHere water{};
            check("bad LIQD never published for query",!streamerLiquidAt(cam[0],cam[1],cam[2],&water));
        }
        if(kind==W3D_ENTRY_TERRAIN) {
            float z=0;check("bad TERR never builds queryable heightfield",!streamerGroundHeight(cam[0],cam[1],&z));
        }
        for(int i=0;i<20;++i)frame(farCam);
        for(int i=0;i<120;++i)frame();
        check("quarantine survives tile eviction and reload",streamerStats().integrityRejected==before+1&&!ready());
        stop();
    }
    struct Fault { uint32_t read, alloc; };
    for(Fault fault: {Fault{W3D_ENTRY_TERRAIN,0},Fault{W3D_ENTRY_GROUND,0},Fault{W3D_ENTRY_COLLISION,0},
                      Fault{W3D_ENTRY_LIQUID,0},Fault{0,W3D_ENTRY_GROUND},Fault{0,W3D_ENTRY_COLLISION},Fault{0,W3D_ENTRY_LIQUID}}) {
        writePack(path);
        PackIndex idx;if(!start(idx,path))return 2;
        const uint32_t beforeRead=streamerStats().integrityReadFailed,beforeAlloc=streamerStats().integrityAllocFailed;
        streamerTestCollisionFaults(fault.read,fault.read?2:0,fault.alloc,fault.alloc?2:0);
        auto failed=[&](){return streamerStats().integrityReadFailed>beforeRead||streamerStats().integrityAllocFailed>beforeAlloc;};
        check("fault injected in real load path",until(failed));
        check("transient failure never grants readiness",!ready());
        auto then=steady_clock::now();
        check("loader retries and publishes without relocation",until(ready,4000));
        check("retry rate bounded by backoff",duration_cast<milliseconds>(steady_clock::now()-then).count()>=700);
        check("exactly two faults consumed",streamerStats().integrityReadFailed==beforeRead+(fault.read?2:0)&&
                                             streamerStats().integrityAllocFailed==beforeAlloc+(fault.alloc?2:0));
        stop();
    }
    // A far or stationary camera must never evict the player's protected tile,
    // and the same physics anchor can demand an initially absent tile.
    writePack(path);
    {
        PackIndex idx;if(!start(idx,path))return 2;
        streamerSetCollisionAnchor(cam);
        auto deadline=steady_clock::now()+seconds(3);
        while(!ready()&&steady_clock::now()<deadline)frame(farCam);
        check("feet request collision independently of camera",ready());
        check("player tile pinned",streamerStats().physicsPinnedTiles>=1);
        for(int i=0;i<80;++i)frame(farCam);
        check("camera displacement cannot evict pinned floor",ready());
        streamerSetCollisionAnchor(nullptr);
        for(int i=0;i<30;++i)frame(farCam);
        check("released anchor permits normal eviction",!ready());
        check("evicted tile can be republished",until(ready));
        check("invalid column cannot alias live tile",!streamerCollisionReadyAt(cam[0]-64*kTileSize,cam[1]+kTileSize));
        check("invalid row cannot alias live tile",!streamerCollisionReadyAt(cam[0],cam[1]+64*kTileSize));
        stop();
    }
    writePack(path,0,false,false,true);
    {
        PackIndex idx;if(!start(idx,path))return 2;
        const float feet[3]={0.1f,0.1f,10};
        streamerSetCollisionAnchor(feet);
        auto fourReady=[](){
            return streamerCollisionReadyAt(-1,-1)&&streamerCollisionReadyAt(-1,1)&&
                   streamerCollisionReadyAt(1,-1)&&streamerCollisionReadyAt(1,1);
        };
        auto deadline=steady_clock::now()+seconds(3);
        while(!fourReady()&&steady_clock::now()<deadline)frame(farCam);
        check("four-way seam prefetched while competing camera elsewhere",fourReady());
        for(int i=0;i<80;++i)frame(farCam);
        check("all four support/corridor tiles protected",fourReady()&&streamerStats().physicsPinnedTiles==4);
        float seamZ=0; bool seamBuilding=false;
        check("one-sided building ledge not extrapolated across tile boundary",
              streamerSupportBelow(0,3,11,&seamZ,&seamBuilding)&&!seamBuilding&&std::fabs(seamZ)<0.02f);
        check("building floor still valid on its own side of seam",
              streamerSupportBelow(0.01f,3,11,&seamZ,&seamBuilding)&&seamBuilding&&std::fabs(seamZ-10)<0.02f);
        stop();
    }
    // Force every conventional payload allocation to fail, not just a
    // simulated small heap. Only the four physics-interest tiles may use
    // the private reserve; a competing visual tile cannot consume it.
    writePack(path,0,false,false,true);
    {
        PackIndex idx;if(!start(idx,path))return 2;
        const float feet[3]={0.1f,0.1f,10};
        streamerSetCollisionAnchor(feet);
        const uint32_t hitsBefore=streamerStats().physicsReserveHits;
        check("bounded private reserve allocated",streamerStats().physicsReserveBytes>0&&streamerStats().physicsReserveBytes<=(8u<<20));
        streamerTestCollisionNormalAllocFail(true);
        auto allReady=[](){
            return streamerCollisionReadyAt(-1,-1)&&streamerCollisionReadyAt(-1,1)&&
                   streamerCollisionReadyAt(1,-1)&&streamerCollisionReadyAt(1,1);
        };
        auto deadline=steady_clock::now()+seconds(4);
        while(!allReady()&&steady_clock::now()<deadline) frame(farCam);
        check("all four protected tiles load despite normal allocation exhaustion",allReady());
        check("reserve covers ground liquid and collision for each protected tile",streamerStats().physicsReserveHits>=hitsBefore+12);
        check("competing camera tile denied private reserve",!streamerCollisionReadyAt(farCam[0],farCam[1]));
        uint32_t used=streamerStats().physicsReserveUsed;
        check("reserve use stays inside backing capacity",used>0&&used<=streamerStats().physicsReserveBytes);
        streamerSetCollisionAnchor(farCam);
        deadline=steady_clock::now()+seconds(4);
        while(!streamerCollisionReadyAt(farCam[0],farCam[1])&&steady_clock::now()<deadline)frame(cam);
        check("pin handoff reclaims reserve from visually retained old tiles",streamerCollisionReadyAt(farCam[0],farCam[1]));
        check("old four-tile allocation returned",streamerStats().physicsReserveUsed<used);
        // Repeated release and a map shutdown with pending reads must not
        // free a suballocation through malloc/linearFree.
        streamerSetCollisionAnchor(feet);
        frame(cam);
        stop();
    }
    writePack(path,0,false,true);
    {
        PackIndex idx;if(!start(idx,path))return 2;
        streamerSetCollisionAnchor(cam);
        auto deadline=steady_clock::now()+seconds(3);
        while(!ready()&&steady_clock::now()<deadline) {
            streamerUpdate(cam,300,true); // deliberately withhold GPU texture uploads
            streamerEndFrame();
            std::this_thread::sleep_for(milliseconds(2));
        }
        check("physics ready before visuals",ready()&&!streamerTileReadyAt(cam[0],cam[1]));
        check("visual uploads can complete independently",until([&]{return streamerTileReadyAt(cam[0],cam[1]);}));
        stop();
    }
    std::remove(path.c_str());
    std::printf("Collision streamer: %d checks, %d failures\n",checks,failures);
    return failures!=0;
}
