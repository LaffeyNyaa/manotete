#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/inference/cancel_registry.h"
#include "manotete/inference/gpu/device.h"
#include "manotete/inference/ops/sampler.h"
#include "manotete/inference/text/tokenizer.h"
#include "manotete/inference/translate/gpu_attach.h"
#include "manotete/inference/translate/model_state.h"
#include "manotete/inference/translate/translator.h"

struct mano_translator {
    mano_model_state_t *model;
};

typedef struct {
    char *data;
    size_t size;
    size_t capacity;
} mano_text_builder_t;

typedef struct {
    const char *role;
    const char *content;
} mano_translate_message_t;

static const char term_header[] = "Reference the following translations:\n";
static const char term_infix[] = " translates to ";
static const char instruction[] = "Translate the following text into ";

static const char instruction_tail[] =
    ". Note that you should **only output the translated result without "
    "any additional explanation**:\n\n";

static const char hunyuan_name[] = "hunyuan-dense";
static const char user_marker[] = "<\xEF\xBD\x9Chy_User\xEF\xBD\x9C>";
static const char assistant_marker[] = "<\xEF\xBD\x9Chy_Assistant\xEF\xBD\x9C>";

static const char holder2_marker[] =
    "<\xEF\xBD\x9Chy_place\xE2\x96\x81holder\xE2\x96\x81no\xE2\x96\x81"
    "2\xEF\xBD\x9C>";

static const char holder3_marker[] =
    "<\xEF\xBD\x9Chy_place\xE2\x96\x81holder\xE2\x96\x81no\xE2\x96\x81"
    "3\xEF\xBD\x9C>";

static const uint32_t min_output_tokens = 64U;
static const uint32_t max_output_tokens = 384U;
static const uint32_t output_margin_tokens = 8U;
static const size_t marker_bytes = 64U;
static const size_t bos_piece_bytes = 64U;

static void builder_clear(mano_text_builder_t *builder) {
    free(builder->data);
    builder->data = NULL;
    builder->size = 0U;
    builder->capacity = 0U;
}

static mano_status_t builder_reserve(mano_text_builder_t *builder,
                                     size_t extra) {
    if (extra > SIZE_MAX - builder->size - 1U) {
        return MANO_ERR_RANGE;
    }

    const size_t needed = builder->size + extra + 1U;

    if (needed <= builder->capacity) {
        return MANO_OK;
    }

    size_t capacity = builder->capacity == 0U ? 64U : builder->capacity;

    while (capacity < needed) {
        if (capacity > SIZE_MAX / 2U) {
            capacity = needed;
            break;
        }

        capacity *= 2U;
    }

    char *data = realloc(builder->data, capacity);

    if (data == NULL) {
        return MANO_ERR_ALLOC;
    }

    builder->data = data;
    builder->capacity = capacity;
    return MANO_OK;
}

static mano_status_t builder_append(mano_text_builder_t *builder,
                                    const char *text, size_t size) {
    if (size == 0U) {
        return MANO_OK;
    }

    if (text == NULL) {
        return MANO_ERR_INVALID;
    }

    const mano_status_t reserved = builder_reserve(builder, size);

    if (reserved != MANO_OK) {
        return reserved;
    }

    memcpy(builder->data + builder->size, text, size);
    builder->size += size;
    builder->data[builder->size] = '\0';
    return MANO_OK;
}

static mano_status_t builder_append_cstr(mano_text_builder_t *builder,
                                         const char *text) {
    return builder_append(builder, text, strlen(text));
}

static char *builder_take(mano_text_builder_t *builder) {
    if (builder->data == NULL) {
        return NULL;
    }

    builder->data[builder->size] = '\0';
    char *result = builder->data;
    builder->data = NULL;
    builder->size = 0U;
    builder->capacity = 0U;
    return result;
}

static char *prompt_build(const char *text, const char *target_language,
                          const mano_term_view_t *terms, size_t term_count) {
    mano_text_builder_t builder = {0};

    if (term_count != 0U) {
        if (builder_append_cstr(&builder, term_header) != MANO_OK) {
            builder_clear(&builder);
            return NULL;
        }

        for (size_t i = 0U; i < term_count; ++i) {
            if (builder_append(&builder, terms[i].source,
                               terms[i].source_size) != MANO_OK ||
                builder_append_cstr(&builder, term_infix) != MANO_OK ||
                builder_append(&builder, terms[i].target,
                               terms[i].target_size) != MANO_OK ||
                builder_append(&builder, "\n", 1U) != MANO_OK) {
                builder_clear(&builder);
                return NULL;
            }
        }

        if (builder_append(&builder, "\n", 1U) != MANO_OK) {
            builder_clear(&builder);
            return NULL;
        }
    }

    if (builder_append_cstr(&builder, instruction) != MANO_OK ||
        builder_append_cstr(&builder, target_language) != MANO_OK ||
        builder_append_cstr(&builder, instruction_tail) != MANO_OK ||
        builder_append_cstr(&builder, text) != MANO_OK) {
        builder_clear(&builder);
        return NULL;
    }

    return builder_take(&builder);
}

