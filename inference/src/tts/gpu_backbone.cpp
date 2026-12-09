#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>

#include "manotete/inference/tts/gpu_pipeline.h"
#include "manotete/inference/tts/state.h"
#include "manotete/inference/tts/weights.h"

namespace manotete::inference::tts {
namespace {

gpu::buffer_id alloc(pipeline &tg, std::uint32_t elements) {
    return tg.device->arena_alloc(static_cast<std::size_t>(elements) *
                                      sizeof(float),
                                  gpu::buffer_owner::Speech);
}

/** Runs one layer over `rows`; `appending` is the KV position the cache already
    holds, so a continued prompt reads the prefix and only appends new rows. */
bool layer_forward(const backbone &bb, pipeline &tg, const layer &blk,
                   std::uint32_t *current, std::uint32_t seq,
                   std::uint32_t appending) {
    const std::uint32_t n_embd = static_cast<std::uint32_t>(bb.n_embd);
    const std::uint32_t n_head = static_cast<std::uint32_t>(bb.n_head);
    const std::uint32_t n_head_kv = static_cast<std::uint32_t>(bb.n_head_kv);
    const std::uint32_t head_dim = static_cast<std::uint32_t>(bb.head_dim);
    const std::uint32_t n_ff = static_cast<std::uint32_t>(bb.n_ff);
    const std::uint32_t hidden = n_head * head_dim;
    const std::uint32_t kv_dim = n_head_kv * head_dim;

    const std::uint32_t max_seq =
        static_cast<std::uint32_t>(bb.kv[0].max_seq());

    const std::uint32_t rows = seq;
    const bool flat = rows == 1u;

    const gpu::buffer_id h = alloc(tg, rows * n_embd);
    const gpu::buffer_id q = alloc(tg, rows * hidden);
    const gpu::buffer_id qh = flat ? q : alloc(tg, rows * hidden);
    const gpu::buffer_id qhn = alloc(tg, rows * hidden);
    const gpu::buffer_id k = alloc(tg, rows * kv_dim);
    const gpu::buffer_id kh = flat ? k : alloc(tg, rows * kv_dim);
    const gpu::buffer_id khn = alloc(tg, rows * kv_dim);
    const gpu::buffer_id v = alloc(tg, rows * kv_dim);
    const gpu::buffer_id vh = flat ? v : alloc(tg, rows * kv_dim);
    const gpu::buffer_id attn = alloc(tg, rows * hidden);
    const gpu::buffer_id merged = flat ? attn : alloc(tg, rows * hidden);
    const gpu::buffer_id proj = alloc(tg, rows * n_embd);
    const gpu::buffer_id gate = alloc(tg, rows * n_ff);
    const gpu::buffer_id up = alloc(tg, rows * n_ff);
    const gpu::buffer_id ffn = alloc(tg, rows * n_ff);

    if (!rms_norm(tg, tg.x[*current], blk.attn_norm, h, rows, n_embd, bb.eps,
                  0) ||
        !matmul(tg, h, blk.attn_q, blk.attn_q_type, rows, n_embd, hidden, 0,
                q) ||
        !(flat || split_heads(tg, q, qh, rows, head_dim, n_head)) ||
        !rms_norm(tg, qh, blk.attn_q_norm, qhn, rows * n_head, head_dim, bb.eps,
                  0) ||
        !rope(tg, qhn, rows, head_dim, n_head, tg.backbone_rope_scale)) {
        return false;
    }

    if (!matmul(tg, h, blk.attn_k, blk.attn_k_type, rows, n_embd, kv_dim, 0,
                k) ||
        !(flat || split_heads(tg, k, kh, rows, head_dim, n_head_kv)) ||
        !rms_norm(tg, kh, blk.attn_k_norm, khn, rows * n_head_kv, head_dim,
                  bb.eps, 0) ||
        !rope(tg, khn, rows, head_dim, n_head_kv, tg.backbone_rope_scale) ||
        !matmul(tg, h, blk.attn_v, blk.attn_v_type, rows, n_embd, kv_dim, 0,
                v) ||
        !(flat || split_heads(tg, v, vh, rows, head_dim, n_head_kv)) ||
        !kv_append(tg, khn, vh, blk.k_cache, blk.v_cache, rows, head_dim,
                   n_head_kv, appending, max_seq)) {
        return false;
    }

    if (!attention(tg, qhn, blk.k_cache, blk.v_cache, attn, rows, head_dim,
                   n_head, n_head_kv, appending + rows, max_seq) ||
        !(flat || merge_heads(tg, attn, merged, rows, head_dim, n_head)) ||
        !matmul(tg, merged, blk.attn_output, blk.attn_output_type, rows, hidden,
                n_embd, 0, proj) ||
        !add(tg, tg.x[*current], proj, tg.x[1u - *current], rows * n_embd)) {
        return false;
    }

    *current = 1u - *current;

    if (!rms_norm(tg, tg.x[*current], blk.ffn_norm, h, rows, n_embd, bb.eps,
                  0) ||
        !matmul(tg, h, blk.ffn_gate, blk.ffn_gate_type, rows, n_embd, n_ff, 0,
                gate) ||
        !matmul(tg, h, blk.ffn_up, blk.ffn_up_type, rows, n_embd, n_ff, 0,
                up) ||
        !swiglu(tg, gate, up, ffn, rows * n_ff) ||
        !matmul(tg, ffn, blk.ffn_down, blk.ffn_down_type, rows, n_ff, n_embd, 0,
                proj) ||
        !add(tg, tg.x[*current], proj, tg.x[1u - *current], rows * n_embd)) {
        return false;
    }

    *current = 1u - *current;
    return true;
}

std::uint32_t prefix_stride(const backbone &bb, int prefix_rows) {
    return static_cast<std::uint32_t>(prefix_rows) *
           static_cast<std::uint32_t>(bb.head_dim);
}

std::size_t prefix_elements(const backbone &bb, int prefix_rows) {
    return static_cast<std::size_t>(bb.n_layer) *
           static_cast<std::size_t>(bb.n_head_kv) *
           prefix_stride(bb, prefix_rows);
}

/** Moves the whole cached prefix through one compact buffer, so a reuse costs
    two transfers per side instead of one per layer. */
bool prefix_transfer(pipeline &tg, const backbone &bb, gpu::buffer_id compact,
                     int prefix_rows, int side, bool restore) {
    const std::uint32_t heads = static_cast<std::uint32_t>(bb.n_head_kv);
    const std::uint32_t stride = prefix_stride(bb, prefix_rows);

    const std::uint32_t cache_stride =
        static_cast<std::uint32_t>(bb.kv[0].max_seq()) *
        static_cast<std::uint32_t>(bb.head_dim);

    for (int l = 0; l < bb.n_layer; ++l) {
        const layer &blk = tg.backbone_blocks[static_cast<std::size_t>(l)];

        const gpu::buffer_id cache = side == 0 ? blk.k_cache : blk.v_cache;

        const std::uint32_t off =
            static_cast<std::uint32_t>(l) * heads * stride;

        const bool ok = restore ? copy(tg, compact, cache, heads, stride, off,
                                       0, stride, cache_stride)
                                : copy(tg, cache, compact, heads, stride, 0,
                                       off, cache_stride, stride);

        if (!ok) {
            return false;
        }
    }

    return true;
}

prefix_slot *prefix_find(prompt_cache &cache, const float *rows,
                         std::size_t count) {
    for (prefix_slot &slot : cache.slots) {
        if (slot.rows.size() == count &&
            std::equal(slot.rows.begin(), slot.rows.end(), rows)) {
            return &slot;
        }
    }

    return nullptr;
}

/** Reuses the least recently used slot once the cache is full. */
prefix_slot &prefix_acquire(prompt_cache &cache) {
    if (cache.slots.size() < prompt_cache_slots) {
        cache.slots.emplace_back();
        return cache.slots.back();
    }

    return *std::min_element(cache.slots.begin(), cache.slots.end(),
                             [](const prefix_slot &a, const prefix_slot &b) {
                                 return a.used < b.used;
                             });
}

/** Runs `seq` prompt rows whose positions continue from `offset`. */
int prefix_batch(backbone &bb, pipeline &tg, const float *rows, int seq,
                 int offset, float *out_state, float *logits) {
    std::array<std::int32_t, prompt_batch> positions{};

    for (int i = 0; i < seq; ++i) {
        positions[static_cast<std::size_t>(i)] = offset + i;
    }

    return gpu_backbone_forward(bb, tg, rows, seq, positions.data(), out_state,
                                logits);
}

} // namespace

int gpu_backbone_prefill(backbone &bb, pipeline &tg, prompt_cache &cache,
                         const float *rows, int row_count, int prefix_rows,
                         float *out_state, float *logits) {
    if (rows == nullptr || out_state == nullptr || row_count <= 0 ||
        prefix_rows < 0 || prefix_rows >= row_count) {
        return -1;
    }

    try {
        gpu::device &device = *tg.device;

        const std::size_t n_embd = static_cast<std::size_t>(bb.n_embd);

        const std::size_t head_count =
            static_cast<std::size_t>(prefix_rows) * n_embd;

        const std::size_t elements = prefix_elements(bb, prefix_rows);
        const std::size_t bytes = elements * sizeof(float);

        prefix_slot *slot =
            prefix_rows > 0 ? prefix_find(cache, rows, head_count) : nullptr;

        int offset = 0;

        if (prefix_rows > 0) {
            if (slot != nullptr) {
                const gpu::buffer_id compact =
                    alloc(tg, static_cast<std::uint32_t>(elements));

                device.buffer_upload(compact, slot->keys.data(), bytes, 0);

                if (!prefix_transfer(tg, bb, compact, prefix_rows, 0, true)) {
                    return -1;
                }

                device.buffer_upload(compact, slot->values.data(), bytes, 0);

                if (!prefix_transfer(tg, bb, compact, prefix_rows, 1, true)) {
                    return -1;
                }

                device.arena_reset(gpu::buffer_owner::Speech);
                tg.backbone_n_kv = prefix_rows;
                slot->used = ++cache.clock;
            } else {
                if (prefix_batch(bb, tg, rows, prefix_rows, 0, out_state,
                                 nullptr) != 0) {
                    return -1;
                }

                prefix_slot &fresh = prefix_acquire(cache);
                fresh.rows.clear();

                const gpu::buffer_id compact =
                    alloc(tg, static_cast<std::uint32_t>(elements));

                fresh.keys.resize(elements);
                fresh.values.resize(elements);

                if (!prefix_transfer(tg, bb, compact, prefix_rows, 0, false)) {
                    return -1;
                }

                device.buffer_download(compact, fresh.keys.data(), bytes, 0);

                if (!prefix_transfer(tg, bb, compact, prefix_rows, 1, false)) {
                    return -1;
                }

                device.buffer_download(compact, fresh.values.data(), bytes, 0);

                device.arena_reset(gpu::buffer_owner::Speech);
                fresh.rows.assign(rows, rows + head_count);
                fresh.used = ++cache.clock;
            }

            offset = prefix_rows;
        }

        int result = 0;

        while (offset < row_count && result == 0) {
            const int seq = std::min(prompt_batch, row_count - offset);

            const bool last = offset + seq == row_count;

            result = prefix_batch(
                bb, tg, rows + static_cast<std::size_t>(offset) * n_embd, seq,
                offset, out_state, last ? logits : nullptr);

            offset += seq;
        }

        return result;
    } catch (...) {
        return -1;
    }
}

int gpu_backbone_forward(const backbone &bb, pipeline &tg, const float *rows,
                         int seq, const std::int32_t *positions,
                         float *out_state, float *logits) {
    if (rows == nullptr || positions == nullptr || out_state == nullptr ||
        seq <= 0 || seq > prompt_batch) {
        return -1;
    }

    try {
        gpu::device &device = *tg.device;
        const std::uint32_t n_embd = static_cast<std::uint32_t>(bb.n_embd);
        const std::uint32_t seq_count = static_cast<std::uint32_t>(seq);

        const std::uint32_t n_logits =
            static_cast<std::uint32_t>(bb.vocab - bb.logits_base);

        const std::uint32_t appending =
            static_cast<std::uint32_t>(tg.backbone_n_kv);

        device.buffer_upload(
            tg.positions, positions,
            static_cast<std::size_t>(seq_count) * sizeof(std::int32_t), 0);

        device.buffer_upload(tg.x[0], rows,
                             static_cast<std::size_t>(seq_count) *
                                 static_cast<std::size_t>(n_embd) *
                                 sizeof(float),
                             0);

        std::uint32_t current = 0;
        bool ok = true;

        for (int l = 0; l < bb.n_layer && ok; ++l) {
            device.arena_reset(gpu::buffer_owner::Speech);

            ok = layer_forward(bb, tg,
                               tg.backbone_blocks[static_cast<std::size_t>(l)],
                               &current, seq_count, appending);
        }

        if (ok) {
            const gpu::buffer_id last = alloc(tg, n_embd);

            ok = rms_norm(tg, tg.x[current], tg.output_norm, last, 1, n_embd,
                          bb.eps, (seq_count - 1u) * n_embd);

            if (ok) {
                device.buffer_download(
                    last, out_state,
                    static_cast<std::size_t>(n_embd) * sizeof(float), 0);
            }

            if (ok && logits != nullptr) {
                const gpu::buffer_id head = alloc(tg, n_logits);

                ok = matmul(tg, last, tg.output, tg.output_type, 1, n_embd,
                            n_logits, 0, head);

                if (ok) {
                    ops::fill(logits, -INFINITY, bb.vocab);

                    device.buffer_download(
                        head, logits + bb.logits_base,
                        static_cast<std::size_t>(n_logits) * sizeof(float), 0);
                }
            }
        }

        if (ok) {
            tg.backbone_n_kv += seq;
        }

        device.arena_reset(gpu::buffer_owner::Speech);
        return ok ? 0 : -1;
    } catch (...) {
        return -1;
    }
}

int gpu_backbone_logits(const backbone &bb, pipeline &tg, const float *h_state,
                        float *logits) {
    if (h_state == nullptr || logits == nullptr) {
        return -1;
    }

    try {
        gpu::device &device = *tg.device;
        const std::uint32_t n_embd = static_cast<std::uint32_t>(bb.n_embd);

        const std::uint32_t n_logits =
            static_cast<std::uint32_t>(bb.vocab - bb.logits_base);

        device.arena_reset(gpu::buffer_owner::Speech);
        const gpu::buffer_id h = alloc(tg, n_embd);
        const gpu::buffer_id head = alloc(tg, n_logits);

        device.buffer_upload(
            h, h_state, static_cast<std::size_t>(n_embd) * sizeof(float), 0);

        int result = -1;

        if (matmul(tg, h, tg.output, tg.output_type, 1, n_embd, n_logits, 0,
                   head)) {
            ops::fill(logits, -INFINITY, bb.vocab);

            device.buffer_download(
                head, logits + bb.logits_base,
                static_cast<std::size_t>(n_logits) * sizeof(float), 0);

            result = 0;
        }

        device.arena_reset(gpu::buffer_owner::Speech);
        return result;
    } catch (...) {
        return -1;
    }
}

void gpu_backbone_reset(pipeline &tg) { tg.backbone_n_kv = 0; }

} // namespace manotete::inference::tts
