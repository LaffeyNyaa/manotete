#include "manotete/game/assets/online_voice.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <threads.h>

#include <SDL3/SDL.h>

#include "manotete/engine/core/sha256.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio.h"
#include "manotete/engine/media/clip.h"
#include "manotete/engine/media/wav.h"
#include "manotete/engine/online/dashscope.h"
#include "manotete/engine/online/fishaudio.h"
#include "manotete/engine/online/online_providers.h"
#include "manotete/engine/online/tokenhub_client.h"
#include "manotete/game/assets/online_voice_reporter.h"
#include "manotete/game/core/byte_cast.h"

enum {
    MANO_ASSET_CLONE_PREFIX_LENGTH = 10,
    MANO_ASSET_CLONE_MIN_SECONDS = 10,
    MANO_ASSET_CLONE_MAX_SECONDS = 20,
    MANO_ASSET_CLONE_POLL_MS = 1000,
    MANO_ASSET_CLONE_DEPLOY_LIMIT_MS = 15000,
};

static const char *const TONE_INSTRUCTIONS[7] = {
    "",
    "\xE7\x94\xA8\xE5\xBC\x80\xE5\xBF\x83\xE3\x80\x81\xE6\x84\x89\xE5\xBF\xAB"
    "\xE7\x9A\x84\xE8\xAF\xAD\xE6\xB0\x94\xE8\xAF\xB4\xE3\x80\x82",
    "\xE7\x94\xA8\xE6\xB5\xAA\xE4\xBC\xA4\xE3\x80\x81\xE4\xBD\x8E\xE8\x90\xBD"
    "\xE7\x9A\x84\xE8\xAF\xAD\xE6\xB0\x94\xE8\xAF\xB4\xE3\x80\x82",
    "\xE7\x94\xA8\xE7\x94\x9F\xE6\xB0\x94\xE3\x80\x81\xE6\x84\x92\xE6\x80\x92"
    "\xE7\x9A\x84\xE8\xAF\xAD\xE6\xB0\x94\xE8\xAF\xB4\xE3\x80\x82",
    "\xE7\x94\xA8\xE6\xB8\xA9\xE6\x9F\x94\xE3\x80\x81\xE8\xBD\xBB\xE6\x9F\x94"
    "\xE7\x9A\x84\xE8\xAF\xAD\xE6\xB0\x94\xE8\xAF\xB4\xE3\x80\x82",
    "\xE7\x94\xA8\xE6\xBF\x80\xE5\x8A\xA8\xE3\x80\x81\xE5\x85\xB4\xE5\xA5\x8B"
    "\xE7\x9A\x84\xE8\xAF\xAD\xE6\xB0\x94\xE8\xAF\xB4\xE3\x80\x82",
    "\xE7\x94\xA8\xE5\xAE\xB3\xE6\x80\x96\xE3\x80\x81\xE7\xB4\xA7\xE5\xBC\xA0"
    "\xE7\x9A\x84\xE8\xAF\xAD\xE6\xB0\x94\xE8\xAF\xB4\xE3\x80\x82",
};

static const char *const TONE_TAGS[7] = {
    "", "happy", "sad", "angry", "soft tone", "excited", "scared",
};

typedef struct cancel_context {
    bool (*cancelled)(void *user);
    void *user;
} cancel_context_t;

typedef struct pcm_sink {
    cancel_context_t cancel;
    mano_pcm_chunk_fn_t on_pcm;
    void *user;
    bool delivered;
} pcm_sink_t;

static bool probe_cancelled(void *context) {
    cancel_context_t *cancel = context;

    return cancel != NULL && cancel->cancelled != NULL &&
           cancel->cancelled(cancel->user);
}

static bool in_list(const char *const *values, size_t count, const char *value,
                    size_t value_size) {
    if (value == NULL) {
        return false;
    }

    for (size_t index = 0U; index < count; ++index) {
        if (strlen(values[index]) == value_size &&
            memcmp(values[index], value, value_size) == 0) {
            return true;
        }
    }

    return false;
}

static const char *tone_prompt(mano_tts_tone_t tone) {
    const size_t index = (size_t)tone;
    return index < 7U ? TONE_INSTRUCTIONS[index] : "";
}

