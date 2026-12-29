#include "manotete/inference/translate/gpu_pipeline_state.h"

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "manotete/inference/cancel_registry.h"
#include "manotete/inference/gpu/device.h"
#include "manotete/inference/log_sink.h"
#include "manotete/inference/model/weights_types.h"
#include "manotete/inference/ops/weights.h"
#include "manotete/inference/translate/gpu_kernel_shapes.h"
#include "manotete/inference/translate/gpu_layer_executor.h"

struct mano_gpu_pipeline_state {
    mano_gpu_state_t *state;
    // Owned copy so callers may pass a temporary model view.
    mano_model_view_t model;
};

static void clear_gpu_state(mano_gpu_state_t *state) {
    if (state->device != NULL) {
        mano_device_destroy_owned(state->device, MANO_BUFFER_OWNER_TRANSLATION);
    }

    free(state->layers);
    memset(state, 0, sizeof *state);
}

size_t mano_gpu_pipeline_state_fixed_bytes(const mano_model_view_t *model) {
    const uint32_t in_dim = model->n_embd;

    size_t bytes = (size_t)mano_packed_weight_bytes(model->token_embd, in_dim,
                                                    model->vocab_size);

    if (model->output != NULL &&
        mano_packed_weight_data(model->output) != NULL) {
        bytes += (size_t)mano_packed_weight_bytes(model->output, in_dim,
                                                  model->vocab_size);
    }

    bytes += (size_t)in_dim * 4U;
    bytes += mano_gpu_kv_cache_bytes(model) * 2U * (size_t)model->n_layer;
    return bytes;
}

size_t mano_gpu_pipeline_state_plan_layers(const mano_model_view_t *model,
                                           size_t budget_bytes,
                                           size_t *out_bytes) {
    if (out_bytes != NULL) {
        *out_bytes = 0U;
    }

    if (model == NULL || model->layers == NULL) {
        return 0U;
    }

    const uint32_t in_dim = model->n_embd;
    const uint32_t q_rows = model->n_head * model->head_dim;
    const uint32_t kv_rows = model->n_kv_head * model->head_dim;
    size_t total = 0U;
    size_t planned = 0U;

    for (uint32_t i = 0U; i < model->n_layer; ++i) {
        const mano_transformer_block_t *layer = &model->layers[i];
        size_t bytes = 0U;

        bytes += mano_weight_row_bytes(
            mano_packed_weight_type(layer->attn_norm), in_dim);

        bytes += mano_weight_row_bytes(mano_packed_weight_type(layer->ffn_norm),
                                       in_dim);

        bytes += (size_t)model->head_dim * 4U * 2U;

        bytes +=
            (size_t)mano_packed_weight_bytes(layer->attn_q, in_dim, q_rows);

        bytes +=
            (size_t)mano_packed_weight_bytes(layer->attn_k, in_dim, kv_rows);

        bytes +=
            (size_t)mano_packed_weight_bytes(layer->attn_v, in_dim, kv_rows);

        bytes += (size_t)mano_packed_weight_bytes(layer->attn_output, in_dim,
                                                  in_dim);

        bytes += (size_t)mano_packed_weight_bytes(layer->ffn_gate, in_dim,
                                                  model->n_ff);

        bytes += (size_t)mano_packed_weight_bytes(layer->ffn_up, in_dim,
                                                  model->n_ff);

        bytes += (size_t)mano_packed_weight_bytes(layer->ffn_down, model->n_ff,
                                                  in_dim);

        if (total + bytes > budget_bytes) {
            break;
        }

        total += bytes;
        ++planned;
    }

    if (out_bytes != NULL) {
        *out_bytes = total;
    }

    return planned;
}

void mano_gpu_pipeline_state_detach(mano_gpu_state_t *state) {
    if (state != NULL) {
        clear_gpu_state(state);
    }
}

