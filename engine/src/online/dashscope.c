#include "manotete/engine/online/dashscope.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/json_types.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/online/base64.h"
#include "manotete/engine/online/dashscope_json_reader.h"
#include "manotete/engine/online/dashscope_types.h"
#include "manotete/engine/online/http.h"
#include "manotete/engine/online/http_types.h"
#include "manotete/engine/online/json_writer.h"
#include "manotete/engine/online/online_providers.h"
#include "manotete/engine/online/pcm.h"
#include "manotete/engine/online/request.h"
#include "manotete/engine/online/request_types.h"
#include "manotete/engine/online/sse.h"
#include "manotete/engine/online/sse_types.h"
#include "manotete/engine/online/text_buffer.h"
#include "manotete/engine/platform/env.h"

// Speech output is requested as 48 kHz PCM at the loudest source level the API
// allows, so the downstream loudness normaliser needs far less gain.
static const uint32_t TTS_SAMPLE_RATE = 48000U;
static const uint32_t TTS_VOLUME = 100U;

// A streamed speech call outlives any total timeout, so a stall window shorter
// than the non-streaming default bounds a dead provider without cutting a long
// utterance short.
static const long TTS_STALL_TIMEOUT_SECONDS = 30L;

const char *const mano_dashscope_tts_model_ids[MANO_DASHSCOPE_TTS_MODEL_COUNT] =
    {
        MANO_DASHSCOPE_TTS_MODEL_ID,
        MANO_DASHSCOPE_TTS_FLASH_MODEL_ID,
        MANO_DASHSCOPE_TTS_ALT_MODEL_ID,
        MANO_DASHSCOPE_TTS_ALT_FLASH_MODEL_ID,
};

const char *const mano_dashscope_mt_model_ids[MANO_DASHSCOPE_MT_MODEL_COUNT] = {
    MANO_DASHSCOPE_MT_MODEL_ID,
    MANO_DASHSCOPE_MT_FLASH_MODEL_ID,
    MANO_DASHSCOPE_MT_LITE_MODEL_ID,
};

const char *const
    mano_dashscope_tts_language_hints[MANO_DASHSCOPE_TTS_LANGUAGE_HINT_COUNT] =
        {
            "zh", "en", "fr", "de", "ja", "ko", "ru",  "pt",
            "es", "it", "th", "id", "vi", "ms", "fil", "ar",
};

struct mano_dashscope_client {
    mano_http_client_t *http;
};

static bool borrowed_text_valid(const char *text, size_t size) {
    return text != NULL || size == 0U;
}

mano_text_result_t mano_resolve_api_key(mano_api_key_source_t source) {
    mano_text_result_t result = {0};

    if (!borrowed_text_valid(source.provider, source.provider_size) ||
        !borrowed_text_valid(source.key, source.key_size)) {
        result.status = MANO_ERR_INVALID;
        return result;
    }

    if (source.key_size != 0U) {
        result.text = mano_text_duplicate(source.key, source.key_size);
        result.status = result.text == NULL ? MANO_ERR_ALLOC : MANO_OK;
        return result;
    }

    const char *name = NULL;
    size_t name_size = 0U;

    if (mano_text_equals_literal(source.provider, source.provider_size,
                                 MANO_TOKENHUB_PROVIDER_ID)) {
        name = "TOKENHUB_API_KEY";
        name_size = 16U;
    } else if (mano_text_equals_literal(source.provider, source.provider_size,
                                        MANO_FISHAUDIO_PROVIDER_ID)) {
        name = "FISH_API_KEY";
        name_size = 12U;
    } else if (mano_text_equals_literal(source.provider, source.provider_size,
                                        MANO_DEEPSEEK_PROVIDER_ID)) {
        name = "DEEPSEEK_API_KEY";
        name_size = 16U;
    } else if (source.provider_size > 0U &&
               !mano_text_equals_literal(source.provider, source.provider_size,
                                         MANO_DASHSCOPE_PROVIDER_ID)) {
        result.text = mano_text_duplicate("", 0U);
        result.status = result.text == NULL ? MANO_ERR_ALLOC : MANO_OK;
        return result;
    } else {
        name = "DASHSCOPE_API_KEY";
        name_size = 17U;
    }

    return mano_env_read(name, name_size, NULL);
}

static bool supported_language_hint(const char *hint, size_t hint_size) {
    if (hint_size == 0U) {
        return false;
    }

    for (size_t index = 0U; index < MANO_DASHSCOPE_TTS_LANGUAGE_HINT_COUNT;
         ++index) {
        if (mano_text_equals_literal(
                hint, hint_size, mano_dashscope_tts_language_hints[index])) {
            return true;
        }
    }

    return false;
}

