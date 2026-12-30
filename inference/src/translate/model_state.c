#include "manotete/inference/translate/model_state.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/inference/cancel_registry.h"
#include "manotete/inference/gpu/device.h"
#include "manotete/inference/model/gguf.h"
#include "manotete/inference/model/weights.h"
#include "manotete/inference/model/weights_types.h"
#include "manotete/inference/ops/attention.h"
#include "manotete/inference/ops/tensor.h"
#include "manotete/inference/ops/weights.h"
#include "manotete/inference/translate/cache_table.h"
#include "manotete/inference/translate/gpu_pipeline_state.h"
#include "manotete/inference/translate/model_state_types.h"

#define MANO_GGUF_KEY(literal) literal, sizeof(literal) - 1U

static const float repeat_penalty = 1.05F;
static const int32_t penalty_last_n = 64;
static const uint32_t sampler_seed = 42U;
static const size_t arena_bytes = (size_t)48U * 1024U * 1024U;

typedef struct mano_model_weight_entry {
    const char *suffix;
    size_t suffix_size;
    mano_packed_weight_t **weight;
} mano_model_weight_entry_t;

static bool cancelled(void) {
    return mano_cancel_registry_cancelled(mano_cancel_registry_instance());
}

int mano_translate_cached_n_kv(const mano_kv_cache_t *caches, uint32_t index) {
    if (caches == NULL) {
        return 0;
    }

    const mano_model_cache_table_t *table =
        (const mano_model_cache_table_t *)(const void *)caches;

    if (index >= table->count || table->items[index] == NULL) {
        return 0;
    }

    return mano_kv_cache_n_kv(table->items[index]);
}

void mano_translate_cache_advance(const mano_kv_cache_t *caches, uint32_t index,
                                  int delta) {
    if (caches == NULL) {
        return;
    }

    const mano_model_cache_table_t *table =
        (const mano_model_cache_table_t *)(const void *)caches;

    if (index >= table->count || table->items[index] == NULL) {
        return;
    }

    mano_kv_cache_set_n_kv(table->items[index],
                           mano_kv_cache_n_kv(table->items[index]) + delta);
}

static bool gguf_u32(const mano_gguf_t *ctx, const char *key, size_t key_size,
                     uint32_t *out) {
    const mano_gguf_value_t *value = mano_gguf_value(ctx, key, key_size);

    if (value == NULL || value->type != MANO_GGUF_TYPE_UINT32 ||
        value->scalar < 0 || value->scalar > (int64_t)UINT32_MAX) {
        return false;
    }

    *out = (uint32_t)value->scalar;
    return true;
}

static bool gguf_f32(const mano_gguf_t *ctx, const char *key, size_t key_size,
                     float *out) {
    const mano_gguf_value_t *value = mano_gguf_value(ctx, key, key_size);

    if (value == NULL || value->type != MANO_GGUF_TYPE_FLOAT32) {
        return false;
    }

    *out = (float)value->real;
    return true;
}

static bool gguf_f64(const mano_gguf_t *ctx, const char *key, size_t key_size,
                     double *out) {
    const mano_gguf_value_t *value = mano_gguf_value(ctx, key, key_size);

    if (value == NULL || value->type != MANO_GGUF_TYPE_FLOAT64) {
        return false;
    }

    *out = value->real;
    return true;
}

