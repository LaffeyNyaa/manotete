#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/inference/ops/attention.h"
#include "manotete/inference/ops/dequantizer.h"
#include "manotete/inference/ops/linear_solver.h"
#include "manotete/inference/ops/rope.h"
#include "manotete/inference/ops/tensor.h"
#include "manotete/inference/ops/tensor_view.h"
#include "manotete/inference/ops/weights.h"
#include "manotete/inference/translate/cache_table.h"
#include "manotete/inference/translate/gpu_pipeline_state.h"
#include "manotete/inference/translate/model_state.h"
#include "manotete/inference/translate/model_state_types.h"

typedef struct mano_model_scratch {
    float *x;
    float *normed;
    float *q_raw;
    float *q;
    float *qn;
    float *k_raw;
    float *k;
    float *kn;
    float *v_raw;
    float *v;
    float *attended;
    float *merged;
    float *gate;
    float *up;
    float *hidden;
    float *delta;
} mano_model_scratch_t;

typedef struct mano_model_block_inputs {
    const mano_model_scratch_t *scratch;
    const int32_t *positions;
    uint32_t rows;
    uint32_t kv_dim;
    mano_pass_state_t *pass;
} mano_model_block_inputs_t;

static float *alloc_rows(mano_arena_t *arena, uint32_t rows, uint32_t width) {
    void *ptr = NULL;

    if (mano_arena_alloc(arena, (size_t)rows * (size_t)width * sizeof(float),
                         &ptr) != MANO_OK) {
        return NULL;
    }

    return (float *)ptr;
}

static mano_status_t alloc_scratch(const mano_model_state_t *state,
                                   mano_model_scratch_t *scratch,
                                   uint32_t rows) {
    const uint32_t q_width = state->n_head * state->head_dim;
    const uint32_t kv_width = state->n_kv_head * state->head_dim;

    float **const cells[] = {
        &scratch->x,     &scratch->normed, &scratch->q_raw,    &scratch->q,
        &scratch->qn,    &scratch->k_raw,  &scratch->k,        &scratch->kn,
        &scratch->v_raw, &scratch->v,      &scratch->attended, &scratch->merged,
        &scratch->gate,  &scratch->up,     &scratch->hidden,   &scratch->delta,
    };

    const uint32_t widths[] = {
        state->n_embd, state->n_embd, q_width,     q_width,
        q_width,       kv_width,      kv_width,    kv_width,
        kv_width,      kv_width,      q_width,     state->n_embd,
        state->n_ff,   state->n_ff,   state->n_ff, state->n_embd,
    };

    memset(scratch, 0, sizeof *scratch);

    for (size_t i = 0U; i < sizeof cells / sizeof cells[0]; ++i) {
        *cells[i] = alloc_rows(state->arena, rows, widths[i]);

        if (*cells[i] == NULL) {
            return MANO_ERR_ALLOC;
        }
    }

    return MANO_OK;
}

static void view_rms_norm(float *dst, int count, const float *x,
                          const float *weight, int rows, int dim, float eps) {
    mano_tensor_view_t *view = mano_tensor_view_create(dst, count);

    if (view != NULL) {
        const mano_rms_norm_inputs_t inputs = {x, weight};
        const mano_norm_shape_t shape = {rows, dim, eps};

        mano_tensor_view_rms_norm(view, inputs, shape);
        mano_tensor_view_destroy(view);
    }
}

static void view_add(float *dst, int count, const float *a, const float *b) {
    mano_tensor_view_t *view = mano_tensor_view_create(dst, count);

    if (view != NULL) {
        const mano_pair_inputs_t inputs = {a, b};
        mano_tensor_view_add(view, inputs, count);
        mano_tensor_view_destroy(view);
    }
}

static void view_swiglu(float *dst, int count, const float *gate,
                        const float *up) {
    mano_tensor_view_t *view = mano_tensor_view_create(dst, count);

    if (view != NULL) {
        const mano_swiglu_inputs_t inputs = {gate, up};
        mano_tensor_view_swiglu(view, inputs, count);
        mano_tensor_view_destroy(view);
    }
}

static void view_split(float *dst, int count, const float *src, int seq,
                       int n_head, int head_dim) {
    mano_tensor_view_t *view = mano_tensor_view_create(dst, count);

    if (view != NULL) {
        const mano_head_layout_t layout = {seq, n_head, head_dim};
        mano_tensor_view_split_heads(view, src, layout);
        mano_tensor_view_destroy(view);
    }
}

static void view_merge(float *dst, int count, const float *src, int seq,
                       int n_head, int head_dim) {
    mano_tensor_view_t *view = mano_tensor_view_create(dst, count);

    if (view != NULL) {
        const mano_head_layout_t layout = {seq, n_head, head_dim};
        mano_tensor_view_merge_heads(view, src, layout);
        mano_tensor_view_destroy(view);
    }
}

