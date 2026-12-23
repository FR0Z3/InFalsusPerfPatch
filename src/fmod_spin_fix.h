#pragma once

#include <atomic>
#include <cstdint>

namespace mousefix {

// Layer 13: Pure-logic pacing state machine for Game.Audio.dll!_k._jG::_dtA (FMOD-UpdateThread).
//
// The game's FMOD update thread runs a 120 Hz loop (period = 1/120 s = 8.333 ms) polling
// ifapp_time_native.dll!ifapp_time_native_now_ticks() with zero Sleep/Yield, pinning 1 CPU core
// at 100% permanently.
//
// By hooking FMOD.System::update(0) (whose sole caller is _dtA) we learn the exact FMOD-UpdateThread
// TID and the moment each 120 Hz update completes. On subsequent now_ticks() calls from that thread
// only, we yield the CPU in 1 ms slices while >1.5 ms remains before the next 8.333 ms beat, then
// stop sleeping for the final 1.5 ms so the original loop hits the exact 120 Hz cadence.
class FmodSpinPacer {
public:
    static constexpr double kTargetPeriodMs = 1000.0 / 120.0; // 8.3333... ms
    static constexpr double kWakeGuardMs = 1.5;               // Stop sleeping >=1.5 ms before beat
    static constexpr double kMaxSleepWindowMs = kTargetPeriodMs - kWakeGuardMs; // ~6.833 ms
    static constexpr uint32_t kSleepSliceMs = 1;

    void Reset() {
        fmod_tid_.store(0, std::memory_order_relaxed);
        last_update_qpc_.store(0, std::memory_order_relaxed);
        ticks_since_update_.store(0, std::memory_order_relaxed);
        total_sleeps_.store(0, std::memory_order_relaxed);
    }

    // Called immediately after FMOD.System::update() returns on FMOD-UpdateThread.
    void OnFmodUpdateComplete(uint32_t current_tid, int64_t now_qpc) {
        if (current_tid != 0) {
            fmod_tid_.store(current_tid, std::memory_order_relaxed);
        }
        last_update_qpc_.store(now_qpc, std::memory_order_release);
        ticks_since_update_.store(0, std::memory_order_release);
    }

    // Fast path for non-FMOD threads: single atomic load + compare.
    // Returns sleep duration in milliseconds (0 = do not sleep, 1 = sleep 1 ms).
    uint32_t ComputeSleepMs(uint32_t current_tid, int64_t now_qpc, int64_t qpc_freq) {
        const uint32_t target_tid = fmod_tid_.load(std::memory_order_relaxed);
        if (target_tid == 0 || current_tid != target_tid || qpc_freq <= 0) {
            return 0;
        }

        const uint32_t call_idx = ticks_since_update_.fetch_add(1, std::memory_order_relaxed) + 1;
        // Call #1 immediately after FMOD.System::update() sets nextUpdate = GetTime() at 0x36f75b;
        // never delay it so the 8.333 ms baseline timestamp stays exact.
        if (call_idx < 2) {
            return 0;
        }

        const int64_t last_qpc = last_update_qpc_.load(std::memory_order_acquire);
        if (last_qpc <= 0 || now_qpc < last_qpc) {
            return 0;
        }

        const double elapsed_ms =
            (static_cast<double>(now_qpc - last_qpc) * 1000.0) / static_cast<double>(qpc_freq);
        if (elapsed_ms >= kMaxSleepWindowMs) {
            return 0;
        }

        total_sleeps_.fetch_add(1, std::memory_order_relaxed);
        return kSleepSliceMs;
    }

    uint32_t TrackedTid() const { return fmod_tid_.load(std::memory_order_relaxed); }

    uint64_t DrainSleepCount() {
        return total_sleeps_.exchange(0, std::memory_order_relaxed);
    }

private:
    std::atomic<uint32_t> fmod_tid_{0};
    std::atomic<int64_t> last_update_qpc_{0};
    std::atomic<uint32_t> ticks_since_update_{0};
    std::atomic<uint64_t> total_sleeps_{0};
};

} // namespace mousefix