static mano_status_t read_config(mano_model_state_t *state,
                                 const mano_gguf_t *ctx) {
    const char *architecture = NULL;

    if (mano_gguf_read_text(ctx, MANO_GGUF_KEY("general.architecture"),
                            &architecture) != MANO_OK ||
        architecture == NULL || strcmp(architecture, "hunyuan-dense") != 0) {
        return MANO_ERR_UNSUPPORTED;
    }

    if (!gguf_u32(ctx, MANO_GGUF_KEY("hunyuan-dense.block_count"),
                  &state->n_layer) ||
        !gguf_u32(ctx, MANO_GGUF_KEY("hunyuan-dense.embedding_length"),
                  &state->n_embd) ||
        !gguf_u32(ctx, MANO_GGUF_KEY("hunyuan-dense.attention.head_count"),
                  &state->n_head)) {
        return MANO_ERR_NOT_FOUND;
    }

    state->n_kv_head = state->n_head;

    if (!gguf_u32(ctx, MANO_GGUF_KEY("hunyuan-dense.attention.head_count_kv"),
                  &state->n_kv_head)) {
        state->n_kv_head = state->n_head;
    }

    if (state->n_layer == 0U || state->n_embd == 0U || state->n_head == 0U ||
        state->n_kv_head == 0U || state->n_head % state->n_kv_head != 0U) {
        return MANO_ERR_INVALID;
    }

    state->head_dim = state->n_embd % state->n_head == 0U
                          ? state->n_embd / state->n_head
                          : 0U;

    uint32_t key_length = 0U;

    if (gguf_u32(ctx, MANO_GGUF_KEY("hunyuan-dense.attention.key_length"),
                 &key_length) &&
        key_length != 0U) {
        state->head_dim = key_length;
    }

    if (state->head_dim == 0U) {
        return MANO_ERR_INVALID;
    }

    state->rope_freq_base = 10000.0F;
    double freq_base = 0.0;

    if (gguf_f64(ctx, MANO_GGUF_KEY("hunyuan-dense.rope.freq_base"),
                 &freq_base)) {
        state->rope_freq_base = (float)freq_base;
    } else {
        float freq_base_32 = 0.0F;

        if (gguf_f32(ctx, MANO_GGUF_KEY("hunyuan-dense.rope.freq_base"),
                     &freq_base_32)) {
            state->rope_freq_base = freq_base_32;
        }
    }

    size_t token_index = 0U;

    if (mano_gguf_find_tensor(ctx, MANO_GGUF_KEY("token_embd.weight"),
                              &token_index) != MANO_OK) {
        return MANO_ERR_NOT_FOUND;
    }

    const mano_gguf_tensor_t *tensor = mano_gguf_tensor_at(ctx, token_index);

    if (tensor == NULL || tensor->dim_count < 2U || tensor->dims[1] == 0U ||
        tensor->dims[1] > (uint64_t)UINT32_MAX) {
        return MANO_ERR_INVALID;
    }

    state->vocab_size = (uint32_t)tensor->dims[1];
    state->context_size = MANO_TRANSLATE_CONTEXT_TOKENS;
    state->batch_size = MANO_TRANSLATE_BATCH_TOKENS;
    state->sampling_top_k = 20;
    state->sampling_top_p = 0.8F;
    state->sampling_temp = 0.7F;

    uint32_t top_k = 0U;

    if (gguf_u32(ctx, MANO_GGUF_KEY("general.sampling.top_k"), &top_k)) {
        state->sampling_top_k = (int32_t)top_k;
    }

    gguf_f32(ctx, MANO_GGUF_KEY("general.sampling.top_p"),
             &state->sampling_top_p);

    gguf_f32(ctx, MANO_GGUF_KEY("general.sampling.temp"),
             &state->sampling_temp);

    return MANO_OK;
}

static mano_status_t load_head(mano_model_state_t *state,
                               const mano_gguf_t *ctx) {
    mano_weight_loader_t *loader = mano_weight_loader_create(ctx);

    if (loader == NULL) {
        return MANO_ERR_ALLOC;
    }

    mano_status_t status = mano_weight_loader_load(
        loader, MANO_GGUF_KEY("token_embd.weight"), &state->token_embd);

    if (status != MANO_OK) {
        mano_weight_loader_destroy(loader);
        return status;
    }

    status = mano_weight_loader_load_float(
        loader, MANO_GGUF_KEY("output_norm.weight"), &state->output_norm,
        &state->output_norm_count);

    if (status == MANO_OK) {
        size_t output_index = 0U;

        if (mano_gguf_find_tensor(ctx, MANO_GGUF_KEY("output.weight"),
                                  &output_index) == MANO_OK) {
            status = mano_weight_loader_load(
                loader, MANO_GGUF_KEY("output.weight"), &state->output);
        }
    }

    mano_weight_loader_destroy(loader);

    if (status != MANO_OK) {
        return status;
    }

    state->layers = calloc(state->n_layer, sizeof *state->layers);
    state->cache_table = calloc(1U, sizeof *state->cache_table);

    if (state->layers == NULL || state->cache_table == NULL) {
        return MANO_ERR_ALLOC;
    }

    state->cache_table->count = state->n_layer;

    state->cache_table->items =
        calloc(state->n_layer, sizeof *state->cache_table->items);

    if (state->cache_table->items == NULL) {
        return MANO_ERR_ALLOC;
    }

    for (uint32_t i = 0U; i < state->n_layer; ++i) {
        mano_kv_cache_t *cache = mano_kv_cache_create();

        if (cache == NULL) {
            return MANO_ERR_ALLOC;
        }

        state->cache_table->items[i] = cache;

        status =
            mano_kv_cache_init(cache, (int)state->n_kv_head,
                               (int)state->context_size, (int)state->head_dim);

        if (status != MANO_OK) {
            return status;
        }

        if (cancelled()) {
            return MANO_ERR_CANCELLED;
        }
    }

    return MANO_OK;
}