static mano_status_t linear(mano_model_state_t *state, float *dst,
                            const float *x, const mano_packed_weight_t *weight,
                            int seq, int in_dim, int out_dim) {
    mano_linear_solver_t *solver = mano_linear_solver_create(dst, state->arena);

    if (solver == NULL) {
        return MANO_ERR_ALLOC;
    }

    const mano_linear_shape_t shape = {seq, in_dim, out_dim};
    const mano_linear_options_t options = {false, false};

    const mano_status_t status = mano_linear_solver_linear(
        solver, x, mano_packed_weight_data(weight),
        mano_packed_weight_type(weight), shape, options);

    mano_linear_solver_destroy(solver);
    return status;
}

static mano_status_t final_cpu(mano_model_state_t *state, const float *x,
                               uint32_t rows) {
    float *final_normed = alloc_rows(state->arena, 1U, state->n_embd);

    if (final_normed == NULL) {
        return MANO_ERR_ALLOC;
    }

    view_rms_norm(final_normed, (int)state->n_embd,
                  x + (size_t)(rows - 1U) * state->n_embd, state->output_norm,
                  1, (int)state->n_embd, state->rms_eps);

    const mano_packed_weight_t *output_weights =
        state->output != NULL && mano_packed_weight_data(state->output) != NULL
            ? state->output
            : state->token_embd;

    return linear(state, state->logits, final_normed, output_weights, 1,
                  (int)state->n_embd, (int)state->vocab_size);
}

static mano_status_t run_attention(mano_model_state_t *state,
                                   const mano_model_scratch_t *scratch,
                                   const mano_model_block_inputs_t *in,
                                   uint32_t layer) {
    const uint32_t rows = in->rows;
    const mano_transformer_block_t *block = &state->layers[layer];
    const int seq = (int)rows;
    const int q_width = (int)(state->n_head * state->head_dim);
    const int kv_width = (int)in->kv_dim;

    view_rms_norm(scratch->normed, (int)(rows * state->n_embd), scratch->x,
                  mano_packed_weight_data(block->attn_norm), seq,
                  (int)state->n_embd, state->rms_eps);

    if (linear(state, scratch->q_raw, scratch->normed, block->attn_q, seq,
               (int)state->n_embd, q_width) != MANO_OK ||
        linear(state, scratch->k_raw, scratch->normed, block->attn_k, seq,
               (int)state->n_embd, kv_width) != MANO_OK ||
        linear(state, scratch->v_raw, scratch->normed, block->attn_v, seq,
               (int)state->n_embd, kv_width) != MANO_OK) {
        return MANO_ERR_STATE;
    }

    view_split(scratch->q, (int)(rows * state->n_head * state->head_dim),
               scratch->q_raw, seq, (int)state->n_head, (int)state->head_dim);

    view_split(scratch->k, (int)(rows * state->n_kv_head * state->head_dim),
               scratch->k_raw, seq, (int)state->n_kv_head,
               (int)state->head_dim);

    view_split(scratch->v, (int)(rows * state->n_kv_head * state->head_dim),
               scratch->v_raw, seq, (int)state->n_kv_head,
               (int)state->head_dim);

    if (mano_rope_1d(scratch->q, in->positions, (int)state->n_head, seq,
                     (int)state->head_dim, state->rope_freq_base,
                     state->arena) != MANO_OK ||
        mano_rope_1d(scratch->k, in->positions, (int)state->n_kv_head, seq,
                     (int)state->head_dim, state->rope_freq_base,
                     state->arena) != MANO_OK) {
        return MANO_ERR_STATE;
    }

    view_rms_norm(scratch->qn, (int)(rows * state->n_head * state->head_dim),
                  scratch->q, block->attn_q_norm, (int)(rows * state->n_head),
                  (int)state->head_dim, state->rms_eps);

    view_rms_norm(scratch->kn, (int)(rows * state->n_kv_head * state->head_dim),
                  scratch->k, block->attn_k_norm,
                  (int)(rows * state->n_kv_head), (int)state->head_dim,
                  state->rms_eps);

    mano_kv_cache_t *cache = state->cache_table->items[layer];

    int position = 0;

    if (mano_kv_cache_append(cache, scratch->kn, scratch->v, seq, &position) !=
        MANO_OK) {
        return MANO_ERR_RANGE;
    }

    if (mano_kv_cache_attention_kv(cache, scratch->qn, (int)state->n_head, seq,
                                   scratch->attended,
                                   state->arena) != MANO_OK) {
        return MANO_ERR_STATE;
    }

    view_merge(scratch->merged, (int)(rows * state->n_embd), scratch->attended,
               seq, (int)state->n_head, (int)state->head_dim);

    if (linear(state, scratch->delta, scratch->merged, block->attn_output, seq,
               (int)state->n_embd, (int)state->n_embd) != MANO_OK) {
        return MANO_ERR_STATE;
    }

    view_add(scratch->x, (int)(rows * state->n_embd), scratch->x,
             scratch->delta);

    return MANO_OK;
}

