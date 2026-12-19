#include "../../game/source/local_lights.hpp"
#include "w3d_local_light.h"
#include <glm/gtc/matrix_transform.hpp>
#include "wmo_lights.hpp"
#include "w3d_doodad_light.h"
// A long tiled quad (WMO street): UVs far past the old +-8 limit must survive quantisation (per-model uvScale).
#include <cmath>
#include <cstdio>
#include <cstring>

#include "conv.h"
#include "wmo_colors.hpp"
#include "w3d_format.h"
#include "w3d_pack_reader.hpp"

using namespace w3d;

static int fails = 0;
#define CHECK(c, ...) do { if (!(c)) { ++fails; std::printf("FAIL: " __VA_ARGS__); std::printf("\n"); } } while (0)

static float decodedU(const std::vector<uint8_t>& blob, uint32_t vi, float* v) {
    W3dModelHeader h;
    std::memcpy(&h, blob.data(), sizeof h);
    W3dModelVertex q;
    std::memcpy(&q, blob.data() + h.offVertices + vi * sizeof q, sizeof q);
    *v = 1.0f - q.v * w3d_model_uv_scale((const W3dModelHeader*)blob.data());
    return q.u * w3d_model_uv_scale((const W3dModelHeader*)blob.data());
}

static void testColors() {
    for (bool colored : {false, true}) {
        ModelSource m;
        m.hasVertexColors = colored;
        m.verts = {{{0,0,0},{0,0,1},{0,0},{1,0,0,1}},
                   {{10,0,0},{0,0,1},{1,0},{0,1,0,0.5f}},
                   {{0,10,0},{0,0,1},{0,1},{0,0,1,0}}};
        ModelSource::Sub s{};
        s.texId = UINT32_MAX;
        s.flags = W3D_SUBF_BUILDING;
        s.idx = {0,1,2};
        m.subs.push_back(s);
        size_t tris = 0;
        auto blob = buildModelBlob(m, 1000, &tris);
        CHECK(!blob.empty(), "color blob missing");
        if (blob.empty()) continue;
        auto* h = reinterpret_cast<W3dModelHeader*>(blob.data());
        const auto* rgba = w3d_model_colors(blob.data(), (uint32_t)blob.size());
        CHECK((rgba != nullptr) == colored, "optional color stream");
        if (!rgba) continue;
        const auto* v = reinterpret_cast<const W3dModelVertex*>(blob.data() + h->offVertices);
        for (uint32_t i = 0; i < h->vertexCount; ++i) {
            int channel = v[i].x > 0 ? 1 : v[i].y > 0 ? 2 : 0;
            for (int k = 0; k < 3; ++k)
                CHECK(rgba[4*i+k] == (k == channel ? 255 : 0), "color follows optimized vertex");
            CHECK(rgba[4*i+3] == (channel == 0 ? 255 : channel == 1 ? 128 : 0), "authored alpha");
        }
        const uint32_t off = h->offVertexColors;
        CHECK(!w3d_model_colors(blob.data(), off + 1), "truncated color stream");
        h->offVertexColors = h->offVertices;
        CHECK(!w3d_model_colors(blob.data(), (uint32_t)blob.size()), "overlapping color stream");
        h->offVertexColors = off;
        h->offTexIds = W3D_MODEL_HDR_LODERR_END;
        CHECK(!w3d_model_colors(blob.data(), (uint32_t)blob.size()), "legacy header");
    }
}

