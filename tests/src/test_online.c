#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/online/base64.h"
#include "manotete/engine/online/chat.h"
#include "manotete/engine/online/chat_parser.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/online/fishaudio.h"
#include "manotete/engine/online/http.h"
#include "manotete/engine/online/pcm.h"
#include "manotete/engine/online/sse.h"
#include "manotete/tests/test_harness.h"

static void check_base64_and_pcm(void) {
    const mano_bytes_result_t decoded =
        mano_online_base64_decode("TWFub3RldGU=", 12U);

    MANO_REQUIRE(decoded.status == MANO_OK);
    MANO_CHECK_EQ_UINT(8U, decoded.size);
    MANO_CHECK(memcmp(decoded.data, "Manotete", 8U) == 0);
    free(decoded.data);

    const mano_text_result_t encoded =
        mano_online_base64_encode((const uint8_t *)"Manotete", 8U);

    MANO_REQUIRE(encoded.status == MANO_OK);
    MANO_CHECK_EQ_STR("TWFub3RldGU=", encoded.text);
    free(encoded.text);

    mano_pcm16_state_t *pcm = mano_pcm16_state_create();
    mano_pcm16_samples_t samples = {0};
    MANO_REQUIRE(pcm != NULL);

    const uint8_t first[] = {0x10U, 0x20U, 0x30U};
    const uint8_t second[] = {0x40U, 0x01U, 0x00U};

    MANO_CHECK_EQ_INT(
        MANO_OK, mano_pcm16_state_feed(pcm, first, sizeof(first), &samples));

    MANO_CHECK_EQ_UINT(1U, samples.count);
    MANO_CHECK(mano_pcm16_state_has_pending(pcm));

    MANO_CHECK_EQ_INT(
        MANO_OK, mano_pcm16_state_feed(pcm, second, sizeof(second), &samples));

    MANO_CHECK_EQ_UINT(2U, samples.count);
    MANO_CHECK_EQ_INT(0x4030, samples.items[0]);
    MANO_CHECK_EQ_INT(0x0001, samples.items[1]);
    MANO_CHECK(!mano_pcm16_state_has_pending(pcm));
    mano_pcm16_samples_destroy(&samples);
    mano_pcm16_state_destroy(pcm);
}

static void check_sse(void) {
    const char *stream = "event: audio\r\ndata: one\r\ndata: two\r\n\r\n";
    mano_sse_decoder_t *decoder = mano_sse_decoder_create();
    mano_sse_events_t events = {0};
    MANO_REQUIRE(decoder != NULL);

    MANO_CHECK_EQ_INT(MANO_OK, mano_sse_decoder_feed(decoder, stream,
                                                     strlen(stream), &events));

    MANO_CHECK_EQ_UINT(1U, events.count);
    MANO_CHECK_EQ_STR("audio", events.items[0].event);
    MANO_CHECK_EQ_STR("one\ntwo", events.items[0].data);
    MANO_CHECK(!mano_sse_decoder_overflowed(decoder));
    mano_sse_events_destroy(&events);
    mano_sse_decoder_destroy(decoder);
}

static void check_chat(void) {
    mano_chat_options_t options = mano_chat_options_default();
    options.model = "m";
    options.model_size = 1U;
    options.thinking_budget = 64U;

    const mano_chat_message_t message = {
        .role = "user",
        .role_size = 4U,
        .content = "hi",
        .content_size = 2U,
    };

    const mano_text_result_t body =
        mano_chat_request_body(&options, &message, 1U, NULL, 0U);

    MANO_REQUIRE(body.status == MANO_OK);

    MANO_CHECK_EQ_STR("{\"model\":\"m\",\"messages\":[{\"role\":\"user\","
                      "\"content\":\"hi\"}],"
                      "\"enable_thinking\":true,\"thinking_budget\":64}",
                      body.text);

    free(body.text);

    const char *response =
        "{\"choices\":[{\"finish_reason\":\"stop\",\"message\":{\"content\":"
        "\"ok\",\"reasoning_content\":\"why\"}}],\"usage\":{\"prompt_tokens\":"
        "3,\"completion_tokens\":1,\"total_tokens\":4}}";

    mano_chat_parse_result_t parsed =
        mano_chat_parse(response, strlen(response));

    MANO_CHECK_EQ_INT(MANO_OK, parsed.status);
    MANO_CHECK_EQ_STR("ok", parsed.completion.content);
    MANO_CHECK_EQ_STR("why", parsed.completion.reasoning);
    MANO_CHECK_EQ_UINT(4U, parsed.completion.usage.total_tokens);
    mano_chat_parse_result_destroy(&parsed);

    const char *bad = "{\"choices\":[]}";
    parsed = mano_chat_parse(bad, strlen(bad));
    MANO_CHECK_EQ_INT(MANO_ERR_PARSE, parsed.status);
    MANO_CHECK(parsed.error != NULL);
    mano_chat_parse_result_destroy(&parsed);
}

static void check_requests(void) {
    const mano_dashscope_speech_t speech = {"k", 1U, "m",  1U, "hello", 5U,
                                            "v", 1U, "zh", 2U, "calm",  4U};

    mano_http_request_result_t request = mano_dashscope_tts_request(&speech);
    MANO_REQUIRE(request.status == MANO_OK);

    MANO_CHECK_EQ_STR(
        "{\"model\":\"m\",\"input\":{\"text\":\"hello\",\"voice\":\"v\","
        "\"format\":\"pcm\",\"sample_rate\":48000,\"volume\":100,"
        "\"instruction\":\"calm\",\"language_hints\":[\"zh\"]}}",
        request.request.body);

    MANO_CHECK_EQ_INT(30L, request.request.stall_timeout_seconds);
    mano_http_request_destroy(&request.request);

    const mano_fishaudio_speech_t fish = {"k",  1U, "s3-pro", 6U,
                                          "hi", 2U, "ref",    3U};

    mano_http_request_result_t fish_request = mano_fishaudio_tts_request(&fish);
    MANO_REQUIRE(fish_request.status == MANO_OK);

    MANO_CHECK_EQ_STR(
        "{\"text\":\"hi\",\"reference_id\":\"ref\",\"format\":\"pcm\","
        "\"sample_rate\":44100,\"latency\":\"balanced\"}",
        fish_request.request.body);

    mano_http_request_destroy(&fish_request.request);

    const mano_http_response_t audio = {200L, "Audio/PCM; rate=44100", 21U};
    MANO_CHECK(mano_fishaudio_audio_response(&audio));
    const mano_http_response_t error = {200L, "application/json", 16U};
    MANO_CHECK(!mano_fishaudio_audio_response(&error));
    MANO_CHECK(!mano_fishaudio_audio_response(NULL));
}

void mano_tests_online(void) {
    check_base64_and_pcm();
    check_sse();
    check_chat();
    check_requests();
}
