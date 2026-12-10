# Generates <PROXY_NAME>_proxy.def, <PROXY_NAME>_thunks.S, and proxy_exports.inc
# from a single source-of-truth export list (EXPORT_LIST_FILE).

function(generate_dll_proxy_files PROXY_NAME EXPORT_LIST_FILE OUT_DIR)
    file(MAKE_DIRECTORY "${OUT_DIR}")
    file(STRINGS "${EXPORT_LIST_FILE}" _raw_lines)

    set(_exports "")
    foreach(_line IN LISTS _raw_lines)
        string(STRIP "${_line}" _name)
        if(_name STREQUAL "" OR _name MATCHES "^#")
            continue()
        endif()
        list(APPEND _exports "${_name}")
    endforeach()

    list(LENGTH _exports _count)
    if(_count EQUAL 0)
        message(FATAL_ERROR "No exports found in ${EXPORT_LIST_FILE}")
    endif()

    set(_def_content "LIBRARY ${PROXY_NAME}\nEXPORTS\n")
    set(_inc_content "// Auto-generated from ${EXPORT_LIST_FILE} — do not edit manually.\n")
    string(APPEND _inc_content "constexpr wchar_t kProxyDllNameW[] = L\"${PROXY_NAME}.dll\";\n")
    string(APPEND _inc_content "constexpr char kProxyModeLabel[] = \"${PROXY_NAME}.dll proxy\";\n")
    string(APPEND _inc_content "constexpr size_t kProxyExportCount = ${_count};\n")
    string(APPEND _inc_content "constexpr const char* kProxyExportNames[kProxyExportCount] = {\n")

    set(_asm_content [=[    .text
    .extern g_proxy_procs
    .extern ResolveRealProxyProc

    .align 16
proxy_lazy_resolve:
    /* Entry RSP % 16 == 8. Allocate 0x98 bytes -> RSP % 16 == 0.
     * Layout:
     *   0x00..0x1F : Win64 shadow space
     *   0x20..0x3F : rcx, rdx, r8, r9
     *   0x50..0x8F : xmm0, xmm1, xmm2, xmm3 (16-byte aligned)
     */
    subq    $0x98, %rsp
    movq    %rcx, 0x20(%rsp)
    movq    %rdx, 0x28(%rsp)
    movq    %r8,  0x30(%rsp)
    movq    %r9,  0x38(%rsp)
    movaps  %xmm0, 0x50(%rsp)
    movaps  %xmm1, 0x60(%rsp)
    movaps  %xmm2, 0x70(%rsp)
    movaps  %xmm3, 0x80(%rsp)

    movl    %r10d, %ecx
    call    ResolveRealProxyProc

    movaps  0x50(%rsp), %xmm0
    movaps  0x60(%rsp), %xmm1
    movaps  0x70(%rsp), %xmm2
    movaps  0x80(%rsp), %xmm3
    movq    0x20(%rsp), %rcx
    movq    0x28(%rsp), %rdx
    movq    0x30(%rsp), %r8
    movq    0x38(%rsp), %r9
    addq    $0x98, %rsp

    testq   %rax, %rax
    jz      .Lmissing_export
    jmp     *%rax

.Lmissing_export:
    xorl    %eax, %eax
    ret

.macro PROXY_THUNK name, idx
    .globl Proxy_\name
    .align 16
Proxy_\name:
    movq    g_proxy_procs + (\idx * 8)(%rip), %rax
    testq   %rax, %rax
    jz      1f
    jmp     *%rax
1:
    movl    $\idx, %r10d
    jmp     proxy_lazy_resolve
.endm

]=])

    set(_idx 0)
    foreach(_name IN LISTS _exports)
        string(APPEND _def_content "    ${_name}=Proxy_${_name}\n")
        string(APPEND _inc_content "    \"${_name}\",\n")
        string(APPEND _asm_content "PROXY_THUNK ${_name}, ${_idx}\n")
        math(EXPR _idx "${_idx} + 1")
    endforeach()

    string(APPEND _inc_content "};\n")

    set(_def_file "${OUT_DIR}/${PROXY_NAME}_proxy.def")
    set(_asm_file "${OUT_DIR}/${PROXY_NAME}_thunks.S")
    set(_inc_file "${OUT_DIR}/proxy_exports.inc")

    file(WRITE "${_def_file}" "${_def_content}")
    file(WRITE "${_asm_file}" "${_asm_content}")
    file(WRITE "${_inc_file}" "${_inc_content}")

    set(GENERATED_PROXY_DEF "${_def_file}" PARENT_SCOPE)
    set(GENERATED_PROXY_ASM "${_asm_file}" PARENT_SCOPE)
    set(GENERATED_PROXY_INC "${_inc_file}" PARENT_SCOPE)
endfunction()
