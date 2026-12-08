#include "perf_fix_hooks.h"

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cwctype>
#include <iterator>
#include <mutex>
#include <string>

#ifndef LOAD_LIBRARY_SEARCH_SYSTEM32
#define LOAD_LIBRARY_SEARCH_SYSTEM32 0x00000800
#endif

// Single source of truth generated from src/winhttp_exports.txt
#include "winhttp_exports.inc"

extern "C" {
void* g_winhttp_procs[kWinHttpExportCount]{};
}

namespace {

std::once_flag g_load_once;
HMODULE g_real_winhttp = nullptr;

void EnsureRealWinHttpLoaded() {
    std::call_once(g_load_once, []() {
        // Preferred: Windows native System32-only loader flag (no hardcoded drive letter or path)
        g_real_winhttp = LoadLibraryExW(L"winhttp.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);

        // Fallback for older Wine environments without LOAD_LIBRARY_SEARCH_SYSTEM32 support
        if (!g_real_winhttp) {
            wchar_t sysDir[MAX_PATH]{};
            UINT len = GetSystemDirectoryW(sysDir, MAX_PATH);
            if (len > 0 && len < MAX_PATH) {
                std::wstring path(sysDir, len);
                path += L"\\winhttp.dll";
                g_real_winhttp = LoadLibraryW(path.c_str());
            }
        }
        if (!g_real_winhttp) return;

        for (size_t i = 0; i < kWinHttpExportCount; ++i) {
            g_winhttp_procs[i] = reinterpret_cast<void*>(
                GetProcAddress(g_real_winhttp, kWinHttpExportNames[i]));
        }
    });
}

// Pure stack-only check safe inside DllMain (zero heap allocation): skip UnityCrashHandler
// helper processes; full Unity IL2CPP host verification (GameAssembly.dll presence /
// optional target_process) runs cleanly in the init thread.
bool ShouldStartInitThread() {
    wchar_t buf[MAX_PATH * 4]{};
    DWORD len = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    if (len == 0 || len >= static_cast<DWORD>(std::size(buf))) return false;
    buf[len] = L'\0';

    const wchar_t* exeName = buf;
    for (DWORD i = 0; i < len; ++i) {
        if (buf[i] == L'\\' || buf[i] == L'/') {
            exeName = buf + i + 1;
        }
    }

    constexpr wchar_t kNeedle[] = L"unitycrashhandler";
    constexpr size_t kNeedleLen = (sizeof(kNeedle) / sizeof(kNeedle[0])) - 1;
    for (const wchar_t* p = exeName; *p; ++p) {
        size_t i = 0;
        while (i < kNeedleLen && p[i] &&
               static_cast<wchar_t>(std::towlower(p[i])) == kNeedle[i]) {
            ++i;
        }
        if (i == kNeedleLen) return false;
    }
    return true;
}

} // namespace

extern "C" {

void* ResolveRealWinHttpProc(uint32_t idx) {
    EnsureRealWinHttpLoaded();
    if (idx >= kWinHttpExportCount) return nullptr;
    return g_winhttp_procs[idx];
}

} // extern "C"

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    switch (fdwReason) {
        case DLL_PROCESS_ATTACH:
            DisableThreadLibraryCalls(hinstDLL);
            if (ShouldStartInitThread()) {
                StartPerfFixInitThread();
            }
            break;
        case DLL_PROCESS_DETACH:
            if (lpvReserved == nullptr) {
                ShutdownPerfFix();
            }
            break;
        default:
            break;
    }
    return TRUE;
}
