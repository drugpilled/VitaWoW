#pragma once
#include "w3d_local_light.h"
#include <vector>
#include <algorithm>

// Main-thread ownership only. Catalog IDs remain stable until map shutdown.
class LocalLightCatalog {
    std::vector<W3dLocalLight> lights_;
    std::vector<W3dLocalLightGroup> groups_;
    std::vector<W3dLocalLightTileRef> refs_;
    std::vector<uint32_t> counts_;
    std::vector<uint32_t> mask_;
    uint32_t active_=0;
public:
    void clear() {
        active_=0;
        std::vector<uint32_t>().swap(mask_);
        std::vector<W3dLocalLight>().swap(lights_);
        std::vector<W3dLocalLightGroup>().swap(groups_);
        std::vector<W3dLocalLightTileRef>().swap(refs_);
        std::vector<uint32_t>().swap(counts_);
    }
    bool load(const uint8_t* b,size_t size) {
        clear();
        if(!w3d_local_lights_valid(b,size)) return false;
        W3dLocalLightHeader h; memcpy(&h,b,sizeof h);
        size_t off=sizeof h;
        auto read=[&](auto& v,uint32_t n) {
            v.resize(n);size_t bytes=v.size()*sizeof(v[0]);
            if(bytes) memcpy(v.data(),b+off,bytes);
            off+=bytes;
        };
        read(lights_,h.lightCount);read(groups_,h.groupCount);read(refs_,h.tileRefCount);
        mask_.resize((size_t(h.lightCount)+31)/32);
        counts_.resize(h.lightCount,0);return true;
    }
    void attach(uint32_t tile,std::vector<uint32_t>& ids) {
        if(!ids.empty()) return;
        auto it=std::lower_bound(refs_.begin(),refs_.end(),tile,[](const auto& r,uint32_t t){return r.tileId<t;});
        for(;it!=refs_.end()&&it->tileId==tile;++it) {
            ids.push_back(it->lightId);
            if(!counts_[it->lightId]++) { ++active_; mask_[it->lightId/32] |= 1u<<(it->lightId%32); }
        }
    }
    void detach(std::vector<uint32_t>& ids) {
        for(auto id:ids) if(id<counts_.size()&&counts_[id]&&!--counts_[id]) { --active_; mask_[id/32] &= ~(1u<<(id%32)); }
        ids.clear();
    }
    template<class Visit> void eachActive(Visit visit) const {
        if (!active_) return;
        for (uint32_t i=0;i<mask_.size();++i)
            for (uint32_t bits=mask_[i];bits;bits&=bits-1)
                visit(i*32+__builtin_ctz(bits));
    }
    uint32_t references(uint32_t id) const {return id<counts_.size()?counts_[id]:0;}
    const W3dLocalLight* active(uint32_t id) const {return references(id)?&lights_[id]:nullptr;}
    size_t size() const {return lights_.size();}
    uint32_t activeCount() const {return active_;}
    const W3dLocalLight& light(uint32_t id) const {return lights_[id];}   // id < size()
    size_t tileRefCount() const {return refs_.size();}
    // Resident heap bytes of the arrays (capacity, not size: what the allocator actually holds).
    size_t residentBytes() const {
        return lights_.capacity()*sizeof(W3dLocalLight)+groups_.capacity()*sizeof(W3dLocalLightGroup)+
            refs_.capacity()*sizeof(W3dLocalLightTileRef)+(counts_.capacity()+mask_.capacity())*sizeof(uint32_t);
    }
    const std::vector<W3dLocalLightGroup>& groups() const {return groups_;}
};
