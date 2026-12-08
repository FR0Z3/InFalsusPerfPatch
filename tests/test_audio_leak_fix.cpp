#include "audio_leak_fix.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

using mousefix::AudioCleanupResult;
using mousefix::AudioClockTrackerLayout;
using mousefix::CleanupLeakedAudioClockTracker;

namespace {

void Expect(bool cond, const char* expr, int line) {
    if (!cond) {
        std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
        std::exit(1);
    }
}

#define CHECK(expr) Expect((expr), #expr, __LINE__)

struct FakeInnerWrapper {
    uint64_t hdr0 = 0;
    uint64_t hdr1 = 0;
    void* disposableSound = nullptr; // +0x10
};

struct FakeTracker {
    uint64_t hdr0 = 0;
    uint64_t hdr1 = 0;
    FakeInnerWrapper* inner = nullptr; // +0x10
    void* thread = nullptr;            // +0x18
    void* mre = nullptr;               // +0x20
    uint8_t isRunning = 0;             // +0x28
    uint8_t pad[7]{};
};

struct FakeGameScene {
    uint8_t pad[0x1E8]{};
    FakeTracker* tracker = nullptr; // +0x1E8
};

AudioClockTrackerLayout MakeLayout(void* fakeDisposeFn) {
    AudioClockTrackerLayout layout{};
    layout.offGameSceneTracker = static_cast<int32_t>(offsetof(FakeGameScene, tracker));
    layout.offThread = static_cast<int32_t>(offsetof(FakeTracker, thread));
    layout.offMre = static_cast<int32_t>(offsetof(FakeTracker, mre));
    layout.offIsRunning = static_cast<int32_t>(offsetof(FakeTracker, isRunning));
    layout.offInner = static_cast<int32_t>(offsetof(FakeTracker, inner));
    layout.offInnerDisposable = static_cast<int32_t>(offsetof(FakeInnerWrapper, disposableSound));
    layout.fnInnerDispose = fakeDisposeFn;
    return layout;
}

void TestNormalLeakedThreadAndInnerCleanup() {
    void* fakeThread = reinterpret_cast<void*>(0x1111);
    void* fakeMre = reinterpret_cast<void*>(0x2222);
    void* fakeSound = reinterpret_cast<void*>(0x3333);
    void* fakeDisposeFn = reinterpret_cast<void*>(0x4444);

    FakeInnerWrapper inner{};
    inner.disposableSound = fakeSound;

    FakeTracker tracker{};
    tracker.inner = &inner;
    tracker.thread = fakeThread;
    tracker.mre = fakeMre;
    tracker.isRunning = 1;

    FakeGameScene scene{};
    scene.tracker = &tracker;

    std::vector<int> callOrder;
    AudioCleanupResult res = CleanupLeakedAudioClockTracker(
        &scene,
        MakeLayout(fakeDisposeFn),
        500,
        [&](void* mre) {
            CHECK(mre == fakeMre);
            // isRunning MUST already be cleared to 0 before waking the event
            CHECK(tracker.isRunning == 0);
            callOrder.push_back(1);
        },
        [&](void* th, int32_t timeoutMs) -> bool {
            CHECK(th == fakeThread);
            CHECK(timeoutMs == 500);
            CHECK(tracker.isRunning == 0);
            callOrder.push_back(2);
            return true;
        },
        [&](void* dispObj, void* fnPtr) {
            CHECK(dispObj == fakeSound);
            CHECK(fnPtr == fakeDisposeFn);
            // Thread must already have joined & been cleared before disposing inner handle
            CHECK(tracker.thread == nullptr);
            callOrder.push_back(3);
        });

    CHECK(res.trackerFound);
    CHECK(res.hadActiveThread);
    CHECK(res.threadJoined);
    CHECK(!res.threadTimedOut);
    CHECK(res.innerDisposed);
    CHECK(callOrder.size() == 3 && callOrder[0] == 1 && callOrder[1] == 2 && callOrder[2] == 3);
    CHECK(tracker.isRunning == 0);
    CHECK(tracker.thread == nullptr);
    CHECK(tracker.inner == nullptr);
    CHECK(inner.disposableSound == nullptr);
}

void TestForwardCompatNoOpWhenAlreadyCleaned() {
    FakeTracker tracker{};
    tracker.inner = nullptr;
    tracker.thread = nullptr;
    tracker.mre = reinterpret_cast<void*>(0x2222);
    tracker.isRunning = 0;

    FakeGameScene scene{};
    scene.tracker = &tracker;

    int calls = 0;
    AudioCleanupResult res = CleanupLeakedAudioClockTracker(
        &scene,
        MakeLayout(reinterpret_cast<void*>(0x4444)),
        500,
        [&](void*) { ++calls; },
        [&](void*, int32_t) -> bool { ++calls; return true; },
        [&](void*, void*) { ++calls; });

    CHECK(res.trackerFound);
    CHECK(!res.hadActiveThread);
    CHECK(!res.threadJoined);
    CHECK(!res.threadTimedOut);
    CHECK(!res.innerDisposed);
    CHECK(calls == 0);
}

void TestTimeoutSkipsInnerDisposeSafely() {
    void* fakeThread = reinterpret_cast<void*>(0x1111);
    void* fakeMre = reinterpret_cast<void*>(0x2222);
    void* fakeSound = reinterpret_cast<void*>(0x3333);

    FakeInnerWrapper inner{};
    inner.disposableSound = fakeSound;

    FakeTracker tracker{};
    tracker.inner = &inner;
    tracker.thread = fakeThread;
    tracker.mre = fakeMre;
    tracker.isRunning = 1;

    FakeGameScene scene{};
    scene.tracker = &tracker;

    int disposeCalls = 0;
    AudioCleanupResult res = CleanupLeakedAudioClockTracker(
        &scene,
        MakeLayout(reinterpret_cast<void*>(0x4444)),
        500,
        [](void*) {},
        [](void*, int32_t) -> bool { return false; }, // simulate Join timeout
        [&](void*, void*) { ++disposeCalls; });

    CHECK(res.trackerFound);
    CHECK(res.hadActiveThread);
    CHECK(!res.threadJoined);
    CHECK(res.threadTimedOut);
    CHECK(!res.innerDisposed);
    CHECK(disposeCalls == 0);
    CHECK(tracker.isRunning == 0);
    CHECK(tracker.thread == fakeThread);
    CHECK(tracker.inner == &inner);
    CHECK(inner.disposableSound == fakeSound);
}

void TestNullAndThreadOnlyLayoutSafe() {
    AudioCleanupResult rNull = CleanupLeakedAudioClockTracker(
        nullptr,
        MakeLayout(nullptr),
        500,
        [](void*) {},
        [](void*, int32_t) -> bool { return true; },
        [](void*, void*) {});
    CHECK(!rNull.trackerFound);

    // Layout without optional inner disposable still stops thread cleanly
    AudioClockTrackerLayout threadOnly = MakeLayout(nullptr);
    threadOnly.offInner = -1;
    threadOnly.offInnerDisposable = -1;
    CHECK(threadOnly.IsValid());
    CHECK(!threadOnly.HasInnerDisposable());

    FakeTracker tracker{};
    tracker.thread = reinterpret_cast<void*>(0x5555);
    tracker.mre = reinterpret_cast<void*>(0x6666);
    tracker.isRunning = 1;
    FakeGameScene scene{};
    scene.tracker = &tracker;

    int dispCalls = 0;
    AudioCleanupResult rThread = CleanupLeakedAudioClockTracker(
        &scene,
        threadOnly,
        500,
        [](void*) {},
        [](void*, int32_t) -> bool { return true; },
        [&](void*, void*) { ++dispCalls; });
    CHECK(rThread.threadJoined);
    CHECK(!rThread.innerDisposed);
    CHECK(dispCalls == 0);
    CHECK(tracker.thread == nullptr);
}

} // namespace

int main() {
    TestNormalLeakedThreadAndInnerCleanup();
    TestForwardCompatNoOpWhenAlreadyCleaned();
    TestTimeoutSkipsInnerDisposeSafely();
    TestNullAndThreadOnlyLayoutSafe();
    std::printf("ALL 4 audio_leak_fix unit tests PASSED\n");
    return 0;
}
