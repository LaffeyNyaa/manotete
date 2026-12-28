cmake_minimum_required(VERSION 3.24)

project(
    manotete
    VERSION 0.3.3
    LANGUAGES C CXX)

add_compile_definitions(MANOTETE_PROJECT_VERSION="${PROJECT_VERSION}")

# SDL's headers rewrite SDL_strcasecmp to POSIX spellings under clang-tidy's
# predefined __clang_analyzer__, which the MSVC CRT does not declare; disable
# that hack so the analysis database stays compilable (no effect on real
# builds).
add_compile_definitions(SDL_DISABLE_ANALYZE_MACROS)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")

include(cmake/Compiler.cmake)
include(cmake/Dist.cmake)
include(cmake/Shaders.cmake)

# Embed the localized text tables under assets/locales/ into a generated header
# of key constants and one compressed text arena shared by all languages.
set(MANOTETE_LOCALES_DIR "${PROJECT_SOURCE_DIR}/assets/locales")

file(GLOB_RECURSE MANOTETE_LOCALES_SOURCES CONFIGURE_DEPENDS
     "${MANOTETE_LOCALES_DIR}/*.json")

set(MANOTETE_LOCALES_HEADER
    "${MANOTETE_ENGINE_GENERATED_DIR}/locales_embedded.h")

set(MANOTETE_LOCALES_GENERATED_SOURCE
    "${MANOTETE_ENGINE_GENERATED_DIR}/locales_embedded.cpp")

add_custom_command(
    OUTPUT "${MANOTETE_LOCALES_HEADER}" "${MANOTETE_LOCALES_GENERATED_SOURCE}"
    COMMAND
        "${CMAKE_COMMAND}" -P "${PROJECT_SOURCE_DIR}/cmake/EmbedLocales.cmake"
        "${MANOTETE_LOCALES_HEADER}" "${MANOTETE_LOCALES_GENERATED_SOURCE}"
        "manotete::engine::i18n" "en" ${MANOTETE_LOCALES_SOURCES}
    DEPENDS ${MANOTETE_LOCALES_SOURCES}
            "${PROJECT_SOURCE_DIR}/cmake/EmbedLocales.cmake"
            "${PROJECT_SOURCE_DIR}/scripts/embed/embed_locales.py"
    COMMENT "Embedding localized text"
    VERBATIM)

add_custom_target(
    manotete_locales DEPENDS "${MANOTETE_LOCALES_HEADER}"
                             "${MANOTETE_LOCALES_GENERATED_SOURCE}")

list(APPEND MANOTETE_ENGINE_GENERATED_SOURCES
     "${MANOTETE_LOCALES_GENERATED_SOURCE}")

# Embed the window icon under assets/icons/ into a generated header.
set(MANOTETE_ICON_SOURCE "${PROJECT_SOURCE_DIR}/assets/icons/window_256.png")
set(MANOTETE_ICON_HEADER "${MANOTETE_ENGINE_GENERATED_DIR}/icon_embedded.h")

set(MANOTETE_ICON_GENERATED_SOURCE
    "${MANOTETE_ENGINE_GENERATED_DIR}/icon_embedded.cpp")

add_custom_command(
    OUTPUT "${MANOTETE_ICON_HEADER}" "${MANOTETE_ICON_GENERATED_SOURCE}"
    COMMAND
        "${CMAKE_COMMAND}" -P "${PROJECT_SOURCE_DIR}/cmake/EmbedBinary.cmake"
        "${MANOTETE_ICON_HEADER}" "${MANOTETE_ICON_GENERATED_SOURCE}"
        "manotete::engine::platform" "_png" "${MANOTETE_ICON_SOURCE}"
    DEPENDS "${MANOTETE_ICON_SOURCE}"
            "${PROJECT_SOURCE_DIR}/cmake/EmbedBinary.cmake"
    COMMENT "Embedding window icon"
    VERBATIM)

add_custom_target(manotete_icon DEPENDS "${MANOTETE_ICON_HEADER}"
                                        "${MANOTETE_ICON_GENERATED_SOURCE}")

list(APPEND MANOTETE_ENGINE_GENERATED_HEADERS "${MANOTETE_ICON_HEADER}")

list(APPEND MANOTETE_ENGINE_GENERATED_SOURCES
     "${MANOTETE_ICON_GENERATED_SOURCE}")

# The local translation model only ships when inference is built, and Android
# never builds it.
option(MANOTETE_BUILD_INFERENCE "Build the local translation inference module"
       OFF)

if(ANDROID)
    set(MANOTETE_BUILD_INFERENCE OFF)
endif()

# The About screen is the license notice every distribution relies on, so its
# texts 閳?the licenses and the source offer 閳?are compiled in instead of being
# read from a path that differs between desktop and Android.
set(MANOTETE_LICENSE_HEADER
    "${CMAKE_BINARY_DIR}/generated/manotete/game/about/licenses_embedded.h")

set(MANOTETE_LICENSE_GENERATED_SOURCE
    "${CMAKE_BINARY_DIR}/generated/manotete/game/about/licenses_embedded.cpp")

file(GLOB_RECURSE MANOTETE_LICENSE_TEXTS CONFIGURE_DEPENDS
     "${PROJECT_SOURCE_DIR}/licenses/*.txt")

# Compliance scope: the binary embeds only the license texts of components that
# actually ship inside it, so build-time tools stay out 閳?the test framework and
# the shader toolchain and package manager that no player binary ever runs 閳?and
# each TLS layer is embedded only where its platform links it (Mbed TLS ships
# with Android's libcurl, OpenSSL only with Linux's; Gradle is Android's build
# layer). The model text only ships with inference, and the mp3 decoder and
# scope-guard stay out because their upstreams dedicate the software to the
# public domain, so no notice has to travel with the binary.
set(MANOTETE_LICENSE_SKIP
    catch2.txt
    dr_mp3.txt
    glslang.txt
    scope-guard.txt
    spirv-cross.txt
    spirv-headers.txt
    vcpkg.txt)

if(ANDROID)
    list(APPEND MANOTETE_LICENSE_SKIP openssl.txt)
else()
    list(APPEND MANOTETE_LICENSE_SKIP mbedtls.txt gradle.txt)

    if(WIN32)
        list(APPEND MANOTETE_LICENSE_SKIP openssl.txt)
    endif()
