#include "manotete/engine/online/fishaudio.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/json.h"
#include "manotete/engine/core/status.h"
#include "manotete/engine/core/utf8.h"
#include "manotete/engine/online/http.h"
#include "manotete/engine/online/http_types.h"
#include "manotete/engine/online/json_writer.h"
#include "manotete/engine/online/online_providers.h"
#include "manotete/engine/online/pcm.h"
#include "manotete/engine/online/request.h"
#include "manotete/engine/online/request_types.h"
#include "manotete/engine/online/text_buffer.h"

#include "locales_embedded.h"

static const char INVALID_SPEECH_MESSAGE[] =
    "invalid Fish Audio speech configuration";

const char *const mano_fishaudio_tts_model_ids[MANO_FISHAUDIO_TTS_MODEL_COUNT] =
    {
        MANO_FISHAUDIO_TTS_MODEL_ID,
        "s2.1-pro",
        "s2.1-pro-free",
        "s2-pro",
        "drama-3",
};

struct mano_fishaudio_client {
    mano_http_client_t *http;
};

static bool borrowed_text_valid(const char *text, size_t size) {
    return text != NULL || size == 0U;
}

static bool is_listed_model(const char *model, size_t model_size) {
    for (size_t index = 0U; index < MANO_FISHAUDIO_TTS_MODEL_COUNT; ++index) {
        if (mano_text_equals_literal(model, model_size,
                                     mano_fishaudio_tts_model_ids[index])) {
            return true;
        }
    }

    return false;
}

mano_http_request_result_t
mano_fishaudio_tts_request(const mano_fishaudio_speech_t *speech) {
    mano_http_request_result_t result = {0};

    if (speech == NULL ||
        !borrowed_text_valid(speech->api_key, speech->api_key_size) ||
        !borrowed_text_valid(speech->model, speech->model_size) ||
        !borrowed_text_valid(speech->text, speech->text_size) ||
        !borrowed_text_valid(speech->voice, speech->voice_size) ||
        speech->api_key_size == 0U || speech->text_size == 0U ||
        speech->voice_size == 0U ||
        !is_listed_model(speech->model, speech->model_size)) {
        result.status = MANO_ERR_INVALID;
        return result;
    }

    mano_json_t *body = mano_json_create_object();

    if (body == NULL) {
        result.status = MANO_ERR_ALLOC;
        return result;
    }

    mano_status_t status = mano_json_writer_set_string(
        body, "text", speech->text, speech->text_size);

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(body, "reference_id",
                                             speech->voice, speech->voice_size);
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(body, "format", "pcm", 3U);
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_number(
            body, "sample_rate", (double)MANO_FISHAUDIO_SAMPLE_RATE);
    }

    if (status == MANO_OK) {
        status = mano_json_writer_set_string(body, "latency", "balanced", 8U);
    }

    if (status != MANO_OK) {
        mano_json_destroy(body);
        result.status = status;
        return result;
    }

    const mano_provider_target_t target = {
        MANO_FISHAUDIO_BASE_URL,
        sizeof(MANO_FISHAUDIO_BASE_URL) - 1U,
        MANO_FISHAUDIO_TTS_PATH,
        sizeof(MANO_FISHAUDIO_TTS_PATH) - 1U,
    };

    result = mano_request_json_request(target, speech->api_key,
                                       speech->api_key_size, body, false);

    mano_json_destroy(body);

    if (result.status != MANO_OK) {
        return result;
    }

    mano_http_request_t *request = &result.request;

    // Fish Audio returns the whole clip's audio as one download that finishes
    // quickly once it starts, so a total timeout bounds a dead endpoint without
    // cutting the clip short.
    request->timeout_ms = MANO_REQUEST_TIMEOUT_MS;

    status = mano_http_request_add_header(request, "model", 5U, speech->model,
                                          speech->model_size);

    if (status != MANO_OK) {
        mano_http_request_destroy(request);
        result.request = (mano_http_request_t){0};
        result.status = status;
        return result;
    }

    result.status = MANO_OK;
    return result;
}

// Compares the prefix of `text` (already ASCII-lowercased by the caller) with
// the literal content type.
static bool equals_lower_literal(const char *text, size_t size,
                                 const char *literal) {
    const size_t literal_size = strlen(literal);

    if (size != literal_size) {
        return false;
    }

    for (size_t index = 0U; index < size; ++index) {
        if (mano_utf8_ascii_lower(text[index]) != literal[index]) {
            return false;
        }
    }

    return true;
}

