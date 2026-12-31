#pragma once
#include <algorithm>
#include <cstdint>

// How much of the newlib heap is free, cheap enough to ask every frame (#358). mallinfo() walks every free
// block of the heap: with the offline world loaded that was 66 ms of every frame on the Vita (build 2423). What
// the heap has never handed out is known without a walk, so the walk runs only when that part is small, and
// then at most once a second, or every five seconds while plenty was free and the heap has not moved. The answer is never more than what was really free when last measured.
struct HeapWatch {
    static constexpr uint32_t kPlenty = 16u << 20;   // this much never handed out: no need to look closer
    static constexpr uint32_t kWalkMs = 1000;
    // With this much free at the last walk and the heap's end about where it was, the next one can wait.
    static constexpr uint32_t kComfortable = 48u << 20, kSettled = 1u << 20, kSlowWalkMs = 5000;

    // total: the heap's size. breakAt(): the heap's current end (sbrk(0)). walk(arena, used): mallinfo's numbers.
    template <class Break, class Walk>
    uint32_t freeNow(uint32_t total, uint32_t nowMs, Break breakAt, Walk walk) {
        const uintptr_t end = breakAt();
        if (known_ && untouched(total, end) >= kPlenty) return untouched(total, end);
        const bool settled = known_ && freeAtWalk_ >= kComfortable &&
                             (end > endAtWalk_ ? end - endAtWalk_ : endAtWalk_ - end) < kSettled;
        if (!known_ || nowMs - walkedMs_ >= (settled ? kSlowWalkMs : kWalkMs)) {
            uint32_t arena = 0, used = 0;
            walk(arena, used);
            arena_ = arena;
            endAtWalk_ = end;
            walkedMs_ = nowMs;
            freeAtWalk_ = total > used ? total - used : 0;
            known_ = true;
        }
        return std::max(untouched(total, end), freeAtWalk_);
    }

private:
    uint32_t untouched(uint32_t total, uintptr_t end) const {
        const int64_t arena = (int64_t)arena_ + ((int64_t)end - (int64_t)endAtWalk_);
        return arena <= 0 ? total : arena < (int64_t)total ? (uint32_t)((int64_t)total - arena) : 0;
    }
    bool known_ = false;
    uint32_t arena_ = 0, freeAtWalk_ = 0, walkedMs_ = 0;
    uintptr_t endAtWalk_ = 0;
};
