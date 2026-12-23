// Verify terrain selection against the former serial draw loop, using the
// same POSIX one-shot events that the platform layer uses for each job.
#include "terrain_visibility.hpp"
#include <cassert>
#include <random>
#include <thread>

using visibility::Jobs;
struct View {
    float cam[3], maxDist, ground;
    bool sphereGround(const float* c, float r) const {
        return c[0]+r >= cam[0] && c[1]-r <= cam[1]+ground;
    }
};

static void compare(const visibility::Ground<View>& result, const std::vector<Tile*>& tiles,
                    const View& view, const RenderSettings& rs) {
    size_t tile = 0, batch = 0;
    unsigned far = 0, pvs = 0;
    for (const Tile* t : tiles) {
        if (tileBeyond(t->tx,t->ty,view.cam,view.ground)) continue;
        const auto& span = result.tiles.at(tile++);
        assert(span.tile == t && span.first == batch);
        for (unsigned i=0; i<t->th->batchCount; ++i) {
            const auto& sphere = t->bounds[i];
            const auto* c = sphere.center;
            if (!view.sphereGround(c,sphere.radius)) continue;
            const float x=c[0]-view.cam[0], y=c[1]-view.cam[1], z=c[2]-view.cam[2];
            const float d = sqrtf(x*x+y*y+z*z)-sphere.radius;
            if (rs.pvsOn && t->pvsStamp==rs.pvsStamp && i<t->pvsTerr.size() &&
                t->pvsTerr[i]!=rs.pvsStamp && d>rs.pvsNear && d<rs.pvsMaxDist) { ++pvs; continue; }
            int lod = d<W3D_TERRAIN_LOD1_DIST ? 0 : d<W3D_TERRAIN_LOD2_DIST ? 1 : 2;
            if (t->batchRegion.size()==t->th->batchCount) {
                const auto& r=t->regions[t->batchRegion[i]];
                lod = r.used ? w3d_terrain_region_lod(&r,t->th->origin,view.cam) : 0;
            }
            if (rs.forceLod>=0) lod=rs.forceLod;
            if (i<t->batchMaxLod.size() && lod>t->batchMaxLod[i]) lod=t->batchMaxLod[i];
            const auto& item=result.batches.at(batch++);
            assert(item.index == i && item.lod == lod);
        }
        assert(span.end == batch);
    }
    assert(tile==result.tiles.size() && batch==result.batches.size());
    assert(far==result.farSkipped && pvs==result.pvsSkipped);
}

int main() {
    std::mt19937 random(42);
    Tile tiles[4]{};
    W3dTerrainHeader headers[4]{};
    std::vector<Tile*> ready;
    for (int k=0;k<4;++k) {
        auto& t=tiles[k];
        ready.push_back(&t);
        t.tx=31+k%2; t.ty=31+k/2;
        t.th=&headers[k]; headers[k].batchCount=384;
        t.pvsStamp=7;
        for (auto& r:t.regions) {
            r.used=random()%2;
            r.maxLod=random()%3;
            r.bmin[0]=random()%400; r.bmax[0]=r.bmin[0]+40;
        }
        for (unsigned i=0;i<t.th->batchCount;++i) {
            W3dTerrainBatch b{};
            for (int j=0;j<3;++j) {
                b.bmin[j]=int(random()%600)-150;
                b.bmax[j]=b.bmin[j]+random()%20;
            }
            t.bounds.emplace_back(t.th->origin,b);
            if (k%2) t.batchRegion.push_back(random()%W3D_TERRAIN_REGIONS);
            if (k<3) t.batchMaxLod.push_back(random()%3);
            if (i<320) t.pvsTerr.push_back(random()%2 ? 7 : 0);
        }
    }
    LightEvent go, posed, done;
    for (auto* e : {&go,&posed,&done}) LightEvent_Init(e,RESET_ONESHOT);
    Jobs jobs;
    visibility::Ground<View> result;
    unsigned poses=0;
    std::thread worker([&] {
        for (;;) {
            LightEvent_Wait(&go);
            const auto mask=jobs.take();
            if (mask & Jobs::Quit) return;
            if (mask & Jobs::Pose) { ++poses; LightEvent_Signal(&posed); }
            if (mask & Jobs::Terrain) { result.run(); LightEvent_Signal(&done); }
        }
    });
    unsigned expected=0;
    for (int frame=0;frame<4096;++frame) {
        const float dd = float(random()%512);
        View view{{float(int(random()%600)-300),float(int(random()%600)-300),0},dd,visibility::groundDist(dd,dd)};
        RenderSettings rs;
        rs.pvsOn=frame%3!=0; rs.pvsFarHidden=frame%5!=0; rs.pvsFarR=300;
        rs.pvsStamp=frame%7 ? 7 : 8; rs.forceLod=frame%4-1;
        std::shuffle(ready.begin(), ready.end(),random);
        result.snapshot(view,rs,ready);
        if (frame%3) {
            jobs.post(Jobs::Pose);
            if (frame%3==1) LightEvent_Signal(&go); // otherwise one signal covers both jobs
        }
        jobs.post(Jobs::Terrain);
        LightEvent_Signal(&go);
        if (frame%3) { LightEvent_Wait(&posed); ++expected; assert(poses==expected); }
        LightEvent_Wait(&done);
        compare(result,ready,view,rs);
    }
    jobs.post(Jobs::Quit);
    LightEvent_Signal(&go);
    worker.join();
    // The Orgrimmar hole: draw distance trimmed to 320, horizon off. The ground must still
    // reach a tile past it (under the whole-city building drawn past the terrain edge),
    // and the PVS far-skip must not drop it.
    assert(visibility::groundDist(320,320) > 800);
    assert(visibility::groundDist(400,1200) == 1200);   // horizon setting still wins when farther
    assert(visibility::groundDist(800,800) == 1200);    // capped
    {
        Tile t{}; W3dTerrainHeader h{}; t.tx=31; t.ty=31; t.th=&h; h.batchCount=1;
        W3dTerrainBatch b{}; b.bmin[0]=0; b.bmax[0]=33; b.bmin[1]=500; b.bmax[1]=533; b.bmin[2]=0; b.bmax[2]=10;
        t.bounds.emplace_back(h.origin,b);   // batch centre ~516 yd away: past 320, within ground reach
        RenderSettings rs; rs.pvsOn=true; rs.pvsFarHidden=true; rs.pvsFarR=250; rs.forceLod=2;
        View view{{0,0,0},320,visibility::groundDist(320,320)};
        visibility::Ground<View> g;
        g.snapshot(view,rs,{&t});
        g.run();
        assert(g.batches.size()==1 && g.farSkipped==0);
    }
    result.snapshot(View{},RenderSettings{},{});
    result.run();
    assert(result.tiles.empty() && result.batches.empty());
    printf("Terrain visibility: 4096 threaded frames, %u pose jobs, all serial comparisons passed\n",poses);
}