mano_http_request_result_t
mano_dashscope_tts_request(const mano_dashscope_speech_t *speech) {
    mano_http_request_result_t result = {0};

    if (speech == NULL ||
        !borrowed_text_valid(speech->api_key, speech->api_key_size) ||
        !borrowed_text_valid(speech->model, speech->model_size) ||
        !borrowed_text_valid(speech->text, speech->text_size) ||
        !borrowed_text_valid(speech->voice, speech->voice_size) ||
        !borrowed_text_valid(speech->language_hint,
                             speech->language_hint_size) ||
        !borrowed_text_valid(speech->instruction, speech->instruction_size)) {
        result.status = MANO_ERR_INVALID;
        return result;
    }

    mano_json_t *body = mano_json_create_object();
    mano_json_t *input = mano_json_create_object();

    mano_status_t status =
        body == NULL || input == NULL ? MANO_ERR_ALLOC : MANO_OK;

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(body, "model", speech->model,
                                             speech->model_size);
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(input, "text", speech->text,
                                             speech->text_size);
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(input, "voice", speech->voice,
                                             speech->voice_size);
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(input, "format", "pcm", 3U);
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_number(input, "sample_rate",
                                             (double)TTS_SAMPLE_RATE);
    }

    if (status == MANO_OK) {
        status =
            mano_json_writer_set_number(input, "volume", (double)TTS_VOLUME);
    }

    if (status == MANO_OK && speech->instruction_size > 0U) {
        status = mano_json_writer_set_string(input, "instruction",
                                             speech->instruction,
                                             speech->instruction_size);
    }

    if (status == MANO_OK &&
        supported_language_hint(speech->language_hint,
                                speech->language_hint_size)) {
        mano_json_t *hints = mano_json_create_array();

        if (hints == NULL) {
            status = MANO_ERR_ALLOC;
        } else {
            status = mano_json_writer_push_string(hints, speech->language_hint,
                                                  speech->language_hint_size);

            if (status == MANO_OK) {
                status =
                    mano_json_writer_set_child(input, "language_hints", hints);

                hints = NULL;
            }

            mano_json_destroy(hints);
        }
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_child(body, "input", input);
        input = NULL;
    }

    mano_json_destroy(input);

    if (status != MANO_OK) {
        mano_json_destroy(body);
        result.status = status;
        return result;
    }

    const mano_provider_target_t target = {
        MANO_DASHSCOPE_BASE_URL,
        sizeof(MANO_DASHSCOPE_BASE_URL) - 1U,
        MANO_DASHSCOPE_TTS_PATH,
        sizeof(MANO_DASHSCOPE_TTS_PATH) - 1U,
    };

    result = mano_request_json_request(target, speech->api_key,
                                       speech->api_key_size, body, true);

    mano_json_destroy(body);

    if (result.status == MANO_OK) {
        // A streaming call must not carry a total timeout, which would cut a
        // long utterance short; the low-speed watchdog bounds a stalled
        // stream instead.
        result.request.stall_timeout_seconds = TTS_STALL_TIMEOUT_SECONDS;
    }

    return result;
}

mano_dashscope_client_t *mano_dashscope_client_create(void) {
    mano_dashscope_client_t *client =
        calloc(1U, sizeof(mano_dashscope_client_t));

    if (client == NULL) {
        return NULL;
    }

    client->http = mano_http_client_create();

    if (client->http == NULL) {
        free(client);
        return NULL;
    }

    return client;
}

void mano_dashscope_client_destroy(mano_dashscope_client_t *client) {
    if (client == NULL) {
        return;
    }

    mano_http_client_destroy(client->http);
    free(client);
}

typedef struct tts_relay {
    mano_pcm16_state_t *pcm;
    mano_pcm16_samples_t samples;
    mano_pcm_chunk_fn_t on_chunk;
    void *user;
    bool aborted;
    bool any_samples;
} tts_relay;

