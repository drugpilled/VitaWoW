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
public:
    void clear() {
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
        counts_.resize(h.lightCount,0);return true;
    }
    void attach(uint32_t tile,std::vector<uint32_t>& ids) {
        if(!ids.empty()) return;
        auto it=std::lower_bound(refs_.begin(),refs_.end(),tile,[](const auto& r,uint32_t t){return r.tileId<t;});
        for(;it!=refs_.end()&&it->tileId==tile;++it) {
            ids.push_back(it->lightId);++counts_[it->lightId];
        }
    }
    void detach(std::vector<uint32_t>& ids) {
        for(auto id:ids) if(id<counts_.size()&&counts_[id]) --counts_[id];
        ids.clear();
    }
    uint32_t references(uint32_t id) const {return id<counts_.size()?counts_[id]:0;}
    const W3dLocalLight* active(uint32_t id) const {return references(id)?&lights_[id]:nullptr;}
    size_t size() const {return lights_.size();}
    const std::vector<W3dLocalLightGroup>& groups() const {return groups_;}
};
