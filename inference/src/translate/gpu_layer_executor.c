#include "manotete/inference/translate/gpu_layer_executor.h"

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "manotete/inference/gpu/device.h"
#include "manotete/inference/log_sink.h"
#include "manotete/inference/ops/weights.h"
#include "manotete/inference/session.h"
#include "manotete/inference/translate/cache_table.h"
#include "manotete/inference/translate/gpu_kernel_dispatch.h"
#include "manotete/inference/translate/gpu_kernel_shapes.h"

struct mano_gpu_layer_executor {
    mano_device_t *device;
    const mano_model_view_t *model;
    mano_pass_state_t *pass;
};

static mano_status_t x_slot(mano_gpu_layer_executor_t *executor, uint32_t slot,
                            uint32_t rows, uint32_t n_embd,
                            mano_buffer_id_t *out) {
    if (executor->pass->x[slot] == 0U) {
        return mano_gpu_kernel_alloc_rows(executor->device, rows, n_embd,
                                          &executor->pass->x[slot]);
    }

    *out = executor->pass->x[slot];
    return MANO_OK;
}

static mano_status_t commit_residual(mano_gpu_layer_executor_t *executor,
                                     uint32_t rows, uint32_t n_embd,
                                     mano_buffer_id_t delta) {
    const uint32_t next = 1U - executor->pass->x_current;
    mano_buffer_id_t x_next = 0U;
    mano_status_t status = x_slot(executor, next, rows, n_embd, &x_next);

    if (status != MANO_OK) {
        return status;
    }

    const mano_elementwise_write_t target = {x_next, rows * n_embd};

    status = mano_gpu_kernel_elementwise(
        executor->device, "add", sizeof "add" - 1U,
        executor->pass->x[executor->pass->x_current], delta, &target);

    if (status == MANO_OK) {
        executor->pass->x_current = next;
    }

    return status;
}

mano_gpu_layer_executor_t *
mano_gpu_layer_executor_create(mano_device_t *device,
                               const mano_model_view_t *model,
                               mano_pass_state_t *pass) {
    if (device == NULL || model == NULL || pass == NULL) {
        return NULL;
    }

    mano_gpu_layer_executor_t *executor = calloc(1U, sizeof *executor);

    if (executor == NULL) {
        return NULL;
    }

    executor->device = device;
    executor->model = model;
    executor->pass = pass;
    return executor;
}

void mano_gpu_layer_executor_destroy(mano_gpu_layer_executor_t *executor) {
    free(executor);
}

mano_status_t mano_gpu_layer_executor_prepare_input(
    mano_gpu_layer_executor_t *executor, mano_buffer_id_t token_embd,
    uint32_t rows, const uint32_t *tokens, size_t n_past) {
    if (executor == NULL || tokens == NULL) {
        return MANO_ERR_INVALID;
    }

    const size_t ids_bytes = (size_t)rows * sizeof(uint32_t);
    int32_t *positions = malloc(ids_bytes);

    if (positions == NULL) {
        return MANO_ERR_ALLOC;
    }

    for (uint32_t t = 0U; t < rows; ++t) {
        positions[t] = (int32_t)(n_past + (size_t)t);
    }

    mano_status_t status = mano_device_arena_alloc(
        executor->device, ids_bytes, MANO_BUFFER_OWNER_TRANSLATION,
        &executor->pass->positions);

    if (status == MANO_OK) {
        status = mano_device_buffer_upload(executor->device,
                                           executor->pass->positions, positions,
                                           ids_bytes, 0U);
    }

    free(positions);

    if (status != MANO_OK) {
        return status;
    }

    mano_buffer_id_t tokens_buf = 0U;

    status =
        mano_device_arena_alloc(executor->device, ids_bytes,
                                MANO_BUFFER_OWNER_TRANSLATION, &tokens_buf);

    if (status == MANO_OK) {
        status = mano_device_buffer_upload(executor->device, tokens_buf, tokens,
                                           ids_bytes, 0U);
    }

    if (status == MANO_OK) {
        status = mano_gpu_kernel_alloc_rows(executor->device, rows,
                                            executor->model->n_embd,
                                            &executor->pass->x[0]);
    }

    if (status != MANO_OK) {
        return status;
    }

    const mano_gather_buffers_t buffers = {token_embd, tokens_buf,
                                           executor->pass->x[0]};

    status = mano_gpu_kernel_gather(
        executor->device, &buffers, rows, executor->model->n_embd,
        mano_packed_weight_type(executor->model->token_embd));

    if (status == MANO_OK) {
        executor->pass->x_on_gpu = true;
    }

    return status;
}

