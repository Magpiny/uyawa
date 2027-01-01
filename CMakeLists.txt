# /////////////////////////////////////////////////////////////////////////////
# Name:        CMakeLists.txt
# Purpose:     Root CMake 4.2+ build definition for Uyawa (Stage 0.1.1+)
# Author:      Wanjare <wanjare@magpiny.dev>
# Created:     2026-12-21
# Copyright:   (c) 2026 Magpiny. All rights reserved.
# Licence:     Apache-2.0
# /////////////////////////////////////////////////////////////////////////////

cmake_minimum_required(VERSION 4.2)

project(uyawa
    VERSION     1.0.5
    DESCRIPTION "Uyawa — High-speed, low-memory C++23 GPU/CPU code editor"
    LANGUAGES   C CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

option(UYAWA_BUILD_GUI   "Build Uyawa wxWidgets 3.4 desktop executable" ON)
option(UYAWA_BUILD_TESTS "Build Uyawa Catch2 unit tests"                ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")
include(compiler_warnings)
include(release_hardening)
include(sanitizers)
include(simd_dispatch)
include(dependencies)

# -----------------------------------------------------------------------------
# Target: uyawa_platform (OS paths, CPUID/HWCAP probe, atomic FS, IPC)
# -----------------------------------------------------------------------------
add_library(uyawa_platform STATIC
    src/platform/cli_args.cpp
    src/platform/cpu_features.cpp
    src/platform/fs_atomic.cpp
    src/platform/paths.cpp
    src/platform/process_spawner.cpp
)
target_compile_features(uyawa_platform PUBLIC cxx_std_23)
target_include_directories(uyawa_platform
    PUBLIC  ${CMAKE_SOURCE_DIR}/include
    PRIVATE ${CMAKE_SOURCE_DIR}/src
)
uyawa_set_strict_warnings(uyawa_platform)
uyawa_apply_sanitizers(uyawa_platform)

if(WIN32)
    target_link_libraries(uyawa_platform PRIVATE ole32 shell32)
endif()

# -----------------------------------------------------------------------------
# Target: uyawa_core (Headless SumTree, Slabs, TextBuffer — ZERO UI deps)
# -----------------------------------------------------------------------------
add_library(uyawa_core STATIC
    src/core/autosave.cpp
    src/core/command_bus.cpp
    src/core/display_map.cpp
    src/core/fuzzy_matcher.cpp
    src/core/piece_summary.cpp
    src/core/selection.cpp
    src/core/slab_allocator.cpp
    src/core/text_buffer.cpp
    src/core/transaction.cpp
    src/core/wal_recovery.cpp
)
target_compile_features(uyawa_core PUBLIC cxx_std_23)
target_include_directories(uyawa_core
    PUBLIC  ${CMAKE_SOURCE_DIR}/include
    PRIVATE ${CMAKE_SOURCE_DIR}/src
)
target_link_libraries(uyawa_core PUBLIC uyawa_platform)
uyawa_set_strict_warnings(uyawa_core)
uyawa_apply_sanitizers(uyawa_core)

# -----------------------------------------------------------------------------
# Target: uyawa_theme (MDL v2.0 + Tulivu perceptual tokens & ThemeRegistry)
# -----------------------------------------------------------------------------
add_library(uyawa_theme STATIC
    src/theme/theme_registry.cpp
)
target_compile_features(uyawa_theme PUBLIC cxx_std_23)
target_include_directories(uyawa_theme
    PUBLIC  ${CMAKE_SOURCE_DIR}/include
    PRIVATE ${CMAKE_SOURCE_DIR}/src
)
uyawa_set_strict_warnings(uyawa_theme)
uyawa_apply_sanitizers(uyawa_theme)

# -----------------------------------------------------------------------------
# Target: uyawa_render (FreeType, HarfBuzz, R8 Master Atlas, SIMD CPU Backend)
# -----------------------------------------------------------------------------
uyawa_setup_text_libs()

add_library(uyawa_render STATIC
    src/render/d3d11_backend.cpp
    src/render/font_manager.cpp
    src/render/glyph_atlas.cpp
    src/render/gpu_probe.cpp
    src/render/line_shaper_cache.cpp
    src/render/opengl33_backend.cpp
    src/render/simd/blit_avx2.cpp
    src/render/simd/blit_neon.cpp
    src/render/simd/blit_scalar.cpp
    src/render/simd/blit_sse2.cpp
    src/render/simd_cpu_backend.cpp
)
target_compile_features(uyawa_render PUBLIC cxx_std_23)
target_include_directories(uyawa_render
    PUBLIC  ${CMAKE_SOURCE_DIR}/include
    PRIVATE ${CMAKE_SOURCE_DIR}/src
)
target_link_libraries(uyawa_render
    PUBLIC  uyawa_core uyawa_theme
    PRIVATE uyawa::freetype uyawa::harfbuzz
)
if(WIN32)
    target_link_libraries(uyawa_render PRIVATE d3d11 dxgi d3dcompiler)
else()
    find_package(OpenGL REQUIRED)
    if(TARGET OpenGL::OpenGL)
        target_link_libraries(uyawa_render PRIVATE OpenGL::OpenGL)
    else()
        target_link_libraries(uyawa_render PRIVATE OpenGL::GL)
    endif()
endif()
uyawa_mark_avx2_source(src/render/simd/blit_avx2.cpp)
uyawa_set_strict_warnings(uyawa_render)
uyawa_apply_sanitizers(uyawa_render)

# -----------------------------------------------------------------------------
# Target: uyawa_syntax (Tree-sitter RAII, GrammarLoader, std::jthread Worker)
# -----------------------------------------------------------------------------
uyawa_setup_tree_sitter()

add_library(uyawa_syntax STATIC
    src/syntax/grammar_loader.cpp
    src/syntax/query_highlighter.cpp
    src/syntax/syntax_worker.cpp
)
target_compile_features(uyawa_syntax PUBLIC cxx_std_23)
target_include_directories(uyawa_syntax
    PUBLIC  ${CMAKE_SOURCE_DIR}/include
    PRIVATE ${CMAKE_SOURCE_DIR}/src
)
target_link_libraries(uyawa_syntax
    PUBLIC  uyawa_core uyawa_theme uyawa::tree_sitter
)
if(UNIX)
    target_link_libraries(uyawa_syntax PRIVATE dl)
endif()
uyawa_set_strict_warnings(uyawa_syntax)
uyawa_apply_sanitizers(uyawa_syntax)

# -----------------------------------------------------------------------------
# Target: uyawa_lsp (Native C++23 Microsoft LSP 3.17 Client & DiagnosticsStore)
# -----------------------------------------------------------------------------
add_library(uyawa_lsp STATIC
    src/lsp/json_rpc_transport.cpp
    src/lsp/lsp_client.cpp
    src/lsp/lsp_session_manager.cpp
)
target_compile_features(uyawa_lsp PUBLIC cxx_std_23)
target_include_directories(uyawa_lsp
    PUBLIC  ${CMAKE_SOURCE_DIR}/include
    PRIVATE ${CMAKE_SOURCE_DIR}/src
)
target_link_libraries(uyawa_lsp PUBLIC uyawa_core uyawa_platform)
uyawa_set_strict_warnings(uyawa_lsp)
uyawa_apply_sanitizers(uyawa_lsp)

# -----------------------------------------------------------------------------
# Target: uyawa_services (KeymapEngine, Workspace Indexer, Search, Git, Settings)
# -----------------------------------------------------------------------------
add_library(uyawa_services STATIC
    src/services/git_gutter_service.cpp
    src/services/gitignore_filter.cpp
    src/services/i18n_service.cpp
    src/services/keymap_engine.cpp
    src/services/markdown_parser.cpp
    src/services/search_engine.cpp
    src/services/session_service.cpp
    src/services/settings_service.cpp
    src/services/task_runner.cpp
    src/services/workspace_indexer.cpp
)
target_compile_features(uyawa_services PUBLIC cxx_std_23)
target_include_directories(uyawa_services
    PUBLIC  ${CMAKE_SOURCE_DIR}/include
    PRIVATE ${CMAKE_SOURCE_DIR}/src
)
target_link_libraries(uyawa_services PUBLIC uyawa_core uyawa_lsp uyawa_theme uyawa_render)
uyawa_set_strict_warnings(uyawa_services)
uyawa_apply_sanitizers(uyawa_services)

# -----------------------------------------------------------------------------
# Target: uyawa_terminal (Stage 1.1 POSIX PTY / Win32 ConPTY & VT100/ANSI Screen)
# -----------------------------------------------------------------------------
add_library(uyawa_terminal STATIC
    src/terminal/pty_session.cpp
    src/terminal/vt_buffer.cpp
)
target_compile_features(uyawa_terminal PUBLIC cxx_std_23)
target_include_directories(uyawa_terminal
    PUBLIC  ${CMAKE_SOURCE_DIR}/include
    PRIVATE ${CMAKE_SOURCE_DIR}/src
)
target_link_libraries(uyawa_terminal PUBLIC uyawa_theme)
if(UNIX AND NOT APPLE)
    target_link_libraries(uyawa_terminal PRIVATE util)
endif()
uyawa_set_strict_warnings(uyawa_terminal)
uyawa_apply_sanitizers(uyawa_terminal)

# -----------------------------------------------------------------------------
# Target: uyawa_plugin (Stage 1.3 Capability-enforced C-ABI & Extension Host)
# -----------------------------------------------------------------------------
add_library(uyawa_plugin STATIC
    src/plugin/plugin_host.cpp
)
target_compile_features(uyawa_plugin PUBLIC cxx_std_23)
target_include_directories(uyawa_plugin
    PUBLIC  ${CMAKE_SOURCE_DIR}/include
    PRIVATE ${CMAKE_SOURCE_DIR}/src
)
target_link_libraries(uyawa_plugin PUBLIC uyawa_lsp)
if(UNIX)
    target_link_libraries(uyawa_plugin PRIVATE dl)
endif()
uyawa_set_strict_warnings(uyawa_plugin)
uyawa_apply_sanitizers(uyawa_plugin)

# -----------------------------------------------------------------------------
# Target: uyawa_ui & uyawa (wxWidgets 3.4 + wxAUI Dynamic Workspace Shell)
# -----------------------------------------------------------------------------
if(UYAWA_BUILD_GUI)
    uyawa_setup_wxwidgets()

    add_library(uyawa_ui STATIC
        src/ui/about_dialog.cpp
        src/ui/breadcrumbs_bar.cpp
        src/ui/collapsible_sidebar.cpp
        src/ui/debug_panel.cpp
        src/ui/editor_canvas.cpp
        src/ui/extensions_dialog.cpp
        src/ui/find_replace_bar.cpp
        src/ui/font_catalog.cpp
        src/ui/icon_library.cpp
        src/ui/image_canvas.cpp
        src/ui/ime_bridge.cpp
        src/ui/main_frame.cpp
        src/ui/markdown_preview_canvas.cpp
        src/ui/mdl_aui_dock_art.cpp
        src/ui/mdl_aui_tab_art.cpp
        src/ui/mdl_dialogs.cpp
        src/ui/language_servers_dialog.cpp
        src/ui/settings_dialog.cpp
        src/ui/split_diff_canvas.cpp
        src/ui/status_bar.cpp
        src/ui/tagbar_panel.cpp
        src/ui/terminal_panel.cpp
        src/ui/welcome_canvas.cpp
        src/ui/workspace_search_panel.cpp
    )
    target_compile_features(uyawa_ui PUBLIC cxx_std_23)
    target_include_directories(uyawa_ui
        PUBLIC  ${CMAKE_SOURCE_DIR}/include
        PRIVATE ${CMAKE_SOURCE_DIR}/src
    )
    target_link_libraries(uyawa_ui
        PUBLIC  uyawa_render uyawa_syntax uyawa_lsp uyawa_services uyawa_terminal uyawa_plugin uyawa_core uyawa_theme ${UYAWA_WX_LIBS}
    )
    if(WIN32)
        target_link_libraries(uyawa_ui PRIVATE imm32 dwmapi advapi32)
    else()
        target_link_libraries(uyawa_ui PRIVATE OpenGL::OpenGL dl)
        find_package(PkgConfig QUIET)
        if(PkgConfig_FOUND)
            pkg_check_modules(GTK3 QUIET gtk+-3.0)
            if(GTK3_FOUND)
                target_include_directories(uyawa_ui SYSTEM PRIVATE ${GTK3_INCLUDE_DIRS})
                target_link_libraries(uyawa_ui PRIVATE ${GTK3_LIBRARIES})
                target_compile_definitions(uyawa_ui PRIVATE UYAWA_HAS_GTK3_HEADERS=1)
            endif()
        endif()
    endif()
    uyawa_set_strict_warnings(uyawa_ui)
    uyawa_apply_sanitizers(uyawa_ui)

    add_executable(uyawa WIN32
        src/main.cpp
        $<$<BOOL:${WIN32}>:packaging/windows/uyawa.rc>
        $<$<BOOL:${MSVC}>:packaging/windows/uyawa.manifest>
    )
    target_compile_features(uyawa PRIVATE cxx_std_23)
    target_link_libraries(uyawa PRIVATE uyawa_ui)
    uyawa_set_strict_warnings(uyawa)
    uyawa_apply_sanitizers(uyawa)
    uyawa_apply_release_hardening(uyawa)
    uyawa_apply_release_hardening(uyawa_ui)
    uyawa_apply_release_hardening(uyawa_core)
    uyawa_apply_release_hardening(uyawa_render)
    uyawa_apply_release_hardening(uyawa_syntax)
    uyawa_apply_release_hardening(uyawa_services)
    uyawa_apply_release_hardening(uyawa_lsp)
    uyawa_apply_release_hardening(uyawa_terminal)
    uyawa_apply_release_hardening(uyawa_plugin)
    uyawa_apply_release_hardening(uyawa_platform)
    uyawa_apply_release_hardening(uyawa_theme)

    include(GNUInstallDirs)
    install(TARGETS uyawa RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    if(WIN32)
        install(DIRECTORY assets/icons DESTINATION ${CMAKE_INSTALL_BINDIR}/assets)
        install(DIRECTORY assets/fonts DESTINATION ${CMAKE_INSTALL_BINDIR}/assets)
        install(DIRECTORY assets/queries DESTINATION ${CMAKE_INSTALL_BINDIR}/assets)
        install(DIRECTORY po DESTINATION ${CMAKE_INSTALL_BINDIR})
        install(FILES LICENSE DESTINATION .)
    elseif(UNIX AND NOT APPLE)
        install(FILES packaging/linux/dev.magpiny.uyawa.desktop
                DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications)
        install(FILES packaging/linux/dev.magpiny.uyawa.metainfo.xml
                DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/metainfo)
        install(DIRECTORY assets/icons/hicolor
                DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons)
        install(DIRECTORY assets/icons/pl-icons
                DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/uyawa/icons)
        install(DIRECTORY assets/fonts
                DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/uyawa)
        install(DIRECTORY assets/queries
                DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/uyawa)
        install(DIRECTORY po
                DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/uyawa)
    endif()
endif()

add_subdirectory(plugins)

# -----------------------------------------------------------------------------
# CPack Cross-Platform Packaging (Windows NSIS .exe + WiX .msi + ZIP, Linux .deb)
# -----------------------------------------------------------------------------
set(CPACK_PACKAGE_NAME "Uyawa")
set(CPACK_PACKAGE_VENDOR "Magpiny")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY ${PROJECT_DESCRIPTION})
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/Magpiny/uyawa")
set(CPACK_PACKAGE_CONTACT "Wanjare <wanjare@magpiny.dev>")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "Uyawa")
configure_file("${CMAKE_CURRENT_SOURCE_DIR}/LICENSE" "${CMAKE_CURRENT_BINARY_DIR}/LICENSE.txt" COPYONLY)
set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_BINARY_DIR}/LICENSE.txt")

