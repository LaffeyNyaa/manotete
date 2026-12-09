include(CheckIPOSupported)

check_ipo_supported(
    RESULT MANOTETE_IPO_SUPPORTED
    OUTPUT MANOTETE_IPO_MESSAGE
    LANGUAGES CXX)

if(NOT MANOTETE_IPO_SUPPORTED)
    message(
        WARNING
            "Interprocedural optimization is unavailable: ${MANOTETE_IPO_MESSAGE}"
    )
endif()

set(MANOTETE_CRT_DEPRECATED_SOURCES
    "${PROJECT_SOURCE_DIR}/engine/src/online/dashscope.cpp"
    "${PROJECT_SOURCE_DIR}/engine/src/ui/font.cpp"
    "${PROJECT_SOURCE_DIR}/engine/src/ui/font_set.cpp"
    "${PROJECT_SOURCE_DIR}/inference/src/gpu/cache.cpp"
    "${PROJECT_SOURCE_DIR}/inference/src/model/gguf_load.cpp"
    "${PROJECT_SOURCE_DIR}/inference/src/tts/code2wav.cpp"
    "${PROJECT_SOURCE_DIR}/inference/src/tts/synthesizer_decode.cpp")

# Each call resolves its arguments in the calling directory, so a subdirectory
# names its own files relative to itself; a path written for the root directory
# silently misses them.
function(manotete_silence_crt_deprecation)
    if(NOT MSVC AND NOT (WIN32 AND CMAKE_CXX_COMPILER_ID MATCHES "Clang"))
        return()
    endif()

    set_source_files_properties(${ARGN} PROPERTIES COMPILE_DEFINITIONS
                                                   _CRT_SECURE_NO_WARNINGS)
endfunction()

manotete_silence_crt_deprecation(${MANOTETE_CRT_DEPRECATED_SOURCES})

function(manotete_configure_target target)
    set_target_properties(
        ${target}
        PROPERTIES CXX_STANDARD 20
                   CXX_STANDARD_REQUIRED ON
                   CXX_EXTENSIONS OFF)

    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8 /Zc:__cplusplus
                                                 /permissive- /MP)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(
            ${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wundef
                              -Wpointer-arith)
    endif()

    if(MANOTETE_IPO_SUPPORTED)
        set_target_properties(${target} PROPERTIES INTERPROCEDURAL_OPTIMIZATION
                                                   TRUE)

        if(MSVC)
            target_link_options(${target} PRIVATE /INCREMENTAL:NO)
        endif()
    endif()
endfunction()