mano_status_t
mano_gpu_layer_executor_upload_carried(mano_gpu_layer_executor_t *executor,
                                       uint32_t rows, float *x) {
    if (executor == NULL || x == NULL) {
        return MANO_ERR_INVALID;
    }

    if (executor->pass->x_on_gpu) {
        return MANO_OK;
    }

    if (executor->pass->x[0] == 0U) {
        const mano_status_t status = mano_gpu_kernel_alloc_rows(
            executor->device, rows, executor->model->n_embd,
            &executor->pass->x[0]);

        if (status != MANO_OK) {
            return status;
        }
    }

    const size_t floats = (size_t)rows * (size_t)executor->model->n_embd;

    const mano_status_t status = mano_device_buffer_upload(
        executor->device, executor->pass->x[0], x, floats * sizeof(float), 0U);

    if (status == MANO_OK) {
        executor->pass->x_on_gpu = true;
    }

    return status;
}

mano_status_t
mano_gpu_layer_executor_output_stage(mano_gpu_layer_executor_t *executor,
                                     const mano_output_buffers_t *buffers,
                                     uint32_t rows, float *x) {
    if (executor == NULL || buffers == NULL || x == NULL || rows == 0U) {
        return MANO_ERR_INVALID;
    }

    const uint32_t n_embd = executor->model->n_embd;
    const uint32_t last_row = rows - 1U;
    uint32_t src_off = 0U;

    if (!executor->pass->x_on_gpu) {
        if (executor->pass->x[0] == 0U) {
            const mano_status_t status = mano_gpu_kernel_alloc_rows(
                executor->device, 1U, n_embd, &executor->pass->x[0]);

            if (status != MANO_OK) {
                return status;
            }
        } else {
            src_off = last_row * n_embd;
        }

        const mano_status_t status = mano_device_buffer_upload(
            executor->device, executor->pass->x[0],
            x + (size_t)last_row * n_embd, (size_t)n_embd * sizeof(float),
            (size_t)src_off * sizeof(float));

        if (status != MANO_OK) {
            return status;
        }

        executor->pass->x_current = 0U;
        executor->pass->x_on_gpu = true;
    } else {
        src_off = last_row * n_embd;
    }

    mano_buffer_id_t normed = 0U;

    mano_status_t status =
        mano_gpu_kernel_alloc_rows(executor->device, 1U, n_embd, &normed);

    if (status != MANO_OK) {
        return status;
    }

    const mano_norm_launch_t norm_shape = {1U, n_embd, executor->model->rms_eps,
                                           src_off};

    status = mano_gpu_kernel_norm(executor->device,
                                  executor->pass->x[executor->pass->x_current],
                                  buffers->norm, normed, &norm_shape);

    if (status != MANO_OK) {
        return status;
    }

    mano_buffer_id_t logits = 0U;

    status = mano_gpu_kernel_alloc_rows(executor->device, 1U,
                                        executor->model->vocab_size, &logits);

    if (status != MANO_OK) {
        return status;
    }

    const mano_matmul_shape_t projection_shape = {1U, n_embd,
                                                  executor->model->vocab_size};

    const mano_packed_weight_t *projection =
        executor->model->output != NULL &&
                mano_packed_weight_data(executor->model->output) != NULL
            ? executor->model->output
            : executor->model->token_embd;

    status = mano_gpu_kernel_matmul(
        executor->device, normed, buffers->projection,
        mano_packed_weight_type(projection), &projection_shape, logits);

    if (status != MANO_OK) {
        return status;
    }

    return mano_device_buffer_download(
        executor->device, logits, executor->model->logits,
        (size_t)executor->model->vocab_size * sizeof(float), 0U);
}

