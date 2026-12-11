#include "manotete/inference/tts/code2wav_net.h"

#include <array>
#include <cmath>
#include <cstring>
#include <memory>

#include "manotete/inference/ops/tensor_state.h"
#include "manotete/inference/tts/state.h"

namespace manotete::inference::tts {
using ops::packed_weight;

namespace {
/** Input and output widths of one linear pass, bundled so a swapped call
    cannot compile. */
struct linear_dims {
    int in_dim;
    int out_dim;
};

int linear_t(const float *x, const packed_weight &w, int frames,
             linear_dims dims, float *out, ops::arena &memory) {
    if (w.type == ops::weight_type::F16) {
        auto *xr = static_cast<float *>(memory.alloc(
            static_cast<std::size_t>(frames) *
            static_cast<std::size_t>(dims.in_dim) * sizeof(float)));

        const std::size_t count = static_cast<std::size_t>(frames) *
                                  static_cast<std::size_t>(dims.in_dim);

        for (std::size_t i = 0; i < count; ++i) {
            xr[i] = ops::fp16_to_fp32(ops::fp32_to_fp16(x[i]));
        }

        x = xr;
    }

    std::memset(out, 0,
                static_cast<std::size_t>(frames) *
                    static_cast<std::size_t>(dims.out_dim) * sizeof(float));

    int rows = gemm_block_floats / dims.out_dim;

    if (rows < 1) {
        rows = 1;
    }

    auto *ws = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(rows) *
                     static_cast<std::size_t>(dims.out_dim) * sizeof(float)));

    for (int i0 = 0; i0 < dims.in_dim; i0 += rows) {
        const int rc = rows < dims.in_dim - i0 ? rows : dims.in_dim - i0;

        if (ops::weight_dequant_rows(
                w.data, w.type, static_cast<std::uint64_t>(dims.out_dim),

                ops::row_window{.row_begin = static_cast<std::uint64_t>(i0),
                                .row_count = static_cast<std::uint64_t>(rc)},

                ws) != 0) {
            return -1;
        }

        for (int j = 0; j < frames; ++j) {
            const float *xt = x + static_cast<std::size_t>(j) *
                                      static_cast<std::size_t>(dims.in_dim);

            float *ot = out + static_cast<std::size_t>(j) *
                                  static_cast<std::size_t>(dims.out_dim);

            for (int r = 0; r < rc; ++r) {
                const float xv = xt[i0 + r];

                const float *wr =
                    ws + static_cast<std::size_t>(r) *
                             static_cast<std::size_t>(dims.out_dim);

                for (int o = 0; o < dims.out_dim; ++o) {
                    ot[o] += xv * wr[o];
                }
            }
        }
    }

    return 0;
}

void gelu(float *x, std::size_t count) {
    for (std::size_t i = 0; i < count; ++i) {
        x[i] = 0.5F * x[i] * (1.0F + std::erf(x[i] * 0.70710678F));
    }
}
} // namespace

void state_alloc(std::unique_ptr<float[]> &slot, std::size_t count) {
    slot = std::make_unique<float[]>(count);
}

float *alloc(ops::arena &memory, std::size_t count) {
    return static_cast<float *>(memory.alloc(count * sizeof(float)));
}

int conv_causal(ops::arena &memory, const packed_weight &w,
                const packed_weight &b, float *state, std::size_t state_frames,
                const float *x, int frames, int in_channels, int out_channels,
                int kernel, int dilation, int groups, float *out) {
    const std::size_t mark = memory.used();

    const std::size_t full_frames =
        state_frames + static_cast<std::size_t>(frames);

    float *full =
        alloc(memory, full_frames * static_cast<std::size_t>(in_channels));

    if (state_frames > 0) {
        std::memcpy(full, state,
                    state_frames * static_cast<std::size_t>(in_channels) *
                        sizeof(float));
    }

    std::memcpy(full + state_frames * in_channels, x,
                static_cast<std::size_t>(frames) *
                    static_cast<std::size_t>(in_channels) * sizeof(float));

    if (ops::conv1d(full, w.data, static_cast<const float *>(b.data), w.type,
                    static_cast<int>(full_frames), in_channels, out_channels,
                    kernel, 1, dilation, 0, groups, out, memory) != 0) {
        return -1;
    }

    if (state_frames > 0) {
        std::memcpy(state,
                    full + (full_frames - state_frames) *
                               static_cast<std::size_t>(in_channels),
                    state_frames * static_cast<std::size_t>(in_channels) *
                        sizeof(float));
    }

    memory.rewind(mark);
    return 0;
}

