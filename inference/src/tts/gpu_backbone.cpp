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

/** How many rows one block scans and the KV position its cache already holds,
    so a continued prompt reads the prefix and only appends the new rows. */
struct layer_extent {
    std::uint32_t seq;
    std::uint32_t appending;
};

/** Which KV side of the prompt cache a transfer touches and in which
    direction, so a restore cannot be written as a save with swapped rows. */
struct prefix_window {
    int prefix_rows;
    int side;
    bool restore;
};

/** A slice of the prompt to run in one batch: `seq` rows whose positions
    continue from `offset`. */
struct prompt_span {
    int seq;
    int offset;
};

/** Runs one layer over `rows`; `appending` is the KV position the cache already
    holds, so a continued prompt reads the prefix and only appends new rows. */
bool layer_forward(const backbone &bb, pipeline &tg, const layer &blk,
                   std::uint32_t *current, const layer_extent &extent) {
    const std::uint32_t n_embd = static_cast<std::uint32_t>(bb.n_embd);
    const std::uint32_t n_head = static_cast<std::uint32_t>(bb.n_head);
    const std::uint32_t n_head_kv = static_cast<std::uint32_t>(bb.n_head_kv);
    const std::uint32_t head_dim = static_cast<std::uint32_t>(bb.head_dim);
    const std::uint32_t n_ff = static_cast<std::uint32_t>(bb.n_ff);
    const std::uint32_t hidden = n_head * head_dim;
    const std::uint32_t kv_dim = n_head_kv * head_dim;

    const std::uint32_t max_seq =
        static_cast<std::uint32_t>(bb.kv[0].max_seq());

    const std::uint32_t rows = extent.seq;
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

    if (!rms_norm(tg, rms_norm_extent{.x = tg.x[*current],
                                      .weight = blk.attn_norm,
                                      .out = h,
                                      .rows = rows,
                                      .dim = n_embd,
                                      .eps = bb.eps,
                                      .src_off = 0}) ||

        !matmul(tg, matmul_extent{.x = h,
                                  .weights = blk.attn_q,
                                  .wt = blk.attn_q_type,
                                  .rows = rows,
                                  .in_dim = n_embd,
                                  .out_dim = hidden,
                                  .row_offset = 0,
                                  .out = q}) ||

        !(flat || split_heads(tg, head_repack_extent{.src = q,
                                                     .dst = qh,
                                                     .seq = rows,
                                                     .head_dim = head_dim,
                                                     .heads = n_head})) ||

        !rms_norm(tg, rms_norm_extent{.x = qh,
                                      .weight = blk.attn_q_norm,
                                      .out = qhn,
                                      .rows = rows * n_head,
                                      .dim = head_dim,
                                      .eps = bb.eps,
                                      .src_off = 0}) ||

        !rope(tg, rope_extent{.x = qhn,
                              .rows = rows,
                              .head_dim = head_dim,
                              .heads = n_head,
                              .theta_scale = tg.backbone_rope_scale})) {
        return false;
    }

    if (!matmul(tg, matmul_extent{.x = h,
                                  .weights = blk.attn_k,
                                  .wt = blk.attn_k_type,
                                  .rows = rows,
                                  .in_dim = n_embd,
                                  .out_dim = kv_dim,
                                  .row_offset = 0,
                                  .out = k}) ||

        !(flat || split_heads(tg, head_repack_extent{.src = k,
                                                     .dst = kh,
                                                     .seq = rows,
                                                     .head_dim = head_dim,
                                                     .heads = n_head_kv})) ||

        !rms_norm(tg, rms_norm_extent{.x = kh,
                                      .weight = blk.attn_k_norm,
                                      .out = khn,
                                      .rows = rows * n_head_kv,
                                      .dim = head_dim,
                                      .eps = bb.eps,
                                      .src_off = 0}) ||

        !rope(tg, rope_extent{.x = khn,
                              .rows = rows,
                              .head_dim = head_dim,
                              .heads = n_head_kv,
                              .theta_scale = tg.backbone_rope_scale}) ||

        !matmul(tg, matmul_extent{.x = h,
                                  .weights = blk.attn_v,
                                  .wt = blk.attn_v_type,
                                  .rows = rows,
                                  .in_dim = n_embd,
                                  .out_dim = kv_dim,
                                  .row_offset = 0,
                                  .out = v}) ||

        !(flat || split_heads(tg, head_repack_extent{.src = v,
                                                     .dst = vh,
                                                     .seq = rows,
                                                     .head_dim = head_dim,
                                                     .heads = n_head_kv})) ||

        !kv_append(tg, kv_append_extent{.k = khn,
                                        .v = vh,
                                        .k_cache = blk.k_cache,
                                        .v_cache = blk.v_cache,
                                        .seq = rows,
                                        .head_dim = head_dim,
                                        .kv_heads = n_head_kv,
                                        .n_kv = extent.appending,
                                        .max_seq = max_seq})) {
        return false;
    }

    if (!attention(tg, attention_extent{.q = qhn,
                                        .k_cache = blk.k_cache,
                                        .v_cache = blk.v_cache,
                                        .out = attn,
                                        .seq = rows,
                                        .head_dim = head_dim,
                                        .heads = n_head,
                                        .kv_heads = n_head_kv,
                                        .n_kv = extent.appending + rows,
                                        .max_seq = max_seq}) ||

        !(flat || merge_heads(tg, head_repack_extent{.src = attn,
                                                     .dst = merged,
                                                     .seq = rows,
                                                     .head_dim = head_dim,
                                                     .heads = n_head})) ||

        !matmul(tg, matmul_extent{.x = merged,
                                  .weights = blk.attn_output,
                                  .wt = blk.attn_output_type,
                                  .rows = rows,
                                  .in_dim = hidden,
                                  .out_dim = n_embd,
                                  .row_offset = 0,
                                  .out = proj}) ||

        !add(tg, add_extent{.a = tg.x[*current],
                            .b = proj,
                            .out = tg.x[1u - *current],
                            .count = rows * n_embd})) {
        return false;
    }

    *current = 1u - *current;

    if (!rms_norm(tg, rms_norm_extent{.x = tg.x[*current],
                                      .weight = blk.ffn_norm,
                                      .out = h,
                                      .rows = rows,
                                      .dim = n_embd,
                                      .eps = bb.eps,
                                      .src_off = 0}) ||

        !matmul(tg, matmul_extent{.x = h,
                                  .weights = blk.ffn_gate,
                                  .wt = blk.ffn_gate_type,
                                  .rows = rows,
                                  .in_dim = n_embd,
                                  .out_dim = n_ff,
                                  .row_offset = 0,
                                  .out = gate}) ||

        !matmul(tg, matmul_extent{.x = h,
                                  .weights = blk.ffn_up,
                                  .wt = blk.ffn_up_type,
                                  .rows = rows,
                                  .in_dim = n_embd,
                                  .out_dim = n_ff,
                                  .row_offset = 0,
                                  .out = up}) ||

        !swiglu(tg, swiglu_extent{.gate = gate,
                                  .up = up,
                                  .out = ffn,
                                  .count = rows * n_ff}) ||

        !matmul(tg, matmul_extent{.x = ffn,
                                  .weights = blk.ffn_down,
                                  .wt = blk.ffn_down_type,
                                  .rows = rows,
                                  .in_dim = n_ff,
                                  .out_dim = n_embd,
                                  .row_offset = 0,
                                  .out = proj}) ||

        !add(tg, add_extent{.a = tg.x[*current],
                            .b = proj,
                            .out = tg.x[1u - *current],
                            .count = rows * n_embd})) {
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
                     const prefix_window &window) {
    const std::uint32_t heads = static_cast<std::uint32_t>(bb.n_head_kv);
    const std::uint32_t stride = prefix_stride(bb, window.prefix_rows);

    const std::uint32_t cache_stride =
        static_cast<std::uint32_t>(bb.kv[0].max_seq()) *
        static_cast<std::uint32_t>(bb.head_dim);

    for (int l = 0; l < bb.n_layer; ++l) {
        const layer &blk = tg.backbone_blocks[static_cast<std::size_t>(l)];

        const gpu::buffer_id cache =
            window.side == 0 ? blk.k_cache : blk.v_cache;

        const std::uint32_t off =
            static_cast<std::uint32_t>(l) * heads * stride;

        const bool ok = window.restore

                            ? copy(tg, copy_extent{.src = compact,
                                                   .dst = cache,
                                                   .rows = heads,
                                                   .row_elems = stride,
                                                   .src_off = off,
                                                   .dst_off = 0,
                                                   .src_stride = stride,
                                                   .dst_stride = cache_stride})

                            : copy(tg, copy_extent{.src = cache,
                                                   .dst = compact,
                                                   .rows = heads,
                                                   .row_elems = stride,
                                                   .src_off = 0,
                                                   .dst_off = off,
                                                   .src_stride = cache_stride,
                                                   .dst_stride = stride});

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
int prefix_batch(backbone &bb, pipeline &tg, const float *rows,
                 const prompt_span &span, const forward_outputs &out) {
    std::array<std::int32_t, prompt_batch> positions{};

    for (int i = 0; i < span.seq; ++i) {
        positions[static_cast<std::size_t>(i)] = span.offset + i;
    }

    return gpu_backbone_forward(bb, tg, rows, span.seq, positions.data(), out);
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

                if (!prefix_transfer(tg, bb, compact,

                                     prefix_window{.prefix_rows = prefix_rows,
                                                   .side = 0,
                                                   .restore = true})) {
                    return -1;
                }

                device.buffer_upload(compact, slot->values.data(), bytes, 0);

                if (!prefix_transfer(tg, bb, compact,

                                     prefix_window{.prefix_rows = prefix_rows,
                                                   .side = 1,
                                                   .restore = true})) {
                    return -1;
                }

                device.arena_reset(gpu::buffer_owner::Speech);
                tg.backbone_n_kv = prefix_rows;
                slot->used = ++cache.clock;
            } else {
                if (prefix_batch(bb, tg, rows,
                                 prompt_span{.seq = prefix_rows, .offset = 0},

                                 forward_outputs{.out_state = out_state,
                                                 .logits = nullptr}) != 0) {
                    return -1;
                }

                prefix_slot &fresh = prefix_acquire(cache);
                fresh.rows.clear();

                const gpu::buffer_id compact =
                    alloc(tg, static_cast<std::uint32_t>(elements));

                fresh.keys.resize(elements);
                fresh.values.resize(elements);

                if (!prefix_transfer(tg, bb, compact,

                                     prefix_window{.prefix_rows = prefix_rows,
                                                   .side = 0,
                                                   .restore = false})) {
                    return -1;
                }

                device.buffer_download(compact, fresh.keys.data(), bytes, 0);

                if (!prefix_transfer(tg, bb, compact,

                                     prefix_window{.prefix_rows = prefix_rows,
                                                   .side = 1,
                                                   .restore = false})) {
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
                bb, tg, rows + static_cast<std::size_t>(offset) * n_embd,
                prompt_span{.seq = seq, .offset = offset},

                forward_outputs{.out_state = out_state,
                                .logits = last ? logits : nullptr});

            offset += seq;
        }

        return result;
    } catch (...) {
        return -1;
    }
}

int gpu_backbone_forward(const backbone &bb, pipeline &tg, const float *rows,
                         int seq, const std::int32_t *positions,
                         const forward_outputs &out) {
    if (rows == nullptr || positions == nullptr || out.out_state == nullptr ||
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

            ok = layer_forward(
                bb, tg, tg.backbone_blocks[static_cast<std::size_t>(l)],
                &current,
                layer_extent{.seq = seq_count, .appending = appending});
        }

        if (ok) {
            const gpu::buffer_id last = alloc(tg, n_embd);

            ok = rms_norm(

                tg, rms_norm_extent{.x = tg.x[current],
                                    .weight = tg.output_norm,
                                    .out = last,
                                    .rows = 1,
                                    .dim = n_embd,
                                    .eps = bb.eps,
                                    .src_off = (seq_count - 1u) * n_embd});

            if (ok) {
                device.buffer_download(
                    last, out.out_state,
                    static_cast<std::size_t>(n_embd) * sizeof(float), 0);
            }

            if (ok && out.logits != nullptr) {
                const gpu::buffer_id head = alloc(tg, n_logits);

                ok = matmul(tg, matmul_extent{.x = last,
                                              .weights = tg.output,
                                              .wt = tg.output_type,
                                              .rows = 1,
                                              .in_dim = n_embd,
                                              .out_dim = n_logits,
                                              .row_offset = 0,
                                              .out = head});

                if (ok) {
                    ops::fill(out.logits, ops::fill_request{.value = -INFINITY,
                                                            .count = bb.vocab});

                    device.buffer_download(
                        head, out.logits + bb.logits_base,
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

        if (matmul(tg, matmul_extent{.x = h,
                                     .weights = tg.output,
                                     .wt = tg.output_type,
                                     .rows = 1,
                                     .in_dim = n_embd,
                                     .out_dim = n_logits,
                                     .row_offset = 0,
                                     .out = head})) {
            ops::fill(logits,
                      ops::fill_request{.value = -INFINITY, .count = bb.vocab});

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
