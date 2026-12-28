#pragma once
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <utility>

// A buffer for data read from the card on a background thread. The game is built without exceptions, so a
// std::vector that finds no memory ends the program; this one says no, and the reader tries again later or does without.
class IoBuffer {
public:
    IoBuffer() = default;
    IoBuffer(IoBuffer&& o) noexcept : p_(std::exchange(o.p_, nullptr)), size_(std::exchange(o.size_, 0)), cap_(std::exchange(o.cap_, 0)) {}
    IoBuffer& operator=(IoBuffer&& o) noexcept {
        std::swap(p_, o.p_);
        std::swap(size_, o.size_);
        std::swap(cap_, o.cap_);
        return *this;
    }
    ~IoBuffer() { std::free(p_); }

    // Room for n bytes; what was in it is lost. False: no memory, and the buffer is empty.
    bool allocate(uint32_t n) {
        if (n > cap_) {
            release();
            if (failForTest()) return false;
            p_ = (uint8_t*)std::malloc(n);
            if (!p_) return false;
            cap_ = n;
        }
        size_ = n;
        return true;
    }
    void release() {
        std::free(p_);
        p_ = nullptr;
        size_ = cap_ = 0;
    }
    uint8_t* data() { return p_; }
    const uint8_t* data() const { return p_; }
    uint32_t size() const { return size_; }
    uint32_t capacity() const { return cap_; }

#ifdef W3D_PC_TEST
    static inline std::atomic<bool> noMemory{false};   // tests: every new block is refused
    static inline std::atomic<uint32_t> refused{0};
#endif

private:
    static bool failForTest() {
#ifdef W3D_PC_TEST
        if (noMemory) { ++refused; return true; }
#endif
        return false;
    }
    uint8_t* p_ = nullptr;
    uint32_t size_ = 0, cap_ = 0;
};
