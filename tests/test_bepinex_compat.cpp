#include "bepinex_compat.h"
#include "perf_fix_api.h"

#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>

using namespace mousefix;

static void TestDoorstopV4Enabled() {
    const char* ini =
        "\xEF\xBB\xBF"
        "# Unity Doorstop v4 config\n"
        "[General]\n"
        "enabled = true ; comment\n"
        "target_assembly = BepInEx\\core\\BepInEx.Unity.IL2CPP.dll\n"
        "\n"
        "[Il2Cpp]\n"
        "coreclr_path = dotnet\\coreclr.dll\n";
    assert(ParseDoorstopEnabled(ini) == true);
}

static void TestDoorstopV4Disabled() {
    const char* ini =
        "[General]\n"
        "enabled = false\n"
        "[Il2Cpp]\n"
        "enabled = true\n"; // Wrong section must not enable Doorstop
    assert(ParseDoorstopEnabled(ini) == false);
}

static void TestDoorstopV3Enabled() {
    const char* ini =
        "[UnityDoorstop]\n"
        "; legacy v3 section\n"
        "enabled=1\n"
        "targetAssembly=BepInEx\\core\\BepInEx.Preloader.dll\n";
    assert(ParseDoorstopEnabled(ini) == true);
}

static void TestDoorstopCommentedOutAndMissing() {
    const char* ini =
        "[General]\n"
        "; enabled = true\n"
        "# enabled = 1\n"
        "target_assembly = foo.dll\n";
    assert(ParseDoorstopEnabled(ini) == false);
    assert(ParseDoorstopEnabled("") == false);
}

static void TestDoorstopOverrideLastWins() {
    const char* ini =
        "[General]\n"
        "enabled=true\n"
        "enabled=0\n";
    assert(ParseDoorstopEnabled(ini) == false);

    const char* ini2 =
        "[General]\n"
        "enabled=false\n"
        "enabled=YES\n";
    assert(ParseDoorstopEnabled(ini2) == true);
}

static void TestCompatModeParsingAndTimeout() {
    assert(ParseBepInExCompatMode("auto", BepInExCompatMode::Disabled) == BepInExCompatMode::Auto);
    assert(ParseBepInExCompatMode(" AUTO ", BepInExCompatMode::Disabled) == BepInExCompatMode::Auto);
    assert(ParseBepInExCompatMode("1", BepInExCompatMode::Auto) == BepInExCompatMode::ForceEnabled);
    assert(ParseBepInExCompatMode("true", BepInExCompatMode::Auto) == BepInExCompatMode::ForceEnabled);
    assert(ParseBepInExCompatMode("force", BepInExCompatMode::Auto) == BepInExCompatMode::ForceEnabled);
    assert(ParseBepInExCompatMode("0", BepInExCompatMode::Auto) == BepInExCompatMode::Disabled);
    assert(ParseBepInExCompatMode("off", BepInExCompatMode::Auto) == BepInExCompatMode::Disabled);
    assert(ParseBepInExCompatMode("invalid", BepInExCompatMode::Auto) == BepInExCompatMode::Auto);

    assert(EffectiveInitTimeoutSec(60, 180, false) == 60);
    assert(EffectiveInitTimeoutSec(60, 180, true) == 180);
    assert(EffectiveInitTimeoutSec(240, 180, true) == 240);
}