static void testExtraction() {
    std::vector<uint8_t> b(88, 0);
    std::memcpy(b.data(), "PGOM", 4);
    b[4] = 80;
    std::memcpy(b.data()+76, "VCOM", 4);
    b[80] = 4;
    b[84] = 11; b[85] = 22; b[86] = 33; b[87] = 44;
    auto colors = groupVertexColors(b, 1);
    CHECK(colors.size() == 1, "MOCV extraction");
    if (colors.size() == 1)
        CHECK(colors[0][0] == 33 && colors[0][1] == 22 && colors[0][2] == 11 && colors[0][3] == 44, "BGRA conversion");
    CHECK(groupVertexColors(b, 2).empty(), "wrong vertex count");
    b[76] = 'X';
    CHECK(groupVertexColors(b, 1).empty(), "absent MOCV");
    b[76] = 'V'; b.pop_back(); b.pop_back(); b.pop_back(); b.pop_back();
    CHECK(groupVertexColors(b, 1).empty(), "truncated MOCV");
    b.insert(b.end(), {11, 22, 33, 44});   // whole again (88 bytes)
    { auto c = b; uint32_t big = 800; std::memcpy(c.data()+4, &big, 4);   // MOGP longer than its file, MOCV complete
      CHECK(groupVertexColors(c, 1).size() == 1, "MOGP longer than its file is clamped");
      c.pop_back();   // and the MOCV one byte short: the cut-off colour's missing byte reads 255
      auto col = groupVertexColors(c, 1);
      CHECK(col.size() == 1 && col[0][0] == 33 && col[0][1] == 22 && col[0][2] == 11 && col[0][3] == 255, "a MOCV one byte short keeps its colours");
      auto d = c; d.pop_back(); d.pop_back(); d.pop_back();
      CHECK(groupVertexColors(d, 1).empty(), "a MOCV four bytes short stays unreadable"); }
}

static void testRepairCutGroup() {
    std::vector<uint8_t> b(88, 0);
    std::memcpy(b.data(), "PGOM", 4);
    b[4] = 80;
    auto c = b; c.pop_back();
    CHECK(repairCutGroup(c) == 1 && c.size() == 88 && c.back() == 255, "one missing byte is padded");
    auto d = b; d.resize(84);
    CHECK(repairCutGroup(d) == 0 && d.size() == 84, "four missing bytes are left alone");
    auto e = b;
    CHECK(repairCutGroup(e) == 0 && e == b, "a complete file is unchanged");
}

static void testColorSeam() {
    ModelSource m;
    m.hasVertexColors = true;
    m.verts = {{{0,0,0},{0,0,1},{0,0},{1,0,0,1}},
               {{10,0,0},{0,0,1},{1,0},{1,0,0,1}},
               {{0,10,0},{0,0,1},{0,1},{1,0,0,1}},
               {{0,0,0},{0,0,1},{0,0},{0,0,1,1}},
               {{0,10,0},{0,0,1},{0,1},{0,0,1,1}},
               {{-10,0,0},{0,0,1},{-1,0},{0,0,1,1}}};
    ModelSource::Sub s{};
    s.texId = UINT32_MAX; s.flags = W3D_SUBF_BUILDING;
    s.idx = {0,1,2,3,4,5};
    m.subs.push_back(s);
    size_t tris = 0;
    auto blob = buildModelBlob(m, 1000, &tris);
    CHECK(!blob.empty(), "seam blob");
    if (blob.empty()) return;
    const auto* h = reinterpret_cast<const W3dModelHeader*>(blob.data());
    CHECK(h->vertexCount == 6, "different colors must not merge");
}

static void testColorGradient() {
    // A flat grid with an interior light peak: geometry alone has zero error
    // when the peak is removed, but the lighting must survive reduction.
    ModelSource m;
    m.hasVertexColors = true;
    ModelSource::Sub s{};
    s.texId = UINT32_MAX; s.flags = W3D_SUBF_BUILDING;
    constexpr int side = 9;
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x) {
            ModelSource::V v{};
            v.p[0] = float(x); v.p[1] = float(y); v.n[2] = 1;
            v.rgba[0] = (x == 4 && y == 4) ? 1.f : 0.f;
            v.rgba[1] = v.rgba[2] = 0;
            m.verts.push_back(v);
        }
    for (int y = 0; y < side-1; ++y)
        for (int x = 0; x < side-1; ++x) {
            uint32_t a = y*side+x, b = a+1, c = a+side, d = c+1;
            s.idx.insert(s.idx.end(), {a,b,d,a,d,c});
        }
    m.subs.push_back(s);
    size_t tris = 0;
    auto blob = buildModelBlob(m, 32, &tris);
    CHECK(!blob.empty(), "gradient blob");
    if (blob.empty()) return;
    const auto* h = reinterpret_cast<const W3dModelHeader*>(blob.data());
    const auto* rgba = w3d_model_colors(blob.data(), (uint32_t)blob.size());
    CHECK(rgba != nullptr, "gradient colors");
    if (!rgba) return;
    const auto* idx = reinterpret_cast<const uint16_t*>(blob.data()+h->offIndices);
    const auto* subs = reinterpret_cast<const W3dSubmesh*>(blob.data()+h->offSubmeshes);
    bool peak = false;
    for (uint32_t i = 0; i < subs[0].indexCount; ++i)
        peak |= rgba[4*idx[subs[0].firstIndex+i]] == 255;
    CHECK(peak, "budget simplification preserves interior light peak");
}

