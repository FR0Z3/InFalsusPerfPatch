#include "fmod_device_sync.h"
#include "ini_config_io.h"

#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

using namespace mousefix;

static FmodGuid MakeGuid(const char* s) {
    FmodGuid g{};
    bool ok = ParseFmodGuid(s, g);
    assert(ok);
    return g;
}

static void TestGuidFormatAndParse() {
    const char* sample = "39006426-29d7-822e-7461-bc87513ed672";
    FmodGuid g{};
    assert(ParseFmodGuid(sample, g));
    assert(!g.IsEmpty());
    assert(g.data1 == 0x39006426u);
    assert(g.data2 == 0x29d7u);
    assert(g.data3 == 0x822eu);
    assert(g.data4[0] == 0x74 && g.data4[7] == 0x72);
    assert(FormatFmodGuid(g) == sample);

    // Uppercase input formats back to lowercase C# Guid.ToString("D")
    FmodGuid gUpper{};
    assert(ParseFmodGuid("39006426-29D7-822E-7461-BC87513ED672", gUpper));
    assert(gUpper == g);

    // Reject malformed strings
    FmodGuid bad{};
    assert(!ParseFmodGuid(nullptr, bad));
    assert(!ParseFmodGuid("", bad));
    assert(!ParseFmodGuid("39006426-29d7-822e-7461-bc87513ed67", bad));
    assert(!ParseFmodGuid("39006426_29d7-822e-7461-bc87513ed672", bad));
    assert(!ParseFmodGuid("zzzzzzzz-29d7-822e-7461-bc87513ed672", bad));
}

static void TestCase1AutoFollowDefaultDevice() {
    const FmodGuid gSpeakers = MakeGuid("11111111-1111-1111-1111-111111111111");
    const FmodGuid gHeadset = MakeGuid("22222222-2222-2222-2222-222222222222");

    FmodDeviceSyncState st;
    std::string outGuid;

    // 1. Startup in WASAPI mode with Layer 12B ON -> returns empty so StartUpScene picks driver 0
    assert(st.EvaluatePlayerPrefsGetAudioDevice(true, true, true, outGuid) ==
           FmodDeviceSyncState::PrefsGetDecision::ReturnEmptyForStartupDefault);
    // Startup in ASIO mode -> MUST pass through untouched
    assert(st.EvaluatePlayerPrefsGetAudioDevice(true, true, false, outGuid) ==
           FmodDeviceSyncState::PrefsGetDecision::PassThrough);
    // Startup with Layer 12B OFF -> MUST pass through untouched
    assert(st.EvaluatePlayerPrefsGetAudioDevice(true, false, true, outGuid) ==
           FmodDeviceSyncState::PrefsGetDecision::PassThrough);

    // 2. Game initializes WASAPI on driver 0 = Speakers
    st.OnSystemInitialized(kFmodOutputTypeWasapi, 0, gSpeakers);
    assert(st.IsWasapiActive());
    assert(st.ActualGuid() == gSpeakers);

    // 3. Windows switches default device: Headset is now driver 0, Speakers moved to driver 1
    st.OnDeviceCallbackEvent(kFmodCallbackDeviceListChanged, 1000);
    // Within 200ms debounce window -> must NOT fire early
    assert(!st.ShouldProcessPendingEvent(1150));
    assert(st.ShouldProcessPendingEvent(1200));

    std::vector<FmodDriverEntry> drivers{
        {0, gHeadset, "Headset"},
        {1, gSpeakers, "Speakers"},
    };
    // Current FMOD driver is still Speakers (now at index 1)
    FmodDeviceAction act = st.EvaluatePendingEvent(1200, true, true, 1, gSpeakers, drivers);
    assert(act.kind == FmodDeviceActionKind::SwitchToDriver);
    assert(act.reason == FmodSwitchReason::AutoFollowDefault);
    assert(act.target_driver_index == 0);
    assert(act.target_guid == gHeadset);

    // Hot-switch succeeds -> marks PlayerPrefs dirty for main-thread sync
    st.OnHotSwitchSucceeded(0, gHeadset, act.reason);
    assert(st.ActualGuid() == gHeadset);
    assert(st.IsPrefsSyncPending());

    // Opening Settings on main thread syncs PlayerPrefs to Headset
    assert(st.EvaluatePlayerPrefsGetAudioDevice(true, true, true, outGuid) ==
           FmodDeviceSyncState::PrefsGetDecision::SyncAndReturnActualGuid);
    assert(outGuid == FormatFmodGuid(gHeadset));
    assert(!st.IsPrefsSyncPending());

    // 4. Plugging an unrelated monitor fires DEVICELISTCHANGED while driver 0 is STILL Headset -> NO-OP (0 glitch)
    st.OnDeviceCallbackEvent(kFmodCallbackDeviceListChanged, 5000);
    FmodDeviceAction noop = st.EvaluatePendingEvent(5250, true, true, 0, gHeadset, drivers);
    assert(noop.kind == FmodDeviceActionKind::None);
}