static mano_status_t load_float(mano_weight_loader_t *loader,
                                const char *prefix, size_t prefix_size,
                                const char *suffix, size_t suffix_size,
                                uint32_t index, float **out,
                                size_t *out_count) {
    char name[128];

    if (prefix_size + suffix_size + 16U >= sizeof name) {
        return MANO_ERR_RANGE;
    }

    const int written = snprintf(name, sizeof name, "%.*s%u.%s",
                                 (int)prefix_size, prefix, index, suffix);

    if (written < 0 || (size_t)written >= sizeof name) {
        return MANO_ERR_RANGE;
    }

    return mano_weight_loader_load_float(loader, name, (size_t)written, out,
                                         out_count);
}

static mano_status_t load_layers(mano_model_state_t *state,
                                 const mano_gguf_t *ctx) {
    static const char prefix[] = "blk.";
    static const char q_norm[] = "attn_q_norm.weight";
    static const char k_norm[] = "attn_k_norm.weight";
    static const char ffn_up[] = "blk.0.ffn_up.weight";

    mano_weight_loader_t *loader = mano_weight_loader_create(ctx);

    if (loader == NULL) {
        return MANO_ERR_ALLOC;
    }

    for (uint32_t i = 0U; i < state->n_layer; ++i) {
        mano_transformer_block_t *layer = &state->layers[i];

        const mano_model_weight_entry_t entries[] = {
            {"attn_norm.weight", 16U, &layer->attn_norm},
            {"attn_q.weight", 13U, &layer->attn_q},
            {"attn_k.weight", 13U, &layer->attn_k},
            {"attn_v.weight", 13U, &layer->attn_v},
            {"attn_output.weight", 18U, &layer->attn_output},
            {"ffn_norm.weight", 15U, &layer->ffn_norm},
            {"ffn_gate.weight", 15U, &layer->ffn_gate},
            {"ffn_up.weight", 13U, &layer->ffn_up},
            {"ffn_down.weight", 15U, &layer->ffn_down},
        };

        char name[128];

        for (size_t e = 0U; e < sizeof entries / sizeof entries[0]; ++e) {
            const int written = snprintf(name, sizeof name, "%.*s%u.%s",
                                         (int)(sizeof prefix - 1U), prefix, i,
                                         entries[e].suffix);

            if (written < 0 || (size_t)written >= sizeof name) {
                mano_weight_loader_destroy(loader);
                return MANO_ERR_RANGE;
            }

            const mano_status_t status = mano_weight_loader_load(
                loader, name, (size_t)written, entries[e].weight);

            if (status != MANO_OK) {
                mano_weight_loader_destroy(loader);
                return status;
            }
        }

        mano_status_t status = load_float(
            loader, prefix, sizeof prefix - 1U, q_norm, sizeof q_norm - 1U, i,
            &layer->attn_q_norm, &layer->attn_q_norm_count);

        if (status == MANO_OK) {
            status = load_float(loader, prefix, sizeof prefix - 1U, k_norm,
                                sizeof k_norm - 1U, i, &layer->attn_k_norm,
                                &layer->attn_k_norm_count);
        }

        if (status != MANO_OK) {
            mano_weight_loader_destroy(loader);
            return status;
        }

        if (cancelled()) {
            mano_weight_loader_destroy(loader);
            return MANO_ERR_CANCELLED;
        }
    }

    size_t ffn_index = 0U;

    if (mano_gguf_find_tensor(ctx, ffn_up, sizeof ffn_up - 1U, &ffn_index) !=
        MANO_OK) {
        mano_weight_loader_destroy(loader);
        return MANO_ERR_NOT_FOUND;
    }

    const mano_gguf_tensor_t *tensor = mano_gguf_tensor_at(ctx, ffn_index);

    mano_weight_loader_destroy(loader);

    if (tensor == NULL || tensor->dim_count < 2U || tensor->dims[1] == 0U ||
        tensor->dims[1] > (uint64_t)UINT32_MAX) {
        return MANO_ERR_INVALID;
    }

    state->n_ff = (uint32_t)tensor->dims[1];
    return MANO_OK;
}

