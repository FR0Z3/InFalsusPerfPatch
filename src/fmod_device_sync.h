#pragma once

#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace mousefix {

constexpr int32_t kFmodOutputTypeNoSound = 2;
constexpr int32_t kFmodOutputTypeWasapi = 6;
constexpr int32_t kFmodOutputTypeAsio = 7;

constexpr uint32_t kFmodCallbackDeviceListChanged = 0x0001u;
constexpr uint32_t kFmodCallbackDeviceLost = 0x0002u;
constexpr uint32_t kFmodCallbackDeviceReinitialize = 0x2000u;
constexpr uint32_t kFmodCallbackDeviceEventsMask =
    kFmodCallbackDeviceListChanged | kFmodCallbackDeviceLost | kFmodCallbackDeviceReinitialize;

constexpr uint64_t kFmodDeviceEventDebounceMs = 200;
constexpr uint64_t kFmodDeviceRetryIntervalMs = 500;
constexpr int32_t kFmodDeviceMaxRetries = 3;

// Matches FMOD_GUID and C# System.Guid exact 16-byte layout on Windows x64.
struct FmodGuid {
    uint32_t data1 = 0;
    uint16_t data2 = 0;
    uint16_t data3 = 0;
    uint8_t data4[8] = {0, 0, 0, 0, 0, 0, 0, 0};

    bool operator==(const FmodGuid& o) const {
        return data1 == o.data1 &&
               data2 == o.data2 &&
               data3 == o.data3 &&
               std::memcmp(data4, o.data4, sizeof(data4)) == 0;
    }

    bool operator!=(const FmodGuid& o) const {
        return !(*this == o);
    }

    bool IsEmpty() const {
        if (data1 != 0 || data2 != 0 || data3 != 0) return false;
        for (uint8_t b : data4) {
            if (b != 0) return false;
        }
        return true;
    }
};

static_assert(sizeof(FmodGuid) == 16, "FmodGuid must be 16 bytes");

inline std::string FormatFmodGuid(const FmodGuid& g) {
    char buf[40]{};
    std::snprintf(buf,
                  sizeof(buf),
                  "%08x-%04x-%04x-%02x%02x-%02x%02x%02x%02x%02x%02x",
                  static_cast<unsigned int>(g.data1),
                  static_cast<unsigned int>(g.data2),
                  static_cast<unsigned int>(g.data3),
                  static_cast<unsigned int>(g.data4[0]),
                  static_cast<unsigned int>(g.data4[1]),
                  static_cast<unsigned int>(g.data4[2]),
                  static_cast<unsigned int>(g.data4[3]),
                  static_cast<unsigned int>(g.data4[4]),
                  static_cast<unsigned int>(g.data4[5]),
                  static_cast<unsigned int>(g.data4[6]),
                  static_cast<unsigned int>(g.data4[7]));
    return std::string(buf);
}

inline int HexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return -1;
}

inline bool ParseHexBytes(const char* p, size_t byteCount, uint8_t* out) {
    for (size_t i = 0; i < byteCount; ++i) {
        int hi = HexVal(p[i * 2]);
        int lo = HexVal(p[i * 2 + 1]);
        if (hi < 0 || lo < 0) return false;
        out[i] = static_cast<uint8_t>((hi << 4) | lo);
    }
    return true;
}

// Parses standard 36-char "D" format GUID ("xxxxxxxx-xxxx-xxxx-xxxx-xxxxxxxxxxxx").
inline bool ParseFmodGuid(const char* str, FmodGuid& out) {
    if (!str) return false;
    size_t len = std::strlen(str);
    if (len != 36) return false;
    if (str[8] != '-' || str[13] != '-' || str[18] != '-' || str[23] != '-') return false;

    uint8_t b1[4]{}, b2[2]{}, b3[2]{}, b4a[2]{}, b4b[6]{};
    if (!ParseHexBytes(str + 0, 4, b1)) return false;
    if (!ParseHexBytes(str + 9, 2, b2)) return false;
    if (!ParseHexBytes(str + 14, 2, b3)) return false;
    if (!ParseHexBytes(str + 19, 2, b4a)) return false;
    if (!ParseHexBytes(str + 24, 6, b4b)) return false;

    out.data1 = (static_cast<uint32_t>(b1[0]) << 24) |
                (static_cast<uint32_t>(b1[1]) << 16) |
                (static_cast<uint32_t>(b1[2]) << 8) |
                static_cast<uint32_t>(b1[3]);
    out.data2 = static_cast<uint16_t>((static_cast<uint16_t>(b2[0]) << 8) | b2[1]);
    out.data3 = static_cast<uint16_t>((static_cast<uint16_t>(b3[0]) << 8) | b3[1]);
    out.data4[0] = b4a[0];
    out.data4[1] = b4a[1];
    std::memcpy(out.data4 + 2, b4b, 6);
    return true;
}