static void TestManualPinNonDefaultYieldsAutoFollow() {
    const FmodGuid gHeadset = MakeGuid("22222222-2222-2222-2222-222222222222");
    const FmodGuid gSpeakers = MakeGuid("11111111-1111-1111-1111-111111111111");
    const FmodGuid gUsbDac = MakeGuid("33333333-3333-3333-3333-333333333333");

    FmodDeviceSyncState st;
    st.OnSystemInitialized(kFmodOutputTypeWasapi, 0, gHeadset);

    // User opens Settings and explicitly clicks Speakers (driver 1, non-default)
    st.OnPlayerPrefsSetAudioDevice(FormatFmodGuid(gSpeakers).c_str());
    st.OnSystemReleased();
    st.OnSystemInitialized(kFmodOutputTypeWasapi, 1, gSpeakers);
    assert(st.IsUserPinnedNonDefault());

    // Windows switches default device to UsbDac (driver 0); auto-follow MUST yield to user's manual pin!
    st.OnDeviceCallbackEvent(kFmodCallbackDeviceListChanged, 2000);
    std::vector<FmodDriverEntry> drivers{
        {0, gUsbDac, "USB DAC"},
        {1, gSpeakers, "Speakers"},
    };
    FmodDeviceAction act = st.EvaluatePendingEvent(2300, true, true, 1, gSpeakers, drivers);
    assert(act.kind == FmodDeviceActionKind::None);

    // User later clicks driver 0 (USB DAC) in Settings -> manual pin clears, auto-follow resumes
    st.OnPlayerPrefsSetAudioDevice(FormatFmodGuid(gUsbDac).c_str());
    st.OnSystemReleased();
    st.OnSystemInitialized(kFmodOutputTypeWasapi, 0, gUsbDac);
    assert(!st.IsUserPinnedNonDefault());
}