endif()

if(NOT MANOTETE_BUILD_INFERENCE)
    list(APPEND MANOTETE_LICENSE_SKIP hy-mt2.txt)
endif()

foreach(skip ${MANOTETE_LICENSE_SKIP})
    list(FILTER MANOTETE_LICENSE_TEXTS EXCLUDE REGEX "[\\\\/]${skip}$")
endforeach()

list(PREPEND MANOTETE_LICENSE_TEXTS "${PROJECT_SOURCE_DIR}/LICENSE.txt")
list(APPEND MANOTETE_LICENSE_TEXTS "${PROJECT_SOURCE_DIR}/SOURCE_OFFER.md")

add_custom_command(
    OUTPUT "${MANOTETE_LICENSE_HEADER}" "${MANOTETE_LICENSE_GENERATED_SOURCE}"
    COMMAND
        "${CMAKE_COMMAND}" -P "${PROJECT_SOURCE_DIR}/cmake/EmbedLicenses.cmake"
        "${MANOTETE_LICENSE_HEADER}" "${MANOTETE_LICENSE_GENERATED_SOURCE}"
        ${MANOTETE_LICENSE_TEXTS}
    DEPENDS ${MANOTETE_LICENSE_TEXTS}
            "${PROJECT_SOURCE_DIR}/cmake/EmbedLicenses.cmake"
            "${PROJECT_SOURCE_DIR}/scripts/embed/embed_licenses.py"
    COMMENT "Embedding About texts"
    VERBATIM)

add_custom_target(
    manotete_licenses DEPENDS "${MANOTETE_LICENSE_HEADER}"
                              "${MANOTETE_LICENSE_GENERATED_SOURCE}")

list(APPEND MANOTETE_GAME_GENERATED_SOURCES
     "${MANOTETE_LICENSE_GENERATED_SOURCE}")

# Embed the official Octicon used by the menu's repository link.
set(MANOTETE_GITHUB_ICON_SOURCE
    "${PROJECT_SOURCE_DIR}/assets/icons/github.webp")

set(MANOTETE_GITHUB_ICON_HEADER
    "${CMAKE_BINARY_DIR}/generated/manotete/game/ui/github_icon_embedded.h")

set(MANOTETE_GITHUB_ICON_GENERATED_SOURCE
    "${CMAKE_BINARY_DIR}/generated/manotete/game/ui/github_icon_embedded.cpp")

add_custom_command(
    OUTPUT "${MANOTETE_GITHUB_ICON_HEADER}"
           "${MANOTETE_GITHUB_ICON_GENERATED_SOURCE}"
    COMMAND
        "${CMAKE_COMMAND}" -P "${PROJECT_SOURCE_DIR}/cmake/EmbedBinary.cmake"
        "${MANOTETE_GITHUB_ICON_HEADER}"
        "${MANOTETE_GITHUB_ICON_GENERATED_SOURCE}" "manotete::game::ui" "_webp"
        "${MANOTETE_GITHUB_ICON_SOURCE}"
    DEPENDS "${MANOTETE_GITHUB_ICON_SOURCE}"
            "${PROJECT_SOURCE_DIR}/cmake/EmbedBinary.cmake"
    COMMENT "Embedding repository icon"
    VERBATIM)

add_custom_target(
    manotete_github_icon DEPENDS "${MANOTETE_GITHUB_ICON_HEADER}"
                                 "${MANOTETE_GITHUB_ICON_GENERATED_SOURCE}")

list(APPEND MANOTETE_GAME_GENERATED_SOURCES
     "${MANOTETE_GITHUB_ICON_GENERATED_SOURCE}")

option(MANOTETE_BUILD_TESTS "Build the Catch2 test suite" ON)

if(ANDROID)
    set(MANOTETE_BUILD_TESTS OFF)
endif()

