cmake_minimum_required(VERSION 3.24)

project(
    manotete
    VERSION 0.2.0
    LANGUAGES C CXX)

add_compile_definitions(MANO_PROJECT_VERSION="${PROJECT_VERSION}")

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")

include(cmake/ManoCompiler.cmake)
include(cmake/ManoDist.cmake)
include(cmake/ManoShaders.cmake)

# Embed the localized text tables under assets/locales/ into a generated header
# of key constants and one text table per language.
set(MANO_LOCALES_DIR "${PROJECT_SOURCE_DIR}/assets/locales")

file(GLOB_RECURSE MANO_LOCALES_SOURCES CONFIGURE_DEPENDS
     "${MANO_LOCALES_DIR}/*.json")

set(MANO_LOCALES_HEADER "${MANO_ENGINE_GENERATED_DIR}/locales_embedded.h")

add_custom_command(
    OUTPUT "${MANO_LOCALES_HEADER}"
    COMMAND
        "${CMAKE_COMMAND}" -P
        "${PROJECT_SOURCE_DIR}/cmake/ManoEmbedLocales.cmake"
        "${MANO_LOCALES_HEADER}" "mano::engine::i18n" "en"
        ${MANO_LOCALES_SOURCES}
    DEPENDS ${MANO_LOCALES_SOURCES}
            "${PROJECT_SOURCE_DIR}/cmake/ManoEmbedLocales.cmake"
    COMMENT "Embedding localized text"
    VERBATIM)

add_custom_target(mano_locales DEPENDS "${MANO_LOCALES_HEADER}")

# Embed the window icon under assets/icons/ into a generated header.
set(MANO_ICON_SOURCE "${PROJECT_SOURCE_DIR}/assets/icons/window_256.png")
set(MANO_ICON_HEADER "${MANO_ENGINE_GENERATED_DIR}/icon_embedded.h")

add_custom_command(
    OUTPUT "${MANO_ICON_HEADER}"
    COMMAND
        "${CMAKE_COMMAND}" -P
        "${PROJECT_SOURCE_DIR}/cmake/ManoEmbedBinary.cmake"
        "${MANO_ICON_HEADER}" "mano::engine::platform" "_png"
        "${MANO_ICON_SOURCE}"
    DEPENDS "${MANO_ICON_SOURCE}"
            "${PROJECT_SOURCE_DIR}/cmake/ManoEmbedBinary.cmake"
    COMMENT "Embedding window icon"
    VERBATIM)

add_custom_target(mano_icon DEPENDS "${MANO_ICON_HEADER}")

list(APPEND MANO_ENGINE_GENERATED_HEADERS "${MANO_ICON_HEADER}")

# The About screen is the license notice every distribution relies on, so its
# texts — the licenses and the source offer — are compiled in instead of being
# read from a path that differs between desktop and Android.
set(MANO_LICENSE_HEADER
    "${CMAKE_BINARY_DIR}/generated/mano/game/about/licenses_embedded.h")

file(GLOB_RECURSE MANO_LICENSE_TEXTS CONFIGURE_DEPENDS
     "${PROJECT_SOURCE_DIR}/licenses/*.txt")

list(PREPEND MANO_LICENSE_TEXTS "${PROJECT_SOURCE_DIR}/LICENSE.txt")
list(APPEND MANO_LICENSE_TEXTS "${PROJECT_SOURCE_DIR}/SOURCE_OFFER.md")

add_custom_command(
    OUTPUT "${MANO_LICENSE_HEADER}"
    COMMAND
        "${CMAKE_COMMAND}" -P
        "${PROJECT_SOURCE_DIR}/cmake/ManoEmbedLicenses.cmake"
        "${MANO_LICENSE_HEADER}" ${MANO_LICENSE_TEXTS}
    DEPENDS ${MANO_LICENSE_TEXTS}
            "${PROJECT_SOURCE_DIR}/cmake/ManoEmbedLicenses.cmake"
    COMMENT "Embedding About texts"
    VERBATIM)

