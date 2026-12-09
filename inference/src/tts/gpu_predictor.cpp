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

    if (!rms_norm(tg, tg.x[*current], blk.attn_norm, h, 1, n_embd, pred.eps,
                  0) ||
        !matmul(tg, h, blk.attn_q, blk.attn_q_type, 1, n_embd, hidden, 0, q) ||
        !rms_norm(tg, q, blk.attn_q_norm, qn, n_head, head_dim, pred.eps, 0) ||
        !rope(tg, qn, 1, head_dim, n_head, tg.predictor_rope_scale)) {
        return false;
    }

    if (!matmul(tg, h, blk.attn_k, blk.attn_k_type, 1, n_embd, kv_dim, 0, k) ||
        !rms_norm(tg, k, blk.attn_k_norm, kn, n_head_kv, head_dim, pred.eps,
                  0) ||
        !rope(tg, kn, 1, head_dim, n_head_kv, tg.predictor_rope_scale) ||
        !matmul(tg, h, blk.attn_v, blk.attn_v_type, 1, n_embd, kv_dim, 0, v) ||
        !kv_append(tg, kn, v, blk.k_cache, blk.v_cache, 1, head_dim, n_head_kv,
                   appending, max_seq)) {
        return false;
    }

    if (!attention(tg, qn, blk.k_cache, blk.v_cache, attn, 1, head_dim, n_head,
                   n_head_kv, appending + 1u, max_seq) ||
        !matmul(tg, attn, blk.attn_output, blk.attn_output_type, 1, hidden,
                n_embd, 0, proj) ||
        !add(tg, tg.x[*current], proj, tg.x[1u - *current], n_embd)) {
        return false;
    }

    *current = 1u - *current;

    if (!rms_norm(tg, tg.x[*current], blk.ffn_norm, h, 1, n_embd, pred.eps,
                  0) ||
        !matmul(tg, h, blk.ffn_gate, blk.ffn_gate_type, 1, n_embd, n_ff, 0,
                gate) ||
        !matmul(tg, h, blk.ffn_up, blk.ffn_up_type, 1, n_embd, n_ff, 0, up) ||
        !swiglu(tg, gate, up, ffn, n_ff) ||
        !matmul(tg, ffn, blk.ffn_down, blk.ffn_down_type, 1, n_ff, n_embd, 0,
                proj) ||
        !add(tg, tg.x[*current], proj, tg.x[1u - *current], n_embd)) {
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
            rms_norm(tg, tg.predictor_state, tg.predictor_code_norm, normed, 1u,
                     n_embd, pred.eps, 0) &&
            matmul(tg, normed, tg.predictor_head, tg.predictor_head_type, 1u,
                   n_embd, vocab,
                   static_cast<std::uint32_t>(step_index) * vocab, out);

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