static const char *tone_tag(mano_tts_tone_t tone) {
    const size_t index = (size_t)tone;
    return index < 7U ? TONE_TAGS[index] : "";
}

static bool provider_equals(const char *provider, size_t provider_size,
                            const char *expected) {
    return provider != NULL && strlen(expected) == provider_size &&
           memcmp(provider, expected, provider_size) == 0;
}

static char *text_dup(const char *text, size_t size) {
    char *copy = malloc(size + 1U);

    if (copy == NULL) {
        return NULL;
    }

    if (size > 0U && text != NULL) {
        memcpy(copy, text, size);
    }

    copy[size] = '\0';
    return copy;
}

static mano_text_result_t text_failure(mano_status_t status) {
    const mano_text_result_t result = {status, NULL};
    return result;
}

static void field_assign(char **slot, const char *text, size_t size) {
    char *copy = text_dup(text != NULL ? text : "", text != NULL ? size : 0U);

    if (copy != NULL) {
        free(*slot);
        *slot = copy;
    }
}

mano_bytes_result_t
mano_asset_online_voice_encode_wav_pcm16(const float *samples,
                                         size_t sample_count,
                                         mano_asset_wav_capture_t capture) {
    const size_t capped =
        sample_count < capture.max_samples ? sample_count : capture.max_samples;

    return mano_wav_encode_mono16(samples, capped, capture.sample_rate);
}