add_custom_target(mano_licenses DEPENDS "${MANO_LICENSE_HEADER}")

# Embed the official Octicon used by the menu's repository link.
set(MANO_GITHUB_ICON_SOURCE "${PROJECT_SOURCE_DIR}/assets/icons/github.webp")

set(MANO_GITHUB_ICON_HEADER
    "${CMAKE_BINARY_DIR}/generated/mano/game/ui/github_icon_embedded.h")

add_custom_command(
    OUTPUT "${MANO_GITHUB_ICON_HEADER}"
    COMMAND
        "${CMAKE_COMMAND}" -P
        "${PROJECT_SOURCE_DIR}/cmake/ManoEmbedBinary.cmake"
        "${MANO_GITHUB_ICON_HEADER}" "mano::game::ui" "_webp"
        "${MANO_GITHUB_ICON_SOURCE}"
    DEPENDS "${MANO_GITHUB_ICON_SOURCE}"
            "${PROJECT_SOURCE_DIR}/cmake/ManoEmbedBinary.cmake"
    COMMENT "Embedding repository icon"
    VERBATIM)

add_custom_target(mano_github_icon DEPENDS "${MANO_GITHUB_ICON_HEADER}")

option(MANO_BUILD_INFERENCE "Build the local speech synthesis module" OFF)

if(ANDROID)
    set(MANO_BUILD_INFERENCE OFF)
endif()

option(MANO_BUILD_TESTS "Build the Catch2 test suite" ON)

if(ANDROID)
    set(MANO_BUILD_TESTS OFF)
endif()

find_package(SDL3 CONFIG REQUIRED)
find_package(freetype CONFIG REQUIRED)
find_package(WebP CONFIG REQUIRED)
find_package(nlohmann_json CONFIG REQUIRED)
find_package(CURL CONFIG REQUIRED)
find_package(unofficial-enet CONFIG REQUIRED)
find_package(mp3lame CONFIG REQUIRED)

# vcpkg's mp3lame config checks a misspelled variable, so it never advertises
# the debug library and a Debug build links the release CRT archives instead
# (LNK4098, then a mixed-CRT executable). Point the imported target at the debug
# archive it does ship.
if(TARGET mp3lame::mp3lame)
    get_target_property(MANO_MP3LAME_RELEASE mp3lame::mp3lame
                        IMPORTED_LOCATION_RELEASE)

    if(MANO_MP3LAME_RELEASE)
        string(REPLACE "/lib/" "/debug/lib/" MANO_MP3LAME_DEBUG
                       "${MANO_MP3LAME_RELEASE}")

        if(EXISTS "${MANO_MP3LAME_DEBUG}")
            set_target_properties(
                mp3lame::mp3lame PROPERTIES IMPORTED_LOCATION_DEBUG
                                            "${MANO_MP3LAME_DEBUG}")

            set_property(
                TARGET mp3lame::mp3lame
                APPEND
                PROPERTY IMPORTED_CONFIGURATIONS DEBUG)
        endif()
        unset(MANO_MP3LAME_DEBUG)
    endif()
    unset(MANO_MP3LAME_RELEASE)
endif()

if(TARGET mp3lame::mpghip)
    get_target_property(MANO_MPGHIP_RELEASE mp3lame::mpghip
                        IMPORTED_LOCATION_RELEASE)

    if(MANO_MPGHIP_RELEASE)
        string(REPLACE "/lib/" "/debug/lib/" MANO_MPGHIP_DEBUG
                       "${MANO_MPGHIP_RELEASE}")

        if(EXISTS "${MANO_MPGHIP_DEBUG}")
            set_target_properties(
                mp3lame::mpghip PROPERTIES IMPORTED_LOCATION_DEBUG
                                           "${MANO_MPGHIP_DEBUG}")

            set_property(
                TARGET mp3lame::mpghip
                APPEND
                PROPERTY IMPORTED_CONFIGURATIONS DEBUG)
        endif()
        unset(MANO_MPGHIP_DEBUG)
    endif()
    unset(MANO_MPGHIP_RELEASE)