if(WIN32)
    set(CPACK_GENERATOR "ZIP;NSIS;WIX")
    set(CPACK_PACKAGE_EXECUTABLES "uyawa" "Uyawa")

    set(CPACK_NSIS_DISPLAY_NAME "Uyawa Code Editor")
    set(CPACK_NSIS_COMPRESSOR "/SOLID lzma")
    set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
    set(CPACK_NSIS_MODIFY_PATH ON)
    set(CPACK_NSIS_INSTALLED_ICON_NAME "bin\\\\uyawa.exe")
    set(CPACK_NSIS_CREATE_ICONS_EXTRA
        "CreateShortCut '$DESKTOP\\\\Uyawa.lnk' '$INSTDIR\\\\bin\\\\uyawa.exe'"
    )
    set(CPACK_NSIS_DELETE_ICONS_EXTRA
        "Delete '$DESKTOP\\\\Uyawa.lnk'"
    )

    set(CPACK_WIX_VERSION 4)
    set(CPACK_WIX_UPGRADE_GUID "8A7F42D1-6E3B-4C91-9B12-55C3E8D14A90")
    set(CPACK_WIX_PRODUCT_GUID "D1B2C3E4-19A0-4821-B7D1-901F2E3D4C5A")

    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/packaging/windows/uyawa.ico")
        set(CPACK_NSIS_MUI_ICON "${CMAKE_CURRENT_SOURCE_DIR}/packaging/windows/uyawa.ico")
        set(CPACK_NSIS_MUI_UNIICON "${CMAKE_CURRENT_SOURCE_DIR}/packaging/windows/uyawa.ico")
        set(CPACK_WIX_PRODUCT_ICON "${CMAKE_CURRENT_SOURCE_DIR}/packaging/windows/uyawa.ico")
    endif()