mano_gpu_pipeline_state_t *
mano_gpu_pipeline_state_create(mano_gpu_state_t *state,
                               const mano_model_view_t *model) {
    if (state == NULL || model == NULL) {
        return NULL;
    }

    mano_gpu_pipeline_state_t *pipeline = calloc(1U, sizeof *pipeline);

    if (pipeline == NULL) {
        return NULL;
    }

    pipeline->state = state;
    pipeline->model = *model;
    return pipeline;
}

void mano_gpu_pipeline_state_destroy(mano_gpu_pipeline_state_t *pipeline) {
    free(pipeline);
}

static mano_status_t push_buffer(const mano_gpu_pipeline_state_t *pipeline,
                                 const void *data, size_t size,
                                 mano_buffer_kind_t kind,
                                 mano_buffer_id_t *out_id) {
    *out_id = 0U;

    const mano_status_t status =
        mano_device_create_buffer(pipeline->state->device, size, kind,
                                  MANO_BUFFER_OWNER_TRANSLATION, out_id);

    if (status != MANO_OK) {
        return status;
    }

    const mano_status_t upload = mano_device_buffer_upload(
        pipeline->state->device, *out_id, data, size, 0U);

    if (upload != MANO_OK) {
        mano_device_destroy_buffer(pipeline->state->device, *out_id);
        *out_id = 0U;
        return upload;
    }

    return MANO_OK;
}

static mano_status_t upload_block(const mano_gpu_pipeline_state_t *pipeline,
                                  uint32_t index) {
    mano_device_t *device = pipeline->state->device;
    const mano_model_view_t *model = &pipeline->model;
    const mano_transformer_block_t *layer = &model->layers[index];
    mano_layer_state_t *gpu_layer = &pipeline->state->layers[index];
    const uint32_t in_dim = model->n_embd;
    const uint32_t q_rows = model->n_head * model->head_dim;
    const uint32_t kv_rows = model->n_kv_head * model->head_dim;
    const size_t kv_bytes = mano_gpu_kv_cache_bytes(model);

    if (mano_packed_weight_type(layer->attn_norm) != MANO_WEIGHT_TYPE_F32 ||
        mano_packed_weight_type(layer->ffn_norm) != MANO_WEIGHT_TYPE_F32) {
        return MANO_ERR_UNSUPPORTED;
    }

    const mano_buffer_kind_t storage = MANO_BUFFER_KIND_STORAGE;
    const mano_buffer_kind_t weight = MANO_BUFFER_KIND_WEIGHT;
    mano_status_t status = MANO_OK;

    status = push_buffer(pipeline, mano_packed_weight_data(layer->attn_norm),
                         (size_t)in_dim * 4U, storage, &gpu_layer->attn_norm);

    if (status == MANO_OK) {
        status = push_buffer(pipeline, layer->attn_q_norm,
                             (size_t)model->head_dim * sizeof(float), storage,
                             &gpu_layer->attn_q_norm);
    }

    if (status == MANO_OK) {
        status = push_buffer(pipeline, layer->attn_k_norm,
                             (size_t)model->head_dim * sizeof(float), storage,
                             &gpu_layer->attn_k_norm);
    }

    if (status == MANO_OK) {
        status =
            push_buffer(pipeline, mano_packed_weight_data(layer->ffn_norm),
                        (size_t)in_dim * 4U, storage, &gpu_layer->ffn_norm);
    }

    if (status == MANO_OK) {
        status = push_buffer(
            pipeline, mano_packed_weight_data(layer->attn_q),
            (size_t)mano_packed_weight_bytes(layer->attn_q, in_dim, q_rows),
            weight, &gpu_layer->attn_q);
    }

    if (status == MANO_OK) {
        status = push_buffer(
            pipeline, mano_packed_weight_data(layer->attn_k),
            (size_t)mano_packed_weight_bytes(layer->attn_k, in_dim, kv_rows),
            weight, &gpu_layer->attn_k);
    }

    if (status == MANO_OK) {
        status = push_buffer(
            pipeline, mano_packed_weight_data(layer->attn_v),
            (size_t)mano_packed_weight_bytes(layer->attn_v, in_dim, kv_rows),
            weight, &gpu_layer->attn_v);
    }

    if (status == MANO_OK) {
        status =
            push_buffer(pipeline, mano_packed_weight_data(layer->attn_output),
                        (size_t)mano_packed_weight_bytes(layer->attn_output,
                                                         in_dim, in_dim),
                        weight, &gpu_layer->attn_output);
    }

    if (status == MANO_OK) {
        status = push_buffer(pipeline, mano_packed_weight_data(layer->ffn_gate),
                             (size_t)mano_packed_weight_bytes(
                                 layer->ffn_gate, in_dim, model->n_ff),
                             weight, &gpu_layer->ffn_gate);
    }

    if (status == MANO_OK) {
        status = push_buffer(pipeline, mano_packed_weight_data(layer->ffn_up),
                             (size_t)mano_packed_weight_bytes(
                                 layer->ffn_up, in_dim, model->n_ff),
                             weight, &gpu_layer->ffn_up);
    }

    if (status == MANO_OK) {
        status = push_buffer(pipeline, mano_packed_weight_data(layer->ffn_down),
                             (size_t)mano_packed_weight_bytes(
                                 layer->ffn_down, model->n_ff, in_dim),
                             weight, &gpu_layer->ffn_down);
    }

    if (status == MANO_OK) {
        status = mano_device_create_buffer(device, kv_bytes, storage,
                                           MANO_BUFFER_OWNER_TRANSLATION,
                                           &gpu_layer->cache);
    }

    if (status == MANO_OK) {
        status = mano_device_create_buffer(device, kv_bytes, storage,
                                           MANO_BUFFER_OWNER_TRANSLATION,
                                           &gpu_layer->v_cache);
    }

    if (status != MANO_OK) {
        return status;
    }

    gpu_layer->attn_q_type = mano_packed_weight_type(layer->attn_q);
    gpu_layer->attn_k_type = mano_packed_weight_type(layer->attn_k);
    gpu_layer->attn_v_type = mano_packed_weight_type(layer->attn_v);
    gpu_layer->attn_output_type = mano_packed_weight_type(layer->attn_output);
    gpu_layer->ffn_gate_type = mano_packed_weight_type(layer->ffn_gate);
    gpu_layer->ffn_up_type = mano_packed_weight_type(layer->ffn_up);
    gpu_layer->ffn_down_type = mano_packed_weight_type(layer->ffn_down);
    return MANO_OK;
}