static mano_status_t prepare_arena(mano_model_state_t *state) {
    state->arena_buffer = malloc(arena_bytes);

    if (state->arena_buffer == NULL) {
        return MANO_ERR_ALLOC;
    }

    state->arena = mano_arena_create_over(state->arena_buffer, arena_bytes);
    state->logits = calloc(state->vocab_size, sizeof *state->logits);

    if (state->arena == NULL || state->logits == NULL) {
        return MANO_ERR_ALLOC;
    }

    return MANO_OK;
}

void mano_model_state_release(mano_model_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_gpu_pipeline_state_detach(&state->gpu);
    mano_packed_weight_destroy(state->token_embd);
    mano_packed_weight_destroy(state->output);
    free(state->output_norm);
    state->token_embd = NULL;
    state->output = NULL;
    state->output_norm = NULL;
    state->output_norm_count = 0U;

    if (state->layers != NULL) {
        for (uint32_t i = 0U; i < state->n_layer; ++i) {
            mano_transformer_block_t *layer = &state->layers[i];

            mano_packed_weight_destroy(layer->attn_norm);
            mano_packed_weight_destroy(layer->attn_q);
            mano_packed_weight_destroy(layer->attn_k);
            mano_packed_weight_destroy(layer->attn_v);
            mano_packed_weight_destroy(layer->attn_output);
            mano_packed_weight_destroy(layer->ffn_norm);
            mano_packed_weight_destroy(layer->ffn_gate);
            mano_packed_weight_destroy(layer->ffn_up);
            mano_packed_weight_destroy(layer->ffn_down);
            free(layer->attn_q_norm);
            free(layer->attn_k_norm);
        }
    }

    free(state->layers);
    state->layers = NULL;

    if (state->cache_table != NULL) {
        for (uint32_t i = 0U; i < state->cache_table->count; ++i) {
            mano_kv_cache_destroy(state->cache_table->items[i]);
        }

        free(state->cache_table->items);
        free(state->cache_table);
        state->cache_table = NULL;
    }

    mano_arena_destroy(state->arena);
    free(state->arena_buffer);
    free(state->logits);
    free(state->cached_tokens);
    state->arena = NULL;
    state->arena_buffer = NULL;
    state->logits = NULL;
    state->cached_tokens = NULL;
    state->cached_token_count = 0U;
    state->n_past = 0U;
}

