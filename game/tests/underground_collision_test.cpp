#include "../../common/w3d_collision.h"
#include <cassert>
#include <cmath>
#include <cstring>
#include <vector>

// Dense, unrelated wall faces in the corners of a diagonal sweep's AABB
// used to exhaust the candidate list and freeze the walker in place.
static std::vector<uint8_t> walls(bool doorwayWall, bool upperOnly, unsigned faces=300) {
    W3dCollHeader h{};
    h.gridN = 1;
    h.zScale = 0.01f;
    h.triCount = h.indexCount = faces + (doorwayWall ? 1 : 0);
    std::vector<W3dCollTri> tris(h.triCount);
    std::vector<uint32_t> indices(h.triCount);
    auto q = [](float x) { return uint16_t(std::lround(x / W3D_COLL_XY_SCALE)); };
    for (uint32_t i = 0; i < h.triCount; ++i) {
        auto& t = tris[i];
        indices[i] = i;
        t.flags = W3D_COLL_WALL;
        const bool real = i == faces;
        float x = real ? 1.0f : 1.8f, y = real ? 0.0f : 0.05f;
        t.x[0] = t.x[1] = t.x[2] = q(x);
        t.y[0] = t.y[2] = q(y);
        t.y[1] = q(y + (real ? 3.0f : 0.1f));
        // A basement ten yards beneath a separate surface.
        t.z[0] = t.z[1] = upperOnly ? 0 : -1000;
        t.z[2] = t.z[0] + 300;
    }
    uint32_t cells[] = {0, h.indexCount};
    h.offCells = sizeof(h);
    h.offIndex = h.offCells + sizeof(cells);
    h.offTris = h.offIndex + h.indexCount * sizeof(uint32_t);
    std::vector<uint8_t> out(h.offTris + h.triCount * sizeof(W3dCollTri));
    memcpy(out.data(), &h, sizeof(h));
    memcpy(out.data() + h.offCells, cells, sizeof(cells));
    memcpy(out.data() + h.offIndex, indices.data(), indices.size() * sizeof(uint32_t));
    memcpy(out.data() + h.offTris, tris.data(), tris.size() * sizeof(W3dCollTri));
    return out;
}

int main() {
    auto test = [](bool real, bool above, bool blocked) {
        auto blob = walls(real, above);
        const uint8_t* ptr = blob.data();
        float x = 2, y = 2;
        w3d_collide_move(&ptr, 1, 0, 0, -10, &x, &y, 0.35f);
        if (blocked) assert(x < 1.0f && y > 0.5f);
        else assert(std::fabs(x - 2) < 0.001f && std::fabs(y - 2) < 0.001f);
    };
    test(false, false, false);
    test(true, false, true);
    test(true, true, false);

    // A genuine larger-than-ordinary broad phase must still be bounded.
    auto saturated=walls(false,false,W3D_WALL_DENSE_CANDS+1);
    const uint8_t* ptr=saturated.data();
    float x=3,y=0.1f;
    W3dWallMoveTrace trace;
    assert(w3d_collide_move(&ptr,1,2.3f,0.1f,-10,&x,&y,0.35f,0,&trace));
    assert(trace.expanded && trace.exhausted && std::fabs(x-2.3f)<0.001f);


    // The first 16 faces are overhead. The reachable building floor follows
    // them in the cell, after a doodad floor that must not override it.
    W3dCollHeader h{};
    h.gridN=1; h.zScale=0.01f; h.triCount=h.indexCount=18;
    h.offCells=sizeof h; h.offIndex=h.offCells+2*sizeof(uint32_t);
    h.offTris=h.offIndex+h.indexCount*sizeof(uint32_t);
    std::vector<uint8_t> blob(h.offTris+h.triCount*sizeof(W3dCollTri));
    memcpy(blob.data(),&h,sizeof h);
    uint32_t cells[]={0,18}; memcpy(blob.data()+h.offCells,cells,sizeof cells);
    for (uint32_t i=0;i<18;++i) {
        memcpy(blob.data()+h.offIndex+i*sizeof i,&i,sizeof i);
        W3dCollTri t{};
        t.x[1]=t.y[2]=1000;
        t.z[0]=t.z[1]=t.z[2]=i<16?0:i==16?-900:-1000;
        if(i==16)t.flags=W3D_COLL_M2;
        memcpy(blob.data()+h.offTris+i*sizeof t,&t,sizeof t);
    }
    float below=0,above=0;
    assert(w3d_coll_query_filtered(blob.data(),1,1,-8,&below,&above,W3D_COLL_M2)&1);
    assert(std::fabs(below+10)<0.02f);
}