struct FmodDriverEntry {
    int32_t index = -1;
    FmodGuid guid{};
    std::string name;
};

enum class FmodDeviceActionKind {
    None = 0,
    SwitchToDriver,
    SyncPrefsOnly,
};

enum class FmodSwitchReason {
    None = 0,
    AutoFollowDefault,
    LateAttachDefault,
    ReconnectRecovery,
};

struct FmodDeviceAction {
    FmodDeviceActionKind kind = FmodDeviceActionKind::None;
    FmodSwitchReason reason = FmodSwitchReason::None;
    int32_t target_driver_index = -1;
    FmodGuid target_guid{};
};

// Pure, host-testable state machine for Layer 12:
//   - Layer 12A (fix_sync, default ON):
//       1) Keeps PlayerPrefs("audio_device") synchronized with FMOD's real active output device
//          when WASAPI falls back on DEVICELOST / DEVICEREINITIALIZE (eliminates Case 2 UI desync).
//       2) Automatically restores the user's preferred device when it reconnects after a fallback.
//   - Layer 12B (auto_follow_default, default OFF):
//       In WASAPI mode only (never ASIO or NOSOUND), follows Windows' current default playback
//       device (driver 0) at startup and on live device-change notifications, while yielding if
//       the player manually picks a non-default device in Settings during the current session.
class FmodDeviceSyncState {
public:
    bool IsWasapiActive() const {
        return initialized_ && output_type_ == kFmodOutputTypeWasapi;
    }

    bool IsInitialized() const { return initialized_; }
    bool HasCompletedInitialBoot() const { return initial_boot_completed_; }
    int32_t OutputType() const { return output_type_; }
    bool HasActualGuid() const { return has_actual_guid_; }
    const FmodGuid& ActualGuid() const { return actual_guid_; }
    int32_t ActualDriverIndex() const { return actual_driver_index_; }
    bool HasPreferredGuid() const { return has_preferred_guid_; }
    const FmodGuid& PreferredGuid() const { return preferred_guid_; }
    bool IsUserPinnedNonDefault() const { return user_pinned_non_default_; }
    bool IsPrefsSyncPending() const { return prefs_sync_pending_; }
    uint32_t PendingEventFlags() const { return pending_event_flags_; }

    // Called from FMOD.System::setOutput hook.
    void OnSetOutput(int32_t outputType) {
        output_type_ = outputType;
    }

    // Called from FMOD.System::init hook (after orig init returns FMOD_OK).
    void OnSystemInitialized(int32_t outputType, int32_t driverIndex, const FmodGuid& guid) {
        output_type_ = outputType;
        initialized_ = true;
        initial_boot_completed_ = true;
        actual_driver_index_ = driverIndex;
        actual_guid_ = guid;
        has_actual_guid_ = !guid.IsEmpty();

        if (user_explicit_select_pending_) {
            user_explicit_select_pending_ = false;
            user_pinned_non_default_ = (outputType == kFmodOutputTypeWasapi && driverIndex > 0);
        } else {
            user_pinned_non_default_ = false;
        }

        if (has_actual_guid_) {
            preferred_guid_ = guid;
            has_preferred_guid_ = true;
        }

        prefs_sync_pending_ = false;
        ClearPendingEvent();
    }

    // Called from FMOD.System::release hook.
    void OnSystemReleased() {
        initialized_ = false;
        actual_driver_index_ = -1;
        has_actual_guid_ = false;
        actual_guid_ = {};
        ClearPendingEvent();
    }

    // Called on first FMOD.System::update when hooks attached after StartUpScene already initialized FMOD
    // (common under BepInEx 6 late-attach). Returns SwitchToDriver(0) if auto-follow should align immediately.
    FmodDeviceAction OnLateAttachObserved(int32_t outputType,
                                          int32_t currentDriverIndex,
                                          const FmodGuid& currentGuid,
                                          bool autoFollowDefault,
                                          const std::vector<FmodDriverEntry>& drivers) {
        output_type_ = outputType;
        initialized_ = true;
        initial_boot_completed_ = true;
        actual_driver_index_ = currentDriverIndex;
        actual_guid_ = currentGuid;
        has_actual_guid_ = !currentGuid.IsEmpty();
        if (has_actual_guid_ && !has_preferred_guid_) {
            preferred_guid_ = currentGuid;
            has_preferred_guid_ = true;
        }

        FmodDeviceAction action;
        if (autoFollowDefault &&
            outputType == kFmodOutputTypeWasapi &&
            !user_pinned_non_default_ &&
            !drivers.empty() &&
            !drivers[0].guid.IsEmpty() &&
            (currentDriverIndex != 0 || currentGuid != drivers[0].guid)) {
            action.kind = FmodDeviceActionKind::SwitchToDriver;
            action.reason = FmodSwitchReason::LateAttachDefault;
            action.target_driver_index = drivers[0].index;
            action.target_guid = drivers[0].guid;
        }
        return action;
    }

