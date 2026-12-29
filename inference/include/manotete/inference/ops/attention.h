#ifndef MANO_INFERENCE_OPS_ATTENTION_H
#define MANO_INFERENCE_OPS_ATTENTION_H

#include "manotete/inference/ops/tensor.h"
#include "manotete/inference/status.h"

/// The copy of one layer's keys and values the decoder attends to. Buffers are
/// laid out as [n_kv_head, max_seq, head_dim] and owned by the handle, so the
/// cache is built once from the model's extents and then only appended to.
typedef struct mano_kv_cache mano_kv_cache_t;

/// @return An empty cache that still needs its extents, or NULL when it cannot
/// be allocated.
mano_kv_cache_t *mano_kv_cache_create(void);

/// Releases the cache and its buffers; NULL is a no-op.
void mano_kv_cache_destroy(mano_kv_cache_t *cache);

/// Sizes the cache for `n_kv_head` heads of `max_seq` positions, replacing any
/// previous buffers.
/// @return OK, ERR_INVALID for a NULL cache or a zero extent, or ERR_ALLOC.
mano_status_t mano_kv_cache_init(mano_kv_cache_t *cache, int n_kv_head,
                                 int max_seq, int head_dim);

/// Appends [n_kv_head, seq, head_dim] keys and values and advances the
/// position.
/// @param seq Current sequence position.
/// @param position Receives the position after appending.
/// @return OK, ERR_INVALID for a NULL argument or a sequence that does not fit
/// the cache.
mano_status_t mano_kv_cache_append(mano_kv_cache_t *cache, const float *k,
                                   const float *v, int seq, int *out_position);

/// Rewinds the position to the start so the next generation overwrites the
/// cache.
void mano_kv_cache_reset(mano_kv_cache_t *cache);

/// @param n_kv Positions written so far.
void mano_kv_cache_set_n_kv(mano_kv_cache_t *cache, int n_kv);

int mano_kv_cache_n_kv_head(const mano_kv_cache_t *cache);

int mano_kv_cache_max_seq(const mano_kv_cache_t *cache);

int mano_kv_cache_head_dim(const mano_kv_cache_t *cache);

int mano_kv_cache_n_kv(const mano_kv_cache_t *cache);

float *mano_kv_cache_keys(mano_kv_cache_t *cache);

const float *mano_kv_cache_keys_const(const mano_kv_cache_t *cache);

float *mano_kv_cache_values(mano_kv_cache_t *cache);

const float *mano_kv_cache_values_const(const mano_kv_cache_t *cache);

/// Attends `seq_q` query rows laid out as [n_q_head, seq_q, head_dim] over the
/// cache, writing `seq_q * n_q_head * head_dim` outputs.
/// @param arena Workspace for the attention scores.
/// @return OK, or ERR_INVALID for a NULL argument or non-positive extents.
mano_status_t mano_kv_cache_attention_kv(const mano_kv_cache_t *cache,
                                         const float *q, int n_q_head,
                                         int seq_q, float *out,
                                         mano_arena_t *arena);

#endif // MANO_INFERENCE_OPS_ATTENTION_H
