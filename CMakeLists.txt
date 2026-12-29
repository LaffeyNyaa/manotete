cmake_minimum_required(VERSION 3.24)

project(
    manotete
    VERSION 0.3.3
    LANGUAGES C)

add_compile_definitions(MANO_PROJECT_VERSION="${PROJECT_VERSION}")

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")

include(cmake/Compiler.cmake)
include(cmake/Dist.cmake)
include(cmake/Shaders.cmake)

option(MANO_BUILD_TESTS "Build the test suite" ON)

option(MANO_BUILD_INFERENCE "Build the local translation inference module" OFF)

if(ANDROID)
    set(MANO_BUILD_TESTS OFF)
    set(MANO_BUILD_INFERENCE OFF)
endif()

# Source sets are discovered rather than listed: the C rewrite lands one
# translation unit at a time, and a target appears exactly when its first source
# exists. The globs use CONFIGURE_DEPENDS so a new file re-runs configure.
function(mano_collect_sources target_name directory)
    file(GLOB_RECURSE sources CONFIGURE_DEPENDS "${directory}/*.c")

    set(${target_name}
        "${sources}"
        PARENT_SCOPE)
endfunction()

# Embed the localized text tables under assets/locales/ into a generated header
# of key constants and one compressed text arena shared by all languages.
set(MANO_LOCALES_DIR "${PROJECT_SOURCE_DIR}/assets/locales")

file(GLOB_RECURSE MANO_LOCALES_SOURCES CONFIGURE_DEPENDS
     "${MANO_LOCALES_DIR}/*.json")

set(MANO_LOCALES_HEADER "${MANO_ENGINE_GENERATED_DIR}/locales_embedded.h")

set(MANO_LOCALES_GENERATED_SOURCE
    "${MANO_ENGINE_GENERATED_DIR}/locales_embedded.c")

add_custom_command(
    OUTPUT "${MANO_LOCALES_HEADER}" "${MANO_LOCALES_GENERATED_SOURCE}"
    COMMAND
        "${CMAKE_COMMAND}" -P "${PROJECT_SOURCE_DIR}/cmake/EmbedLocales.cmake"
        "${MANO_LOCALES_HEADER}" "${MANO_LOCALES_GENERATED_SOURCE}"
        "mano_i18n_embedded" "en" ${MANO_LOCALES_SOURCES}
    DEPENDS ${MANO_LOCALES_SOURCES}
            "${PROJECT_SOURCE_DIR}/cmake/EmbedLocales.cmake"
            "${PROJECT_SOURCE_DIR}/scripts/embed/embed_locales.py"
    COMMENT "Embedding localized text"
    VERBATIM)

add_custom_target(mano_locales DEPENDS "${MANO_LOCALES_HEADER}"
                                       "${MANO_LOCALES_GENERATED_SOURCE}")

list(APPEND MANO_ENGINE_GENERATED_SOURCES "${MANO_LOCALES_GENERATED_SOURCE}")

# Embed the window icon under assets/icons/ into a generated header.
set(MANO_ICON_SOURCE "${PROJECT_SOURCE_DIR}/assets/icons/window_256.png")
set(MANO_ICON_HEADER "${MANO_ENGINE_GENERATED_DIR}/icon_embedded.h")

set(MANO_ICON_GENERATED_SOURCE "${MANO_ENGINE_GENERATED_DIR}/icon_embedded.c")

add_custom_command(
    OUTPUT "${MANO_ICON_HEADER}" "${MANO_ICON_GENERATED_SOURCE}"
    COMMAND
        "${CMAKE_COMMAND}" -P "${PROJECT_SOURCE_DIR}/cmake/EmbedBinary.cmake"
        "${MANO_ICON_HEADER}" "${MANO_ICON_GENERATED_SOURCE}" "mano_platform"
        "_png" "${MANO_ICON_SOURCE}"
    DEPENDS "${MANO_ICON_SOURCE}"
            "${PROJECT_SOURCE_DIR}/cmake/EmbedBinary.cmake"
    COMMENT "Embedding window icon"
    VERBATIM)

add_custom_target(mano_icon DEPENDS "${MANO_ICON_HEADER}"
                                    "${MANO_ICON_GENERATED_SOURCE}")

