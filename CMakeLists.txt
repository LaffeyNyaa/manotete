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
include(cmake/Sources.cmake)

option(MANO_BUILD_TESTS "Build the test suite" ON)
option(MANO_BUILD_INFERENCE "Build the local translation inference module" OFF)

if(ANDROID)
    set(MANO_BUILD_TESTS OFF)
    set(MANO_BUILD_INFERENCE OFF)
endif()

# The build-time embedders are host executables built with the host compiler in
# Release configuration before this build; the build scripts pass their paths
# here (scripts/Build.cmake for the native and Android flows, so the Android
# cross build also uses host-built tools).
if(NOT MANO_EMBED_LOCALES_EXE OR NOT MANO_EMBED_LICENSES_EXE)
    message(
        FATAL_ERROR
            "MANO_EMBED_LOCALES_EXE and MANO_EMBED_LICENSES_EXE must point to "
            "host-built embed tools; build the tools project under build/tools "
            "(scripts/Build.cmake does this automatically).")
endif()

function(
    mano_add_embedded_binary
    header
    generated_source
    prefix
    suffix
    source
    target_name
    comment)
    add_custom_command(
        OUTPUT "${header}" "${generated_source}"
        COMMAND
            "${CMAKE_COMMAND}" -P
            "${PROJECT_SOURCE_DIR}/cmake/EmbedBinary.cmake" "${header}"
            "${generated_source}" "${prefix}" "${suffix}" "${source}"
        DEPENDS "${source}" "${PROJECT_SOURCE_DIR}/cmake/EmbedBinary.cmake"
                "${PROJECT_SOURCE_DIR}/cmake/EmbedCommon.cmake"
        COMMENT "${comment}"
        VERBATIM)

    add_custom_target(${target_name} DEPENDS "${header}" "${generated_source}")
endfunction()

# Embed the localized text tables under assets/locales/ into a generated header
# of key constants and one compressed text arena shared by all languages.
set(MANO_LOCALES_DIR "${PROJECT_SOURCE_DIR}/assets/locales")

set(MANO_LOCALES_SOURCES "${MANO_LOCALES_DIR}/en.json"
                         "${MANO_LOCALES_DIR}/zh.json")

set(MANO_LOCALES_HEADER "${MANO_ENGINE_GENERATED_DIR}/locales_embedded.h")

set(MANO_LOCALES_GENERATED_SOURCE
    "${MANO_ENGINE_GENERATED_DIR}/locales_embedded.c")

add_custom_command(
    OUTPUT "${MANO_LOCALES_HEADER}" "${MANO_LOCALES_GENERATED_SOURCE}"
    COMMAND
        "${MANO_EMBED_LOCALES_EXE}" "${MANO_LOCALES_HEADER}"
        "${MANO_LOCALES_GENERATED_SOURCE}" "mano_i18n_embedded" "en"
        ${MANO_LOCALES_SOURCES}
    DEPENDS ${MANO_LOCALES_SOURCES} "${MANO_EMBED_LOCALES_EXE}"
    COMMENT "Embedding localized text"
    VERBATIM)

add_custom_target(mano_locales DEPENDS "${MANO_LOCALES_HEADER}"
                                       "${MANO_LOCALES_GENERATED_SOURCE}")

list(APPEND MANO_ENGINE_GENERATED_SOURCES "${MANO_LOCALES_GENERATED_SOURCE}")

# Embed the window icon under assets/icons/ into a generated header.
set(MANO_ICON_SOURCE "${PROJECT_SOURCE_DIR}/assets/icons/window_256.png")
set(MANO_ICON_HEADER "${MANO_ENGINE_GENERATED_DIR}/icon_embedded.h")
set(MANO_ICON_GENERATED_SOURCE "${MANO_ENGINE_GENERATED_DIR}/icon_embedded.c")

mano_add_embedded_binary(
    "${MANO_ICON_HEADER}"
    "${MANO_ICON_GENERATED_SOURCE}"
    "mano_platform"
    "_png"
    "${MANO_ICON_SOURCE}"
    mano_icon
    "Embedding window icon")

list(APPEND MANO_ENGINE_GENERATED_SOURCES "${MANO_ICON_GENERATED_SOURCE}")

