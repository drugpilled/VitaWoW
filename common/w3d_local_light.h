#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <math.h>

// Optional map-local light catalog. IDs are dense catalog indices, never model IDs.
// Tile lists reference catalog IDs; a light spanning tiles is stored once.
#define W3D_LOCAL_LIGHT_VERSION 1u
typedef struct {
    uint32_t version, lightCount, groupCount, tileRefCount;
} W3dLocalLightHeader;
typedef struct {
    float pos[3], intensity, attenuationStart, attenuationEnd;
    uint8_t rgba[4], control[4];
    uint32_t firstGroup, groupCount;
} W3dLocalLight;
typedef struct {
    uint32_t tileId, placementIndex; // final PLCM index, after dungeon redistribution
} W3dLocalLightGroup;
typedef struct {
    uint32_t tileId, lightId;
} W3dLocalLightTileRef;
static_assert(sizeof(W3dLocalLight)==40,"local light stride");
static_assert(sizeof(W3dLocalLightHeader)==16,"local light header stride");
static inline bool w3d_local_lights_valid(const uint8_t* b,size_t size) {
    if(!b || size<sizeof(W3dLocalLightHeader)) return false;
    W3dLocalLightHeader h; memcpy(&h,b,sizeof h);
    const uint64_t groups=sizeof h+uint64_t(h.lightCount)*sizeof(W3dLocalLight);
    const uint64_t refs=groups+uint64_t(h.groupCount)*sizeof(W3dLocalLightGroup);
    if(h.version!=W3D_LOCAL_LIGHT_VERSION || refs+uint64_t(h.tileRefCount)*sizeof(W3dLocalLightTileRef)!=size) return false;
    uint32_t next=0;
    for(uint32_t i=0;i<h.lightCount;++i) {
        W3dLocalLight l; memcpy(&l,b+sizeof h+size_t(i)*sizeof l,sizeof l);
        if(l.firstGroup!=next || l.groupCount>h.groupCount-next) return false;
        next+=l.groupCount;
        for(float p:l.pos) if(!isfinite(p)) return false;
        if(!isfinite(l.intensity)||!isfinite(l.attenuationStart)||!isfinite(l.attenuationEnd)) return false;
    }
    if(next!=h.groupCount) return false;
    W3dLocalLightTileRef prev{};
    for(uint32_t i=0;i<h.tileRefCount;++i) {
        W3dLocalLightTileRef r; memcpy(&r,b+refs+size_t(i)*sizeof r,sizeof r);
        if(r.lightId>=h.lightCount || (i && (r.tileId<prev.tileId || (r.tileId==prev.tileId && r.lightId<=prev.lightId)))) return false;
        prev=r;
    }
    return true;
}