// Parses one SSE event and forwards its decoded audio chunk; any malformed
// event or provider failure aborts the whole stream.
static void relay_handle_event(tts_relay *relay,
                               const mano_sse_event_t *event) {
    const char *data = event->data == NULL ? "" : event->data;
    mano_json_t *parsed = NULL;

    const mano_status_t parse_status =
        mano_json_parse(data, strlen(data), &parsed);

    if (parse_status != MANO_OK) {
        relay->aborted = true;
        return;
    }

    if (mano_dashscope_json_reader_failed(parsed)) {
        relay->aborted = true;
        mano_json_destroy(parsed);
        return;
    }

    const mano_json_t *output = mano_json_get(parsed, "output", 6U);

    if (output == NULL || output->kind != MANO_JSON_OBJECT) {
        mano_json_destroy(parsed);
        return;
    }

    const mano_json_t *audio = mano_json_get(output, "audio", 5U);

    if (audio == NULL || audio->kind != MANO_JSON_OBJECT) {
        mano_json_destroy(parsed);
        return;
    }

    const mano_json_t *audio_data = mano_json_get(audio, "data", 4U);

    if (audio_data == NULL || audio_data->kind != MANO_JSON_STRING ||
        audio_data->text_size == 0U) {
        mano_json_destroy(parsed);
        return;
    }

    const mano_bytes_result_t decoded =
        mano_online_base64_decode(audio_data->text, audio_data->text_size);

    if (decoded.status != MANO_OK) {
        relay->aborted = true;
        mano_json_destroy(parsed);
        return;
    }

    const mano_status_t feed_status = mano_pcm16_state_feed(
        relay->pcm, decoded.data, decoded.size, &relay->samples);

    free(decoded.data);

    if (feed_status != MANO_OK) {
        relay->aborted = true;
        mano_json_destroy(parsed);
        return;
    }

    if (relay->samples.count > 0U) {
        relay->any_samples = true;

        if (relay->on_chunk != NULL) {
            relay->on_chunk(relay->samples.items, relay->samples.count,
                            TTS_SAMPLE_RATE, relay->user);
        }

        relay->samples.count = 0U;
    }

    mano_json_destroy(parsed);
}

typedef struct tts_stream_context {
    mano_sse_decoder_t *decoder;
    mano_sse_events_t events;
    tts_relay *relay;
    mano_cancelled_fn_t cancelled;
    void *user;
} tts_stream_context;

static void clear_events(mano_sse_events_t *events) {
    for (size_t index = 0U; index < events->count; ++index) {
        mano_sse_event_destroy(&events->items[index]);
    }

    events->count = 0U;
}

static void tts_on_bytes(const char *chunk, size_t chunk_size, void *user) {
    tts_stream_context *context = user;

    clear_events(&context->events);

    const mano_status_t status = mano_sse_decoder_feed(
        context->decoder, chunk, chunk_size, &context->events);

    if (status != MANO_OK || mano_sse_decoder_overflowed(context->decoder)) {
        context->relay->aborted = true;
        clear_events(&context->events);
        return;
    }

    for (size_t index = 0U; index < context->events.count; ++index) {
        relay_handle_event(context->relay, &context->events.items[index]);

        if (context->relay->aborted) {
            break;
        }
    }

    clear_events(&context->events);
}

static bool tts_check_cancelled(void *user) {
    tts_stream_context *context = user;

    if (context->relay->aborted) {
        return true;
    }

    return context->cancelled != NULL && context->cancelled(context->user);
}

bool mano_dashscope_client_tts_stream(const mano_dashscope_client_t *client,
                                      const mano_dashscope_speech_t *speech,
                                      mano_cancelled_fn_t cancelled,
                                      mano_pcm_chunk_fn_t on_chunk,
                                      void *user) {
    if (client == NULL || speech == NULL) {
        return false;
    }

    mano_sse_decoder_t *decoder = mano_sse_decoder_create();
    mano_pcm16_state_t *pcm = mano_pcm16_state_create();

    if (decoder == NULL || pcm == NULL) {
        mano_sse_decoder_destroy(decoder);
        mano_pcm16_state_destroy(pcm);
        mano_request_log_unexpected_unknown();
        return false;
    }

    tts_relay relay = {pcm, {0}, on_chunk, user, false, false};
    tts_stream_context context = {decoder, {0}, &relay, cancelled, user};

    mano_http_request_result_t built = mano_dashscope_tts_request(speech);

    if (built.status != MANO_OK) {
        const mano_status_t build_status = built.status;

        mano_sse_decoder_destroy(decoder);
        mano_pcm16_samples_destroy(&relay.samples);
        mano_sse_events_destroy(&context.events);
        mano_pcm16_state_destroy(pcm);

        if (build_status == MANO_ERR_ALLOC) {
            mano_request_log_unexpected_unknown();
        }

        return false;
    }

    mano_http_result_t transfer =
        mano_http_client_post(client->http, &built.request, tts_check_cancelled,
                              tts_on_bytes, &context);

    const bool was_cancelled = transfer.cancelled;
    const bool store_failed = transfer.status == MANO_ERR_ALLOC;
    const bool aborted = relay.aborted;
    const bool any_samples = relay.any_samples;

    mano_http_request_destroy(&built.request);
    mano_http_result_destroy(&transfer);
    mano_sse_decoder_destroy(decoder);
    mano_pcm16_samples_destroy(&relay.samples);
    mano_sse_events_destroy(&context.events);
    mano_pcm16_state_destroy(pcm);

    if (store_failed) {
        mano_request_log_unexpected_unknown();
        return false;
    }

    if (aborted || was_cancelled) {
        return false;
    }

    if (cancelled != NULL && cancelled(user)) {
        return false;
    }

    return any_samples;
}
