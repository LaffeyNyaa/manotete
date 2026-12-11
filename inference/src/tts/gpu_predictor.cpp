#include <cstddef>
#include <cstdint>

#include "manotete/inference/gpu/device.h"
#include "manotete/inference/tts/gpu_pipeline.h"
#include "manotete/inference/tts/weights.h"

namespace manotete::inference::tts {
namespace {
gpu::buffer_id alloc(pipeline &tg, std::uint32_t elements) {
    return tg.device->arena_alloc(static_cast<std::size_t>(elements) *
                                      sizeof(float),
                                  gpu::buffer_owner::Speech);
}

bool predictor_block_forward(const predictor &pred, pipeline &tg,
                             const layer &blk, std::uint32_t *current,
                             std::uint32_t appending) {
    const std::uint32_t n_embd = static_cast<std::uint32_t>(pred.n_embd);
    const std::uint32_t n_head = static_cast<std::uint32_t>(pred.n_head);
    const std::uint32_t n_head_kv = static_cast<std::uint32_t>(pred.n_head_kv);
    const std::uint32_t head_dim = static_cast<std::uint32_t>(pred.head_dim);
    const std::uint32_t n_ff = static_cast<std::uint32_t>(pred.n_ff);
    const std::uint32_t hidden = n_head * head_dim;
    const std::uint32_t kv_dim = n_head_kv * head_dim;

    const std::uint32_t max_seq =
        static_cast<std::uint32_t>(pred.kv[0].max_seq());

    const gpu::buffer_id h = alloc(tg, n_embd);
    const gpu::buffer_id q = alloc(tg, hidden);
    const gpu::buffer_id qn = alloc(tg, hidden);
    const gpu::buffer_id k = alloc(tg, kv_dim);
    const gpu::buffer_id kn = alloc(tg, kv_dim);
    const gpu::buffer_id v = alloc(tg, kv_dim);
    const gpu::buffer_id attn = alloc(tg, hidden);
    const gpu::buffer_id proj = alloc(tg, n_embd);
    const gpu::buffer_id gate = alloc(tg, n_ff);
    const gpu::buffer_id up = alloc(tg, n_ff);
    const gpu::buffer_id ffn = alloc(tg, n_ff);

    if (!rms_norm(tg, rms_norm_extent{.x = tg.x[*current],
                                      .weight = blk.attn_norm,
                                      .out = h,
                                      .rows = 1,
                                      .dim = n_embd,
                                      .eps = pred.eps,
                                      .src_off = 0}) ||

        !matmul(tg, matmul_extent{.x = h,
                                  .weights = blk.attn_q,
                                  .wt = blk.attn_q_type,
                                  .rows = 1,
                                  .in_dim = n_embd,
                                  .out_dim = hidden,
                                  .row_offset = 0,
                                  .out = q}) ||

        !rms_norm(tg, rms_norm_extent{.x = q,
                                      .weight = blk.attn_q_norm,
                                      .out = qn,
                                      .rows = n_head,
                                      .dim = head_dim,
                                      .eps = pred.eps,
                                      .src_off = 0}) ||

        !rope(tg, rope_extent{.x = qn,
                              .rows = 1,
                              .head_dim = head_dim,
                              .heads = n_head,
                              .theta_scale = tg.predictor_rope_scale})) {
        return false;
    }

    if (!matmul(tg, matmul_extent{.x = h,
                                  .weights = blk.attn_k,
                                  .wt = blk.attn_k_type,
                                  .rows = 1,
                                  .in_dim = n_embd,
                                  .out_dim = kv_dim,
                                  .row_offset = 0,
                                  .out = k}) ||

        !rms_norm(tg, rms_norm_extent{.x = k,
                                      .weight = blk.attn_k_norm,
                                      .out = kn,
                                      .rows = n_head_kv,
                                      .dim = head_dim,
                                      .eps = pred.eps,
                                      .src_off = 0}) ||

        !rope(tg, rope_extent{.x = kn,
                              .rows = 1,
                              .head_dim = head_dim,
                              .heads = n_head_kv,
                              .theta_scale = tg.predictor_rope_scale}) ||

        !matmul(tg, matmul_extent{.x = h,
                                  .weights = blk.attn_v,
                                  .wt = blk.attn_v_type,
                                  .rows = 1,
                                  .in_dim = n_embd,
                                  .out_dim = kv_dim,
                                  .row_offset = 0,
                                  .out = v}) ||

        !kv_append(tg, kv_append_extent{.k = kn,
                                        .v = v,
                                        .k_cache = blk.k_cache,
                                        .v_cache = blk.v_cache,
                                        .seq = 1,
                                        .head_dim = head_dim,
                                        .kv_heads = n_head_kv,
                                        .n_kv = appending,
                                        .max_seq = max_seq})) {
        return false;
    }

    if (!attention(tg, attention_extent{.q = qn,
                                        .k_cache = blk.k_cache,
                                        .v_cache = blk.v_cache,
                                        .out = attn,
                                        .seq = 1,
                                        .head_dim = head_dim,
                                        .heads = n_head,
                                        .kv_heads = n_head_kv,
                                        .n_kv = appending + 1u,
                                        .max_seq = max_seq}) ||

        !matmul(tg, matmul_extent{.x = attn,
                                  .weights = blk.attn_output,
                                  .wt = blk.attn_output_type,
                                  .rows = 1,
                                  .in_dim = hidden,
                                  .out_dim = n_embd,
                                  .row_offset = 0,
                                  .out = proj}) ||

        !add(tg, add_extent{.a = tg.x[*current],
                            .b = proj,
                            .out = tg.x[1u - *current],
                            .count = n_embd})) {
        return false;
    }

    *current = 1u - *current;

    if (!rms_norm(tg, rms_norm_extent{.x = tg.x[*current],
                                      .weight = blk.ffn_norm,
                                      .out = h,
                                      .rows = 1,
                                      .dim = n_embd,
                                      .eps = pred.eps,
                                      .src_off = 0}) ||

        !matmul(tg, matmul_extent{.x = h,
                                  .weights = blk.ffn_gate,
                                  .wt = blk.ffn_gate_type,
                                  .rows = 1,
                                  .in_dim = n_embd,
                                  .out_dim = n_ff,
                                  .row_offset = 0,
                                  .out = gate}) ||

        !matmul(tg, matmul_extent{.x = h,
                                  .weights = blk.ffn_up,
                                  .wt = blk.ffn_up_type,
                                  .rows = 1,
                                  .in_dim = n_embd,
                                  .out_dim = n_ff,
                                  .row_offset = 0,
                                  .out = up}) ||

        !swiglu(
            tg,
            swiglu_extent{.gate = gate, .up = up, .out = ffn, .count = n_ff}) ||

        !matmul(tg, matmul_extent{.x = ffn,
                                  .weights = blk.ffn_down,
                                  .wt = blk.ffn_down_type,
                                  .rows = 1,
                                  .in_dim = n_ff,
                                  .out_dim = n_embd,
                                  .row_offset = 0,
                                  .out = proj}) ||

        !add(tg, add_extent{.a = tg.x[*current],
                            .b = proj,
                            .out = tg.x[1u - *current],
                            .count = n_embd})) {
        return false;
    }

    *current = 1u - *current;
    return true;
}
} // namespace

int gpu_predictor_row(const predictor &pred, pipeline &tg, const float *x,
                      int position, float *out) {
    if (x == nullptr || position < 0) {
        return -1;
    }

    try {
        gpu::device &device = *tg.device;
        const std::uint32_t n_embd = static_cast<std::uint32_t>(pred.n_embd);

        const std::uint32_t position_value =
            static_cast<std::uint32_t>(position);

        const std::uint32_t appending =
            static_cast<std::uint32_t>(tg.predictor_n_kv);

        const std::uint32_t max_seq =
            static_cast<std::uint32_t>(pred.kv[0].max_seq());

        if (appending + 1u > max_seq) {
            return -1;
        }

        device.buffer_upload(tg.positions, &position_value,
                             sizeof(std::uint32_t), 0);

        device.buffer_upload(
            tg.x[0], x, static_cast<std::size_t>(n_embd) * sizeof(float), 0);

        std::uint32_t current = 0;
        bool ok = true;

        for (int l = 0; l < pred.n_layer && ok; ++l) {
            device.arena_reset(gpu::buffer_owner::Speech);

            ok = predictor_block_forward(
                pred, tg, tg.predictor_blocks[static_cast<std::size_t>(l)],
                &current, appending);
        }

        if (ok) {
            tg.predictor_n_kv += 1;
            tg.predictor_state = tg.x[current];

            if (out != nullptr) {
                device.buffer_download(
                    tg.x[current], out,
                    static_cast<std::size_t>(n_embd) * sizeof(float), 0);
            }
        }

        device.arena_reset(gpu::buffer_owner::Speech);
        return ok ? 0 : -1;
    } catch (...) {
        return -1;
    }
}

void gpu_predictor_reset(pipeline &tg) {
    tg.predictor_n_kv = 0;
    tg.predictor_state = 0;
}

int gpu_predictor_head(const predictor &pred, pipeline &tg, int step_index,
                       float *logits) {
    if (logits == nullptr || step_index < 0 || tg.predictor_head == 0 ||
        tg.predictor_code_norm == 0 || tg.predictor_state == 0) {
        return -1;
    }

    try {
        gpu::device &device = *tg.device;
        const std::uint32_t n_embd = static_cast<std::uint32_t>(pred.n_embd);

        const std::uint32_t vocab =
            static_cast<std::uint32_t>(pred.n_code_vocab);

        const gpu::buffer_id normed = alloc(tg, n_embd);
        const gpu::buffer_id out = alloc(tg, vocab);

        const bool ok =

            rms_norm(tg, rms_norm_extent{.x = tg.predictor_state,
                                         .weight = tg.predictor_code_norm,
                                         .out = normed,
                                         .rows = 1u,
                                         .dim = n_embd,
                                         .eps = pred.eps,
                                         .src_off = 0}) &&

            matmul(tg, matmul_extent{
                           .x = normed,
                           .weights = tg.predictor_head,
                           .wt = tg.predictor_head_type,
                           .rows = 1u,
                           .in_dim = n_embd,
                           .out_dim = vocab,
                           .row_offset =
                               static_cast<std::uint32_t>(step_index) * vocab,
                           .out = out});

        if (ok) {
            device.buffer_download(
                out, logits, static_cast<std::size_t>(vocab) * sizeof(float),
                0);
        }

        device.arena_reset(gpu::buffer_owner::Speech);
        return ok ? 0 : -1;
    } catch (...) {
        tg.device->arena_reset(gpu::buffer_owner::Speech);
        return -1;
    }
}
} // namespace manotete::inference::tts
