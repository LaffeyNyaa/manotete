find_package(Catch2 CONFIG REQUIRED)

add_executable(
    manotete_tests
    src/main.cpp
    src/test_about_document.cpp
    src/test_base64.cpp
    src/test_anim.cpp
    src/test_bot_sanitize.cpp
    src/test_bot_brain.cpp
    src/test_bot_context.cpp
    src/test_bot_items.cpp
    src/test_bots.cpp
    src/test_bytes.cpp
    src/test_chat.cpp
    src/test_close_layers.cpp
    src/test_dashscope.cpp
    src/test_data_tables.cpp
    src/test_data.cpp
    src/test_data_format.cpp
    src/test_data_io.cpp
    src/test_data_migration.cpp
    src/test_data_names.cpp
    src/test_data_package.cpp
    src/test_deflate.cpp
    src/test_digest_memo.cpp
    src/test_editor_input.cpp
    src/test_entity_paths.cpp
    src/test_file.cpp
    src/test_failure_queue.cpp
    src/test_files.cpp
    src/test_fishaudio.cpp
    src/test_fnv1a.cpp
    src/test_font_bake_cache.cpp
    src/test_http.cpp
    src/test_i18n.cpp
    src/test_inference_log.cpp
    src/test_item.cpp
    src/test_json_fields.cpp
    src/test_layers.cpp
    src/test_locales.cpp
    src/test_log.cpp
    src/test_map_floor.cpp
    src/test_map_links.cpp
    src/test_menu_scene_choice.cpp
    src/test_music.cpp
    src/test_music_audio.cpp
    src/test_moderation.cpp
    src/test_online_models.cpp
    src/test_online_voice.cpp
    src/test_package_json.cpp
    src/test_package_parts.cpp
    src/test_playback_derive.cpp
    src/test_pref_migration.cpp
    src/test_protocol.cpp
    src/test_protocol_wire.cpp
    src/test_recording.cpp
    src/test_recording_event.cpp
    src/test_recording_item.cpp
    src/test_recording_journal.cpp
    src/test_recording_package.cpp
    src/test_recording_library.cpp
    src/test_recording_replay.cpp
    src/test_resource_store.cpp
    src/test_room_notices.cpp
    src/test_room_people.cpp
    src/test_room_bots.cpp
    src/test_room_history.cpp
    src/test_room_items.cpp
    src/test_room_text.cpp
    src/test_sdf_field.cpp
    src/test_scene_adjacency.cpp
    src/test_scene_echo.cpp
    src/test_script_model.cpp
    src/test_script_package.cpp
    src/test_script_snapshot.cpp
    src/test_script_voice_generation.cpp
    src/test_server_address.cpp
    src/test_server_memory.cpp
    src/test_server_order.cpp
    src/test_settings.cpp
    src/test_sha256.cpp
    src/test_sse.cpp
    src/test_stage_layout.cpp
    src/test_stage_sprite_box.cpp
    src/test_task.cpp
    src/test_temp_dir.cpp
    src/test_text.cpp
    src/test_text_area_fixture.cpp
    src/test_text_area_keys.cpp
    src/test_text_area_mapping.cpp
    src/test_text_area_session.cpp
    src/test_text_layout.cpp
    src/test_text_rasterizer.cpp
    src/test_ui_dialogs.cpp
    src/test_ui_scale_policy.cpp
    src/test_ui_scroll_metrics.cpp
    src/test_ui_state_colors.cpp
    src/test_ui_text_layout.cpp
    src/test_ui_touch.cpp
    src/test_ui_widgets.cpp
    src/test_utf8.cpp
    src/test_video_timeline.cpp
    src/test_voice_gains.cpp
    src/test_voice_normalize.cpp
    src/test_voice_reverb.cpp
    src/test_voice_rules.cpp
    src/test_wait.cpp
    src/test_wall_clock.cpp
    src/test_yuv420.cpp)

target_include_directories(
    manotete_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include
                           ${PROJECT_SOURCE_DIR}/inference/include)

manotete_silence_crt_deprecation(src/test_online_voice.cpp)

target_link_libraries(manotete_tests PRIVATE manotete_engine manotete_game
                                             Catch2::Catch2)

manotete_configure_target(manotete_tests)

set_target_properties(manotete_tests PROPERTIES INTERPROCEDURAL_OPTIMIZATION
                                                FALSE)

add_test(NAME manotete_tests COMMAND manotete_tests --order decl)