mano_text_result_t
mano_asset_online_voice_clone(const mano_dashscope_client_t *client,
                              const mano_asset_voice_online_config_t *config,
                              const char *path, bool (*cancelled)(void *user),
                              void *cancelled_user, char *error,
                              size_t error_capacity) {
    cancel_context_t cancel = {cancelled, cancelled_user};

    if (error != NULL && error_capacity > 0U) {
        error[0] = '\0';
    }

    if (client == NULL || config == NULL || path == NULL || *path == '\0' ||
        probe_cancelled(&cancel)) {
        return text_failure(MANO_ERR_INVALID);
    }

    const char *tts_provider =
        config->tts_provider != NULL ? config->tts_provider : "";

    if (provider_equals(tts_provider, strlen(tts_provider),
                        MANO_FISHAUDIO_PROVIDER_ID)) {
        mano_asset_online_voice_report_error(error, error_capacity,
                                             "fishAudioVoiceMissing");

        return text_failure(MANO_ERR_UNSUPPORTED);
    }

    // Enrollment runs at the sample's native rate: DashScope builds the clone
    // at the enrollment rate, so a forced 16 kHz would cap output at ~8 kHz.
    const mano_clip_result_t decoded = mano_audio_decode(path, strlen(path));

    if (decoded.status != MANO_OK || decoded.value == NULL) {
        mano_asset_online_voice_report_error(error, error_capacity,
                                             "voiceCloneShortSample");

        return text_failure(MANO_ERR_IO);
    }

    const int sample_rate = mano_clip_sample_rate(decoded.value);
    const size_t sample_count = mano_clip_sample_count(decoded.value);

    const float seconds =
        sample_rate > 0 ? (float)sample_count / (float)sample_rate : 0.0F;

    if (seconds < (float)MANO_ASSET_CLONE_MIN_SECONDS) {
        mano_clip_destroy(decoded.value);

        mano_asset_online_voice_report_error(error, error_capacity,
                                             "voiceCloneShortSample");

        return text_failure(MANO_ERR_RANGE);
    }

    // The enrollment rate is part of the fingerprint so a clone made in an
    // older format is never reused.
    mano_sha256_digest_t digest;

    if (mano_sha256_hash_file(path, &digest) != MANO_OK) {
        mano_clip_destroy(decoded.value);
        return text_failure(MANO_ERR_IO);
    }

    char digest_hex[65];
    mano_sha256_hex(digest, digest_hex);

    char rate_text[32];
    snprintf(rate_text, sizeof(rate_text), "%d", sample_rate);

    const size_t fingerprint_size = strlen(digest_hex) + 1U + strlen(rate_text);
    char *fingerprint = malloc(fingerprint_size + 1U);

    if (fingerprint == NULL) {
        mano_clip_destroy(decoded.value);
        return text_failure(MANO_ERR_ALLOC);
    }

    snprintf(fingerprint, fingerprint_size + 1U, "%s:%s", digest_hex,
             rate_text);

    const mano_sha256_digest_t hash =
        mano_sha256_hash(fingerprint, fingerprint_size);

    char prefix_full[65];
    mano_sha256_hex(hash, prefix_full);
    prefix_full[MANO_ASSET_CLONE_PREFIX_LENGTH] = '\0';
    free(fingerprint);

    if (*tts_provider != '\0' &&
        !provider_equals(tts_provider, strlen(tts_provider),
                         MANO_DASHSCOPE_PROVIDER_ID)) {
        mano_clip_destroy(decoded.value);

        mano_asset_online_voice_report_error(error, error_capacity,
                                             "voiceProviderUnsupported");

        return text_failure(MANO_ERR_UNSUPPORTED);
    }

    const char *tts_key = config->tts_key != NULL ? config->tts_key : "";
    const char *tts_model = config->tts_model != NULL ? config->tts_model : "";

    char *voice_id = NULL;
    bool deployed = false;

    mano_dashscope_voice_list_result_t listed =
        mano_dashscope_client_voice_list(client, tts_key, strlen(tts_key),
                                         prefix_full, strlen(prefix_full));

    if (listed.status == MANO_OK) {
        for (size_t index = 0U; index < listed.voices.count; ++index) {
            const mano_dashscope_voice_entry_t *entry =
                &listed.voices.items[index];

            if (entry->target_model != NULL &&
                strcmp(entry->target_model, tts_model) == 0) {
                field_assign(&voice_id, entry->voice_id,
                             entry->voice_id != NULL ? strlen(entry->voice_id)
                                                     : 0U);

                deployed =
                    entry->status != NULL && strcmp(entry->status, "OK") == 0;

                break;
            }
        }
    }

    mano_dashscope_voice_list_destroy(&listed.voices);

    if (voice_id == NULL || *voice_id == '\0') {
        const size_t clone_max_samples =
            (size_t)MANO_ASSET_CLONE_MAX_SECONDS * (size_t)sample_rate;

        const mano_asset_wav_capture_t capture = {
            .sample_rate = sample_rate,
            .max_samples = clone_max_samples,
        };

        const mano_bytes_result_t wave =
            mano_asset_online_voice_encode_wav_pcm16(
                mano_clip_const_samples(decoded.value), sample_count, capture);

        const mano_voice_enrollment_t enrollment = {
            .target_model = tts_model,
            .target_model_size = strlen(tts_model),
            .prefix = prefix_full,
            .prefix_size = strlen(prefix_full),
        };

        if (wave.status == MANO_OK && wave.data != NULL) {
            const mano_text_result_t created =
                mano_dashscope_client_voice_create(client, tts_key,
                                                   strlen(tts_key), enrollment,
                                                   wave.data, wave.size);

            free(wave.data);

            if (created.status == MANO_OK) {
                field_assign(&voice_id, created.text,
                             created.text != NULL ? strlen(created.text) : 0U);
            }

            free(created.text);
        }
    }

    mano_clip_destroy(decoded.value);

    if (deployed || probe_cancelled(&cancel) || voice_id == NULL ||
        *voice_id == '\0') {
        const mano_text_result_t result = {MANO_OK, voice_id};
        return result;
    }

    const uint64_t deadline =
        SDL_GetTicks() + (uint64_t)MANO_ASSET_CLONE_DEPLOY_LIMIT_MS;

    while (SDL_GetTicks() < deadline) {
        const struct timespec interval = {1, 0};
        thrd_sleep(&interval, NULL);

        if (probe_cancelled(&cancel)) {
            free(voice_id);
            return text_failure(MANO_ERR_STATE);
        }

        mano_dashscope_voice_list_result_t poll =
            mano_dashscope_client_voice_list(client, tts_key, strlen(tts_key),
                                             prefix_full, strlen(prefix_full));

        if (poll.status == MANO_OK) {
            for (size_t index = 0U; index < poll.voices.count; ++index) {
                const mano_dashscope_voice_entry_t *entry =
                    &poll.voices.items[index];

                if (entry->voice_id != NULL &&
                    strcmp(entry->voice_id, voice_id) == 0) {
                    deployed = entry->status != NULL &&
                               strcmp(entry->status, "OK") == 0;

                    break;
                }
            }
        }

        mano_dashscope_voice_list_destroy(&poll.voices);

        if (deployed) {
            const mano_text_result_t result = {MANO_OK, voice_id};
            return result;
        }
    }

    free(voice_id);

    mano_asset_online_voice_report_error(error, error_capacity,
                                         "voiceCloneDeployTimeout");

    return text_failure(MANO_ERR_STATE);
}

