#include <stdlib.h>
#include <string.h>

#include "manotete/game/assets/voice_runtime.h"

#include "voice_runtime_internal.h"

char *mano_asset_voice_copy_text(const char *text, size_t size) {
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

void mano_asset_voice_online_config_destroy(
    mano_asset_voice_online_config_t *config) {
    free(config->tts_provider);
    free(config->tts_key);
    free(config->tts_model);
    free(config->mt_provider);
    free(config->mt_key);
    free(config->mt_model);
    memset(config, 0, sizeof(*config));
}

bool mano_asset_voice_online_config_copy(
    mano_asset_voice_online_config_t *out,
    const mano_asset_voice_online_config_t *source) {
    const char *fields[6];
    char **slots[6];
    size_t index;

    memset(out, 0, sizeof(*out));

    if (source == NULL) {
        return true;
    }

    fields[0] = source->tts_provider;
    fields[1] = source->tts_key;
    fields[2] = source->tts_model;
    fields[3] = source->mt_provider;
    fields[4] = source->mt_key;
    fields[5] = source->mt_model;
    slots[0] = &out->tts_provider;
    slots[1] = &out->tts_key;
    slots[2] = &out->tts_model;
    slots[3] = &out->mt_provider;
    slots[4] = &out->mt_key;
    slots[5] = &out->mt_model;

    for (index = 0U; index < 6U; ++index) {
        const char *text = fields[index] != NULL ? fields[index] : "";

        *slots[index] = mano_asset_voice_copy_text(text, strlen(text));

        if (*slots[index] == NULL) {
            mano_asset_voice_online_config_destroy(out);
            return false;
        }
    }

    return true;
}

void mano_asset_voice_request_init(mano_asset_voice_request_t *request) {
    memset(request, 0, sizeof(*request));
}

void mano_asset_voice_request_destroy(mano_asset_voice_request_t *request) {
    size_t index;

    if (request == NULL) {
        return;
    }

    free(request->text);
    free(request->speaker_path);
    free(request->reference_id);
    free(request->language);
    free(request->target_language);

    for (index = 0U; index < request->term_count; ++index) {
        free(request->terms[index].source);
        free(request->terms[index].target);
    }

    free(request->terms);
    memset(request, 0, sizeof(*request));
}

bool mano_asset_voice_request_from_submission(
    mano_asset_voice_request_t *request,
    const mano_asset_voice_submission_t *submission) {
    size_t index;

    if (request == NULL || submission == NULL) {
        return false;
    }

    mano_asset_voice_request_init(request);
    request->speaker = submission->speaker;
    request->scene = submission->scene;
    request->tone = submission->tone;

    request->text =
        mano_asset_voice_copy_text(submission->text, submission->text_size);

    request->speaker_path = mano_asset_voice_copy_text(
        submission->speaker_path, submission->speaker_path_size);

    request->reference_id = mano_asset_voice_copy_text(
        submission->reference_id, submission->reference_size);

    request->language = mano_asset_voice_copy_text(submission->language,
                                                   submission->language_size);

    request->target_language = mano_asset_voice_copy_text(
        submission->target_language, submission->target_language_size);

    if (request->text == NULL || request->speaker_path == NULL ||
        request->reference_id == NULL || request->language == NULL ||
        request->target_language == NULL) {
        mano_asset_voice_request_destroy(request);
        return false;
    }

    if (submission->term_count > 0U && submission->terms != NULL) {
        request->terms =
            calloc(submission->term_count, sizeof(*request->terms));

        if (request->terms == NULL) {
            mano_asset_voice_request_destroy(request);
            return false;
        }

        for (index = 0U; index < submission->term_count; ++index) {
            const mano_story_term_t *term = &submission->terms[index];

            request->terms[index].source = mano_asset_voice_copy_text(
                term->source, term->source == NULL ? 0U : strlen(term->source));

            request->terms[index].target = mano_asset_voice_copy_text(
                term->target, term->target == NULL ? 0U : strlen(term->target));

            if (request->terms[index].source == NULL ||
                request->terms[index].target == NULL) {
                mano_asset_voice_request_destroy(request);
                return false;
            }

            ++request->term_count;
        }
    }

    return true;
}