static void testMembership() {
    auto group = [](uint32_t flags, std::vector<uint16_t> refs) {
        std::vector<uint8_t> b(84+2*refs.size(),0);
        std::memcpy(b.data(),"PGOM",4);
        uint32_t len=uint32_t(b.size()-8), n=uint32_t(refs.size()*2);
        flags|=0x800;
        std::memcpy(b.data()+4,&len,4);
        std::memcpy(b.data()+16,&flags,4);
        std::memcpy(b.data()+76,"RDOM",4);
        std::memcpy(b.data()+80,&n,4);
        for(size_t i=0;i<refs.size();++i) {
            b[84+2*i]=uint8_t(refs[i]); b[85+2*i]=uint8_t(refs[i]>>8);
        }
        return b;
    };
    std::vector<uint8_t> m(7,0);
    CHECK(addDoodadMembership(group(0x2000,{0,2,4}),m),"indoor MODR");
    CHECK(addDoodadMembership(group(8,{1,2}),m),"outdoor MODR");
    CHECK(addDoodadMembership(group(0x2040,{4}),m),"exterior-lit MODR");
    CHECK(addDoodadMembership(group(0x2008,{5}),m),"mixed flags");
    CHECK(addDoodadMembership(group(0,{6}),m),"group with neither exterior flag nor interior flag");
    CHECK(indoorDoodad(m[6],true),"neither flag: lit indoors as the client does");
    CHECK(indoorDoodad(m[0],true),"indoor only");
    CHECK(!indoorDoodad(m[1],true),"outdoor only");
    CHECK(indoorDoodad(m[2],true),"shared with an indoor group");
    CHECK(!indoorDoodad(m[3],true),"unreferenced");
    CHECK(!indoorDoodad(m[4],true),"exterior-lit");
    CHECK(!indoorDoodad(m[5],true),"ambiguous flags");
    CHECK(!indoorDoodad(m[0],false),"missing group fallback");
    auto before=m;
    CHECK(!addDoodadMembership(group(8,{0,99}),m) && m==before,"invalid reference atomic rejection");
    auto b=group(0x808,{0}); b.pop_back();
    CHECK(!addDoodadMembership(b,m),"truncated MODR");
    { // a file cut off after the MODR (inside a later subchunk) keeps the MODR
      auto c=group(0x2800,{3}); const uint32_t cut=20; c.resize(c.size()+16, 0);
      std::memcpy(c.data()+c.size()-16,"ABCD",4); std::memcpy(c.data()+c.size()-12,&cut,4);
      uint32_t big=uint32_t(c.size())-8+500; std::memcpy(c.data()+4,&big,4);
      std::vector<uint8_t> mm(6,0);
      CHECK(addDoodadMembership(c,mm) && mm[3]==1,"file cut off after the MODR keeps the MODR"); }
    b=group(0x2000,{1}); { uint32_t big=uint32_t(b.size())+500; std::memcpy(b.data()+4,&big,4); }
    CHECK(addDoodadMembership(b,m) && indoorDoodad(m[1],true) && (m[1]&1),"MOGP longer than the file is clamped");
    b=group(8,{0}); b[76]='X';
    CHECK(!addDoodadMembership(b,m),"missing advertised MODR");
}

