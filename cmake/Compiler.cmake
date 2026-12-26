include(CheckIPOSupported)

check_ipo_supported(
    RESULT MANOTETE_IPO_SUPPORTED
    OUTPUT MANOTETE_IPO_MESSAGE
    LANGUAGES CXX)

if(NOT MANOTETE_IPO_SUPPORTED)
    # LTO is a build requirement, not a luxury: an optimized artifact configured
    # without IPO silently ships unoptimized cross-module code, so only a
    # Debug-only single-config build may continue. Multi-config generators
    # (Visual Studio) do not know the config at configure time and keep the
    # warning, relying on the per-config property below to enable or skip LTO.
    if(CMAKE_BUILD_TYPE STREQUAL "Release" OR CMAKE_BUILD_TYPE STREQUAL
                                              "MinSizeRel")
        message(
            FATAL_ERROR
                "Interprocedural optimization is unavailable: ${MANOTETE_IPO_MESSAGE}"
        )
    endif()
    message(
        WARNING
            "Interprocedural optimization is unavailable: ${MANOTETE_IPO_MESSAGE}"
    )
endif()

# The shipped game targets link without RTTI: nothing in engine, game or the app
# entries uses dynamic_cast or typeid, so the type-information tables only add
# dead weight to every binary. The test runner keeps RTTI (a harness may inspect
# types), and the inference library keeps it because its C-ABI surface can grow
# a typed probe without rebuilding against this list.
set(MANOTETE_NO_RTTI_TARGETS manotete_engine manotete_game manotete main)

set(MANOTETE_CRT_DEPRECATED_SOURCES
    "${PROJECT_SOURCE_DIR}/engine/src/ui/font_set.cpp"
    "${PROJECT_SOURCE_DIR}/engine/src/platform/env.cpp"
    "${PROJECT_SOURCE_DIR}/inference/src/gpu/cache.cpp"
    "${PROJECT_SOURCE_DIR}/inference/src/model/gguf_load.cpp")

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

        # clang-cl accepts both MSVC-style options and its own warning flags;
        # the /W4 set leaves shadowing to C4456-C4458, so the extra -W flags
        # only restore parity for the diagnostics MSVC has no equivalent of.
        if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
            target_compile_options(${target} PRIVATE -Wshadow -Wundef
                                                     -Wpointer-arith)
        endif()
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(
            ${target} PRIVATE -Wall -Wextra -Wpedantic -Wshadow -Wundef
                              -Wpointer-arith)

        # Clang's IPO emits LLVM bitcode that only lld reads: Debian's clang
        # still calls BFD by default, which fails at link time with "file format
        # not recognized" on the LTO static libraries. GNU ld reads GCC LTO
        # through its own plugin, and the NDK always links with lld, so the flag
        # stays limited to non-Android UNIX clang.
        if(CMAKE_CXX_COMPILER_ID MATCHES "Clang"
           AND UNIX
           AND NOT CMAKE_SYSTEM_NAME STREQUAL "Android")
            target_link_options(${target} PRIVATE -fuse-ld=lld)
        endif()
    endif()

    # Runtime hardening. Unlike the warning sets these are correctness
    # properties of the shipped binary, so every target built through this
    # function gets them: a stack smash, a writable GOT or a fixed code base is
    # a defect whatever configuration produced it.
    get_target_property(manotete_target_type ${target} TYPE)

    if(MSVC)
        # /GS lays a stack cookie in front of every frame holding an array, so a
        # linear overflow trips before the return address is used. /guard:cf
        # records the valid indirect-call targets; the parsers here dispatch
        # through the backend_ops tables and C-ABI callbacks, so the bitmap has
        # real work to do.
        target_compile_options(${target} PRIVATE /GS /guard:cf)

        # /guard:cf must be repeated at link time or the metadata the compiler
        # just emitted is never written; /DYNAMICBASE randomises the image base
        # and /NXCOMPAT marks the image DEP-capable, both link switches.
        target_link_options(${target} PRIVATE /DYNAMICBASE /NXCOMPAT /guard:cf)

        # /HIGHENTROPYVA needs a 64-bit image and is rejected by a 32-bit link,
        # so it follows the pointer width the configure step saw.
        if(CMAKE_SIZEOF_VOID_P EQUAL 8)
            target_link_options(${target} PRIVATE /HIGHENTROPYVA)
        endif()
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        # -fstack-protector-strong covers every frame with an array or an
        # address-taken local: exactly the packet and cache-file parsers.
        target_compile_options(${target} PRIVATE -fstack-protector-strong)

        # _FORTIFY_SOURCE swaps the memcpy/strcpy family for checked builtins
        # and only works with optimisation on, so Debug never defines it.
        target_compile_options(
            ${target}
            PRIVATE $<$<CONFIG:Release,MinSizeRel>:-D_FORTIFY_SOURCE=2>)

        # -fPIE / -pie / -z relro are ELF switches: MinGW is GNU but links a PE
        # image whose linker rejects them, so the group stays non-Android UNIX.
        if(UNIX AND NOT CMAKE_SYSTEM_NAME STREQUAL "Android")
            if(manotete_target_type STREQUAL "EXECUTABLE")
                target_compile_options(${target} PRIVATE -fPIE)
                target_link_options(${target} PRIVATE -pie)
            elseif(manotete_target_type STREQUAL "SHARED_LIBRARY")
                # A DSO cannot be -fPIE; it needs position-independent code.
                set_target_properties(${target}
                                      PROPERTIES POSITION_INDEPENDENT_CODE ON)
            endif()
            # Full RELRO: -z relro makes the relocation tables read-only once
            # the loader finishes with them, and -z now resolves every PLT slot
            # up front so the GOT is frozen too, turning a GOT overwrite from a
            # hijack into a crash.
            if(manotete_target_type STREQUAL "EXECUTABLE"
               OR manotete_target_type STREQUAL "SHARED_LIBRARY")
                target_link_options(${target} PRIVATE -Wl,-z,relro -Wl,-z,now)
            endif()
        endif()
    endif()

    if(${target} IN_LIST MANOTETE_NO_RTTI_TARGETS)
        if(MSVC)
            target_compile_options(${target} PRIVATE /GR-)
        else()
            target_compile_options(${target} PRIVATE -fno-rtti)
        endif()
    endif()

    # LTO lands only on the Release and MinSizeRel configurations: a Debug
    # rebuild pays the whole-program link cost for no benefit. The tests target
    # opts out across the board in its own CMakeLists, and a config-specific
    # property would override that generic opt-out, so it stays out of this
    # block entirely.
    if(MANOTETE_IPO_SUPPORTED AND NOT target STREQUAL "manotete_tests")
        set_target_properties(
            ${target} PROPERTIES INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE
                                 INTERPROCEDURAL_OPTIMIZATION_MINSIZEREL TRUE)

        if(MSVC)
            target_link_options(${target} PRIVATE
                                $<$<CONFIG:Release,MinSizeRel>:/INCREMENTAL:NO>)
        endif()
    endif()
endfunction()
