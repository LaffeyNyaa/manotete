#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "manotete/inference/tts/gpu_code2wav.h"
#include "manotete/inference/tts/gpu_pipeline.h"
#include "manotete/inference/tts/state.h"

namespace manotete::inference::tts {
namespace {

gpu::buffer_id alloc(pipeline &tg, std::uint32_t elements) {
    return tg.device->arena_alloc(static_cast<std::size_t>(elements) *
                                      sizeof(float),
                                  gpu::buffer_owner::Speech);
}

std::uint32_t groups(std::uint32_t count) { return (count + 63u) / 64u; }

std::uint32_t conv_channel_groups(std::uint32_t count) {
    return (count + 7u) / 8u;
}

std::uint32_t conv1_frame_groups(std::uint32_t frames) {
    return (frames + 63u) / 64u;
}

/* The conv1d shader's workgroup is one 64 frame by 16 channel tile, so both
   group helpers have to match it and must change together. */
std::uint32_t conv1_channel_groups(std::uint32_t count) {
    return (count + 15u) / 16u;
}

/** Converts a failed device helper into the thrown exception path. */
void require(bool ok) {
    if (!ok) {
        throw std::runtime_error("waveform decoder device step failed");
    }
}

void add(pipeline &tg, gpu::buffer_id a, std::uint32_t a_off, gpu::buffer_id b,
         std::uint32_t b_off, gpu::buffer_id out, std::uint32_t out_off,
         std::uint32_t count) {
    gpu::param_block params{};
    params.rows = count;
    params.aux0 = a_off;
    params.aux1 = b_off;
    params.aux2 = out_off;
    const gpu::binding bindings[3] = {{1, a}, {2, b}, {5, out}};
    tg.device->dispatch("add", groups(count), 1u, 1u, params, bindings);
}

void bias(pipeline &tg, gpu::buffer_id x, std::uint32_t x_off,
          gpu::buffer_id bias, std::uint32_t bias_off, gpu::buffer_id out,
          std::uint32_t out_off, std::uint32_t rows, std::uint32_t dim) {
    gpu::param_block params{};
    params.rows = rows;
    params.dim = dim;
    params.aux0 = x_off;
    params.aux1 = bias_off;
    params.aux2 = out_off;
    const gpu::binding bindings[3] = {{1, x}, {2, bias}, {5, out}};

    tg.device->dispatch("bias_add", groups(rows * dim), 1u, 1u, params,
                        bindings);
}

void scale(pipeline &tg, gpu::buffer_id x, gpu::buffer_id weight,
           gpu::buffer_id out, std::uint32_t rows, std::uint32_t dim) {
    gpu::param_block params{};
    params.rows = rows;
    params.dim = dim;
    const gpu::binding bindings[3] = {{1, x}, {2, weight}, {5, out}};

    tg.device->dispatch("mul_broadcast", groups(rows * dim), 1u, 1u, params,
                        bindings);
}

void snake(pipeline &tg, gpu::buffer_id x, gpu::buffer_id alpha,
           gpu::buffer_id beta, gpu::buffer_id out, std::uint32_t rows,
           std::uint32_t dim) {
    gpu::param_block params{};
    params.rows = rows;
    params.dim = dim;
    const gpu::binding bindings[4] = {{1, x}, {2, alpha}, {3, beta}, {5, out}};
    tg.device->dispatch("snake", groups(rows * dim), 1u, 1u, params, bindings);
}

void gelu(pipeline &tg, gpu::buffer_id x, std::uint32_t count) {
    gpu::param_block params{};
    params.rows = count;
    const gpu::binding bindings[1] = {{1, x}};
    tg.device->dispatch("gelu", groups(count), 1u, 1u, params, bindings);
}

void clamp(pipeline &tg, gpu::buffer_id x, std::uint32_t count, float lo,
           float hi) {
    gpu::param_block params{};
    params.rows = count;
    params.f0 = lo;
    params.f1 = hi;
    const gpu::binding bindings[1] = {{1, x}};
    tg.device->dispatch("clamp", groups(count), 1u, 1u, params, bindings);
}

void layer_norm(pipeline &tg, gpu::buffer_id x, gpu::buffer_id weight,
                gpu::buffer_id bias, std::uint32_t rows, std::uint32_t dim,
                float eps) {
    gpu::param_block params{};
    params.rows = rows;
    params.dim = dim;
    params.eps = eps;
    params.flags = 3u;
    const gpu::binding bindings[3] = {{1, x}, {2, weight}, {3, bias}};
    tg.device->dispatch("layer_norm", rows, 1u, 1u, params, bindings);
}

void conv_causal(pipeline &tg, const affine &af, gpu::buffer_id state,
                 std::uint32_t state_frames, gpu::buffer_id src,
                 std::uint32_t frames, std::uint32_t in_channels,
                 std::uint32_t out_channels, std::uint32_t kernel,
                 std::uint32_t dilation, std::uint32_t group_count,
                 gpu::buffer_id out) {
    gpu::device &device = *tg.device;
    const std::uint32_t full_frames = state_frames + frames;
    gpu::buffer_id full = src;

    if (state_frames > 0) {
        full = alloc(tg, full_frames * in_channels);

        require(copy(tg, state, full, state_frames, in_channels, 0, 0,
                     in_channels, in_channels));

        require(copy(tg, src, full, frames, in_channels, 0,
                     state_frames * in_channels, in_channels, in_channels));
    }

    gpu::param_block params{};
    params.rows = frames;
    params.dim = in_channels;
    params.out = out_channels;
    params.aux0 = kernel;
    params.aux1 = 1u;
    params.aux2 = dilation;
    params.aux3 = 0u;
    params.aux4 = full_frames;
    params.aux5 = group_count;
    params.flags = static_cast<std::uint32_t>(af.type) | 4u;

    const gpu::binding bindings[4] = {
        {1, full}, {2, af.weight}, {3, af.bias}, {5, out}};

    device.dispatch("conv1d", conv1_frame_groups(frames),
                    conv1_channel_groups(out_channels), 1u, params, bindings);

    if (state_frames > 0) {
        require(copy(tg, full, state, state_frames, in_channels,
                     frames * in_channels, 0, in_channels, in_channels));
    }
}

void conv_transpose(pipeline &tg, const affine &af, gpu::buffer_id src,
                    std::uint32_t frames, std::uint32_t in_channels,
                    std::uint32_t out_channels, std::uint32_t kernel,
                    std::uint32_t stride, gpu::buffer_id tail,
                    gpu::buffer_id stage, gpu::buffer_id out) {
    gpu::device &device = *tg.device;
    const std::uint32_t emit = frames * stride;
    const std::uint32_t trim = tail != 0 ? stride : 0u;
    const std::uint32_t rows = emit + trim;
    const gpu::buffer_id raw = alloc(tg, rows * out_channels);
    gpu::param_block params{};
    params.rows = rows;
    params.dim = in_channels;
    params.out = out_channels;
    params.aux0 = kernel;
    params.aux1 = stride;
    params.aux2 = frames;

    const bool tiled = stride <= kernel && kernel <= 2u * stride;
    params.flags = static_cast<std::uint32_t>(af.type) | (tiled ? 8u : 0u);

    const gpu::binding bindings[3] = {{1, src}, {2, af.weight}, {5, raw}};

    if (tiled) {
        device.dispatch("conv_transpose_1d", conv_channel_groups(out_channels),
                        (frames + 32u) / 32u, stride, params, bindings);
    } else {
        device.dispatch("conv_transpose_1d", (out_channels + 31u) / 32u,
                        (rows + 7u) / 8u, 1u, params, bindings);
    }

    if (trim == 0) {
        bias(tg, raw, 0, af.bias, 0, out, 0, emit, out_channels);
        return;
    }

    const std::uint32_t trim_elems = trim * out_channels;
    add(tg, raw, 0, tail, 0, stage, 0, trim_elems);

    require(copy(tg, raw, stage, emit - trim, out_channels, trim_elems,
                 trim_elems, out_channels, out_channels));

    require(copy(tg, raw, tail, trim, out_channels, emit * out_channels, 0,
                 out_channels, out_channels));

    bias(tg, stage, 0, af.bias, 0, out, 0, emit, out_channels);
}

void convnext(pipeline &tg, const code2wav_gpu_upsample &blk, gpu::buffer_id x,
              std::uint32_t frames, gpu::buffer_id out) {
    const std::uint32_t pw = up_pw;
    const gpu::buffer_id dw = alloc(tg, frames * channels);
    const gpu::buffer_id p1 = alloc(tg, frames * pw);
    const gpu::buffer_id p1b = alloc(tg, frames * pw);
    const gpu::buffer_id p2 = alloc(tg, frames * channels);
    const gpu::buffer_id p2b = alloc(tg, frames * channels);
    const gpu::buffer_id p2g = alloc(tg, frames * channels);

    conv_causal(tg, blk.dwconv, blk.dw_state, 6u, x, frames, channels, channels,
                7u, 1u, channels, dw);

    layer_norm(tg, dw, blk.norm_w, blk.norm_b, frames, channels, convnext_eps);

    require(matmul(tg, dw, blk.pw1.weight, blk.pw1.type, frames, channels, pw,
                   0, p1));

    bias(tg, p1, 0, blk.pw1.bias, 0, p1b, 0, frames, pw);
    gelu(tg, p1b, frames * pw);

    require(matmul(tg, p1b, blk.pw2.weight, blk.pw2.type, frames, pw, channels,
                   0, p2));

    bias(tg, p2, 0, blk.pw2.bias, 0, p2b, 0, frames, channels);
    scale(tg, p2b, blk.gamma, p2g, frames, channels);
    add(tg, x, 0, p2g, 0, out, 0, frames * channels);
}

void transformer_forward(const decoder &cw, pipeline &tg, code2wav_decoder &dev,
                         const code2wav_gpu_transformer_layer &blk,
                         std::uint32_t *current, std::uint32_t frames,
                         float base) {
    gpu::device &device = *tg.device;

    const std::uint32_t n_embd =
        static_cast<std::uint32_t>(cw.transformer_n_embd);

    const std::uint32_t n_head =
        static_cast<std::uint32_t>(cw.transformer_n_head);

    const std::uint32_t n_head_kv =
        static_cast<std::uint32_t>(cw.transformer_n_head_kv);

    const std::uint32_t head_dim =
        static_cast<std::uint32_t>(cw.transformer_head_dim);

    const std::uint32_t n_ffn = static_cast<std::uint32_t>(cw.transformer_ffn);
    const std::uint32_t hidden = n_head * head_dim;
    const std::uint32_t kv_ch = n_head_kv * head_dim;

    const std::uint32_t prefix =
        static_cast<std::uint32_t>(cw.transformer_swa) - 1u;

    const std::uint32_t total_kv = prefix + frames;
    const std::uint32_t group = n_head / n_head_kv;
    const gpu::buffer_id h = alloc(tg, frames * n_embd);
    const gpu::buffer_id q = alloc(tg, frames * hidden);
    const gpu::buffer_id k = alloc(tg, frames * kv_ch);
    const gpu::buffer_id v = alloc(tg, frames * kv_ch);
    const gpu::buffer_id qh = alloc(tg, n_head * frames * head_dim);
    const gpu::buffer_id kh = alloc(tg, n_head_kv * frames * head_dim);
    const gpu::buffer_id vh = alloc(tg, n_head_kv * frames * head_dim);
    const gpu::buffer_id full = alloc(tg, n_head * total_kv * head_dim);
    const gpu::buffer_id v_full = alloc(tg, n_head * total_kv * head_dim);
    const gpu::buffer_id attn = alloc(tg, n_head * frames * head_dim);
    const gpu::buffer_id proj = alloc(tg, frames * n_embd);
    const gpu::buffer_id scaled = alloc(tg, frames * n_embd);
    const gpu::buffer_id gate = alloc(tg, frames * n_ffn);
    const gpu::buffer_id up = alloc(tg, frames * n_ffn);
    const gpu::buffer_id ffn = alloc(tg, frames * n_ffn);
    const gpu::buffer_id down = alloc(tg, frames * n_embd);
    const gpu::buffer_id scores = alloc(tg, n_head * frames * total_kv);

    require(rms_norm(tg, dev.x[*current], blk.ln1, h, frames, n_embd,
                     cw.transformer_eps, 0));

    require(
        matmul(tg, h, blk.q.weight, blk.q.type, frames, n_embd, hidden, 0, q));

    require(
        matmul(tg, h, blk.k.weight, blk.k.type, frames, n_embd, kv_ch, 0, k));

    require(
        matmul(tg, h, blk.v.weight, blk.v.type, frames, n_embd, kv_ch, 0, v));

    require(split_heads(tg, q, qh, frames, head_dim, n_head));
    require(split_heads(tg, k, kh, frames, head_dim, n_head_kv));
    require(split_heads(tg, v, vh, frames, head_dim, n_head_kv));
    require(rope(tg, qh, frames, head_dim, n_head, dev.rope_scale));
    require(rope(tg, kh, frames, head_dim, n_head_kv, dev.rope_scale));

    for (std::uint32_t head = 0; head < n_head; ++head) {
        const std::uint32_t src_head = head / group;

        require(copy(tg, blk.state, full, prefix, head_dim,
                     src_head * prefix * head_dim, head * total_kv * head_dim,
                     head_dim, head_dim));

        require(
            copy(tg, kh, full, frames, head_dim, src_head * frames * head_dim,
                 (head * total_kv + prefix) * head_dim, head_dim, head_dim));

        require(copy(tg, blk.v_state, v_full, prefix, head_dim,
                     src_head * prefix * head_dim, head * total_kv * head_dim,
                     head_dim, head_dim));

        require(
            copy(tg, vh, v_full, frames, head_dim, src_head * frames * head_dim,
                 (head * total_kv + prefix) * head_dim, head_dim, head_dim));
    }

    /* The first window has no history yet, so early queries skip the empty part
       of the prefix instead of attending padding. */
    const int warm =
        static_cast<int>(static_cast<float>(prefix) - 0.5f - base) + 1;

    gpu::param_block params{};
    params.rows = frames;
    params.dim = head_dim;
    params.out = n_head;
    params.aux0 = total_kv;
    params.aux1 = prefix;
    params.aux2 = warm < 0 ? 0u : static_cast<std::uint32_t>(warm);
    params.scale = 1.0f / std::sqrt(static_cast<float>(head_dim));

    const gpu::binding bindings[5] = {
        {1, qh}, {2, full}, {3, v_full}, {5, attn}, {7, scores}};

    device.dispatch("attention_swa", n_head, groups(frames), 1u, params,
                    bindings);

    for (std::uint32_t head = 0; head < n_head_kv; ++head) {
        require(copy(tg, full, blk.state, prefix, head_dim,
                     (head * total_kv + frames) * head_dim,
                     head * prefix * head_dim, head_dim, head_dim));

        require(copy(tg, v_full, blk.v_state, prefix, head_dim,
                     (head * total_kv + frames) * head_dim,
                     head * prefix * head_dim, head_dim, head_dim));
    }

    require(merge_heads(tg, attn, q, frames, head_dim, n_head));

    require(matmul(tg, q, blk.o.weight, blk.o.type, frames, hidden, n_embd, 0,
                   proj));

    scale(tg, proj, blk.ls1, scaled, frames, n_embd);

    add(tg, dev.x[*current], 0, scaled, 0, dev.x[1u - *current], 0,
        frames * n_embd);

    *current = 1u - *current;

    require(rms_norm(tg, dev.x[*current], blk.ln2, h, frames, n_embd,
                     cw.transformer_eps, 0));

    require(matmul(tg, h, blk.gate.weight, blk.gate.type, frames, n_embd, n_ffn,
                   0, gate));

    require(matmul(tg, h, blk.up.weight, blk.up.type, frames, n_embd, n_ffn, 0,
                   up));

    require(swiglu(tg, gate, up, ffn, frames * n_ffn));

    require(matmul(tg, ffn, blk.down.weight, blk.down.type, frames, n_ffn,
                   n_embd, 0, down));

    scale(tg, down, blk.ls2, scaled, frames, n_embd);

    add(tg, dev.x[*current], 0, scaled, 0, dev.x[1u - *current], 0,
        frames * n_embd);

    *current = 1u - *current;
}

} // namespace

void batch(const decoder &cw, pipeline &tg, const std::int32_t *codes,
           std::uint32_t sample_frames, float *out_pcm) {
    if (sample_frames == 0u ||
        sample_frames > static_cast<std::uint32_t>(window_frames)) {
        throw std::runtime_error("invalid waveform frame count");
    }

    gpu::device &device = *tg.device;
    code2wav_decoder &dev = *tg.waveform;
    const std::uint32_t frames = sample_frames;
    const std::uint32_t qd = quant_dim;
    const std::uint32_t ch = channels;

    float drain_scratch[16] = {};

    /* Arena slots are reused by the next step, so a token download is what
       makes the device finish with them; there is no per-step fence otherwise.
     */
    auto drain = [&]() {
        device.buffer_download(dev.pcm, drain_scratch, sizeof(drain_scratch),
                               0);
    };

    const std::uint32_t n_embd =
        static_cast<std::uint32_t>(cw.transformer_n_embd);

    std::vector<float> sem(static_cast<std::size_t>(frames) * qd);
    std::vector<float> acc(static_cast<std::size_t>(frames) * qd);
    std::vector<float> row(qd);

    for (std::uint32_t frame = 0; frame < frames; ++frame) {
        weight_row(cw.quant_first_codebook, qd,
                   static_cast<std::uint64_t>(codes[frame]),
                   sem.data() + static_cast<std::size_t>(frame) * qd);

        std::memset(acc.data() + static_cast<std::size_t>(frame) * qd, 0,
                    qd * sizeof(float));

        for (int g = 1; g < codebooks; ++g) {
            const std::int32_t code =
                codes[static_cast<std::size_t>(g) * window_frames +
                      static_cast<std::size_t>(frame)];

            weight_row(cw.quant_rest_codebook, qd,
                       static_cast<std::uint64_t>(g - 1) * 2048u +
                           static_cast<std::uint64_t>(code),
                       row.data());

            for (std::uint32_t i = 0; i < qd; ++i) {
                acc[static_cast<std::size_t>(frame) * qd + i] += row[i];
            }
        }
    }

    device.arena_reset(gpu::buffer_owner::Speech);
    const gpu::buffer_id sem_dev = alloc(tg, frames * qd);
    const gpu::buffer_id acc_dev = alloc(tg, frames * qd);
    const gpu::buffer_id hidden = alloc(tg, frames * n_embd);
    const gpu::buffer_id ac = alloc(tg, frames * n_embd);
    const gpu::buffer_id combined = alloc(tg, frames * n_embd);
    const gpu::buffer_id x = alloc(tg, frames * ch);
    const gpu::buffer_id cur = alloc(tg, frames * n_embd);

    device.buffer_upload(sem_dev, sem.data(),
                         static_cast<std::size_t>(frames) * qd * sizeof(float),
                         0);

    device.buffer_upload(acc_dev, acc.data(),
                         static_cast<std::size_t>(frames) * qd * sizeof(float),
                         0);

    require(matmul(tg, sem_dev, dev.quant_first.weight, dev.quant_first.type,
                   frames, qd, n_embd, 0, hidden));

    require(matmul(tg, acc_dev, dev.quant_rest.weight, dev.quant_rest.type,
                   frames, qd, n_embd, 0, ac));

    add(tg, hidden, 0, ac, 0, combined, 0, frames * n_embd);

    conv_causal(tg, dev.pre_conv, dev.pre_conv_state, 2u, combined, frames,
                n_embd, ch, 3u, 1u, 1u, x);

    require(matmul(tg, x, dev.transformer_in.weight, dev.transformer_in.type,
                   frames, ch, n_embd, 0, cur));

    bias(tg, cur, 0, dev.transformer_in.bias, 0, dev.x[0], 0, frames, n_embd);

    drain();

    device.arena_reset(gpu::buffer_owner::Speech);
    const float base = dev.transformer_pos;
    std::int32_t positions[window_frames];

    for (std::uint32_t frame = 0; frame < frames; ++frame) {
        positions[frame] =
            static_cast<std::int32_t>(base + static_cast<float>(frame));
    }

    device.buffer_upload(
        tg.positions, positions,
        static_cast<std::size_t>(frames) * sizeof(std::int32_t), 0);

    std::uint32_t current = 0;

    for (int l = 0; l < cw.transformer_n_layer; ++l) {
        device.arena_reset(gpu::buffer_owner::Speech);

        transformer_forward(cw, tg, dev, dev.transformer[l], &current, frames,
                            base);

        drain();
    }

    dev.transformer_pos = base + static_cast<float>(frames);

    device.arena_reset(gpu::buffer_owner::Speech);
    const gpu::buffer_id final = alloc(tg, frames * n_embd);
    const gpu::buffer_id dec_tmp = alloc(tg, frames * ch);

    require(rms_norm(tg, dev.x[current], dev.output_norm, final, frames, n_embd,
                     cw.transformer_eps, 0));

    require(matmul(tg, final, dev.transformer_out.weight,
                   dev.transformer_out.type, frames, n_embd, ch, 0, dec_tmp));

    bias(tg, dec_tmp, 0, dev.transformer_out.bias, 0, dev.dec, 0, frames, ch);

    drain();

    const std::uint32_t chunk = chunk_count;

    for (std::uint32_t off = 0; off < sample_frames; off += chunk) {
        device.arena_reset(gpu::buffer_owner::Speech);
        std::uint32_t cur_frames = std::min(chunk, sample_frames - off);
        gpu::buffer_id src = alloc(tg, cur_frames * ch);

        require(copy(tg, dev.dec, src, cur_frames, ch, off * ch, 0, ch, ch));

        for (int i = 0; i < cw.up_n_block; ++i) {
            const std::uint32_t out_frames = cur_frames * 2u;
            const gpu::buffer_id biased = alloc(tg, out_frames * ch);
            const gpu::buffer_id next = alloc(tg, out_frames * ch);

            conv_transpose(tg, dev.up[i].conv, src, cur_frames, ch, ch, 2u, 2u,
                           0, 0, biased);

            convnext(tg, dev.up[i], biased, out_frames, next);
            src = next;
            cur_frames = out_frames;
        }

        drain();

        std::uint32_t at = 0;
        std::uint32_t at_channels = entry_channels;

        conv_causal(tg, dev.dac_entry, dev.dac_entry_state, 6u, src, cur_frames,
                    ch, entry_channels, 7u, 1u, 1u, dev.stage[0]);

        for (int i = 0; i < cw.dac_n_block; ++i) {
            dac &block = dev.dac[i];

            const std::uint32_t out_channels =
                static_cast<std::uint32_t>(cw.dac_out_channels[i]);

            const std::uint32_t stride =
                static_cast<std::uint32_t>(cw.dac_strides[i]);

            const std::uint32_t kernel =
                static_cast<std::uint32_t>(cw.dac_kernels[i]);

            device.arena_reset(gpu::buffer_owner::Speech);

            const gpu::buffer_id act = alloc(tg, cur_frames * at_channels);

            const std::uint32_t out_frames = cur_frames * stride;

            snake(tg, dev.stage[at], block.act_alpha, block.act_beta, act,
                  cur_frames, at_channels);

            conv_transpose(tg, block.conv, act, cur_frames, at_channels,
                           out_channels, kernel, stride, block.tail,
                           dev.stage[1u - at], dev.stage[at]);

            drain();

            cur_frames = out_frames;
            at_channels = out_channels;
            device.arena_reset(gpu::buffer_owner::Speech);

            for (int r = 0; r < cw.dac_n_res; ++r) {
                residual &res = block.res[r];

                const std::uint32_t dilation =
                    static_cast<std::uint32_t>(dilations[r]);

                const gpu::buffer_id t0 = alloc(tg, cur_frames * out_channels);

                const gpu::buffer_id t1 = alloc(tg, cur_frames * out_channels);

                snake(tg, dev.stage[at], res.act1_alpha, res.act1_beta, t0,
                      cur_frames, out_channels);

                conv_causal(tg, res.conv1, res.state, 6u * dilation, t0,
                            cur_frames, out_channels, out_channels, 7u,
                            dilation, 1u, t1);

                snake(tg, t1, res.act2_alpha, res.act2_beta, t0, cur_frames,
                      out_channels);

                conv_causal(tg, res.conv2, 0, 0u, t0, cur_frames, out_channels,
                            out_channels, 1u, 1u, 1u, t1);

                add(tg, dev.stage[at], 0, t1, 0, dev.stage[1u - at], 0,
                    cur_frames * out_channels);

                at = 1u - at;
                device.arena_reset(gpu::buffer_owner::Speech);
            }

            drain();
        }

        const gpu::buffer_id post = alloc(tg, cur_frames * at_channels);
        const gpu::buffer_id samples = alloc(tg, cur_frames);

        snake(tg, dev.stage[at], dev.post_alpha, dev.post_beta, post,
              cur_frames, at_channels);

        conv_causal(tg, dev.post_conv, dev.post_state, 6u, post, cur_frames,
                    at_channels, 1u, 7u, 1u, 1u, samples);

        clamp(tg, samples, cur_frames, -1.0f, 1.0f);

        require(copy(tg, samples, dev.pcm, 1, cur_frames, 0,
                     off * samples_per_frame, cur_frames, cur_frames));

        drain();
    }

    device.arena_reset(gpu::buffer_owner::Speech);

    device.buffer_download(dev.pcm, out_pcm,
                           static_cast<std::size_t>(sample_frames) *
                               samples_per_frame * sizeof(float),
                           0);
}

} // namespace manotete::inference::tts