static void testPlacementLights() {
    std::vector<W3dPlacement> placements(3);
    std::vector<W3dPlacementLight> authored={{0,{255,100,20,0}},{2,{10,20,30,255}}};
    auto legacy=placementBlob(placements,{});
    auto encoded=placementBlob(placements,authored);
    uint32_t actual=0;
    const auto* decoded=w3d_placement_lights(encoded.data(),encoded.size(),&actual);
    CHECK(legacy.size()==16+3*32,"no unlit storage overhead");
    CHECK(encoded.size()==legacy.size()+16 && decoded && actual==2,"writer round trip");
    if(decoded) CHECK(!std::memcmp(decoded,authored.data(),16),"writer preserves indices and RGBA");
    const uint32_t base=sizeof(W3dPlacementHeader)+3*sizeof(W3dPlacement);
    std::vector<uint8_t> b(base+2*sizeof(W3dPlacementLight),0);
    auto* h=reinterpret_cast<W3dPlacementHeader*>(b.data());
    h->count=3;
    uint32_t n=99;
    CHECK(!w3d_placement_lights(b.data(),base,&n)&&n==0,"legacy placement");
    h->pad[0]=W3D_PL_LIGHT_TAG; h->pad[1]=2; h->pad[2]=base;
    auto* l=reinterpret_cast<W3dPlacementLight*>(b.data()+base);
    l[0]={0,{255,100,20,0}}; l[1]={2,{10,20,30,255}};
    CHECK(w3d_placement_lights(b.data(),b.size(),&n)==l && n==2,"sparse trailer");
    CHECK(l[0].rgba[1]==100 && l[0].rgba[3]==0,"raw color preserved");
    CHECK(!w3d_placement_lights(b.data(),b.size()-1,&n),"truncated trailer");
    l[1].placementIndex=0;
    CHECK(!w3d_placement_lights(b.data(),b.size(),&n),"duplicate index");
    l[1].placementIndex=3;
    CHECK(!w3d_placement_lights(b.data(),b.size(),&n),"invalid index");
    l[1].placementIndex=2; h->pad[2]=16;
    CHECK(!w3d_placement_lights(b.data(),b.size(),&n),"overlapping trailer");
    CHECK(sizeof(W3dPlacement)==32 && sizeof(W3dPlacementHeader)==16,"legacy strides");
}

