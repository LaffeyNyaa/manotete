# Entry point: cmake -P scripts/Build.cmake -- [options]
#
# Usage: cmake -P scripts/Build.cmake -- [--msvc|--clang|--gcc|--android]
# [--debug|--release|--minsizerel] [--inference] [--no-tests]
#
# With no arguments the default is clang + debug. The default native build
# excludes the inference module and models. ``--inference`` builds the inference
# DLL and downloads missing models from HuggingFace into ``assets/models``, then
# syncs them to ``dist/models`` after the build. ``--no-tests`` disables the C
# test suite. ``--android`` cannot be combined with ``--inference``. Must be run
# from the repository root; ``VCPKG_ROOT`` must be set. On Windows, launch from
# a Developer Command Prompt with the selected toolchain and ``ninja`` on PATH
# (clang/gcc use the Ninja generator, MSVC uses the Visual Studio generator).

cmake_minimum_required(VERSION 3.21)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_LIST_DIR}/build")

include(Options)
include(Android)
include(Environment)
include(Models)
include(Native)

mano_options_parse()

mano_environment_require_repository_root("${CMAKE_SOURCE_DIR}")

# The main build calls host-built embed tools, so both flows build them first.
mano_environment_host_tools("${CMAKE_SOURCE_DIR}" mano_embed_locales_exe
                            mano_embed_licenses_exe)

if(MANO_OPTIONS_INFERENCE)
    mano_models_ensure("${CMAKE_SOURCE_DIR}")
endif()

if(MANO_OPTIONS_ANDROID)
    mano_android_flow("${CMAKE_SOURCE_DIR}" "${MANO_OPTIONS_CONFIGURATION}"
                      "${mano_embed_locales_exe}" "${mano_embed_licenses_exe}")
else()
    mano_native_flow(
        "${CMAKE_SOURCE_DIR}"
        "${MANO_OPTIONS_TOOLCHAIN}"
        "${MANO_OPTIONS_CONFIGURATION}"
        "${MANO_OPTIONS_INFERENCE}"
        "${MANO_OPTIONS_RUN_TESTS}"
        "${mano_embed_locales_exe}"
        "${mano_embed_licenses_exe}")
endif()
