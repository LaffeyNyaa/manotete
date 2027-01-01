include(CheckIPOSupported)

check_ipo_supported(
    RESULT MANO_IPO_SUPPORTED
    OUTPUT MANO_IPO_MESSAGE
    LANGUAGES C)

# LTO is a build requirement for optimized artifacts; only a Debug-only
# single-config build may continue without it. Multi-config generators do not
# know the configuration yet and rely on the per-config property below.
if(NOT MANO_IPO_SUPPORTED)
    if(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL
                                              "MinSizeRel")
        message(
            FATAL_ERROR
                "Interprocedural optimization is unavailable: ${MANO_IPO_MESSAGE}"
        )
    endif()
    message(
        WARNING
            "Interprocedural optimization is unavailable: ${MANO_IPO_MESSAGE}")
endif()

function(mano_configure_target target)
    set_target_properties(
        ${target}
        PROPERTIES C_STANDARD 17
                   C_STANDARD_REQUIRED ON
                   C_EXTENSIONS OFF)

    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8 /permissive- /MP)
        # The codebase intentionally writes to the CRT's FILE* and strn* family;
        # silencing the deprecation warnings is a project-wide decision.
        target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)

        if(CMAKE_C_COMPILER_ID STREQUAL "MSVC")
            # MSVC keeps C11 atomics behind this switch; without it C17 defines
            # __STDC_NO_ATOMICS__ and <stdatomic.h> fails to compile.
            target_compile_options(${target} PRIVATE /experimental:c11atomics)
        endif()
        if(CMAKE_C_COMPILER_ID MATCHES "Clang")
            target_compile_options(${target} PRIVATE -Wshadow -Wundef
                                                     -Wpointer-arith)
        endif()
    elseif(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(
            ${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wundef
                              -Wpointer-arith)

        # Clang IPO emits LLVM bitcode that only lld reads; keep the flag to
        # non-Android UNIX clang, the NDK always links with lld already.
        if(CMAKE_C_COMPILER_ID MATCHES "Clang"
           AND UNIX
           AND NOT CMAKE_SYSTEM_NAME STREQUAL "Android")
            target_link_options(${target} PRIVATE -fuse-ld=lld)
        endif()
    endif()

    # Hardening applies to every target regardless of configuration.
    get_target_property(mano_target_type ${target} TYPE)

    if(MSVC)
        target_compile_options(${target} PRIVATE /GS /guard:cf)
        target_link_options(${target} PRIVATE /DYNAMICBASE /NXCOMPAT /guard:cf)

        if(CMAKE_SIZEOF_VOID_P EQUAL 8)
            target_link_options(${target} PRIVATE /HIGHENTROPYVA)
        endif()
    elseif(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(${target} PRIVATE -fstack-protector-strong)

        # _FORTIFY_SOURCE needs optimization on, so Debug never defines it.
        target_compile_options(
            ${target}
            PRIVATE $<$<CONFIG:Release,MinSizeRel>:-D_FORTIFY_SOURCE=2>)

        # ELF hardening switches; MinGW links PE images and rejects them.
        if(UNIX AND NOT CMAKE_SYSTEM_NAME STREQUAL "Android")
            if(mano_target_type STREQUAL "EXECUTABLE")
                target_compile_options(${target} PRIVATE -fPIE)
                target_link_options(${target} PRIVATE -pie)
            elseif(mano_target_type STREQUAL "SHARED_LIBRARY")
                set_target_properties(${target}
                                      PROPERTIES POSITION_INDEPENDENT_CODE ON)
            endif()
            if(mano_target_type STREQUAL "EXECUTABLE"
               OR mano_target_type STREQUAL "SHARED_LIBRARY")
                target_link_options(${target} PRIVATE -Wl,-z,relro -Wl,-z,now)
            endif()
        endif()
    endif()

    # LTO only for Release and MinSizeRel. The test target opts out in its own
    # CMakeLists, so it stays out of this block.
    if(MANO_IPO_SUPPORTED AND NOT target STREQUAL "mano_tests")
        set_target_properties(
            ${target} PROPERTIES INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE
                                 INTERPROCEDURAL_OPTIMIZATION_MINSIZEREL TRUE)

        if(MSVC)
            target_link_options(${target} PRIVATE
                                $<$<CONFIG:Release,MinSizeRel>:/INCREMENTAL:NO>)
        endif()
    endif()
endfunction()
