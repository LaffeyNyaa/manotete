#include "manotete/game/assets/voice_stages.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/engine/core/log.h"
#include "manotete/engine/core/term.h"
#include "manotete/engine/i18n/locale.h"
#include "manotete/engine/media/audio_normalize.h"
#include "manotete/game/assets/online_voice.h"
#include "manotete/game/assets/voice.h"
#include "manotete/game/assets/voice_pipeline.h"

typedef struct online_sink {
    mano_asset_voice_runtime_t *runtime;
    const mano_asset_voice_request_t *request;
    mano_voice_loudness_lock_t *loudness;
    uint32_t sample_rate;
    bool emitted;
} online_sink_t;

static bool runtime_cancelled(void *user) {
    return mano_asset_voice_runtime_is_cancelled(user);
}

static void sink_pcm(const int16_t *samples, size_t sample_count,
                     uint32_t sample_rate, void *user) {
    online_sink_t *sink = user;
    int16_t *copy = NULL;

    if (samples == NULL || sample_count == 0U || sample_rate == 0U ||
        sample_count > (SIZE_MAX / sizeof(*copy))) {
        return;
    }

    copy = malloc(sample_count * sizeof(*copy));

    if (copy == NULL) {
        return;
    }

    memcpy(copy, samples, sample_count * sizeof(*copy));
    sink->sample_rate = sample_rate;
    sink->emitted = true;

    mano_asset_voice_stages_push_chunk(sink->runtime, sink->request,
                                       sink->loudness, sample_rate, copy,
                                       sample_count, false);
}

void mano_asset_voice_stages_mark_settled(mano_asset_voice_runtime_t *runtime,
                                          const char *path, size_t path_size) {
    mano_asset_voice_runtime_lock(runtime);
    mano_asset_voice_runtime_settled_add(runtime, path, path_size);
    mano_asset_voice_runtime_unlock(runtime);
}

void mano_asset_voice_stages_push_chunk(
    mano_asset_voice_runtime_t *runtime,
    const mano_asset_voice_request_t *request,
    mano_voice_loudness_lock_t *loudness, uint32_t sample_rate,
    int16_t *samples, size_t frame_count, bool last) {
    mano_asset_voice_chunk_t chunk = {
        .speaker = request->speaker,
        .scene = request->scene,
        .utterance = request->utterance,
        .sample_rate = sample_rate,
        .frame_count = (uint32_t)frame_count,
        .last = last,
        .samples = samples,
    };

    // Online services stream exactly the speech they produced, so holding a
    // quiet chunk back would cut real final consonants and devoiced endings.
    const mano_normalize_params_t params = {
        .sample_rate = sample_rate,
        .closing = last,
    };

    mano_voice_normalizer_apply_chunk(loudness, chunk.samples, frame_count,
                                      params);

    mano_asset_voice_runtime_lock(runtime);

    if (!mano_asset_voice_runtime_stopping(runtime)) {
        if (!mano_asset_voice_runtime_push_result(runtime, &chunk)) {
            free(chunk.samples);
        } else {
            mano_asset_voice_runtime_notify_all(runtime);
        }
    } else {
        free(chunk.samples);
    }

    mano_asset_voice_runtime_unlock(runtime);
}

bool mano_asset_voice_stages_translate(
    mano_asset_voice_runtime_t *runtime, mano_bridge_t *model,
    const mano_asset_voice_request_t *request, char **speech) {
    char *out_text = NULL;
    bool ok = false;

    if (mano_asset_voice_runtime_mt_online(runtime)) {
        mano_asset_voice_pipeline_emit_status(
            runtime, request, MANO_ASSET_VOICE_STATUS_TRANSLATING);

        mano_glossary_term_t *terms = NULL;

        if (request->term_count > 0U) {
            terms = calloc(request->term_count, sizeof(*terms));

            if (terms != NULL) {
                for (size_t index = 0U; index < request->term_count; ++index) {
                    terms[index].source = request->terms[index].source;

                    terms[index].source_size =
                        strlen(request->terms[index].source);

                    terms[index].target = request->terms[index].target;

                    terms[index].target_size =
                        strlen(request->terms[index].target);
                }
            }
        }

        ok = mano_asset_online_voice_translate(
            mano_asset_voice_runtime_online_client(runtime),
            mano_asset_voice_runtime_online_config(runtime), request->text,
            strlen(request->text), request->target_language,
            strlen(request->target_language), terms, request->term_count,
            runtime_cancelled, runtime, &out_text);

        free(terms);
    } else if (model != NULL) {
        const bool ready = mano_bridge_translation_ready(model);

        if (ready) {
            mano_asset_voice_pipeline_emit_status(
                runtime, request, MANO_ASSET_VOICE_STATUS_TRANSLATING);

            mano_glossary_term_t *terms = NULL;

            if (request->term_count > 0U) {
                terms = calloc(request->term_count, sizeof(*terms));

                if (terms != NULL) {
                    for (size_t index = 0U; index < request->term_count;
                         ++index) {
                        terms[index].source = request->terms[index].source;

                        terms[index].source_size =
                            strlen(request->terms[index].source);

                        terms[index].target = request->terms[index].target;

                        terms[index].target_size =
                            strlen(request->terms[index].target);
                    }
                }
            }

            const mano_text_result_t translated = mano_bridge_translate(
                model, request->text, strlen(request->text),
                request->target_language, strlen(request->target_language),
                terms, request->term_count, runtime_cancelled, runtime);

            free(terms);

            if (translated.status == MANO_OK && translated.text != NULL &&
                *translated.text != '\0') {
                out_text = translated.text;
                ok = true;
            } else {
                free(translated.text);
            }
        }
    }

    if (!ok) {
        if (!mano_asset_voice_runtime_is_cancelled(runtime)) {
            mano_log_message(MANO_LOG_LEVEL_WARNING, "logTranslationDropped");
        }

        return false;
    }

    *speech = out_text;
    return true;
}

uint32_t
mano_asset_voice_stages_synthesize(mano_asset_voice_runtime_t *runtime,
                                   const mano_asset_voice_request_t *request,
                                   mano_voice_loudness_lock_t *loudness,
                                   const char *speech, const char *voice_id) {
    mano_asset_voice_pipeline_emit_status(runtime, request,
                                          MANO_ASSET_VOICE_STATUS_SYNTHESIZING);

    online_sink_t sink = {
        .runtime = runtime,
        .request = request,
        .loudness = loudness,
        .sample_rate = 0U,
        .emitted = false,
    };

    const char *hint =
        request->target_language != NULL && *request->target_language != '\0'
            ? request->language
            : "";

    const bool synthesized = mano_asset_online_voice_synthesize(
        mano_asset_voice_runtime_online_client(runtime),
        mano_asset_voice_runtime_online_config(runtime), speech, strlen(speech),
        voice_id, hint != NULL ? hint : "", request->tone, runtime_cancelled,
        runtime, sink_pcm, &sink);

    if (!synthesized && !sink.emitted &&
        !mano_asset_voice_runtime_is_cancelled(runtime)) {
        mano_log_message(MANO_LOG_LEVEL_WARNING, "logSynthesisDropped");
    }

    return sink.sample_rate;
}
