#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace reads {
// The worker pops the back. Keep physics ahead of visual work, then
// distance band, pack and offset. Large custom bands use the full comparator.
template<class Job> struct Queue {
    std::vector<Job*> scratch;
    static bool fileOrder(const Job* a,const Job* b) {
        return a->file!=b->file ? a->file>b->file : a->offset>b->offset;
    }
    static bool before(const Job* a,const Job* b) {
        if (a->critical!=b->critical) return !a->critical;
        if (a->key!=b->key) return a->key>b->key;
        return fileOrder(a,b);
    }
    void order(std::vector<Job*>& jobs) {
        constexpr int bands=32;
        std::array<size_t,2*bands> ends{};
        if (std::is_sorted(jobs.begin(),jobs.end(),before)) return;
        if (jobs.size()<64 || std::any_of(jobs.begin(),jobs.end(),[](const Job* j) {
                return j->key<0 || j->key>=bands;
            })) {
            std::sort(jobs.begin(),jobs.end(),before);
            return;
        }
        auto bucket=[](const Job* j) { return (j->critical ? bands : 0)+bands-1-int(j->key); };
        for (const Job* j:jobs) ++ends[bucket(j)];
        size_t total=0;
        for (auto& n:ends) { size_t count=n; n=total; total+=count; }
        scratch.resize(total);
        for (Job* j:jobs) scratch[ends[bucket(j)]++]=j;
        size_t start=0;
        for (auto end:ends) {
            auto a=scratch.begin()+start, b=scratch.begin()+end;
            if (!std::is_sorted(a,b,fileOrder)) std::sort(a,b,fileOrder);
            start=end;
        }
        jobs.swap(scratch);
        scratch.clear();
    }
};

// Stable compaction replaces one vector erase per accepted read. Repeat
// when the span grows so a later bridge can admit an earlier request.
template<class Job>
void neighbours(Job* seed, std::vector<Job*>& jobs, std::vector<Job*>& batch, uint32_t gap, uint32_t span) {
    uint64_t lo=seed->offset, hi=lo+seed->size;
    for (;;) {
        size_t keep=0;
        for (Job* j:jobs) {
            const uint64_t a=j->offset, b=a+j->size;
            if (j->file==seed->file && j->size && b+gap>=lo && a<=hi+gap &&
                std::max(hi,b)-std::min(lo,a)<=span) {
                lo=std::min(lo,a);
                hi=std::max(hi,b);
                batch.push_back(j);
            } else {
                if (jobs[keep]!=j) jobs[keep]=j;
                ++keep;
            }
        }
        if (keep==jobs.size()) return;
        jobs.resize(keep);
    }
}
}
