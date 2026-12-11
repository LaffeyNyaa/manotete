#include <cstddef>
#include <cstdint>
#include <stdexcept>

#include "manotete/inference/tts/gpu_code2wav.h"
#include "manotete/inference/tts/state.h"

namespace manotete::inference::tts {
using ops::packed_weight;

namespace {
std::size_t pad(std::size_t bytes) {
    return bytes + ((16u - (bytes & 15u)) & 15u);
}

/** Accounts one buffer in the arena and creates it, so a device-less load and a
    real one still walk the arena in the same order. */
void reserve_buffer(gpu::device *device, std::size_t bytes,
                    gpu::buffer_kind kind, gpu::buffer_id *slot,
                    std::size_t *total) {
    *total += pad(bytes);

    if (device == nullptr) {
        *slot = 1u;
        return;
    }

    *slot = device->create_buffer(bytes, kind, gpu::buffer_owner::Speech);
}

/** Reserves a buffer and fills it from a packed source, destroying it again if
    the upload throws so a failed load keeps no allocation of its own. */
void upload_buffer(gpu::device *device, std::size_t bytes, const void *data,
                   gpu::buffer_kind kind, gpu::buffer_id *slot,
                   std::size_t *total) {
    reserve_buffer(device, bytes, kind, slot, total);

    if (device == nullptr) {
        return;
    }

    try {
        device->buffer_upload(*slot, data, bytes, 0);
    } catch (...) {
        device->destroy_buffer(*slot);
        throw;
    }
}

void push_weight(gpu::device *device, const packed_weight &weight,
                 std::uint64_t rows, std::uint64_t row_elems,
                 gpu::buffer_id *slot, ops::weight_type *type,
                 std::size_t *total) {
    const std::size_t bytes = weight_row_offset(
        weight.type,
        ops::weight_row_span{.row_elems = row_elems, .row_offset = rows});

    if (bytes == 0) {
        throw std::runtime_error("invalid waveform decoder weight");
    }

    if (type != nullptr) {
        *type = weight.type;
    }

    upload_buffer(device, bytes, weight.data, gpu::buffer_kind::Weight, slot,
                  total);
}

void push_param(gpu::device *device, const packed_weight &weight,
                std::uint64_t count, gpu::buffer_id *slot, std::size_t *total) {
    if (weight.type != ops::weight_type::F32 || weight.data == nullptr ||
        count == 0) {
        throw std::runtime_error("invalid waveform decoder parameter");
    }

    const std::size_t bytes = static_cast<std::size_t>(count) * sizeof(float);

    upload_buffer(device, bytes, weight.data, gpu::buffer_kind::Storage, slot,
                  total);
}

void push_storage(gpu::device *device, std::size_t elements,
                  gpu::buffer_id *slot, std::size_t *total) {
    const std::size_t bytes = elements * sizeof(float);

    if (bytes == 0) {
        throw std::runtime_error("invalid waveform decoder buffer");
    }

    reserve_buffer(device, bytes, gpu::buffer_kind::Storage, slot, total);
}

void push_affine(gpu::device *device, affine &af, const packed_weight *weight,
                 std::uint64_t rows, std::uint64_t row_elems,
                 const packed_weight *bias, std::uint64_t bias_count,
                 std::size_t *total) {
    af.bias = 0;
    push_weight(device, *weight, rows, row_elems, &af.weight, &af.type, total);

    if (bias == nullptr || bias_count == 0) {
        return;
    }

    push_param(device, *bias, bias_count, &af.bias, total);
}
} // namespace

void collect(const decoder &cw, gpu::device *device, code2wav_decoder &dev,
             std::size_t *total) {
    const std::uint64_t frames = window_frames;
    const std::uint64_t chunk = chunk_count;
    const std::uint64_t qd = quant_dim;
    const std::uint64_t ch = channels;
    const std::uint64_t entry = entry_channels;

    const std::uint64_t n_embd =
        static_cast<std::uint64_t>(cw.transformer_n_embd);

    const std::uint64_t n_head =
        static_cast<std::uint64_t>(cw.transformer_n_head);

    const std::uint64_t n_head_kv =
        static_cast<std::uint64_t>(cw.transformer_n_head_kv);

    const std::uint64_t head_dim =
        static_cast<std::uint64_t>(cw.transformer_head_dim);

    const std::uint64_t n_ffn = static_cast<std::uint64_t>(cw.transformer_ffn);
    const std::uint64_t hidden = n_head * head_dim;
    const std::uint64_t kv_ch = n_head_kv * head_dim;

    const std::uint64_t prefix =
        static_cast<std::uint64_t>(cw.transformer_swa) - 1u;

    push_affine(device, dev.pre_conv, &cw.pre_conv_w, ch, 3u * n_embd,
                &cw.pre_conv_b, ch, total);

    push_affine(device, dev.quant_first, &cw.quant_first_out_proj, n_embd, qd,
                nullptr, 0, total);

    push_affine(device, dev.quant_rest, &cw.quant_rest_out_proj, n_embd, qd,
                nullptr, 0, total);

    push_affine(device, dev.transformer_in, &cw.transformer_in_proj_w, n_embd,
                ch, &cw.transformer_in_proj_b, n_embd, total);

    push_param(device, cw.transformer_output_norm_w, n_embd, &dev.output_norm,
               total);

    push_affine(device, dev.transformer_out, &cw.transformer_out_proj_w, ch,
                n_embd, &cw.transformer_out_proj_b, ch, total);

    push_storage(device, static_cast<std::size_t>(2u * n_embd),
                 &dev.pre_conv_state, total);

    for (int l = 0; l < cw.transformer_n_layer; ++l) {
        const transformer_layer &src = cw.transformer_layers[l];
        code2wav_gpu_transformer_layer &dst = dev.transformer[l];
        push_param(device, src.ln1_w, n_embd, &dst.ln1, total);
        push_param(device, src.ln2_w, n_embd, &dst.ln2, total);
        push_param(device, src.ls1_w, n_embd, &dst.ls1, total);
        push_param(device, src.ls2_w, n_embd, &dst.ls2, total);

        push_affine(device, dst.q, &src.attn_q_w, hidden, n_embd, nullptr, 0,
                    total);

        push_affine(device, dst.k, &src.attn_k_w, kv_ch, n_embd, nullptr, 0,
                    total);

        push_affine(device, dst.v, &src.attn_v_w, kv_ch, n_embd, nullptr, 0,
                    total);

        push_affine(device, dst.o, &src.attn_out_w, n_embd, hidden, nullptr, 0,
                    total);

        push_affine(device, dst.gate, &src.ffn_gate_w, n_ffn, n_embd, nullptr,
                    0, total);

        push_affine(device, dst.up, &src.ffn_up_w, n_ffn, n_embd, nullptr, 0,
                    total);

        push_affine(device, dst.down, &src.ffn_down_w, n_embd, n_ffn, nullptr,
                    0, total);

        push_storage(device, static_cast<std::size_t>(prefix * kv_ch),
                     &dst.state, total);

        push_storage(device, static_cast<std::size_t>(prefix * kv_ch),
                     &dst.v_state, total);
    }

    for (int i = 0; i < cw.up_n_block; ++i) {
        const conv_next_block &src = cw.up[i].convnext;
        code2wav_gpu_upsample &dst = dev.up[i];

        push_affine(device, dst.conv, &cw.up[i].conv_w, ch, 2u * ch,
                    &cw.up[i].conv_b, ch, total);

        push_affine(device, dst.dwconv, &src.dwconv_w, ch, 7u, &src.dwconv_b,
                    ch, total);

        push_param(device, src.norm_w, ch, &dst.norm_w, total);
        push_param(device, src.norm_b, ch, &dst.norm_b, total);

        push_affine(device, dst.pw1, &src.pw1_w, up_pw, ch, &src.pw1_b, up_pw,
                    total);

        push_affine(device, dst.pw2, &src.pw2_w, ch, up_pw, &src.pw2_b, ch,
                    total);

        push_param(device, src.gamma, ch, &dst.gamma, total);

        push_storage(device, static_cast<std::size_t>(6u * ch), &dst.dw_state,
                     total);
    }

    push_affine(device, dev.dac_entry, &cw.dac_entry_w, entry, 7u * ch,
                &cw.dac_entry_b, entry, total);

    push_storage(device, static_cast<std::size_t>(6u * ch),
                 &dev.dac_entry_state, total);

    std::uint64_t in_channels = entry;

    std::size_t stage =
        static_cast<std::size_t>(chunk * 4u) * static_cast<std::size_t>(entry);

    std::uint64_t stage_frames = chunk * 4u;

    for (int i = 0; i < cw.dac_n_block; ++i) {
        const dac_block &src = cw.dac[i];
        dac &dst = dev.dac[i];

        const std::uint64_t oc =
            static_cast<std::uint64_t>(cw.dac_out_channels[i]);

        const std::uint64_t stride =
            static_cast<std::uint64_t>(cw.dac_strides[i]);

        const std::uint64_t kernel =
            static_cast<std::uint64_t>(cw.dac_kernels[i]);

        push_affine(device, dst.conv, &src.conv_w, in_channels, kernel * oc,
                    &src.conv_b, oc, total);

        push_param(device, src.act_alpha, in_channels, &dst.act_alpha, total);
        push_param(device, src.act_beta, in_channels, &dst.act_beta, total);

        push_storage(device, static_cast<std::size_t>(stride * oc), &dst.tail,
                     total);

        for (std::uint64_t r = 0; r < static_cast<std::uint64_t>(cw.dac_n_res);
             ++r) {
            const residual_unit &unit = src.res[r];
            residual &res = dst.res[r];

            const std::uint64_t dilation =
                static_cast<std::uint64_t>(dilations[r]);

            push_param(device, unit.act1_alpha, oc, &res.act1_alpha, total);
            push_param(device, unit.act1_beta, oc, &res.act1_beta, total);

            push_affine(device, res.conv1, &unit.conv1_w, oc, 7u * oc,
                        &unit.conv1_b, oc, total);

            push_param(device, unit.act2_alpha, oc, &res.act2_alpha, total);
            push_param(device, unit.act2_beta, oc, &res.act2_beta, total);

            push_affine(device, res.conv2, &unit.conv2_w, oc, oc, &unit.conv2_b,
                        oc, total);

            push_storage(device, static_cast<std::size_t>(6u * dilation * oc),
                         &res.state, total);
        }

        stage_frames *= stride;

        const std::size_t block_stage = static_cast<std::size_t>(stage_frames) *
                                        static_cast<std::size_t>(oc);

        if (block_stage > stage) {
            stage = block_stage;
        }

        in_channels = oc;
    }

    const std::uint64_t last_channels = in_channels;

    push_param(device, cw.post_snake_alpha, last_channels, &dev.post_alpha,
               total);

    push_param(device, cw.post_snake_beta, last_channels, &dev.post_beta,
               total);

    push_affine(device, dev.post_conv, &cw.post_conv_w, 1u, 7u * last_channels,
                &cw.post_conv_b, 1u, total);

    push_storage(device, static_cast<std::size_t>(6u * last_channels),
                 &dev.post_state, total);

    push_storage(device, static_cast<std::size_t>(frames * n_embd), &dev.x[0],
                 total);

    push_storage(device, static_cast<std::size_t>(frames * n_embd), &dev.x[1],
                 total);

    push_storage(device, static_cast<std::size_t>(frames * ch), &dev.dec,
                 total);

    push_storage(device, stage, &dev.stage[0], total);
    push_storage(device, stage, &dev.stage[1], total);

    push_storage(device, static_cast<std::size_t>(frames * samples_per_frame),
                 &dev.pcm, total);
}

std::size_t code2wav_arena_bytes(const decoder &cw) {
    const std::size_t frames = window_frames;
    const std::size_t chunk = chunk_count;
    const std::size_t qd = quant_dim;
    const std::size_t ch = channels;
    const std::size_t entry = entry_channels;
    const std::size_t pw = up_pw;
    const std::size_t n_embd = static_cast<std::size_t>(cw.transformer_n_embd);
    const std::size_t n_ffn = static_cast<std::size_t>(cw.transformer_ffn);
    const std::size_t n_head = static_cast<std::size_t>(cw.transformer_n_head);

    const std::size_t n_head_kv =
        static_cast<std::size_t>(cw.transformer_n_head_kv);

    const std::size_t head_dim =
        static_cast<std::size_t>(cw.transformer_head_dim);

    const std::size_t hidden = n_head * head_dim;
    const std::size_t kv_ch = n_head_kv * head_dim;

    const std::size_t prefix =
        static_cast<std::size_t>(cw.transformer_swa) - 1u;

    const std::size_t total_kv = prefix + frames;

    std::size_t peak =
        frames * (2u * qd + 4u * n_embd + ch) + (2u + frames) * n_embd;

    const std::size_t layer =
        frames * (4u * n_embd + 3u * hidden + 4u * kv_ch + 3u * n_ffn) +
        2u * hidden * total_kv + n_head * frames * total_kv;

    if (layer > peak) {
        peak = layer;
    }

    const std::size_t final = frames * (n_embd + ch);

    if (final > peak) {
        peak = final;
    }

    std::size_t up_frames = chunk * 2u;
    std::size_t chunk_a = chunk * ch;

    chunk_a += up_frames * 3u * ch + up_frames * (4u * ch + 2u * pw) +
               (6u + up_frames) * ch;

    up_frames *= 2u;

    chunk_a += up_frames * 3u * ch + up_frames * (4u * ch + 2u * pw) +
               (6u + up_frames) * ch;

    chunk_a += up_frames * entry;

    if (chunk_a > peak) {
        peak = chunk_a;
    }

    std::size_t block_frames = up_frames;
    std::size_t block_channels = entry;
    std::size_t dac_peak = 0;

    for (int i = 0; i < cw.dac_n_block; ++i) {
        const std::size_t oc = static_cast<std::size_t>(cw.dac_out_channels[i]);
        const std::size_t stride = static_cast<std::size_t>(cw.dac_strides[i]);

        const std::size_t block = block_frames * block_channels +
                                  (block_frames * stride + stride) * oc;

        const std::size_t out_frames = block_frames * stride;

        if (block > dac_peak) {
            dac_peak = block;
        }

        for (int r = 0; r < cw.dac_n_res; ++r) {
            const std::size_t dilation = static_cast<std::size_t>(dilations[r]);

            const std::size_t unit =
                2u * out_frames * oc + (6u * dilation + out_frames) * oc;

            if (unit > dac_peak) {
                dac_peak = unit;
            }
        }

        block_frames = out_frames;
        block_channels = oc;
    }

    if (dac_peak > peak) {
        peak = dac_peak;
    }

    const std::size_t post = block_frames * block_channels + block_frames +
                             (6u + block_frames) * block_channels;

    if (post > peak) {
        peak = post;
    }

    return peak * sizeof(float);
}
} // namespace manotete::inference::tts