static const mano_asset_voice_id_entry_t *
voice_id_map_find(const mano_asset_voice_id_map_t *map, const char *key) {
    for (size_t index = 0U; index < map->count; ++index) {
        if (strcmp(map->items[index].key, key) == 0) {
            return &map->items[index];
        }
    }

    return NULL;
}

static bool voice_id_map_put(mano_asset_voice_id_map_t *map, const char *key,
                             const char *voice_id) {
    for (size_t index = 0U; index < map->count; ++index) {
        if (strcmp(map->items[index].key, key) == 0) {
            char *copy = text_dup(voice_id, strlen(voice_id));

            if (copy == NULL) {
                return false;
            }

            free(map->items[index].voice_id);
            map->items[index].voice_id = copy;
            return true;
        }
    }

    if (map->count == map->capacity) {
        const size_t capacity = map->capacity == 0U ? 8U : map->capacity * 2U;

        mano_asset_voice_id_entry_t *items =
            realloc(map->items, capacity * sizeof(*items));

        if (items == NULL) {
            return false;
        }

        map->items = items;
        map->capacity = capacity;
    }

    char *key_copy = text_dup(key, strlen(key));
    char *id_copy = text_dup(voice_id, strlen(voice_id));

    if (key_copy == NULL || id_copy == NULL) {
        free(key_copy);
        free(id_copy);
        return false;
    }

    map->items[map->count].key = key_copy;
    map->items[map->count].voice_id = id_copy;
    ++map->count;
    return true;
}

void mano_asset_voice_id_map_destroy(mano_asset_voice_id_map_t *map) {
    if (map == NULL) {
        return;
    }

    for (size_t index = 0U; index < map->count; ++index) {
        free(map->items[index].key);
        free(map->items[index].voice_id);
    }

    free(map->items);
    map->items = NULL;
    map->count = 0U;
    map->capacity = 0U;
}

mano_text_result_t mano_asset_online_voice_ensure(
    const mano_dashscope_client_t *client,
    const mano_asset_voice_online_config_t *config, const char *path,
    mano_asset_voice_id_map_t *voices, bool (*cancelled)(void *user),
    void *cancelled_user, char *error, size_t error_capacity,
    const char *reference_id) {
    cancel_context_t cancel = {cancelled, cancelled_user};

    if (error != NULL && error_capacity > 0U) {
        error[0] = '\0';
    }

    if (probe_cancelled(&cancel)) {
        return text_failure(MANO_ERR_STATE);
    }

    const char *tts_provider = config != NULL && config->tts_provider != NULL
                                   ? config->tts_provider
                                   : "";

    if (provider_equals(tts_provider, strlen(tts_provider),
                        MANO_FISHAUDIO_PROVIDER_ID)) {
        if (reference_id == NULL || *reference_id == '\0') {
            mano_asset_online_voice_report_error(error, error_capacity,
                                                 "fishAudioVoiceMissing");
        }

        return text_failure(MANO_ERR_INVALID);
    }

    const char *tts_model =
        config != NULL && config->tts_model != NULL ? config->tts_model : "";

    const char *tts_key =
        config != NULL && config->tts_key != NULL ? config->tts_key : "";

    const char *sample_path = path != NULL ? path : "";

    const size_t key_size = strlen(tts_provider) + 1U + strlen(tts_model) + 1U +
                            strlen(tts_key) + 1U + strlen(sample_path);

    char *key_material = malloc(key_size + 1U);

    if (key_material == NULL) {
        return text_failure(MANO_ERR_ALLOC);
    }

    snprintf(key_material, key_size + 1U, "%s\n%s\n%s\n%s", tts_provider,
             tts_model, tts_key, sample_path);

    const mano_sha256_digest_t hash = mano_sha256_hash(key_material, key_size);
    free(key_material);

    char cache_key[65];
    mano_sha256_hex(hash, cache_key);

    if (voices != NULL) {
        const mano_asset_voice_id_entry_t *found =
            voice_id_map_find(voices, cache_key);

        if (found != NULL) {
            char *copy = text_dup(found->voice_id, strlen(found->voice_id));

            const mano_text_result_t cached = {
                copy != NULL ? MANO_OK : MANO_ERR_ALLOC, copy};

            return cached;
        }
    }

    if (sample_path[0] == '\0' || probe_cancelled(&cancel)) {
        return text_failure(MANO_ERR_INVALID);
    }

    const mano_text_result_t clone =
        mano_asset_online_voice_clone(client, config, sample_path, cancelled,
                                      cancelled_user, error, error_capacity);

    if (!probe_cancelled(&cancel) && voices != NULL) {
        (void)voice_id_map_put(voices, cache_key,
                               clone.text != NULL ? clone.text : "");
    }

    return clone;
}