mano_attention_projection_t
mano_gpu_layer_executor_attention_project(mano_gpu_layer_executor_t *executor,
                                          const mano_layer_state_t *gpu_layer,
                                          uint32_t rows) {
    const mano_attention_projection_t none = {0U, 0U, 0U};

    if (executor == NULL || gpu_layer == NULL) {
        return none;
    }

    mano_device_t *device = executor->device;
    const uint32_t n_embd = executor->model->n_embd;
    const uint32_t head_dim = executor->model->head_dim;
    const uint32_t n_head = executor->model->n_head;
    const uint32_t n_kv_head = executor->model->n_kv_head;
    const uint32_t hidden = n_head * head_dim;
    const uint32_t kv_dim = n_kv_head * head_dim;
    const uint32_t seq = rows;

    mano_buffer_id_t normed = 0U;

    mano_status_t status =
        mano_gpu_kernel_alloc_rows(device, rows, n_embd, &normed);

    if (status != MANO_OK) {
        return none;
    }

    const mano_norm_launch_t norm_shape = {seq, n_embd,
                                           executor->model->rms_eps, 0U};

    status = mano_gpu_kernel_norm(device,
                                  executor->pass->x[executor->pass->x_current],
                                  gpu_layer->attn_norm, normed, &norm_shape);

    if (status != MANO_OK) {
        return none;
    }

    mano_buffer_id_t q_raw = 0U;
    mano_buffer_id_t raw = 0U;
    mano_buffer_id_t v_raw = 0U;
    mano_buffer_id_t q = 0U;
    mano_buffer_id_t qn = 0U;
    mano_buffer_id_t k = 0U;
    mano_buffer_id_t kn = 0U;
    mano_buffer_id_t v = 0U;

    const uint32_t widths[] = {
        hidden, kv_dim, kv_dim, hidden, hidden, kv_dim, kv_dim, kv_dim,
    };

    mano_buffer_id_t *ids[] = {
        &q_raw, &raw, &v_raw, &q, &qn, &k, &kn, &v,
    };

    for (size_t i = 0U; i < sizeof ids / sizeof ids[0] && status == MANO_OK;
         ++i) {
        status = mano_gpu_kernel_alloc_rows(device, rows, widths[i], ids[i]);
    }

    if (status != MANO_OK) {
        return none;
    }

    const mano_matmul_shape_t q_shape = {seq, n_embd, hidden};
    const mano_matmul_shape_t k_shape = {seq, n_embd, kv_dim};

    status = mano_gpu_kernel_matmul(device, normed, gpu_layer->attn_q,
                                    gpu_layer->attn_q_type, &q_shape, q_raw);

    if (status == MANO_OK) {
        status = mano_gpu_kernel_matmul(device, normed, gpu_layer->attn_k,
                                        gpu_layer->attn_k_type, &k_shape, raw);
    }

    if (status == MANO_OK) {
        status =
            mano_gpu_kernel_matmul(device, normed, gpu_layer->attn_v,
                                   gpu_layer->attn_v_type, &k_shape, v_raw);
    }

    if (status != MANO_OK) {
        return none;
    }

    const mano_head_geometry_t q_geometry = {seq, head_dim, n_head};
    const mano_head_geometry_t kv_geometry = {seq, head_dim, n_kv_head};

    status = mano_gpu_kernel_split_heads(device, q_raw, q, &q_geometry);

    if (status == MANO_OK) {
        status = mano_gpu_kernel_split_heads(device, raw, k, &kv_geometry);
    }

    if (status == MANO_OK) {
        status = mano_gpu_kernel_split_heads(device, v_raw, v, &kv_geometry);
    }

    if (status != MANO_OK) {
        return none;
    }

    const float theta_scale =
        powf(executor->model->rope_freq_base, -2.0F / (float)head_dim);

    status = mano_gpu_kernel_rope(device, q, executor->pass->positions,
                                  &q_geometry, theta_scale);

    if (status == MANO_OK) {
        status = mano_gpu_kernel_rope(device, k, executor->pass->positions,
                                      &kv_geometry, theta_scale);
    }

    if (status != MANO_OK) {
        return none;
    }

    const mano_norm_launch_t q_norm_shape = {seq * n_head, head_dim,
                                             executor->model->rms_eps, 0U};

    const mano_norm_launch_t k_norm_shape = {seq * n_kv_head, head_dim,
                                             executor->model->rms_eps, 0U};

    status = mano_gpu_kernel_norm(device, q, gpu_layer->attn_q_norm, qn,
                                  &q_norm_shape);

    if (status == MANO_OK) {
        status = mano_gpu_kernel_norm(device, k, gpu_layer->attn_k_norm, kn,
                                      &k_norm_shape);
    }

    if (status != MANO_OK) {
        return none;
    }

    const mano_attention_projection_t projected = {qn, kn, v};
    return projected;
}