list(APPEND MANO_ENGINE_GENERATED_HEADERS "${MANO_ICON_HEADER}")

list(APPEND MANO_ENGINE_GENERATED_SOURCES "${MANO_ICON_GENERATED_SOURCE}")

# The About screen is the license notice every distribution relies on, so its
# texts -- the licenses and the source offer -- are compiled in instead of being
# read from a path that differs between desktop and Android.
set(MANO_LICENSE_HEADER
    "${CMAKE_BINARY_DIR}/generated/manotete/game/about/licenses_embedded.h")

set(MANO_LICENSE_GENERATED_SOURCE
    "${CMAKE_BINARY_DIR}/generated/manotete/game/about/licenses_embedded.c")

file(GLOB_RECURSE MANO_LICENSE_TEXTS CONFIGURE_DEPENDS
     "${PROJECT_SOURCE_DIR}/licenses/*.txt")

# Compliance scope: the binary embeds only the license texts of components that
# actually ship inside it, so build-time tools stay out (the shader toolchain
# and package manager that no player binary ever runs, and the test runner that
# never links into a shipped artifact), and each TLS layer is embedded only
# where its platform links it. Gradle is Android's build layer, and the mp3
# decoder stays out because its upstream dedicates the software to the public
# domain, so no notice has to travel with the binary.
set(MANO_LICENSE_SKIP dr_mp3.txt glslang.txt spirv-cross.txt spirv-headers.txt
                      vcpkg.txt)

if(ANDROID)
    list(APPEND MANO_LICENSE_SKIP openssl.txt)
else()
    list(APPEND MANO_LICENSE_SKIP mbedtls.txt gradle.txt)

    if(WIN32)
        list(APPEND MANO_LICENSE_SKIP openssl.txt)
    endif()
endif()

if(NOT MANO_BUILD_INFERENCE)
    list(APPEND MANO_LICENSE_SKIP hy-mt2.txt)
endif()

foreach(skip ${MANO_LICENSE_SKIP})
    list(FILTER MANO_LICENSE_TEXTS EXCLUDE REGEX "[\\\\/]${skip}$")
endforeach()

list(PREPEND MANO_LICENSE_TEXTS "${PROJECT_SOURCE_DIR}/LICENSE.txt")
list(APPEND MANO_LICENSE_TEXTS "${PROJECT_SOURCE_DIR}/SOURCE_OFFER.md")

add_custom_command(
    OUTPUT "${MANO_LICENSE_HEADER}" "${MANO_LICENSE_GENERATED_SOURCE}"
    COMMAND
        "${CMAKE_COMMAND}" -P "${PROJECT_SOURCE_DIR}/cmake/EmbedLicenses.cmake"
        "${MANO_LICENSE_HEADER}" "${MANO_LICENSE_GENERATED_SOURCE}"
        ${MANO_LICENSE_TEXTS}
    DEPENDS ${MANO_LICENSE_TEXTS}
            "${PROJECT_SOURCE_DIR}/cmake/EmbedLicenses.cmake"
            "${PROJECT_SOURCE_DIR}/scripts/embed/embed_licenses.py"
    COMMENT "Embedding About texts"
    VERBATIM)

add_custom_target(mano_licenses DEPENDS "${MANO_LICENSE_HEADER}"
                                        "${MANO_LICENSE_GENERATED_SOURCE}")

list(APPEND MANO_GAME_GENERATED_SOURCES "${MANO_LICENSE_GENERATED_SOURCE}")

# Embed the official Octicon used by the menu's repository link.
set(MANO_GITHUB_ICON_SOURCE "${PROJECT_SOURCE_DIR}/assets/icons/github.webp")

set(MANO_GITHUB_ICON_HEADER
    "${CMAKE_BINARY_DIR}/generated/manotete/game/ui/github_icon_embedded.h")

set(MANO_GITHUB_ICON_GENERATED_SOURCE
    "${CMAKE_BINARY_DIR}/generated/manotete/game/ui/github_icon_embedded.c")

