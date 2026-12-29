// command_ring.hpp - WoWVita: the queue between the game (one producer) and the drawing thread (one consumer).
//
// Variable-length records in one block of memory, no allocation and no lock per record. Positions are byte counts that
// only grow (they wrap at 2^32, which the capacity divides), so "has the consumer passed here" is one signed difference.
// A sleeping side is woken through a condition variable: the consumer when enough was queued (or somebody waits), the
// producer when the position it waits for was passed.
#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <vector>

namespace compat {

struct CommandHead {
    uint32_t bytes;   // the whole record, a multiple of 8
    uint32_t op;      // 0: nothing here, the record only fills the end of the block
};

class CommandRing {
public:
    static constexpr uint32_t kWakeBytes = 8192;   // queued before a sleeping consumer is woken (some twenty draws)

    // capacity: a power of two; hold: the consumer runs only as far as somebody waits for (a test: everything as late as allowed)
    explicit CommandRing(uint32_t capacity, bool hold = false)
        : mem_((capacity + 7) / 8), cap_(capacity), hold_(hold) {}

    // ---- the producer
    // Room for a record of n bytes; fill it, then commit(). Waits while the consumer is a whole block behind.
    CommandHead* reserve(uint32_t n, uint32_t op) {
        n = (n + 7) & ~7u;
        uint32_t h = head_.load(std::memory_order_relaxed);
        const uint32_t toEnd = cap_ - (h & (cap_ - 1));
        if (n > toEnd) {   // records never wrap: fill the rest
            waitRoom(h, toEnd);
            *at(h) = {toEnd, 0};
            h += toEnd;
            head_.store(h, std::memory_order_release);
        }
        waitRoom(h, n);
        CommandHead* c = at(h);
        *c = {n, op};
        return c;
    }
    void commit(const CommandHead* c) {
        const uint32_t h = head_.load(std::memory_order_relaxed) + c->bytes;
        head_.store(h, std::memory_order_seq_cst);
        if (!hold_ && h - woken_ >= kWakeBytes) wake();
    }
    void wake() {   // what is queued should be worked on now
        woken_ = head_.load(std::memory_order_relaxed);
        if (hold_) return;
        if (asleep_.load(std::memory_order_seq_cst)) {
            std::lock_guard<std::mutex> g(m_);
            work_.notify_one();
        }
    }
    uint32_t written() const { return head_.load(std::memory_order_acquire); }
    uint32_t done() const { return tail_.load(std::memory_order_acquire); }
    bool passed(uint32_t pos) const { return (int32_t)(done() - pos) >= 0; }
    bool idle() const { return done() == written(); }

    // Until the consumer has passed pos (any thread but the consumer's).
    void waitFor(uint32_t pos) {
        if (passed(pos)) return;
        std::unique_lock<std::mutex> g(m_);
        if (!limitSet_ || (int32_t)(pos - limit_) > 0) { limit_ = pos; limitSet_ = true; }
        waiters_.fetch_add(1, std::memory_order_seq_cst);
        work_.notify_one();
        passed_.wait(g, [&] { return (int32_t)(tail_.load(std::memory_order_seq_cst) - pos) >= 0; });
        waiters_.fetch_sub(1, std::memory_order_relaxed);
    }

    // ---- the consumer
    // The next record, or nullptr when there is none now (then sleep()).
    CommandHead* next() {
        for (;;) {
            const uint32_t t = tail_.load(std::memory_order_relaxed);
            if (t == head_.load(std::memory_order_acquire)) return nullptr;
            if (hold_) {
                std::lock_guard<std::mutex> g(m_);
                if (!limitSet_ || (int32_t)(limit_ - t) <= 0) return nullptr;
            }
            CommandHead* c = at(t);
            if (c->op) return c;
            finish(c);
        }
    }
    void finish(const CommandHead* c) {   // the record was carried out: its memory is the producer's again
        tail_.store(tail_.load(std::memory_order_relaxed) + c->bytes, std::memory_order_seq_cst);
        if (waiters_.load(std::memory_order_seq_cst)) {
            std::lock_guard<std::mutex> g(m_);
            passed_.notify_all();
        }
    }
    void sleep() {
        std::unique_lock<std::mutex> g(m_);
        asleep_.store(true, std::memory_order_seq_cst);
        work_.wait(g, [&] {
            const uint32_t t = tail_.load(std::memory_order_relaxed);
            if (t == head_.load(std::memory_order_seq_cst)) return false;
            return !hold_ || (limitSet_ && (int32_t)(limit_ - t) > 0);
        });
        asleep_.store(false, std::memory_order_relaxed);
    }

private:
    CommandHead* at(uint32_t pos) { return (CommandHead*)((uint8_t*)mem_.data() + (pos & (cap_ - 1))); }
    void waitRoom(uint32_t h, uint32_t n) {
        const uint32_t need = h + n - cap_;   // the position the consumer must have passed
        if ((int32_t)(need - tail_.load(std::memory_order_acquire)) > 0) waitFor(need);
    }

    std::vector<uint64_t> mem_;
    const uint32_t cap_;
    const bool hold_;
    std::atomic<uint32_t> head_{0}, tail_{0};
    uint32_t woken_ = 0;
    std::atomic<bool> asleep_{false};
    std::atomic<int> waiters_{0};
    std::mutex m_;
    std::condition_variable work_, passed_;
    uint32_t limit_ = 0;      // (m_ held) how far somebody waits for
    bool limitSet_ = false;
};

}  // namespace compat
