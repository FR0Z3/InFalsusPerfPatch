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

// Pure in-memory check safe inside DllMain: skip UnityCrashHandler helper processes;
// full Unity IL2CPP host verification (GameAssembly.dll presence / optional target_process)
// runs cleanly in the init thread.
bool ShouldStartInitThread() {
    wchar_t buf[MAX_PATH * 4]{};
    DWORD len = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    if (len == 0) return false;
    std::wstring path(buf, len);
    size_t sep = path.find_last_of(L"\\/");
    std::wstring exeName = (sep == std::wstring::npos) ? path : path.substr(sep + 1);
    for (auto& ch : exeName) ch = static_cast<wchar_t>(std::towlower(ch));
    return exeName.find(L"unitycrashhandler") == std::wstring::npos;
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