add_custom_command(
    OUTPUT "${MANO_GITHUB_ICON_HEADER}" "${MANO_GITHUB_ICON_GENERATED_SOURCE}"
    COMMAND
        "${CMAKE_COMMAND}" -P "${PROJECT_SOURCE_DIR}/cmake/EmbedBinary.cmake"
        "${MANO_GITHUB_ICON_HEADER}" "${MANO_GITHUB_ICON_GENERATED_SOURCE}"
        "mano_ui" "_webp" "${MANO_GITHUB_ICON_SOURCE}"
    DEPENDS "${MANO_GITHUB_ICON_SOURCE}"
            "${PROJECT_SOURCE_DIR}/cmake/EmbedBinary.cmake"
    COMMENT "Embedding repository icon"
    VERBATIM)

add_custom_target(
    mano_github_icon DEPENDS "${MANO_GITHUB_ICON_HEADER}"
                             "${MANO_GITHUB_ICON_GENERATED_SOURCE}")

list(APPEND MANO_GAME_GENERATED_SOURCES "${MANO_GITHUB_ICON_GENERATED_SOURCE}")

# Third-party packages are only searched once a translation unit needs them; the
# C rewrite grows module by module, so an absent package must not break a build
# that has not reached its consumer yet.
find_package(SDL3 CONFIG QUIET)
find_package(ZLIB QUIET)
find_package(freetype CONFIG QUIET)
find_package(WebP CONFIG QUIET)
find_package(CURL CONFIG QUIET)
find_package(Vorbis CONFIG QUIET)
find_package(unofficial-enet CONFIG QUIET)
find_package(miniz CONFIG QUIET)

# speexdsp publishes no CMake package, only headers and the library itself.
find_path(MANO_SPEEXDSP_INCLUDE_DIR NAMES speex/speex_resampler.h)
find_library(MANO_SPEEXDSP_LIBRARY NAMES speexdsp)

# stb is an implementation-only dependency: its headers are included with angle
# brackets and none of its symbols leave a translation unit.
find_path(MANO_STB_INCLUDE_DIR NAMES stb_image.h)

mano_collect_sources(MANO_CORE_SOURCES "${PROJECT_SOURCE_DIR}/engine/src/core")

if(NOT MANO_CORE_SOURCES)
    message(FATAL_ERROR "engine/src/core holds no C source")
endif()

add_library(mano_core STATIC ${MANO_CORE_SOURCES})

target_include_directories(mano_core
                           PUBLIC ${PROJECT_SOURCE_DIR}/engine/include)

# The log sink reaches SDL for its mutex, file stream, directory glob and user
# data path, so core carries SDL3 as a dependency of its own.
if(SDL3_FOUND)
    target_link_libraries(mano_core PUBLIC SDL3::SDL3)
endif()

mano_configure_target(mano_core)

mano_collect_sources(MANO_ENGINE_SOURCES "${PROJECT_SOURCE_DIR}/engine/src")

list(REMOVE_ITEM MANO_ENGINE_SOURCES ${MANO_CORE_SOURCES})

if(MANO_ENGINE_SOURCES)
    add_library(mano_engine STATIC ${MANO_ENGINE_SOURCES}
                                   ${MANO_ENGINE_GENERATED_SOURCES})

    add_dependencies(mano_engine mano_engine_shaders mano_locales mano_icon)

    target_include_directories(
        mano_engine PUBLIC ${PROJECT_SOURCE_DIR}/engine/include
                           ${MANO_ENGINE_GENERATED_DIR})

    target_link_libraries(mano_engine PUBLIC mano_core)

    if(SDL3_FOUND)
        target_link_libraries(mano_engine PUBLIC SDL3::SDL3)
    endif()
    if(ZLIB_FOUND)
        target_link_libraries(mano_engine PRIVATE ZLIB::ZLIB)
    endif()
    if(TARGET unofficial::enet::enet)
        target_link_libraries(mano_engine PRIVATE unofficial::enet::enet)
    endif()
    if(TARGET Vorbis::vorbisfile)
        target_link_libraries(mano_engine PRIVATE Vorbis::vorbisfile
                                                  Vorbis::vorbisenc)
    endif()
    if(MANO_SPEEXDSP_LIBRARY)
        target_link_libraries(mano_engine PRIVATE ${MANO_SPEEXDSP_LIBRARY})

        target_include_directories(mano_engine
                                   PRIVATE ${MANO_SPEEXDSP_INCLUDE_DIR})
    endif()
    if(MANO_STB_INCLUDE_DIR)
        target_include_directories(mano_engine SYSTEM
                                   PRIVATE ${MANO_STB_INCLUDE_DIR})
    endif()
    # Vendored upstream headers stay verbatim, so they compile as system
    # includes.
    target_include_directories(mano_engine SYSTEM
                               PRIVATE ${PROJECT_SOURCE_DIR}/third_party)

    if(WebP_FOUND)
        target_link_libraries(mano_engine PRIVATE WebP::webp)
    endif()
    if(freetype_FOUND)
        target_link_libraries(mano_engine PRIVATE freetype)
    endif()
    if(CURL_FOUND)
        target_link_libraries(mano_engine PRIVATE CURL::libcurl)
    endif()
    if(TARGET miniz::miniz)
        target_link_libraries(mano_engine PRIVATE miniz::miniz)
    endif()
    if(WIN32 AND NOT ANDROID)
        # Media Foundation and the D3D11/DXGI platform layer of the engine.
        target_link_libraries(
            mano_engine
            PRIVATE ws2_32
                    d3d11
                    dxgi
                    mfplat
                    mfreadwrite
                    mfuuid
                    ole32)
    else()
        target_link_libraries(mano_engine PRIVATE m)
    endif()
    mano_configure_target(mano_engine)
