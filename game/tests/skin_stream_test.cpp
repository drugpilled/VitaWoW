#include <citro3d.h>
#include "skin_work.hpp"
#include "read_queue.hpp"
#include <random>
#include <cassert>
#include <cstdio>

static void testSkin(std::mt19937& rng) {
    W3dAttach a[8]{};
    int ids[]={1,2,5,6,1,11,6,2};
    for(int i=0;i<8;++i) { a[i].id=ids[i]; a[i].bone=i; }
    a[7].bone=-1;
    skin::Points points;
    points.build(a,8,7);
    const unsigned expected[]={5,2,6,3,4};
    assert(!memcmp(points.index,expected,sizeof expected));
    points.build(nullptr,0,0);
    for (auto x:points.index) assert(!x);

    auto value=[&](){return (int(rng()%10001)-5000)*0.0007f;};
    skin::Palette cache;
    float poses[2][32][12];
    for(auto& pose:poses) for(auto& bone:pose) for(float& f:bone) f=value();
    C3D_FVec regs[W3D_PALETTE_BONES*3]{};
    W3dBonePalette palette{};
    unsigned saved=0;
    for(int trial=0; trial<20000; ++trial) {
        C3D_Mtx mv{},bone{},ref{},got{};
        for(auto& row:mv.r) for(auto& f:row.c) f=value();
        float m[12], pos[]={value(),value(),value()};
        for(auto& f:m) f=value();
        if (trial%5==0) { w3d_back_weapon_xform(m); memset(pos,0,sizeof pos); }
        for(int r=0;r<3;++r) {
            bone.r[r].x=m[4*r]; bone.r[r].y=m[4*r+1]; bone.r[r].z=m[4*r+2]; bone.r[r].w=m[4*r+3];
        }
        bone.r[3].w=1;
        Mtx_Multiply(&ref,&mv,&bone);
        Mtx_Translate(&ref,pos[0],pos[1],pos[2],true);
        skin::attach(got,mv,m,pos);
        for(int r=0;r<4;++r) for(int c=0;c<4;++c) assert(ref.r[r].c[c]==got.r[r].c[c]);

        auto* pose=poses[(trial/7)%2];
        if(trial%3==0) palette.count=rng()%(W3D_PALETTE_BONES+4);
        if(trial%2) palette.bones[rng()%W3D_PALETTE_BONES]=rng()%40;
        if(trial%11==0) { cache.count=0; pose[0][0]=value(); }
        unsigned n=std::min<unsigned>(palette.count,W3D_PALETTE_BONES);
        auto source=[&](unsigned i){return pose[palette.bones[i]<32?palette.bones[i]:0];};
        saved+=n-cache.update(pose,palette,32,[&](unsigned first,unsigned end){
            assert(first<end && end<=n);
            for(unsigned i=first;i<end;++i) skin::pack(regs+3*i,source(i));
        });
        for(unsigned i=0;i<n;++i) for(int r=0;r<3;++r) for(int c=0;c<4;++c)
            assert(regs[3*i+r].c[3-c]==source(i)[4*r+c]);
    }
    assert(saved);
    printf("20000 equipment matrices and palette changes matched, %u slots reused\n",saved);
}

struct Job { unsigned file,offset,size; float key; bool critical; };
static void testReads(std::mt19937& rng) {
    reads::Queue<Job> queue;
    constexpr unsigned gap=48*1024, span=1024*1024;
    for (unsigned test=0;test<2048;++test) {
        std::vector<Job> pool(1+rng()%512);
        std::vector<Job*> old;
        for(unsigned i=0;i<pool.size();++i) {
            Job& j=pool[i];
            j.file=rng()%3; j.offset=i*8192; j.size=rng()%65536;
            j.key=rng()%(test%13 ? 12 : 64); j.critical=rng()%9==0;
            old.push_back(&j);
        }
        std::shuffle(old.begin(),old.end(),rng);
        auto now=old;
        std::sort(old.begin(),old.end(),[](Job* a, Job* b){
            if(a->critical!=b->critical) return !a->critical;
            if(a->key!=b->key) return a->key>b->key;
            if(a->file!=b->file) return a->file>b->file;
            return a->offset>b->offset;
        });
        queue.order(now);
        assert(now==old);
        queue.order(now);
        assert(now==old);
        auto* seed=old.back(); old.pop_back(); now.pop_back();
        std::vector<Job*> ref{seed}, got{seed};
        unsigned lo=seed->offset,hi=lo+seed->size;
        for(bool grew=true;grew;) {
            grew=false;
            for(size_t i=0;i<old.size();++i) {
                auto* j=old[i];
                if(j->file!=seed->file || !j->size) continue;
                unsigned a=j->offset,b=a+j->size;
                if(b+gap<lo || a>hi+gap || std::max(hi,b)-std::min(lo,a)>span) continue;
                lo=std::min(lo,a); hi=std::max(hi,b);
                ref.push_back(j); old.erase(old.begin()+i); --i; grew=true;
            }
        }
        reads::neighbours(seed,now,got,gap,span);
        assert(old==now && ref==got);
    }
    puts("2048 streaming queues matched priorities, grouped reads and remaining order");
}
int main() {
    std::mt19937 rng(342327);
    testSkin(rng);
    testReads(rng);
}