bool mano_asset_voice_source_available(mano_asset_voice_source_t source) {
    if (source.provider != NULL &&
        provider_equals(source.provider, source.provider_size,
                        MANO_FISHAUDIO_PROVIDER_ID)) {
        return source.reference_id != NULL && source.reference_size > 0U;
    }

    return source.sample != NULL && source.sample_size > 0U;
}

bool mano_asset_tts_supports_tone(mano_asset_voice_model_ref_t model) {
    if (model.provider != NULL &&
        provider_equals(model.provider, model.provider_size,
                        MANO_FISHAUDIO_PROVIDER_ID)) {
        return in_list(mano_fishaudio_tts_model_ids,
                       MANO_FISHAUDIO_TTS_MODEL_COUNT, model.model,
                       model.model_size);
    }

    if (model.provider == NULL || model.provider_size == 0U ||
        provider_equals(model.provider, model.provider_size,
                        MANO_DASHSCOPE_PROVIDER_ID)) {
        return in_list(mano_dashscope_tts_model_ids,
                       MANO_DASHSCOPE_TTS_MODEL_COUNT, model.model,
                       model.model_size);
    }

    return false;
}

bool mano_asset_online_voice_translate(
    const mano_dashscope_client_t *client,
    const mano_asset_voice_online_config_t *config, const char *text,
    size_t text_size, const char *target_language, size_t target_language_size,
    const mano_glossary_term_t *terms, size_t term_count,
    bool (*cancelled)(void *user), void *cancelled_user, char **out_text) {
    cancel_context_t cancel = {cancelled, cancelled_user};

    const char *mt_provider = config != NULL && config->mt_provider != NULL
                                  ? config->mt_provider
                                  : "";

    const char *mt_key =
        config != NULL && config->mt_key != NULL ? config->mt_key : "";

    const char *mt_model =
        config != NULL && config->mt_model != NULL ? config->mt_model : "";

    const mano_translation_call_t call = {
        .api_key = mt_key,
        .api_key_size = strlen(mt_key),
        .model = mt_model,
        .model_size = strlen(mt_model),
        .text = text,
        .text_size = text_size,
        .target_language = target_language,
        .target_language_size = target_language_size,
    };

    if (provider_equals(mt_provider, strlen(mt_provider),
                        MANO_TOKENHUB_PROVIDER_ID)) {
        mano_tokenhub_client_t *tokenhub = mano_tokenhub_client_create();

        if (tokenhub == NULL) {
            return false;
        }

        const bool ok =
            mano_tokenhub_client_translate(tokenhub, &call, terms, term_count,
                                           probe_cancelled, &cancel, out_text);

        mano_tokenhub_client_destroy(tokenhub);
        return ok && *out_text != NULL && **out_text != '\0';
    }

    return mano_dashscope_client_translate(client, &call, terms, term_count,
                                           probe_cancelled, &cancel,
                                           out_text) &&
           *out_text != NULL && **out_text != '\0';
}

