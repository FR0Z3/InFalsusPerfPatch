#include "config.h"
#include "perf_fix_hooks.h"

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cwctype>
#include <iterator>
#include <mutex>
#include <string>

#ifndef INFALSUS_PROXY_NONE
// Single source of truth generated from src/<proxy>_exports.txt
#include "proxy_exports.inc"

extern "C" {
void* g_proxy_procs[kProxyExportCount]{};
}
#else
namespace {
constexpr char kProxyModeLabel[] = "standalone InFalsusPerfPatch.dll";
}
#endif

namespace {

HMODULE g_self_module = nullptr;

#ifndef INFALSUS_PROXY_NONE
std::once_flag g_load_once;
HMODULE g_real_proxy_dll = nullptr;

bool IsPointerInsideSelfModule(void* ptr) {
    if (!ptr || !g_self_module) return false;
    HMODULE owner = nullptr;
    if (GetModuleHandleExW(
            GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(ptr),
            &owner)) {
        return owner == g_self_module;
    }
    return false;
}

HMODULE LoadRealSystemProxyDll() {
    // CRITICAL: Always pass the FULL System32 path (e.g. C:\Windows\System32\hid.dll).
    // Passing a bare filename like L"hid.dll" — even with LOAD_LIBRARY_SEARCH_SYSTEM32 —
    // matches the already-loaded local proxy DLL in Windows/Wine's LdrLoadDll module list
    // and returns our own HMODULE, causing every proxy thunk to jump back to itself forever.
    wchar_t sysDir[MAX_PATH]{};
    UINT len = GetSystemDirectoryW(sysDir, MAX_PATH);
    if (len == 0 || len >= MAX_PATH) {
        return nullptr;
    }

    std::wstring fullPath(sysDir, len);
    if (!fullPath.empty() && fullPath.back() != L'\\' && fullPath.back() != L'/') {
        fullPath += L'\\';
    }
    fullPath += kProxyDllNameW;

    HMODULE mod = LoadLibraryW(fullPath.c_str());
    if (mod && mod == g_self_module) {
        FreeLibrary(mod);
        mod = nullptr;
    }
    if (!mod) {
        mod = LoadLibraryExW(fullPath.c_str(), nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
        if (mod && mod == g_self_module) {
            FreeLibrary(mod);
            mod = nullptr;
        }
    }
    return mod;
}

void EnsureRealProxyLoaded() {
    std::call_once(g_load_once, []() {
        g_real_proxy_dll = LoadRealSystemProxyDll();
        if (!g_real_proxy_dll) return;

        for (size_t i = 0; i < kProxyExportCount; ++i) {
            void* proc = reinterpret_cast<void*>(
                GetProcAddress(g_real_proxy_dll, kProxyExportNames[i]));
            if (proc && !IsPointerInsideSelfModule(proc)) {
                g_proxy_procs[i] = proc;
            }
        }
    });
}
#endif

#ifndef INFALSUS_PROXY_NONE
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
#endif

} // namespace

const char* GetPerfFixLoaderLabel() {
    return kProxyModeLabel;
}

#ifndef INFALSUS_PROXY_NONE
extern "C" {

void* ResolveRealProxyProc(uint32_t idx) {
    EnsureRealProxyLoaded();
    if (idx >= kProxyExportCount) return nullptr;
    return g_proxy_procs[idx];
}

} // extern "C"
#else
extern "C" {

__declspec(dllexport) int32_t PerfFix_Initialize() {
    StartPerfFixInitThread();
    return kPerfFixInitStarted;
}

__declspec(dllexport) int32_t PerfFix_InitializeEx(const PerfFixExternalConfig* cfg) {
    return StartPerfFixWithExternalConfig(cfg);
}

__declspec(dllexport) int32_t PerfFix_UpdateRuntimeConfig(const PerfFixExternalConfig* cfg) {
    return UpdatePerfFixRuntimeConfig(cfg);
}

__declspec(dllexport) void PerfFix_Shutdown() {
    (void)ShutdownPerfFix();
}

// Extended shutdown export used by the managed loader.  The legacy void export
// remains for standalone callers and older hosts; the return value lets a host
// refuse to unload this DLL when a worker could not be joined safely.
__declspec(dllexport) int32_t PerfFix_ShutdownEx() {
    return ShutdownPerfFix();
}

} // extern "C"
#endif

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    switch (fdwReason) {
        case DLL_PROCESS_ATTACH:
            g_self_module = hinstDLL;
            DisableThreadLibraryCalls(hinstDLL);
#ifndef INFALSUS_PROXY_NONE
            // Proxy builds (hid.dll / winhttp.dll) auto-start on load.
            // Standalone core builds (InFalsusPerfPatch.dll) wait for explicit
            // PerfFix_Initialize / PerfFix_InitializeEx from the host (e.g. BepInEx).
            if (ShouldStartInitThread()) {
                StartPerfFixInitThread();
            }
#endif
            break;
        case DLL_PROCESS_DETACH:
            if (lpvReserved == nullptr) {
                ShutdownPerfFix();
            } else {
                // Process is terminating: immediately sever any managed log callback
                // so no stray thread can invoke into a tearing-down CoreCLR.
                ClearPerfFixLogCallback();
            }
            break;
        default:
            break;
    }
    return TRUE;
}
