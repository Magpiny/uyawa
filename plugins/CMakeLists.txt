# /////////////////////////////////////////////////////////////////////////////
# Name:        plugins/CMakeLists.txt
# Purpose:     Build target for Uyawa's 5 bundled reference native C-ABI plugins
# Author:      Wanjare <wanjare@magpiny.dev>
# Created:     2026-12-22
# Copyright:   (c) 2026 Magpiny. All rights reserved.
# Licence:     Apache-2.0
# /////////////////////////////////////////////////////////////////////////////

function(uyawa_add_native_plugin name source_file)
    add_library(uyawa_plugin_${name} SHARED ${source_file})
    target_include_directories(uyawa_plugin_${name} PRIVATE ${CMAKE_SOURCE_DIR}/include)
    set_target_properties(uyawa_plugin_${name} PROPERTIES
        C_STANDARD 17
        C_STANDARD_REQUIRED ON
        C_VISIBILITY_PRESET hidden
        LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins/${name}"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/plugins/${name}"
    )
    foreach(cfg DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
        set_target_properties(uyawa_plugin_${name} PROPERTIES
            LIBRARY_OUTPUT_DIRECTORY_${cfg} "${CMAKE_BINARY_DIR}/plugins/${name}"
            RUNTIME_OUTPUT_DIRECTORY_${cfg} "${CMAKE_BINARY_DIR}/plugins/${name}"
        )
    endforeach()
    if(MSVC)
        target_compile_definitions(uyawa_plugin_${name} PRIVATE _CRT_SECURE_NO_WARNINGS)
        target_compile_options(uyawa_plugin_${name} PRIVATE /W4 /WX)
    else()
        target_compile_options(uyawa_plugin_${name} PRIVATE -Wall -Wextra -Wpedantic -Werror)
    endif()
    add_custom_command(TARGET uyawa_plugin_${name} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/${name}/plugin.json"
            "$<TARGET_FILE_DIR:uyawa_plugin_${name}>/plugin.json"
    )
    if(WIN32)
        install(TARGETS uyawa_plugin_${name} RUNTIME DESTINATION bin/plugins/${name})
        install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/${name}/plugin.json"
                DESTINATION bin/plugins/${name})
    elseif(UNIX AND NOT APPLE)
        install(TARGETS uyawa_plugin_${name}
                LIBRARY DESTINATION share/uyawa/plugins/${name})
        install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/${name}/plugin.json"
                DESTINATION share/uyawa/plugins/${name})
    endif()
endfunction()

uyawa_add_native_plugin(wakatime wakatime/wakatime_plugin.c)
uyawa_add_native_plugin(word_stats word_stats/word_stats_plugin.c)
uyawa_add_native_plugin(todo_scanner todo_scanner/todo_scanner_plugin.c)
uyawa_add_native_plugin(uuid_timestamp uuid_timestamp/uuid_timestamp_plugin.c)
uyawa_add_native_plugin(git_quick_summary git_quick_summary/git_quick_summary_plugin.c)
