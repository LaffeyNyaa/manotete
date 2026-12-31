# Option parsing and toolchain tables for the build driver.

# vcpkg triplets and Android package settings.
set(MANO_TRIPLET_WINDOWS "x64-windows-static-md")
set(MANO_TRIPLET_LINUX "x64-linux-static")
set(MANO_TRIPLET_ANDROID "arm64-android")
set(MANO_ANDROID_PLATFORM "android-21")
set(MANO_ANDROID_ABI "arm64-v8a")
set(MANO_ANDROID_PACKAGE_NAME "com.laffeynyaa.manotete")
set(MANO_KEYSTORE_ALIAS "manotete")

# One table row per compiler: name, single-config flag, generator, generator
# extras such as an architecture, compiler cache arguments. Row variable names
# are lowercase so the compiler option lookup composes with the selected
# compiler name as-is.
set(MANO_TOOLCHAIN_clang "clang" "ON" "Ninja" "" "-DCMAKE_C_COMPILER=clang")
set(MANO_TOOLCHAIN_gcc "gcc" "ON" "Ninja" "" "-DCMAKE_C_COMPILER=gcc")
set(MANO_TOOLCHAIN_msvc "msvc" "ON" "Visual Studio 18 2026" "x64" "")

# Fields of the selected toolchain row, filled by mano_options_parse so any
# later scope can read them without re-deriving the row name.
set(MANO_OPTIONS_TOOLCHAIN_NAME "clang")
set(MANO_OPTIONS_TOOLCHAIN_MULTI_CONFIG "ON")
set(MANO_OPTIONS_TOOLCHAIN_GENERATOR "Ninja")
set(MANO_OPTIONS_TOOLCHAIN_COMPILERS "-DCMAKE_C_COMPILER=clang")

function(mano_options_error)
    message(FATAL_ERROR ${ARGV})
endfunction()

function(mano_options_parse)
    set(compiler "clang")
    set(configuration "Debug")
    set(android OFF)
    set(inference OFF)
    set(run_tests ON)
    set(argn ${CMAKE_ARGC})
    math(EXPR last "${argn} - 1")

    # In script mode the arguments after the script path arrive starting at
    # CMAKE_ARGV3; a bare "--" separator is skipped.
    set(i 3)

    while(i LESS argn)
        set(arg "${CMAKE_ARGV${i}}")
        math(EXPR i "${i} + 1")

        if(arg STREQUAL "--")
            continue()
        elseif(arg STREQUAL "--msvc")
            set(compiler "msvc")
        elseif(arg STREQUAL "--clang")
            set(compiler "clang")
        elseif(arg STREQUAL "--gcc")
            set(compiler "gcc")
        elseif(arg STREQUAL "--debug")
            set(configuration "Debug")
        elseif(arg STREQUAL "--release")
            set(configuration "Release")
        elseif(arg STREQUAL "--minsizerel")
            set(configuration "MinSizeRel")
        elseif(arg STREQUAL "--android")
            set(android ON)
        elseif(arg STREQUAL "--inference")
            set(inference ON)
        elseif(arg STREQUAL "--no-tests")
            set(run_tests OFF)
        else()
            mano_options_error(
                "error: unrecognized argument: ${arg}\n       Usage: cmake -P scripts/Build.cmake -- [--msvc|--clang|--gcc|--android] [--debug|--release|--minsizerel] [--inference] [--no-tests]"
            )
        endif()
    endwhile()

    if(android AND NOT compiler STREQUAL "clang")
        mano_options_error("error: --android ignores compiler options.")
    endif()

    if(android AND inference)
        mano_options_error("error: --android does not support --inference.")
    endif()

    set(row "${MANO_TOOLCHAIN_${compiler}}")
    list(GET row 0 name)
    list(GET row 1 multi_config)
    list(GET row 2 generator)
    list(GET row 3 extras)
    list(GET row 4 compilers)

    set(MANO_OPTIONS_TOOLCHAIN
        "${compiler}"
        PARENT_SCOPE)

    set(MANO_OPTIONS_TOOLCHAIN_NAME
        "${name}"
        PARENT_SCOPE)

    set(MANO_OPTIONS_TOOLCHAIN_MULTI_CONFIG
        "${multi_config}"
        PARENT_SCOPE)

    set(MANO_OPTIONS_TOOLCHAIN_GENERATOR
        "${generator}"
        PARENT_SCOPE)

    set(MANO_OPTIONS_TOOLCHAIN_EXTRAS
        "${extras}"
        PARENT_SCOPE)

    set(MANO_OPTIONS_TOOLCHAIN_COMPILERS
        "${compilers}"
        PARENT_SCOPE)

    set(MANO_OPTIONS_CONFIGURATION
        "${configuration}"
        PARENT_SCOPE)

    set(MANO_OPTIONS_ANDROID
        "${android}"
        PARENT_SCOPE)

    set(MANO_OPTIONS_INFERENCE
        "${inference}"
        PARENT_SCOPE)

    set(MANO_OPTIONS_RUN_TESTS
        "${run_tests}"
        PARENT_SCOPE)
endfunction()

# Return one field of the selected toolchain row, as filled by
# mano_options_parse: 1 name, 2 multi_config, 3 generator, 4 generator extras, 5
# compilers. A macro so the result lands in the caller's scope; the index is
# compared through a local because macro arguments substitute textually, which
# breaks a bare variable reference inside if().
macro(mano_options_toolchain_field out index)
    set(_mano_field_index "${index}")

    if(_mano_field_index STREQUAL "1")
        set(${out} "${MANO_OPTIONS_TOOLCHAIN_NAME}")
    elseif(_mano_field_index STREQUAL "2")
        set(${out} "${MANO_OPTIONS_TOOLCHAIN_MULTI_CONFIG}")
    elseif(_mano_field_index STREQUAL "3")
        set(${out} "${MANO_OPTIONS_TOOLCHAIN_GENERATOR}")
    elseif(_mano_field_index STREQUAL "4")
        set(${out} "${MANO_OPTIONS_TOOLCHAIN_EXTRAS}")
    else()
        set(${out} "${MANO_OPTIONS_TOOLCHAIN_COMPILERS}")
    endif()

    unset(_mano_field_index)
endmacro()
