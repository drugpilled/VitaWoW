#pragma once
#include "../../common/w3d_collision_integrity.h"
#include <vector>
#include <cstring>

using namespace w3d_integrity;
constexpr uint32_t id = 31 * 64 + 31;
template<class T> T& at(std::vector<uint8_t>& b, size_t offset=0) {
    return *reinterpret_cast<T*>(b.data()+offset);
}
template<class T> uint32_t append(std::vector<uint8_t>& b, const T* p, size_t n) {
    while (b.size()%4) b.push_back(0);
    uint32_t off=uint32_t(b.size());
    const auto* bytes=reinterpret_cast<const uint8_t*>(p);
    b.insert(b.end(),bytes,bytes+n*sizeof(T));
    return off;
}
std::vector<uint8_t> collFixture() {
    W3dCollHeader h{};
    h.tileX=h.tileY=31; h.origin[2]=10; h.zScale=0.01f;
    h.gridN=2; h.triCount=2; h.indexCount=5;
    W3dCollTri t[2]{};
    t[0].x[1]=1000; t[0].y[2]=1000;
    t[1].x[1]=65535; t[1].y[2]=65535;
    uint32_t starts[]={0,2,3,4,5}, ix[]={0,1,1,1,1};
    std::vector<uint8_t> b(sizeof h);
    h.offCells=append(b,starts,5); h.offIndex=append(b,ix,5); h.offTris=append(b,t,2);
    at<W3dCollHeader>(b)=h;
    return b;
}
// Revision 21: same blob plus the per-triangle metadata sidecar.
std::vector<uint8_t> collMetaFixture() {
    auto b=collFixture();
    uint32_t meta[2]={w3d_coll_meta_pack(0x08,0xFF,3,W3D_COLL_META_BSP|W3D_COLL_META_INTERIOR),
                      w3d_coll_meta_pack(0x20,0,0,W3D_COLL_META_EXTERIOR)};
    at<W3dCollHeader>(b).offMeta=append(b,meta,2);
    at<W3dCollHeader>(b).metaVersion=W3D_COLL_META_VERSION;
    return b;
}
// Pre-revision-21 blob: 48-byte header, sections start at byte 48 (where offMeta now sits).
std::vector<uint8_t> collLegacyFixture() {
    auto b=collFixture();
    auto h=at<W3dCollHeader>(b);
    const size_t drop=2*sizeof(uint32_t);
    b.erase(b.begin()+48,b.begin()+48+drop);
    h.offCells-=uint32_t(drop); h.offIndex-=uint32_t(drop); h.offTris-=uint32_t(drop);
    std::memcpy(b.data(),&h,48);
    return b;
}
std::vector<uint8_t> groundFixture() {
    std::vector<uint8_t> b(groundSize);
    auto& h=at<W3dGroundHeader>(b);
    h.tileX=h.tileY=31; h.origin[2]=10; h.chunkCount=256; h.zScale=0.01f;
    at<W3dGroundChunk>(b,sizeof h).flags=W3D_GROUND_CHUNK_PRESENT;
    return b;
}
std::vector<uint8_t> liquidFixture() {
    W3dLiquidHeader h{};
    h.tileX=h.tileY=31; h.maxX=h.maxY=W3D_GROUND_TILE_SIZE; h.chunkCount=1;
    uint16_t ix[256]; for(auto& v:ix)v=0xffff;
    ix[13*16+13]=0;
    W3dLiquidChunk chunk{};
    chunk.base=20; chunk.offHeights=W3D_LIQ_FLAT;
    std::vector<uint8_t> b(sizeof h);
    h.offChunkIndex=append(b,ix,256); h.offChunks=append(b,&chunk,1);
    at<W3dLiquidHeader>(b)=h;
    return b;
}
std::vector<uint8_t> terrainFixture(bool legacy=false) {
    W3dTerrainHeader h{};
    h.tileX=h.tileY=31; h.origin[2]=10; h.gridSize=9;
    h.posScale[0]=h.posScale[1]=h.posScale[2]=0.01f;
    h.vertexCount=4; h.indexCount=6; h.batchCount=h.texCount=1;
    uint32_t tex=42;
    W3dTerrainBatch batch{}; batch.indexCount[0]=6;
    W3dTerrainVertex v[4]{};
    v[1].x=v[2].x=100; v[2].y=v[3].y=100;
    uint16_t ix[6]={0,1,2,0,2,3};
    size_t header=legacy?offsetof(W3dTerrainHeader,offTex2):sizeof h;
    std::vector<uint8_t> b(header);
    h.offTexIds=append(b,&tex,1); h.offBatches=append(b,&batch,1);
    h.offVertices=append(b,v,4); h.offIndices=append(b,ix,6);
    std::memcpy(b.data(),&h,header);
    return b;
}
// MODL: one textured submesh over a quad, full current header.
std::vector<uint8_t> modelFixture() {
    W3dModelHeader h{};
    h.posScale[0]=h.posScale[1]=h.posScale[2]=0.01f;
    h.bmin[0]=h.bmin[1]=h.bmin[2]=-1; h.bmax[0]=h.bmax[1]=h.bmax[2]=1; h.radius=2;
    h.vertexCount=4; h.indexCount=6; h.submeshCount=1; h.texCount=1;
    uint32_t tex=42;
    W3dSubmesh sub{}; sub.tex=0; sub.indexCount=6;
    W3dModelVertex v[4]{};
    uint16_t ix[6]={0,1,2,0,2,3};
    std::vector<uint8_t> b(sizeof h);
    h.offTexIds=append(b,&tex,1); h.offSubmeshes=append(b,&sub,1);
    h.offVertices=append(b,v,4); h.offIndices=append(b,ix,6);
    std::memcpy(b.data(),&h,sizeof h);
    return b;
}
// Pre-uvScale MODL: the header ends at offIndices (84 bytes), sections follow.
std::vector<uint8_t> modelLegacyFixture() {
    auto b=modelFixture();
    auto h=at<W3dModelHeader>(b);
    const size_t drop=sizeof h-offsetof(W3dModelHeader,uvScale);
    b.erase(b.begin()+offsetof(W3dModelHeader,uvScale),b.begin()+sizeof h);
    h.offTexIds-=uint32_t(drop); h.offSubmeshes-=uint32_t(drop);
    h.offVertices-=uint32_t(drop); h.offIndices-=uint32_t(drop);
    std::memcpy(b.data(),&h,offsetof(W3dModelHeader,uvScale));
    return b;
}
// WATR for tile id: one still-texture batch over a quad.
std::vector<uint8_t> waterFixture() {
    W3dWaterHeader h{};
    h.tileX=h.tileY=31; h.origin[2]=10;
    h.origin[0]=(32.0f-31-1.0f)*W3D_GROUND_TILE_SIZE;
    h.origin[1]=(32.0f-31-1.0f)*W3D_GROUND_TILE_SIZE;
    h.posScale[0]=h.posScale[1]=h.posScale[2]=0.01f;
    h.vertexCount=4; h.indexCount=6; h.batchCount=1; h.texCount=1;
    uint32_t tex=42;
    W3dWaterBatch batch{}; batch.indexCount=6;
    batch.bmax[0]=batch.bmax[1]=batch.bmax[2]=1;
    W3dTerrainVertex v[4]{};
    uint16_t ix[6]={0,1,2,0,2,3};
    std::vector<uint8_t> b(sizeof h);
    h.offTexIds=append(b,&tex,1); h.offBatches=append(b,&batch,1);
    h.offVertices=append(b,v,4); h.offIndices=append(b,ix,6);
    std::memcpy(b.data(),&h,sizeof h);
    return b;
}
// TEX: 64x32 RGB565 with two mip levels (64x32, 32x16).
std::vector<uint8_t> textureFixture() {
    W3dTexHeader h{};
    h.width=64; h.height=32; h.format=W3D_TEX_RGB565; h.mipCount=2;
    h.dataSize=w3d_tex_level_size(64,32,h.format)+w3d_tex_level_size(32,16,h.format);
    std::vector<uint8_t> b(W3D_TEX_DATA_OFFSET+h.dataSize,0);
    std::memcpy(b.data(),&h,sizeof h);
    return b;
}