bool mano_fishaudio_audio_response(const mano_http_response_t *response) {
    if (response == NULL || response->status < 200L ||
        response->status >= 300L) {
        return false;
    }

    const char *type = response->content_type;
    size_t length = response->content_type_size;

    if (type == NULL && length != 0U) {
        return false;
    }

    for (size_t index = 0U; index < length; ++index) {
        if (type[index] == ';') {
            length = index;
            break;
        }
    }

    return equals_lower_literal(type, length, "audio/pcm") ||
           equals_lower_literal(type, length, "audio/raw") ||
           equals_lower_literal(type, length, "application/octet-stream");
}

mano_fishaudio_client_t *mano_fishaudio_client_create(void) {
    mano_fishaudio_client_t *client =
        calloc(1U, sizeof(mano_fishaudio_client_t));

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

void mano_fishaudio_client_destroy(mano_fishaudio_client_t *client) {
    if (client == NULL) {
        return;
    }

    mano_http_client_destroy(client->http);
    free(client);
}

typedef struct fish_relay {
    mano_pcm16_state_t *pcm;
    mano_pcm16_samples_t samples;
    mano_cancelled_fn_t cancelled;
    mano_pcm_chunk_fn_t on_chunk;
    void *user;
    bool audio;
    bool delivered;
    bool feed_failed;
} fish_relay;

static bool fish_check_cancelled(void *user) {
    fish_relay *relay = user;

    return relay->feed_failed ||
           (relay->cancelled != NULL && relay->cancelled(relay->user));
}

static void fish_on_response(const mano_http_response_t *response, void *user) {
    fish_relay *relay = user;
    relay->audio = mano_fishaudio_audio_response(response);
}

static void fish_on_bytes(const char *chunk, size_t chunk_size, void *user) {
    fish_relay *relay = user;

    if (!relay->audio || relay->feed_failed ||
        (relay->cancelled != NULL && relay->cancelled(relay->user))) {
        return;
    }

    if (mano_pcm16_state_feed(relay->pcm, (const uint8_t *)chunk, chunk_size,
                              &relay->samples) != MANO_OK) {
        relay->feed_failed = true;
        return;
    }

    if (relay->samples.count > 0U) {
        if (relay->on_chunk != NULL) {
            relay->on_chunk(relay->samples.items, relay->samples.count,
                            MANO_FISHAUDIO_SAMPLE_RATE, relay->user);
        }

        relay->delivered = true;
        relay->samples.count = 0U;
    }
}

bool mano_fishaudio_client_tts_stream(const mano_fishaudio_client_t *client,
                                      const mano_fishaudio_speech_t *speech,
                                      mano_cancelled_fn_t cancelled,
                                      mano_pcm_chunk_fn_t on_chunk,
                                      void *user) {
    if (client == NULL || speech == NULL) {
        return false;
    }

    if (cancelled != NULL && cancelled(user)) {
        return false;
    }

    mano_pcm16_state_t *pcm = mano_pcm16_state_create();

    if (pcm == NULL) {
        mano_request_log_unexpected_unknown();
        return false;
    }

    fish_relay relay = {pcm,  {0},   cancelled, on_chunk,
                        user, false, false,     false};

    mano_http_request_result_t built = mano_fishaudio_tts_request(speech);

    if (built.status != MANO_OK) {
        const mano_status_t build_status = built.status;

        mano_pcm16_samples_destroy(&relay.samples);
        mano_pcm16_state_destroy(pcm);

        if (build_status == MANO_ERR_INVALID) {
            mano_request_log_unexpected(INVALID_SPEECH_MESSAGE,
                                        sizeof(INVALID_SPEECH_MESSAGE) - 1U);
        } else if (build_status == MANO_ERR_ALLOC) {
            mano_request_log_unexpected_unknown();
        }

        return false;
    }

    mano_http_result_t transfer = mano_http_client_send(
        client->http, &built.request, fish_check_cancelled, fish_on_bytes,
        fish_on_response, &relay);

    const bool store_failed = transfer.status == MANO_ERR_ALLOC;
    const bool feed_failed = relay.feed_failed;
    const bool delivered = relay.delivered;

    mano_http_request_destroy(&built.request);
    mano_http_result_destroy(&transfer);
    mano_pcm16_samples_destroy(&relay.samples);
    mano_pcm16_state_destroy(pcm);

    if (store_failed || feed_failed) {
        mano_request_log_unexpected_unknown();
    }

    return delivered;
}