else()
    set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Wanjare <wanjare@magpiny.dev>")
    set(CPACK_DEBIAN_PACKAGE_SECTION "editors")
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
endif()
include(CPack)

# -----------------------------------------------------------------------------
# Unit Tests (Stage 0.4.0)
# -----------------------------------------------------------------------------
if(UYAWA_BUILD_TESTS)
    enable_testing()
    uyawa_setup_catch2()

    add_library(uyawa_sample_plugin SHARED
        tests/unit/sample_plugin.c
    )
    target_include_directories(uyawa_sample_plugin PRIVATE ${CMAKE_SOURCE_DIR}/include)

    add_executable(uyawa_unit_tests
        tests/unit/test_bundled_plugins.cpp
        tests/unit/test_cpu_features.cpp
        tests/unit/test_i18n_catalogs.cpp
        tests/unit/test_platform_paths.cpp
        tests/unit/test_stage014_transactions_autosave.cpp
        tests/unit/test_stage02_render_pipeline.cpp
        tests/unit/test_stage03_gpu_probe_and_backends.cpp
        tests/unit/test_stage05_keymap_and_multicursor.cpp
        tests/unit/test_stage06_syntax_and_folding.cpp
        tests/unit/test_stage07_workspace_search_wal.cpp
        tests/unit/test_stage08_lsp_client.cpp
        tests/unit/test_stage09_git_settings_plugin.cpp
        tests/unit/test_stage100_cli_and_release_gate.cpp
        tests/unit/test_stage11_terminal.cpp
        tests/unit/test_stage12_tasks_and_markdown.cpp
        tests/unit/test_stage13_plugin_host.cpp
        tests/unit/test_stage17_git_diff_and_folding.cpp
        tests/unit/test_stage18_lsp_session_manager.cpp
        tests/unit/test_stage19_session_and_stress_gate.cpp
        tests/unit/test_sum_tree.cpp
        tests/unit/test_text_buffer_io.cpp
        tests/unit/test_tulivu_theme.cpp
    )
    target_compile_features(uyawa_unit_tests PRIVATE cxx_std_23)
    target_compile_definitions(uyawa_unit_tests PRIVATE
        UYAWA_SAMPLE_PLUGIN_PATH="$<TARGET_FILE:uyawa_sample_plugin>"
        UYAWA_BUNDLED_PLUGINS_DIR="${CMAKE_BINARY_DIR}/plugins"
        UYAWA_PO_DIR="${CMAKE_SOURCE_DIR}/po"
    )
    add_dependencies(uyawa_unit_tests
        uyawa_sample_plugin
        uyawa_plugin_wakatime
        uyawa_plugin_word_stats
        uyawa_plugin_todo_scanner
        uyawa_plugin_uuid_timestamp
        uyawa_plugin_git_quick_summary
    )
    target_link_libraries(uyawa_unit_tests PRIVATE
        uyawa_render
        uyawa_syntax
        uyawa_lsp
        uyawa_services
        uyawa_terminal
        uyawa_plugin
        uyawa_core
        uyawa_platform
        uyawa_theme
        Catch2::Catch2WithMain
    )
    uyawa_set_strict_warnings(uyawa_unit_tests)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        # Catch2 TEST_CASE macros expand __COUNTER__, flagged under -Wpedantic on Clang 22+.
        target_compile_options(uyawa_unit_tests PRIVATE -Wno-unknown-warning-option -Wno-c2y-extensions)
    endif()
    uyawa_apply_sanitizers(uyawa_unit_tests)

    include(CTest)
    add_test(NAME uyawa_unit_tests COMMAND uyawa_unit_tests)
endif()