    // Called from native FMOD system callback when (type & 0x2003) != 0.
    void OnDeviceCallbackEvent(uint32_t eventMask, uint64_t nowMs) {
        uint32_t filtered = eventMask & kFmodCallbackDeviceEventsMask;
        if (filtered == 0) return;
        pending_event_flags_ |= filtered;
        last_event_ms_ = nowMs;
        retry_count_ = 0;
        next_retry_ms_ = 0;
    }

    bool ShouldProcessPendingEvent(uint64_t nowMs) const {
        if (pending_event_flags_ == 0 || !initialized_) return false;
        if (next_retry_ms_ != 0) {
            return nowMs >= next_retry_ms_;
        }
        return nowMs >= last_event_ms_ + kFmodDeviceEventDebounceMs;
    }

    // Evaluates a debounced device event inside FMOD.System::update().
    FmodDeviceAction EvaluatePendingEvent(uint64_t nowMs,
                                          bool fixSync,
                                          bool autoFollowDefault,
                                          int32_t currentDriverIndex,
                                          const FmodGuid& currentGuid,
                                          const std::vector<FmodDriverEntry>& drivers) {
        FmodDeviceAction action;
        if (!ShouldProcessPendingEvent(nowMs)) return action;

        const uint32_t flags = pending_event_flags_;

        // Strictly WASAPI-only: never disturb ASIO or NOSOUND sessions.
        if (output_type_ != kFmodOutputTypeWasapi || (!fixSync && !autoFollowDefault)) {
            ClearPendingEvent();
            return action;
        }

        if (drivers.empty()) {
            // All audio endpoints temporarily unplugged; wait for next DEVICELISTCHANGED.
            ClearPendingEvent();
            return action;
        }

        const bool hadFallbackOrDrift =
            !currentGuid.IsEmpty() && (!has_actual_guid_ || currentGuid != actual_guid_);

        // 1) Layer 12B: Auto-follow Windows default playback device (driver 0),
        //    unless the player explicitly pinned a non-default device in Settings this session.
        if (autoFollowDefault && !user_pinned_non_default_) {
            const FmodDriverEntry& def = drivers[0];
            if (!def.guid.IsEmpty() && (currentDriverIndex != def.index || currentGuid != def.guid)) {
                action.kind = FmodDeviceActionKind::SwitchToDriver;
                action.reason = FmodSwitchReason::AutoFollowDefault;
                action.target_driver_index = def.index;
                action.target_guid = def.guid;
                return action;
            }
            if (hadFallbackOrDrift) {
                actual_driver_index_ = currentDriverIndex;
                actual_guid_ = currentGuid;
                has_actual_guid_ = true;
                preferred_guid_ = currentGuid;
                has_preferred_guid_ = true;
                prefs_sync_pending_ = true;
                action.kind = FmodDeviceActionKind::SyncPrefsOnly;
                action.target_guid = currentGuid;
            }
            ClearPendingEvent();
            return action;
        }

        // 2) Layer 12A: Pure bugfix mode (or user manually pinned a non-default device):
        //    - If the user's preferred device was lost earlier (so FMOD fell back to another device),
        //      and the preferred device is now back in the driver list, seamlessly restore it!
        //    - Otherwise, if FMOD drifted/fell back (e.g., DEVICELOST / DEVICEREINITIALIZE),
        //      record FMOD's real active GUID and mark PlayerPrefs for main-thread sync so
        //      Settings UI never lies (fixes Case 2).
        if (fixSync) {
            if (has_preferred_guid_ && !preferred_guid_.IsEmpty() && currentGuid != preferred_guid_) {
                for (const auto& drv : drivers) {
                    if (drv.guid == preferred_guid_) {
                        action.kind = FmodDeviceActionKind::SwitchToDriver;
                        action.reason = FmodSwitchReason::ReconnectRecovery;
                        action.target_driver_index = drv.index;
                        action.target_guid = drv.guid;
                        return action;
                    }
                }
            }

            if (hadFallbackOrDrift || (flags & (kFmodCallbackDeviceLost | kFmodCallbackDeviceReinitialize)) != 0) {
                if (!currentGuid.IsEmpty()) {
                    const bool changed = (!has_actual_guid_ || currentGuid != actual_guid_);
                    actual_driver_index_ = currentDriverIndex;
                    actual_guid_ = currentGuid;
                    has_actual_guid_ = true;
                    if (changed) {
                        prefs_sync_pending_ = true;
                        action.kind = FmodDeviceActionKind::SyncPrefsOnly;
                        action.target_guid = currentGuid;
                    }
                }
            }
        }

        ClearPendingEvent();
        return action;
    }