endif()

find_package(Vorbis CONFIG REQUIRED)
find_package(ZLIB REQUIRED)
find_path(MINIMP3_INCLUDE_DIRS "minimp3/minimp3.h" REQUIRED)
find_path(MANO_STB_INCLUDE_DIR stb_image.h REQUIRED)

set(MANO_ENGINE_SOURCES
    engine/src/core/digest_memo.cpp
    engine/src/core/log.cpp
    engine/src/core/settings.cpp
    engine/src/core/sha256.cpp
    engine/src/core/task.cpp
    engine/src/platform/app.cpp
    engine/src/platform/archive.cpp
    engine/src/platform/archive_reader.cpp
    engine/src/platform/archive_writer.cpp
    engine/src/platform/file.cpp
    engine/src/platform/keyboard.cpp
    engine/src/platform/memory.cpp
    engine/src/platform/paths.cpp
    engine/src/network/host.cpp
    engine/src/online/base64.cpp
    engine/src/online/chat.cpp
    engine/src/online/dashscope.cpp
    engine/src/online/fishaudio.cpp
    engine/src/online/http.cpp
    engine/src/online/pcm.cpp
    engine/src/online/sse.cpp
    engine/src/online/tokenhub.cpp
    engine/src/media/audio.cpp
    engine/src/media/audio_decode.cpp
    engine/src/media/audio_format.cpp
    engine/src/media/audio_mix.cpp
    engine/src/media/audio_mp3.cpp
    engine/src/media/audio_music.cpp
    engine/src/media/audio_ogg.cpp
    engine/src/media/audio_pcm.cpp
    engine/src/media/audio_reverb.cpp
    engine/src/media/audio_voice.cpp
    engine/src/media/image.cpp
    engine/src/media/wav.cpp
    engine/src/gpu/renderer.cpp
    engine/src/gpu/shader_cache.cpp
    engine/src/i18n/locale.cpp
    engine/src/inference/bridge.cpp
    engine/src/inference/log_forward.cpp
    engine/src/ui/context.cpp
    engine/src/ui/draw_list.cpp
    engine/src/ui/font.cpp
    engine/src/ui/font_set.cpp
    engine/src/ui/scale_policy.cpp
    engine/src/ui/sdf_field.cpp
    engine/src/ui/splash_screen.cpp
    engine/src/ui/text_area_mapping.cpp
    engine/src/ui/text_atlas.cpp
    engine/src/ui/text_engine.cpp
    engine/src/ui/text_engine_glyphs.cpp
    engine/src/ui/text_engine_layout.cpp
    engine/src/ui/text_prebaker.cpp
    engine/src/ui/text_rasterizer.cpp
    engine/src/ui/text_unicode.cpp
    engine/src/ui/touch_input.cpp
    engine/src/ui/types.cpp
    engine/src/ui/widgets.cpp
    engine/src/ui/widgets_menu.cpp
    engine/src/ui/widgets_text.cpp
    engine/src/ui/widgets_text_area.cpp
    engine/src/video/encoder.cpp
    ${MANO_ENGINE_GENERATED_HEADERS})

if(WIN32)
    list(
        APPEND
        MANO_ENGINE_SOURCES
        engine/src/gpu/backend_d3d11.cpp
        engine/src/gpu/d3d11_capture.cpp
        engine/src/gpu/d3d11_output.cpp
        engine/src/gpu/d3d11_states.cpp
        engine/src/video/encoder_win.cpp)
else()
    list(APPEND MANO_ENGINE_SOURCES engine/src/gpu/gl_api.cpp
         engine/src/gpu/backend_gl.cpp)

    if(ANDROID)
        list(APPEND MANO_ENGINE_SOURCES engine/src/video/android_muxer.cpp
             engine/src/video/encoder_android.cpp)
    endif()