static void TestPrologueClassification() {
    // Clean MSVC x64 prologues from In Falsus GameAssembly.dll
    const uint8_t imUpdate[] = {
        0x40, 0x55, 0x53, 0x48, 0x8D, 0x6C, 0x24, 0xE8,
        0x48, 0x81, 0xEC, 0x18, 0x01, 0x00, 0x00, 0x80
    };
    assert(ClassifyHookPrologue(imUpdate, sizeof(imUpdate)) == PrologueState::Clean);

    const uint8_t syncTransforms[] = {
        0x48, 0x83, 0xEC, 0x28, 0x48, 0x8B, 0x05, 0xFD,
        0x17, 0x0A, 0x01, 0x48, 0x85, 0xC0, 0x75, 0x13
    };
    assert(ClassifyHookPrologue(syncTransforms, sizeof(syncTransforms)) == PrologueState::Clean);

    // MinHook / Dobby near relative jump (E9 rel32)
    const uint8_t nearJmp[] = {
        0xE9, 0x10, 0x20, 0x30, 0x40, 0x90, 0x90, 0x90
    };
    assert(ClassifyHookPrologue(nearJmp, sizeof(nearJmp)) == PrologueState::NearJmpE9);

    // Dobby / MonoMod 14-byte RIP-relative absolute jump (FF 25 00 00 00 00 <addr64>)
    const uint8_t absJmpRip[] = {
        0xFF, 0x25, 0x00, 0x00, 0x00, 0x00, 0x78, 0x56,
        0x34, 0x12, 0x00, 0x7F, 0x00, 0x00, 0x90, 0x90
    };
    assert(ClassifyHookPrologue(absJmpRip, sizeof(absJmpRip)) == PrologueState::AbsJmpRipFF25);

    // Register absolute jump: movabs r11, imm64; jmp r11
    const uint8_t absJmpR11[] = {
        0x49, 0xBB, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66,
        0x77, 0x00, 0x41, 0xFF, 0xE3, 0x90, 0x90, 0x90
    };
    assert(ClassifyHookPrologue(absJmpR11, sizeof(absJmpR11)) == PrologueState::AbsJmpReg);

    // Register absolute jump: movabs rax, imm64; jmp rax
    const uint8_t absJmpRax[] = {
        0x48, 0xB8, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66,
        0x77, 0x00, 0xFF, 0xE0, 0x90, 0x90, 0x90, 0x90
    };
    assert(ClassifyHookPrologue(absJmpRax, sizeof(absJmpRax)) == PrologueState::AbsJmpReg);

    // Push/movabs/xchg/ret jump
    const uint8_t pushRetJmp[] = {
        0x50, 0x48, 0xB8, 0x11, 0x22, 0x33, 0x44, 0x55,
        0x66, 0x77, 0x00, 0x48, 0x87, 0x04, 0x24, 0xC3
    };
    assert(ClassifyHookPrologue(pushRetJmp, sizeof(pushRetJmp)) == PrologueState::AbsJmpReg);

    // Short hotpatch jump (EB rel8)
    const uint8_t shortJmp[] = {0xEB, 0xF9, 0x90, 0x90};
    assert(ClassifyHookPrologue(shortJmp, sizeof(shortJmp)) == PrologueState::ShortJmpEB);

    // Null / short buffer safety
    assert(ClassifyHookPrologue(nullptr, 16) == PrologueState::Clean);
    assert(ClassifyHookPrologue(nearJmp, 1) == PrologueState::Clean);
    assert(std::strcmp(PrologueStateLabel(PrologueState::AbsJmpRipFF25), "FF 25 RIP-relative abs jmp") == 0);
}

