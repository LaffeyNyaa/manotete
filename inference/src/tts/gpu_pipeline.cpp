#include "mano/inference/tts/gpu_pipeline.h"

#include "mano/inference/cancel.h"
#include "mano/inference/log.h"
#include "mano/inference/ops/matmul.h"
#include "mano/inference/ops/weights.h"
#include "mano/inference/tts/state.h"

#include <cmath>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>

#include "mano/inference/tts/weights.h"

namespace mano::inference::tts {

using model::transformer_block;
using ops::packed_weight;

namespace {

constexpr std::uint32_t copy_groups(std::uint64_t count) {
    return static_cast<std::uint32_t>((count + 63u) / 64u);
}

std::size_t pad(std::size_t bytes) {
    return bytes + ((16u - (bytes & 15u)) & 15u);
}

std::size_t
block_bytes(const packed_weight *attn_norm, const packed_weight *attn_q,
            const packed_weight *attn_k, const packed_weight *attn_v,
            const packed_weight *attn_output, const packed_weight *ffn_norm,
            const packed_weight *ffn_gate, const packed_weight *ffn_up,
            const packed_weight *ffn_down, std::uint64_t n_embd,
            std::uint64_t hidden, std::uint64_t kv_dim, std::uint64_t n_ff,
            std::uint64_t head_dim) {
    std::size_t total = 0;
    total += ops::weight_bytes(*attn_norm, n_embd, 1);
    total += ops::weight_bytes(*attn_q, n_embd, hidden);
    total += ops::weight_bytes(*attn_k, n_embd, kv_dim);
    total += ops::weight_bytes(*attn_v, n_embd, kv_dim);
    total += ops::weight_bytes(*attn_output, hidden, n_embd);
    total += 2u * static_cast<std::size_t>(head_dim) * 4u;
    total += ops::weight_bytes(*ffn_norm, n_embd, 1);
    total += ops::weight_bytes(*ffn_gate, n_embd, n_ff);
    total += ops::weight_bytes(*ffn_up, n_embd, n_ff);
    total += ops::weight_bytes(*ffn_down, n_ff, n_embd);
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

bool push_layer(gpu::device &device, layer &dst, const packed_weight *attn_norm,
                const packed_weight *attn_q, const packed_weight *attn_k,
                const packed_weight *attn_v, const packed_weight *attn_output,
                const float *attn_q_norm, const float *attn_k_norm,
                const packed_weight *ffn_norm, const packed_weight *ffn_gate,
                const packed_weight *ffn_up, const packed_weight *ffn_down,
                std::uint64_t n_embd, std::uint64_t hidden,
                std::uint64_t kv_dim, std::uint64_t n_ff,
                std::uint64_t head_dim, std::uint64_t max_seq, const char *part,
                int index) {
    dst.attn_norm = push_norm(device, *attn_norm, n_embd);
    dst.attn_q_norm = push_vector(device, attn_q_norm, head_dim);
    dst.attn_k_norm = push_vector(device, attn_k_norm, head_dim);
    dst.ffn_norm = push_norm(device, *ffn_norm, n_embd);
    dst.attn_q = push_matrix(device, *attn_q, hidden, n_embd, &dst.attn_q_type);
    dst.attn_k = push_matrix(device, *attn_k, kv_dim, n_embd, &dst.attn_k_type);
    dst.attn_v = push_matrix(device, *attn_v, kv_dim, n_embd, &dst.attn_v_type);

    dst.attn_output = push_matrix(device, *attn_output, n_embd, hidden,
                                  &dst.attn_output_type);

    dst.ffn_gate =
        push_matrix(device, *ffn_gate, n_ff, n_embd, &dst.ffn_gate_type);

    dst.ffn_up = push_matrix(device, *ffn_up, n_ff, n_embd, &dst.ffn_up_type);

    dst.ffn_down =
        push_matrix(device, *ffn_down, n_embd, n_ff, &dst.ffn_down_type);

    dst.k_cache = push_cache(device, kv_dim, max_seq);
    dst.v_cache = push_cache(device, kv_dim, max_seq);

    const gpu::buffer_id ids[] = {
        dst.attn_norm, dst.attn_q_norm, dst.attn_k_norm, dst.ffn_norm,
        dst.attn_q,    dst.attn_k,      dst.attn_v,      dst.attn_output,
        dst.ffn_gate,  dst.ffn_up,      dst.ffn_down,    dst.k_cache,
        dst.v_cache};

    static constexpr const char *const names[] = {
        "attn_norm", "attn_q_norm", "attn_k_norm", "ffn_norm", "attn_q",
        "attn_k",    "attn_v",      "attn_output", "ffn_gate", "ffn_up",
        "ffn_down",  "k_cache",     "v_cache"};

    for (std::size_t slot = 0; slot < std::size(names); ++slot) {
        if (ids[slot] == 0) {
            const std::string part_name =
                std::string(part) + std::to_string(index) + "/" + names[slot];

            mano::inference::log_record(mano_log_level::Warning,
                                        mano_log_stage::GpuReserveFailed,
                                        part_name);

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
        mano::inference::log_record(
            mano_log_level::Warning, mano_log_stage::GpuReserveFailed,
            tg.output_norm == 0 ? "output_norm" : "output");

        return false;
    }

    for (int l = 0; l < bb.n_layer; ++l) {
        const transformer_block &layer = bb.layers[l];

        if (!push_layer(device, tg.backbone_blocks[static_cast<std::size_t>(l)],
                        &layer.attn_norm, &layer.attn_q, &layer.attn_k,
                        &layer.attn_v, &layer.attn_output, layer.attn_q_norm,
                        layer.attn_k_norm, &layer.ffn_norm, &layer.ffn_gate,
                        &layer.ffn_up, &layer.ffn_down, n_embd, hidden, kv_dim,
                        static_cast<std::uint64_t>(bb.n_ff), head_dim, max_seq,
                        "backbone", l)) {
            return false;
        }

        mano::inference::check_cancelled();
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

        if (!push_layer(device,
                        tg.predictor_blocks[static_cast<std::size_t>(l)],
                        &layer.attn_norm, &layer.attn_q, &layer.attn_k,
                        &layer.attn_v, &layer.attn_output, layer.attn_q_norm,
                        layer.attn_k_norm, &layer.ffn_norm, &layer.ffn_gate,
                        &layer.ffn_up, &layer.ffn_down, pred_embd, pred_hidden,
                        pred_kv_dim, static_cast<std::uint64_t>(pred.n_ff),
                        pred_head_dim, pred_max_seq, "predictor", l)) {
            return false;
        }

        mano::inference::check_cancelled();
    }

    const std::uint64_t head_rows =
        static_cast<std::uint64_t>(pred.n_code_vocab) *
        static_cast<std::uint64_t>(n_acoustic);

    tg.predictor_head = push_matrix(device, pred.head, head_rows, pred_embd,
                                    &tg.predictor_head_type);

    if (tg.predictor_head == 0) {
        mano::inference::log_record(mano_log_level::Warning,
                                    mano_log_stage::GpuReserveFailed,
                                    "predictor head");

        return false;
    }

    tg.predictor_code_norm = push_norm(device, pred.code_norm, pred_embd);

    if (tg.predictor_code_norm == 0) {
        mano::inference::log_record(mano_log_level::Warning,
                                    mano_log_stage::GpuReserveFailed,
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

    mano::inference::check_cancelled();

    if (!gpu_code2wav_attach(cw, tg)) {
        mano::inference::log_record(mano_log_level::Warning,
                                    mano_log_stage::GpuReserveFailed,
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
                &layer.attn_norm, &layer.attn_q, &layer.attn_k, &layer.attn_v,
                &layer.attn_output, &layer.ffn_norm, &layer.ffn_gate,
                &layer.ffn_up, &layer.ffn_down, n_embd, hidden, kv_dim,
                static_cast<std::uint64_t>(bb.n_ff), head_dim));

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
                &layer.attn_norm, &layer.attn_q, &layer.attn_k, &layer.attn_v,
                &layer.attn_output, &layer.ffn_norm, &layer.ffn_gate,
                &layer.ffn_up, &layer.ffn_down, pred_embd, pred_hidden,
                pred_kv_dim, static_cast<std::uint64_t>(pred.n_ff),
                pred_head_dim));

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

bool resident(const pipeline *gpu) { return gpu != nullptr; }

void detach(pipeline *&gpu) {
    if (gpu == nullptr) {
        return;
    }

    gpu_code2wav_release(*gpu);

    if (gpu->device != nullptr) {
        gpu->device->destroy_owned(gpu::buffer_owner::Speech);
    }

    delete gpu;
    gpu = nullptr;
}

bool attach(pipeline *&gpu, gpu::device &device, const backbone &bb,
            const predictor &pred, const decoder &cw,
            std::size_t budget_bytes) {
    detach(gpu);

    try {
        const std::size_t required = required_bytes(bb, pred, cw);

        if (required == 0) {
            mano::inference::log_record(mano_log_level::Warning,
                                        mano_log_stage::GpuNotAttachable);

            return false;
        }

        if (required > budget_bytes) {
            mano::inference::log_record(
                mano_log_level::Warning, mano_log_stage::GpuBudgetShort,
                static_cast<std::int64_t>(required),
                static_cast<std::int64_t>(budget_bytes));

            return false;
        }

        auto residency = std::make_unique<pipeline>();
        residency->device = &device;
        gpu = residency.release();

        mano::inference::check_cancelled();

        if (!reserve(*gpu, bb, pred, cw)) {
            mano::inference::log_record(mano_log_level::Warning,
                                        mano_log_stage::GpuWeightsUnfit);

            detach(gpu);
            return false;
        }

        if (!device.prewarm()) {
            mano::inference::log_record(mano_log_level::Warning,
                                        mano_log_stage::GpuPrewarmFailed);

            detach(gpu);
            return false;
        }

        mano::inference::check_cancelled();
        return true;
    } catch (const mano::inference::cancelled_error &) {
        detach(gpu);
        throw;
    } catch (const std::exception &error) {
        mano::inference::log_record(mano_log_level::Warning,
                                    mano_log_stage::GpuAttachError,
                                    error.what());

        detach(gpu);
        return false;
    } catch (...) {
        mano::inference::log_record(mano_log_level::Warning,
                                    mano_log_stage::GpuAttachError,
                                    "unknown error");

        detach(gpu);
        return false;
    }
}

namespace {

gpu::device &device_of(pipeline &tg) { return *tg.device; }

} // namespace

bool copy(pipeline &tg, gpu::buffer_id src, gpu::buffer_id dst,
          std::uint32_t rows, std::uint32_t row_elems, std::uint32_t src_off,
          std::uint32_t dst_off, std::uint32_t src_stride,
          std::uint32_t dst_stride) {
    try {
        gpu::param_block params{};
        params.rows = rows;
        params.dim = row_elems;
        params.aux0 = src_off;
        params.aux1 = dst_off;
        params.aux2 = src_stride;
        params.aux3 = dst_stride;
        const gpu::binding bindings[] = {{1, src}, {5, dst}};

        device_of(tg).dispatch("copy", copy_groups(rows * row_elems), 1u, 1u,
                               params, bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool rms_norm(pipeline &tg, gpu::buffer_id x, gpu::buffer_id weight,
              gpu::buffer_id out, std::uint32_t rows, std::uint32_t dim,
              float eps, std::uint32_t src_off) {
    try {
        gpu::param_block params{};
        params.rows = rows;
        params.dim = dim;
        params.eps = eps;
        params.aux0 = src_off;
        const gpu::binding bindings[] = {{1, x}, {2, weight}, {5, out}};
        device_of(tg).dispatch("rms_norm", rows, 1u, 1u, params, bindings);
        return true;
    } catch (...) {
        return false;
    }
}

bool matmul(pipeline &tg, gpu::buffer_id x, gpu::buffer_id weights,
            ops::weight_type wt, std::uint32_t rows, std::uint32_t in_dim,
            std::uint32_t out_dim, std::uint32_t row_offset,
            gpu::buffer_id out) {
    try {
        gpu::param_block params{};
        params.rows = rows;
        params.dim = in_dim;
        params.out = out_dim;
        params.flags = static_cast<std::uint32_t>(wt);

        switch (wt) {
        case ops::weight_type::F32:
        case ops::weight_type::F16:
            params.aux0 = row_offset * in_dim;
            break;
        case ops::weight_type::Q4K:
            params.aux1 = row_offset * (in_dim / 256u) * 144u;
            break;
        case ops::weight_type::Q6K:
            params.aux1 = row_offset * (in_dim / 256u) * 210u;
            break;
        default:
            return false;
        }

        params.aux2 = ops::matmul_wave_rows(wt, out_dim);
        params.aux3 = ops::matmul_seq_tile(wt, out_dim, rows);

        const gpu::binding bindings[] = {{1, x}, {2, weights}, {5, out}};

        device_of(tg).dispatch("matmul", ops::matmul_groups(wt, out_dim),
                               ops::matmul_seq_groups(wt, out_dim, rows), 1u,
                               params, bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool split_heads(pipeline &tg, gpu::buffer_id src, gpu::buffer_id dst,
                 std::uint32_t seq, std::uint32_t head_dim,
                 std::uint32_t heads) {
    try {
        gpu::param_block params{};
        params.rows = seq;
        params.dim = head_dim;
        params.out = heads;
        const gpu::binding bindings[] = {{1, src}, {5, dst}};

        device_of(tg).dispatch("split_heads",
                               copy_groups(heads * seq * head_dim), 1u, 1u,
                               params, bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool merge_heads(pipeline &tg, gpu::buffer_id src, gpu::buffer_id dst,
                 std::uint32_t seq, std::uint32_t head_dim,
                 std::uint32_t heads) {
    try {
        gpu::param_block params{};
        params.rows = seq;
        params.dim = head_dim;
        params.out = heads;
        const gpu::binding bindings[] = {{1, src}, {5, dst}};

        device_of(tg).dispatch("merge_heads",
                               copy_groups(heads * seq * head_dim), 1u, 1u,
                               params, bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool rope(pipeline &tg, gpu::buffer_id x, std::uint32_t rows,
          std::uint32_t head_dim, std::uint32_t heads, float theta_scale) {
    try {
        gpu::param_block params{};
        params.rows = rows;
        params.dim = head_dim;
        params.out = heads;
        params.scale = theta_scale;
        const gpu::binding bindings[] = {{1, x}, {2, tg.positions}};

        device_of(tg).dispatch("rope_1d", copy_groups(head_dim / 2u), rows,
                               heads, params, bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool kv_append(pipeline &tg, gpu::buffer_id k, gpu::buffer_id v,
               gpu::buffer_id k_cache, gpu::buffer_id v_cache,
               std::uint32_t seq, std::uint32_t head_dim,
               std::uint32_t kv_heads, std::uint32_t n_kv,
               std::uint32_t max_seq) {
    try {
        gpu::param_block params{};
        params.rows = seq;
        params.dim = head_dim;
        params.out = kv_heads;
        params.aux0 = n_kv;
        params.aux1 = max_seq;

        const gpu::binding bindings[] = {
            {1, k}, {2, v}, {5, k_cache}, {6, v_cache}};

        device_of(tg).dispatch("kv_append", copy_groups(head_dim), seq,
                               kv_heads, params, bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool attention(pipeline &tg, gpu::buffer_id q, gpu::buffer_id k_cache,
               gpu::buffer_id v_cache, gpu::buffer_id out, std::uint32_t seq,
               std::uint32_t head_dim, std::uint32_t heads,
               std::uint32_t kv_heads, std::uint32_t n_kv,
               std::uint32_t max_seq) {
    try {
        gpu::param_block params{};
        params.rows = seq;
        params.dim = head_dim;
        params.out = heads;
        params.aux0 = n_kv;
        params.aux1 = max_seq;
        params.aux2 = kv_heads;
        params.flags = 1;
        params.scale = 1.0f / std::sqrt(static_cast<float>(head_dim));

        const gpu::binding bindings[] = {
            {1, q}, {2, k_cache}, {3, v_cache}, {5, out}};

        device_of(tg).dispatch("attention_kv", heads, seq, 1u, params,
                               bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool add(pipeline &tg, gpu::buffer_id a, gpu::buffer_id b, gpu::buffer_id out,
         std::uint32_t count) {
    try {
        gpu::param_block params{};
        params.rows = count;
        const gpu::binding bindings[] = {{1, a}, {2, b}, {5, out}};

        device_of(tg).dispatch("add", copy_groups(count), 1u, 1u, params,
                               bindings);

        return true;
    } catch (...) {
        return false;
    }
}

bool swiglu(pipeline &tg, gpu::buffer_id gate, gpu::buffer_id up,
            gpu::buffer_id out, std::uint32_t count) {
    try {
        gpu::param_block params{};
        params.rows = count;
        const gpu::binding bindings[] = {{1, gate}, {2, up}, {5, out}};

        device_of(tg).dispatch("swiglu", copy_groups(count), 1u, 1u, params,
                               bindings);

        return true;
    } catch (...) {
        return false;
    }
}

} // namespace mano::inference::tts
