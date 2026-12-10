#include "boss_vfx_opt.h"
#include "material_keyword_guard.h"

#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

using namespace mousefix;

static LocalKeywordABI MakeKw(uint64_t space, uint32_t idx) {
    LocalKeywordABI kw{};
    kw.space_info = space;
    kw.name = nullptr;
    kw.index = idx;
    kw.pad = 0;
    return kw;
}

static std::vector<uint16_t> AsciiToUtf16(const char* s) {
    std::vector<uint16_t> out;
    for (size_t i = 0; s[i] != '\0'; ++i) {
        out.push_back(static_cast<uint16_t>(static_cast<unsigned char>(s[i])));
    }
    return out;
}

static void TestKeywordGuardSteadyStateCancellation() {
    MaterialKeywordGuard guard;
    int matA = 1;
    const uintptr_t nativeA = 0x10001000;
    const LocalKeywordABI kw0 = MakeKw(0xAA, 0);
    const LocalKeywordABI kw1 = MakeKw(0xAA, 1);

    int realDisables = 0;
    int realEnables = 0;
    auto doDisable = [&](void*, const LocalKeywordABI&) { ++realDisables; };
    auto doEnable = [&](void*, const LocalKeywordABI&) { ++realEnables; };

    // Frame 1 (initial Unknown state): SpecialScene calls Disable(kw0), Disable(kw1), then Enable(kw0).
    // kw0 MUST call real Enable ONCE (never silently cancel from Unknown!); kw1 MUST flush real Disable on EndScope.
    guard.BeginScope();
    assert(guard.OnDisableKeyword(&matA, nativeA, kw0, doDisable) == KeywordAction::Deferred);
    assert(guard.OnDisableKeyword(&matA, nativeA, kw1, doDisable) == KeywordAction::Deferred);
    assert(guard.OnEnableKeyword(&matA, nativeA, kw0, doEnable) == KeywordAction::ExecutedCancelledPending);
    assert(realDisables == 0);
    assert(realEnables == 1);
    assert(guard.EndScope(doDisable) == 1);
    assert(realDisables == 1);
    assert(guard.PendingCount() == 0);

    // Frames 2..101 (steady state: kw0 stays ON, kw1 stays OFF):
    // EVERY frame calls Disable(kw0), Disable(kw1), Enable(kw0) -> 0 native calls total!
    for (int f = 0; f < 100; ++f) {
        guard.BeginScope();
        assert(guard.OnDisableKeyword(&matA, nativeA, kw0, doDisable) == KeywordAction::Deferred);
        assert(guard.OnDisableKeyword(&matA, nativeA, kw1, doDisable) == KeywordAction::SkippedRedundant);
        assert(guard.OnEnableKeyword(&matA, nativeA, kw0, doEnable) == KeywordAction::SkippedCancelled);
        assert(guard.EndScope(doDisable) == 0);
    }
    assert(realDisables == 1);
    assert(realEnables == 1);

    // Frame 102 (transition: kw0 turns OFF, kw1 turns ON):
    guard.BeginScope();
    assert(guard.OnDisableKeyword(&matA, nativeA, kw0, doDisable) == KeywordAction::Deferred);
    assert(guard.OnDisableKeyword(&matA, nativeA, kw1, doDisable) == KeywordAction::SkippedRedundant);
    assert(guard.OnEnableKeyword(&matA, nativeA, kw1, doEnable) == KeywordAction::Executed);
    assert(guard.EndScope(doDisable) == 1);
    assert(realDisables == 2);
    assert(realEnables == 2);
}