static mano_status_t run_ffn(mano_model_state_t *state,
                             const mano_model_scratch_t *scratch,
                             const mano_model_block_inputs_t *in,
                             uint32_t layer) {
    const uint32_t rows = in->rows;
    const mano_transformer_block_t *block = &state->layers[layer];
    const int seq = (int)rows;

    view_rms_norm(scratch->normed, (int)(rows * state->n_embd), scratch->x,
                  mano_packed_weight_data(block->ffn_norm), seq,
                  (int)state->n_embd, state->rms_eps);

    if (linear(state, scratch->gate, scratch->normed, block->ffn_gate, seq,
               (int)state->n_embd, (int)state->n_ff) != MANO_OK ||
        linear(state, scratch->up, scratch->normed, block->ffn_up, seq,
               (int)state->n_embd, (int)state->n_ff) != MANO_OK) {
        return MANO_ERR_STATE;
    }

    view_swiglu(scratch->hidden, (int)(rows * state->n_ff), scratch->gate,
                scratch->up);

    if (linear(state, scratch->delta, scratch->hidden, block->ffn_down, seq,
               (int)state->n_ff, (int)state->n_embd) != MANO_OK) {
        return MANO_ERR_STATE;
    }

    view_add(scratch->x, (int)(rows * state->n_embd), scratch->x,
             scratch->delta);

    return MANO_OK;
}

static mano_status_t forward_layers(mano_model_state_t *state,
                                    mano_gpu_pipeline_state_t *pipeline,
                                    const mano_model_block_inputs_t *in) {
    for (uint32_t l = 0U; l < state->n_layer; ++l) {
        if (state->gpu.device != NULL && l < state->gpu.layer_count) {
            if (mano_gpu_pipeline_state_layer(pipeline, l, in->rows,
                                              in->scratch->x,
                                              in->pass) != MANO_GPU_STAGE_OK) {
                return MANO_ERR_STATE;
            }

            continue;
        }

        if (state->gpu.device != NULL) {
            if (mano_gpu_pipeline_state_sync_host(pipeline, in->rows,
                                                  in->scratch->x, in->pass) !=
                MANO_GPU_STAGE_OK) {
                return MANO_ERR_STATE;
            }
        }

        const mano_status_t status = run_attention(state, in->scratch, in, l);

        if (status != MANO_OK) {
            return status;
        }

        const mano_status_t ffn = run_ffn(state, in->scratch, in, l);

        if (ffn != MANO_OK) {
            return ffn;
        }
    }

    return MANO_OK;
}

static mano_status_t embed_tokens(const mano_model_state_t *state,
                                  const mano_model_scratch_t *scratch,
                                  const uint32_t *tokens, size_t seq) {
    mano_dequantizer_t *dequantizer = mano_dequantizer_create();

    if (dequantizer == NULL) {
        return MANO_ERR_ALLOC;
    }

    const void *data = mano_packed_weight_data(state->token_embd);
    const mano_weight_type_t type = mano_packed_weight_type(state->token_embd);

    for (size_t t = 0U; t < seq; ++t) {
        mano_dequantizer_set_output(dequantizer,
                                    scratch->x + t * state->n_embd);

        const mano_status_t status = mano_dequantizer_run_rows(
            dequantizer, type, data, state->n_embd, tokens[t], 1U);

        if (status != MANO_OK) {
            mano_dequantizer_destroy(dequantizer);
            return status;
        }
    }

    mano_dequantizer_destroy(dequantizer);
    return MANO_OK;
}

