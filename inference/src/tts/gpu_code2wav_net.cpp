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

/** The three slices of one elementwise add: two terms and their destination,
    each with the element offset it reads or writes from. */
struct add_request {
    gpu::buffer_id a;
    std::uint32_t a_off;
    gpu::buffer_id b;
    std::uint32_t b_off;
    gpu::buffer_id out;
    std::uint32_t out_off;
    std::uint32_t count;
};

/** A broadcast bias add: the source rows, the bias row and the destination. */
struct bias_request {
    gpu::buffer_id x;
    std::uint32_t x_off;
    gpu::buffer_id bias;
    std::uint32_t bias_off;
    gpu::buffer_id out;
    std::uint32_t out_off;
    std::uint32_t rows;
    std::uint32_t dim;
};

/** A per-channel gain multiplied into a `[rows, dim]` device tensor. */
struct scale_request {
    gpu::buffer_id x;
    gpu::buffer_id weight;
    gpu::buffer_id out;
    std::uint32_t rows;
    std::uint32_t dim;
};

/** One `[rows, dim]` tensor with the two per-channel Snake parameters. */
struct snake_request {
    gpu::buffer_id x;
    gpu::buffer_id alpha;
    gpu::buffer_id beta;
    gpu::buffer_id out;
    std::uint32_t rows;
    std::uint32_t dim;
};

/** A layer norm over `[rows, dim]` with its gain and shift rows. */
struct layer_norm_request {
    gpu::buffer_id x;
    gpu::buffer_id weight;
    gpu::buffer_id bias;
    std::uint32_t rows;
    std::uint32_t dim;
    float eps;
};

/** One in-place elementwise pass over `count` elements; shared by the two
    single-buffer activations because the dispatch names the same two values. */
struct inplace_extent {
    gpu::buffer_id x;
    std::uint32_t count;
};

/** The symmetric sample bounds of the final stage. */
struct clamp_range {
    float lo;
    float hi;
};

/** The causal convolution's carried history and the frames it feeds. */
struct conv_causal_request {
    gpu::buffer_id state;
    std::uint32_t state_frames;
    gpu::buffer_id src;
    std::uint32_t frames;
    std::uint32_t in_channels;
    std::uint32_t out_channels;
    std::uint32_t kernel;
    std::uint32_t dilation;
    std::uint32_t group_count;
    gpu::buffer_id out;
};

/** The transposed convolution's faces: input, the tail and stage scratch it may
    read back, and where the biased result lands. */
struct conv_transpose_request {
    gpu::buffer_id src;
    std::uint32_t frames;
    std::uint32_t in_channels;
    std::uint32_t out_channels;
    std::uint32_t kernel;
    std::uint32_t stride;
    gpu::buffer_id tail;
    gpu::buffer_id stage;
    gpu::buffer_id out;
};

/** How many frames one transformer pass covers and the position it starts at.
 */
struct transformer_scan {
    std::uint32_t frames;
    float base;
};

void add(pipeline &tg, const add_request &terms) {
    gpu::param_block params{};
    params.rows = terms.count;
    params.aux0 = terms.a_off;
    params.aux1 = terms.b_off;
    params.aux2 = terms.out_off;

    const gpu::binding bindings[3] = {
        {1, terms.a}, {2, terms.b}, {5, terms.out}};

    tg.device->dispatch("add", groups(terms.count), 1u, 1u, params, bindings);
}

void bias(pipeline &tg, const bias_request &terms) {
    gpu::param_block params{};
    params.rows = terms.rows;
    params.dim = terms.dim;
    params.aux0 = terms.x_off;
    params.aux1 = terms.bias_off;
    params.aux2 = terms.out_off;

    const gpu::binding bindings[3] = {
        {1, terms.x}, {2, terms.bias}, {5, terms.out}};

    tg.device->dispatch("bias_add", groups(terms.rows * terms.dim), 1u, 1u,
                        params, bindings);
}

void scale(pipeline &tg, const scale_request &terms) {
    gpu::param_block params{};
    params.rows = terms.rows;
    params.dim = terms.dim;

    const gpu::binding bindings[3] = {
        {1, terms.x}, {2, terms.weight}, {5, terms.out}};

    tg.device->dispatch("mul_broadcast", groups(terms.rows * terms.dim), 1u, 1u,
                        params, bindings);
}