int conv_transpose(ops::arena &memory, const conv_affine &affine, float *state,
                   int trim, const float *x, int frames,
                   const conv_transpose_shape &shape, float *out) {
    const packed_weight &w = affine.w;
    const packed_weight &b = affine.b;
    const int in_channels = shape.in_channels;
    const int out_channels = shape.out_channels;
    const int kernel = shape.kernel;
    const int stride = shape.stride;

    const std::size_t mark = memory.used();
    const int emit = frames * stride;

    const std::size_t rows =
        static_cast<std::size_t>(emit) + static_cast<std::size_t>(trim);

    const std::size_t oc = static_cast<std::size_t>(out_channels);
    const std::size_t kc = static_cast<std::size_t>(kernel) * oc;
    float *col = alloc(memory, static_cast<std::size_t>(frames) * kc);
    float *y = alloc(memory, rows * oc);
    std::memset(y, 0, rows * oc * sizeof(float));

    if (linear_t(x, w, frames,
                 {.in_dim = in_channels, .out_dim = static_cast<int>(kc)}, col,

                 memory) != 0) {
        return -1;
    }

    for (int i = 0; i < frames; ++i) {
        const float *src = col + static_cast<std::size_t>(i) * kc;

        for (int k = 0; k < kernel; ++k) {
            float *dst = y + static_cast<std::size_t>(i * stride + k) * oc;

            for (int o = 0; o < out_channels; ++o) {
                dst[o] += src[o * kernel + k];
            }
        }
    }

    if (trim > 0) {
        for (int j = 0; j < trim; ++j) {
            ops::add(y + static_cast<std::size_t>(j) * oc,
                     state + static_cast<std::size_t>(j) * oc, out_channels,
                     out + static_cast<std::size_t>(j) * oc);
        }

        std::memcpy(state, y + static_cast<std::size_t>(emit) * oc,
                    static_cast<std::size_t>(trim) * oc * sizeof(float));
    }

    std::memcpy(out + static_cast<std::size_t>(trim) * oc,
                y + static_cast<std::size_t>(trim) * oc,
                static_cast<std::size_t>(emit - trim) * oc * sizeof(float));

    if (b.data != nullptr) {
        const auto *bias = static_cast<const float *>(b.data);

        for (int j = 0; j < emit; ++j) {
            ops::add(out + static_cast<std::size_t>(j) * oc, bias, out_channels,
                     out + static_cast<std::size_t>(j) * oc);
        }
    }

    memory.rewind(mark);
    return 0;
}

void snake(const float *x, const snake_gains &gains, const snake_shape &shape,
           float *out) {
    const float *alpha = gains.alpha;
    const float *beta = gains.beta;
    const int frames = shape.frames;
    const int channel_count = shape.channel_count;

    for (int i = 0; i < frames; ++i) {
        for (int c = 0; c < channel_count; ++c) {
            const float v = x[i * channel_count + c];
            const float s = std::sin(alpha[c] * v);
            out[i * channel_count + c] = v + s * s * beta[c];
        }
    }
}

