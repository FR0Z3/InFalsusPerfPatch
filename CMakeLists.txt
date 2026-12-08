cmake_minimum_required(VERSION 3.18)
project(InFalsusPerfPatch LANGUAGES C CXX ASM)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(cmake/gen_winhttp_proxy.cmake)
set(WINHTTP_GEN_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/winhttp_exports.txt"
)
generate_winhttp_proxy_files(
    "${CMAKE_CURRENT_SOURCE_DIR}/src/winhttp_exports.txt"
    "${WINHTTP_GEN_DIR}"
)

add_library(winhttp SHARED
    src/winhttp_proxy.cpp
    "${GENERATED_WINHTTP_ASM}"
    "${GENERATED_WINHTTP_DEF}"
    src/config.cpp
    src/il2cpp_reflect.cpp
    src/perf_fix_hooks.cpp
    third_party/minhook/src/buffer.c
    third_party/minhook/src/hook.c
    third_party/minhook/src/trampoline.c
    third_party/minhook/src/hde/hde64.c
)

target_include_directories(winhttp PRIVATE
    src
    "${WINHTTP_GEN_DIR}"
    third_party/minhook/include
)

set_target_properties(winhttp PROPERTIES
    PREFIX ""
    OUTPUT_NAME "winhttp"
    SUFFIX ".dll"
)

target_compile_definitions(winhttp PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    UNICODE
    _UNICODE
)

if(MINGW)
    target_compile_options(winhttp PRIVATE
        $<$<COMPILE_LANGUAGE:C,CXX>:-O2 -Wall -Wextra -Wno-unused-parameter -Wno-cast-function-type>
    )
    target_link_options(winhttp PRIVATE
        -s
        -static
        -static-libgcc
        -static-libstdc++
        -Wl,--enable-stdcall-fixup
    )
endif()

target_link_libraries(winhttp PRIVATE kernel32)
