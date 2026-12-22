#pragma once
// Exact segment/triangle support and crossing. No ray sampling, heap allocation
// or physics state changes. Shared by static terrain, COLL and placed OWMO.
#include "../../common/w3d_ground.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace terrain_sweep {
struct Point { float x,y,z; };
struct Span { double lo=0,hi=1; };
struct Hit { bool complete=true, found=false, building=false; double t=1; float z=0;
    // Stage 0 diagnostics (#170): candidate accounting, never a gate.
    unsigned considered=0, filtered=0, noSpan=0, underside=0, noCrossing=0, lostArbitration=0; };
inline bool finite(Point p) { return std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z); }
inline bool clipPositive(double a,double b,Span& s) {
    // Keep t where a+(b-a)*t >= 0.
    if(a<0&&b<0)return false;
    if(a<0)s.lo=std::max(s.lo,-a/(b-a));
    if(b<0)s.hi=std::min(s.hi,a/(a-b));
    return s.lo<=s.hi;
}
// Exact interval covered by a flat model-space deck. No safety halo.
inline bool rectangleSpan(float ax,float ay,float bx,float by,float x0,float y0,float x1,float y1,Span& s) {
    if (!std::isfinite(ax)||!std::isfinite(ay)||!std::isfinite(bx)||!std::isfinite(by)||
        !std::isfinite(x0)||!std::isfinite(x1)||!std::isfinite(y0)||!std::isfinite(y1)||x0>x1||y0>y1) return false;
    return clipPositive(double(ax)-x0,double(bx)-x0,s)&&clipPositive(double(x1)-ax,double(x1)-bx,s)&&
           clipPositive(double(ay)-y0,double(by)-y0,s)&&clipPositive(double(y1)-ay,double(y1)-by,s);
}
// Barycentric coordinates along the XY chord are linear. Intersect the
// three half-planes, then compute the height on the triangle's plane.
// Double intermediates keep tile/world-coordinate cancellation bounded.
inline bool span(Point a,Point b,Point u,Point v,Point w,Span& s,double& za,double& zb) {
    const double vx=double(v.x)-u.x,vy=double(v.y)-u.y,wx=double(w.x)-u.x,wy=double(w.y)-u.y;
    const double det=vx*wy-vy*wx;
    if(!std::isfinite(det)||std::abs(det)<1e-9)return false;
    auto bary=[&](Point p,double& j,double& k){
        const double x=double(p.x)-u.x,y=double(p.y)-u.y;
        j=(x*wy-y*wx)/det;k=(vx*y-vy*x)/det;
    };
    double ja,ka,jb,kb;bary(a,ja,ka);bary(b,jb,kb);
    // A minute barycentric tolerance covers shared quantized edges only.
    constexpr double eps=1e-7;
    if(!clipPositive(ja+eps,jb+eps,s)||!clipPositive(ka+eps,kb+eps,s)||
       !clipPositive(1-ja-ka+eps,1-jb-kb+eps,s))return false;
    za=u.z+ja*(double(v.z)-u.z)+ka*(double(w.z)-u.z);
    zb=u.z+jb*(double(v.z)-u.z)+kb*(double(w.z)-u.z);
    return std::isfinite(za)&&std::isfinite(zb);
}
// Stage 1 (#170): judge underside at footprint entry, not by extrapolating
// the plane to a start point outside the triangle. A sloped floor entered
// from the side with feet a hair below its plane (footprint already
// overlapping the edge) lands at the entry point; deeper than the bound is
// drift-under and must never teleport up onto the floor.
constexpr double kSideEntryTolerance = 0.25;
inline void descending(Point a,Point b,Point u,Point v,Point w,bool building,Hit& best) {
    ++best.considered;
    Span s;double za,zb;
    if(!span(a,b,u,v,w,s,za,zb)){++best.noSpan;return;}
    const double da=a.z-za,db=b.z-zb;
    if(db>=da){++best.noCrossing;return;}
    const double dLo=da+(db-da)*s.lo;
    if(dLo< -kSideEntryTolerance){++best.underside;return;}
    double t=da<=0?s.lo:da/(da-db);
    if(t<s.lo)t=s.lo;   // crossing extrapolated before entry: land at entry
    if(t>s.hi||t>1||t<0){++best.noCrossing;return;}
    if(best.found&&t>=best.t){++best.lostArbitration;return;}
    best.found=true;best.t=t;best.z=float(za+(zb-za)*t);best.building=building;
}
inline void ascending(Point a,Point b,Point u,Point v,Point w,bool building,Hit& best) {
    ++best.considered;
    Span s;double za,zb;
    if(!span(a,b,u,v,w,s,za,zb)){++best.noSpan;return;}
    const double da=za-a.z,db=zb-b.z;
    if(db>=da){++best.noCrossing;return;}
    const double dLo=da+(db-da)*s.lo;
    if(dLo< -kSideEntryTolerance){++best.underside;return;}
    double t=da<=0?s.lo:da/(da-db);
    if(t<s.lo)t=s.lo;
    if(t>s.hi||t>1||t<0){++best.noCrossing;return;}
    if(best.found&&t>=best.t){++best.lostArbitration;return;}
    best.found=true;best.t=t;best.z=float(za+(zb-za)*t);best.building=building;
}
// Merge one footprint-offset sweep into the centre result. An incomplete
// offset sweep is a failed sweep (caller holds Z), never silently ignored.
inline bool mergeOffsetHit(Hit& best,bool complete,const Hit& off) {
    best.considered+=off.considered;best.filtered+=off.filtered;best.noSpan+=off.noSpan;
    best.underside+=off.underside;best.noCrossing+=off.noCrossing;best.lostArbitration+=off.lostArbitration;
    if(!complete){best.complete=false;return false;}
    if(off.found&&(!best.found||off.t<best.t)){
        const unsigned c=best.considered,f=best.filtered,n=best.noSpan,un=best.underside,nc=best.noCrossing,la=best.lostArbitration;
        best=off;
        best.considered=c;best.filtered=f;best.noSpan=n;best.underside=un;best.noCrossing=nc;best.lostArbitration=la;
    }
    return true;
}
// Stage 2b: choose between the regular-surface sweep and the floor-only (detail) sweep of the
// same chord. Decoration never outranks a real floor within a step height underneath it; a
// floor-only deck higher than that - or the only surface crossed - catches the fall. Diagnostics
// from both sweeps are summed so fall verdicts still see every candidate.
inline Hit resolveFloorOnly(const Hit& regular,const Hit& floorOnly) {
    Hit chosen = regular;
    if(floorOnly.found && (!regular.found || floorOnly.z > regular.z + W3D_COLL_FLOOR_ONLY_TOLERANCE))
        chosen = floorOnly;
    chosen.considered = regular.considered + floorOnly.considered;
    chosen.filtered = regular.filtered + floorOnly.filtered;
    chosen.noSpan = regular.noSpan + floorOnly.noSpan;
    chosen.underside = regular.underside + floorOnly.underside;
    chosen.noCrossing = regular.noCrossing + floorOnly.noCrossing;
    chosen.lostArbitration = regular.lostArbitration + floorOnly.lostArbitration;
    chosen.complete = regular.complete && floorOnly.complete;
    return chosen;
}
// Sorted union of support intervals. A tiny gap allowance is only numerical
// (sub-millimetre over the legal chord), not the old 0.35 yd sample spacing.
class Coverage {
    Span spans_[128]{};
    unsigned n_=0;
public:
    bool complete=true;
    void add(Span s) {
        if(!complete)return;
        unsigned i=0;
        constexpr double eps=1e-6;
        while(i<n_&&spans_[i].hi+eps<s.lo)++i;
        unsigned j=i;
        while(j<n_&&spans_[j].lo<=s.hi+eps){
            s.lo=std::min(s.lo,spans_[j].lo);s.hi=std::max(s.hi,spans_[j].hi);++j;
        }
        if(i==j){
            if(n_==128){complete=false;return;}
            for(unsigned k=n_;k>i;--k)spans_[k]=spans_[k-1];
            ++n_;
        }else{
            for(unsigned k=j;k<n_;++k)spans_[i+1+k-j]=spans_[k];
            n_-=j-i-1;
        }
        spans_[i]=s;
    }
    bool covered()const{return complete&&n_==1&&spans_[0].lo<=1e-6&&spans_[0].hi>=1-1e-6;}
    // Prove a subrange using real spans plus explicitly checked, bounded
    // gaps between consecutive spans. No extrapolation at either outer end.
    template<class Verify>
    bool bracketedRange(double lo,double hi,Verify verify) const {
        if(!complete||!n_||lo>hi||lo<spans_[0].lo-1e-6||hi>spans_[n_-1].hi+1e-6)return false;
        for(unsigned i=1;i<n_;++i) {
            const Span& a=spans_[i-1];const Span& b=spans_[i];
            if(a.hi>=hi||b.lo<=lo)continue;
            if(!verify(a,b))return false;
        }
        return true;
    }
    // Visit the uncovered intervals without relaxing the exact proof used by
    // airborne descent, arrivals or transport disembarkation.
    template<class Verify>
    bool verifyGaps(Verify verify) const {
        if (!complete) return false;
        double start=0;
        for (unsigned i=0;i<n_;++i) {
            if (spans_[i].lo>start+1e-6 && !verify(start,spans_[i].lo)) return false;
            start=std::max(start,spans_[i].hi);
        }
        return start>=1-1e-6 || verify(start,1.0);
    }
};
inline void support(Point a,Point b,Point u,Point v,Point w,Coverage& c) {
    Span s;double za,zb;
    if(span(a,b,u,v,w,s,za,zb)&&clipPositive(a.z-za,b.z-zb,s))c.add(s);
}
// A station transfer must be continuously supported at a reachable height,
// not merely above some distant terrain or lower building storey.
inline void supportBand(Point a,Point b,Point u,Point v,Point w,float lower,Coverage& c) {
    Span s;double za,zb;
    if(span(a,b,u,v,w,s,za,zb)&&clipPositive(a.z-za,b.z-zb,s)&&
       clipPositive(za-lower,zb-lower,s))c.add(s);
}
// Bounding cells of the segment, not only the endpoint cell. Saturation is
// explicit and fail-closed; duplicate references do not change earliest hit.
template<class Visit>
bool visitColl(const uint8_t* blob,Point a,Point b,unsigned& work,Visit visit,uint16_t skipFlags=0,unsigned* filtered=nullptr) {
    const auto& h=*reinterpret_cast<const W3dCollHeader*>(blob);
    const int n=int(h.gridN);
    const float ts=W3D_GROUND_TILE_SIZE;
    const float lx=std::min(a.x,b.x)-h.origin[0],hx=std::max(a.x,b.x)-h.origin[0];
    const float ly=std::min(a.y,b.y)-h.origin[1],hy=std::max(a.y,b.y)-h.origin[1];
    if(hx<0||hy<0||lx>ts||ly>ts)return true;
    auto cell=[&](float v){return std::clamp(int(std::clamp(v,0.0f,ts)/ts*n),0,n-1);};
    const auto* starts=reinterpret_cast<const uint32_t*>(blob+h.offCells);
    const auto* indices=reinterpret_cast<const uint32_t*>(blob+h.offIndex);
    const auto* tris=reinterpret_cast<const W3dCollTri*>(blob+h.offTris);
    for(int y=cell(ly);y<=cell(hy);++y)for(int x=cell(lx);x<=cell(hx);++x){
        for(uint32_t i=starts[y*n+x];i<starts[y*n+x+1];++i){
            if(++work>8192)return false;
            const auto& tr=tris[indices[i]];
            if(tr.flags&(W3D_COLL_WALL|skipFlags)){if(filtered)++*filtered;continue;}
            Point p[3];
            for(int k=0;k<3;++k)p[k]={h.origin[0]+tr.x[k]*W3D_COLL_XY_SCALE,
                h.origin[1]+tr.y[k]*W3D_COLL_XY_SCALE,h.origin[2]+tr.z[k]*h.zScale};
            visit(p[0],p[1],p[2],true,(tr.flags&W3D_COLL_FLOOR_ONLY)!=0);
        }
    }
    return true;
}
template<class Visit>
bool visitGround(const uint8_t* blob,Point a,Point b,unsigned& work,Visit visit) {
    const auto& h=*reinterpret_cast<const W3dGroundHeader*>(blob);
    // Adjacent exporter tiles derive their origins independently. At large
    // coordinates origin + TS can round short of the next tile origin.
    // Canonicalize only the shared outer edge of correctly placed tiles.
    auto coord = [](float origin, float grid, uint32_t tile) {
        constexpr float size = W3D_GROUND_TILE_SIZE;
        if (grid == 0 && tile < 64 &&
            origin == (31.0f - float(tile)) * size)
            return (32.0f - float(tile)) * size;
        return origin + (128-grid)*(size/128);
    };
    const float minX=std::min(a.x,b.x),maxX=std::max(a.x,b.x);
    const float minY=std::min(a.y,b.y),maxY=std::max(a.y,b.y);
    if(maxX<h.origin[0]||maxY<h.origin[1]||minX>coord(h.origin[0],0,h.tileY)||minY>coord(h.origin[1],0,h.tileX))return true;
    auto cell=[&](float v,float o){return std::clamp(int((1-std::clamp((v-o)/W3D_GROUND_TILE_SIZE,0.0f,1.0f))*128),0,127);};
    const auto* chunks=reinterpret_cast<const W3dGroundChunk*>(blob+sizeof h);
    for(int r=cell(maxX,h.origin[0]);r<=cell(minX,h.origin[0]);++r)
        for(int c=cell(maxY,h.origin[1]);c<=cell(minY,h.origin[1]);++c){
            if((work+=4)>8192)return false;
            const auto& ch=chunks[(r/8)*16+c/8];int rr=r%8,cc=c%8;
            if(!(ch.flags&W3D_GROUND_CHUNK_PRESENT)||(ch.holes&(1u<<((rr/2)*4+cc/2))))continue;
            auto p=[&](float row,float col,int index){return Point{coord(h.origin[0],row,h.tileY),coord(h.origin[1],col,h.tileX),h.origin[2]+ch.h[index]*h.zScale};};
            Point m=p(r+0.5f,c+0.5f,rr*17+9+cc),
                u=p(r,c,rr*17+cc),v=p(r,c+1,rr*17+cc+1),
                w=p(r+1,c+1,(rr+1)*17+cc+1),z=p(r+1,c,(rr+1)*17+cc);
            visit(m,u,v,false,false);visit(m,v,w,false,false);visit(m,w,z,false,false);visit(m,z,u,false,false);
        }
    return true;
}
} // namespace terrain_sweep
