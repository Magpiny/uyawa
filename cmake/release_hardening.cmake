# /////////////////////////////////////////////////////////////////////////////
# Name:        cmake/release_hardening.cmake
# Purpose:     Production security hardening & binary-size optimization
#              for GCC (g++), Clang (clang++), and MSVC (x64 & ARM64)
# Author:      Wanjare <wanjare@magpiny.dev>
# Created:     2026-12-22
# Copyright:   (c) 2026 Magpiny. All rights reserved.
# Licence:     Apache-2.0
# /////////////////////////////////////////////////////////////////////////////

include_guard(GLOBAL)
include(CheckIPOSupported)

option(UYAWA_ENABLE_HARDENING "Enable production security & size hardening in Release builds" ON)
option(UYAWA_ENABLE_LTO "Enable Link-Time Optimization (IPO/LTO) in Release builds" ON)

set(_UYAWA_IPO_AVAILABLE FALSE)
if(UYAWA_ENABLE_LTO)
    check_ipo_supported(RESULT _UYAWA_IPO_AVAILABLE OUTPUT _UYAWA_IPO_ERR LANGUAGES C CXX)
endif()

function(uyawa_apply_release_hardening target_name)
    if(NOT UYAWA_ENABLE_HARDENING)
        return()
    endif()

    if(_UYAWA_IPO_AVAILABLE)
        set_property(TARGET ${target_name} PROPERTY INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
    endif()

    if(MSVC)
        target_compile_options(${target_name} PRIVATE
            $<$<CONFIG:Release>:/O2 /Oi /Gy /Gw /GS /sdl /guard:cf>
        )
        target_link_options(${target_name} PRIVATE
            $<$<CONFIG:Release>:/OPT:REF /OPT:ICF /DYNAMICBASE /NXCOMPAT /HIGHENTROPYVA /GUARD:CF>
        )
    else()
        # Shared GCC / Clang Release hardening + dead-code section stripping
        set(_uyawa_has_fortify FALSE)
        if(CMAKE_CXX_FLAGS MATCHES "_FORTIFY_SOURCE" OR "$ENV{CXXFLAGS}" MATCHES "_FORTIFY_SOURCE")
            set(_uyawa_has_fortify TRUE)
        endif()
        if(NOT _uyawa_has_fortify)
            target_compile_options(${target_name} PRIVATE
                $<$<CONFIG:Release>:-U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=2>
            )
        endif()
        target_compile_options(${target_name} PRIVATE
            $<$<CONFIG:Release>:-fstack-protector-strong -ffunction-sections -fdata-sections -fvisibility=hidden>
            $<$<AND:$<CONFIG:Release>,$<COMPILE_LANGUAGE:CXX>>:-fvisibility-inlines-hidden>
        )
        if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64)$" AND NOT APPLE)
            target_compile_options(${target_name} PRIVATE
                $<$<CONFIG:Release>:-fstack-clash-protection -fcf-protection=full>
            )
        elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|arm64)$" AND NOT APPLE)
            target_compile_options(${target_name} PRIVATE
                $<$<CONFIG:Release>:-fstack-clash-protection>
            )
        endif()

        if(UNIX AND NOT APPLE)
            target_link_options(${target_name} PRIVATE
                $<$<CONFIG:Release>:-Wl,--gc-sections -Wl,--as-needed -Wl,-z,relro -Wl,-z,now -Wl,-z,noexecstack>
            )
        endif()
    endif()
endfunction()