    void OnHotSwitchSucceeded(int32_t newDriverIndex,
                              const FmodGuid& newGuid,
                              FmodSwitchReason reason) {
        actual_driver_index_ = newDriverIndex;
        actual_guid_ = newGuid;
        has_actual_guid_ = !newGuid.IsEmpty();
        if (reason == FmodSwitchReason::AutoFollowDefault ||
            reason == FmodSwitchReason::LateAttachDefault) {
            if (has_actual_guid_) {
                preferred_guid_ = newGuid;
                has_preferred_guid_ = true;
            }
        }
        if (has_actual_guid_) {
            prefs_sync_pending_ = true;
        }
        ClearPendingEvent();
    }

    // Returns true if another retry is scheduled; false if retry cap was reached.
    bool OnHotSwitchFailed(uint64_t nowMs) {
        ++retry_count_;
        if (retry_count_ <= kFmodDeviceMaxRetries) {
            next_retry_ms_ = nowMs + kFmodDeviceRetryIntervalMs;
            return true;
        }
        ClearPendingEvent();
        return false;
    }

    // Main-thread hook: PlayerPrefs::SetString("audio_device", value)
    void OnPlayerPrefsSetAudioDevice(const char* valueUtf8) {
        prefs_sync_pending_ = false;
        if (initialized_) {
            user_explicit_select_pending_ = true;
            FmodGuid parsed{};
            if (ParseFmodGuid(valueUtf8, parsed) && !parsed.IsEmpty()) {
                preferred_guid_ = parsed;
                has_preferred_guid_ = true;
            }
        }
    }

    enum class PrefsGetDecision {
        PassThrough = 0,
        ReturnEmptyForStartupDefault,
        SyncAndReturnActualGuid,
    };

    // Main-thread hook: PlayerPrefs::GetString("audio_device", defaultValue)
    PrefsGetDecision EvaluatePlayerPrefsGetAudioDevice(bool fixSync,
                                                       bool autoFollowDefault,
                                                       bool isWasapiPref,
                                                       std::string& outGuidStr) {
        // Initial boot before first FMOD init: in Layer 12B WASAPI mode, return ""
        // so StartUpScene::Start initializes on Windows' current default device (driver 0).
        if (!initial_boot_completed_) {
            if (autoFollowDefault && isWasapiPref) {
                return PrefsGetDecision::ReturnEmptyForStartupDefault;
            }
            return PrefsGetDecision::PassThrough;
        }

        // After FMOD is live: if FMOD's actual output device changed behind PlayerPrefs's back
        // (hot-switch or WASAPI fallback), sync PlayerPrefs on the main thread and return the
        // true active GUID so UiSettingAudioPanel::_oE and _yA::_iK always see reality.
        if ((fixSync || autoFollowDefault) &&
            prefs_sync_pending_ &&
            initialized_ &&
            output_type_ == kFmodOutputTypeWasapi &&
            has_actual_guid_ &&
            !actual_guid_.IsEmpty()) {
            prefs_sync_pending_ = false;
            outGuidStr = FormatFmodGuid(actual_guid_);
            return PrefsGetDecision::SyncAndReturnActualGuid;
        }

        return PrefsGetDecision::PassThrough;
    }

private:
    void ClearPendingEvent() {
        pending_event_flags_ = 0;
        last_event_ms_ = 0;
        retry_count_ = 0;
        next_retry_ms_ = 0;
    }

    bool initialized_ = false;
    bool initial_boot_completed_ = false;
    int32_t output_type_ = 0;
    bool has_actual_guid_ = false;
    FmodGuid actual_guid_{};
    int32_t actual_driver_index_ = -1;
    bool has_preferred_guid_ = false;
    FmodGuid preferred_guid_{};
    bool user_pinned_non_default_ = false;
    bool user_explicit_select_pending_ = false;
    bool prefs_sync_pending_ = false;

    uint32_t pending_event_flags_ = 0;
    uint64_t last_event_ms_ = 0;
    int32_t retry_count_ = 0;
    uint64_t next_retry_ms_ = 0;
};

} // namespace mousefix