mano_status_t
mano_gpu_pipeline_state_attach(mano_gpu_pipeline_state_t *pipeline,
                               uint32_t requested_layers,
                               uint32_t *out_layers) {
    if (pipeline == NULL || out_layers == NULL) {
        return MANO_ERR_INVALID;
    }

    *out_layers = 0U;

    mano_device_t *device = pipeline->state->device;

    if (device == NULL) {
        return MANO_ERR_STATE;
    }

    clear_gpu_state(pipeline->state);
    pipeline->state->device = device;

    const mano_model_view_t *model = &pipeline->model;

    const uint32_t resident_layers =
        requested_layers < model->n_layer ? requested_layers : model->n_layer;

    if (resident_layers > 0U) {
        pipeline->state->layers =
            calloc(resident_layers, sizeof *pipeline->state->layers);

        if (pipeline->state->layers == NULL) {
            clear_gpu_state(pipeline->state);
            pipeline->state->device = device;
            return MANO_ERR_ALLOC;
        }
    }

    mano_status_t status =
        push_buffer(pipeline, mano_packed_weight_data(model->token_embd),
                    (size_t)mano_packed_weight_bytes(
                        model->token_embd, model->n_embd, model->vocab_size),
                    MANO_BUFFER_KIND_WEIGHT, &pipeline->state->token_embd);

    if (status == MANO_OK) {
        if (model->output != NULL &&
            mano_packed_weight_data(model->output) != NULL) {
            status = push_buffer(
                pipeline, mano_packed_weight_data(model->output),
                (size_t)mano_packed_weight_bytes(model->output, model->n_embd,
                                                 model->vocab_size),
                MANO_BUFFER_KIND_WEIGHT, &pipeline->state->output);
        } else {
            pipeline->state->output = pipeline->state->token_embd;
        }
    }

    if (status == MANO_OK && model->output_norm != NULL) {
        status = push_buffer(
            pipeline, model->output_norm, (size_t)model->n_embd * sizeof(float),
            MANO_BUFFER_KIND_STORAGE, &pipeline->state->output_norm);
    }

    const mano_cancel_registry_t *cancel = mano_cancel_registry_instance();

    for (uint32_t i = 0U; status == MANO_OK && i < resident_layers; ++i) {
        status = upload_block(pipeline, i);

        if (status == MANO_OK && mano_cancel_registry_cancelled(cancel)) {
            status = MANO_ERR_CANCELLED;
        }
    }

    if (status == MANO_OK) {
        bool ready = false;

        if (mano_device_prewarm(device, &ready) != MANO_OK || !ready) {
            status = MANO_ERR_STATE;
        }
    }

    if (status != MANO_OK) {
        clear_gpu_state(pipeline->state);
        pipeline->state->device = device;
        return status;
    }

    pipeline->state->layer_count = resident_layers;
    *out_layers = resident_layers;
    return MANO_OK;
}

