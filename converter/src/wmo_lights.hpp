#pragma once
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>
#include <glm/glm.hpp>

namespace w3d {
struct RawWmoLight {
    std::array<uint8_t,48> raw{};
    uint8_t type() const { return raw[0]; }
    std::array<uint8_t,4> rgba() const { return {raw[6],raw[5],raw[4],raw[7]}; }
    // MOLT v17 (wowdev): u8 type, u8 useAtten, 2 pad, BGRA, XYZ at 8, intensity at 20, four floats at 24..39 (spot
    // rotation / unknown, kept raw), attenStart at 40, attenEnd at 44. The first layout used here put the
    // attenuation at 24 / 28; real Vanilla data read back ends of at most 1.0 yd, which gave it away.
    bool useAtten() const { return raw[1] != 0; }
    float attenStart() const { return value(40); }
    float attenEnd() const { return value(44); }
    float value(size_t offset) const {
        uint32_t bits=uint32_t(raw[offset]) | uint32_t(raw[offset+1])<<8 |
            uint32_t(raw[offset+2])<<16 | uint32_t(raw[offset+3])<<24;
        float f; std::memcpy(&f,&bits,4); return f;
    }
};
// Raw WMO XYZ, same local basis as group geometry (verify on original assets).
inline glm::vec3 placedLightPosition(const RawWmoLight& l,const glm::mat4& world) {
    return glm::vec3(world*glm::vec4(l.value(8),l.value(12),l.value(16),1.f));
}
inline uint32_t lightU32(const uint8_t* p) {
    return uint32_t(p[0]) | uint32_t(p[1])<<8 | uint32_t(p[2])<<16 | uint32_t(p[3])<<24;
}
// Missing MOLT is valid for roots without lights. Malformed chunks never publish partial results.
inline bool rootLights(const std::vector<uint8_t>& b,std::vector<RawWmoLight>& out) {
    out.clear(); std::vector<RawWmoLight> tmp; bool found=false;
    for(size_t p=0;p<b.size();) {
        if(b.size()-p<8) return false;
        uint32_t n=lightU32(&b[p+4]);
        if(n>b.size()-p-8) return false;
        if(!std::memcmp(&b[p],"TLOM",4)) {
            if(found || n%48) return false;
            found=true; tmp.resize(n/48);
            for(size_t i=0;i<tmp.size();++i) std::memcpy(tmp[i].raw.data(),&b[p+8+i*48],48);
        }
        p+=8+n;
    }
    out.swap(tmp); return true;
}
inline bool groupLightRefs(const std::vector<uint8_t>& b,size_t count,std::vector<uint16_t>& out) {
    out.clear(); std::vector<uint16_t> tmp; bool group=false,found=false;
    for(size_t p=0;p<b.size();) {
        if(b.size()-p<8) return false;
        uint32_t n=lightU32(&b[p+4]);
        const bool isGroup=!std::memcmp(&b[p],"PGOM",4);
        bool cutShort=false;
        if(n>b.size()-p-8) {   // a MOGP longer than its file (Undercity group 144) is clamped
            if(!isGroup) return false;
            n=uint32_t(b.size()-p-8); cutShort=true;
        }
        if(isGroup) {
            if(group || n<68) return false;
            group=true; const size_t end=p+8+n;
            for(size_t q=p+76;q<end;) {
                if(end-q<8) { if(cutShort) break; return false; }
                uint32_t m=lightU32(&b[q+4]);
                if(m>end-q-8) { if(cutShort) break; return false; }   // truncated tail: keep the lamps read before it
                if(!std::memcmp(&b[q],"RLOM",4)) {
                    if(found || m%2) return false;
                    found=true;
                    for(size_t i=0;i<m;i+=2) {
                        uint16_t id=uint16_t(b[q+8+i]) | uint16_t(b[q+9+i])<<8;
                        if(id>=count) return false;
                        tmp.push_back(id);
                    }
                }
                q+=8+m;
            }
            if((lightU32(&b[p+16])&0x200) && !found) return false;
        }
        p+=8+n;
    }
    if(!group) return false;
    out.swap(tmp); return true;
}
}