endif()

add_library(mano_engine STATIC ${MANO_ENGINE_SOURCES})
add_dependencies(mano_engine mano_engine_shaders mano_locales mano_icon)

target_include_directories(
    mano_engine
    PUBLIC ${PROJECT_SOURCE_DIR}/engine/include ${CMAKE_BINARY_DIR}/generated
    PRIVATE ${PROJECT_SOURCE_DIR}/inference/include ${MINIMP3_INCLUDE_DIRS}
            ${MANO_STB_INCLUDE_DIR})

target_link_libraries(
    mano_engine
    PUBLIC SDL3::SDL3 nlohmann_json::nlohmann_json
    PRIVATE freetype
            WebP::webp
            unofficial::enet::enet
            mp3lame::mp3lame
            Vorbis::vorbisfile
            Vorbis::vorbisenc
            CURL::libcurl
            ZLIB::ZLIB
            ${CMAKE_DL_LIBS})

if(WIN32)
    target_link_libraries(mano_engine PRIVATE ws2_32 d3d11 dxgi mfplat
                                              mfreadwrite mfuuid)
else()
    target_link_libraries(mano_engine PRIVATE m)

    if(ANDROID)
        target_link_libraries(mano_engine PRIVATE mediandk)
    endif()
endif()

mano_configure_target(mano_engine)