static void report_stage_failure(const mano_gpu_pipeline_state_t *pipeline) {
    const mano_device_t *device = pipeline->state->device;

    if (device != NULL && mano_device_lost(device)) {
        mano_log_sink_record(mano_log_sink_instance(), MANO_LOG_LEVEL_ERROR,
                             MANO_LOG_STAGE_DEVICE_LOST);

        return;
    }

    mano_log_sink_record(mano_log_sink_instance(), MANO_LOG_LEVEL_ERROR,
                         MANO_LOG_STAGE_TRANSLATION_FAILED);
}

mano_gpu_stage_t
mano_gpu_pipeline_state_begin(mano_gpu_pipeline_state_t *pipeline,
                              uint32_t rows, const uint32_t *tokens,
                              size_t n_past, mano_pass_state_t *pass) {
    if (pipeline == NULL || pass == NULL) {
        return MANO_GPU_STAGE_ERROR;
    }

    if (pipeline->state->device == NULL || pipeline->state->token_embd == 0U) {
        return MANO_GPU_STAGE_FALLBACK;
    }

    mano_device_arena_reset(pipeline->state->device,
                            MANO_BUFFER_OWNER_TRANSLATION);

    memset(pass, 0, sizeof *pass);

    mano_gpu_layer_executor_t *executor = mano_gpu_layer_executor_create(
        pipeline->state->device, &pipeline->model, pass);

    if (executor == NULL) {
        report_stage_failure(pipeline);
        return MANO_GPU_STAGE_ERROR;
    }

    const mano_status_t status = mano_gpu_layer_executor_prepare_input(
        executor, pipeline->state->token_embd, rows, tokens, n_past);

    mano_gpu_layer_executor_destroy(executor);

    if (status != MANO_OK) {
        report_stage_failure(pipeline);
        return MANO_GPU_STAGE_ERROR;
    }

    return MANO_GPU_STAGE_OK;
}