mano_status_t mano_gpu_layer_executor_attention_mix(
    mano_gpu_layer_executor_t *executor, const mano_layer_state_t *gpu_layer,
    const mano_mix_launch_t *location,
    const mano_attention_projection_t *projected) {
    if (executor == NULL || gpu_layer == NULL || location == NULL ||
        projected == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_device_t *device = executor->device;
    const uint32_t index = location->index;
    const uint32_t rows = location->rows;
    const uint32_t n_embd = executor->model->n_embd;
    const uint32_t head_dim = executor->model->head_dim;
    const uint32_t n_head = executor->model->n_head;
    const uint32_t n_kv_head = executor->model->n_kv_head;
    const uint32_t hidden = n_head * head_dim;
    const uint32_t max_seq = executor->model->context_size;
    const uint32_t seq = rows;
    const int n_kv = mano_translate_cached_n_kv(executor->model->caches, index);

    mano_param_block_t append_params = {0};

    append_params.rows = seq;
    append_params.dim = head_dim;
    append_params.out = n_kv_head;
    append_params.aux0 = (uint32_t)n_kv;
    append_params.aux1 = max_seq;

    const mano_binding_t append_bindings[] = {
        {1U, projected->kn},
        {2U, projected->v},
        {5U, gpu_layer->cache},
        {6U, gpu_layer->v_cache},
    };

    mano_status_t status = mano_device_dispatch(
        device, "kv_append", sizeof "kv_append" - 1U, mano_gpu_groups(head_dim),
        seq, n_kv_head, append_params, append_bindings, 4U);

    if (status != MANO_OK) {
        return status;
    }

    // The host cache tracks the position that kv_append just wrote; the
    // attention kernel reads it from the same table.
    mano_translate_cache_advance(executor->model->caches, index, (int)seq);

    const int updated_n_kv =
        mano_translate_cached_n_kv(executor->model->caches, index);

    mano_buffer_id_t attended = 0U;

    status = mano_gpu_kernel_alloc_rows(device, rows, hidden, &attended);

    if (status != MANO_OK) {
        return status;
    }

    // The plain attention kernel indexes its scratch as [head, query,
    // max_seq], so one buffer serves every layer of the pass.
    if (executor->pass->scores == 0U) {
        const size_t scores_bytes =
            (size_t)n_head * (size_t)seq * (size_t)max_seq * sizeof(float);

        if (scores_bytes > MANO_TRANSLATION_COMPUTE_BYTES) {
            mano_log_sink_record_values(
                mano_log_sink_instance(), MANO_LOG_LEVEL_ERROR,
                MANO_LOG_STAGE_ARENA_OVERFLOW, (int64_t)scores_bytes,
                (int64_t)mano_device_arena_allocated_bytes(device),
                (int64_t)MANO_TRANSLATION_COMPUTE_BYTES);

            return MANO_ERR_RANGE;
        }

        status = mano_device_arena_alloc(device, scores_bytes,
                                         MANO_BUFFER_OWNER_TRANSLATION,
                                         &executor->pass->scores);

        if (status != MANO_OK) {
            return status;
        }
    }

    mano_param_block_t attention_params = {0};

    attention_params.rows = seq;
    attention_params.dim = head_dim;
    attention_params.out = n_head;
    attention_params.aux0 = (uint32_t)updated_n_kv;
    attention_params.aux1 = max_seq;
    attention_params.aux2 = n_kv_head;
    attention_params.scale = 1.0F / sqrtf((float)head_dim);

    const mano_binding_t attention_bindings[] = {
        {1U, projected->qn},          {2U, gpu_layer->cache},
        {3U, gpu_layer->v_cache},     {5U, attended},
        {7U, executor->pass->scores},
    };

    status = mano_device_dispatch(device, "attention_kv",
                                  sizeof "attention_kv" - 1U, n_head, seq, 1U,
                                  attention_params, attention_bindings, 5U);

    if (status != MANO_OK) {
        return status;
    }

    mano_buffer_id_t merged = 0U;
    mano_buffer_id_t attn_delta = 0U;

    status = mano_gpu_kernel_alloc_rows(device, rows, n_embd, &merged);

    if (status == MANO_OK) {
        const mano_head_geometry_t geometry = {seq, head_dim, n_head};

        status =
            mano_gpu_kernel_merge_heads(device, attended, merged, &geometry);
    }

    if (status == MANO_OK) {
        status = mano_gpu_kernel_alloc_rows(device, rows, n_embd, &attn_delta);
    }

    if (status != MANO_OK) {
        return status;
    }

    const mano_matmul_shape_t output_shape = {seq, n_embd, n_embd};

    status = mano_gpu_kernel_matmul(device, merged, gpu_layer->attn_output,
                                    gpu_layer->attn_output_type, &output_shape,
                                    attn_delta);

    if (status != MANO_OK) {
        return status;
    }

    return commit_residual(executor, rows, n_embd, attn_delta);
}

mano_status_t
mano_gpu_layer_executor_ffn_stage(mano_gpu_layer_executor_t *executor,
                                  const mano_layer_state_t *gpu_layer,
                                  uint32_t rows) {
    if (executor == NULL || gpu_layer == NULL) {
        return MANO_ERR_INVALID;
    }

    mano_device_t *device = executor->device;
    const uint32_t n_embd = executor->model->n_embd;
    const uint32_t n_ff = executor->model->n_ff;
    const uint32_t seq = rows;

    mano_buffer_id_t normed_ffn = 0U;

    mano_status_t status =
        mano_gpu_kernel_alloc_rows(device, rows, n_embd, &normed_ffn);

    if (status != MANO_OK) {
        return status;
    }

    const mano_norm_launch_t norm_shape = {seq, n_embd,
                                           executor->model->rms_eps, 0U};

    status = mano_gpu_kernel_norm(device,
                                  executor->pass->x[executor->pass->x_current],
                                  gpu_layer->ffn_norm, normed_ffn, &norm_shape);

    if (status != MANO_OK) {
        return status;
    }

    mano_buffer_id_t gate = 0U;
    mano_buffer_id_t up = 0U;
    mano_buffer_id_t hidden_buf = 0U;
    mano_buffer_id_t ffn_delta = 0U;

    status = mano_gpu_kernel_alloc_rows(device, rows, n_ff, &gate);

    if (status == MANO_OK) {
        status = mano_gpu_kernel_alloc_rows(device, rows, n_ff, &up);
    }

    if (status == MANO_OK) {
        status = mano_gpu_kernel_alloc_rows(device, rows, n_ff, &hidden_buf);
    }

    if (status == MANO_OK) {
        status = mano_gpu_kernel_alloc_rows(device, rows, n_embd, &ffn_delta);
    }

    if (status != MANO_OK) {
        return status;
    }

    const mano_matmul_shape_t gate_shape = {seq, n_embd, n_ff};

    status =
        mano_gpu_kernel_matmul(device, normed_ffn, gpu_layer->ffn_gate,
                               gpu_layer->ffn_gate_type, &gate_shape, gate);

    if (status == MANO_OK) {
        status =
            mano_gpu_kernel_matmul(device, normed_ffn, gpu_layer->ffn_up,
                                   gpu_layer->ffn_up_type, &gate_shape, up);
    }

    if (status != MANO_OK) {
        return status;
    }

    const mano_elementwise_write_t hidden_target = {hidden_buf, rows * n_ff};

    status = mano_gpu_kernel_elementwise(device, "swiglu", sizeof "swiglu" - 1U,
                                         gate, up, &hidden_target);

    if (status != MANO_OK) {
        return status;
    }

    const mano_matmul_shape_t down_shape = {seq, n_ff, n_embd};

    status = mano_gpu_kernel_matmul(device, hidden_buf, gpu_layer->ffn_down,
                                    gpu_layer->ffn_down_type, &down_shape,
                                    ffn_delta);

    if (status != MANO_OK) {
        return status;
    }

    return commit_residual(executor, rows, n_embd, ffn_delta);
}