static void TestCase2FallbackSyncAndReconnectRecovery() {
    const FmodGuid gSpeakers = MakeGuid("11111111-1111-1111-1111-111111111111");
    const FmodGuid gHeadset = MakeGuid("22222222-2222-2222-2222-222222222222");

    // Layer 12A ON, Layer 12B OFF (default config!)
    FmodDeviceSyncState st;
    st.OnSystemInitialized(kFmodOutputTypeWasapi, 0, gHeadset);

    // 1. Headset disconnects -> FMOD WASAPI fires DEVICELOST + DEVICEREINITIALIZE and falls back to Speakers
    st.OnDeviceCallbackEvent(kFmodCallbackDeviceLost | kFmodCallbackDeviceReinitialize, 3000);
    std::vector<FmodDriverEntry> speakersOnly{{0, gSpeakers, "Speakers"}};
    FmodDeviceAction act = st.EvaluatePendingEvent(3250, true, false, 0, gSpeakers, speakersOnly);
    assert(act.kind == FmodDeviceActionKind::SyncPrefsOnly);
    assert(act.target_guid == gSpeakers);
    assert(st.ActualGuid() == gSpeakers);
    assert(st.PreferredGuid() == gHeadset);
    assert(st.IsPrefsSyncPending());

    // 2. Player opens Settings -> PlayerPrefs.GetString syncs and returns Speakers (NOT stale Headset!)
    //    So clicking Headset works on the VERY FIRST click (Case 2 eliminated!)
    std::string synced;
    assert(st.EvaluatePlayerPrefsGetAudioDevice(true, false, true, synced) ==
           FmodDeviceSyncState::PrefsGetDecision::SyncAndReturnActualGuid);
    assert(synced == FormatFmodGuid(gSpeakers));

    // 3. Even better: if Headset reconnects while FMOD is still on Speakers -> Layer 12A auto-recovers Headset!
    st.OnDeviceCallbackEvent(kFmodCallbackDeviceListChanged, 6000);
    std::vector<FmodDriverEntry> both{
        {0, gSpeakers, "Speakers"},
        {1, gHeadset, "Headset"},
    };
    FmodDeviceAction rec = st.EvaluatePendingEvent(6250, true, false, 0, gSpeakers, both);
    assert(rec.kind == FmodDeviceActionKind::SwitchToDriver);
    assert(rec.reason == FmodSwitchReason::ReconnectRecovery);
    assert(rec.target_driver_index == 1);
    assert(rec.target_guid == gHeadset);

    st.OnHotSwitchSucceeded(1, gHeadset, rec.reason);
    assert(st.ActualGuid() == gHeadset);
    assert(st.IsPrefsSyncPending());
}

static void TestAsioBypassAndRetryBackoffAndLateAttach() {
    const FmodGuid gAsio = MakeGuid("aaaaaaaa-aaaa-aaaa-aaaa-aaaaaaaaaaaa");
    const FmodGuid gSpeakers = MakeGuid("11111111-1111-1111-1111-111111111111");
    const FmodGuid gHeadset = MakeGuid("22222222-2222-2222-2222-222222222222");

    // 1. ASIO mode MUST NEVER be touched even when Layer 12B auto-follow is ON
    FmodDeviceSyncState asioSt;
    asioSt.OnSystemInitialized(kFmodOutputTypeAsio, 0, gAsio);
    asioSt.OnDeviceCallbackEvent(kFmodCallbackDeviceListChanged, 1000);
    std::vector<FmodDriverEntry> drivers{{0, gHeadset, "Headset"}};
    FmodDeviceAction asioAct = asioSt.EvaluatePendingEvent(1300, true, true, 0, gAsio, drivers);
    assert(asioAct.kind == FmodDeviceActionKind::None);
    assert(asioSt.PendingEventFlags() == 0);

    // 2. Late-attach under BepInEx 6 when FMOD already booted on Speakers while Windows default is Headset
    FmodDeviceSyncState lateSt;
    std::vector<FmodDriverEntry> lateDrivers{{0, gHeadset, "Headset"}, {1, gSpeakers, "Speakers"}};
    FmodDeviceAction lateAct = lateSt.OnLateAttachObserved(kFmodOutputTypeWasapi, 1, gSpeakers, true, lateDrivers);
    assert(lateAct.kind == FmodDeviceActionKind::SwitchToDriver);
    assert(lateAct.reason == FmodSwitchReason::LateAttachDefault);
    assert(lateAct.target_driver_index == 0);

    // 3. Failure retry backoff (max 3 retries spaced 500ms apart)
    FmodDeviceSyncState retrySt;
    retrySt.OnSystemInitialized(kFmodOutputTypeWasapi, 0, gSpeakers);
    retrySt.OnDeviceCallbackEvent(kFmodCallbackDeviceListChanged, 1000);
    assert(retrySt.EvaluatePendingEvent(1200, true, true, 1, gSpeakers, lateDrivers).kind ==
           FmodDeviceActionKind::SwitchToDriver);
    assert(retrySt.OnHotSwitchFailed(1200) == true);   // retry 1 at 1700
    assert(!retrySt.ShouldProcessPendingEvent(1699));
    assert(retrySt.ShouldProcessPendingEvent(1700));
    assert(retrySt.OnHotSwitchFailed(1700) == true);   // retry 2 at 2200
    assert(retrySt.OnHotSwitchFailed(2200) == true);   // retry 3 at 2700
    assert(retrySt.OnHotSwitchFailed(2700) == false);  // cap reached, clears pending
    assert(retrySt.PendingEventFlags() == 0);
}

