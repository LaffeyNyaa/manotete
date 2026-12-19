#include <cstddef>
#include <cstdint>
#include <span>
#include <stdexcept>

#include "manotete/inference/cancel.h"
#include "manotete/inference/gpu/device.h"
#include "manotete/inference/ops/weights.h"
#include "manotete/inference/translate/gpu_pipeline_internal.h"

namespace manotete::inference::translate {
using model::transformer_block;
using ops::weight_bytes;
using ops::weight_row_bytes;

std::size_t kv_cache_bytes(const model_view &model) {
    return static_cast<std::size_t>(model.n_kv_head) * model.head_dim *
           model.context_size * sizeof(float);
}

gpu::buffer_id push_buffer(gpu::device &device, std::span<const std::byte> data,
                           gpu::buffer_kind kind) {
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

void upload_block(gpu_state &state, const model_view &model,
                  std::uint32_t index) {
    gpu::device &device = *state.device;

    const std::span<const transformer_block> blocks{model.layers,
                                                    model.n_layer};

    const transformer_block &layer = blocks.subspan(index, 1).front();
    layer_state &gpu_layer = state.layers.at(index);
    const std::uint32_t in_dim = model.n_embd;
    const std::uint32_t q_rows = model.n_head * model.head_dim;
    const std::uint32_t kv_rows = model.n_kv_head * model.head_dim;

    const auto kv_bytes = static_cast<std::uint32_t>(kv_cache_bytes(model));

    if (layer.attn_norm.type != ops::weight_type::F32 ||
        layer.ffn_norm.type != ops::weight_type::F32) {
        throw std::runtime_error("unsupported layer norm weight format");
    }

    gpu_layer.attn_norm = push_buffer(
        device,
        std::span{static_cast<const std::byte *>(layer.attn_norm.data),
                  static_cast<std::size_t>(in_dim) * 4U},
        gpu::buffer_kind::Storage);

    gpu_layer.attn_q_norm = push_buffer(
        device,
        std::as_bytes(std::span{layer.attn_q_norm.data(),
                                static_cast<std::size_t>(model.head_dim)}),
        gpu::buffer_kind::Storage);

    gpu_layer.attn_k_norm = push_buffer(
        device,
        std::as_bytes(std::span{layer.attn_k_norm.data(),
                                static_cast<std::size_t>(model.head_dim)}),
        gpu::buffer_kind::Storage);

    gpu_layer.ffn_norm = push_buffer(
        device,
        std::span{static_cast<const std::byte *>(layer.ffn_norm.data),
                  static_cast<std::size_t>(in_dim) * 4U},
        gpu::buffer_kind::Storage);

    gpu_layer.attn_q =
        push_buffer(device,
                    std::span{static_cast<const std::byte *>(layer.attn_q.data),
                              weight_bytes(layer.attn_q, in_dim, q_rows)},
                    gpu::buffer_kind::Weight);

    gpu_layer.attn_k =
        push_buffer(device,
                    std::span{static_cast<const std::byte *>(layer.attn_k.data),
                              weight_bytes(layer.attn_k, in_dim, kv_rows)},
                    gpu::buffer_kind::Weight);

    gpu_layer.attn_v =
        push_buffer(device,
                    std::span{static_cast<const std::byte *>(layer.attn_v.data),
                              weight_bytes(layer.attn_v, in_dim, kv_rows)},
                    gpu::buffer_kind::Weight);

    gpu_layer.attn_output = push_buffer(
        device,
        std::span{static_cast<const std::byte *>(layer.attn_output.data),
                  weight_bytes(layer.attn_output, in_dim, in_dim)},
        gpu::buffer_kind::Weight);

    gpu_layer.ffn_gate = push_buffer(
        device,
        std::span{static_cast<const std::byte *>(layer.ffn_gate.data),
                  weight_bytes(layer.ffn_gate, in_dim, model.n_ff)},
        gpu::buffer_kind::Weight);

    gpu_layer.ffn_up =
        push_buffer(device,
                    std::span{static_cast<const std::byte *>(layer.ffn_up.data),
                              weight_bytes(layer.ffn_up, in_dim, model.n_ff)},
                    gpu::buffer_kind::Weight);

    gpu_layer.ffn_down = push_buffer(
        device,
        std::span{static_cast<const std::byte *>(layer.ffn_down.data),
                  weight_bytes(layer.ffn_down, model.n_ff, in_dim)},
        gpu::buffer_kind::Weight);

    gpu_layer.cache = device.create_buffer(kv_bytes, gpu::buffer_kind::Storage,
                                           gpu::buffer_owner::Translation);

    gpu_layer.v_cache = device.create_buffer(
        kv_bytes, gpu::buffer_kind::Storage, gpu::buffer_owner::Translation);

    gpu_layer.attn_q_type = layer.attn_q.type;
    gpu_layer.attn_k_type = layer.attn_k.type;
    gpu_layer.attn_v_type = layer.attn_v.type;
    gpu_layer.attn_output_type = layer.attn_output.type;
    gpu_layer.ffn_gate_type = layer.ffn_gate.type;
    gpu_layer.ffn_up_type = layer.ffn_up.type;
    gpu_layer.ffn_down_type = layer.ffn_down.type;
}

std::size_t gpu_fixed_bytes(const model_view &model) {
    const std::uint32_t in_dim = model.n_embd;

    std::size_t bytes =
        weight_bytes(model.token_embd, in_dim, model.vocab_size);

    if (model.output.data != nullptr) {
        bytes += weight_bytes(model.output, in_dim, model.vocab_size);
    }

    bytes += static_cast<std::size_t>(in_dim) * 4U;

    bytes += kv_cache_bytes(model) * 2U * model.n_layer;

    return bytes;
}

std::size_t gpu_plan_layers(const model_view &model, std::size_t budget_bytes,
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
        bytes += weight_row_bytes(layer.attn_norm.type, in_dim);
        bytes += weight_row_bytes(layer.ffn_norm.type, in_dim);
        bytes += static_cast<std::size_t>(model.head_dim) * 4U * 2U;
        bytes += weight_bytes(layer.attn_q, in_dim, q_rows);
        bytes += weight_bytes(layer.attn_k, in_dim, kv_rows);
        bytes += weight_bytes(layer.attn_v, in_dim, kv_rows);
        bytes += weight_bytes(layer.attn_output, in_dim, in_dim);
        bytes += weight_bytes(layer.ffn_gate, in_dim, model.n_ff);
        bytes += weight_bytes(layer.ffn_up, in_dim, model.n_ff);
        bytes += weight_bytes(layer.ffn_down, model.n_ff, in_dim);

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

void gpu_detach(gpu_state &state) {
    if (state.device != nullptr) {
        state.device->destroy_owned(gpu::buffer_owner::Translation);
    }

    state = gpu_state{};
}

std::uint32_t gpu_attach(gpu_state &state, gpu::device &device,
                         const model_view &model,
                         std::uint32_t requested_layers) {
    gpu_detach(state);

    try {
        state.device = &device;

        const std::uint32_t resident_layers =
            requested_layers < model.n_layer ? requested_layers : model.n_layer;

        state.layers.assign(resident_layers != 0
                                ? static_cast<std::size_t>(resident_layers)
                                : 1U,
                            layer_state{});

        state.token_embd = push_buffer(
            device,
            std::span{
                static_cast<const std::byte *>(model.token_embd.data),
                weight_bytes(model.token_embd, model.n_embd, model.vocab_size)},
            gpu::buffer_kind::Weight);

        if (model.output.data != nullptr) {
            state.output = push_buffer(
                device,
                std::span{
                    static_cast<const std::byte *>(model.output.data),
                    weight_bytes(model.output, model.n_embd, model.vocab_size)},
                gpu::buffer_kind::Weight);
        } else {
            state.output = state.token_embd;
        }

        if (model.output_norm != nullptr) {
            state.output_norm = push_buffer(
                device,
                std::as_bytes(std::span{
                    model.output_norm, static_cast<std::size_t>(model.n_embd)}),
                gpu::buffer_kind::Storage);
        }

        for (std::uint32_t i = 0; i < resident_layers; ++i) {
            upload_block(state, model, i);
            manotete::inference::check_cancelled();
        }

        if (!device.prewarm()) {
            gpu_detach(state);
            return 0;
        }

        state.layer_count = resident_layers;
        return resident_layers;
    } catch (const manotete::inference::cancelled_error &) {
        gpu_detach(state);
        throw;
    } catch (...) {
        gpu_detach(state);
        return 0;
    }
}
} // namespace manotete::inference::translate