int convnext(decoder &weights, persistence &state, ops::arena &memory,
             int block, float *x, int frames, int channel_count) {
    const conv_next_block &blk = weights.up[block].convnext;

    float *dw = alloc(memory, static_cast<std::size_t>(frames) *
                                  static_cast<std::size_t>(channel_count));

    float *p1 = alloc(memory, static_cast<std::size_t>(frames) * up_pw);

    float *p2 = alloc(memory, static_cast<std::size_t>(frames) *
                                  static_cast<std::size_t>(channel_count));

    if (conv_causal(memory, blk.dwconv_w, blk.dwconv_b,
                    state.up_dwconv[block].get(), 6, x, frames, channel_count,
                    channel_count, 7, 1, channel_count, dw) != 0) {
        return -1;
    }

    ops::layer_norm(
        ops::layer_norm_inputs{
            .x = dw,
            .weight = static_cast<const float *>(blk.norm_w.data),
            .bias = static_cast<const float *>(blk.norm_b.data)},

        ops::norm_shape{
            .rows = frames, .dim = channel_count, .eps = convnext_eps},

        dw);

    if (ops::linear(dw, blk.pw1_w.data, blk.pw1_w.type, frames, channel_count,
                    up_pw, p1, memory) != 0) {
        return -1;
    }

    if (blk.pw1_b.data != nullptr) {
        for (int i = 0; i < frames; ++i) {
            ops::add(p1 + static_cast<std::size_t>(i) * up_pw,
                     static_cast<const float *>(blk.pw1_b.data), up_pw,
                     p1 + static_cast<std::size_t>(i) * up_pw);
        }
    }

    gelu(p1, static_cast<std::size_t>(frames) * up_pw);

    if (ops::linear(p1, blk.pw2_w.data, blk.pw2_w.type, frames, up_pw,
                    channel_count, p2, memory) != 0) {
        return -1;
    }

    if (blk.pw2_b.data != nullptr) {
        for (int i = 0; i < frames; ++i) {
            ops::add(p2 + static_cast<std::size_t>(i) *
                              static_cast<std::size_t>(channel_count),
                     static_cast<const float *>(blk.pw2_b.data), channel_count,
                     p2 + static_cast<std::size_t>(i) *
                              static_cast<std::size_t>(channel_count));
        }
    }

    for (int i = 0; i < frames; ++i) {
        ops::mul(p2 + static_cast<std::size_t>(i) *
                          static_cast<std::size_t>(channel_count),
                 static_cast<const float *>(blk.gamma.data), channel_count,
                 p2 + static_cast<std::size_t>(i) *
                          static_cast<std::size_t>(channel_count));
    }

    ops::add(x, p2,
             static_cast<int>(static_cast<std::size_t>(frames) *
                              static_cast<std::size_t>(channel_count)),
             x);

    return 0;
}