static void TestKeywordGuardReadConsistencyAndInvalidation() {
    MaterialKeywordGuard guard;
    int matA = 1;
    const uintptr_t nativeA = 0x20002000;
    const LocalKeywordABI kw = MakeKw(0xBB, 3);

    int realDisables = 0;
    int realEnables = 0;
    auto doDisable = [&](void*, const LocalKeywordABI&) { ++realDisables; };
    auto doEnable = [&](void*, const LocalKeywordABI&) { ++realEnables; };

    // Put kw in Enabled state inside GameScene::Update() scope
    guard.BeginScope();
    assert(guard.OnEnableKeyword(&matA, nativeA, kw, doEnable) == KeywordAction::Executed);
    assert(realEnables == 1);
    assert(guard.EndScope(doDisable) == 0);

    // Inside scope: defer disable, then IsKeywordEnabled queries -> FlushKey must execute Disable immediately!
    guard.BeginScope();
    assert(guard.OnDisableKeyword(&matA, nativeA, kw, doDisable) == KeywordAction::Deferred);
    assert(realDisables == 0);
    assert(guard.FlushKey(nativeA, kw.space_info, kw.index, doDisable) == true);
    assert(realDisables == 1);
    assert(guard.FlushKey(nativeA, kw.space_info, kw.index, doDisable) == false);
    assert(guard.EndScope(doDisable) == 0);

    // Outside scope, toggling an already-tracked Boss material executes natively AND keeps cache coherent
    assert(guard.OnEnableKeyword(&matA, nativeA, kw, doEnable) == KeywordAction::Executed);
    assert(realEnables == 2);
    // set_shader invalidation: must flush pending disables AND forget committed state
    guard.BeginScope();
    assert(guard.OnDisableKeyword(&matA, nativeA, kw, doDisable) == KeywordAction::Deferred);
    guard.InvalidateMaterial(nativeA, doDisable);
    assert(realDisables == 2);
    assert(guard.PendingCount() == 0);
    assert(guard.CommittedCount() == 0);
    // Re-enabling after shader swap must call real Enable (not skip!)
    assert(guard.OnEnableKeyword(&matA, nativeA, kw, doEnable) == KeywordAction::Executed);
    assert(realEnables == 3);
    assert(guard.EndScope(doDisable) == 0);

    // Reset on GameScene::OnDestroy clears everything cleanly
    guard.Reset();
    assert(guard.CommittedCount() == 0);
    assert(guard.PendingCount() == 0);
    assert(guard.ScopeDepth() == 0);
}

static void TestKeywordGuardOutsideScopeAndNullSafety() {
    MaterialKeywordGuard guard;
    int matA = 1;
    const LocalKeywordABI kw = MakeKw(0xCC, 7);

    int realDisables = 0;
    int realEnables = 0;
    auto doDisable = [&](void*, const LocalKeywordABI&) { ++realDisables; };
    auto doEnable = [&](void*, const LocalKeywordABI&) { ++realEnables; };

    // Null / dead native pointer always passes through safely
    assert(guard.OnDisableKeyword(nullptr, 0, kw, doDisable) == KeywordAction::Executed);
    assert(guard.OnEnableKeyword(&matA, 0, kw, doEnable) == KeywordAction::Executed);
    assert(realDisables == 1 && realEnables == 1);

    // Outside GameScene::Update() scope (scope_depth == 0), unrelated startup/menu/URP materials
    // always pass through natively and are NEVER cached across arbitrary scene lifetimes.
    const uintptr_t nativeA = 0x30003000;
    assert(guard.OnDisableKeyword(&matA, nativeA, kw, doDisable) == KeywordAction::Executed);
    assert(realDisables == 2);
    assert(guard.PendingCount() == 0);
    assert(guard.CommittedCount() == 0);
    assert(guard.OnDisableKeyword(&matA, nativeA, kw, doDisable) == KeywordAction::Executed);
    assert(realDisables == 3);
    assert(guard.CommittedCount() == 0);
}

static void TestKeywordGuardOverflowAndLruEviction() {
    MaterialKeywordGuard guard;
    int matA = 1;
    const uintptr_t nativeA = 0x40004000;

    int realDisables = 0;
    auto doDisable = [&](void*, const LocalKeywordABI&) { ++realDisables; };

    // Exceed kMaxPending (64) inside scope -> auto-flushes cleanly without dropping any disable
    guard.BeginScope();
    for (uint32_t i = 0; i < MaterialKeywordGuard::kMaxPending + 10; ++i) {
        guard.OnDisableKeyword(&matA, nativeA, MakeKw(0xDD, i), doDisable);
    }
    assert(realDisables == static_cast<int>(MaterialKeywordGuard::kMaxPending));
    assert(guard.EndScope(doDisable) == 10);
    assert(realDisables == static_cast<int>(MaterialKeywordGuard::kMaxPending + 10));

    // Exceed kMaxCommitted (128) inside scope -> LRU eviction stays bounded
    guard.BeginScope();
    for (uint32_t i = 0; i < MaterialKeywordGuard::kMaxCommitted + 32; ++i) {
        guard.OnDisableKeyword(&matA, nativeA + i, MakeKw(0xEE, i), doDisable);
    }
    guard.EndScope(doDisable);
    assert(guard.CommittedCount() == MaterialKeywordGuard::kMaxCommitted);
}