void snake(pipeline &tg, const snake_request &terms) {
    gpu::param_block params{};
    params.rows = terms.rows;
    params.dim = terms.dim;

    const gpu::binding bindings[4] = {
        {1, terms.x}, {2, terms.alpha}, {3, terms.beta}, {5, terms.out}};

    tg.device->dispatch("snake", groups(terms.rows * terms.dim), 1u, 1u, params,
                        bindings);
}

void gelu(pipeline &tg, const inplace_extent &term) {
    gpu::param_block params{};
    params.rows = term.count;
    const gpu::binding bindings[1] = {{1, term.x}};

    tg.device->dispatch("gelu", groups(term.count), 1u, 1u, params, bindings);
}

void clamp(pipeline &tg, const inplace_extent &term,
           const clamp_range &bounds) {
    gpu::param_block params{};
    params.rows = term.count;
    params.f0 = bounds.lo;
    params.f1 = bounds.hi;
    const gpu::binding bindings[1] = {{1, term.x}};

    tg.device->dispatch("clamp", groups(term.count), 1u, 1u, params, bindings);
}

void layer_norm(pipeline &tg, const layer_norm_request &terms) {
    gpu::param_block params{};
    params.rows = terms.rows;
    params.dim = terms.dim;
    params.eps = terms.eps;
    params.flags = 3u;

    const gpu::binding bindings[3] = {
        {1, terms.x}, {2, terms.weight}, {3, terms.bias}};

    tg.device->dispatch("layer_norm", terms.rows, 1u, 1u, params, bindings);
}

void conv_causal(pipeline &tg, const affine &af,
                 const conv_causal_request &job) {
    gpu::device &device = *tg.device;
    const std::uint32_t full_frames = job.state_frames + job.frames;
    gpu::buffer_id full = job.src;

    if (job.state_frames > 0) {
        full = alloc(tg, full_frames * job.in_channels);

        require(copy(tg, copy_extent{.src = job.state,
                                     .dst = full,
                                     .rows = job.state_frames,
                                     .row_elems = job.in_channels,
                                     .src_off = 0,
                                     .dst_off = 0,
                                     .src_stride = job.in_channels,
                                     .dst_stride = job.in_channels}));

        require(

            copy(tg, copy_extent{.src = job.src,
                                 .dst = full,
                                 .rows = job.frames,
                                 .row_elems = job.in_channels,
                                 .src_off = 0,
                                 .dst_off = job.state_frames * job.in_channels,
                                 .src_stride = job.in_channels,
                                 .dst_stride = job.in_channels}));
    }

    gpu::param_block params{};
    params.rows = job.frames;
    params.dim = job.in_channels;
    params.out = job.out_channels;
    params.aux0 = job.kernel;
    params.aux1 = 1u;
    params.aux2 = job.dilation;
    params.aux3 = 0u;
    params.aux4 = full_frames;
    params.aux5 = job.group_count;
    params.flags = static_cast<std::uint32_t>(af.type) | 4u;

    const gpu::binding bindings[4] = {
        {1, full}, {2, af.weight}, {3, af.bias}, {5, job.out}};

    device.dispatch("conv1d", conv1_frame_groups(job.frames),
                    conv1_channel_groups(job.out_channels), 1u, params,
                    bindings);

    if (job.state_frames > 0) {
        require(copy(tg, copy_extent{.src = full,
                                     .dst = job.state,
                                     .rows = job.state_frames,
                                     .row_elems = job.in_channels,
                                     .src_off = job.frames * job.in_channels,
                                     .dst_off = 0,
                                     .src_stride = job.in_channels,
                                     .dst_stride = job.in_channels}));
    }
}