set(MANO_GAME_SOURCES
    game/src/about/document.cpp
    game/src/assets/cache.cpp
    game/src/assets/online_voice.cpp
    game/src/assets/voice.cpp
    game/src/assets/voice_pipeline.cpp
    game/src/assets/voiceprint_cache.cpp
    game/src/core/controller.cpp
    game/src/core/file_dialogs.cpp
    game/src/core/headless_import.cpp
    game/src/core/headless_server.cpp
    game/src/core/headless_state.cpp
    game/src/core/lobby_settings.cpp
    game/src/core/recording_flow.cpp
    game/src/core/screen_flow.cpp
    game/src/core/script_package_flow.cpp
    game/src/core/state.cpp
    game/src/data/entity_paths.cpp
    game/src/data/library_index.cpp
    game/src/data/migration.cpp
    game/src/data/model.cpp
    game/src/data/naming.cpp
    game/src/data/package.cpp
    game/src/data/package_export.cpp
    game/src/data/package_import.cpp
    game/src/data/rename.cpp
    game/src/data/script.cpp
    game/src/data/script_storage.cpp
    game/src/data/storage.cpp
    game/src/data/store.cpp
    game/src/editor/editor.cpp
    game/src/editor/import.cpp
    game/src/editor/package.cpp
    game/src/net/lobby.cpp
    game/src/net/moderation.cpp
    game/src/net/bot_brain.cpp
    game/src/net/resource_store.cpp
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
    game/src/net/server_broadcast.cpp
    game/src/net/server_handlers.cpp
    game/src/net/server_lobby.cpp
    game/src/net/server_memory.cpp
    game/src/net/server_music.cpp
    game/src/net/server_play.cpp
    game/src/net/server_resources.cpp
    game/src/net/server_roles.cpp
    game/src/net/server_script.cpp
    game/src/net/server_script_play.cpp
    game/src/net/server_uploads.cpp
    game/src/net/server_voice.cpp
    game/src/net/session.cpp
    game/src/net/session_bot.cpp
    game/src/net/session_boot.cpp
    game/src/net/session_commands.cpp
    game/src/net/session_load.cpp
    game/src/net/session_messages.cpp
    game/src/net/session_messages_room.cpp
    game/src/net/session_messages_voice.cpp
    game/src/net/session_net.cpp
    game/src/net/session_progress.cpp
    game/src/net/session_room.cpp
    game/src/net/session_script.cpp
    game/src/net/session_voice.cpp
    game/src/net/voice_prep.cpp
    game/src/play/music.cpp
    game/src/play/net_driver.cpp
    game/src/play/room.cpp
    game/src/recording/capture_journal.cpp
    game/src/recording/recorder.cpp
    game/src/recording/recorder_assets.cpp
    game/src/recording/paths.cpp
    game/src/recording/manifest.cpp
    game/src/recording/definition.cpp
    game/src/recording/event.cpp
    game/src/recording/journal.cpp
    game/src/recording/package.cpp
    game/src/recording/library.cpp
    game/src/recording/library_operations.cpp
    game/src/recording/library_scan.cpp
    game/src/recording/replay_state.cpp
    game/src/recording/playback.cpp
    game/src/recording/playback_audio.cpp
    game/src/recording/playback_decode.cpp
    game/src/recording/playback_history.cpp
    game/src/recording/playback_output.cpp
    game/src/recording/playback_timeline.cpp
    game/src/play/rules.cpp
    game/src/script/package.cpp
    game/src/ui/about.cpp
    game/src/ui/cards.cpp
    game/src/ui/card_lists.cpp
    game/src/ui/character_edit.cpp
    game/src/ui/character_edit_color.cpp
    game/src/ui/character_edit_dialogs.cpp
    game/src/ui/character_edit_expressions.cpp
    game/src/ui/character_edit_form.cpp
    game/src/ui/character_edit_presets.cpp
    game/src/ui/character_edit_terms.cpp
    game/src/ui/character_edit_voice.cpp
    game/src/ui/dialogue.cpp
    game/src/ui/drag_list.cpp
    game/src/ui/error_report.cpp
    game/src/ui/export_result.cpp
    game/src/ui/input_block.cpp
    game/src/ui/lobby.cpp
    game/src/ui/lobby_dialogs.cpp
    game/src/ui/lobby_list.cpp
    game/src/ui/lobby_loading.cpp
    game/src/ui/map_edit.cpp
    game/src/ui/map_edit_canvas.cpp
    game/src/ui/map_edit_overlays.cpp
    game/src/ui/map_link_raster.cpp
    game/src/ui/map_link_routing.cpp
    game/src/ui/map_links.cpp
    game/src/ui/map_music.cpp
    game/src/ui/menu.cpp
    game/src/ui/menu_background.cpp
    game/src/ui/menu_background_stage.cpp
    game/src/ui/menu_background_subtitle.cpp
    game/src/ui/menu_scene_choice.cpp
    game/src/ui/recording_manager.cpp
    game/src/ui/recording_manager_details.cpp
    game/src/ui/recording_manager_dialogs.cpp
    game/src/ui/recording_manager_list.cpp
    game/src/ui/new_game.cpp
    game/src/ui/new_game_roles.cpp
    game/src/ui/new_game_online.cpp
    game/src/ui/online_api_dialog.cpp
    game/src/ui/online_config_fields.cpp
    game/src/ui/online_models.cpp
    game/src/ui/online_config_window.cpp
    game/src/ui/online_voices_window.cpp
    game/src/ui/overlay.cpp
    game/src/ui/panel_block.cpp
    game/src/ui/play.cpp
    game/src/ui/play_dialog.cpp
    game/src/ui/play_menus.cpp
    game/src/ui/play_notices.cpp
    game/src/ui/play_options.cpp
    game/src/ui/play_panels.cpp
    game/src/ui/play_script_panel.cpp
    game/src/ui/play_bots.cpp
    game/src/ui/play_bots_chat.cpp
    game/src/ui/play_server_panels.cpp
    game/src/ui/play_stage.cpp
    game/src/ui/play_status.cpp
    game/src/ui/role_select.cpp
    game/src/ui/scene_edit.cpp
    game/src/ui/scene_edit_adjacent.cpp
    game/src/ui/script_assets.cpp
    game/src/ui/script_edit.cpp
    game/src/ui/script_edit_panels.cpp
    game/src/ui/script_edit_bars.cpp
    game/src/ui/script_edit_chrome.cpp
    game/src/ui/script_edit_columns.cpp
    game/src/ui/script_edit_document.cpp
    game/src/ui/script_edit_dialogue.cpp
    game/src/ui/script_edit_preview.cpp
    game/src/ui/script_edit_preview_line.cpp
    game/src/ui/script_edit_text_area.cpp
    game/src/ui/script_edit_stage.cpp
    game/src/ui/script_edit_stage_draw.cpp
    game/src/ui/script_edit_voice_actions.cpp
    game/src/ui/script_edit_voice_preview.cpp
    game/src/ui/script_flow.cpp
    game/src/ui/script_list.cpp
    game/src/ui/script_list_modals.cpp
    game/src/ui/script_modal.cpp
    game/src/ui/script_voice.cpp
    game/src/ui/script_voice_panel.cpp
    game/src/ui/script_voice_rules.cpp
    game/src/ui/screen.cpp
    game/src/ui/screen_assets.cpp
    game/src/ui/script_export.cpp
    game/src/ui/settings.cpp
    game/src/ui/voice_preview.cpp
    game/src/video/export.cpp
    game/src/video/export_advance.cpp
    game/src/video/export_audio.cpp
    game/src/video/export_capture.cpp
    game/src/video/export_encoder.cpp
    game/src/video/export_snapshot.cpp
    game/src/video/export_teardown.cpp
    game/src/video/export_timeline.cpp
    game/src/video/export_view_swap.cpp)

