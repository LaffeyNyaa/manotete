#include "manotete/inference/tts/gpu_pipeline.h"

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <stdexcept>
#include <string>

#include "manotete/inference/cancel.h"
#include "manotete/inference/gpu/device.h"
#include "manotete/inference/log.h"
#include "manotete/inference/ops/weights.h"
#include "manotete/inference/tts/state.h"
#include "manotete/inference/tts/weights.h"

namespace manotete::inference::tts {
using model::transformer_block;
using ops::packed_weight;

namespace {
std::size_t pad(std::size_t bytes) {
    return bytes + ((16u - (bytes & 15u)) & 15u);
}

/** The nine packed weight matrices one transformer block owns, in the order the
    block reserves them; a POD so a `q` cannot be handed over as a `k`. */
struct block_weights {
    const packed_weight *attn_norm;
    const packed_weight *attn_q;
    const packed_weight *attn_k;
    const packed_weight *attn_v;
    const packed_weight *attn_output;
    const packed_weight *ffn_norm;
    const packed_weight *ffn_gate;
    const packed_weight *ffn_up;
    const packed_weight *ffn_down;
};

/** The two per-head norm vectors that ride beside a block's attention. */
struct block_norms {
    const float *attn_q_norm;
    const float *attn_k_norm;
};

/** The element widths a block's matrices are sized from. */
struct block_shape {
    std::uint64_t n_embd;
    std::uint64_t hidden;
    std::uint64_t kv_dim;
    std::uint64_t n_ff;
    std::uint64_t head_dim;
};

std::size_t block_bytes(const block_weights &weights,
                        const block_shape &shape) {
    std::size_t total = 0;
    total += ops::weight_bytes(*weights.attn_norm, shape.n_embd, 1);
    total += ops::weight_bytes(*weights.attn_q, shape.n_embd, shape.hidden);
    total += ops::weight_bytes(*weights.attn_k, shape.n_embd, shape.kv_dim);
    total += ops::weight_bytes(*weights.attn_v, shape.n_embd, shape.kv_dim);

    total +=
        ops::weight_bytes(*weights.attn_output, shape.hidden, shape.n_embd);

    total += 2u * static_cast<std::size_t>(shape.head_dim) * 4u;
    total += ops::weight_bytes(*weights.ffn_norm, shape.n_embd, 1);
    total += ops::weight_bytes(*weights.ffn_gate, shape.n_embd, shape.n_ff);
    total += ops::weight_bytes(*weights.ffn_up, shape.n_embd, shape.n_ff);
    total += ops::weight_bytes(*weights.ffn_down, shape.n_ff, shape.n_embd);
    return total;
}

std::size_t activation_bytes(const backbone &bb) {
    const std::uint64_t seq = prompt_batch;
    const std::uint64_t n_embd = static_cast<std::uint64_t>(bb.n_embd);

    const std::uint64_t hidden = static_cast<std::uint64_t>(bb.n_head) *
                                 static_cast<std::uint64_t>(bb.head_dim);

    const std::uint64_t kv_dim = static_cast<std::uint64_t>(bb.n_head_kv) *
                                 static_cast<std::uint64_t>(bb.head_dim);

    const std::uint64_t n_ff = static_cast<std::uint64_t>(bb.n_ff);

    const std::uint64_t n_logits = static_cast<std::uint64_t>(bb.vocab) -
                                   static_cast<std::uint64_t>(bb.logits_base);

    const std::uint64_t elements =
        seq * (n_embd + hidden * 4u + kv_dim * 4u + n_embd + n_ff * 3u) +
        n_embd + n_logits;

    return static_cast<std::size_t>(elements * 4u);
}

std::size_t prefix_bytes(const backbone &bb) {
    return static_cast<std::size_t>(bb.n_layer) *
           static_cast<std::size_t>(bb.n_head_kv) *
           static_cast<std::size_t>(prompt_head_rows + 1) *
           static_cast<std::size_t>(bb.head_dim) * 4u;
}

gpu::buffer_id push_matrix(gpu::device &device, const packed_weight &weight,
                           std::uint64_t rows, std::uint64_t row_elems,
                           ops::weight_type *out_type) {
    const std::size_t bytes = ops::weight_bytes(weight, row_elems, rows);

    const gpu::buffer_id id = device.create_buffer(
        bytes, gpu::buffer_kind::Weight, gpu::buffer_owner::Speech);

    try {
        device.buffer_upload(id, weight.data, bytes, 0);
    } catch (...) {
        device.destroy_buffer(id);
        throw;
    }

    *out_type = weight.type;
    return id;
}

gpu::buffer_id push_vector(gpu::device &device, const float *data,
                           std::uint64_t dim) {
    if (data == nullptr) {
        return 0;
    }

    const std::size_t bytes = static_cast<std::size_t>(dim) * 4u;

    const gpu::buffer_id id = device.create_buffer(
        bytes, gpu::buffer_kind::Storage, gpu::buffer_owner::Speech);

    try {
        device.buffer_upload(id, data, bytes, 0);
    } catch (...) {
        device.destroy_buffer(id);
        throw;
    }

    return id;
}

gpu::buffer_id push_norm(gpu::device &device, const packed_weight &weight,
                         std::uint64_t dim) {
    if (weight.type != ops::weight_type::F32) {
        return 0;
    }

    return push_vector(device, static_cast<const float *>(weight.data), dim);
}

gpu::buffer_id push_cache(gpu::device &device, std::uint64_t kv_dim,
                          std::uint64_t max_seq) {
    return device.create_buffer(static_cast<std::size_t>(kv_dim * max_seq * 4u),
                                gpu::buffer_kind::Storage,
                                gpu::buffer_owner::Speech);
}

bool push_layer(gpu::device &device, layer &dst, const block_weights &weights,
                const block_norms &norms, const block_shape &shape,
                std::uint64_t max_seq, const char *part, int index) {
    dst.attn_norm = push_norm(device, *weights.attn_norm, shape.n_embd);
    dst.attn_q_norm = push_vector(device, norms.attn_q_norm, shape.head_dim);
    dst.attn_k_norm = push_vector(device, norms.attn_k_norm, shape.head_dim);
    dst.ffn_norm = push_norm(device, *weights.ffn_norm, shape.n_embd);

    dst.attn_q = push_matrix(device, *weights.attn_q, shape.hidden,
                             shape.n_embd, &dst.attn_q_type);

    dst.attn_k = push_matrix(device, *weights.attn_k, shape.kv_dim,
                             shape.n_embd, &dst.attn_k_type);

    dst.attn_v = push_matrix(device, *weights.attn_v, shape.kv_dim,
                             shape.n_embd, &dst.attn_v_type);

    dst.attn_output = push_matrix(device, *weights.attn_output, shape.n_embd,
                                  shape.hidden, &dst.attn_output_type);

    dst.ffn_gate = push_matrix(device, *weights.ffn_gate, shape.n_ff,
                               shape.n_embd, &dst.ffn_gate_type);

    dst.ffn_up = push_matrix(device, *weights.ffn_up, shape.n_ff, shape.n_embd,
                             &dst.ffn_up_type);

    dst.ffn_down = push_matrix(device, *weights.ffn_down, shape.n_embd,
                               shape.n_ff, &dst.ffn_down_type);

    dst.k_cache = push_cache(device, shape.kv_dim, max_seq);
    dst.v_cache = push_cache(device, shape.kv_dim, max_seq);

    const gpu::buffer_id ids[] = {
        dst.attn_norm, dst.attn_q_norm, dst.attn_k_norm, dst.ffn_norm,
        dst.attn_q,    dst.attn_k,      dst.attn_v,      dst.attn_output,
        dst.ffn_gate,  dst.ffn_up,      dst.ffn_down,    dst.k_cache,
        dst.v_cache};

    static constexpr const char *names[] = {
        "attn_norm", "attn_q_norm", "attn_k_norm", "ffn_norm", "attn_q",
        "attn_k",    "attn_v",      "attn_output", "ffn_gate", "ffn_up",
        "ffn_down",  "k_cache",     "v_cache"};

    for (std::size_t slot = 0; slot < std::size(names); ++slot) {
        if (ids[slot] == 0) {
            const std::string part_name =
                std::string(part) + std::to_string(index) + "/" + names[slot];

            manotete::inference::log_record(
                manotete_log_level::Warning,
                manotete_log_stage::GpuReserveFailed, part_name);

            return false;
        }
    }

    return true;
}

bool reserve(pipeline &tg, const backbone &bb, const predictor &pred,
             const decoder &cw) {
    gpu::device &device = *tg.device;
    const std::uint64_t n_embd = static_cast<std::uint64_t>(bb.n_embd);

    const std::uint64_t hidden = static_cast<std::uint64_t>(bb.n_head) *
                                 static_cast<std::uint64_t>(bb.head_dim);

    const std::uint64_t kv_dim = static_cast<std::uint64_t>(bb.n_head_kv) *
                                 static_cast<std::uint64_t>(bb.head_dim);

    const std::uint64_t head_dim = static_cast<std::uint64_t>(bb.head_dim);

    const std::uint64_t max_seq =
        static_cast<std::uint64_t>(bb.kv[0].max_seq());

    const std::uint64_t n_logits = static_cast<std::uint64_t>(bb.vocab) -
                                   static_cast<std::uint64_t>(bb.logits_base);

    tg.backbone_blocks.resize(static_cast<std::size_t>(bb.n_layer));
    tg.predictor_blocks.resize(static_cast<std::size_t>(pred.n_layer));
    tg.output_norm = push_norm(device, bb.output_norm, n_embd);

    tg.output =
        push_matrix(device, bb.output, n_logits, n_embd, &tg.output_type);

    if (tg.output_norm == 0 || tg.output == 0) {
        manotete::inference::log_record(
            manotete_log_level::Warning, manotete_log_stage::GpuReserveFailed,
            tg.output_norm == 0 ? "output_norm" : "output");

        return false;
    }

    for (int l = 0; l < bb.n_layer; ++l) {
        const transformer_block &layer = bb.layers[l];

        if (!push_layer(device, tg.backbone_blocks[static_cast<std::size_t>(l)],

                        block_weights{.attn_norm = &layer.attn_norm,
                                      .attn_q = &layer.attn_q,
                                      .attn_k = &layer.attn_k,
                                      .attn_v = &layer.attn_v,
                                      .attn_output = &layer.attn_output,
                                      .ffn_norm = &layer.ffn_norm,
                                      .ffn_gate = &layer.ffn_gate,
                                      .ffn_up = &layer.ffn_up,
                                      .ffn_down = &layer.ffn_down},

                        block_norms{.attn_q_norm = layer.attn_q_norm.get(),
                                    .attn_k_norm = layer.attn_k_norm.get()},

                        block_shape{.n_embd = n_embd,
                                    .hidden = hidden,
                                    .kv_dim = kv_dim,
                                    .n_ff = static_cast<std::uint64_t>(bb.n_ff),
                                    .head_dim = head_dim},

                        max_seq, "backbone", l)) {
            return false;
        }

        manotete::inference::check_cancelled();
    }

    const std::uint64_t pred_embd = static_cast<std::uint64_t>(pred.n_embd);

    const std::uint64_t pred_hidden = static_cast<std::uint64_t>(pred.n_head) *
                                      static_cast<std::uint64_t>(pred.head_dim);

    const std::uint64_t pred_kv_dim =
        static_cast<std::uint64_t>(pred.n_head_kv) *
        static_cast<std::uint64_t>(pred.head_dim);

    const std::uint64_t pred_head_dim =
        static_cast<std::uint64_t>(pred.head_dim);

    const std::uint64_t pred_max_seq =
        static_cast<std::uint64_t>(pred.kv[0].max_seq());

    for (int l = 0; l < pred.n_layer; ++l) {
        const transformer_block &layer = pred.layers[l];

        if (!push_layer(
                device, tg.predictor_blocks[static_cast<std::size_t>(l)],

                block_weights{.attn_norm = &layer.attn_norm,
                              .attn_q = &layer.attn_q,
                              .attn_k = &layer.attn_k,
                              .attn_v = &layer.attn_v,
                              .attn_output = &layer.attn_output,
                              .ffn_norm = &layer.ffn_norm,
                              .ffn_gate = &layer.ffn_gate,
                              .ffn_up = &layer.ffn_up,
                              .ffn_down = &layer.ffn_down},

                block_norms{.attn_q_norm = layer.attn_q_norm.get(),
                            .attn_k_norm = layer.attn_k_norm.get()},

                block_shape{.n_embd = pred_embd,
                            .hidden = pred_hidden,
                            .kv_dim = pred_kv_dim,
                            .n_ff = static_cast<std::uint64_t>(pred.n_ff),
                            .head_dim = pred_head_dim},

                pred_max_seq, "predictor", l)) {
            return false;
        }

        manotete::inference::check_cancelled();
    }

    const std::uint64_t head_rows =
        static_cast<std::uint64_t>(pred.n_code_vocab) *
        static_cast<std::uint64_t>(n_acoustic);

    tg.predictor_head = push_matrix(device, pred.head, head_rows, pred_embd,
                                    &tg.predictor_head_type);

    if (tg.predictor_head == 0) {
        manotete::inference::log_record(manotete_log_level::Warning,
                                        manotete_log_stage::GpuReserveFailed,
                                        "predictor head");

        return false;
    }

    tg.predictor_code_norm = push_norm(device, pred.code_norm, pred_embd);

    if (tg.predictor_code_norm == 0) {
        manotete::inference::log_record(manotete_log_level::Warning,
                                        manotete_log_stage::GpuReserveFailed,
                                        "predictor code norm");

        return false;
    }

    tg.positions = device.create_buffer(
        static_cast<std::size_t>(prompt_batch) * 4u, gpu::buffer_kind::Storage,
        gpu::buffer_owner::Speech);

    tg.x[0] = device.create_buffer(
        static_cast<std::size_t>(prompt_batch) * n_embd * 4u,
        gpu::buffer_kind::Storage, gpu::buffer_owner::Speech);

    tg.x[1] = device.create_buffer(
        static_cast<std::size_t>(prompt_batch) * n_embd * 4u,
        gpu::buffer_kind::Storage, gpu::buffer_owner::Speech);

    tg.backbone_rope_scale =
        std::pow(bb.rope_base, -2.0f / static_cast<float>(bb.head_dim));

    tg.predictor_rope_scale =
        std::pow(pred.rope_base, -2.0f / static_cast<float>(pred.head_dim));

    manotete::inference::check_cancelled();

    if (!gpu_code2wav_attach(cw, tg)) {
        manotete::inference::log_record(manotete_log_level::Warning,
                                        manotete_log_stage::GpuReserveFailed,
                                        "code2wav");

        return false;
    }

    return true;
}
} // namespace

std::size_t required_bytes(const backbone &bb, const predictor &pred,
                           const decoder &cw) {
    try {
        if (bb.n_layer <= 0 || pred.n_layer <= 0) {
            return 0;
        }

        const std::uint64_t n_embd = static_cast<std::uint64_t>(bb.n_embd);

        const std::uint64_t hidden = static_cast<std::uint64_t>(bb.n_head) *
                                     static_cast<std::uint64_t>(bb.head_dim);

        const std::uint64_t kv_dim = static_cast<std::uint64_t>(bb.n_head_kv) *
                                     static_cast<std::uint64_t>(bb.head_dim);

        const std::uint64_t head_dim = static_cast<std::uint64_t>(bb.head_dim);

        const std::uint64_t n_logits =
            static_cast<std::uint64_t>(bb.vocab) -
            static_cast<std::uint64_t>(bb.logits_base);

        const std::uint64_t max_seq =
            static_cast<std::uint64_t>(bb.kv[0].max_seq());

        std::size_t total = 0;
        total += pad(ops::weight_bytes(bb.output_norm, n_embd, 1));
        total += pad(ops::weight_bytes(bb.output, n_embd, n_logits));

        for (int l = 0; l < bb.n_layer; ++l) {
            const transformer_block &layer = bb.layers[l];

            total += pad(block_bytes(

                block_weights{.attn_norm = &layer.attn_norm,
                              .attn_q = &layer.attn_q,
                              .attn_k = &layer.attn_k,
                              .attn_v = &layer.attn_v,
                              .attn_output = &layer.attn_output,
                              .ffn_norm = &layer.ffn_norm,
                              .ffn_gate = &layer.ffn_gate,
                              .ffn_up = &layer.ffn_up,
                              .ffn_down = &layer.ffn_down},

                block_shape{.n_embd = n_embd,
                            .hidden = hidden,
                            .kv_dim = kv_dim,
                            .n_ff = static_cast<std::uint64_t>(bb.n_ff),
                            .head_dim = head_dim}));

            total += pad(static_cast<std::size_t>(2u * kv_dim * max_seq * 4u));
        }

        const std::uint64_t pred_embd = static_cast<std::uint64_t>(pred.n_embd);

        const std::uint64_t pred_hidden =
            static_cast<std::uint64_t>(pred.n_head) *
            static_cast<std::uint64_t>(pred.head_dim);

        const std::uint64_t pred_kv_dim =
            static_cast<std::uint64_t>(pred.n_head_kv) *
            static_cast<std::uint64_t>(pred.head_dim);

        const std::uint64_t pred_head_dim =
            static_cast<std::uint64_t>(pred.head_dim);

        const std::uint64_t pred_max_seq =
            static_cast<std::uint64_t>(pred.kv[0].max_seq());

        for (int l = 0; l < pred.n_layer; ++l) {
            const transformer_block &layer = pred.layers[l];

            total += pad(block_bytes(

                block_weights{.attn_norm = &layer.attn_norm,
                              .attn_q = &layer.attn_q,
                              .attn_k = &layer.attn_k,
                              .attn_v = &layer.attn_v,
                              .attn_output = &layer.attn_output,
                              .ffn_norm = &layer.ffn_norm,
                              .ffn_gate = &layer.ffn_gate,
                              .ffn_up = &layer.ffn_up,
                              .ffn_down = &layer.ffn_down},

                block_shape{.n_embd = pred_embd,
                            .hidden = pred_hidden,
                            .kv_dim = pred_kv_dim,
                            .n_ff = static_cast<std::uint64_t>(pred.n_ff),
                            .head_dim = pred_head_dim}));

            total += pad(
                static_cast<std::size_t>(2u * pred_kv_dim * pred_max_seq * 4u));
        }

        total += pad(
            ops::weight_bytes(pred.head, pred_embd,
                              static_cast<std::uint64_t>(pred.n_code_vocab) *
                                  static_cast<std::uint64_t>(n_acoustic)));

        total += pad(ops::weight_bytes(pred.code_norm, pred_embd, 1));

        total += pad(static_cast<std::size_t>(prompt_batch) * 4u);
        total += 2u * pad(static_cast<std::size_t>(prompt_batch) * n_embd * 4u);
        total += pad(activation_bytes(bb));
        total += pad(prefix_bytes(bb));
        total += gpu_code2wav_required_bytes(cw);
        return total;
    } catch (...) {
        return 0;
    }
}

void detach(pipeline *&gpu) {
    if (gpu == nullptr) {
        return;
    }

    std::unique_ptr<pipeline> residency(gpu);
    gpu = nullptr;

    gpu_code2wav_release(*residency);

    if (residency->device != nullptr) {
        residency->device->destroy_owned(gpu::buffer_owner::Speech);
    }
}

bool attach(pipeline *&gpu, gpu::device &device, const backbone &bb,
            const predictor &pred, const decoder &cw,
            std::size_t budget_bytes) {
    detach(gpu);

    try {
        const std::size_t required = required_bytes(bb, pred, cw);

        if (required == 0) {
            manotete::inference::log_record(
                manotete_log_level::Warning,
                manotete_log_stage::GpuNotAttachable);

            return false;
        }

        if (required > budget_bytes) {
            manotete::inference::log_record(
                manotete_log_level::Warning, manotete_log_stage::GpuBudgetShort,
                static_cast<std::int64_t>(required),
                static_cast<std::int64_t>(budget_bytes));

            return false;
        }

        auto residency = std::make_unique<pipeline>();
        residency->device = &device;
        gpu = residency.release();

        manotete::inference::check_cancelled();

        if (!reserve(*gpu, bb, pred, cw)) {
            manotete::inference::log_record(
                manotete_log_level::Warning,
                manotete_log_stage::GpuWeightsUnfit);

            detach(gpu);
            return false;
        }

        if (!device.prewarm()) {
            manotete::inference::log_record(
                manotete_log_level::Warning,
                manotete_log_stage::GpuPrewarmFailed);

            detach(gpu);
            return false;
        }

        manotete::inference::check_cancelled();
        return true;
    } catch (const manotete::inference::cancelled_error &) {
        detach(gpu);
        throw;
    } catch (const std::exception &) {
        manotete::inference::log_record(manotete_log_level::Warning,
                                        manotete_log_stage::GpuAttachError);

        detach(gpu);
        return false;
    } catch (...) {
        manotete::inference::log_record(manotete_log_level::Warning,
                                        manotete_log_stage::GpuAttachError);

        detach(gpu);
        return false;
    }
}
} // namespace manotete::inference::tts
