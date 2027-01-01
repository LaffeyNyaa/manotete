#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/inference/api.h"
#include "manotete/inference/cancel_registry.h"
#include "manotete/inference/log_sink.h"
#include "manotete/inference/session.h"
#include "manotete/inference/translate/translator.h"

static size_t bounded_strlen(const char *text, size_t limit) {
    const char *end = memchr(text, '\0', limit);
    return end != NULL ? (size_t)(end - text) : limit;
}

MANO_API mano_status_t mano_translate(
    struct mano_inference *inference, const char *text,
    const char *target_language, const mano_term_t *terms, size_t term_count,
    mano_cancelled_fn_t cancelled, void *cancelled_userdata, char **out_text) {
    if (out_text == NULL) {
        mano_log_sink_record(mano_log_sink_instance(), MANO_LOG_LEVEL_WARNING,
                             MANO_LOG_STAGE_TRANSLATION_REQUEST_INVALID);

        return MANO_ERR_INVALID;
    }

    *out_text = NULL;

    if (inference == NULL || !mano_inference_has_translation(inference) ||
        !mano_inference_has_translation_tokenizer(inference) || text == NULL ||
        (term_count > 0U && terms == NULL)) {
        mano_log_sink_record(mano_log_sink_instance(), MANO_LOG_LEVEL_WARNING,
                             MANO_LOG_STAGE_TRANSLATION_REQUEST_INVALID);

        return MANO_ERR_INVALID;
    }

    if (mano_inference_device_lost(inference)) {
        return MANO_ERR_STATE;
    }

    mano_term_view_t *term_views = NULL;

    if (term_count != 0U) {
        if (term_count > SIZE_MAX / sizeof *term_views) {
            return MANO_ERR_ALLOC;
        }

        term_views = malloc(term_count * sizeof *term_views);

        if (term_views == NULL) {
            return MANO_ERR_ALLOC;
        }

        for (size_t i = 0U; i < term_count; ++i) {
            const size_t source_size =
                bounded_strlen(terms[i].source, sizeof terms[i].source);

            const size_t target_size =
                bounded_strlen(terms[i].target, sizeof terms[i].target);

            term_views[i] = (mano_term_view_t){
                terms[i].source,
                source_size,
                terms[i].target,
                target_size,
            };
        }
    }

    const char *target = target_language != NULL ? target_language : "";

    const mano_translation_request_t request = {
        text, strlen(text), "", 0U, target, strlen(target),
    };

    mano_cancel_registry_t *registry = mano_cancel_registry_instance();
    mano_cancel_registry_install(registry, cancelled, cancelled_userdata);

    const mano_text_result_t result = mano_translator_translate(
        mano_inference_translation(inference),
        mano_inference_translation_tokenizer(inference), &request, term_views,
        term_count, NULL);

    mano_cancel_registry_install(registry, NULL, NULL);
    free(term_views);

    if (result.status != MANO_OK || result.text == NULL) {
        free(result.text);

        if (result.status == MANO_ERR_CANCELLED) {
            mano_log_sink_record(mano_log_sink_instance(), MANO_LOG_LEVEL_INFO,
                                 MANO_LOG_STAGE_TRANSLATION_CANCELLED);
        } else if (result.status == MANO_ERR_INVALID ||
                   result.status == MANO_ERR_RANGE) {
            mano_log_sink_record(mano_log_sink_instance(),
                                 MANO_LOG_LEVEL_WARNING,
                                 MANO_LOG_STAGE_TRANSLATION_REQUEST_INVALID);
        } else {
            mano_log_sink_record(mano_log_sink_instance(), MANO_LOG_LEVEL_ERROR,
                                 MANO_LOG_STAGE_TRANSLATION_FAILED);
        }

        return result.status == MANO_OK ? MANO_ERR_STATE : result.status;
    }

    const size_t size = strlen(result.text);

    if (size == SIZE_MAX) {
        free(result.text);
        return MANO_ERR_RANGE;
    }

    // The C ABI hands this buffer out for mano_free to release.
    char *output = malloc(size + 1U);

    if (output == NULL) {
        free(result.text);
        return MANO_ERR_ALLOC;
    }

    memcpy(output, result.text, size + 1U);
    free(result.text);
    *out_text = output;
    return MANO_OK;
}