static void pcm_chunk_receiver(const int16_t *samples, size_t sample_count,
                               uint32_t sample_rate, void *user) {
    pcm_sink_t *sink = user;

    if (samples == NULL || sample_count == 0U || sample_rate == 0U ||
        sink->on_pcm == NULL) {
        return;
    }

    sink->delivered = true;
    sink->on_pcm(samples, sample_count, sample_rate, sink->user);
}

bool mano_asset_online_voice_synthesize(
    const mano_dashscope_client_t *client,
    const mano_asset_voice_online_config_t *config, const char *text,
    size_t text_size, const char *voice_id, const char *language_hint,
    mano_tts_tone_t tone, bool (*cancelled)(void *user), void *cancelled_user,
    mano_pcm_chunk_fn_t on_pcm, void *on_pcm_user) {
    pcm_sink_t sink = {{cancelled, cancelled_user}, on_pcm, on_pcm_user, false};

    const char *tts_provider = config != NULL && config->tts_provider != NULL
                                   ? config->tts_provider
                                   : "";

    const char *tts_key =
        config != NULL && config->tts_key != NULL ? config->tts_key : "";

    const char *tts_model =
        config != NULL && config->tts_model != NULL ? config->tts_model : "";

    const mano_asset_voice_model_ref_t model_ref = {
        .provider = tts_provider,
        .provider_size = strlen(tts_provider),
        .model = tts_model,
        .model_size = strlen(tts_model),
    };

    const bool toned = mano_asset_tts_supports_tone(model_ref);

    if (provider_equals(tts_provider, strlen(tts_provider),
                        MANO_FISHAUDIO_PROVIDER_ID)) {
        mano_fishaudio_client_t *fish = mano_fishaudio_client_create();

        if (fish == NULL) {
            return false;
        }

        const char *tag = toned ? tone_tag(tone) : "";
        const size_t tag_size = strlen(tag);
        const size_t tagged_size = tag_size + text_size + 2U;
        char *tagged = malloc(tagged_size + 1U);

        if (tagged == NULL) {
            mano_fishaudio_client_destroy(fish);
            return false;
        }

        if (tag_size > 0U) {
            snprintf(tagged, tagged_size + 1U, "[%s] %.*s", tag, (int)text_size,
                     text);
        } else {
            memcpy(tagged, text, text_size);
            tagged[text_size] = '\0';
        }

        const mano_fishaudio_speech_t speech = {
            .api_key = tts_key,
            .api_key_size = strlen(tts_key),
            .model = tts_model,
            .model_size = strlen(tts_model),
            .text = tagged,
            .text_size = strlen(tagged),
            .voice = voice_id,
            .voice_size = voice_id != NULL ? strlen(voice_id) : 0U,
        };

        (void)mano_fishaudio_client_tts_stream(fish, &speech, probe_cancelled,
                                               pcm_chunk_receiver, &sink);

        free(tagged);
        mano_fishaudio_client_destroy(fish);
    } else if (tts_provider[0] == '\0' ||
               provider_equals(tts_provider, strlen(tts_provider),
                               MANO_DASHSCOPE_PROVIDER_ID)) {
        const char *instruction = toned ? tone_prompt(tone) : "";
        const char *hint = language_hint != NULL ? language_hint : "";

        const mano_dashscope_speech_t speech = {
            .api_key = tts_key,
            .api_key_size = strlen(tts_key),
            .model = tts_model,
            .model_size = strlen(tts_model),
            .text = text,
            .text_size = text_size,
            .voice = voice_id,
            .voice_size = voice_id != NULL ? strlen(voice_id) : 0U,
            .language_hint = hint,
            .language_hint_size = strlen(hint),
            .instruction = instruction,
            .instruction_size = strlen(instruction),
        };

        (void)mano_dashscope_client_tts_stream(client, &speech, probe_cancelled,
                                               pcm_chunk_receiver, &sink);
    }

    return sink.delivered;
}
