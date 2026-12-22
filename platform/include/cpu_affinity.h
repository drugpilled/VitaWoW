// cpu_affinity.h — WoWVita: optional fourth CPU core (CapUnlocker) support.
//
// The Vita reserves core 3 for system processes. The CapUnlocker kernel plugin removes the
// kernel's isIllegalAffinity check, after which a game thread may include the system-core bit
// (0x80000) in its affinity mask; without the plugin the assignment is rejected and the mask
// is unchanged. There is no handshake to negotiate: capability is established by probing
// (try the bit on a sacrificial thread, read the mask back, restore) and every real assignment
// is verified by read-back, falling back to the three-core mask on any mismatch. The feature
// is off by default and never required: with it off, or without CapUnlocker, every thread
// gets exactly the mask it got before this file existed.
//
// Placement (unchanged from before, plus the optional expansion):
//   main thread        core 0
//   pose/animation     core 2 (the frame waits on it; never expanded)
//   background workers cores 1-2, expanded to 1-3 when enabled and available
// Nothing is ever pinned exclusively to core 3, so system bursts there cannot stall a worker
// that has nowhere else to run.
#pragma once
#include <cstdint>

namespace compat {
namespace cpu {

constexpr uint32_t kMaskUser0 = 0x10000;   // SCE_KERNEL_CPU_MASK_USER_0
constexpr uint32_t kMaskUser1 = 0x20000;   // SCE_KERNEL_CPU_MASK_USER_1
constexpr uint32_t kMaskUser2 = 0x40000;   // SCE_KERNEL_CPU_MASK_USER_2
constexpr uint32_t kMaskSystem = 0x80000;  // core 3; no USER_3 constant exists, this is the bit CapUnlocker unlocks

enum class ThreadClass : uint8_t { Main, Pose, Worker };

// The mask a thread class runs with in standard three-core mode.
constexpr uint32_t baseMask(ThreadClass c) {
    return c == ThreadClass::Main ? kMaskUser0 : c == ThreadClass::Pose ? kMaskUser2 : (kMaskUser1 | kMaskUser2);
}
// The mask requested for a thread class. Only workers expand, and only when the fourth core
// is both available (probe) and enabled (setting); every other combination is bit-identical
// to baseMask, which is what keeps the no-CapUnlocker and disabled configurations unchanged.
constexpr uint32_t desiredMask(ThreadClass c, bool available, bool enabled) {
    return (c == ThreadClass::Worker && available && enabled) ? (baseMask(c) | kMaskSystem) : baseMask(c);
}

struct ProbeResult {
    bool available = false;
    uint32_t original = 0, attempted = 0, readback = 0;
    int rc = 0;
};
// Probe logic against a backend (get: current mask; set: assign, returns <0 on error). The
// read-back decides, not the return code: a malfunctioning plugin can report success without
// the bit sticking. The original mask is always restored.
template <typename Get, typename Set>
ProbeResult runProbe(Get get, Set set) {
    ProbeResult r;
    r.original = get();
    r.attempted = r.original | kMaskSystem;
    r.rc = set(r.attempted);
    r.readback = get();
    r.available = r.rc >= 0 && (r.readback & kMaskSystem) != 0;
    set(r.original);
    return r;
}

struct ApplyResult {
    uint32_t requested = 0, actual = 0;
    bool fellBack = false;
};
// Assign `desired`, verify by read-back, and on any mismatch restore `fallback` (the
// three-core mask). Never leaves a thread with a mask nobody asked for.
template <typename Get, typename Set>
ApplyResult applyMask(Get get, Set set, uint32_t desired, uint32_t fallback) {
    ApplyResult r;
    r.requested = desired;
    const int rc = set(desired);
    r.actual = get();
    if (rc < 0 || r.actual != desired) {
        set(fallback);
        r.actual = get();
        r.fellBack = true;
    }
    return r;
}

struct ThreadInfo {
    uint32_t id = 0;          // SceUID on Vita, 0 elsewhere
    int core = -1, prio = 0;  // as requested by the game (3DS semantics)
    ThreadClass cls = ThreadClass::Worker;
    uint32_t original = 0;    // mask inherited at placement, before we touched it
    uint32_t requested = 0;   // last mask we asked for
    uint32_t actual = 0;      // last mask read back
};

struct Status {
    bool probed = false;
    bool available = false;   // probe found core 3 assignable (CapUnlocker working)
    bool enabled = false;     // the setting
    bool utilized = false;    // at least one registered worker actually carries the core-3 bit
    int workers = 0;          // registered background workers (pose excluded)
    int fallbacks = 0;        // assignments that fell back to the three-core mask, cumulative
    ProbeResult probe;
};

// Probe once (cached) on a sacrificial thread; never on the main thread. Returns availability.
// Safe to call when disabled: probing changes no worker's mask. Off Vita: always false.
bool probeFourthCore();
// Apply the setting live: registered workers are reassigned (expanded or restored to their
// three-core masks), each verified by read-back. Enabling probes first if needed; if the
// fourth core is unavailable this is a no-op for masks (status reports enabled but not utilized).
void setFourthCoreEnabled(bool on);
Status status();
// Registered threads for diagnostics (.dbg cpu): count, then per-index snapshot.
int threadCount();
bool threadInfo(int index, ThreadInfo* out);
// Re-verify every registered worker's mask against the desired one and repair drift (e.g.
// after suspend/resume, where the system may reclaim core 3). Returns repairs made.
int reverify();

#if defined(__GNUC__) && !defined(W3D_CPU_AFFINITY_IMPLEMENTATION)
// Weak fallbacks so host harnesses that compile game sources without linking ctru_common.cpp
// (render/item-tooltip test rigs) still link: they report "no fourth core", which is the truth
// off Vita. noinline keeps callers going through the symbol, so when ctru_common.cpp IS linked
// its strong definitions win. ctru_common.cpp defines W3D_CPU_AFFINITY_IMPLEMENTATION to skip
// these and provide the real ones.
__attribute__((weak, noinline)) bool probeFourthCore() { return false; }
__attribute__((weak, noinline)) void setFourthCoreEnabled(bool) {}
__attribute__((weak, noinline)) Status status() { return Status{}; }
__attribute__((weak, noinline)) int threadCount() { return 0; }
__attribute__((weak, noinline)) bool threadInfo(int, ThreadInfo*) { return false; }
__attribute__((weak, noinline)) int reverify() { return 0; }
#endif

}  // namespace cpu
}  // namespace compat