int transformer_layer_forward(decoder &weights, persistence &state,
                              ops::arena &memory, int layer, float *cur,
                              transformer_window window) {
    const int frames = window.frames;
    const float base = window.base;

    const transformer_layer &blk = weights.transformer_layers[layer];
    const std::size_t mark = memory.used();
    const int n_embd = weights.transformer_n_embd;
    const int n_head = weights.transformer_n_head;
    const int head_dim = weights.transformer_head_dim;
    const int kv_ch = weights.transformer_n_head_kv * head_dim;
    const int prefix = weights.transformer_swa - 1;
    const int total_kv = prefix + frames;
    const float scale = 1.0F / std::sqrt(static_cast<float>(head_dim));
    std::array<std::int32_t, window_frames> positions{};

    for (int i = 0; i < frames; ++i) {
        positions[i] = static_cast<std::int32_t>(base + static_cast<float>(i));
    }

    float *h = alloc(memory, static_cast<std::size_t>(frames) *
                                 static_cast<std::size_t>(n_embd));

    float *q = alloc(memory, static_cast<std::size_t>(frames) *
                                 static_cast<std::size_t>(n_head) *
                                 static_cast<std::size_t>(head_dim));

    float *k = alloc(memory, static_cast<std::size_t>(frames) *
                                 static_cast<std::size_t>(kv_ch));

    float *v = alloc(memory, static_cast<std::size_t>(frames) *
                                 static_cast<std::size_t>(kv_ch));

    float *qh =
        alloc(memory, static_cast<std::size_t>(n_head) * frames * head_dim);

    float *kh =
        alloc(memory, static_cast<std::size_t>(n_head) * frames * head_dim);

    float *vh =
        alloc(memory, static_cast<std::size_t>(n_head) * frames * head_dim);

    float *full =
        alloc(memory, static_cast<std::size_t>(n_head) * total_kv * head_dim);

    float *v_full =
        alloc(memory, static_cast<std::size_t>(n_head) * total_kv * head_dim);

    float *attn =
        alloc(memory, static_cast<std::size_t>(n_head) * frames * head_dim);

    float *merged = alloc(memory, static_cast<std::size_t>(frames) *
                                      static_cast<std::size_t>(n_head) *
                                      static_cast<std::size_t>(head_dim));

    float *proj = alloc(memory, static_cast<std::size_t>(frames) *
                                    static_cast<std::size_t>(n_embd));

    float *gate =
        alloc(memory, static_cast<std::size_t>(frames) *
                          static_cast<std::size_t>(weights.transformer_ffn));

    float *up =
        alloc(memory, static_cast<std::size_t>(frames) *
                          static_cast<std::size_t>(weights.transformer_ffn));

    float *down = alloc(memory, static_cast<std::size_t>(frames) *
                                    static_cast<std::size_t>(n_embd));

    float *scores = alloc(memory, static_cast<std::size_t>(total_kv));

    ops::rms_norm(
        ops::rms_norm_inputs{
            .x = cur, .weight = static_cast<const float *>(blk.ln1_w.data)},

        ops::norm_shape{
            .rows = frames, .dim = n_embd, .eps = weights.transformer_eps},

        h);

    if (ops::linear(h, blk.attn_q_w.data, blk.attn_q_w.type, frames, n_embd,
                    n_head * head_dim, q, memory) != 0 ||
        ops::linear(h, blk.attn_k_w.data, blk.attn_k_w.type, frames, n_embd,
                    kv_ch, k, memory) != 0 ||
        ops::linear(h, blk.attn_v_w.data, blk.attn_v_w.type, frames, n_embd,
                    kv_ch, v, memory) != 0) {
        return -1;
    }

    ops::split_heads(
        q,
        ops::head_layout{.seq = frames, .n_head = n_head, .head_dim = head_dim},

        qh);

    ops::split_heads(k,

                     ops::head_layout{.seq = frames,
                                      .n_head = weights.transformer_n_head_kv,
                                      .head_dim = head_dim},

                     kh);

    ops::split_heads(v,

                     ops::head_layout{.seq = frames,
                                      .n_head = weights.transformer_n_head_kv,
                                      .head_dim = head_dim},

                     vh);

    if (ops::rope_1d(qh, positions.data(), n_head, frames, head_dim,
                     weights.transformer_rope_base, memory) != 0 ||
        ops::rope_1d(kh, positions.data(), weights.transformer_n_head_kv,
                     frames, head_dim, weights.transformer_rope_base,
                     memory) != 0) {
        return -1;
    }

    for (int head = 0; head < weights.transformer_n_head_kv; ++head) {
        std::memcpy(full + static_cast<std::size_t>(head) * total_kv * head_dim,
                    state.transformer_k[layer].get() +
                        static_cast<std::size_t>(head) * prefix * head_dim,
                    static_cast<std::size_t>(prefix) * head_dim *
                        sizeof(float));

        std::memcpy(
            full +
                (static_cast<std::size_t>(head) * total_kv + prefix) * head_dim,
            kh + static_cast<std::size_t>(head) * frames * head_dim,
            static_cast<std::size_t>(frames) * head_dim * sizeof(float));

        std::memcpy(
            v_full + static_cast<std::size_t>(head) * total_kv * head_dim,
            state.transformer_v[layer].get() +
                static_cast<std::size_t>(head) * prefix * head_dim,
            static_cast<std::size_t>(prefix) * head_dim * sizeof(float));

        std::memcpy(
            v_full +
                (static_cast<std::size_t>(head) * total_kv + prefix) * head_dim,
            vh + static_cast<std::size_t>(head) * frames * head_dim,
            static_cast<std::size_t>(frames) * head_dim * sizeof(float));
    }

    /* The first window has no history yet, so early queries skip the empty part
       of the prefix instead of attending padding. */
    const int warm =
        static_cast<int>(static_cast<float>(prefix) - 0.5F - base) + 1;

    for (int head = 0; head < n_head; ++head) {
        const float *q_head =
            qh + static_cast<std::size_t>(head) * frames * head_dim;

        const float *k_head =
            full + static_cast<std::size_t>(head) * total_kv * head_dim;

        const float *v_head =
            v_full + static_cast<std::size_t>(head) * total_kv * head_dim;

        float *out_head =
            attn + static_cast<std::size_t>(head) * frames * head_dim;

        for (int i = 0; i < frames; ++i) {
            int lo = i > warm ? i : warm;

            if (lo < 0) {
                lo = 0;
            }

            int hi = i + prefix;

            if (hi > total_kv - 1) {
                hi = total_kv - 1;
            }

            const float *q_row =
                q_head + static_cast<std::size_t>(i) * head_dim;

            float max_score = -INFINITY;

            for (int j = lo; j <= hi; ++j) {
                const float *row =
                    k_head + static_cast<std::size_t>(j) * head_dim;

                float score = 0.0F;

                for (int d = 0; d < head_dim; ++d) {
                    score += q_row[d] * row[d];
                }

                score *= scale;
                scores[j] = score;

                if (score > max_score) {
                    max_score = score;
                }
            }

            float sum = 0.0F;

            for (int j = lo; j <= hi; ++j) {
                scores[j] = std::exp(scores[j] - max_score);
                sum += scores[j];
            }

            const float inv = 1.0F / sum;
            float *out_row = out_head + static_cast<std::size_t>(i) * head_dim;

            std::memset(out_row, 0,
                        static_cast<std::size_t>(head_dim) * sizeof(float));

            for (int j = lo; j <= hi; ++j) {
                const float weight = scores[j] * inv;

                const float *v_row =
                    v_head + static_cast<std::size_t>(j) * head_dim;

                for (int d = 0; d < head_dim; ++d) {
                    out_row[d] += weight * v_row[d];
                }
            }
        }
    }

    for (int head = 0; head < weights.transformer_n_head_kv; ++head) {
        std::memcpy(
            state.transformer_k[layer].get() +
                static_cast<std::size_t>(head) * prefix * head_dim,
            full +
                (static_cast<std::size_t>(head) * total_kv + frames) * head_dim,
            static_cast<std::size_t>(prefix) * head_dim * sizeof(float));

        std::memcpy(
            state.transformer_v[layer].get() +
                static_cast<std::size_t>(head) * prefix * head_dim,
            v_full +
                (static_cast<std::size_t>(head) * total_kv + frames) * head_dim,
            static_cast<std::size_t>(prefix) * head_dim * sizeof(float));
    }

    ops::merge_heads(
        attn,
        ops::head_layout{.seq = frames, .n_head = n_head, .head_dim = head_dim},

        merged);

    if (ops::linear(merged, blk.attn_out_w.data, blk.attn_out_w.type, frames,
                    n_head * head_dim, n_embd, proj, memory) != 0) {
        return -1;
    }

    for (int i = 0; i < frames; ++i) {
        ops::mul(proj + static_cast<std::size_t>(i) *
                            static_cast<std::size_t>(n_embd),
                 static_cast<const float *>(blk.ls1_w.data), n_embd,
                 proj + static_cast<std::size_t>(i) *
                            static_cast<std::size_t>(n_embd));
    }

    ops::add(cur, proj,
             static_cast<int>(static_cast<std::size_t>(frames) *
                              static_cast<std::size_t>(n_embd)),
             cur);

    ops::rms_norm(
        ops::rms_norm_inputs{
            .x = cur, .weight = static_cast<const float *>(blk.ln2_w.data)},

        ops::norm_shape{
            .rows = frames, .dim = n_embd, .eps = weights.transformer_eps},

        h);

    if (ops::linear(h, blk.ffn_gate_w.data, blk.ffn_gate_w.type, frames, n_embd,
                    weights.transformer_ffn, gate, memory) != 0 ||
        ops::linear(h, blk.ffn_up_w.data, blk.ffn_up_w.type, frames, n_embd,
                    weights.transformer_ffn, up, memory) != 0) {
        return -1;
    }

    ops::swiglu(ops::swiglu_inputs{.gate = gate, .up = up},
                frames * weights.transformer_ffn, gate);

    if (ops::linear(gate, blk.ffn_down_w.data, blk.ffn_down_w.type, frames,
                    weights.transformer_ffn, n_embd, down, memory) != 0) {
        return -1;
    }

    for (int i = 0; i < frames; ++i) {
        ops::mul(down + static_cast<std::size_t>(i) *
                            static_cast<std::size_t>(n_embd),
                 static_cast<const float *>(blk.ls2_w.data), n_embd,
                 down + static_cast<std::size_t>(i) *
                            static_cast<std::size_t>(n_embd));
    }

    ops::add(cur, down,
             static_cast<int>(static_cast<std::size_t>(frames) *
                              static_cast<std::size_t>(n_embd)),
             cur);

    memory.rewind(mark);
    return 0;
}
} // namespace manotete::inference::tts
