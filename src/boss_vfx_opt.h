#pragma once

#include <cstddef>
#include <cstdint>

namespace mousefix {

enum class RenderGraphTexCategory : uint8_t {
    Other = 0,
    BossPostEffect = 1,      // _SpecialScene_*_TempRT, _BlurHighQualityTemp
    JudgementOrDiamond = 2,  // _JudgementLine_*, _BackgroundDiamond_*
};

// Clamp RenderGraph RT resolution scale percentage.
// 0 or >= 100 means disabled (100% vanilla resolution).
// Active values are clamped to [50, 100] so post-effect shaders never collapse into illegible blocks.
inline int ClampBossVfxRtScale(int pct) {
    if (pct <= 0 || pct >= 100) return 100;
    if (pct < 50) return 50;
    return pct;
}

inline bool Utf16StartsWithAscii(const uint16_t* s, int32_t len, const char* prefix) {
    if (!s || !prefix || len <= 0) return false;
    int32_t i = 0;
    while (prefix[i] != '\0') {
        if (i >= len) return false;
        if (s[i] != static_cast<uint16_t>(static_cast<unsigned char>(prefix[i]))) return false;
        ++i;
    }
    return true;
}

inline bool Utf16EqualsAscii(const uint16_t* s, int32_t len, const char* target) {
    if (!s || !target || len <= 0) return false;
    int32_t i = 0;
    while (target[i] != '\0') {
        if (i >= len) return false;
        if (s[i] != static_cast<uint16_t>(static_cast<unsigned char>(target[i]))) return false;
        ++i;
    }
    return i == len;
}

// Strict allowlist classifier for UniversalRenderer::CreateRenderGraphTexture texture names.
// Never matches camera color/depth targets, shadow maps, UI textures, or unknown URP internals.
inline RenderGraphTexCategory ClassifyRenderGraphTextureName(const uint16_t* utf16_chars, int32_t length) {
    if (!utf16_chars || length <= 0) return RenderGraphTexCategory::Other;
    if (Utf16StartsWithAscii(utf16_chars, length, "_SpecialScene_") ||
        Utf16EqualsAscii(utf16_chars, length, "_BlurHighQualityTemp")) {
        return RenderGraphTexCategory::BossPostEffect;
    }
    if (Utf16StartsWithAscii(utf16_chars, length, "_JudgementLine_") ||
        Utf16StartsWithAscii(utf16_chars, length, "_BackgroundDiamond_")) {
        return RenderGraphTexCategory::JudgementOrDiamond;
    }
    return RenderGraphTexCategory::Other;
}

// Compute proportionally scaled, even-aligned RenderGraph texture dimensions.
// Never upscales, keeps dimensions >= 64 (unless source is already smaller), and returns true
// only when the resulting dimensions strictly shrink.
inline bool ComputeScaledRenderGraphDimensions(int src_w,
                                               int src_h,
                                               int scale_pct,
                                               int& out_w,
                                               int& out_h) {
    out_w = src_w;
    out_h = src_h;
    int pct = ClampBossVfxRtScale(scale_pct);
    if (pct >= 100 || src_w <= 64 || src_h <= 64) {
        return false;
    }

    int nw = static_cast<int>((static_cast<int64_t>(src_w) * pct) / 100);
    int nh = static_cast<int>((static_cast<int64_t>(src_h) * pct) / 100);

    // Even-align to keep mip/blit math clean.
    nw &= ~1;
    nh &= ~1;

    if (nw < 64) nw = 64;
    if (nh < 64) nh = 64;
    if (nw > src_w) nw = src_w;
    if (nh > src_h) nh = src_h;

    if (nw < src_w || nh < src_h) {
        out_w = nw;
        out_h = nh;
        return true;
    }
    return false;
}

} // namespace mousefix