# The About screen is the license notice every distribution relies on, so its
# texts -- the licenses and the source offer -- are compiled in instead of being
# read from a path that differs between desktop and Android.
set(MANO_LICENSE_HEADER
    "${CMAKE_BINARY_DIR}/generated/manotete/game/about/licenses_embedded.h")

set(MANO_LICENSE_GENERATED_SOURCE
    "${CMAKE_BINARY_DIR}/generated/manotete/game/about/licenses_embedded.c")

set(MANO_LICENSE_TEXTS
    "${PROJECT_SOURCE_DIR}/licenses/dr_mp3.txt"
    "${PROJECT_SOURCE_DIR}/licenses/enet.txt"
    "${PROJECT_SOURCE_DIR}/licenses/freetype.txt"
    "${PROJECT_SOURCE_DIR}/licenses/glslang.txt"
    "${PROJECT_SOURCE_DIR}/licenses/gradle.txt"
    "${PROJECT_SOURCE_DIR}/licenses/hy-mt2.txt"
    "${PROJECT_SOURCE_DIR}/licenses/libcurl.txt"
    "${PROJECT_SOURCE_DIR}/licenses/libogg.txt"
    "${PROJECT_SOURCE_DIR}/licenses/libvorbis.txt"
    "${PROJECT_SOURCE_DIR}/licenses/libwebp.txt"
    "${PROJECT_SOURCE_DIR}/licenses/mbedtls.txt"
    "${PROJECT_SOURCE_DIR}/licenses/miniz.txt"
    "${PROJECT_SOURCE_DIR}/licenses/octicons.txt"
    "${PROJECT_SOURCE_DIR}/licenses/openssl.txt"
    "${PROJECT_SOURCE_DIR}/licenses/sdl.txt"
    "${PROJECT_SOURCE_DIR}/licenses/speexdsp.txt"
    "${PROJECT_SOURCE_DIR}/licenses/spirv-cross.txt"
    "${PROJECT_SOURCE_DIR}/licenses/spirv-headers.txt"
    "${PROJECT_SOURCE_DIR}/licenses/stb.txt"
    "${PROJECT_SOURCE_DIR}/licenses/vcpkg.txt"
    "${PROJECT_SOURCE_DIR}/licenses/zlib.txt")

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
    COMMAND "${MANO_EMBED_LICENSES_EXE}" "${MANO_LICENSE_HEADER}"
            "${MANO_LICENSE_GENERATED_SOURCE}" ${MANO_LICENSE_TEXTS}
    DEPENDS ${MANO_LICENSE_TEXTS} "${MANO_EMBED_LICENSES_EXE}"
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

mano_add_embedded_binary(
    "${MANO_GITHUB_ICON_HEADER}"
    "${MANO_GITHUB_ICON_GENERATED_SOURCE}"
    "mano_ui"
    "_webp"
    "${MANO_GITHUB_ICON_SOURCE}"
    mano_github_icon
    "Embedding repository icon")

list(APPEND MANO_GAME_GENERATED_SOURCES "${MANO_GITHUB_ICON_GENERATED_SOURCE}")

find_package(SDL3 CONFIG REQUIRED)
find_package(ZLIB REQUIRED)
find_package(freetype CONFIG REQUIRED)
find_package(WebP CONFIG REQUIRED)
find_package(CURL CONFIG REQUIRED)
find_package(Vorbis CONFIG REQUIRED)
find_package(unofficial-enet CONFIG REQUIRED)
find_package(miniz CONFIG REQUIRED)

# speexdsp publishes no CMake package, only headers and the library itself.
find_path(MANO_SPEEXDSP_INCLUDE_DIR NAMES speex/speex_resampler.h REQUIRED)
find_library(MANO_SPEEXDSP_LIBRARY NAMES speexdsp REQUIRED)

# stb is an implementation-only dependency: its headers are included with angle
# brackets and none of its symbols leave a translation unit.
find_path(MANO_STB_INCLUDE_DIR NAMES stb_image.h REQUIRED)

add_library(mano_core STATIC ${MANO_CORE_SOURCES})