add_library(mano_game STATIC ${MANO_GAME_SOURCES})

target_include_directories(
    mano_game
    PUBLIC ${PROJECT_SOURCE_DIR}/game/include
    PRIVATE ${CMAKE_BINARY_DIR}/generated)

add_dependencies(mano_game mano_locales mano_licenses mano_github_icon)

target_link_libraries(mano_game PUBLIC mano_engine)

mano_configure_target(mano_game)

if(ANDROID)
    add_library(
        main SHARED
        apps/desktop/src/main.cpp
        apps/desktop/src/command_line.cpp
        apps/desktop/src/startup.cpp
        apps/desktop/src/android_assets.cpp
        apps/desktop/src/headless.cpp
        apps/desktop/src/windowed.cpp
        apps/desktop/src/loading_splash.cpp)

    target_link_libraries(main PRIVATE mano_game)

    target_include_directories(
        main PRIVATE ${PROJECT_SOURCE_DIR}/apps/desktop/include)

    mano_configure_target(main)

    set_target_properties(main PROPERTIES LIBRARY_OUTPUT_DIRECTORY
                                          "${CMAKE_BINARY_DIR}/obj")
else()
    if(WIN32)
        enable_language(RC)
        set(MANO_DESKTOP_RESOURCES apps/desktop/manotete.rc)
        set(MANO_DESKTOP_PLATFORM_SOURCES apps/desktop/src/console_attach.cpp)
    endif()
    add_executable(
        manotete
        apps/desktop/src/main.cpp
        apps/desktop/src/command_line.cpp
        apps/desktop/src/startup.cpp
        apps/desktop/src/headless.cpp
        apps/desktop/src/windowed.cpp
        apps/desktop/src/loading_splash.cpp
        ${MANO_DESKTOP_RESOURCES}
        ${MANO_DESKTOP_PLATFORM_SOURCES})

    target_link_libraries(manotete PRIVATE mano_game)

    target_include_directories(
        manotete PRIVATE ${PROJECT_SOURCE_DIR}/apps/desktop/include)

    if(WIN32)
        set_target_properties(manotete PROPERTIES WIN32_EXECUTABLE TRUE)
    endif()
    mano_configure_target(manotete)
    mano_dist_configure_target(manotete)
endif()