static void TestBossVfxRenderGraphClassifierAndScaler() {
    // Allowlist matches
    auto s1 = AsciiToUtf16("_SpecialScene_Chronophobia_TempRT");
    assert(ClassifyRenderGraphTextureName(s1.data(), static_cast<int32_t>(s1.size())) ==
           RenderGraphTexCategory::BossPostEffect);

    auto s2 = AsciiToUtf16("_SpecialScene_Zetta_TempRT");
    assert(ClassifyRenderGraphTextureName(s2.data(), static_cast<int32_t>(s2.size())) ==
           RenderGraphTexCategory::BossPostEffect);

    auto s3 = AsciiToUtf16("_BlurHighQualityTemp");
    assert(ClassifyRenderGraphTextureName(s3.data(), static_cast<int32_t>(s3.size())) ==
           RenderGraphTexCategory::BossPostEffect);

    auto s4 = AsciiToUtf16("_JudgementLine_DownOne");
    assert(ClassifyRenderGraphTextureName(s4.data(), static_cast<int32_t>(s4.size())) ==
           RenderGraphTexCategory::JudgementOrDiamond);

    auto s5 = AsciiToUtf16("_BackgroundDiamond_UpTwo");
    assert(ClassifyRenderGraphTextureName(s5.data(), static_cast<int32_t>(s5.size())) ==
           RenderGraphTexCategory::JudgementOrDiamond);

    // Non-target URP internal textures MUST be untouched
    for (const char* forbidden : {"_CameraColorTexture", "_CameraDepthAttachment", "_MainLightShadowmapTexture",
                                  "_BloomMipDown", "_TempRT", "_BlurHighQualityTempExtra", ""}) {
        auto u = AsciiToUtf16(forbidden);
        assert(ClassifyRenderGraphTextureName(u.empty() ? nullptr : u.data(), static_cast<int32_t>(u.size())) ==
               RenderGraphTexCategory::Other);
    }

    // Scale clamping
    assert(ClampBossVfxRtScale(0) == 100);
    assert(ClampBossVfxRtScale(-10) == 100);
    assert(ClampBossVfxRtScale(100) == 100);
    assert(ClampBossVfxRtScale(150) == 100);
    assert(ClampBossVfxRtScale(25) == 50);
    assert(ClampBossVfxRtScale(50) == 50);
    assert(ClampBossVfxRtScale(75) == 75);

    // Dimension scaling: 100% is no-op
    int outW = 0, outH = 0;
    assert(ComputeScaledRenderGraphDimensions(2560, 1440, 100, outW, outH) == false);
    assert(outW == 2560 && outH == 1440);

    // 75% of 2560x1440 -> 1920x1080
    assert(ComputeScaledRenderGraphDimensions(2560, 1440, 75, outW, outH) == true);
    assert(outW == 1920 && outH == 1080);

    // 50% of 1920x1080 -> 960x540 (even aligned)
    assert(ComputeScaledRenderGraphDimensions(1920, 1080, 50, outW, outH) == true);
    assert(outW == 960 && outH == 540);
    assert((outW & 1) == 0 && (outH & 1) == 0);

    // Tiny textures (<= 64) are never shrunken below 64
    assert(ComputeScaledRenderGraphDimensions(64, 64, 50, outW, outH) == false);
    assert(ComputeScaledRenderGraphDimensions(100, 100, 50, outW, outH) == true);
    assert(outW == 64 && outH == 64);
}

int main() {
    TestKeywordGuardSteadyStateCancellation();
    TestKeywordGuardReadConsistencyAndInvalidation();
    TestKeywordGuardOutsideScopeAndNullSafety();
    TestKeywordGuardOverflowAndLruEviction();
    TestBossVfxRenderGraphClassifierAndScaler();
    std::printf("ALL v1.4.0 Boss VFX tests PASSED!\n");
    return 0;
}
