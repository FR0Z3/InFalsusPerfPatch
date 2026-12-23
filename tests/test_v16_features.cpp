#include "fmod_spin_fix.h"
#include "ini_config_io.h"
#include "perf_fix_api.h"
#include "render_vfx_opt.h"

#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

using namespace mousefix;

static std::vector<uint16_t> ToUtf16(const char* s) {
    std::vector<uint16_t> out;
    while (*s) {
        out.push_back(static_cast<uint16_t>(static_cast<unsigned char>(*s++)));
    }
    return out;
}

static void TestFmodSpinPacer() {
    FmodSpinPacer pacer;
    const int64_t freq = 10'000'000; // 10 MHz QPC
    const int64_t ms = freq / 1000;

    // Before first FMOD update, never sleep
    assert(pacer.ComputeSleepMs(1234, 100 * ms, freq) == 0);

    // FMOD-UpdateThread (TID 42) completes update at t=1000ms
    pacer.OnFmodUpdateComplete(42, 1000 * ms);
    assert(pacer.TrackedTid() == 42);

    // Other threads (main thread, audio clock, input) NEVER sleep
    assert(pacer.ComputeSleepMs(99, 1001 * ms, freq) == 0);
    assert(pacer.ComputeSleepMs(100, 1002 * ms, freq) == 0);

    // Call #1 on FMOD-UpdateThread sets nextUpdate baseline -> must NOT sleep
    assert(pacer.ComputeSleepMs(42, 1000 * ms + 100, freq) == 0);

    // Calls #2.. inside the 6.833 ms sleep window -> sleep 1 ms slices
    assert(pacer.ComputeSleepMs(42, 1001 * ms, freq) == 1);
    assert(pacer.ComputeSleepMs(42, 1003 * ms, freq) == 1);
    assert(pacer.ComputeSleepMs(42, 1006 * ms, freq) == 1);

    // Inside final 1.5 ms wake guard (>= 6.833 ms elapsed) -> stop sleeping for exact 120 Hz hit
    assert(pacer.ComputeSleepMs(42, 1007 * ms, freq) == 0);
    assert(pacer.ComputeSleepMs(42, 1008 * ms, freq) == 0);

    assert(pacer.DrainSleepCount() == 3);
    assert(pacer.DrainSleepCount() == 0);

    // Next update resets call counter
    pacer.OnFmodUpdateComplete(42, 1008 * ms);
    assert(pacer.ComputeSleepMs(42, 1008 * ms, freq) == 0); // call #1
    assert(pacer.ComputeSleepMs(42, 1009 * ms, freq) == 1); // call #2
}