static bool contains_text(const char *haystack, size_t haystack_size,
                          const char *needle, size_t needle_size) {
    if (needle_size == 0U || needle_size > haystack_size) {
        return false;
    }

    for (size_t i = 0U; i <= haystack_size - needle_size; ++i) {
        if (memcmp(haystack + i, needle, needle_size) == 0) {
            return true;
        }
    }

    return false;
}

static char *strip_markers(const char *text, size_t text_size) {
    mano_text_builder_t builder = {0};
    size_t pos = 0U;

    while (pos < text_size) {
        if (text[pos] == '<') {
            size_t stop = pos + 1U;

            while (stop < text_size && text[stop] != '>' &&
                   stop - pos < marker_bytes) {
                ++stop;
            }

            if (stop < text_size && text[stop] == '>' &&
                contains_text(text + pos, stop - pos, "hy_", 3U)) {
                pos = stop + 1U;
                continue;
            }
        }

        if (builder_append(&builder, text + pos, 1U) != MANO_OK) {
            builder_clear(&builder);
            return NULL;
        }

        ++pos;
    }

    return builder_take(&builder);
}

static bool is_space(char value) {
    return value == ' ' || value == '\t' || value == '\n' || value == '\r' ||
           value == '\v' || value == '\f';
}

static char *trim(const char *text, size_t text_size) {
    size_t begin = 0U;

    while (begin < text_size && is_space(text[begin])) {
        ++begin;
    }

    size_t end = text_size;

    while (end > begin && is_space(text[end - 1U])) {
        --end;
    }

    char *result = malloc(end - begin + 1U);

    if (result == NULL) {
        return NULL;
    }

    memcpy(result, text + begin, end - begin);
    result[end - begin] = '\0';
    return result;
}

static mano_status_t apply_chat_template(mano_text_builder_t *builder,
                                         const mano_translate_message_t *entry,
                                         bool first) {
    if (first && strcmp(entry->role, "system") == 0) {
        return builder_append_cstr(builder, entry->content) != MANO_OK ||
                       builder_append_cstr(builder, holder3_marker) != MANO_OK
                   ? MANO_ERR_ALLOC
                   : MANO_OK;
    }

    if (strcmp(entry->role, "assistant") == 0) {
        return builder_append_cstr(builder, assistant_marker) != MANO_OK ||
                       builder_append_cstr(builder, entry->content) !=
                           MANO_OK ||
                       builder_append_cstr(builder, holder2_marker) != MANO_OK
                   ? MANO_ERR_ALLOC
                   : MANO_OK;
    }

    if (strcmp(entry->role, "user") == 0) {
        return builder_append_cstr(builder, user_marker) != MANO_OK ||
                       builder_append_cstr(builder, entry->content) !=
                           MANO_OK ||
                       builder_append_cstr(builder, assistant_marker) != MANO_OK
                   ? MANO_ERR_ALLOC
                   : MANO_OK;
    }

    return MANO_OK;
}

static char *chat_template(const char *template_text,
                           const mano_translate_message_t *messages,
                           size_t message_count) {
    const size_t template_size = strlen(template_text);

    const bool is_hunyuan =
        (template_size == sizeof hunyuan_name - 1U &&
         memcmp(template_text, hunyuan_name, template_size) == 0) ||
        (contains_text(template_text, template_size, assistant_marker,
                       sizeof assistant_marker - 1U) &&
         contains_text(template_text, template_size, holder3_marker,
                       sizeof holder3_marker - 1U));

    if (!is_hunyuan) {
        return NULL;
    }

    mano_text_builder_t builder = {0};

    for (size_t i = 0U; i < message_count; ++i) {
        if (apply_chat_template(&builder, &messages[i], i == 0U) != MANO_OK) {
            builder_clear(&builder);
            return NULL;
        }
    }

    return builder_take(&builder);
}