endif()

mano_collect_sources(MANO_GAME_SOURCES "${PROJECT_SOURCE_DIR}/game/src")

if(MANO_GAME_SOURCES)
    add_library(mano_game STATIC ${MANO_GAME_SOURCES}
                                 ${MANO_GAME_GENERATED_SOURCES})

    add_dependencies(mano_game mano_locales mano_licenses mano_github_icon)

    target_include_directories(
        mano_game
        PUBLIC ${PROJECT_SOURCE_DIR}/game/include ${MANO_ENGINE_GENERATED_DIR}
               ${CMAKE_BINARY_DIR}/generated)

    target_link_libraries(mano_game PUBLIC mano_engine)

    if(SDL3_FOUND)
        target_link_libraries(mano_game PUBLIC SDL3::SDL3)
    endif()
    if(WebP_FOUND)
        target_link_libraries(mano_game PRIVATE WebP::webp)
    endif()
    if(freetype_FOUND)
        target_link_libraries(mano_game PRIVATE freetype)
    endif()
    if(CURL_FOUND)
        target_link_libraries(mano_game PRIVATE CURL::libcurl)
    endif()
    if(Vorbis_FOUND)
        target_link_libraries(mano_game PRIVATE Vorbis::vorbisfile
                                                Vorbis::vorbisenc)
    endif()
    if(TARGET unofficial::enet::enet)
        target_link_libraries(mano_game PRIVATE unofficial::enet::enet)
    endif()
    mano_configure_target(mano_game)
endif()

mano_collect_sources(MANO_DESKTOP_SOURCES
                     "${PROJECT_SOURCE_DIR}/apps/desktop/src")

if(MANO_DESKTOP_SOURCES AND TARGET mano_game)
    if(WIN32 AND NOT ANDROID)
        enable_language(RC)

        set(MANO_RC_ICON "${PROJECT_SOURCE_DIR}/assets/icons/manotete.ico")

        set(MANO_VERSION_TUPLE
            "${PROJECT_VERSION_MAJOR},${PROJECT_VERSION_MINOR},${PROJECT_VERSION_PATCH},0"
        )

        # VERSIONINFO stays in sync with the single project() version; the icon
        # path is absolute because the rendered .rc lives in the build tree.
        configure_file("${PROJECT_SOURCE_DIR}/apps/desktop/manotete.rc.in"
                       "${CMAKE_BINARY_DIR}/generated/manotete.rc" @ONLY)

        set(MANO_RESOURCES "${CMAKE_BINARY_DIR}/generated/manotete.rc")
    endif()
    add_executable(manotete ${MANO_DESKTOP_SOURCES} ${MANO_RESOURCES})

    target_include_directories(
        manotete PRIVATE ${PROJECT_SOURCE_DIR}/apps/desktop/include)

    target_link_libraries(manotete PRIVATE mano_game)

    if(WIN32)
        set_target_properties(manotete PROPERTIES WIN32_EXECUTABLE TRUE)
    endif()
    mano_configure_target(manotete)
    mano_dist_configure_target(manotete)
endif()

