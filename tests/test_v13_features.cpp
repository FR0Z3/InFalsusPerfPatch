#include "cursor_guard.h"
#include "perf_fix_api.h"
#include "rt_leak_fix.h"
#include "video_opt.h"
#include "visual_batch.h"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace mousefix;

static void TestCursorDedupGuard() {
    CursorDedupGuard guard;

    // Steady focus: redundant calls are skipped, real transitions pass through
    guard.OnFocusSample(1);
    assert(guard.ShouldSkipSetVisible(false, false) == true);
    assert(guard.ShouldSkipSetVisible(false, true) == false);
    assert(guard.ShouldSkipSetLockState(1, 1) == true);
    assert(guard.ShouldSkipSetLockState(1, 0) == false);

    // Focus loss (e.g. Alt-Tab / BongoCat overlay focus change) forces 1 pass-through per setter
    guard.OnFocusSample(0);
    assert(guard.ShouldSkipSetVisible(false, false) == false);
    assert(guard.ShouldSkipSetVisible(false, false) == true); // next redundant call skipped again
    assert(guard.ShouldSkipSetLockState(1, 1) == false);
    assert(guard.ShouldSkipSetLockState(1, 1) == true);

    // Focus regain forces another pass-through
    guard.OnFocusSample(1);
    assert(guard.ShouldSkipSetVisible(true, true) == false);
    assert(guard.ShouldSkipSetLockState(0, 0) == false);

    // Unknown focus (-1) never clears or breaks state
    guard.OnFocusSample(-1);
    assert(guard.ShouldSkipSetVisible(true, true) == true);
}

static void TestVideoSkipOnDropScenePolicy() {
    assert(!CanForceVideoSkipOnDrop(u"StartUpScene", u"Intro-Splash-Final-V4"));
    assert(!CanForceVideoSkipOnDrop(u"StartUpSceneV2", u"Intro-Splash-Final-V4"));
    assert(!CanForceVideoSkipOnDrop(u"StartUpSceneV2", u"AnyStartupClip"));
    assert(!CanForceVideoSkipOnDrop(u"generated-scene-name", u"Intro-Splash-Final-V4"));
    assert(!CanForceVideoSkipOnDrop(u"TitleScene", u"AnotherClip"));
    assert(!CanForceVideoSkipOnDrop(u"TitleSceneV2", u"AnotherClip"));
    assert(!CanForceVideoSkipOnDrop(u"generated-scene-name", u"Main-Title-Bg-V3-Loop"));
    assert(!CanForceVideoSkipOnDrop({}, u"BossCG"));
    assert(!CanForceVideoSkipOnDrop(u"GameScene", {}));
    assert(CanForceVideoSkipOnDrop(u"GameScene", u"BossCG"));
    assert(CanForceVideoSkipOnDrop(u"SpecialScene_Boss", u"BossIntroVideo"));
    assert(CanForceVideoSkipOnDrop(u"generated-scene-name", u"AnotherClip"));
}

static void TestFmodSampleRateCompatibility() {
    int32_t rate = 384000;
    assert(ClampFmodReportedSampleRate(0, rate) == true);
    assert(rate == 192000);

    rate = 768000;
    assert(ClampFmodReportedSampleRate(0, rate) == true);
    assert(rate == 192000);

    // At or below FMOD's 192 kHz limit: untouched
    rate = 192000;
    assert(ClampFmodReportedSampleRate(0, rate) == false);
    assert(rate == 192000);

    rate = 48000;
    assert(ClampFmodReportedSampleRate(0, rate) == false);
    assert(rate == 48000);

    rate = 0;
    assert(ClampFmodReportedSampleRate(0, rate) == false);
    assert(rate == 0);

    // Non-OK FMOD result: never rewrite
    rate = 384000;
    assert(ClampFmodReportedSampleRate(31 /* FMOD_ERR_INVALID_PARAM */, rate) == false);
    assert(rate == 384000);
}

static void TestVideoResolutionCapping() {
    int32_t outW = 0, outH = 0;

    // 2560x1440 Boss CG on 1080p display -> capped cleanly to 1920x1080
    assert(ComputeCappedVideoDimensions(2560, 1440, 1920, 1080, true, 0, outW, outH) == true);
    assert(outW == 1920 && outH == 1080);

    // 2560x1440 Boss CG on 1440p display -> untouched (returns false)
    assert(ComputeCappedVideoDimensions(2560, 1440, 2560, 1440, true, 0, outW, outH) == false);
    assert(outW == 2560 && outH == 1440);

    // 2560x1440 on 4K display -> NEVER upscales
    assert(ComputeCappedVideoDimensions(2560, 1440, 3840, 2160, true, 0, outW, outH) == false);
    assert(outW == 2560 && outH == 1440);

    // 2560x1440 on ultrawide 2560x1080 -> aspect preserved -> 1920x1080
    assert(ComputeCappedVideoDimensions(2560, 1440, 2560, 1080, true, 0, outW, outH) == true);
    assert(outW == 1920 && outH == 1080);

    // Optional maxHeightOverride = 720 on 1080p display -> 1280x720
    assert(ComputeCappedVideoDimensions(2560, 1440, 1920, 1080, true, 720, outW, outH) == true);
    assert(outW == 1280 && outH == 720);

    // Optional maxHeightOverride = 540 with capToScreen=false -> 960x540
    assert(ComputeCappedVideoDimensions(2560, 1440, 2560, 1440, false, 540, outW, outH) == true);
    assert(outW == 960 && outH == 540);

    // Both capToScreen=false and maxHeightOverride=0 -> untouched
    assert(ComputeCappedVideoDimensions(2560, 1440, 1280, 720, false, 0, outW, outH) == false);

    // Invalid inputs handled safely
    assert(ComputeCappedVideoDimensions(0, 0, 1920, 1080, true, 0, outW, outH) == false);

    // Clamping helpers
    assert(ClampVideoMaxHeight(0) == 0);
    assert(ClampVideoMaxHeight(-100) == 0);
    assert(ClampVideoMaxHeight(100) == kMinVideoRtHeight);
    assert(ClampVideoMaxHeight(720) == 720);
    assert(ClampVideoMaxHeight(9999) == kMaxVideoRtHeight);

    assert(ClampFmodDspBufferLength(0) == 0);
    assert(ClampFmodDspBufferLength(64) == 256);
    assert(ClampFmodDspBufferLength(512) == 512);
    assert(ClampFmodDspBufferLength(500) == 512);
    assert(ClampFmodDspBufferLength(9999) == 2048);

    assert(ClampFmodDspNumBuffers(0) == 0);
    assert(ClampFmodDspNumBuffers(1) == 2);
    assert(ClampFmodDspNumBuffers(4) == 4);
    assert(ClampFmodDspNumBuffers(99) == 8);
}

