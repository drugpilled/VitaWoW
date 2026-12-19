#pragma once
#include <cstdint>
#include <cstddef>

namespace terrain_guard {

// CPU-only collision payload allocations from a separately owned, aligned
// backing block. No heap allocations, no compaction of published or in-flight
// pointers. All calls run on the streamer main thread.
class CollisionReserve {
    struct Block { uint32_t offset=0, bytes=0; };
    static constexpr unsigned kBlocks=16; // 4 protected tiles x 3 assets + in-flight handoff slack
    Block blocks_[kBlocks]{};
    uint8_t* base_=nullptr;
    uint32_t capacity_=0, used_=0;
public:
    static constexpr uint32_t alignment=128;
    static constexpr uint32_t round(uint32_t n) {
        return n && n<=UINT32_MAX-(alignment-1) ? (n+alignment-1)&~(alignment-1) : 0;
    }
    void reset(uint8_t* backing=nullptr,uint32_t capacity=0) {
        base_=backing; capacity_=backing ? capacity&~(alignment-1) : 0; used_=0;
        for(auto& b:blocks_) b={};
    }
    uint32_t capacity() const { return capacity_; }
    uint32_t used() const { return used_; }
    bool owns(const void* p) const {
        const uintptr_t a=reinterpret_cast<uintptr_t>(p), b=reinterpret_cast<uintptr_t>(base_);
        return base_ && p && a>=b && a-b<capacity_;
    }
    uint8_t* acquire(uint32_t n) {
        const uint32_t bytes=round(n);
        if(!bytes || bytes>capacity_-used_) return nullptr;
        Block* slot=nullptr;
        for(auto& b:blocks_) if(!b.bytes) { slot=&b; break; }
        if(!slot) return nullptr;
        uint32_t offset=0;
        for(;;) {
            if(offset>capacity_ || bytes>capacity_-offset) return nullptr;
            uint32_t next=offset;
            for(const auto& b:blocks_) if(b.bytes && offset<b.offset+b.bytes && b.offset<offset+bytes)
                if(b.offset+b.bytes>next) next=b.offset+b.bytes;
            if(next==offset) break;
            offset=next;
        }
        *slot={offset,bytes}; used_+=bytes;
        return base_+offset;
    }
    // Returns true for any address owned by the reserve, including invalid
    // interior pointers (never send those to a general-purpose allocator).
    bool release(void* p) {
        if(!owns(p)) return false;
        const uint32_t offset=uint32_t(reinterpret_cast<uintptr_t>(p)-reinterpret_cast<uintptr_t>(base_));
        for(auto& b:blocks_) if(b.bytes && b.offset==offset) {
            used_-=b.bytes; b={}; break;
        }
        return true;
    }
};

} // namespace terrain_guard
