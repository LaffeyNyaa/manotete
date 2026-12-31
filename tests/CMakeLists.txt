add_executable(
    mano_tests
    src/main.c
    src/harness.c
    src/test_registry.c
    src/test_bytes.c
    src/test_sha256.c
    src/test_base64.c
    src/test_utf8.c
    src/test_anim.c
    src/test_format.c
    src/test_json.c
    src/test_log.c
    src/test_threads.c
    src/test_i18n.c
    src/test_digest_memo.c
    src/test_video.c
    src/test_game_text.c
    src/test_game_about.c
    src/test_game_item.c
    src/test_bots.c
    src/test_media_image.c
    src/test_media_audio.c
    src/test_online.c
    src/test_gpu_gl.c
    src/test_inference_bridge.c
    src/test_text_layout.c
    src/test_font_bake.c
    src/test_game_ui.c)

target_include_directories(
    mano_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include
                       ${PROJECT_SOURCE_DIR}/inference/include)

target_link_libraries(mano_tests PRIVATE mano_core mano_engine mano_game)

mano_configure_target(mano_tests)

set_target_properties(mano_tests PROPERTIES INTERPROCEDURAL_OPTIMIZATION FALSE)

# Each registered case is one CTest entry; the list is the single source of
# truth for both the binary and the registration below.
set(MANO_TEST_CASES
    bytes_round_trip
    fnv1a_hash
    sha256_vectors
    base64_round_trip
    utf8_codecs
    anim_curves
    format_placeholders
    json_round_trip
    log
    threads
    i18n
    digest_memo
    video
    game_text
    game_about
    game_item
    bots
    media_image
    media_audio
    online
    gpu_gl
    inference_bridge
    text_layout
    font_bake
    game_ui)

foreach(test_case ${MANO_TEST_CASES})
    add_test(NAME mano_${test_case} COMMAND mano_tests ${test_case})
endforeach()