mano_gpu_stage_t
mano_gpu_pipeline_state_sync_host(mano_gpu_pipeline_state_t *pipeline,
                                  uint32_t rows, float *x,
                                  mano_pass_state_t *pass) {
    if (pipeline == NULL || pass == NULL) {
        return MANO_GPU_STAGE_ERROR;
    }

    if (!pass->x_on_gpu) {
        return MANO_GPU_STAGE_OK;
    }

    const size_t floats = (size_t)rows * (size_t)pipeline->model.n_embd;

    const mano_status_t status = mano_device_buffer_download(
        pipeline->state->device, pass->x[pass->x_current], x,
        floats * sizeof(float), 0U);

    if (status != MANO_OK) {
        report_stage_failure(pipeline);
        return MANO_GPU_STAGE_ERROR;
    }

    pass->x_on_gpu = false;
    return MANO_GPU_STAGE_OK;
}

mano_gpu_stage_t
mano_gpu_pipeline_state_layer(mano_gpu_pipeline_state_t *pipeline,
                              uint32_t index, uint32_t rows, float *x,
                              mano_pass_state_t *pass) {
    if (pipeline == NULL || pass == NULL) {
        return MANO_GPU_STAGE_ERROR;
    }

    if (pipeline->state->device == NULL ||
        index >= pipeline->state->layer_count) {
        report_stage_failure(pipeline);
        return MANO_GPU_STAGE_ERROR;
    }

    const mano_layer_state_t *gpu_layer = &pipeline->state->layers[index];

    mano_gpu_layer_executor_t *executor = mano_gpu_layer_executor_create(
        pipeline->state->device, &pipeline->model, pass);

    if (executor == NULL) {
        report_stage_failure(pipeline);
        return MANO_GPU_STAGE_ERROR;
    }

    mano_status_t status =
        mano_gpu_layer_executor_upload_carried(executor, rows, x);

    const mano_attention_projection_t projected =
        status == MANO_OK ? mano_gpu_layer_executor_attention_project(
                                executor, gpu_layer, rows)
                          : (mano_attention_projection_t){0U, 0U, 0U};

    if (status == MANO_OK &&
        (projected.qn == 0U || projected.kn == 0U || projected.v == 0U)) {
        status = MANO_ERR_STATE;
    }

    if (status == MANO_OK) {
        const mano_mix_launch_t location = {index, rows};

        status = mano_gpu_layer_executor_attention_mix(executor, gpu_layer,
                                                       &location, &projected);
    }

    if (status == MANO_OK) {
        status = mano_gpu_layer_executor_ffn_stage(executor, gpu_layer, rows);
    }

    mano_gpu_layer_executor_destroy(executor);

    if (status != MANO_OK) {
        report_stage_failure(pipeline);
        return MANO_GPU_STAGE_ERROR;
    }

    return MANO_GPU_STAGE_OK;
}

mano_gpu_stage_t
mano_gpu_pipeline_state_end(mano_gpu_pipeline_state_t *pipeline, uint32_t rows,
                            float *x, mano_pass_state_t *pass) {
    if (pipeline == NULL || pass == NULL) {
        return MANO_GPU_STAGE_ERROR;
    }

    if (pipeline->state->device == NULL) {
        return MANO_GPU_STAGE_ERROR;
    }

    if (pipeline->state->output == 0U || pipeline->state->output_norm == 0U) {
        const mano_gpu_stage_t sync =
            mano_gpu_pipeline_state_sync_host(pipeline, rows, x, pass);

        return sync != MANO_GPU_STAGE_OK ? sync : MANO_GPU_STAGE_FALLBACK;
    }

    mano_gpu_layer_executor_t *executor = mano_gpu_layer_executor_create(
        pipeline->state->device, &pipeline->model, pass);

    if (executor == NULL) {
        report_stage_failure(pipeline);
        return MANO_GPU_STAGE_ERROR;
    }

    const mano_output_buffers_t buffers = {pipeline->state->output_norm,
                                           pipeline->state->output};

    const mano_status_t status =
        mano_gpu_layer_executor_output_stage(executor, &buffers, rows, x);

    mano_gpu_layer_executor_destroy(executor);

    if (status != MANO_OK) {
        report_stage_failure(pipeline);
        return MANO_GPU_STAGE_ERROR;
    }

    return MANO_GPU_STAGE_OK;
}