void conv_transpose(pipeline &tg, const affine &af,
                    const conv_transpose_request &job) {
    gpu::device &device = *tg.device;
    const std::uint32_t emit = job.frames * job.stride;
    const std::uint32_t trim = job.tail != 0 ? job.stride : 0u;
    const std::uint32_t rows = emit + trim;
    const gpu::buffer_id raw = alloc(tg, rows * job.out_channels);
    gpu::param_block params{};
    params.rows = rows;
    params.dim = job.in_channels;
    params.out = job.out_channels;
    params.aux0 = job.kernel;
    params.aux1 = job.stride;
    params.aux2 = job.frames;

    const bool tiled =
        job.stride <= job.kernel && job.kernel <= 2u * job.stride;

    params.flags = static_cast<std::uint32_t>(af.type) | (tiled ? 8u : 0u);

    const gpu::binding bindings[3] = {{1, job.src}, {2, af.weight}, {5, raw}};

    if (tiled) {
        device.dispatch("conv_transpose_1d",
                        conv_channel_groups(job.out_channels),
                        (job.frames + 32u) / 32u, job.stride, params, bindings);
    } else {
        device.dispatch("conv_transpose_1d", (job.out_channels + 31u) / 32u,
                        (rows + 7u) / 8u, 1u, params, bindings);
    }

    if (trim == 0) {
        bias(tg, bias_request{.x = raw,
                              .x_off = 0,
                              .bias = af.bias,
                              .bias_off = 0,
                              .out = job.out,
                              .out_off = 0,
                              .rows = emit,
                              .dim = job.out_channels});

        return;
    }

    const std::uint32_t trim_elems = trim * job.out_channels;

    add(tg, add_request{.a = raw,
                        .a_off = 0,
                        .b = job.tail,
                        .b_off = 0,
                        .out = job.stage,
                        .out_off = 0,
                        .count = trim_elems});

    require(copy(tg, copy_extent{.src = raw,
                                 .dst = job.stage,
                                 .rows = emit - trim,
                                 .row_elems = job.out_channels,
                                 .src_off = trim_elems,
                                 .dst_off = trim_elems,
                                 .src_stride = job.out_channels,
                                 .dst_stride = job.out_channels}));

    require(copy(tg, copy_extent{.src = raw,
                                 .dst = job.tail,
                                 .rows = trim,
                                 .row_elems = job.out_channels,
                                 .src_off = emit * job.out_channels,
                                 .dst_off = 0,
                                 .src_stride = job.out_channels,
                                 .dst_stride = job.out_channels}));

    bias(tg, bias_request{.x = job.stage,
                          .x_off = 0,
                          .bias = af.bias,
                          .bias_off = 0,
                          .out = job.out,
                          .out_off = 0,
                          .rows = emit,
                          .dim = job.out_channels});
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

    conv_causal(tg, blk.dwconv,

                conv_causal_request{.state = blk.dw_state,
                                    .state_frames = 6u,
                                    .src = x,
                                    .frames = frames,
                                    .in_channels = channels,
                                    .out_channels = channels,
                                    .kernel = 7u,
                                    .dilation = 1u,
                                    .group_count = channels,
                                    .out = dw});

    layer_norm(tg, layer_norm_request{.x = dw,
                                      .weight = blk.norm_w,
                                      .bias = blk.norm_b,
                                      .rows = frames,
                                      .dim = channels,
                                      .eps = convnext_eps});

    require(matmul(tg, matmul_extent{.x = dw,
                                     .weights = blk.pw1.weight,
                                     .wt = blk.pw1.type,
                                     .rows = frames,
                                     .in_dim = channels,
                                     .out_dim = pw,
                                     .row_offset = 0,
                                     .out = p1}));

    bias(tg, bias_request{.x = p1,
                          .x_off = 0,
                          .bias = blk.pw1.bias,
                          .bias_off = 0,
                          .out = p1b,
                          .out_off = 0,
                          .rows = frames,
                          .dim = pw});

    gelu(tg, inplace_extent{.x = p1b, .count = frames * pw});

    require(matmul(tg, matmul_extent{.x = p1b,
                                     .weights = blk.pw2.weight,
                                     .wt = blk.pw2.type,
                                     .rows = frames,
                                     .in_dim = pw,
                                     .out_dim = channels,
                                     .row_offset = 0,
                                     .out = p2}));

    bias(tg, bias_request{.x = p2,
                          .x_off = 0,
                          .bias = blk.pw2.bias,
                          .bias_off = 0,
                          .out = p2b,
                          .out_off = 0,
                          .rows = frames,
                          .dim = channels});

    scale(tg, scale_request{.x = p2b,
                            .weight = blk.gamma,
                            .out = p2g,
                            .rows = frames,
                            .dim = channels});

    add(tg, add_request{.a = x,
                        .a_off = 0,
                        .b = p2g,
                        .b_off = 0,
                        .out = out,
                        .out_off = 0,
                        .count = frames * channels});
}

