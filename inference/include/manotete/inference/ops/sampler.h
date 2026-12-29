#ifndef MANO_INFERENCE_OPS_SAMPLER_H
#define MANO_INFERENCE_OPS_SAMPLER_H

#include <stdbool.h>
#include <stdint.h>

#include "manotete/inference/ops/sampler_types.h"
#include "manotete/inference/status.h"

/// Applies the llama.cpp stage order — penalties, top-k, top-p, temperature,
/// distribution — to a logit row and yields one token. The chain keeps its
/// penalty history, so one handle serves one generation and is reset between
/// generations.
typedef struct mano_sampler mano_sampler_t;

/// @param params Chain configuration; a zero vocabulary, a negative penalty
/// history length or a negative top-k is rejected.
/// @return The sampler, or NULL when the parameters are invalid or it cannot be
/// allocated.
mano_sampler_t *mano_sampler_create(mano_sampler_params_t params);

/// Releases the sampler; NULL is a no-op.
void mano_sampler_destroy(mano_sampler_t *sampler);

/// Clears the penalty history and rewinds the generator to the seed.
void mano_sampler_reset(mano_sampler_t *sampler);

/// Runs the chain over one logit row of `params.vocab_size` values.
/// @return OK, or ERR_INVALID for a NULL argument.
mano_status_t mano_sampler_apply(mano_sampler_t *sampler, const float *logits);

/// Feeds one produced token back into the repetition penalty history.
void mano_sampler_accept(mano_sampler_t *sampler, int32_t token);

/// @param out Receives the sampled token when this returns OK.
/// @return OK, or ERR_STATE before the first apply or when filtering left no
/// candidate.
mano_status_t mano_sampler_token(const mano_sampler_t *sampler,
                                 int32_t *out_token);

#endif // MANO_INFERENCE_OPS_SAMPLER_H
