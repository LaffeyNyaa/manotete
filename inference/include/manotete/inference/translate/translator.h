#ifndef MANO_INFERENCE_TRANSLATE_TRANSLATOR_H
#define MANO_INFERENCE_TRANSLATE_TRANSLATOR_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/ops/sampler_types.h"
#include "manotete/inference/status.h"
#include "manotete/inference/text/tokenizer.h"
#include "manotete/inference/text_result_types.h"
#include "manotete/inference/translate/translator_types.h"

/// The hunyuan-dense translation model.
typedef struct mano_translator mano_translator_t;

/// @param path NUL-terminated GGUF file path.
/// @return NULL when loading fails or cancellation is requested.
mano_translator_t *mano_translator_create(const char *path);

void mano_translator_destroy(mano_translator_t *translator);

/// Teacher forces a prompt after the longest KV prefix shared with the previous
/// prompt, so a repeated instruction block is not run again.
mano_status_t mano_translator_prefill_prompt(mano_translator_t *translator,
                                             const uint32_t *tokens,
                                             size_t token_count);

mano_status_t mano_translator_step(mano_translator_t *translator,
                                   uint32_t token);

/// @param out_bytes Optional receiver for the weight bytes of the planned
/// layers.
/// @return How many layers fit `budget_bytes`.
size_t mano_translator_gpu_plan_layers(const mano_translator_t *translator,
                                       size_t budget_bytes, size_t *out_bytes);

size_t mano_translator_gpu_fixed_bytes(const mano_translator_t *translator);

/// Makes layers resident on the device, which must outlive the model.
/// @param out_layers Receiver for the count that became resident.
/// @return OK, ERR_CANCELLED, or a device error.
mano_status_t mano_translator_gpu_attach(mano_translator_t *translator,
                                         uint32_t requested_layers,
                                         uint32_t *out_layers);

void mano_translator_gpu_detach(mano_translator_t *translator);

/// Replicates the prompt format, sampling chain and postprocessing of the
/// historical llama.cpp translator so output stays comparable with it.
/// @param tok Tokenizer whose vocabulary matches the loaded model.
/// @param request Borrowed request fields.
/// @param terms Borrowed glossary pairs of `term_count` entries.
/// @param params Optional sampling parameters; NULL uses the model defaults.
/// @return OK with a malloc'd NUL-terminated translation, or an error status.
mano_text_result_t mano_translator_translate(
    mano_translator_t *translator, mano_text_tokenizer_t *tok,
    const mano_translation_request_t *request, const mano_term_view_t *terms,
    size_t term_count, const mano_sampler_params_t *params);

#endif // MANO_INFERENCE_TRANSLATE_TRANSLATOR_H
