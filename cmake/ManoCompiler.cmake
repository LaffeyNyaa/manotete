include(CheckIPOSupported)

check_ipo_supported(
    RESULT MANO_IPO_SUPPORTED
    OUTPUT MANO_IPO_MESSAGE
    LANGUAGES CXX)

if(NOT MANO_IPO_SUPPORTED)
    message(
        WARNING
            "Interprocedural optimization is unavailable: ${MANO_IPO_MESSAGE}")
endif()

set(MANO_CRT_DEPRECATED_SOURCES
    "${PROJECT_SOURCE_DIR}/engine/src/online/dashscope.cpp"
    "${PROJECT_SOURCE_DIR}/engine/src/ui/font.cpp"
    "${PROJECT_SOURCE_DIR}/engine/src/ui/font_set.cpp"
    "${PROJECT_SOURCE_DIR}/inference/src/gpu/cache.cpp"
    "${PROJECT_SOURCE_DIR}/inference/src/tts/code2wav.cpp"
    "${PROJECT_SOURCE_DIR}/inference/src/tts/synthesizer_decode.cpp"
    "${PROJECT_SOURCE_DIR}/tests/src/test_online_voice.cpp")

if(MSVC)
    set_source_files_properties(
        ${MANO_CRT_DEPRECATED_SOURCES} PROPERTIES COMPILE_DEFINITIONS
                                                  _CRT_SECURE_NO_WARNINGS)
endif()

function(mano_configure_target target)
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

    if(MANO_IPO_SUPPORTED)
        set_target_properties(${target} PROPERTIES INTERPROCEDURAL_OPTIMIZATION
                                                   TRUE)
    endif()
endfunction()
