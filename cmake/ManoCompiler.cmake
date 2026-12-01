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

function(mano_engine_configure_target target)
    set_target_properties(
        ${target}
        PROPERTIES CXX_STANDARD 20
                   CXX_STANDARD_REQUIRED ON
                   CXX_EXTENSIONS OFF)

    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8 /Zc:__cplusplus /MP)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(
            ${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wundef
                              -Wpointer-arith)
    endif()

    if(WIN32)
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()

    if(MANO_IPO_SUPPORTED)
        set_target_properties(${target} PROPERTIES INTERPROCEDURAL_OPTIMIZATION
                                                   TRUE)
    endif()
endfunction()