static mano_status_t encode_prompt(const mano_text_tokenizer_t *tok,
                                   const mano_translation_request_t *request,
                                   const mano_term_view_t *terms,
                                   size_t term_count,
                                   const mano_model_limits_t *limits,
                                   uint32_t **out_ids, size_t *out_count) {
    *out_ids = NULL;
    *out_count = 0U;

    if (mano_text_tokenizer_vocab_size(tok) != limits->vocab_size) {
        return MANO_ERR_INVALID;
    }

    char *prompt = prompt_build(request->text, request->target_language, terms,
                                term_count);

    if (prompt == NULL) {
        return MANO_ERR_ALLOC;
    }

    const mano_translate_message_t message = {"user", prompt};
    char *chatml = chat_template(hunyuan_name, &message, 1U);

    free(prompt);

    if (chatml == NULL) {
        return MANO_ERR_INVALID;
    }

    char *encoded = chatml;
    const int64_t bos_id = mano_text_tokenizer_bos_id(tok);

    if (!mano_text_tokenizer_add_bos(tok) && bos_id >= 0) {
        const char *bos_piece =
            mano_text_tokenizer_token_text(tok, (uint32_t)bos_id);

        if (bos_piece != NULL) {
            const size_t bos_size = strlen(bos_piece);

            if (bos_size != 0U && bos_size < bos_piece_bytes) {
                char *prefixed = malloc(bos_size + strlen(chatml) + 1U);

                if (prefixed == NULL) {
                    free(chatml);
                    return MANO_ERR_ALLOC;
                }

                memcpy(prefixed, bos_piece, bos_size);
                memcpy(prefixed + bos_size, chatml, strlen(chatml) + 1U);
                free(chatml);
                encoded = prefixed;
            }
        }
    }

    const mano_status_t status = mano_text_tokenizer_encode(
        tok, encoded, strlen(encoded), true, true, out_ids, out_count);

    free(encoded);

    if (status != MANO_OK) {
        return status;
    }

    if (*out_count == 0U || *out_count >= limits->context_size ||
        (size_t)(limits->context_size - (uint32_t)*out_count) <=
            output_margin_tokens) {
        free(*out_ids);
        *out_ids = NULL;
        *out_count = 0U;
        return MANO_ERR_RANGE;
    }

    return MANO_OK;
}

static uint32_t output_budget(size_t prompt_tokens,
                              const mano_model_limits_t *limits) {
    const uint32_t room = limits->context_size - (uint32_t)prompt_tokens;
    uint32_t budget = (uint32_t)prompt_tokens * 2U + min_output_tokens;

    if (budget > max_output_tokens) {
        budget = max_output_tokens;
    }

    return budget < room - output_margin_tokens ? budget
                                                : room - output_margin_tokens;
}

