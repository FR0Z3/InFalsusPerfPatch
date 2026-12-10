#pragma once

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace mousefix {

enum class BepInExCompatMode : int {
    Auto = 0,
    Disabled = 1,
    ForceEnabled = 2,
};

enum class PrologueState : int {
    Clean = 0,
    NearJmpE9 = 1,
    AbsJmpRipFF25 = 2,
    AbsJmpReg = 3,
    ShortJmpEB = 4,
};

inline const char* PrologueStateLabel(PrologueState state) {
    switch (state) {
        case PrologueState::Clean: return "clean";
        case PrologueState::NearJmpE9: return "E9 near jmp";
        case PrologueState::AbsJmpRipFF25: return "FF 25 RIP-relative abs jmp";
        case PrologueState::AbsJmpReg: return "register abs jmp";
        case PrologueState::ShortJmpEB: return "EB short jmp";
    }
    return "unknown";
}

inline const char* BepInExCompatModeLabel(BepInExCompatMode mode) {
    switch (mode) {
        case BepInExCompatMode::Auto: return "auto";
        case BepInExCompatMode::Disabled: return "0";
        case BepInExCompatMode::ForceEnabled: return "1";
    }
    return "auto";
}

namespace detail {

inline std::string_view TrimAscii(std::string_view sv) {
    while (!sv.empty() && (sv.front() == ' ' || sv.front() == '\t' || sv.front() == '\r' || sv.front() == '\n')) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && (sv.back() == ' ' || sv.back() == '\t' || sv.back() == '\r' || sv.back() == '\n')) {
        sv.remove_suffix(1);
    }
    return sv;
}

inline bool EqualsIgnoreCaseAscii(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(a[i])) !=
            std::tolower(static_cast<unsigned char>(b[i]))) {
            return false;
        }
    }
    return true;
}

} // namespace detail

inline BepInExCompatMode ParseBepInExCompatMode(std::string_view raw, BepInExCompatMode fallback) {
    std::string_view v = detail::TrimAscii(raw);
    if (detail::EqualsIgnoreCaseAscii(v, "auto")) {
        return BepInExCompatMode::Auto;
    }
    if (detail::EqualsIgnoreCaseAscii(v, "1") ||
        detail::EqualsIgnoreCaseAscii(v, "true") ||
        detail::EqualsIgnoreCaseAscii(v, "yes") ||
        detail::EqualsIgnoreCaseAscii(v, "on") ||
        detail::EqualsIgnoreCaseAscii(v, "force")) {
        return BepInExCompatMode::ForceEnabled;
    }
    if (detail::EqualsIgnoreCaseAscii(v, "0") ||
        detail::EqualsIgnoreCaseAscii(v, "false") ||
        detail::EqualsIgnoreCaseAscii(v, "no") ||
        detail::EqualsIgnoreCaseAscii(v, "off")) {
        return BepInExCompatMode::Disabled;
    }
    return fallback;
}

inline int EffectiveInitTimeoutSec(int baseTimeoutSec, int bepinexTimeoutSec, bool bepinexActive) {
    if (!bepinexActive) return baseTimeoutSec;
    return std::max(baseTimeoutSec, bepinexTimeoutSec);
}

