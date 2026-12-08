#pragma once

#include <atomic>
#include <cstdint>
#include <cstring>

namespace mousefix {

// Dynamically reflected structural layout of GameScene's AudioClockTracker field
// (zero hardcoded offsets, zero obfuscated symbol names).
struct AudioClockTrackerLayout {
    int32_t offGameSceneTracker = -1; // offset of AudioClockTracker reference field on GameScene
    int32_t offThread = -1;           // offset of System.Threading.Thread field on AudioClockTracker
    int32_t offMre = -1;              // offset of System.Threading.ManualResetEventSlim field on AudioClockTracker
    int32_t offIsRunning = -1;        // offset of System.Boolean running flag on AudioClockTracker

    // Optional inner FMOD disposable wrapper held by AudioClockTracker
    int32_t offInner = -1;
    int32_t offInnerDisposable = -1;
    void* fnInnerDispose = nullptr;

    bool IsValid() const {
        return offGameSceneTracker >= 0 &&
               offThread >= 0 &&
               offMre >= 0 &&
               offIsRunning >= 0 &&
               offThread != offMre &&
               offThread != offIsRunning &&
               offMre != offIsRunning;
    }

    bool HasInnerDisposable() const {
        return offInner >= 0 && offInnerDisposable >= 0 && fnInnerDispose != nullptr;
    }
};

struct AudioCleanupResult {
    bool trackerFound = false;
    bool hadActiveThread = false;
    bool threadJoined = false;
    bool threadTimedOut = false;
    bool innerDisposed = false;
};

// Replicates the forgotten AudioClockTracker.Stop() cleanup inside GameScene.OnDestroy():
//   1. If tracker->thread != nullptr:
//        tracker->isRunning = false;
//        release fence;
//        tracker->mre?.Set();
//        bool joined = tracker->thread.Join(joinTimeoutMs);
//        if (joined) tracker->thread = nullptr;
//   2. Only when no worker thread remains running, idempotently Dispose() and null out
//      tracker->inner->disposable and tracker->inner so FMOD audio resources are freed too.
//
// Forward-compatible: if a future official patch fixes GameScene.OnDestroy() and clears
// tracker->thread / tracker->inner itself, this becomes a zero-cost no-op.
template <typename FnMreSet, typename FnThreadJoinMs, typename FnDispose>
AudioCleanupResult CleanupLeakedAudioClockTracker(void* gameScene,
                                                  const AudioClockTrackerLayout& layout,
                                                  int32_t joinTimeoutMs,
                                                  FnMreSet&& onMreSet,
                                                  FnThreadJoinMs&& onThreadJoinMs,
                                                  FnDispose&& onInnerDispose) {
    AudioCleanupResult res{};
    if (!gameScene || !layout.IsValid()) {
        return res;
    }

    auto* sceneBytes = reinterpret_cast<uint8_t*>(gameScene);
    uint8_t* trackerBytes = nullptr;
    std::memcpy(&trackerBytes, sceneBytes + layout.offGameSceneTracker, sizeof(trackerBytes));
    if (!trackerBytes) {
        return res;
    }
    res.trackerFound = true;

    void* threadObj = nullptr;
    void* mreObj = nullptr;
    std::memcpy(&threadObj, trackerBytes + layout.offThread, sizeof(threadObj));
    std::memcpy(&mreObj, trackerBytes + layout.offMre, sizeof(mreObj));

    bool safeToDisposeInner = true;

    if (threadObj != nullptr) {
        res.hadActiveThread = true;

        const uint8_t zero = 0;
        std::memcpy(trackerBytes + layout.offIsRunning, &zero, sizeof(zero));
        std::atomic_thread_fence(std::memory_order_release);

        if (mreObj != nullptr) {
            onMreSet(mreObj);
        }

        const bool joined = onThreadJoinMs(threadObj, joinTimeoutMs);
        if (joined) {
            res.threadJoined = true;
            void* nullPtr = nullptr;
            std::memcpy(trackerBytes + layout.offThread, &nullPtr, sizeof(nullPtr));
        } else {
            // Defensive: never dispose inner resources if the worker thread failed to stop in time.
            res.threadTimedOut = true;
            safeToDisposeInner = false;
        }
    }

    if (safeToDisposeInner && layout.HasInnerDisposable()) {
        uint8_t* innerBytes = nullptr;
        std::memcpy(&innerBytes, trackerBytes + layout.offInner, sizeof(innerBytes));
        if (innerBytes != nullptr) {
            void* dispObj = nullptr;
            std::memcpy(&dispObj, innerBytes + layout.offInnerDisposable, sizeof(dispObj));
            if (dispObj != nullptr) {
                onInnerDispose(dispObj, layout.fnInnerDispose);
                void* nullPtr = nullptr;
                std::memcpy(innerBytes + layout.offInnerDisposable, &nullPtr, sizeof(nullPtr));
                res.innerDisposed = true;
            }
            void* nullPtr = nullptr;
            std::memcpy(trackerBytes + layout.offInner, &nullPtr, sizeof(nullPtr));
        }
    }

    return res;
}

} // namespace mousefix