mano_status_t mano_model_state_load(mano_model_state_t *state,
                                    const char *path) {
    if (state == NULL || path == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_model_state_release(state);

    mano_gguf_t *ctx = mano_gguf_create(path);

    if (ctx == NULL) {
        return MANO_ERR_IO;
    }

    mano_status_t status = MANO_OK;

    if (cancelled()) {
        status = MANO_ERR_CANCELLED;
    } else {
        status = read_config(state, ctx);
    }

    if (status == MANO_OK) {
        status = load_head(state, ctx);
    }

    if (status == MANO_OK) {
        status = load_layers(state, ctx);
    }

    if (status == MANO_OK && cancelled()) {
        status = MANO_ERR_CANCELLED;
    }

    if (status == MANO_OK) {
        status = prepare_arena(state);
    }

    mano_gguf_destroy(ctx);

    if (status != MANO_OK) {
        mano_model_state_release(state);
    }

    return status;
}

mano_model_state_t *mano_model_state_create(void) {
    return calloc(1U, sizeof(mano_model_state_t));
}

void mano_model_state_destroy(mano_model_state_t *state) {
    if (state == NULL) {
        return;
    }

    mano_model_state_release(state);
    free(state);
}

mano_model_view_t mano_model_state_device_view(mano_model_state_t *state) {
    mano_model_view_t view = {0};

    if (state == NULL) {
        return view;
    }

    view.n_embd = state->n_embd;
    view.n_layer = state->n_layer;
    view.n_head = state->n_head;
    view.n_kv_head = state->n_kv_head;
    view.head_dim = state->head_dim;
    view.n_ff = state->n_ff;
    view.context_size = state->context_size;
    view.vocab_size = state->vocab_size;
    view.rms_eps = state->rms_eps;
    view.rope_freq_base = state->rope_freq_base;
    view.token_embd = state->token_embd;
    view.output = state->output;
    view.output_norm = state->output_norm;
    view.layers = state->layers;
    view.caches = (mano_kv_cache_t *)(void *)state->cache_table;
    view.logits = state->logits;
    return view;
}

mano_sampler_params_t
mano_model_state_default_params(const mano_model_state_t *state) {
    mano_sampler_params_t params = {0};

    if (state == NULL) {
        return params;
    }

    params.vocab_size = state->vocab_size;
    params.penalty_last_n = penalty_last_n;
    params.penalty_repeat = repeat_penalty;
    params.penalty_freq = 0.0F;
    params.penalty_present = 0.0F;
    params.top_k = state->sampling_top_k;
    params.top_p = state->sampling_top_p;
    params.top_p_min_keep = 0U;
    params.temperature = state->sampling_temp;
    params.seed = sampler_seed;
    return params;
}

uint32_t mano_model_state_vocab_size(const mano_model_state_t *state) {
    return state != NULL ? state->vocab_size : 0U;
}

uint32_t mano_model_state_context_size(const mano_model_state_t *state) {
    return state != NULL ? state->context_size : 0U;
}

const float *mano_model_state_logits(const mano_model_state_t *state) {
    return state != NULL ? state->logits : NULL;
}

mano_gpu_state_t *mano_model_state_gpu(mano_model_state_t *state) {
    return state != NULL ? &state->gpu : NULL;
}

const mano_gpu_state_t *
mano_model_state_gpu_const(const mano_model_state_t *state) {
    return state != NULL ? &state->gpu : NULL;
}

mano_status_t mano_model_state_attach_gpu(mano_model_state_t *state,
                                          uint32_t requested_layers,
                                          uint32_t *out_layers) {
    if (state == NULL || out_layers == NULL) {
        return MANO_ERR_INVALID;
    }

    *out_layers = 0U;

    if (state->gpu.device == NULL) {
        return MANO_ERR_STATE;
    }

    const mano_model_view_t view = mano_model_state_device_view(state);

    mano_gpu_pipeline_state_t *pipeline =
        mano_gpu_pipeline_state_create(&state->gpu, &view);

    if (pipeline == NULL) {
        return MANO_ERR_ALLOC;
    }

    const mano_status_t status =
        mano_gpu_pipeline_state_attach(pipeline, requested_layers, out_layers);

    mano_gpu_pipeline_state_destroy(pipeline);
    return status;
}

void mano_model_state_detach_gpu(mano_model_state_t *state) {
    if (state != NULL) {
        mano_gpu_pipeline_state_detach(&state->gpu);
    }
}

size_t mano_model_state_gpu_fixed_bytes(const mano_model_state_t *state) {
    if (state == NULL) {
        return 0U;
    }

    const mano_model_view_t view =
        mano_model_state_device_view((mano_model_state_t *)state);

    return mano_gpu_pipeline_state_fixed_bytes(&view);
}

size_t mano_model_state_gpu_plan_layers(const mano_model_state_t *state,
                                        size_t budget_bytes,
                                        size_t *out_bytes) {
    if (state == NULL) {
        if (out_bytes != NULL) {
            *out_bytes = 0U;
        }

        return 0U;
    }

    const mano_model_view_t view =
        mano_model_state_device_view((mano_model_state_t *)state);

    return mano_gpu_pipeline_state_plan_layers(&view, budget_bytes, out_bytes);
}