find_package(SDL3 CONFIG REQUIRED)
find_package(freetype CONFIG REQUIRED)
find_package(WebP CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(CURL CONFIG REQUIRED)
find_package(unofficial-enet CONFIG REQUIRED)

find_package(Vorbis CONFIG REQUIRED)
find_package(ZLIB REQUIRED)
find_package(miniz CONFIG REQUIRED)
find_package(spdlog CONFIG REQUIRED)
find_package(utf8cpp CONFIG REQUIRED)
find_package(libyuv CONFIG REQUIRED)

# speexdsp ships no CMake package, only headers and the library itself.
find_path(MANOTETE_SPEEXDSP_INCLUDE_DIR NAMES speex/speex_resampler.h REQUIRED)
find_library(MANOTETE_SPEEXDSP_LIBRARY NAMES speexdsp REQUIRED)

find_path(MANOTETE_STB_INCLUDE_DIR stb_image.h REQUIRED)
find_path(MANOTETE_PICOSHA2_INCLUDE_DIR picosha2.h REQUIRED)
find_path(MANOTETE_CPP_BASE64_INCLUDE_DIR cpp-base64/base64.h REQUIRED)
find_path(MANOTETE_SCOPE_GUARD_INCLUDE_DIR scope_guard.hpp REQUIRED)

# cpp-base64 ships its implementation beside the header instead of a library.
add_library(manotete_cpp_base64 STATIC
            "${MANOTETE_CPP_BASE64_INCLUDE_DIR}/cpp-base64/base64.cpp")

target_include_directories(manotete_cpp_base64 SYSTEM
                           PUBLIC "${MANOTETE_CPP_BASE64_INCLUDE_DIR}")

set_target_properties(
    manotete_cpp_base64
    PROPERTIES CXX_STANDARD 20
               CXX_STANDARD_REQUIRED ON
               CXX_EXTENSIONS OFF)

# MSVC defaults __cplusplus to 199711L even under C++20; cpp-base64 guards its
# string_view overloads on that macro, so this target must agree with the rest
# of the project or the string_view calls fail at link time.
if(MSVC)
    target_compile_options(manotete_cpp_base64 PRIVATE /Zc:__cplusplus)
endif()

set(MANOTETE_ENGINE_SOURCES
    engine/src/core/anim.cpp
    engine/src/core/background_task_set.cpp
    engine/src/core/bytes.cpp
    engine/src/core/digest_memo.cpp
    engine/src/core/hash.cpp
    engine/src/core/io_stream_closer.cpp
    engine/src/core/log.cpp
    engine/src/core/log_state.cpp
    engine/src/core/sha256.cpp
    engine/src/core/task_pool.cpp
    engine/src/core/utf8.cpp
    engine/src/platform/app.cpp
    engine/src/platform/archive.cpp
    engine/src/platform/archive_reader.cpp
    engine/src/platform/archive_writer.cpp
    engine/src/platform/env.cpp
    engine/src/platform/env_state.cpp
    engine/src/platform/failure_queue.cpp
    engine/src/platform/file.cpp
    engine/src/platform/file_api_adapter.cpp
    engine/src/platform/keyboard.cpp
    engine/src/platform/keyboard_probe.cpp
    engine/src/platform/memory.cpp
    engine/src/platform/migration_file_ops.cpp
    engine/src/platform/paths.cpp
    engine/src/platform/pref_migration.cpp
    engine/src/platform/raw_zlib.cpp
    engine/src/platform/zip_container_reader.cpp
    engine/src/platform/zip_container_writer.cpp
    engine/src/platform/zip_reader.cpp
    engine/src/platform/zip_writer.cpp
    engine/src/network/host.cpp
    engine/src/online/base64.cpp
    engine/src/online/chat.cpp
    engine/src/online/chat_parser.cpp
    engine/src/online/curl_runtime.cpp
    engine/src/online/dashscope.cpp
    engine/src/online/dashscope_json_reader.cpp
    engine/src/online/fishaudio.cpp
    engine/src/online/http.cpp
    engine/src/online/pcm.cpp
    engine/src/online/request.cpp
    engine/src/online/response_json.cpp
    engine/src/online/sse.cpp
    engine/src/online/tokenhub_client.cpp
    engine/src/media/audio.cpp
    engine/src/media/audio_decode.cpp
    engine/src/media/audio_format.cpp
    engine/src/media/audio_mix.cpp
    engine/src/media/audio_mixer.cpp
    engine/src/media/audio_music.cpp
    engine/src/media/audio_mp3.cpp
    engine/src/media/audio_normalize.cpp
    engine/src/media/audio_ogg.cpp
    engine/src/media/audio_pcm.cpp
    engine/src/media/clip.cpp
    engine/src/media/image.cpp
    engine/src/media/image_resizer.cpp
    engine/src/media/mp3_decoder.cpp
    engine/src/media/music_player.cpp
    engine/src/media/ogg_encoder.cpp
    engine/src/media/ogg_reader.cpp
    engine/src/media/ogg_stream.cpp
    engine/src/media/resampler_state.cpp
    engine/src/media/state_guard.cpp
    engine/src/media/stereo_clip.cpp
    engine/src/media/voice_mixer.cpp
    engine/src/media/voice_reverb.cpp
    engine/src/media/wav.cpp
    engine/src/media/wav_decoder.cpp
    engine/src/gpu/backend.cpp
    engine/src/gpu/renderer.cpp
    engine/src/gpu/renderer_state.cpp
    engine/src/gpu/shader_cache.cpp
    engine/src/i18n/locale.cpp
    engine/src/i18n/locale_state.cpp
    engine/src/inference/bridge.cpp
    engine/src/inference/log_forward.cpp
    engine/src/inference/module_abi.cpp
    engine/src/ui/button_widget.cpp
    engine/src/ui/color.cpp
    engine/src/ui/context.cpp
    engine/src/ui/deferred_layers.cpp
    engine/src/ui/distance_transform.cpp
    engine/src/ui/draw_chunk.cpp
    engine/src/ui/draw_list.cpp
    engine/src/ui/dropdown_widget.cpp
    engine/src/ui/focus_state.cpp
    engine/src/ui/font.cpp
    engine/src/ui/font_bake_cache.cpp
    engine/src/ui/font_bake_codec.cpp
    engine/src/ui/font_bake_store.cpp
    engine/src/ui/font_blob_reader.cpp
    engine/src/ui/font_discovery.cpp
    engine/src/ui/font_set.cpp
    engine/src/ui/frame.cpp
    engine/src/ui/frame_metrics.cpp
    engine/src/ui/gesture_tracker.cpp
    engine/src/ui/glyph_cache.cpp
    engine/src/ui/glyph_key.cpp
    engine/src/ui/keyboard_input.cpp
    engine/src/ui/layout_engine.cpp
    engine/src/ui/modal_scope.cpp
    engine/src/ui/pointer_input.cpp
    engine/src/ui/progress_draw.cpp
    engine/src/ui/rect.cpp
    engine/src/ui/scale_policy.cpp
    engine/src/ui/scroll_metrics.cpp
    engine/src/ui/scroll_widget.cpp
    engine/src/ui/sdf_field.cpp
    engine/src/ui/splash_screen.cpp
    engine/src/ui/surface_painter.cpp
    engine/src/ui/surfaces.cpp
    engine/src/ui/tab_strip_widget.cpp
    engine/src/ui/text_area_editor.cpp
    engine/src/ui/text_area_mapping.cpp
    engine/src/ui/text_area_widget.cpp
    engine/src/ui/text_atlas.cpp
    engine/src/ui/text_edit_buffer.cpp
    engine/src/ui/text_engine.cpp
    engine/src/ui/text_engine_glyphs.cpp
    engine/src/ui/text_area_key_handler.cpp
    engine/src/ui/text_engine_layout.cpp
    engine/src/ui/text_field_widget.cpp
    engine/src/ui/text_layout_builder.cpp
    engine/src/ui/text_prebaker.cpp
    engine/src/ui/text_rasterizer.cpp
    engine/src/ui/text_unicode.cpp
    engine/src/ui/touch_input.cpp
    engine/src/ui/types.cpp
    engine/src/ui/widget_base.cpp
    engine/src/ui/widget_common.cpp
    engine/src/ui/widget_registry.cpp
    engine/src/video/encoder.cpp
    engine/src/video/encoder_base.cpp
    engine/src/video/temp_name_counter.cpp
    engine/src/video/video_bitrate.cpp
    engine/src/video/yuv420.cpp
    ${MANOTETE_ENGINE_GENERATED_HEADERS}
    ${MANOTETE_ENGINE_GENERATED_SOURCES})

if(WIN32)
    list(
        APPEND
        MANOTETE_ENGINE_SOURCES
        engine/src/gpu/backend_d3d11.cpp
        engine/src/gpu/d3d11_backend.cpp
        engine/src/gpu/d3d11_capture.cpp
        engine/src/gpu/d3d11_capture_resources.cpp
        engine/src/gpu/d3d11_output.cpp
        engine/src/gpu/d3d11_states.cpp
        engine/src/video/mf_foundation.cpp
        engine/src/video/mf_media_type.cpp
        engine/src/video/mf_sample.cpp
        engine/src/video/windows_encoder.cpp)
else()
    list(
        APPEND
        MANOTETE_ENGINE_SOURCES
        engine/src/gpu/gl_api.cpp
        engine/src/gpu/backend_gl.cpp
        engine/src/gpu/gl_backend.cpp
        engine/src/gpu/gl_function_loader.cpp
        engine/src/gpu/gl_capture.cpp
        engine/src/gpu/gl_capture_resources.cpp
        engine/src/gpu/gl_program_cache.cpp)

    if(ANDROID)
        list(
            APPEND
            MANOTETE_ENGINE_SOURCES
            engine/src/video/android_encoder.cpp
            engine/src/video/android_muxer.cpp
            engine/src/video/codec_input_layout.cpp
            engine/src/video/pending_samples.cpp)
    endif()
endif()

add_library(manotete_engine STATIC ${MANOTETE_ENGINE_SOURCES})

add_dependencies(manotete_engine manotete_engine_shaders manotete_locales
                 manotete_icon)

target_include_directories(
    manotete_engine
    PUBLIC ${PROJECT_SOURCE_DIR}/engine/include ${CMAKE_BINARY_DIR}/generated
    PRIVATE ${PROJECT_SOURCE_DIR}/inference/include ${MANOTETE_STB_INCLUDE_DIR})

# Vendored upstream headers stay verbatim, so they compile as system includes.
target_include_directories(
    manotete_engine SYSTEM
    PRIVATE ${PROJECT_SOURCE_DIR}/third_party ${MANOTETE_PICOSHA2_INCLUDE_DIR}
            ${MANOTETE_SCOPE_GUARD_INCLUDE_DIR}
            ${MANOTETE_SPEEXDSP_INCLUDE_DIR})

target_link_libraries(
    manotete_engine
    PUBLIC SDL3::SDL3 nlohmann_json::nlohmann_json
    PRIVATE freetype
            WebP::webp
            unofficial::enet::enet
            Vorbis::vorbisfile
            Vorbis::vorbisenc
            CURL::libcurl
            ZLIB::ZLIB
            miniz::miniz
            spdlog::spdlog
            utf8cpp::utf8cpp
            yuv
            ${MANOTETE_SPEEXDSP_LIBRARY}
            manotete_cpp_base64
            ${CMAKE_DL_LIBS})

if(WIN32)
    target_link_libraries(manotete_engine PRIVATE ws2_32 d3d11 dxgi mfplat
                                                  mfreadwrite mfuuid)
else()
    target_link_libraries(manotete_engine PRIVATE m)

    if(ANDROID)
        target_link_libraries(manotete_engine PRIVATE mediandk)
    endif()
endif()

manotete_configure_target(manotete_engine)

set(MANOTETE_GAME_SOURCES
    game/src/about/document.cpp
    game/src/about/document_format.cpp
    game/src/about/embedded_documents.cpp
    game/src/assets/cache.cpp
    game/src/assets/online_voice.cpp
    game/src/assets/online_voice_reporter.cpp
    game/src/assets/voice.cpp
    game/src/assets/voice_pipeline.cpp
    game/src/assets/voice_runtime.cpp
    game/src/assets/voice_stages.cpp
    game/src/assets/voice_worker_loop.cpp
    game/src/core/byte_cast.cpp
    game/src/core/controller.cpp
    game/src/core/dialog_host.cpp
    game/src/core/game.cpp
    game/src/core/game_core.cpp
    game/src/core/headless_ops.cpp
    game/src/core/headless_server.cpp
    game/src/core/headless_state.cpp
    game/src/core/lobby_form.cpp
    game/src/core/menu_backdrop.cpp
    game/src/core/package_flow.cpp
    game/src/core/recording_flow.cpp
    game/src/core/screen_router.cpp
    game/src/core/settings.cpp
    game/src/core/settings_defaults.cpp
    game/src/data/character.cpp
    game/src/data/entity_paths.cpp
    game/src/data/json_fields.cpp
    game/src/data/map.cpp
    game/src/data/library_index.cpp
    game/src/data/model_json.cpp
    game/src/data/migration.cpp
    game/src/data/migration_renamer.cpp
    game/src/data/migration_transaction.cpp
    game/src/data/model.cpp
    game/src/data/naming.cpp
    game/src/data/package.cpp
    game/src/data/package_export.cpp
    game/src/data/package_exporter.cpp
    game/src/data/package_import.cpp
    game/src/data/package_importer.cpp
    game/src/data/package_shared.cpp
    game/src/data/rename.cpp
    game/src/data/rename_transaction.cpp
    game/src/data/script.cpp
    game/src/data/script_asset_collector.cpp
    game/src/data/script_json.cpp
    game/src/data/script_parser.cpp
    game/src/data/script_snapshot.cpp
    game/src/data/script_storage.cpp
    game/src/data/scene.cpp
    game/src/data/scene_entry_parser.cpp
    game/src/data/snapshot_files.cpp
    game/src/data/stale_temp_sweep.cpp
    game/src/data/storage.cpp
    game/src/data/store.cpp
    game/src/editor/editor.cpp
    game/src/editor/editor_message_writer.cpp
    game/src/editor/import.cpp
    game/src/editor/import_conversion.cpp
    game/src/editor/import_flow.cpp
    game/src/editor/import_media.cpp
    game/src/editor/package.cpp
    game/src/editor/package_worker.cpp
    game/src/editor/pending_deletion.cpp
    game/src/item/item.cpp
    game/src/item/item_identity.cpp
    game/src/item/item_image.cpp
    game/src/item/item_labels.cpp
    game/src/net/lobby.cpp
    game/src/net/accept_wait.cpp
    game/src/net/moderation.cpp
    game/src/net/playback_speaker_list.cpp
    game/src/net/protocol.cpp
    game/src/net/protocol_item.cpp
    game/src/net/protocol_wire.cpp
    game/src/net/boot_digests.cpp
    game/src/net/bot_brain.cpp
    game/src/net/bot_brain_apply.cpp
    game/src/net/bot_character_parser.cpp
    game/src/net/bot_context_trim.cpp
    game/src/net/bot_item_outcome.cpp
    game/src/net/bot_publish_hasher.cpp
    game/src/net/bot_reply_transcript.cpp
    game/src/net/bot_voice_wait_queue.cpp
    game/src/net/resource_store.cpp
    game/src/net/resource_store_download.cpp
    game/src/net/resource_paths.cpp
    game/src/net/resource_manifest.cpp
    game/src/net/roles.cpp
    game/src/net/script_file_collector.cpp
    game/src/net/server.cpp
    game/src/net/server_accept.cpp
    game/src/net/server_address.cpp
    game/src/net/server_admin.cpp
    game/src/net/server_bots.cpp
    game/src/net/server_browser.cpp
    game/src/net/server_bots_status.cpp
    game/src/net/server_bots_sync.cpp
    game/src/net/server_bots_speech.cpp
    game/src/net/server_bot_brain.cpp
    game/src/net/server_bot_brain_call.cpp
    game/src/net/server_bot_brain_reply.cpp
    game/src/net/server_bot_brain_context.cpp
    game/src/net/server_broadcast.cpp
    game/src/net/server_catalog.cpp
    game/src/net/server_handlers.cpp
    game/src/net/server_item_actions.cpp
    game/src/net/server_items.cpp
    game/src/net/server_lobby.cpp
    game/src/net/server_memory.cpp
    game/src/net/server_music.cpp
    game/src/net/server_packet_io.cpp
    game/src/net/server_peers.cpp
    game/src/net/server_play.cpp
    game/src/net/server_resources.cpp
    game/src/net/server_resources_downloads.cpp
    game/src/net/server_resources_reads.cpp
    game/src/net/server_roles.cpp
    game/src/net/server_script.cpp
    game/src/net/server_script_play.cpp
    game/src/net/server_script_snapshot.cpp
    game/src/net/server_script_room.cpp
    game/src/net/server_scripts.cpp
    game/src/net/server_state.cpp
    game/src/net/server_state_accessors.cpp
    game/src/net/server_uploads.cpp
    game/src/net/server_voice.cpp
    game/src/net/session.cpp
    game/src/net/session_boot.cpp
    game/src/net/session_bots.cpp
    game/src/net/session_commands.cpp
    game/src/net/session_downloads.cpp
    game/src/net/session_forwarders.cpp
    game/src/net/session_items.cpp
    game/src/net/session_load.cpp
    game/src/net/session_load_character.cpp
    game/src/net/session_load_map.cpp
    game/src/net/session_load_owned.cpp
    game/src/net/session_loading.cpp
    game/src/net/session_messages.cpp
    game/src/net/session_messages_catalog.cpp
    game/src/net/session_messages_dispatch.cpp
    game/src/net/session_messages_room.cpp
    game/src/net/session_messages_voice.cpp
    game/src/net/session_net.cpp
    game/src/net/session_resources.cpp
    game/src/net/session_room.cpp
    game/src/net/session_scripts.cpp
    game/src/net/session_voice.cpp
    game/src/net/snapshot_archive_loader.cpp
    game/src/net/snapshot_job_runner.cpp
    game/src/net/tool_call_applier.cpp
    game/src/net/trigger_jitter_source.cpp
    game/src/net/voice_prep.cpp
    game/src/net/wire_writer.cpp
    game/src/play/layers.cpp
    game/src/play/music.cpp
    game/src/play/music_arbitrator.cpp
    game/src/play/net_driver.cpp
    game/src/play/replay_driver.cpp
    game/src/play/room.cpp
    game/src/play/room_driver.cpp
    game/src/play/room_history.cpp
    game/src/play/room_history_panel.cpp
    game/src/play/room_items.cpp
    game/src/play/room_notices.cpp
    game/src/play/room_presence_notices.cpp
    game/src/play/room_runtime.cpp
    game/src/play/room_view.cpp
    game/src/recording/activity_identity.cpp
    game/src/recording/asset_copy_builder.cpp
    game/src/recording/asset_index.cpp
    game/src/recording/capture_journal.cpp
    game/src/recording/recorder.cpp
    game/src/recording/recorder_assets.cpp
    game/src/recording/recording_io.cpp
    game/src/recording/recording_mutation.cpp
    game/src/recording/recording_recovery.cpp
    game/src/recording/recording_text.cpp
    game/src/recording/paths.cpp
    game/src/recording/manifest.cpp
    game/src/recording/definition.cpp
    game/src/recording/definition_codec.cpp
    game/src/recording/event.cpp
    game/src/recording/journal.cpp
    game/src/recording/json_fields.cpp
    game/src/recording/package.cpp
    game/src/recording/package_archive.cpp
    game/src/recording/package_json_io.cpp
    game/src/recording/library.cpp
    game/src/recording/library_operations.cpp
    game/src/recording/library_scan.cpp
    game/src/recording/replay_state.cpp
    game/src/recording/temp_directory.cpp
    game/src/recording/temp_file.cpp
    game/src/recording/playback.cpp
    game/src/recording/playback_derive.cpp
    game/src/recording/playback_audio.cpp
    game/src/recording/playback_decode.cpp
    game/src/recording/voice_clip_cache.cpp
    game/src/recording/playback_history.cpp
    game/src/recording/playback_output.cpp
    game/src/recording/playback_source_loader.cpp
    game/src/recording/playback_timeline.cpp
    game/src/play/rules.cpp
    game/src/play/voice_rules.cpp
    game/src/script/package.cpp
    game/src/script/package_import.cpp
    game/src/script/package_import_io.cpp
    game/src/script/package_json.cpp
    game/src/script/package_json_reader.cpp
    game/src/script/package_tree.cpp
    game/src/script/room_snapshot.cpp
    game/src/script/snapshot_packer.cpp
    game/src/text/language.cpp
    game/src/text/utf8.cpp
    game/src/ui/about.cpp
    game/src/ui/about_page.cpp
    game/src/ui/action_group.cpp
    game/src/ui/asset_path.cpp
    game/src/ui/asset_path_resolver.cpp
    game/src/ui/bar_readouts.cpp
    game/src/ui/bots_conversation.cpp
    game/src/ui/bots_stats_caption.cpp
    game/src/ui/card_dialog_drawer.cpp
    game/src/ui/card_grid_drawer.cpp
    game/src/ui/card_list_page.cpp
    game/src/ui/cards.cpp
    game/src/ui/cards_dialog.cpp
    game/src/ui/card_lists.cpp
    game/src/ui/card_surface.cpp
    game/src/ui/character_edit.cpp
    game/src/ui/character_edit_color.cpp
    game/src/ui/character_edit_dialogs.cpp
    game/src/ui/character_edit_expressions.cpp
    game/src/ui/character_edit_expressions_modal.cpp
    game/src/ui/character_edit_fields.cpp
    game/src/ui/character_edit_form.cpp
    game/src/ui/character_edit_page.cpp
    game/src/ui/character_edit_presets.cpp
    game/src/ui/character_edit_presets_commit.cpp
    game/src/ui/character_edit_presets_modal.cpp
    game/src/ui/character_edit_presets_modal_pane.cpp
    game/src/ui/character_edit_presets_modal_list.cpp
    game/src/ui/character_edit_terms.cpp
    game/src/ui/character_edit_terms_modal.cpp
    game/src/ui/character_edit_voice.cpp
    game/src/ui/dialog_window.cpp
    game/src/ui/dialogue.cpp
    game/src/ui/drag_list.cpp
    game/src/ui/dropdown_helpers.cpp
    game/src/ui/editor_host.cpp
    game/src/ui/error_report.cpp
    game/src/ui/export_result.cpp
    game/src/ui/fade.cpp
    game/src/ui/form.cpp
    game/src/ui/input_block.cpp
    game/src/ui/interactivity_scope.cpp
    game/src/ui/label_cache.cpp
    game/src/ui/link_detour.cpp
    game/src/ui/link_row_routing.cpp
    game/src/ui/list_row.cpp
    game/src/ui/lobby.cpp
    game/src/ui/lobby_dialogs.cpp
    game/src/ui/lobby_host.cpp
    game/src/ui/lobby_join_panel.cpp
    game/src/ui/lobby_list.cpp
    game/src/ui/lobby_panel.cpp
    game/src/ui/map_canvas_draw.cpp
    game/src/ui/lobby_loading.cpp
    game/src/ui/lobby_loading_panel.cpp
    game/src/ui/map_edit.cpp
    game/src/ui/map_edit_meta.cpp
    game/src/ui/map_edit_meta_fields.cpp
    game/src/ui/map_edit_canvas.cpp
    game/src/ui/map_edit_layout.cpp
    game/src/ui/map_edit_overlays.cpp
    game/src/ui/map_edit_page.cpp
    game/src/ui/map_link_detour.cpp
    game/src/ui/map_link_raster.cpp
    game/src/ui/map_link_routing.cpp
    game/src/ui/map_links.cpp
    game/src/ui/map_music.cpp
    game/src/ui/map_music_modal.cpp
    game/src/ui/map_scene_menu.cpp
    game/src/ui/menu.cpp
    game/src/ui/menu_background.cpp
    game/src/ui/menu_background_stage.cpp
    game/src/ui/menu_background_subtitle.cpp
    game/src/ui/menu_page.cpp
    game/src/ui/menu_scene_choice.cpp
    game/src/ui/modal_metrics.cpp
    game/src/ui/recording_manager.cpp
    game/src/ui/recording_manager_info.cpp
    game/src/ui/recording_manager_dialogs.cpp
    game/src/ui/recording_manager_flow.cpp
    game/src/ui/recording_manager_list.cpp
    game/src/ui/recording_manager_shared.cpp
    game/src/ui/recording_wall_clock.cpp
    game/src/ui/role_grid_cache.cpp
    game/src/ui/role_modal_page.cpp
    game/src/ui/new_game.cpp
    game/src/ui/new_game_footer.cpp
    game/src/ui/new_game_host_form.cpp
    game/src/ui/new_game_map_panel.cpp
    game/src/ui/new_game_online.cpp
    game/src/ui/new_game_roles.cpp
    game/src/ui/new_game_view.cpp
    game/src/ui/online_api_dialog.cpp
    game/src/ui/online_config_fields.cpp
    game/src/ui/online_config_voices.cpp
    game/src/ui/online_models.cpp
    game/src/ui/online_config_window.cpp
    game/src/ui/online_modal_fade.cpp
    game/src/ui/online_voices_window.cpp
    game/src/ui/overlay.cpp
    game/src/ui/overlay_drawer.cpp
    game/src/ui/panel_block.cpp
    game/src/ui/play.cpp
    game/src/ui/play_dialog.cpp
    game/src/ui/play_dialog_chat_row.cpp
    game/src/ui/play_history_measure.cpp
    game/src/ui/play_menus.cpp
    game/src/ui/play_navigation.cpp
    game/src/ui/play_notice_stack.cpp
    game/src/ui/play_notices.cpp
    game/src/ui/play_notices_view.cpp
    game/src/ui/play_option_rows.cpp
    game/src/ui/play_options.cpp
    game/src/ui/play_view_state.cpp
    game/src/ui/preset_name_list.cpp
    game/src/ui/preset_voice_row.cpp
    game/src/ui/presets_modal_page.cpp
    game/src/ui/recording_info_view.cpp
    game/src/ui/recording_list_column.cpp
    game/src/ui/play_history_panel.cpp
    game/src/ui/play_history_view.cpp
    game/src/ui/play_history_voice.cpp
    game/src/ui/play_panels.cpp
    game/src/ui/play_script_dialogs.cpp
    game/src/ui/play_script_list_row.cpp
    game/src/ui/play_script_panel.cpp
    game/src/ui/play_script_panel_info.cpp
    game/src/ui/play_script_panel_gate.cpp
    game/src/ui/play_shared.cpp
    game/src/ui/play_snapshot_painter.cpp
    game/src/ui/play_bots.cpp
    game/src/ui/play_bots_add.cpp
    game/src/ui/play_bots_chat.cpp
    game/src/ui/play_bots_view.cpp
    game/src/ui/play_items_admin.cpp
    game/src/ui/play_items_admin_edit.cpp
    game/src/ui/play_items_backpack.cpp
    game/src/ui/play_items_backpack_helpers.cpp
    game/src/ui/play_items_backpack_state.cpp
    game/src/ui/play_items_showcase.cpp
    game/src/ui/play_player_table.cpp
    game/src/ui/play_server_panels.cpp
    game/src/ui/play_server_modals.cpp
    game/src/ui/play_stage.cpp
    game/src/ui/play_status.cpp
    game/src/ui/play_timeline_caption.cpp
    game/src/ui/play_timeline_meter.cpp
    game/src/ui/play_view.cpp
    game/src/ui/play_view_hud.cpp
    game/src/ui/play_view_script_window.cpp
    game/src/ui/play_view_stage.cpp
    game/src/ui/role_select.cpp
    game/src/ui/role_select_page.cpp
    game/src/ui/room_count.cpp
    game/src/ui/scene_edit.cpp
    game/src/ui/scene_edit_adjacent.cpp
    game/src/ui/scene_edit_host.cpp
    game/src/ui/scene_edit_layout.cpp
    game/src/ui/scene_edit_page.cpp
    game/src/ui/scene_adjacency.cpp
    game/src/ui/scene_adjacent_panel.cpp
    game/src/ui/screen_host.cpp
    game/src/ui/script_actor_cards.cpp
    game/src/ui/script_add_dialog.cpp
    game/src/ui/script_asset_paths.cpp
    game/src/ui/script_assets.cpp
    game/src/ui/script_bar_controls.cpp
    game/src/ui/script_cast.cpp
    game/src/ui/script_edit.cpp
    game/src/ui/script_edit_actions.cpp
    game/src/ui/script_edit_panels.cpp
    game/src/ui/script_edit_bars.cpp
    game/src/ui/script_edit_chrome.cpp
    game/src/ui/script_edit_chrome_dropdown.cpp
    game/src/ui/script_edit_columns.cpp
    game/src/ui/script_edit_columns_actors.cpp
    game/src/ui/script_edit_document.cpp
    game/src/ui/script_edit_dialogue.cpp
    game/src/ui/script_edit_preview.cpp
    game/src/ui/script_edit_preview_flow.cpp
    game/src/ui/script_edit_preview_line.cpp
    game/src/ui/script_edit_text_area.cpp
    game/src/ui/script_edit_stage.cpp
    game/src/ui/script_edit_stage_draw.cpp
    game/src/ui/script_edit_stage_flow.cpp
    game/src/ui/script_edit_voice_actions.cpp
    game/src/ui/script_edit_voice_decoders.cpp
    game/src/ui/script_edit_voice_preview.cpp
    game/src/ui/script_editor_host.cpp
    game/src/ui/script_flow.cpp
    game/src/ui/script_list.cpp
    game/src/ui/script_list_modals.cpp
    game/src/ui/script_list_page.cpp
    game/src/ui/script_modal.cpp
    game/src/ui/script_name_dialog.cpp
    game/src/ui/script_props_column.cpp
    game/src/ui/script_stage_actor_sync.cpp
    game/src/ui/script_voice.cpp
    game/src/ui/script_voice_batch.cpp
    game/src/ui/script_voice_worker.cpp
    game/src/ui/script_voice_panel.cpp
    game/src/ui/script_voice_panel_view.cpp
    game/src/ui/script_voice_rules.cpp
    game/src/ui/script_work_host.cpp
    game/src/ui/server_address_dialog.cpp
    game/src/ui/server_list_page.cpp
    game/src/ui/server_panel.cpp
    game/src/ui/server_rows.cpp
    game/src/ui/stage_sprite_layout.cpp
    game/src/ui/text_shadow.cpp
    game/src/ui/thumbnail_reveal.cpp
    game/src/ui/version_badge.cpp
    game/src/ui/voice_completion_queue.cpp
    game/src/ui/voice_job_runner.cpp
    game/src/ui/screen.cpp
    game/src/ui/screen_asset_lifecycle.cpp
    game/src/ui/screen_assets.cpp
    game/src/ui/state.cpp
    game/src/ui/script_export.cpp
    game/src/ui/script_export_status_text.cpp
    game/src/ui/script_export_dialog.cpp
    game/src/ui/script_export_option_labels.cpp
    game/src/ui/script_export_progress.cpp
    game/src/ui/script_export_progress_dialog.cpp
    game/src/ui/settings.cpp
    game/src/ui/settings_page.cpp
    game/src/ui/stage_image_resolver.cpp
    game/src/ui/voice_preview.cpp
    game/src/video/encoder_worker.cpp
    game/src/video/export_advance.cpp
    game/src/video/export_capture.cpp
    game/src/video/export_job.cpp
    game/src/video/export_snapshot.cpp
    game/src/video/export_teardown.cpp
    game/src/video/export_timeline.cpp
    game/src/video/export_timeline_walk.cpp
    game/src/video/pcm_block_reader.cpp
    game/src/video/soundtrack_mixer.cpp
    game/src/video/soundtrack_renderer.cpp
    game/src/video/view_swap.cpp
    ${MANOTETE_GAME_GENERATED_SOURCES})

add_library(manotete_game STATIC ${MANOTETE_GAME_SOURCES})

target_include_directories(
    manotete_game
    PUBLIC ${PROJECT_SOURCE_DIR}/game/include
    PRIVATE ${CMAKE_BINARY_DIR}/generated)

add_dependencies(manotete_game manotete_locales manotete_licenses
                 manotete_github_icon)

target_link_libraries(manotete_game PUBLIC manotete_engine)

manotete_configure_target(manotete_game)

set(MANOTETE_DESKTOP_SOURCES
    apps/desktop/src/application.cpp apps/desktop/src/command_line_parser.cpp
    apps/desktop/src/console_host.cpp apps/desktop/src/launcher.cpp
    apps/desktop/src/main.cpp)

if(ANDROID)
    add_library(main SHARED ${MANOTETE_DESKTOP_SOURCES}
                            apps/desktop/src/android_asset_extractor.cpp)

    target_link_libraries(main PRIVATE manotete_game)

    target_include_directories(
        main PRIVATE ${PROJECT_SOURCE_DIR}/apps/desktop/include)

    manotete_configure_target(main)

    set_target_properties(main PROPERTIES LIBRARY_OUTPUT_DIRECTORY
                                          "${CMAKE_BINARY_DIR}/obj")
else()
    if(WIN32)
        enable_language(RC)

        set(MANOTETE_RC_ICON "${PROJECT_SOURCE_DIR}/assets/icons/manotete.ico")

        set(MANOTETE_VERSION_TUPLE
            "${PROJECT_VERSION_MAJOR},${PROJECT_VERSION_MINOR},${PROJECT_VERSION_PATCH},0"
        )

        # VERSIONINFO stays in sync with the single project() version; the icon
        # path is absolute because the rendered .rc lives in the build tree.
        configure_file("${PROJECT_SOURCE_DIR}/apps/desktop/manotete.rc.in"
                       "${CMAKE_BINARY_DIR}/generated/manotete.rc" @ONLY)

        set(MANOTETE_DESKTOP_RESOURCES
            "${CMAKE_BINARY_DIR}/generated/manotete.rc")
    endif()
    add_executable(manotete ${MANOTETE_DESKTOP_SOURCES}
                            ${MANOTETE_DESKTOP_RESOURCES})

    target_link_libraries(manotete PRIVATE manotete_game)

    target_include_directories(
        manotete PRIVATE ${PROJECT_SOURCE_DIR}/apps/desktop/include)

    if(WIN32)
        set_target_properties(manotete PROPERTIES WIN32_EXECUTABLE TRUE)
    endif()
    manotete_configure_target(manotete)
    manotete_dist_configure_target(manotete)
endif()

if(MANOTETE_BUILD_INFERENCE)
    include(cmake/InferenceShaders.cmake)

    set(MANOTETE_INFERENCE_CORE_SOURCES
        inference/src/cancel.cpp
        inference/src/cancel_registry.cpp
        inference/src/cancel_scope.cpp
        inference/src/gpu/cache.cpp
        inference/src/gpu/cache_store.cpp
        inference/src/gpu/device.cpp
        inference/src/gpu/env_reader.cpp
        inference/src/gpu/kernel_cache.cpp
        inference/src/gpu/shader.cpp
        inference/src/gpu/vram.cpp
        inference/src/log_sink.cpp
        inference/src/model/file_closer.cpp
        inference/src/model/gguf.cpp
        inference/src/model/gguf_state.cpp
        inference/src/model/weights.cpp
        inference/src/session.cpp
        inference/src/ops/attention.cpp
        inference/src/ops/dequantizer.cpp
        inference/src/ops/gemm_kernel.cpp
        inference/src/ops/linear_solver.cpp
        inference/src/ops/matmul.cpp
        inference/src/ops/quant.cpp
        inference/src/ops/rope.cpp
        inference/src/ops/sampler.cpp
        inference/src/ops/tensor.cpp
        inference/src/ops/tensor_view.cpp
        inference/src/ops/weights.cpp
        inference/src/text/bpe_vocab.cpp
        inference/src/text/chunk_list.cpp
        inference/src/text/pretokenize.cpp
        inference/src/text/pretokenizer.cpp
        inference/src/text/tokenizer.cpp
        inference/src/text/unicode.cpp
        inference/src/text/unicode_data.cpp
        inference/src/text/vocab_state.cpp
        inference/src/translate/gpu_kernel_shapes.cpp
        inference/src/translate/gpu_layer_executor.cpp
        inference/src/translate/gpu_pipeline_state.cpp
        inference/src/translate/model.cpp
        inference/src/translate/model_state.cpp)

    if(WIN32)
        list(
            APPEND
            MANOTETE_INFERENCE_CORE_SOURCES
            inference/src/gpu/backend_d3d11.cpp
            inference/src/gpu/d3d11_backend.cpp
            inference/src/gpu/dxgi_common.cpp)
    else()
        list(
            APPEND
            MANOTETE_INFERENCE_CORE_SOURCES
            inference/src/gpu/backend_gl.cpp
            inference/src/gpu/egl_display_registry.cpp
            inference/src/gpu/gl_api.cpp
            inference/src/gpu/gl_backend.cpp)
    endif()
    add_library(manotete_inference_core STATIC
                ${MANOTETE_INFERENCE_CORE_SOURCES})

    add_dependencies(manotete_inference_core manotete_inference_shaders)

    target_include_directories(
        manotete_inference_core PRIVATE ${PROJECT_SOURCE_DIR}/inference/include
                                        ${MANOTETE_INFERENCE_GENERATED_DIR})

    if(WIN32)
        target_link_libraries(manotete_inference_core PRIVATE d3d11 dxgi)
    else()
        find_package(OpenGL REQUIRED COMPONENTS OpenGL EGL)

        target_link_libraries(manotete_inference_core PRIVATE OpenGL::OpenGL
                                                              OpenGL::EGL)
    endif()
    set_target_properties(manotete_inference_core
                          PROPERTIES POSITION_INDEPENDENT_CODE ON)

    manotete_configure_target(manotete_inference_core)

    add_library(
        manotete_inference SHARED
        inference/src/api.cpp inference/src/api_translation.cpp
        ${MANOTETE_INFERENCE_GENERATED_HEADERS})

    add_dependencies(manotete_inference manotete_inference_shaders)

    target_include_directories(
        manotete_inference PRIVATE ${PROJECT_SOURCE_DIR}/inference/include
                                   ${MANOTETE_INFERENCE_GENERATED_DIR})

    target_link_libraries(manotete_inference PRIVATE manotete_inference_core)

    set_target_properties(manotete_inference
                          PROPERTIES POSITION_INDEPENDENT_CODE ON)

    manotete_configure_target(manotete_inference)
    manotete_dist_configure_target(manotete_inference)

    add_dependencies(manotete manotete_inference)

    add_custom_command(
        TARGET manotete
        POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${MANOTETE_DIST_DIR}/models"
        COMMAND
            ${CMAKE_COMMAND} -E copy_directory
            "${PROJECT_SOURCE_DIR}/assets/models" "${MANOTETE_DIST_DIR}/models"
        VERBATIM)
endif()

if(MANOTETE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
