# /////////////////////////////////////////////////////////////////////////////
# Name:        cmake/simd_dispatch.cmake
# Purpose:     Per-TU SIMD flag assignment preserving legacy x86-64 portability
# Author:      Wanjare <wanjare@magpiny.dev>
# Created:     2026-12-21
# Copyright:   (c) 2026 Magpiny. All rights reserved.
# Licence:     Apache-2.0
# /////////////////////////////////////////////////////////////////////////////

# Compiles a single translation unit with AVX2/FMA while keeping the rest of the
# binary safe on legacy SSE2-only x86_64 CPUs (zero global -march=native SIGILL).
function(uyawa_mark_avx2_source source_file)
    if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64)$")
        if(MSVC)
            set_source_files_properties(${source_file} PROPERTIES COMPILE_OPTIONS "/arch:AVX2")
        else()
            set_source_files_properties(${source_file} PROPERTIES COMPILE_OPTIONS "-mavx2;-mfma")
        endif()
    endif()
endfunction()