static mano_text_result_t
run_generation(mano_translator_t *translator, mano_text_tokenizer_t *tok,
               const mano_translation_request_t *request,
               const mano_term_view_t *terms, size_t term_count,
               const mano_sampler_params_t *params,
               const mano_model_limits_t *limits) {
    const mano_text_result_t failure = {MANO_ERR_STATE, NULL};
    uint32_t *prompt_tokens = NULL;
    size_t prompt_count = 0U;

    mano_status_t status = encode_prompt(tok, request, terms, term_count,
                                         limits, &prompt_tokens, &prompt_count);

    if (status != MANO_OK) {
        return (mano_text_result_t){status, NULL};
    }

    const uint32_t budget = output_budget(prompt_count, limits);
    mano_sampler_t *chain = mano_sampler_create(*params);

    if (chain == NULL) {
        free(prompt_tokens);
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    uint32_t *sequence = calloc(budget, sizeof *sequence);

    if (sequence == NULL) {
        mano_sampler_destroy(chain);
        free(prompt_tokens);
        return (mano_text_result_t){MANO_ERR_ALLOC, NULL};
    }

    status = mano_model_state_prefill_prompt(translator->model, prompt_tokens,
                                             prompt_count);

    free(prompt_tokens);

    if (status != MANO_OK) {
        mano_sampler_destroy(chain);
        free(sequence);
        return (mano_text_result_t){status, NULL};
    }

    const int64_t eos_id = mano_text_tokenizer_eos_id(tok);
    size_t sequence_count = 0U;

    while (sequence_count < budget) {
        if (mano_cancel_registry_cancelled(mano_cancel_registry_instance())) {
            status = MANO_ERR_CANCELLED;
            break;
        }

        status = mano_sampler_apply(chain,
                                    mano_model_state_logits(translator->model));

        if (status != MANO_OK) {
            break;
        }

        int32_t token = 0;

        status = mano_sampler_token(chain, &token);

        if (status != MANO_OK) {
            break;
        }

        mano_sampler_accept(chain, token);

        if (eos_id >= 0 && (int64_t)token == eos_id) {
            break;
        }

        const uint32_t next = (uint32_t)token;
        sequence[sequence_count++] = next;

        status = mano_model_state_forward(translator->model, &next, 1U);

        if (status != MANO_OK) {
            break;
        }
    }

    mano_sampler_destroy(chain);
    char *decoded = NULL;

    if (status == MANO_OK) {
        status = mano_text_tokenizer_decode(tok, sequence, sequence_count,
                                            false, &decoded);
    }

    free(sequence);

    if (status != MANO_OK) {
        free(decoded);
        return (mano_text_result_t){status, NULL};
    }

    char *clean = strip_markers(decoded, strlen(decoded));

    free(decoded);

    if (clean == NULL) {
        return failure;
    }

    char *result = trim(clean, strlen(clean));

    free(clean);

    if (result == NULL || result[0] == '\0') {
        free(result);
        return (mano_text_result_t){MANO_ERR_STATE, NULL};
    }

    return (mano_text_result_t){MANO_OK, result};
}

mano_translator_t *mano_translator_create(const char *path) {
    if (path == NULL) {
        return NULL;
    }

    mano_translator_t *translator = calloc(1U, sizeof *translator);

    if (translator == NULL) {
        return NULL;
    }

    translator->model = mano_model_state_create();

    if (translator->model == NULL ||
        mano_model_state_load(translator->model, path) != MANO_OK) {
        mano_translator_destroy(translator);
        return NULL;
    }

    return translator;
}

void mano_translator_destroy(mano_translator_t *translator) {
    if (translator == NULL) {
        return;
    }

    mano_model_state_destroy(translator->model);
    free(translator);
}

mano_status_t mano_translator_prefill_prompt(mano_translator_t *translator,
                                             const uint32_t *tokens,
                                             size_t token_count) {
    if (translator == NULL) {
        return MANO_ERR_INVALID;
    }

    return mano_model_state_prefill_prompt(translator->model, tokens,
                                           token_count);
}

mano_status_t mano_translator_step(mano_translator_t *translator,
                                   uint32_t token) {
    if (translator == NULL) {
        return MANO_ERR_INVALID;
    }

    return mano_model_state_forward(translator->model, &token, 1U);
}

size_t mano_translator_gpu_plan_layers(const mano_translator_t *translator,
                                       size_t budget_bytes, size_t *out_bytes) {
    if (translator == NULL) {
        if (out_bytes != NULL) {
            *out_bytes = 0U;
        }

        return 0U;
    }

    return mano_model_state_gpu_plan_layers(translator->model, budget_bytes,
                                            out_bytes);
}

size_t mano_translator_gpu_fixed_bytes(const mano_translator_t *translator) {
    return translator != NULL
               ? mano_model_state_gpu_fixed_bytes(translator->model)
               : 0U;
}

mano_status_t mano_translator_gpu_attach(mano_translator_t *translator,
                                         uint32_t requested_layers,
                                         uint32_t *out_layers) {
    if (translator == NULL) {
        return MANO_ERR_INVALID;
    }

    return mano_model_state_attach_gpu(translator->model, requested_layers,
                                       out_layers);
}

void mano_translator_gpu_detach(mano_translator_t *translator) {
    if (translator != NULL) {
        mano_model_state_detach_gpu(translator->model);
    }
}

void mano_translator_gpu_bind_device(mano_translator_t *translator,
                                     mano_device_t *device) {
    if (translator != NULL) {
        mano_model_state_gpu(translator->model)->device = device;
    }
}

mano_text_result_t mano_translator_translate(
    mano_translator_t *translator, mano_text_tokenizer_t *tok,
    const mano_translation_request_t *request, const mano_term_view_t *terms,
    size_t term_count, const mano_sampler_params_t *params) {
    if (translator == NULL || tok == NULL || request == NULL ||
        request->text == NULL || (term_count > 0U && terms == NULL)) {
        return (mano_text_result_t){MANO_ERR_INVALID, NULL};
    }

    // The chat template carries only the target language and the C API has no
    // source language to pass, so the request's field stays unused.
    (void)request->source_language;
    (void)request->source_language_size;

    mano_sampler_params_t chain_params;

    if (params != NULL) {
        chain_params = *params;

        chain_params.vocab_size =
            mano_model_state_vocab_size(translator->model);
    } else {
        chain_params = mano_model_state_default_params(translator->model);
    }

    const mano_model_limits_t limits = {
        mano_model_state_vocab_size(translator->model),
        mano_model_state_context_size(translator->model),
    };

    return run_generation(translator, tok, request, terms, term_count,
                          &chain_params, &limits);
}