if(MANO_BUILD_INFERENCE)
    include(cmake/InferenceShaders.cmake)

    set(MANO_INFERENCE_CORE_SOURCES
        inference/src/cancel_registry.c
        inference/src/log_sink.c
        inference/src/gpu/cache.c
        inference/src/gpu/cache_store.c
        inference/src/gpu/device.c
        inference/src/gpu/env_reader.c
        inference/src/gpu/kernel_cache.c
        inference/src/gpu/shader.c
        inference/src/gpu/vram.c
        inference/src/model/gguf.c
        inference/src/model/gguf_state.c
        inference/src/model/weights.c
        inference/src/ops/attention.c
        inference/src/ops/dequantizer.c
        inference/src/ops/gemm_kernel.c
        inference/src/ops/linear_solver.c
        inference/src/ops/matmul.c
        inference/src/ops/quant.c
        inference/src/ops/rope.c
        inference/src/ops/sampler.c
        inference/src/ops/tensor.c
        inference/src/ops/tensor_view.c
        inference/src/ops/weights.c
        inference/src/session.c
        inference/src/text/bpe_vocab.c
        inference/src/text/chunk_list.c
        inference/src/text/pretokenizer.c
        inference/src/text/tokenizer.c
        inference/src/text/unicode.c
        inference/src/text/unicode_data.c
        inference/src/text/vocab_piece.c
        inference/src/text/vocab_state.c
        inference/src/translate/gpu_kernel_dispatch.c
        inference/src/translate/gpu_kernel_shapes.c
        inference/src/translate/gpu_layer_executor.c
        inference/src/translate/gpu_pipeline_state.c
        inference/src/translate/model.c
        inference/src/translate/model_state.c
        inference/src/translate/model_state_forward.c)

    if(WIN32)
        list(APPEND MANO_INFERENCE_CORE_SOURCES
             inference/src/gpu/backend_d3d11.c
             inference/src/gpu/d3d11_backend.c inference/src/gpu/dxgi_common.c)
    else()
        list(APPEND MANO_INFERENCE_CORE_SOURCES inference/src/gpu/backend_gl.c
             inference/src/gpu/egl_display_registry.c
             inference/src/gpu/gl_api.c inference/src/gpu/gl_backend.c)
    endif()
    add_library(mano_inference_core STATIC ${MANO_INFERENCE_CORE_SOURCES})

    mano_silence_crt_deprecation(inference/src/model/gguf.c)

    add_dependencies(mano_inference_core mano_inference_shaders)

    target_include_directories(
        mano_inference_core PRIVATE ${PROJECT_SOURCE_DIR}/inference/include
                                    ${CMAKE_BINARY_DIR}/generated)

    if(WIN32)
        target_link_libraries(mano_inference_core PRIVATE d3d11 dxgi)
    else()
        find_package(OpenGL REQUIRED COMPONENTS OpenGL EGL)

        target_link_libraries(mano_inference_core PRIVATE OpenGL::OpenGL
                                                          OpenGL::EGL)
    endif()
    set_target_properties(mano_inference_core
                          PROPERTIES POSITION_INDEPENDENT_CODE ON)

    mano_configure_target(mano_inference_core)

    add_library(
        mano_inference SHARED
        inference/src/api.c inference/src/api_translation.c
        ${MANO_INFERENCE_GENERATED_HEADERS})

    add_dependencies(mano_inference mano_inference_shaders)

    target_include_directories(
        mano_inference PRIVATE ${PROJECT_SOURCE_DIR}/inference/include
                               ${CMAKE_BINARY_DIR}/generated)

    target_link_libraries(mano_inference PRIVATE mano_inference_core)

    set_target_properties(mano_inference PROPERTIES POSITION_INDEPENDENT_CODE
                                                    ON)

    mano_configure_target(mano_inference)
    mano_dist_configure_target(mano_inference)

    if(TARGET manotete)
        add_dependencies(manotete mano_inference)

        add_custom_command(
            TARGET manotete
            POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E make_directory "${MANO_DIST_DIR}/models"
            COMMAND
                ${CMAKE_COMMAND} -E copy_directory
                "${PROJECT_SOURCE_DIR}/assets/models" "${MANO_DIST_DIR}/models"
            VERBATIM)
    endif()
endif()

if(MANO_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
