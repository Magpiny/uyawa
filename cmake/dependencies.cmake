# /////////////////////////////////////////////////////////////////////////////
# Name:        cmake/dependencies.cmake
# Purpose:     System package discovery & tag-pinned FetchContent dependencies
# Author:      Wanjare <wanjare@magpiny.dev>
# Created:     2026-12-21
# Copyright:   (c) 2026 Magpiny. All rights reserved.
# Licence:     Apache-2.0
# /////////////////////////////////////////////////////////////////////////////

include(FetchContent)

function(uyawa_setup_catch2)
    find_package(Catch2 3 QUIET)
    if(NOT Catch2_FOUND)
        message(STATUS "Catch2 v3 not found locally; fetching pinned tag v3.8.1")
        FetchContent_Declare(
            Catch2
            GIT_REPOSITORY https://github.com/catchorg/Catch2.git
            GIT_TAG        v3.8.1
            GIT_SHALLOW    TRUE
            SOURCE_DIR     ${CMAKE_SOURCE_DIR}/libs/catch2
        )
        FetchContent_MakeAvailable(Catch2)
    endif()
endfunction()

function(uyawa_setup_text_libs)
    if(TARGET uyawa::freetype AND TARGET uyawa::harfbuzz)
        return()
    endif()

    find_package(PkgConfig QUIET)

    # --- FreeType ---
    find_package(Freetype QUIET)
    if(Freetype_FOUND)
        add_library(uyawa::freetype ALIAS Freetype::Freetype)
    elseif(PkgConfig_FOUND)
        pkg_check_modules(FREETYPE QUIET IMPORTED_TARGET freetype2)
        if(FREETYPE_FOUND)
            add_library(uyawa::freetype ALIAS PkgConfig::FREETYPE)
        endif()
    endif()

    if(NOT TARGET uyawa::freetype)
        message(STATUS "FreeType not found locally; fetching pinned tag VER-2-13-3")
        set(FT_DISABLE_ZLIB ON CACHE BOOL "" FORCE)
        set(FT_DISABLE_BZIP2 ON CACHE BOOL "" FORCE)
        set(FT_DISABLE_PNG ON CACHE BOOL "" FORCE)
        set(FT_DISABLE_HARFBUZZ ON CACHE BOOL "" FORCE)
        set(FT_DISABLE_BROTLI ON CACHE BOOL "" FORCE)
        FetchContent_Declare(
            freetype
            GIT_REPOSITORY https://github.com/freetype/freetype.git
            GIT_TAG        VER-2-13-3
            GIT_SHALLOW    TRUE
            SOURCE_DIR     ${CMAKE_SOURCE_DIR}/libs/freetype
        )
        FetchContent_MakeAvailable(freetype)
        add_library(uyawa::freetype ALIAS freetype)
    endif()

    # --- HarfBuzz ---
    find_package(harfbuzz QUIET)
    if(harfbuzz_FOUND AND TARGET harfbuzz::harfbuzz)
        add_library(uyawa::harfbuzz ALIAS harfbuzz::harfbuzz)
    elseif(PkgConfig_FOUND)
        pkg_check_modules(HARFBUZZ QUIET IMPORTED_TARGET harfbuzz)
        if(HARFBUZZ_FOUND)
            add_library(uyawa::harfbuzz ALIAS PkgConfig::HARFBUZZ)
        endif()
    endif()

    if(NOT TARGET uyawa::harfbuzz)
        message(STATUS "HarfBuzz not found locally; fetching pinned tag 10.2.0")
        set(HB_HAVE_FREETYPE ON CACHE BOOL "" FORCE)
        set(HB_BUILD_TESTS OFF CACHE BOOL "" FORCE)
        set(HB_BUILD_SUBSET OFF CACHE BOOL "" FORCE)
        FetchContent_Declare(
            harfbuzz
            GIT_REPOSITORY https://github.com/harfbuzz/harfbuzz.git
            GIT_TAG        10.2.0
            GIT_SHALLOW    TRUE
            SOURCE_DIR     ${CMAKE_SOURCE_DIR}/libs/harfbuzz
            SYSTEM
        )
        FetchContent_MakeAvailable(harfbuzz)
        add_library(uyawa::harfbuzz ALIAS harfbuzz)
    endif()
endfunction()

function(uyawa_setup_wxwidgets)
    find_package(wxWidgets 3.4 COMPONENTS core base aui gl webview QUIET)
    if(wxWidgets_FOUND)
        message(STATUS "Found system wxWidgets ${wxWidgets_VERSION_STRING}")
        include(${wxWidgets_USE_FILE})
        set(UYAWA_WX_LIBS ${wxWidgets_LIBRARIES} PARENT_SCOPE)
        set(UYAWA_WX_FOUND TRUE PARENT_SCOPE)
        return()
    endif()

    message(STATUS "wxWidgets 3.4 not found locally; fetching pinned tag v3.4.0")
    set(wxBUILD_SHARED OFF CACHE BOOL "" FORCE)
    set(wxBUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(wxBUILD_SAMPLES OFF CACHE BOOL "" FORCE)
    set(wxUSE_AUI ON CACHE BOOL "" FORCE)
    set(wxUSE_OPENGL ON CACHE BOOL "" FORCE)
    FetchContent_Declare(
        wxWidgets
        GIT_REPOSITORY https://github.com/wxWidgets/wxWidgets.git
        GIT_TAG        v3.4.0
        GIT_SHALLOW    TRUE
        SOURCE_DIR     ${CMAKE_SOURCE_DIR}/libs/wxwidgets
        SYSTEM
    )
    FetchContent_MakeAvailable(wxWidgets)
    set(UYAWA_WX_LIBS wx::core wx::base wx::aui wx::gl wx::webview PARENT_SCOPE)
    set(UYAWA_WX_FOUND TRUE PARENT_SCOPE)
endfunction()

function(uyawa_setup_tree_sitter)
    if(TARGET uyawa::tree_sitter)
        return()
    endif()

    find_package(PkgConfig QUIET)
    if(PkgConfig_FOUND)
        pkg_check_modules(TREE_SITTER QUIET IMPORTED_TARGET tree-sitter)
        if(TREE_SITTER_FOUND)
            message(STATUS "Found system tree-sitter ${TREE_SITTER_VERSION}")
            add_library(uyawa::tree_sitter ALIAS PkgConfig::TREE_SITTER)
            return()
        endif()
    endif()

    message(STATUS "tree-sitter not found locally; fetching pinned tag v0.25.3")
    FetchContent_Populate(
        tree_sitter
        QUIET
        GIT_REPOSITORY https://github.com/tree-sitter/tree-sitter.git
        GIT_TAG        v0.25.3
        GIT_SHALLOW    TRUE
        SOURCE_DIR     ${CMAKE_SOURCE_DIR}/libs/tree-sitter
    )

    add_library(uyawa_tree_sitter_c STATIC
        ${tree_sitter_SOURCE_DIR}/lib/src/lib.c
    )
    target_include_directories(uyawa_tree_sitter_c
        PUBLIC  ${tree_sitter_SOURCE_DIR}/lib/include
        PRIVATE ${tree_sitter_SOURCE_DIR}/lib/src
    )
    add_library(uyawa::tree_sitter ALIAS uyawa_tree_sitter_c)
endfunction()
