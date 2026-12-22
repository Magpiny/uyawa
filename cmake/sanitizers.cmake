# /////////////////////////////////////////////////////////////////////////////
# Name:        cmake/sanitizers.cmake
# Purpose:     Per-target ASan, UBSan, and TSan instrumentation helpers
# Author:      Wanjare <wanjare@magpiny.dev>
# Created:     2026-12-21
# Copyright:   (c) 2026 Magpiny. All rights reserved.
# Licence:     Apache-2.0
# /////////////////////////////////////////////////////////////////////////////

option(UYAWA_ENABLE_ASAN  "Enable AddressSanitizer"           OFF)
option(UYAWA_ENABLE_UBSAN "Enable UndefinedBehaviorSanitizer" OFF)
option(UYAWA_ENABLE_TSAN  "Enable ThreadSanitizer"            OFF)

function(uyawa_apply_sanitizers target_name)
    if(MSVC)
        if(UYAWA_ENABLE_ASAN)
            target_compile_options(${target_name} PRIVATE /fsanitize=address)
        endif()
        return()
    endif()

    set(san_list "")
    if(UYAWA_ENABLE_ASAN)
        list(APPEND san_list "address")
    endif()
    if(UYAWA_ENABLE_UBSAN)
        list(APPEND san_list "undefined")
    endif()
    if(UYAWA_ENABLE_TSAN)
        list(APPEND san_list "thread")
    endif()

    if(san_list)
        string(JOIN "," san_flags ${san_list})
        target_compile_options(${target_name} PRIVATE
            -fsanitize=${san_flags}
            -fno-omit-frame-pointer
        )
        target_link_options(${target_name} PRIVATE
            -fsanitize=${san_flags}
        )
    endif()
endfunction()
