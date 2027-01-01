#include <stddef.h>

#include "manotete/tests/test_harness.h"

void mano_tests_bytes_round_trip(void);
void mano_tests_fnv1a_hash(void);
void mano_tests_sha256_vectors(void);
void mano_tests_base64_round_trip(void);
void mano_tests_utf8_codecs(void);
void mano_tests_anim_curves(void);
void mano_tests_format_placeholders(void);
void mano_tests_json_round_trip(void);
void mano_tests_log(void);
void mano_tests_threads(void);
void mano_tests_i18n(void);
void mano_tests_digest_memo(void);
void mano_tests_video(void);
void mano_tests_game_text(void);
void mano_tests_game_about(void);
void mano_tests_game_item(void);
void mano_tests_bots(void);
void mano_tests_media_image(void);
void mano_tests_media_audio(void);
void mano_tests_online(void);
void mano_tests_gpu_gl(void);
void mano_tests_inference_bridge(void);
void mano_tests_text_layout(void);
void mano_tests_font_bake(void);
void mano_tests_game_ui(void);
void mano_tests_resampler_compare(void);
void mano_tests_net_wire(void);
void mano_tests_net_fragment_reassembly(void);
void mano_tests_net_retransmit(void);
void mano_tests_net_out_of_order(void);
void mano_tests_net_backpressure(void);
void mano_tests_net_unreliable(void);

const mano_tests_case_t mano_tests_cases[] = {
    {"bytes_round_trip", mano_tests_bytes_round_trip},
    {"fnv1a_hash", mano_tests_fnv1a_hash},
    {"sha256_vectors", mano_tests_sha256_vectors},
    {"base64_round_trip", mano_tests_base64_round_trip},
    {"utf8_codecs", mano_tests_utf8_codecs},
    {"anim_curves", mano_tests_anim_curves},
    {"format_placeholders", mano_tests_format_placeholders},
    {"json_round_trip", mano_tests_json_round_trip},
    {"log", mano_tests_log},
    {"threads", mano_tests_threads},
    {"i18n", mano_tests_i18n},
    {"digest_memo", mano_tests_digest_memo},
    {"video", mano_tests_video},
    {"game_text", mano_tests_game_text},
    {"game_about", mano_tests_game_about},
    {"game_item", mano_tests_game_item},
    {"bots", mano_tests_bots},
    {"media_image", mano_tests_media_image},
    {"media_audio", mano_tests_media_audio},
    {"online", mano_tests_online},
    {"gpu_gl", mano_tests_gpu_gl},
    {"inference_bridge", mano_tests_inference_bridge},
    {"text_layout", mano_tests_text_layout},
    {"font_bake", mano_tests_font_bake},
    {"game_ui", mano_tests_game_ui},
    {"resampler_compare", mano_tests_resampler_compare},
    {"net_wire", mano_tests_net_wire},
    {"net_fragment_reassembly", mano_tests_net_fragment_reassembly},
    {"net_retransmit", mano_tests_net_retransmit},
    {"net_out_of_order", mano_tests_net_out_of_order},
    {"net_backpressure", mano_tests_net_backpressure},
    {"net_unreliable", mano_tests_net_unreliable},
};

const size_t mano_tests_case_count =
    sizeof(mano_tests_cases) / sizeof(mano_tests_cases[0]);
