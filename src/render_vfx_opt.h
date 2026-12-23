#pragma once

#include "boss_vfx_opt.h"

#include <cstdint>

namespace mousefix {

// Layer 14: Gameplay VFX blur-pass collapse & optional half-rate cadence.
//
// Mode 0: Native 16 passes (BackgroundDiamond 1+7, JudgementLineMeshEffect 1+7)
// Mode 1: Blur collapse (16 -> 3 passes: Diamond 8->1, JudgementLine 8->2; skips 8 unused transient RTs)
// Mode 2: Blur collapse + half-rate cadence (updates persistent RTs every 2nd frame; notes/track stay full Hz)
enum class VfxBlurMode : int {
    Native = 0,
    Collapse = 1,
    CollapseHalfRate = 2,
};

inline int ClampVfxBlurMode(int mode) {
    if (mode <= 0) return 0;
    if (mode >= 2) return 2;
    return mode;
}

enum class VfxBlurStepAction : uint8_t {
    RunOriginal = 0,       // Pass through unmodified
    Skip = 1,              // Skip this redundant blur pass
    SaveRawAndSkip = 2,    // JudgementLine call #1: snapshot m_RawRT handle, skip pass
    RunWithSavedRaw = 3,   // JudgementLine call #7: blit saved m_RawRT -> m_FinalBlurredRT
};

inline VfxBlurStepAction DecideDiamondBlurStep(int mode, int call_index_1based) {
    if (ClampVfxBlurMode(mode) == 0) {
        return VfxBlurStepAction::RunOriginal;
    }
    // Pass #0 already drew directly into BackgroundDiamond's persistent imported RT;
    // all 7 follow-up blur passes can be skipped while keeping crisp diamond visuals.
    (void)call_index_1based;
    return VfxBlurStepAction::Skip;
}

inline VfxBlurStepAction DecideJudgementLineBlurStep(int mode, int call_index_1based) {
    if (ClampVfxBlurMode(mode) == 0) {
        return VfxBlurStepAction::RunOriginal;
    }
    if (call_index_1based == 1) {
        return VfxBlurStepAction::SaveRawAndSkip;
    }
    if (call_index_1based == 7) {
        return VfxBlurStepAction::RunWithSavedRaw;
    }
    return VfxBlurStepAction::Skip;
}

// Transient 4+4 blur pyramid RenderGraph textures created inside BackgroundDiamond::_n and
// JudgementLineMeshEffect::_w that are never referenced once blur steps #1..#6 (and Diamond #7)
// are collapsed.
inline bool IsCollapsibleVfxTransientTexName(const uint16_t* utf16_chars, int32_t length) {
    if (!utf16_chars || length <= 0) return false;
    return Utf16EqualsAscii(utf16_chars, length, "_BackgroundDiamond_DownOne") ||
           Utf16EqualsAscii(utf16_chars, length, "_BackgroundDiamond_UpOne") ||
           Utf16EqualsAscii(utf16_chars, length, "_BackgroundDiamond_DownTwo") ||
           Utf16EqualsAscii(utf16_chars, length, "_BackgroundDiamond_UpTwo") ||
           Utf16EqualsAscii(utf16_chars, length, "_JudgementLine_DownOne") ||
           Utf16EqualsAscii(utf16_chars, length, "_JudgementLine_UpOne") ||
           Utf16EqualsAscii(utf16_chars, length, "_JudgementLine_DownTwo") ||
           Utf16EqualsAscii(utf16_chars, length, "_JudgementLine_UpTwo");
}

// Per-instance half-rate cadence tracker for persistent-RT VFX components.
// Forces the first 2 frames after activation or instance change to render so the persistent RT
// is always populated before skipping alternate frames.
class VfxHalfRateCadence {
public:
    static constexpr uint32_t kWarmupFrames = 2;

    void Reset() {
        last_instance_ = nullptr;
        frame_count_ = 0;
    }

    // Returns true if this frame should render, false if it may safely skip and reuse the
    // persistent RenderTexture from the previous frame.
    bool ShouldRenderFrame(const void* instance, int mode) {
        if (ClampVfxBlurMode(mode) < 2) {
            last_instance_ = instance;
            frame_count_ = 0;
            return true;
        }
        if (instance != last_instance_) {
            last_instance_ = instance;
            frame_count_ = 0;
        }
        const uint32_t idx = frame_count_++;
        if (idx < kWarmupFrames) {
            return true;
        }
        // After 2 warmup frames (0, 1), render on even indices (2, 4, 6, ...), skip odd (3, 5, ...).
        return (idx & 1u) == 0u;
    }

private:
    const void* last_instance_ = nullptr;
    uint32_t frame_count_ = 0;
};

} // namespace mousefix