struct FakeRt {
    bool alive = true;
};

struct FakeOwner {
    uint64_t header[2]{};
    FakeRt* rtA = nullptr;
    FakeRt* rtB = nullptr;
    FakeRt* rtC = nullptr;
};

static void TestRenderTextureLeakFix() {
    FakeRt rt1{true}, rt2{true}, rt3{false}; // rt3 already destroyed by official patch
    FakeOwner owner{};
    owner.rtA = &rt1;
    owner.rtB = &rt2;
    owner.rtC = &rt3;

    RenderTextureFieldList fields{};
    assert(fields.AddOffset(static_cast<int32_t>(offsetof(FakeOwner, rtA))) == true);
    assert(fields.AddOffset(static_cast<int32_t>(offsetof(FakeOwner, rtB))) == true);
    assert(fields.AddOffset(static_cast<int32_t>(offsetof(FakeOwner, rtC))) == true);
    assert(fields.AddOffset(static_cast<int32_t>(offsetof(FakeOwner, rtA))) == false); // duplicate rejected
    assert(fields.count == 3);

    // Capture BEFORE vanilla OnDisable
    RenderTextureSnapshot snap = CaptureRenderTextureFields(&owner, fields);
    assert(snap.count == 3);

    // Simulate vanilla OnDisable:
    // - rtA cleared (leaked!) -> should be destroyed
    // - rtB NOT cleared (still owned!) -> must NOT be destroyed
    // - rtC cleared, already destroyed by future official patch (alive==false) -> no-op
    owner.rtA = nullptr;
    owner.rtC = nullptr;

    std::vector<void*> destroyed;
    const size_t n = DestroyLeakedRenderTextures(
        &owner,
        snap,
        [](void* p) { return static_cast<FakeRt*>(p)->alive; },
        [&](void* p) {
            static_cast<FakeRt*>(p)->alive = false;
            destroyed.push_back(p);
        });

    assert(n == 1);
    assert(destroyed.size() == 1);
    assert(destroyed[0] == &rt1);
    assert(rt1.alive == false);
    assert(rt2.alive == true);

    // Deduplication test: two fields aliasing the same RT pointer
    FakeRt sharedRt{true};
    owner.rtA = &sharedRt;
    owner.rtB = &sharedRt;
    owner.rtC = nullptr;
    RenderTextureSnapshot snapAlias = CaptureRenderTextureFields(&owner, fields);
    assert(snapAlias.count == 2);
    owner.rtA = nullptr;
    owner.rtB = nullptr;

    destroyed.clear();
    const size_t nAlias = DestroyLeakedRenderTextures(
        &owner,
        snapAlias,
        [](void* p) { return static_cast<FakeRt*>(p)->alive; },
        [&](void* p) {
            static_cast<FakeRt*>(p)->alive = false;
            destroyed.push_back(p);
        });
    assert(nAlias == 1);
    assert(destroyed.size() == 1);
}

static void TestComponentTransformCache() {
    VisualBatch batch;
    int compA = 1, compB = 2;
    int trA = 10, trB = 20;

    void* out = nullptr;
    assert(batch.TryGetComponentTransform(&compA, out) == false);
    batch.CacheComponentTransform(&compA, &trA);
    batch.CacheComponentTransform(&compB, &trB);
    assert(batch.TryGetComponentTransform(&compA, out) == true && out == &trA);
    assert(batch.TryGetComponentTransform(&compB, out) == true && out == &trB);
    // Read-only cache must NOT mark batch as having dirty deferred writes
    assert(batch.Empty() == true);

    batch.Clear();
    assert(batch.TryGetComponentTransform(&compA, out) == false);
}

int main() {
    TestCursorDedupGuard();
    TestVideoSkipOnDropScenePolicy();
    TestFmodSampleRateCompatibility();
    TestVideoResolutionCapping();
    TestRenderTextureLeakFix();
    TestComponentTransformCache();
    std::printf("All v1.3.0+ feature unit tests passed!\n");
    return 0;
}
