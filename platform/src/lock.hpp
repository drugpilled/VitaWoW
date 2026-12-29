// Locks for the platform layer that work on the Vita too.
//
// Not std::mutex / std::condition_variable: the Vita's libstdc++ looks for pthread_cancel to tell whether a program has
// threads, nothing links it, and so a std::mutex is never set up and never locks, while a std::condition_variable calls
// the real pthread functions with that null mutex and crashes (b2449). These ask for a pthread mutex and condition
// outright. They are made at the first use, so a lock may be a global that other globals' constructors use.
#pragma once
#include <pthread.h>
#include <unistd.h>

#include <atomic>

namespace compat {

class Mutex {
public:
    constexpr Mutex() = default;
    Mutex(const Mutex&) = delete;
    Mutex& operator=(const Mutex&) = delete;
    ~Mutex() { if (made_.load(std::memory_order_acquire) == 2) pthread_mutex_destroy(&m_); }
    void lock() { pthread_mutex_lock(handle()); }
    void unlock() { pthread_mutex_unlock(&m_); }
    pthread_mutex_t* handle() {
        if (made_.load(std::memory_order_acquire) != 2) make();
        return &m_;
    }

private:
    void make() {
        int none = 0;
        if (made_.compare_exchange_strong(none, 1, std::memory_order_acq_rel)) {
            pthread_mutex_init(&m_, nullptr);
            made_.store(2, std::memory_order_release);
        } else while (made_.load(std::memory_order_acquire) != 2) usleep(20);   // (another thread is at it)
    }
    pthread_mutex_t m_{};
    std::atomic<int> made_{0};
};

class Guard {
public:
    explicit Guard(Mutex& m) : m_(m) { m_.lock(); }
    ~Guard() { m_.unlock(); }
    Guard(const Guard&) = delete;
    Guard& operator=(const Guard&) = delete;

private:
    Mutex& m_;
};

class Condition {   // waited for with the mutex held; not for globals used before main()
public:
    Condition() { pthread_cond_init(&c_, nullptr); }
    ~Condition() { pthread_cond_destroy(&c_); }
    Condition(const Condition&) = delete;
    Condition& operator=(const Condition&) = delete;
    template <class Ready> void wait(Mutex& held, Ready ready) { while (!ready()) pthread_cond_wait(&c_, held.handle()); }
    void one() { pthread_cond_signal(&c_); }
    void all() { pthread_cond_broadcast(&c_); }

private:
    pthread_cond_t c_;
};

}  // namespace compat
