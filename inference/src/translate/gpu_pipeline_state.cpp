#include "manotete/inference/translate/gpu_pipeline_state.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>

#include "manotete/inference/cancel.h"
#include "manotete/inference/cancel_registry.h"
#include "manotete/inference/log_sink.h"
#include "manotete/inference/ops/weights.h"
#include "manotete/inference/translate/gpu_kernel_shapes.h"
#include "manotete/inference/translate/gpu_layer_executor.h"

namespace manotete::inference::translate {
using model::transformer_block;
using ops::weight_row_bytes;

gpu_pipeline_state::gpu_pipeline_state(gpu_state &state,
                                       const model_view &model)
    : state_(&state), model_(&model) {}

std::size_t gpu_pipeline_state::fixed_bytes(const model_view &model) {
    const std::uint32_t in_dim = model.n_embd;

    std::size_t bytes = model.token_embd->bytes(in_dim, model.vocab_size);

    if (model.output->data() != nullptr) {
        bytes += model.output->bytes(in_dim, model.vocab_size);
    }

    bytes += static_cast<std::size_t>(in_dim) * 4U;

    bytes += kv_cache_bytes(model) * 2U * model.n_layer;

    return bytes;
}

std::size_t gpu_pipeline_state::plan_layers(const model_view &model,
                                            std::size_t budget_bytes,
                                            std::size_t *out_bytes) {
    if (out_bytes != nullptr) {
        *out_bytes = 0;
    }

    const std::uint32_t in_dim = model.n_embd;
    const std::uint32_t q_rows = model.n_head * model.head_dim;
    const std::uint32_t kv_rows = model.n_kv_head * model.head_dim;

    const std::span<const transformer_block> blocks{model.layers,
                                                    model.n_layer};

    std::size_t total = 0;
    std::size_t planned = 0;

    for (std::uint32_t i = 0; i < model.n_layer; ++i) {
        const transformer_block &layer = blocks.subspan(i, 1).front();
        std::size_t bytes = 0;
        bytes += weight_row_bytes(layer.attn_norm.type(), in_dim);
        bytes += weight_row_bytes(layer.ffn_norm.type(), in_dim);
        bytes += static_cast<std::size_t>(model.head_dim) * 4U * 2U;
        bytes += layer.attn_q.bytes(in_dim, q_rows);
        bytes += layer.attn_k.bytes(in_dim, kv_rows);
        bytes += layer.attn_v.bytes(in_dim, kv_rows);
        bytes += layer.attn_output.bytes(in_dim, in_dim);
        bytes += layer.ffn_gate.bytes(in_dim, model.n_ff);
        bytes += layer.ffn_up.bytes(in_dim, model.n_ff);
        bytes += layer.ffn_down.bytes(model.n_ff, in_dim);

        if (total + bytes > budget_bytes) {
            break;
        }

        total += bytes;
        ++planned;
    }

    if (out_bytes != nullptr) {
        *out_bytes = total;
    }

    return planned;
}

void gpu_pipeline_state::detach(gpu_state &state) {
    if (state.device != nullptr) {
        state.device->destroy_owned(gpu::buffer_owner::Translation);
    }

    state = gpu_state{};
}

gpu::buffer_id gpu_pipeline_state::push_buffer(std::span<const std::byte> data,
                                               gpu::buffer_kind kind) const {
    gpu::device &device = *state_->device;

    const gpu::buffer_id id =
        device.create_buffer(data.size(), kind, gpu::buffer_owner::Translation);

    try {
        device.buffer_upload(id, data, 0);
    } catch (...) {
        device.destroy_buffer(id);
        throw;
    }

    return id;
}

void gpu_pipeline_state::upload_block(std::uint32_t index) {
    gpu::device &device = *state_->device;

    const std::span<const transformer_block> blocks{model_->layers,
                                                    model_->n_layer};

    const transformer_block &layer = blocks.subspan(index, 1).front();
    layer_state &gpu_layer = state_->layers.at(index);
    const std::uint32_t in_dim = model_->n_embd;
    const std::uint32_t q_rows = model_->n_head * model_->head_dim;
    const std::uint32_t kv_rows = model_->n_kv_head * model_->head_dim;

    const auto kv_bytes = static_cast<std::uint32_t>(kv_cache_bytes(*model_));

    if (layer.attn_norm.type() != ops::weight_type::F32 ||
        layer.ffn_norm.type() != ops::weight_type::F32) {
        throw std::runtime_error("unsupported layer norm weight format");
    }

    gpu_layer.attn_norm = push_buffer(
        std::span{static_cast<const std::byte *>(layer.attn_norm.data()),
                  static_cast<std::size_t>(in_dim) * 4U},
        gpu::buffer_kind::Storage);

    gpu_layer.attn_q_norm = push_buffer(
        std::as_bytes(std::span{layer.attn_q_norm.data(),
                                static_cast<std::size_t>(model_->head_dim)}),
        gpu::buffer_kind::Storage);

    gpu_layer.attn_k_norm = push_buffer(
        std::as_bytes(std::span{layer.attn_k_norm.data(),
                                static_cast<std::size_t>(model_->head_dim)}),
        gpu::buffer_kind::Storage);

    gpu_layer.ffn_norm = push_buffer(
        std::span{static_cast<const std::byte *>(layer.ffn_norm.data()),
                  static_cast<std::size_t>(in_dim) * 4U},
        gpu::buffer_kind::Storage);

    gpu_layer.attn_q = push_buffer(
        std::span{static_cast<const std::byte *>(layer.attn_q.data()),
                  layer.attn_q.bytes(in_dim, q_rows)},
        gpu::buffer_kind::Weight);

    gpu_layer.attn_k = push_buffer(
        std::span{static_cast<const std::byte *>(layer.attn_k.data()),
                  layer.attn_k.bytes(in_dim, kv_rows)},
        gpu::buffer_kind::Weight);

    gpu_layer.attn_v = push_buffer(
        std::span{static_cast<const std::byte *>(layer.attn_v.data()),
                  layer.attn_v.bytes(in_dim, kv_rows)},
        gpu::buffer_kind::Weight);

    gpu_layer.attn_output = push_buffer(
        std::span{static_cast<const std::byte *>(layer.attn_output.data()),
                  layer.attn_output.bytes(in_dim, in_dim)},
        gpu::buffer_kind::Weight);

    gpu_layer.ffn_gate = push_buffer(
        std::span{static_cast<const std::byte *>(layer.ffn_gate.data()),
                  layer.ffn_gate.bytes(in_dim, model_->n_ff)},
        gpu::buffer_kind::Weight);

    gpu_layer.ffn_up = push_buffer(
        std::span{static_cast<const std::byte *>(layer.ffn_up.data()),
                  layer.ffn_up.bytes(in_dim, model_->n_ff)},
        gpu::buffer_kind::Weight);

    gpu_layer.ffn_down = push_buffer(
        std::span{static_cast<const std::byte *>(layer.ffn_down.data()),
                  layer.ffn_down.bytes(model_->n_ff, in_dim)},
        gpu::buffer_kind::Weight);

    gpu_layer.cache = device.create_buffer(kv_bytes, gpu::buffer_kind::Storage,
                                           gpu::buffer_owner::Translation);

    gpu_layer.v_cache = device.create_buffer(
        kv_bytes, gpu::buffer_kind::Storage, gpu::buffer_owner::Translation);

    gpu_layer.attn_q_type = layer.attn_q.type();
    gpu_layer.attn_k_type = layer.attn_k.type();
    gpu_layer.attn_v_type = layer.attn_v.type();
    gpu_layer.attn_output_type = layer.attn_output.type();
    gpu_layer.ffn_gate_type = layer.ffn_gate.type();
    gpu_layer.ffn_up_type = layer.ffn_up.type();
    gpu_layer.ffn_down_type = layer.ffn_down.type();
}

std::uint32_t gpu_pipeline_state::attach(gpu::device &device,
                                         std::uint32_t requested_layers) {
    detach(*state_);

    try {
        state_->device = &device;

        const std::uint32_t resident_layers = requested_layers < model_->n_layer
                                                  ? requested_layers
                                                  : model_->n_layer;

        state_->layers.assign(static_cast<std::size_t>(resident_layers),
                              layer_state{});

        state_->token_embd = push_buffer(
            std::span{
                static_cast<const std::byte *>(model_->token_embd->data()),
                model_->token_embd->bytes(model_->n_embd, model_->vocab_size)},
            gpu::buffer_kind::Weight);

        if (model_->output->data() != nullptr) {
            state_->output = push_buffer(
                std::span{
                    static_cast<const std::byte *>(model_->output->data()),
                    model_->output->bytes(model_->n_embd, model_->vocab_size)},
                gpu::buffer_kind::Weight);
        } else {
            state_->output = state_->token_embd;
        }

        if (model_->output_norm != nullptr) {
            state_->output_norm =
                push_buffer(std::as_bytes(std::span{
                                model_->output_norm,
                                static_cast<std::size_t>(model_->n_embd)}),
                            gpu::buffer_kind::Storage);
        }

        for (std::uint32_t i = 0; i < resident_layers; ++i) {
            upload_block(i);
            cancel_registry::check();
        }

        if (!device.prewarm()) {
            detach(*state_);
            return 0;
        }

        state_->layer_count = resident_layers;
        return resident_layers;
    } catch (const manotete::inference::cancelled_error &) {
        detach(*state_);
        throw;
    } catch (...) {
        detach(*state_);
        return 0;
    }
}

/// A failed stage has no return slot for the cause, so the record is the only
/// place the device loss or generic failure survives.
void gpu_pipeline_state::report_stage_failure() const {
    if (state_->device != nullptr && state_->device->lost()) {
        log_sink::record(manotete_log_level::Error,
                         manotete_log_stage::DeviceLost);

        return;
    }

    log_sink::record(manotete_log_level::Error,
                     manotete_log_stage::TranslationFailed);
}

int gpu_pipeline_state::begin(std::uint32_t rows, const std::uint32_t *tokens,
                              std::size_t n_past, pass_state &pass) {
    if (state_->device == nullptr || state_->token_embd == 0) {
        return fallback;
    }

    try {
        gpu::device &device = *state_->device;
        device.arena_reset(gpu::buffer_owner::Translation);
        pass = pass_state{};

        gpu_layer_executor executor(device, *model_, pass);
        executor.prepare_input(state_->token_embd, rows, tokens, n_past);
        return ok;
    } catch (...) {
        report_stage_failure();
        return error;
    }
}

int gpu_pipeline_state::sync_host(std::uint32_t rows, float *x,
                                  pass_state &pass) {
    if (!pass.x_on_gpu) {
        return ok;
    }

    try {
        gpu::device &device = *state_->device;

        const std::size_t floats =
            static_cast<std::size_t>(rows) * model_->n_embd;

        device.buffer_download(pass.x.at(pass.x_current),
                               std::as_writable_bytes(std::span{x, floats}), 0);
    } catch (...) {
        report_stage_failure();
        return error;
    }

    pass.x_on_gpu = false;
    return ok;
}

int gpu_pipeline_state::layer(std::uint32_t index, std::uint32_t rows, float *x,
                              pass_state &pass) {
    if (state_->device == nullptr) {
        return error;
    }

    try {
        const layer_state &gpu_layer = state_->layers.at(index);
        gpu_layer_executor executor(*state_->device, *model_, pass);

        executor.upload_carried(rows, x);

        const attention_projection projected =
            executor.attention_project(gpu_layer, rows);

        executor.attention_mix(
            gpu_layer, mix_launch{.index = index, .rows = rows}, projected);

        executor.ffn_stage(gpu_layer, rows);

        return ok;
    } catch (...) {
        report_stage_failure();
        return error;
    }
}

int gpu_pipeline_state::end(std::uint32_t rows, float *x, pass_state &pass) {
    if (state_->device == nullptr) {
        return error;
    }

    try {
        if (state_->output == 0 || state_->output_norm == 0) {
            const int sync = sync_host(rows, x, pass);
            return sync != 0 ? sync : fallback;
        }

        gpu_layer_executor executor(*state_->device, *model_, pass);

        executor.output_stage(
            {.norm = state_->output_norm, .projection = state_->output}, rows,
            x);

        return ok;
    } catch (...) {
        report_stage_failure();
        return error;
    }
}
} // namespace manotete::inference::translate