static void testDoodadTint() {
    const uint8_t light[]={255,128,0,0};
    CHECK(w3d_doodad_tint(0x80ffffffu,light,false)==0x800080ffu,"authored RGB preserves fade alpha");
    CHECK(w3d_doodad_tint(0x40804020u,light,false)==0x40002020u,"animated tint modulation");
    CHECK(w3d_doodad_tint(0x40804020u,light,true)==0x40804020u,"unlit unchanged");
    CHECK(w3d_doodad_tint(0x40804020u,nullptr,false)==0x40804020u,"legacy unchanged");
    CHECK(!w3d_doodad_fullbright(false,true)&&!w3d_doodad_fullbright(true,false)&&w3d_doodad_fullbright(true,true),"only unlit glows stay fullbright");
    CHECK(w3d_doodad_indoor(false,false,true),"indoor instance");
    CHECK(!w3d_doodad_indoor(false,false,false),"outdoor instance of same model");
    CHECK(w3d_doodad_indoor(false,false,true),"return to indoor instance");
    CHECK(!w3d_doodad_indoor(false,true,true),"avoid double lighting exterior colored model");
    CHECK(w3d_doodad_indoor(true,true,false),"baked interior unchanged");
}
static void testRawLights() {
    auto chunk=[](const char* tag,const std::vector<uint8_t>& payload) {
        std::vector<uint8_t> b(tag,tag+4);
        uint32_t n=uint32_t(payload.size());
        for(int i=0;i<4;++i) b.push_back(uint8_t(n>>(8*i)));
        b.insert(b.end(),payload.begin(),payload.end()); return b;
    };
    std::vector<uint8_t> payload(48*4);
    for(int i=0;i<4;++i) {
        auto* p=payload.data()+48*i;
        p[0]=i; p[1]=7; p[4]=10; p[5]=20; p[6]=30; p[7]=40; p[47]=99;
        for(int j=0;j<10;++j) {float v=float(j+1); std::memcpy(p+8+j*4,&v,4);}
    }
    auto root=chunk("TLOM",payload);
    std::vector<RawWmoLight> lights;
    CHECK(rootLights(root,lights)&&lights.size()==4,"four light types");
    for(size_t i=0;i<lights.size();++i) {
        auto& l=lights[i]; auto color=l.rgba();
        CHECK(l.type()==i&&color[0]==30&&color[2]==10&&color[3]==40,"type and BGRA");
        CHECK(l.value(8)==1&&l.value(20)==4&&l.attenStart()==9&&l.attenEnd()==10&&l.useAtten(),"position and attenuation (start 40, end 44)");
        CHECK(!std::memcmp(l.raw.data(),payload.data()+48*i,48),"all raw bytes preserved");
    }
    if(lights.size()==4) {
        const auto& l=lights[0];
        auto p=placedLightPosition(l,glm::mat4(1.f));
        CHECK(glm::length(p-glm::vec3(1,2,3))<0.0001f,"identity light placement");
        auto w=glm::translate(glm::mat4(1.f),glm::vec3(100,200,300));
        w=glm::rotate(w,1.57079632679f,glm::vec3(0,0,1));
        p=placedLightPosition(l,w);
        CHECK(glm::length(p-glm::vec3(98,201,303))<0.0001f,"rotated translated light");
        auto q=placedLightPosition(l,glm::translate(glm::mat4(1.f),glm::vec3(-10,0,0)));
        CHECK(glm::length(q-glm::vec3(-9,2,3))<0.0001f,"independent repeated placement");
    }
    auto dup=root; dup.insert(dup.end(),root.begin(),root.end());
    CHECK(!rootLights(dup,lights)&&lights.empty(),"duplicate MOLT");
    root.pop_back(); CHECK(!rootLights(root,lights)&&lights.empty(),"truncated MOLT");
    payload.pop_back(); CHECK(!rootLights(chunk("TLOM",payload),lights),"partial record");
    auto group=[&](std::vector<uint8_t> refs) {
        std::vector<uint8_t> p(68); p[9]=2;
        auto r=chunk("RLOM",refs); p.insert(p.end(),r.begin(),r.end());
        return chunk("PGOM",p);
    };
    std::vector<uint16_t> refs;
    CHECK(groupLightRefs(group({0,0,3,0}),4,refs)&&refs.size()==2&&refs[1]==3,"group references");
    CHECK(groupLightRefs(group({3,0}),4,refs)&&refs.size()==1,"shared light in second group");
    { auto cut=group({0,0,3,0}); cut.resize(cut.size()+12,0); std::memcpy(cut.data()+cut.size()-12,"ABCD",4);
      uint32_t big=500; std::memcpy(cut.data()+cut.size()-8,&big,4); uint32_t n=uint32_t(cut.size())+300; std::memcpy(cut.data()+4,&n,4);
      CHECK(groupLightRefs(cut,4,refs)&&refs.size()==2,"file cut off after the MOLR keeps the lamps"); }
    { auto big=group({0,0,3,0}); uint32_t n=uint32_t(big.size())+500; std::memcpy(big.data()+4,&n,4);
      CHECK(groupLightRefs(big,4,refs)&&refs.size()==2,"MOGP longer than its file is clamped"); }
    CHECK(!groupLightRefs(group({4,0}),4,refs)&&refs.empty(),"out of range reference");
    CHECK(!groupLightRefs(group({0}),4,refs),"odd MOLR length");
    auto g=group({0,0}); g.pop_back(); CHECK(!groupLightRefs(g,4,refs),"truncated group");
    std::vector<uint8_t> missing(68); missing[9]=2;
    CHECK(!groupLightRefs(chunk("PGOM",missing),4,refs),"advertised missing MOLR");
}
static void testLocalLightCatalog() {
    W3dLocalLightHeader h{1,1,2,2};
    W3dLocalLight l{};
    l.pos[0]=12; l.intensity=2; l.attenuationEnd=20;
    l.rgba[0]=255; l.control[0]=0; l.groupCount=2;
    W3dLocalLightGroup g[2]={{1,7},{2,4}};
    W3dLocalLightTileRef r[2]={{1,0},{2,0}};
    std::vector<uint8_t> b;
    auto append=[&](const void* p,size_t n){auto q=static_cast<const uint8_t*>(p);b.insert(b.end(),q,q+n);};
    append(&h,sizeof h);append(&l,sizeof l);append(g,sizeof g);append(r,sizeof r);
    CHECK(w3d_local_lights_valid(b.data(),b.size()),"one light shared by two tiles");
    CHECK(!w3d_local_lights_valid(nullptr,0),"absent optional catalog");
    CHECK(!w3d_local_lights_valid(b.data(),b.size()-1),"truncated catalog");
    r[1]=r[0];std::memcpy(b.data()+b.size()-sizeof r,r,sizeof r);
    CHECK(!w3d_local_lights_valid(b.data(),b.size()),"duplicate tile reference");
    r[1]={2,1};std::memcpy(b.data()+b.size()-sizeof r,r,sizeof r);
    CHECK(!w3d_local_lights_valid(b.data(),b.size()),"invalid light ID");
}
static void testPackReader() {
    const char* path = "revision-reader-fixture.w3dp";
    W3dPackInfo info{};
    info.kind = W3D_PACK_MAP;
    info.buildId = 123;
    info.dataRevision = W3D_DATA_REVISION;
    auto fixture = [&](bool present, uint32_t size, bool duplicate, bool badOffset) {
        W3dPackHeader h{W3DP_MAGIC,W3DP_VERSION,present ? (duplicate ? 2u : 1u) : 0u, (uint32_t)(sizeof(W3dPackHeader)+sizeof(W3dPackInfo))};
        W3dEntry e{W3D_ENTRY_PACKINFO,0,badOffset ? 99999u : (uint32_t)sizeof h,size};
        FILE* f = std::fopen(path,"wb");
        if (!f) return false;
        std::fwrite(&h,sizeof h,1,f);
        std::fwrite(&info,sizeof info,1,f);
        if (present) std::fwrite(&e,sizeof e,1,f);
        if (duplicate) std::fwrite(&e,sizeof e,1,f);
        std::fclose(f);
        return true;
    };
    std::vector<W3dEntry> entries;
    W3dPackInfo got{};
    char err[160];
    auto read = [&]() { return readPackIndex(path,entries,&got,err,sizeof err); };
    CHECK(fixture(false,0,false,false) && read() && got.dataRevision==0,"absent legacy PINF");
    CHECK(fixture(true,sizeof info,false,false) && read() && got.dataRevision==W3D_DATA_REVISION,"current PINF");
    info.dataRevision=0;
    CHECK(fixture(true,sizeof info,false,false) && read() && got.dataRevision==0,"legacy PINF");
    CHECK(fixture(true,4,false,false) && !read(),"short PINF");
    CHECK(fixture(true,sizeof info,true,false) && !read(),"duplicate PINF");
    CHECK(fixture(true,sizeof info,false,true) && !read(),"unreadable PINF");
    W3dPackInfo pool=info; pool.kind=W3D_PACK_POOL;
    CHECK(w3dMatchingPool(info,pool),"matching pool");
    pool.dataRevision=W3D_DATA_REVISION;
    CHECK(!w3dMatchingPool(info,pool),"mixed revisions");
    pool.dataRevision=0; pool.buildId++;
    CHECK(!w3dMatchingPool(info,pool),"mixed build IDs");
    std::remove(path);
}