static void TestGuiIniConfigRoundTrip() {
    const std::string original =
        "; Header comment\r\n"
        "[General]\r\n"
        "enabled=1\r\n"
        "; Keep this comment!\r\n"
        "bepinex_compat_mode=auto\r\n"
        "fix_fmod_audio_device_sync=1\r\n"
        "fmod_auto_follow_default_device=0\r\n"
        "boss_vfx_rt_scale=100\r\n";

    GuiConfigValues parsed = ParseGuiConfigIni(original);
    assert(parsed.enabled == true);
    assert(parsed.fix_fmod_audio_device_sync == true);
    assert(parsed.fmod_auto_follow_default_device == false);
    assert(parsed.boss_vfx_rt_scale == 100);

    // Apply FrequentHeadsetSwitch preset and update INI in-place
    GuiConfigValues headset = MakeGuiPreset(GuiPreset::FrequentHeadsetSwitch);
    assert(headset.fix_fmod_audio_device_sync == true);
    assert(headset.fmod_auto_follow_default_device == true);

    std::string updated = UpdateGuiConfigIni(original, headset);
    // Preserves comments and untouched advanced keys
    assert(updated.find("; Keep this comment!") != std::string::npos);
    assert(updated.find("bepinex_compat_mode=auto") != std::string::npos);
    assert(updated.find("fmod_auto_follow_default_device=1") != std::string::npos);

    GuiConfigValues reparsed = ParseGuiConfigIni(updated);
    assert(reparsed.fmod_auto_follow_default_device == true);
    assert(reparsed.fix_fmod_audio_device_sync == true);

    // Apply MacCrossOverWine preset and verify values
    GuiConfigValues mac = MakeGuiPreset(GuiPreset::MacCrossOverWine);
    assert(mac.fmod_dsp_buffer_length == 512);
    assert(mac.fmod_dsp_num_buffers == 4);
    assert(mac.boss_vfx_rt_scale == 75);
    assert(mac.video_rt_max_height == 720);

    // Generating fresh INI from empty string works cleanly
    std::string fresh = UpdateGuiConfigIni("", mac);
    GuiConfigValues freshParsed = ParseGuiConfigIni(fresh);
    assert(freshParsed.fmod_dsp_buffer_length == 512);
    assert(freshParsed.fmod_dsp_num_buffers == 4);
    assert(freshParsed.boss_vfx_rt_scale == 75);
    assert(freshParsed.video_rt_max_height == 720);

    // Preset matching detects exact presets and returns -1 on custom tweaks
    assert(MatchGuiPreset(MakeGuiPreset(GuiPreset::DefaultLossless)) == 0);
    assert(MatchGuiPreset(MakeGuiPreset(GuiPreset::FrequentHeadsetSwitch)) == 1);
    assert(MatchGuiPreset(MakeGuiPreset(GuiPreset::LowSpecGpu)) == 2);
    assert(MatchGuiPreset(MakeGuiPreset(GuiPreset::MacCrossOverWine)) == 3);
    GuiConfigValues custom = MakeGuiPreset(GuiPreset::DefaultLossless);
    custom.boss_vfx_rt_scale = 50;
    assert(MatchGuiPreset(custom) == -1);
}

int main() {
    TestGuidFormatAndParse();
    TestCase1AutoFollowDefaultDevice();
    TestManualPinNonDefaultYieldsAutoFollow();
    TestCase2FallbackSyncAndReconnectRecovery();
    TestAsioBypassAndRetryBackoffAndLateAttach();
    TestGuiIniConfigRoundTrip();
    std::printf("All v1.5.0 Layer 12 audio device sync & GUI INI tests passed!\n");
    return 0;
}