if(MANO_BUILD_INFERENCE)
    include(cmake/ManoInferenceShaders.cmake)

    set(MANO_INFERENCE_CORE_SOURCES
        inference/src/cancel.cpp
        inference/src/gpu/cache.cpp
        inference/src/gpu/device.cpp
        inference/src/gpu/kernel_cache.cpp
        inference/src/gpu/shader.cpp
        inference/src/gpu/vram.cpp
        inference/src/log.cpp
        inference/src/model/gguf.cpp
        inference/src/model/gguf_load.cpp
        inference/src/model/gguf_metadata.cpp
        inference/src/model/gguf_reader.cpp
        inference/src/model/gguf_tensor.cpp
        inference/src/model/weights.cpp
        inference/src/session.cpp
        inference/src/ops/attention.cpp
        inference/src/ops/conv1d.cpp
        inference/src/ops/matmul.cpp
        inference/src/ops/quant.cpp
        inference/src/ops/rope.cpp
        inference/src/ops/sampler.cpp
        inference/src/ops/tensor.cpp
        inference/src/ops/weights.cpp
        inference/src/text/bpe_vocab.cpp
        inference/src/text/pretokenize.cpp
        inference/src/text/tokenizer.cpp
        inference/src/text/unicode.cpp
        inference/src/text/unicode_data.cpp
        inference/src/text/vocab_decode.cpp
        inference/src/text/vocab_encode.cpp
        inference/src/text/vocab_load.cpp
        inference/src/translate/gpu_pipeline.cpp
        inference/src/translate/model.cpp
        inference/src/translate/model_forward.cpp
        inference/src/translate/model_load.cpp
        inference/src/translate/translator.cpp
        inference/src/tts/audio.cpp
        inference/src/tts/backbone.cpp
        inference/src/tts/code2wav.cpp
        inference/src/tts/code2wav_net.cpp
        inference/src/tts/gpu_backbone.cpp
        inference/src/tts/gpu_code2wav.cpp
        inference/src/tts/gpu_code2wav_load.cpp
        inference/src/tts/gpu_code2wav_net.cpp
        inference/src/tts/gpu_dispatch.cpp
        inference/src/tts/gpu_pipeline.cpp
        inference/src/tts/gpu_predictor.cpp
        inference/src/tts/model.cpp
        inference/src/tts/model_decoder.cpp
        inference/src/tts/model_mmproj.cpp
        inference/src/tts/model_predictor.cpp
        inference/src/tts/model_speaker.cpp
        inference/src/tts/predictor.cpp
        inference/src/tts/speaker_encoder.cpp
        inference/src/tts/synthesizer.cpp
        inference/src/tts/synthesizer_decode.cpp
        inference/src/tts/synthesizer_generate.cpp)

    if(WIN32)
        list(APPEND MANO_INFERENCE_CORE_SOURCES
             inference/src/gpu/backend_d3d11.cpp)
    else()
        list(
            APPEND MANO_INFERENCE_CORE_SOURCES inference/src/gpu/backend_gl.cpp
            inference/src/gpu/backend_gl_buffer.cpp
            inference/src/gpu/backend_gl_kernel.cpp)
    endif()
    add_library(mano_inference_core STATIC ${MANO_INFERENCE_CORE_SOURCES})
    add_dependencies(mano_inference_core mano_inference_shaders)

    target_include_directories(
        mano_inference_core PRIVATE ${PROJECT_SOURCE_DIR}/inference/include
                                    ${MANO_INFERENCE_GENERATED_DIR})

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
        inference/src/api.cpp inference/src/api_translation.cpp
        ${MANO_INFERENCE_GENERATED_HEADERS})

    add_dependencies(mano_inference mano_inference_shaders)

    target_include_directories(
        mano_inference PRIVATE ${PROJECT_SOURCE_DIR}/inference/include
                               ${MANO_INFERENCE_GENERATED_DIR})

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
