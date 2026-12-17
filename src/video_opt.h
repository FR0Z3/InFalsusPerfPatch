#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string_view>

namespace mousefix {

constexpr int32_t kMinVideoRtHeight = 240;
constexpr int32_t kMaxVideoRtHeight = 2160;
constexpr int32_t kMinFmodDspBufferLength = 256;
constexpr int32_t kMaxFmodDspBufferLength = 2048;
constexpr int32_t kMinFmodDspNumBuffers = 2;
constexpr int32_t kMaxFmodDspNumBuffers = 8;
constexpr int32_t kFmodMaxSoftwareRateHz = 192000;

inline constexpr bool StartsWithU16(std::u16string_view s, std::u16string_view prefix) {
    return s.size() >= prefix.size() && s.substr(0, prefix.size()) == prefix;
}

inline constexpr bool CanForceVideoSkipOnDrop(std::u16string_view sceneName, std::u16string_view clipName) {
    // Addressables can load startup/title videos under generated or versioned scene names
    // (e.g. StartUpScene / StartUpSceneV2, TitleScene / TitleSceneV2 in game v1.5.0+).
    // Match known startup/title VideoClip names as well, and leave skipOnDrop untouched
    // if either identity is unknown.
    return !sceneName.empty() && !clipName.empty() &&
           !StartsWithU16(sceneName, u"StartUpScene") &&
           !StartsWithU16(sceneName, u"TitleScene") &&
           clipName != u"Main-Title-Bg-V3-Loop" &&
           clipName != u"Intro-Splash-Final-V4";
}

// Clamps a successful FMOD.System.getDriverInfo() sample rate to FMOD's 192 kHz software
// mixer maximum so both setSoftwareFormat() and the game's audio clock ratios stay in sync.
// Returns true iff rateHz was clamped.
inline bool ClampFmodReportedSampleRate(int32_t fmodResult, int32_t& rateHz) {
    if (fmodResult == 0 && rateHz > kFmodMaxSoftwareRateHz) {
        rateHz = kFmodMaxSoftwareRateHz;
        return true;
    }
    return false;
}

inline int32_t ClampVideoMaxHeight(int32_t val) {
    if (val <= 0) return 0;
    if (val < kMinVideoRtHeight) return kMinVideoRtHeight;
    if (val > kMaxVideoRtHeight) return kMaxVideoRtHeight;
    return val;
}

inline int32_t ClampFmodDspBufferLength(int32_t val) {
    if (val <= 0) return 0;
    if (val < kMinFmodDspBufferLength) return kMinFmodDspBufferLength;
    if (val > kMaxFmodDspBufferLength) return kMaxFmodDspBufferLength;
    // Align to 64-sample granularity (FMOD accepts powers of 2 / multiples of 64)
    return (val + 32) & ~63;
}

inline int32_t ClampFmodDspNumBuffers(int32_t val) {
    if (val <= 0) return 0;
    if (val < kMinFmodDspNumBuffers) return kMinFmodDspNumBuffers;
    if (val > kMaxFmodDspNumBuffers) return kMaxFmodDspNumBuffers;
    return val;
}

inline int32_t RoundToEvenClamped(double v, int32_t maxVal) {
    int32_t rounded = static_cast<int32_t>(std::llround(v));
    if (rounded < 2) rounded = 2;
    if (rounded > maxVal) rounded = maxVal;
    // Round down to even if odd (unless maxVal is odd and we hit maxVal)
    if ((rounded & 1) != 0 && rounded > 2) {
        --rounded;
    }
    return rounded;
}

// Computes an aspect-preserving capped RenderTexture size for VideoPlayer targets.
// - Never upscales (outW <= srcW && outH <= srcH).
// - Never skips or disables video playback; only caps oversized RenderTextures (e.g. 2560x1440 -> 1920x1080 or 1280x720).
// - Returns true iff downscaling is needed (outW < srcW || outH < srcH).
inline bool ComputeCappedVideoDimensions(int32_t srcW,
                                         int32_t srcH,
                                         int32_t screenW,
                                         int32_t screenH,
                                         bool capToScreen,
                                         int32_t maxHeightOverride,
                                         int32_t& outW,
                                         int32_t& outH) {
    outW = srcW;
    outH = srcH;
    if (srcW <= 2 || srcH <= 2) {
        return false;
    }

    double scale = 1.0;

    if (capToScreen && screenW > 0 && screenH > 0) {
        if (srcW > screenW || srcH > screenH) {
            const double sx = static_cast<double>(screenW) / static_cast<double>(srcW);
            const double sy = static_cast<double>(screenH) / static_cast<double>(srcH);
            const double sScreen = std::min(sx, sy);
            if (sScreen < scale) {
                scale = sScreen;
            }
        }
    }

    const int32_t clampedOverride = ClampVideoMaxHeight(maxHeightOverride);
    if (clampedOverride > 0 && srcH > clampedOverride) {
        const double sHeight = static_cast<double>(clampedOverride) / static_cast<double>(srcH);
        if (sHeight < scale) {
            scale = sHeight;
        }
    }

    if (scale >= 0.999) {
        return false;
    }

    const int32_t newW = RoundToEvenClamped(static_cast<double>(srcW) * scale, srcW);
    const int32_t newH = RoundToEvenClamped(static_cast<double>(srcH) * scale, srcH);
    if (newW >= srcW && newH >= srcH) {
        return false;
    }

    outW = newW;
    outH = newH;
    return true;
}

} // namespace mousefix