// Parses Unity Doorstop v3 ([UnityDoorstop]) and v4 ([General]) doorstop_config.ini
// to determine whether Doorstop / BepInEx is enabled.
inline bool ParseDoorstopEnabled(std::string_view iniContent) {
    if (iniContent.size() >= 3 &&
        static_cast<unsigned char>(iniContent[0]) == 0xEF &&
        static_cast<unsigned char>(iniContent[1]) == 0xBB &&
        static_cast<unsigned char>(iniContent[2]) == 0xBF) {
        iniContent.remove_prefix(3);
    }

    bool inDoorstopSection = false;
    bool enabled = false;

    size_t pos = 0;
    while (pos < iniContent.size()) {
        size_t nl = iniContent.find('\n', pos);
        std::string_view line = (nl == std::string_view::npos)
            ? iniContent.substr(pos)
            : iniContent.substr(pos, nl - pos);
        pos = (nl == std::string_view::npos) ? iniContent.size() : (nl + 1);

        size_t semi = line.find(';');
        if (semi != std::string_view::npos) line = line.substr(0, semi);
        size_t hash = line.find('#');
        if (hash != std::string_view::npos) line = line.substr(0, hash);

        line = detail::TrimAscii(line);
        if (line.empty()) continue;

        if (line.front() == '[' && line.back() == ']') {
            std::string_view sec = detail::TrimAscii(line.substr(1, line.size() - 2));
            inDoorstopSection = detail::EqualsIgnoreCaseAscii(sec, "General") ||
                                detail::EqualsIgnoreCaseAscii(sec, "UnityDoorstop");
            continue;
        }

        if (!inDoorstopSection) continue;

        size_t eq = line.find('=');
        if (eq == std::string_view::npos) continue;

        std::string_view key = detail::TrimAscii(line.substr(0, eq));
        std::string_view val = detail::TrimAscii(line.substr(eq + 1));

        if (detail::EqualsIgnoreCaseAscii(key, "enabled")) {
            if (detail::EqualsIgnoreCaseAscii(val, "true") ||
                detail::EqualsIgnoreCaseAscii(val, "1") ||
                detail::EqualsIgnoreCaseAscii(val, "yes") ||
                detail::EqualsIgnoreCaseAscii(val, "on")) {
                enabled = true;
            } else if (detail::EqualsIgnoreCaseAscii(val, "false") ||
                       detail::EqualsIgnoreCaseAscii(val, "0") ||
                       detail::EqualsIgnoreCaseAscii(val, "no") ||
                       detail::EqualsIgnoreCaseAscii(val, "off")) {
                enabled = false;
            }
        }
    }

    return enabled;
}

// Inspects the entry bytes of a target x86-64 function to detect common external
// inline hooks (Dobby / HarmonyX / MonoMod / MinHook).
inline PrologueState ClassifyHookPrologue(const uint8_t* bytes, size_t len) {
    if (!bytes || len < 2) return PrologueState::Clean;

    if (bytes[0] == 0xE9 && len >= 5) {
        return PrologueState::NearJmpE9;
    }
    if (bytes[0] == 0xEB) {
        return PrologueState::ShortJmpEB;
    }
    if (len >= 6 && bytes[0] == 0xFF && bytes[1] == 0x25) {
        return PrologueState::AbsJmpRipFF25;
    }
    // movabs rax, imm64; jmp rax (48 B8 <8B> FF E0)
    if (len >= 12 && bytes[0] == 0x48 && bytes[1] == 0xB8 &&
        bytes[10] == 0xFF && bytes[11] == 0xE0) {
        return PrologueState::AbsJmpReg;
    }
    // movabs r11, imm64; jmp r11 (49 BB <8B> 41 FF E3)
    if (len >= 13 && bytes[0] == 0x49 && bytes[1] == 0xBB &&
        bytes[10] == 0x41 && bytes[11] == 0xFF && bytes[12] == 0xE3) {
        return PrologueState::AbsJmpReg;
    }
    // movabs r10, imm64; jmp r10 (49 BA <8B> 41 FF E2)
    if (len >= 13 && bytes[0] == 0x49 && bytes[1] == 0xBA &&
        bytes[10] == 0x41 && bytes[11] == 0xFF && bytes[12] == 0xE2) {
        return PrologueState::AbsJmpReg;
    }
    // push rax; movabs rax, imm64; xchg [rsp], rax; ret (50 48 B8 <8B> 48 87 04 24 C3)
    if (len >= 16 && bytes[0] == 0x50 && bytes[1] == 0x48 && bytes[2] == 0xB8 &&
        bytes[11] == 0x48 && bytes[12] == 0x87 && bytes[13] == 0x04 &&
        bytes[14] == 0x24 && bytes[15] == 0xC3) {
        return PrologueState::AbsJmpReg;
    }

    return PrologueState::Clean;
}

} // namespace mousefix