static void TestVfxBlurCollapseAndCadence() {
    assert(ClampVfxBlurMode(-5) == 0);
    assert(ClampVfxBlurMode(0) == 0);
    assert(ClampVfxBlurMode(1) == 1);
    assert(ClampVfxBlurMode(2) == 2);
    assert(ClampVfxBlurMode(99) == 2);

    // Mode 0: native passthrough for all steps
    for (int i = 1; i <= 7; ++i) {
        assert(DecideDiamondBlurStep(0, i) == VfxBlurStepAction::RunOriginal);
        assert(DecideJudgementLineBlurStep(0, i) == VfxBlurStepAction::RunOriginal);
    }

    // Mode 1 & 2: Diamond skips all 7 blur steps (keeps Pass #0)
    for (int m = 1; m <= 2; ++m) {
        for (int i = 1; i <= 7; ++i) {
            assert(DecideDiamondBlurStep(m, i) == VfxBlurStepAction::Skip);
        }
        // JudgementLine: save raw at #1, skip #2..#6, run saved raw -> final at #7
        assert(DecideJudgementLineBlurStep(m, 1) == VfxBlurStepAction::SaveRawAndSkip);
        for (int i = 2; i <= 6; ++i) {
            assert(DecideJudgementLineBlurStep(m, i) == VfxBlurStepAction::Skip);
        }
        assert(DecideJudgementLineBlurStep(m, 7) == VfxBlurStepAction::RunWithSavedRaw);
    }

    // Strict allowlist for collapsible transient blur pyramid RTs
    auto u = [](const char* s) { return ToUtf16(s); };
    auto d1 = u("_BackgroundDiamond_DownOne");
    auto u2 = u("_JudgementLine_UpTwo");
    auto boss = u("_SpecialScene_1_TempRT");
    auto cam = u("_CameraColorAttachmentA");
    assert(IsCollapsibleVfxTransientTexName(d1.data(), static_cast<int32_t>(d1.size())) == true);
    assert(IsCollapsibleVfxTransientTexName(u2.data(), static_cast<int32_t>(u2.size())) == true);
    assert(IsCollapsibleVfxTransientTexName(boss.data(), static_cast<int32_t>(boss.size())) == false);
    assert(IsCollapsibleVfxTransientTexName(cam.data(), static_cast<int32_t>(cam.size())) == false);

    // Half-rate cadence: mode 0 & 1 always render; mode 2 runs 2 warmup frames then alternates
    VfxHalfRateCadence cad;
    int objA = 1;
    int objB = 2;
    assert(cad.ShouldRenderFrame(&objA, 0) == true);
    assert(cad.ShouldRenderFrame(&objA, 1) == true);

    assert(cad.ShouldRenderFrame(&objA, 2) == true);  // warmup 0
    assert(cad.ShouldRenderFrame(&objA, 2) == true);  // warmup 1
    assert(cad.ShouldRenderFrame(&objA, 2) == true);  // idx 2 (even -> render)
    assert(cad.ShouldRenderFrame(&objA, 2) == false); // idx 3 (odd -> skip)
    assert(cad.ShouldRenderFrame(&objA, 2) == true);  // idx 4 (even -> render)
    assert(cad.ShouldRenderFrame(&objA, 2) == false); // idx 5 (odd -> skip)

    // New song / new component instance resets warmup so first frames are never blank
    assert(cad.ShouldRenderFrame(&objB, 2) == true);
    assert(cad.ShouldRenderFrame(&objB, 2) == true);
    assert(cad.ShouldRenderFrame(&objB, 2) == true);
    assert(cad.ShouldRenderFrame(&objB, 2) == false);
}

static void TestV16ConfigPresetsAndIniRoundTrip() {
    GuiConfigValues def = MakeGuiPreset(GuiPreset::DefaultLossless);
    assert(def.fix_fmod_spin_thread == true);
    assert(def.vfx_blur_mode == 0);
    assert(def.skip_idle_postprocess == true);

    GuiConfigValues low = MakeGuiPreset(GuiPreset::LowSpecGpu);
    assert(low.vfx_blur_mode == 1);

    GuiConfigValues mac = MakeGuiPreset(GuiPreset::MacCrossOverWine);
    assert(mac.vfx_blur_mode == 2);

    assert(MatchGuiPreset(def) == 0);
    assert(MatchGuiPreset(MakeGuiPreset(GuiPreset::FrequentHeadsetSwitch)) == 1);
    assert(MatchGuiPreset(low) == 2);
    assert(MatchGuiPreset(mac) == 3);

    // Round-trip through INI serializer & parser
    std::string ini = UpdateGuiConfigIni("", mac);
    assert(ini.find("fix_fmod_spin_thread=1") != std::string::npos);
    assert(ini.find("vfx_blur_mode=2") != std::string::npos);
    assert(ini.find("skip_idle_postprocess=1") != std::string::npos);

    GuiConfigValues parsed = ParseGuiConfigIni(ini);
    assert(parsed.fix_fmod_spin_thread == true);
    assert(parsed.vfx_blur_mode == 2);
    assert(parsed.skip_idle_postprocess == true);
    assert(MatchGuiPreset(parsed) == 3);
}

int main() {
    TestFmodSpinPacer();
    TestVfxBlurCollapseAndCadence();
    TestV16ConfigPresetsAndIniRoundTrip();
    std::puts("[PASS] All v1.6.0 feature unit tests passed.");
    return 0;
}