int main() {
    testPackReader();
    {
        // Old PINF layout, including zeroed reserved bytes.
        const uint8_t legacy[28] = {0x78,0x56,0x34,0x12,2,0,0,0,0,0,0,0,1};
        W3dPackInfo info{};
        std::memcpy(&info,legacy,sizeof info);
        CHECK(info.buildId==0x12345678u && info.kind==W3D_PACK_MAP && info.mapId==1 && info.dataRevision==0,"legacy PINF");
        info.dataRevision=W3D_DATA_REVISION;
        uint8_t encoded[28]; std::memcpy(encoded,&info,sizeof info);
        CHECK(std::memcmp(encoded,legacy,16)==0 && std::memcmp(encoded+20,legacy+20,8)==0,"PINF unchanged fields");
        W3dPackInfo decoded{}; std::memcpy(&decoded,encoded,sizeof decoded);
        CHECK(decoded.dataRevision==W3D_DATA_REVISION && decoded.buildId==info.buildId,"revision roundtrip");
        CHECK(0u < W3D_MIN_DATA_REVISION && decoded.dataRevision >= W3D_MIN_DATA_REVISION,"legacy and current revision policy");
    }
    testLocalLightCatalog();
    {
        ConvStats st;
        ConvStats::LocalLightSrc src;
        src.light.pos[0]=1;src.light.pos[1]=1;src.light.attenuationEnd=10;
        st.localLights.push_back(src);
        auto t1=w3d_tile_id(31,31),t2=w3d_tile_id(32,31);
        auto b=localLightBlob(st,[&](uint32_t t){return t==t1||t==t2;});
        LocalLightCatalog catalog;
        std::vector<uint32_t> a,bids;
        CHECK(catalog.load(b.data(),b.size())&&catalog.size()==1&&catalog.tileRefCount()==2,"stream catalog load");
        CHECK(catalog.residentBytes()>=sizeof(W3dLocalLight)+2*sizeof(W3dLocalLightTileRef)+sizeof(uint32_t),"resident bytes cover arrays");
        CHECK(!catalog.active(0),"inactive before tiles ready");
        catalog.attach(t1,a);auto p=catalog.active(0);
        CHECK(p&&catalog.references(0)==1&&catalog.activeCount()==1,"first tile activates");
        catalog.attach(t1,a);
        CHECK(catalog.references(0)==1,"duplicate attach idempotent");
        catalog.attach(t2,bids);
        CHECK(catalog.active(0)==p&&catalog.references(0)==2&&catalog.activeCount()==1,"shared identity counted once");
        catalog.detach(a);catalog.detach(a);
        CHECK(catalog.active(0)==p&&catalog.references(0)==1,"first unload retains light");
        catalog.detach(bids);
        CHECK(!catalog.active(0)&&catalog.activeCount()==0,"last unload deactivates");
        catalog.attach(t1,a);CHECK(catalog.active(0)==p,"reload same identity");
        catalog.detach(a);catalog.clear();
        CHECK(!catalog.active(0)&&catalog.size()==0&&catalog.activeCount()==0&&catalog.residentBytes()==0,"map shutdown frees");
        CHECK(!catalog.load(nullptr,0)&&catalog.size()==0,"legacy absent catalog");
        CHECK(!catalog.load(b.data(),b.size()-1)&&catalog.size()==0,"malformed catalog fallback");
    }
    {
        ConvStats st;
        CHECK(localLightBlob(st,[](uint32_t){return true;}).empty(),"legacy no catalog");
        ConvStats::LocalLightSrc src;
        src.light.pos[0]=1;src.light.pos[1]=1;src.light.attenuationEnd=10;
        src.groups.push_back({w3d_tile_id(31,31),7});
        st.localLights.push_back(src);
        auto b=localLightBlob(st,[](uint32_t t){return t==w3d_tile_id(31,31)||t==w3d_tile_id(32,31);});
        CHECK(w3d_local_lights_valid(b.data(),b.size()),"actual catalog writer");
        if(b.size()>=sizeof(W3dLocalLightHeader)) {
            W3dLocalLightHeader h;std::memcpy(&h,b.data(),sizeof h);
            CHECK(h.lightCount==1&&h.groupCount==1&&h.tileRefCount==2,"one light two tiles");
        }
    }
    testRawLights();
    testDoodadTint();
    testPlacementLights();
    testMembership();
    testColorGradient();
    testExtraction(); testRepairCutGroup();
    testColorSeam();
    testColors();
    for (float span : {1.0f, 7.0f, 75.0f, 300.0f}) {
        ModelSource m;
        m.verts = {{{0, 0, 0}, {0, 0, 1}, {0, 0}}, {{100, 0, 0}, {0, 0, 1}, {span, 0}},
                   {{100, 20, 0}, {0, 0, 1}, {span, span / 5}}, {{0, 20, 0}, {0, 0, 1}, {0, span / 5}}};
        ModelSource::Sub s;
        s.texId = UINT32_MAX;
        s.blend = W3D_BLEND_OPAQUE;
        s.flags = 0;
        s.idx = {0, 1, 2, 0, 2, 3};
        m.subs.push_back(s);
        size_t tris = 0;
        auto blob = buildModelBlob(m, 1000, &tris);
        CHECK(!blob.empty(), "span %.0f: no blob", span);
        if (blob.empty()) continue;
        W3dModelHeader h;
        std::memcpy(&h, blob.data(), sizeof h);
        // find the vertex with the largest u: it must come back as ~span (v as ~span/5)
        float best = 0;
        for (uint32_t i = 0; i < h.vertexCount; ++i) {
            float v;
            float u = decodedU(blob, i, &v);
            best = std::max(best, u);
        }
        CHECK(std::fabs(best - span) < span * 0.002f + 0.002f, "span %.0f: largest u decodes as %f", span, best);
        std::printf("span %.0f: uvScale %g (default %g), largest u %f\n", span, h.uvScale, (float)W3D_MODEL_UV_SCALE, best);
    }
    std::printf(fails ? "UV RANGE: FAILED\n" : "UV RANGE: PASS\n");
    return fails ? 1 : 0;
}