static void TestExternalConfigAbiAndClamping() {
    static_assert(sizeof(PerfFixExternalConfig) == 224, "ABI v9 struct size mismatch");
    static_assert(offsetof(PerfFixExternalConfig, disable_title_frame_skipping) == 144);
    static_assert(offsetof(PerfFixExternalConfig, disable_reveal_frame_skipping) == 160);
    static_assert(offsetof(PerfFixExternalConfig, disable_bga_intro_frame_skipping) == 164);
    static_assert(offsetof(PerfFixExternalConfig, disable_dive_records_frame_skipping) == 176);
    static_assert(offsetof(PerfFixExternalConfig, exclude_logging_from_timing) == 192);
    static_assert(offsetof(PerfFixExternalConfig, noisy_logging) == 208);

    PerfFixExternalConfig cfg{};
    cfg.struct_size = sizeof(PerfFixExternalConfig);
    cfg.api_version = kPerfFixApiVersion;
    assert(IsValidExternalConfigHeader(&cfg) == true);
    assert(HasExternalConfigV2Fields(cfg) == true);
    assert(HasExternalConfigV3Fields(cfg) == true);
    assert(HasExternalConfigV4Fields(cfg) == true);
    assert(!TitleFrameSkippingDisabledByHost(cfg));
    cfg.disable_title_frame_skipping = 2;
    assert(!TitleFrameSkippingDisabledByHost(cfg));
    cfg.disable_title_frame_skipping = 1;
    assert(TitleFrameSkippingDisabledByHost(cfg));
    assert(HasExternalConfigV6Fields(cfg));
    assert(HasExternalConfigV7Fields(cfg));
    assert(HasExternalConfigV8Fields(cfg));
    assert(HasExternalConfigV9Fields(cfg));
    cfg.exclude_logging_from_timing = 1;
    assert(HasExternalConfigV8Fields(cfg));
    cfg.noisy_logging = 1;
    assert(HasExternalConfigV9Fields(cfg));

    auto cfgV7 = cfg;
    cfgV7.api_version = kPerfFixApiVersionV7;
    assert(!IsValidExternalConfigHeader(&cfgV7) && !HasExternalConfigV7Fields(cfgV7));
    cfgV7.struct_size = kPerfFixConfigSizeV7;
    assert(IsValidExternalConfigHeader(&cfgV7) && HasExternalConfigV7Fields(cfgV7));
    assert(!HasExternalConfigV8Fields(cfgV7));
    cfgV7.api_version = kPerfFixApiVersion;
    assert(!IsValidExternalConfigHeader(&cfgV7) && !HasExternalConfigV8Fields(cfgV7));
    cfgV7.exclude_logging_from_timing = 1; // poison after v7 prefix
    cfgV7.api_version = kPerfFixApiVersionV7;
    cfgV7.struct_size = kPerfFixConfigSizeV7;
    assert(IsValidExternalConfigHeader(&cfgV7) && HasExternalConfigV7Fields(cfgV7));
    assert(!HasExternalConfigV8Fields(cfgV7));

    auto cfgV8 = cfg;
    cfgV8.api_version = kPerfFixApiVersionV8;
    assert(!IsValidExternalConfigHeader(&cfgV8) && !HasExternalConfigV8Fields(cfgV8));
    cfgV8.struct_size = kPerfFixConfigSizeV8;
    assert(IsValidExternalConfigHeader(&cfgV8) && HasExternalConfigV8Fields(cfgV8));
    assert(!HasExternalConfigV9Fields(cfgV8));
    cfgV8.api_version = kPerfFixApiVersion;
    assert(!IsValidExternalConfigHeader(&cfgV8) && !HasExternalConfigV9Fields(cfgV8));
    cfgV8.noisy_logging = 1; // poison after v8 prefix
    cfgV8.api_version = kPerfFixApiVersionV8;
    cfgV8.struct_size = kPerfFixConfigSizeV8;
    assert(IsValidExternalConfigHeader(&cfgV8) && HasExternalConfigV8Fields(cfgV8));
    assert(!HasExternalConfigV9Fields(cfgV8));

    auto cfgV6 = cfg;
    cfgV6.api_version = kPerfFixApiVersionV6;
    assert(!IsValidExternalConfigHeader(&cfgV6) && !HasExternalConfigV6Fields(cfgV6));
    cfgV6.struct_size = kPerfFixConfigSizeV6;
    assert(IsValidExternalConfigHeader(&cfgV6) && TitleFrameSkippingDisabledByHost(cfgV6));
    assert(HasExternalConfigV6Fields(cfgV6) && !HasExternalConfigV7Fields(cfgV6));
    cfgV6.api_version = kPerfFixApiVersion;
    assert(!IsValidExternalConfigHeader(&cfgV6) && !HasExternalConfigV7Fields(cfgV6));
    assert(!HasExternalConfigV6Fields(cfgV6) && !TitleFrameSkippingDisabledByHost(cfgV6));

    auto cfgV5 = cfg;
    cfgV5.api_version = kPerfFixApiVersionV5;
    assert(!IsValidExternalConfigHeader(&cfgV5) && !TitleFrameSkippingDisabledByHost(cfgV5));
    cfgV5.struct_size = kPerfFixConfigSizeV5;
    assert(IsValidExternalConfigHeader(&cfgV5) && TitleFrameSkippingDisabledByHost(cfgV5));
    assert(!HasExternalConfigV6Fields(cfgV5));
    cfgV5.api_version = kPerfFixApiVersion;
    assert(!IsValidExternalConfigHeader(&cfgV5) && !HasExternalConfigV6Fields(cfgV5));
    assert(!TitleFrameSkippingDisabledByHost(cfgV5));

    // The v4 layout ends before the new field, even if trailing memory is nonzero.
    auto cfgV4 = cfg;
    cfgV4.api_version = kPerfFixApiVersionV4;
    assert(!IsValidExternalConfigHeader(&cfgV4));
    cfgV4.struct_size = kPerfFixConfigSizeV4;
    assert(IsValidExternalConfigHeader(&cfgV4));
    assert(HasExternalConfigV4Fields(cfgV4));
    assert(!TitleFrameSkippingDisabledByHost(cfgV4));
    cfgV4.api_version = kPerfFixApiVersion;
    assert(!IsValidExternalConfigHeader(&cfgV4));
    assert(!TitleFrameSkippingDisabledByHost(cfgV4));

    // Backwards compatibility with ABI v3 (128-byte) callers
    PerfFixExternalConfig cfgV3{};
    cfgV3.struct_size = kPerfFixConfigSizeV3;
    cfgV3.api_version = kPerfFixApiVersionV3;
    assert(IsValidExternalConfigHeader(&cfgV3) == true);
    assert(HasExternalConfigV2Fields(cfgV3) == true);
    assert(HasExternalConfigV3Fields(cfgV3) == true);
    assert(HasExternalConfigV4Fields(cfgV3) == false);

    // Backwards compatibility with ABI v2 (112-byte) callers
    PerfFixExternalConfig cfgV2{};
    cfgV2.struct_size = kPerfFixConfigSizeV2;
    cfgV2.api_version = kPerfFixApiVersionV2;
    assert(IsValidExternalConfigHeader(&cfgV2) == true);
    assert(HasExternalConfigV2Fields(cfgV2) == true);
    assert(HasExternalConfigV3Fields(cfgV2) == false);
    assert(HasExternalConfigV4Fields(cfgV2) == false);

    // Backwards compatibility with ABI v1 (80-byte) callers
    PerfFixExternalConfig cfgV1{};
    cfgV1.struct_size = kPerfFixConfigSizeV1;
    cfgV1.api_version = kPerfFixApiVersionV1;
    assert(IsValidExternalConfigHeader(&cfgV1) == true);
    assert(HasExternalConfigV2Fields(cfgV1) == false);
    assert(HasExternalConfigV3Fields(cfgV1) == false);
    assert(HasExternalConfigV4Fields(cfgV1) == false);

    assert(IsValidExternalConfigHeader(nullptr) == false);

    PerfFixExternalConfig badSize = cfg;
    badSize.struct_size = 64;
    assert(IsValidExternalConfigHeader(&badSize) == false);

    PerfFixExternalConfig badVer = cfg;
    badVer.api_version = 999;
    assert(IsValidExternalConfigHeader(&badVer) == false);

    assert(ClampDisplayRefreshMs(10) == 50);
    assert(ClampDisplayRefreshMs(500) == 500);
    assert(ClampDisplayRefreshMs(99999) == 10000);

    assert(ClampBepInExTimeoutSec(5) == 30);
    assert(ClampBepInExTimeoutSec(180) == 180);
    assert(ClampBepInExTimeoutSec(1200) == 600);

    assert(ClampBepInExPostWindowGraceMs(-10) == 0);
    assert(ClampBepInExPostWindowGraceMs(1500) == 1500);
    assert(ClampBepInExPostWindowGraceMs(50000) == 15000);

    assert(ClampNonNegative(-5) == 0);
    assert(ClampNonNegative(0) == 0);
    assert(ClampNonNegative(10) == 10);

    assert(ClassifyLogLevel("[ERROR] boom") == kPerfFixLogError);
    assert(ClassifyLogLevel("[WARN] heads up") == kPerfFixLogWarn);
    assert(ClassifyLogLevel("[OK] ready") == kPerfFixLogInfo);
    assert(ClassifyLogLevel("[INFO] hello") == kPerfFixLogInfo);
    assert(ClassifyLogLevel(nullptr) == kPerfFixLogInfo);
}

int main() {
    TestDoorstopV4Enabled();
    TestDoorstopV4Disabled();
    TestDoorstopV3Enabled();
    TestDoorstopCommentedOutAndMissing();
    TestDoorstopOverrideLastWins();
    TestCompatModeParsingAndTimeout();
    TestPrologueClassification();
    TestExternalConfigAbiAndClamping();
    std::printf("All BepInEx compatibility & C-ABI tests passed!\n");
    return 0;
}