static mano_status_t forward_tokens(mano_model_state_t *state,
                                    const uint32_t *tokens, size_t seq) {
    if (tokens == NULL || seq == 0U) {
        return MANO_ERR_INVALID;
    }

    if (state->n_past + seq > state->context_size) {
        return MANO_ERR_RANGE;
    }

    if (seq > state->batch_size) {
        return MANO_ERR_RANGE;
    }

    for (size_t t = 0U; t < seq; ++t) {
        if (tokens[t] >= state->vocab_size) {
            return MANO_ERR_RANGE;
        }
    }

    mano_arena_reset(state->arena);
    const mano_model_view_t view = mano_model_state_device_view(state);
    const uint32_t rows = (uint32_t)seq;
    mano_model_scratch_t scratch;

    const mano_status_t scratch_status = alloc_scratch(state, &scratch, rows);

    if (scratch_status != MANO_OK) {
        return scratch_status;
    }

    int32_t positions[MANO_TRANSLATE_BATCH_TOKENS];

    for (size_t t = 0U; t < seq; ++t) {
        positions[t] = (int32_t)(state->n_past + t);
    }

    mano_gpu_pipeline_state_t *pipeline = NULL;

    if (state->gpu.device != NULL) {
        pipeline = mano_gpu_pipeline_state_create(&state->gpu, &view);

        if (pipeline == NULL) {
            return MANO_ERR_ALLOC;
        }
    }

    mano_pass_state_t pass = {0};
    mano_gpu_stage_t gather_state = MANO_GPU_STAGE_FALLBACK;

    if (state->gpu.device != NULL) {
        gather_state = mano_gpu_pipeline_state_begin(pipeline, rows, tokens,
                                                     state->n_past, &pass);

        if (gather_state == MANO_GPU_STAGE_ERROR) {
            mano_gpu_pipeline_state_destroy(pipeline);
            return MANO_ERR_STATE;
        }
    }

    if (gather_state == MANO_GPU_STAGE_FALLBACK) {
        const mano_status_t status = embed_tokens(state, &scratch, tokens, seq);

        if (status != MANO_OK) {
            mano_gpu_pipeline_state_destroy(pipeline);
            return status;
        }
    }

    const mano_model_block_inputs_t in = {
        &scratch, positions, rows, state->n_kv_head * state->head_dim, &pass,
    };

    mano_status_t status = forward_layers(state, pipeline, &in);

    if (status == MANO_OK && state->gpu.device != NULL) {
        const mano_gpu_stage_t end_state =
            mano_gpu_pipeline_state_end(pipeline, rows, scratch.x, &pass);

        if (end_state == MANO_GPU_STAGE_ERROR) {
            status = MANO_ERR_STATE;
        } else if (end_state == MANO_GPU_STAGE_OK) {
            state->n_past += seq;
            mano_gpu_pipeline_state_destroy(pipeline);
            return MANO_OK;
        }
    }

    if (status == MANO_OK) {
        status = final_cpu(state, scratch.x, rows);
    }

    if (status == MANO_OK) {
        state->n_past += seq;
    }

    mano_gpu_pipeline_state_destroy(pipeline);
    return status;
}

mano_status_t mano_model_state_forward(mano_model_state_t *state,
                                       const uint32_t *tokens, size_t seq) {
    if (state == NULL) {
        return MANO_ERR_INVALID;
    }

    return forward_tokens(state, tokens, seq);
}

static mano_status_t prefill_tokens(mano_model_state_t *state,
                                    const uint32_t *tokens,
                                    size_t token_count) {
    if (tokens == NULL && token_count != 0U) {
        return MANO_ERR_INVALID;
    }

    size_t same = 0U;

    const size_t limit = token_count == 0U
                             ? 0U
                             : (state->cached_token_count < token_count - 1U
                                    ? state->cached_token_count
                                    : token_count - 1U);

    while (same < limit && state->cached_tokens[same] == tokens[same]) {
        ++same;
    }

    for (uint32_t i = 0U; i < state->n_layer; ++i) {
        mano_kv_cache_set_n_kv(state->cache_table->items[i], (int)same);
    }

    state->n_past = same;
    const uint32_t *rest = tokens != NULL ? tokens + same : NULL;
    const size_t rest_size = token_count - same;
    size_t offset = 0U;

    while (offset < rest_size) {
        const size_t remaining = rest_size - offset;

        const size_t chunk =
            remaining < state->batch_size ? remaining : state->batch_size;

        const mano_status_t status =
            forward_tokens(state, rest + offset, chunk);

        if (status != MANO_OK) {
            return status;
        }

        offset += chunk;
    }

    uint32_t *copy = NULL;

    if (token_count != 0U) {
        copy = malloc(token_count * sizeof *copy);

        if (copy == NULL) {
            return MANO_ERR_ALLOC;
        }

        memcpy(copy, tokens, token_count * sizeof *copy);
    }

    free(state->cached_tokens);
    state->cached_tokens = copy;
    state->cached_token_count = token_count;
    return MANO_OK;
}

mano_status_t mano_model_state_prefill_prompt(mano_model_state_t *state,
                                              const uint32_t *tokens,
                                              size_t token_count) {
    if (state == NULL) {
        return MANO_ERR_INVALID;
    }

    return prefill_tokens(state, tokens, token_count);
}
