cmake_minimum_required(VERSION 3.18)
project(InFalsusPerfPatch LANGUAGES C CXX ASM)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Proxy DLL mode:
#   hid     (default) - Conflict-free proxy for UnityPlayer.dll's HID.DLL import (compatible with BepInEx winhttp.dll & version.dll mods)
#   winhttp           - Legacy winhttp.dll proxy
#   none              - Standalone core DLL (InFalsusPerfPatch.dll) exporting PerfFix_Initialize / PerfFix_Shutdown
set(INFALSUS_PROXY_DLL "hid" CACHE STRING "Proxy DLL name (hid, winhttp, none)")
set_property(CACHE INFALSUS_PROXY_DLL PROPERTY STRINGS hid winhttp none)

if(NOT INFALSUS_PROXY_DLL STREQUAL "hid" AND
   NOT INFALSUS_PROXY_DLL STREQUAL "winhttp" AND
   NOT INFALSUS_PROXY_DLL STREQUAL "none")
    message(FATAL_ERROR "Unsupported INFALSUS_PROXY_DLL='${INFALSUS_PROXY_DLL}'. Expected: hid, winhttp, or none.")
endif()

set(CORE_SOURCES
    src/dll_proxy.cpp
    src/config.cpp
    src/il2cpp_reflect.cpp
    src/perf_fix_hooks.cpp
    third_party/minhook/src/buffer.c
    third_party/minhook/src/hook.c
    third_party/minhook/src/trampoline.c
    third_party/minhook/src/hde/hde64.c
)

if(INFALSUS_PROXY_DLL STREQUAL "none")
    set(TARGET_NAME "InFalsusPerfPatch")
    add_library(${TARGET_NAME} SHARED ${CORE_SOURCES})
    target_compile_definitions(${TARGET_NAME} PRIVATE INFALSUS_PROXY_NONE=1)
else()
    include(cmake/gen_dll_proxy.cmake)
    set(PROXY_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated/${INFALSUS_PROXY_DLL}")
    set(PROXY_EXPORT_LIST "${CMAKE_CURRENT_SOURCE_DIR}/src/${INFALSUS_PROXY_DLL}_exports.txt")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PROXY_EXPORT_LIST}")
    generate_dll_proxy_files(
        "${INFALSUS_PROXY_DLL}"
        "${PROXY_EXPORT_LIST}"
        "${PROXY_GEN_DIR}"
    )

    set(TARGET_NAME "${INFALSUS_PROXY_DLL}")
    add_library(${TARGET_NAME} SHARED
        ${CORE_SOURCES}
        "${GENERATED_PROXY_ASM}"
        "${GENERATED_PROXY_DEF}"
    )
    target_include_directories(${TARGET_NAME} PRIVATE "${PROXY_GEN_DIR}")
endif()

target_include_directories(${TARGET_NAME} PRIVATE
    src
    third_party/minhook/include
)

set_target_properties(${TARGET_NAME} PROPERTIES
    PREFIX ""
    OUTPUT_NAME "${TARGET_NAME}"
    SUFFIX ".dll"
)

target_compile_definitions(${TARGET_NAME} PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
)

if(MINGW)
    target_compile_options(${TARGET_NAME} PRIVATE
        $<$<COMPILE_LANGUAGE:C,CXX>:-O2 -Wall -Wextra -Wno-unused-parameter -Wno-cast-function-type>
    )
    target_link_options(${TARGET_NAME} PRIVATE
        -s
        -static
        -static-libgcc
        -static-libstdc++
        -Wl,--enable-stdcall-fixup
    )
endif()

target_link_libraries(${TARGET_NAME} PRIVATE kernel32)