void transformer_forward(const decoder &cw, pipeline &tg, code2wav_decoder &dev,
                         const code2wav_gpu_transformer_layer &blk,
                         std::uint32_t *current, const transformer_scan &scan) {
    gpu::device &device = *tg.device;

    const std::uint32_t frames = scan.frames;
    const float base = scan.base;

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

    require(rms_norm(tg, rms_norm_extent{.x = dev.x[*current],
                                         .weight = blk.ln1,
                                         .out = h,
                                         .rows = frames,
                                         .dim = n_embd,
                                         .eps = cw.transformer_eps,
                                         .src_off = 0}));

    require(matmul(tg, matmul_extent{.x = h,
                                     .weights = blk.q.weight,
                                     .wt = blk.q.type,
                                     .rows = frames,
                                     .in_dim = n_embd,
                                     .out_dim = hidden,
                                     .row_offset = 0,
                                     .out = q}));

    require(matmul(tg, matmul_extent{.x = h,
                                     .weights = blk.k.weight,
                                     .wt = blk.k.type,
                                     .rows = frames,
                                     .in_dim = n_embd,
                                     .out_dim = kv_ch,
                                     .row_offset = 0,
                                     .out = k}));

    require(matmul(tg, matmul_extent{.x = h,
                                     .weights = blk.v.weight,
                                     .wt = blk.v.type,
                                     .rows = frames,
                                     .in_dim = n_embd,
                                     .out_dim = kv_ch,
                                     .row_offset = 0,
                                     .out = v}));

    require(split_heads(tg, head_repack_extent{.src = q,
                                               .dst = qh,
                                               .seq = frames,
                                               .head_dim = head_dim,
                                               .heads = n_head}));

    require(split_heads(tg, head_repack_extent{.src = k,
                                               .dst = kh,
                                               .seq = frames,
                                               .head_dim = head_dim,
                                               .heads = n_head_kv}));

    require(split_heads(tg, head_repack_extent{.src = v,
                                               .dst = vh,
                                               .seq = frames,
                                               .head_dim = head_dim,
                                               .heads = n_head_kv}));

    require(rope(tg, rope_extent{.x = qh,
                                 .rows = frames,
                                 .head_dim = head_dim,
                                 .heads = n_head,
                                 .theta_scale = dev.rope_scale}));

    require(rope(tg, rope_extent{.x = kh,
                                 .rows = frames,
                                 .head_dim = head_dim,
                                 .heads = n_head_kv,
                                 .theta_scale = dev.rope_scale}));

    for (std::uint32_t head = 0; head < n_head; ++head) {
        const std::uint32_t src_head = head / group;

        require(copy(tg, copy_extent{.src = blk.state,
                                     .dst = full,
                                     .rows = prefix,
                                     .row_elems = head_dim,
                                     .src_off = src_head * prefix * head_dim,
                                     .dst_off = head * total_kv * head_dim,
                                     .src_stride = head_dim,
                                     .dst_stride = head_dim}));

        require(copy(

            tg, copy_extent{.src = kh,
                            .dst = full,
                            .rows = frames,
                            .row_elems = head_dim,
                            .src_off = src_head * frames * head_dim,
                            .dst_off = (head * total_kv + prefix) * head_dim,
                            .src_stride = head_dim,
                            .dst_stride = head_dim}));

        require(copy(tg, copy_extent{.src = blk.v_state,
                                     .dst = v_full,
                                     .rows = prefix,
                                     .row_elems = head_dim,
                                     .src_off = src_head * prefix * head_dim,
                                     .dst_off = head * total_kv * head_dim,
                                     .src_stride = head_dim,
                                     .dst_stride = head_dim}));

        require(copy(

            tg, copy_extent{.src = vh,
                            .dst = v_full,
                            .rows = frames,
                            .row_elems = head_dim,
                            .src_off = src_head * frames * head_dim,
                            .dst_off = (head * total_kv + prefix) * head_dim,
                            .src_stride = head_dim,
                            .dst_stride = head_dim}));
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
        require(copy(

            tg, copy_extent{.src = full,
                            .dst = blk.state,
                            .rows = prefix,
                            .row_elems = head_dim,
                            .src_off = (head * total_kv + frames) * head_dim,
                            .dst_off = head * prefix * head_dim,
                            .src_stride = head_dim,
                            .dst_stride = head_dim}));

        require(copy(

            tg, copy_extent{.src = v_full,
                            .dst = blk.v_state,
                            .rows = prefix,
                            .row_elems = head_dim,
                            .src_off = (head * total_kv + frames) * head_dim,
                            .dst_off = head * prefix * head_dim,
                            .src_stride = head_dim,
                            .dst_stride = head_dim}));
    }

    require(merge_heads(tg, head_repack_extent{.src = attn,
                                               .dst = q,
                                               .seq = frames,
                                               .head_dim = head_dim,
                                               .heads = n_head}));

    require(matmul(tg, matmul_extent{.x = q,
                                     .weights = blk.o.weight,
                                     .wt = blk.o.type,
                                     .rows = frames,
                                     .in_dim = hidden,
                                     .out_dim = n_embd,
                                     .row_offset = 0,
                                     .out = proj}));

    scale(tg, scale_request{.x = proj,
                            .weight = blk.ls1,
                            .out = scaled,
                            .rows = frames,
                            .dim = n_embd});

    add(tg, add_request{.a = dev.x[*current],
                        .a_off = 0,
                        .b = scaled,
                        .b_off = 0,
                        .out = dev.x[1u - *current],
                        .out_off = 0,
                        .count = frames * n_embd});

    *current = 1u - *current;

    require(rms_norm(tg, rms_norm_extent{.x = dev.x[*current],
                                         .weight = blk.ln2,
                                         .out = h,
                                         .rows = frames,
                                         .dim = n_embd,
                                         .eps = cw.transformer_eps,
                                         .src_off = 0}));

    require(matmul(tg, matmul_extent{.x = h,
                                     .weights = blk.gate.weight,
                                     .wt = blk.gate.type,
                                     .rows = frames,
                                     .in_dim = n_embd,
                                     .out_dim = n_ffn,
                                     .row_offset = 0,
                                     .out = gate}));

    require(matmul(tg, matmul_extent{.x = h,
                                     .weights = blk.up.weight,
                                     .wt = blk.up.type,
                                     .rows = frames,
                                     .in_dim = n_embd,
                                     .out_dim = n_ffn,
                                     .row_offset = 0,
                                     .out = up}));

    require(swiglu(
        tg, swiglu_extent{
                .gate = gate, .up = up, .out = ffn, .count = frames * n_ffn}));

    require(matmul(tg, matmul_extent{.x = ffn,
                                     .weights = blk.down.weight,
                                     .wt = blk.down.type,
                                     .rows = frames,
                                     .in_dim = n_ffn,
                                     .out_dim = n_embd,
                                     .row_offset = 0,
                                     .out = down}));

    scale(tg, scale_request{.x = down,
                            .weight = blk.ls2,
                            .out = scaled,
                            .rows = frames,
                            .dim = n_embd});

    add(tg, add_request{.a = dev.x[*current],
                        .a_off = 0,
                        .b = scaled,
                        .b_off = 0,
                        .out = dev.x[1u - *current],
                        .out_off = 0,
                        .count = frames * n_embd});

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

    require(matmul(tg, matmul_extent{.x = sem_dev,
                                     .weights = dev.quant_first.weight,
                                     .wt = dev.quant_first.type,
                                     .rows = frames,
                                     .in_dim = qd,
                                     .out_dim = n_embd,
                                     .row_offset = 0,
                                     .out = hidden}));

    require(matmul(tg, matmul_extent{.x = acc_dev,
                                     .weights = dev.quant_rest.weight,
                                     .wt = dev.quant_rest.type,
                                     .rows = frames,
                                     .in_dim = qd,
                                     .out_dim = n_embd,
                                     .row_offset = 0,
                                     .out = ac}));

    add(tg, add_request{.a = hidden,
                        .a_off = 0,
                        .b = ac,
                        .b_off = 0,
                        .out = combined,
                        .out_off = 0,
                        .count = frames * n_embd});

    conv_causal(tg, dev.pre_conv,

                conv_causal_request{.state = dev.pre_conv_state,
                                    .state_frames = 2u,
                                    .src = combined,
                                    .frames = frames,
                                    .in_channels = n_embd,
                                    .out_channels = ch,
                                    .kernel = 3u,
                                    .dilation = 1u,
                                    .group_count = 1u,
                                    .out = x});

    require(matmul(tg, matmul_extent{.x = x,
                                     .weights = dev.transformer_in.weight,
                                     .wt = dev.transformer_in.type,
                                     .rows = frames,
                                     .in_dim = ch,
                                     .out_dim = n_embd,
                                     .row_offset = 0,
                                     .out = cur}));

    bias(tg, bias_request{.x = cur,
                          .x_off = 0,
                          .bias = dev.transformer_in.bias,
                          .bias_off = 0,
                          .out = dev.x[0],
                          .out_off = 0,
                          .rows = frames,
                          .dim = n_embd});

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

        transformer_forward(cw, tg, dev, dev.transformer[l], &current,
                            transformer_scan{.frames = frames, .base = base});

        drain();
    }

    dev.transformer_pos = base + static_cast<float>(frames);

    device.arena_reset(gpu::buffer_owner::Speech);
    const gpu::buffer_id final = alloc(tg, frames * n_embd);
    const gpu::buffer_id dec_tmp = alloc(tg, frames * ch);

    require(rms_norm(tg, rms_norm_extent{.x = dev.x[current],
                                         .weight = dev.output_norm,
                                         .out = final,
                                         .rows = frames,
                                         .dim = n_embd,
                                         .eps = cw.transformer_eps,
                                         .src_off = 0}));

    require(matmul(tg, matmul_extent{.x = final,
                                     .weights = dev.transformer_out.weight,
                                     .wt = dev.transformer_out.type,
                                     .rows = frames,
                                     .in_dim = n_embd,
                                     .out_dim = ch,
                                     .row_offset = 0,
                                     .out = dec_tmp}));

    bias(tg, bias_request{.x = dec_tmp,
                          .x_off = 0,
                          .bias = dev.transformer_out.bias,
                          .bias_off = 0,
                          .out = dev.dec,
                          .out_off = 0,
                          .rows = frames,
                          .dim = ch});

    drain();

    const std::uint32_t chunk = chunk_count;

    for (std::uint32_t off = 0; off < sample_frames; off += chunk) {
        device.arena_reset(gpu::buffer_owner::Speech);
        std::uint32_t cur_frames = std::min(chunk, sample_frames - off);
        gpu::buffer_id src = alloc(tg, cur_frames * ch);

        require(copy(tg, copy_extent{.src = dev.dec,
                                     .dst = src,
                                     .rows = cur_frames,
                                     .row_elems = ch,
                                     .src_off = off * ch,
                                     .dst_off = 0,
                                     .src_stride = ch,
                                     .dst_stride = ch}));

        for (int i = 0; i < cw.up_n_block; ++i) {
            const std::uint32_t out_frames = cur_frames * 2u;
            const gpu::buffer_id biased = alloc(tg, out_frames * ch);
            const gpu::buffer_id next = alloc(tg, out_frames * ch);

            conv_transpose(tg, dev.up[i].conv,

                           conv_transpose_request{.src = src,
                                                  .frames = cur_frames,
                                                  .in_channels = ch,
                                                  .out_channels = ch,
                                                  .kernel = 2u,
                                                  .stride = 2u,
                                                  .tail = 0,
                                                  .stage = 0,
                                                  .out = biased});

            convnext(tg, dev.up[i], biased, out_frames, next);
            src = next;
            cur_frames = out_frames;
        }

        drain();

        std::uint32_t at = 0;
        std::uint32_t at_channels = entry_channels;

        conv_causal(tg, dev.dac_entry,

                    conv_causal_request{.state = dev.dac_entry_state,
                                        .state_frames = 6u,
                                        .src = src,
                                        .frames = cur_frames,
                                        .in_channels = ch,
                                        .out_channels = entry_channels,
                                        .kernel = 7u,
                                        .dilation = 1u,
                                        .group_count = 1u,
                                        .out = dev.stage[0]});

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

            snake(tg, snake_request{.x = dev.stage[at],
                                    .alpha = block.act_alpha,
                                    .beta = block.act_beta,
                                    .out = act,
                                    .rows = cur_frames,
                                    .dim = at_channels});

            conv_transpose(tg, block.conv,

                           conv_transpose_request{.src = act,
                                                  .frames = cur_frames,
                                                  .in_channels = at_channels,
                                                  .out_channels = out_channels,
                                                  .kernel = kernel,
                                                  .stride = stride,
                                                  .tail = block.tail,
                                                  .stage = dev.stage[1u - at],
                                                  .out = dev.stage[at]});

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

                snake(tg, snake_request{.x = dev.stage[at],
                                        .alpha = res.act1_alpha,
                                        .beta = res.act1_beta,
                                        .out = t0,
                                        .rows = cur_frames,
                                        .dim = out_channels});

                conv_causal(tg, res.conv1,

                            conv_causal_request{.state = res.state,
                                                .state_frames = 6u * dilation,
                                                .src = t0,
                                                .frames = cur_frames,
                                                .in_channels = out_channels,
                                                .out_channels = out_channels,
                                                .kernel = 7u,
                                                .dilation = dilation,
                                                .group_count = 1u,
                                                .out = t1});

                snake(tg, snake_request{.x = t1,
                                        .alpha = res.act2_alpha,
                                        .beta = res.act2_beta,
                                        .out = t0,
                                        .rows = cur_frames,
                                        .dim = out_channels});

                conv_causal(tg, res.conv2,

                            conv_causal_request{.state = 0,
                                                .state_frames = 0u,
                                                .src = t0,
                                                .frames = cur_frames,
                                                .in_channels = out_channels,
                                                .out_channels = out_channels,
                                                .kernel = 1u,
                                                .dilation = 1u,
                                                .group_count = 1u,
                                                .out = t1});

                add(tg, add_request{.a = dev.stage[at],
                                    .a_off = 0,
                                    .b = t1,
                                    .b_off = 0,
                                    .out = dev.stage[1u - at],
                                    .out_off = 0,
                                    .count = cur_frames * out_channels});

                at = 1u - at;
                device.arena_reset(gpu::buffer_owner::Speech);
            }

            drain();
        }

        const gpu::buffer_id post = alloc(tg, cur_frames * at_channels);
        const gpu::buffer_id samples = alloc(tg, cur_frames);

        snake(tg, snake_request{.x = dev.stage[at],
                                .alpha = dev.post_alpha,
                                .beta = dev.post_beta,
                                .out = post,
                                .rows = cur_frames,
                                .dim = at_channels});

        conv_causal(tg, dev.post_conv,

                    conv_causal_request{.state = dev.post_state,
                                        .state_frames = 6u,
                                        .src = post,
                                        .frames = cur_frames,
                                        .in_channels = at_channels,
                                        .out_channels = 1u,
                                        .kernel = 7u,
                                        .dilation = 1u,
                                        .group_count = 1u,
                                        .out = samples});

        clamp(tg, inplace_extent{.x = samples, .count = cur_frames},
              clamp_range{.lo = -1.0f, .hi = 1.0f});

        require(copy(tg, copy_extent{.src = samples,
                                     .dst = dev.pcm,
                                     .rows = 1,
                                     .row_elems = cur_frames,
                                     .src_off = 0,
                                     .dst_off = off * samples_per_frame,
                                     .src_stride = cur_frames,
                                     .dst_stride = cur_frames}));

        drain();
    }

    device.arena_reset(gpu::buffer_owner::Speech);

    device.buffer_download(dev.pcm, out_pcm,
                           static_cast<std::size_t>(sample_frames) *
                               samples_per_frame * sizeof(float),
                           0);
}
} // namespace manotete::inference::tts
