# /////////////////////////////////////////////////////////////////////////////
# Name:        cmake/compiler_warnings.cmake
# Purpose:     Per-target strict C++23 compiler warnings (MCG §11.2)
# Author:      Wanjare <wanjare@magpiny.dev>
# Created:     2026-12-21
# Copyright:   (c) 2026 Magpiny. All rights reserved.
# Licence:     Apache-2.0
# /////////////////////////////////////////////////////////////////////////////

function(uyawa_set_strict_warnings target_name)
    if(WIN32)
        target_compile_definitions(${target_name} PRIVATE
            NOMINMAX
            _CRT_SECURE_NO_WARNINGS
        )
    endif()
    if(MSVC)
        target_compile_options(${target_name} PRIVATE
            /W4
            /WX
            /permissive-
            /utf-8
            /Zc:__cplusplus
        )
    else()
        target_compile_options(${target_name} PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Werror
            -Wshadow
            -Wnon-virtual-dtor
            -Wconversion
            -Wsign-conversion
            -Wnull-dereference
            -Wformat=2
        )
    endif()
endfunction()