target_include_directories(mano_core
                           PUBLIC ${PROJECT_SOURCE_DIR}/engine/include)

# The log sink reaches SDL for its mutex, file stream, directory glob and user
# data path, so core carries SDL3 as a dependency of its own.
target_link_libraries(mano_core PUBLIC SDL3::SDL3)

mano_configure_target(mano_core)

add_library(mano_engine STATIC ${MANO_ENGINE_SOURCES}
                               ${MANO_ENGINE_GENERATED_SOURCES})

add_dependencies(mano_engine mano_engine_shaders mano_locales mano_icon)

target_include_directories(
    mano_engine PUBLIC ${PROJECT_SOURCE_DIR}/engine/include
                       ${MANO_ENGINE_GENERATED_DIR})

target_link_libraries(
    mano_engine
    PUBLIC mano_core SDL3::SDL3
    PRIVATE ZLIB::ZLIB
            unofficial::enet::enet
            Vorbis::vorbisfile
            Vorbis::vorbisenc
            ${MANO_SPEEXDSP_LIBRARY}
            WebP::webp
            Freetype::Freetype
            CURL::libcurl
            miniz::miniz)

target_include_directories(mano_engine PRIVATE ${MANO_SPEEXDSP_INCLUDE_DIR})

# Vendored upstream headers stay verbatim, so they compile as system includes.
target_include_directories(
    mano_engine SYSTEM PRIVATE ${MANO_STB_INCLUDE_DIR}
                               ${PROJECT_SOURCE_DIR}/third_party)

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

add_library(mano_game STATIC ${MANO_GAME_SOURCES}
                             ${MANO_GAME_GENERATED_SOURCES})

add_dependencies(mano_game mano_locales mano_licenses mano_github_icon)

target_include_directories(
    mano_game PUBLIC ${PROJECT_SOURCE_DIR}/game/include
                     ${MANO_ENGINE_GENERATED_DIR} ${CMAKE_BINARY_DIR}/generated)

target_link_libraries(
    mano_game
    PUBLIC mano_engine SDL3::SDL3
    PRIVATE WebP::webp Freetype::Freetype CURL::libcurl Vorbis::vorbisfile
            Vorbis::vorbisenc unofficial::enet::enet)

mano_configure_target(mano_game)

if(WIN32 AND NOT ANDROID)
    enable_language(RC)

    set(MANO_RC_ICON "${PROJECT_SOURCE_DIR}/assets/icons/manotete.ico")

    set(MANO_VERSION_TUPLE
        "${PROJECT_VERSION_MAJOR},${PROJECT_VERSION_MINOR},${PROJECT_VERSION_PATCH},0"
    )

    # VERSIONINFO stays in sync with the single project() version; the icon path
    # is absolute because the rendered .rc lives in the build tree.
    configure_file("${PROJECT_SOURCE_DIR}/apps/desktop/manotete.rc.in"
                   "${CMAKE_BINARY_DIR}/generated/manotete.rc" @ONLY)

    set(MANO_RESOURCES "${CMAKE_BINARY_DIR}/generated/manotete.rc")
endif()

add_executable(manotete ${MANO_DESKTOP_SOURCES} ${MANO_RESOURCES})

target_include_directories(manotete
                           PRIVATE ${PROJECT_SOURCE_DIR}/apps/desktop/include)

target_link_libraries(manotete PRIVATE mano_game)

if(WIN32)
    set_target_properties(manotete PROPERTIES WIN32_EXECUTABLE TRUE)
endif()

mano_configure_target(manotete)
mano_dist_configure_target(manotete)

if(MANO_BUILD_INFERENCE)
    include(cmake/InferenceShaders.cmake)

    add_library(mano_inference_core STATIC ${MANO_INFERENCE_CORE_SOURCES})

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

    add_library(mano_inference SHARED ${MANO_INFERENCE_SOURCES}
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

    add_dependencies(manotete mano_inference)

    add_custom_command(
        TARGET manotete
        POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${MANO_DIST_DIR}/models"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${PROJECT_SOURCE_DIR}/assets/models" "${MANO_DIST_DIR}/models"
        VERBATIM)
endif()

if(MANO_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
