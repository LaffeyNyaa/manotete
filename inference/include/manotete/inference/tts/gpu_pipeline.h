#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "manotete/inference/gpu/device.h"
#include "manotete/inference/ops/tensor.h"
#include "manotete/inference/tts/prompt_cache.h"
#include "manotete/inference/tts/weights.h"

namespace manotete::inference::tts {
/** One backbone or predictor block resident on the device. */
struct layer {
    gpu::buffer_id attn_norm = 0;
    gpu::buffer_id attn_q = 0;
    gpu::buffer_id attn_k = 0;
    gpu::buffer_id attn_v = 0;
    gpu::buffer_id attn_output = 0;
    gpu::buffer_id attn_q_norm = 0;
    gpu::buffer_id attn_k_norm = 0;
    gpu::buffer_id ffn_norm = 0;
    gpu::buffer_id ffn_gate = 0;
    gpu::buffer_id ffn_up = 0;
    gpu::buffer_id ffn_down = 0;
    gpu::buffer_id k_cache = 0;
    gpu::buffer_id v_cache = 0;
    ops::weight_type attn_q_type = ops::weight_type::F32;
    ops::weight_type attn_k_type = ops::weight_type::F32;
    ops::weight_type attn_v_type = ops::weight_type::F32;
    ops::weight_type attn_output_type = ops::weight_type::F32;
    ops::weight_type ffn_gate_type = ops::weight_type::F32;
    ops::weight_type ffn_up_type = ops::weight_type::F32;
    ops::weight_type ffn_down_type = ops::weight_type::F32;
};

struct code2wav_decoder;

/**
 * Host buffers one backbone forward writes into. Bundled because both are plain
 * `float *` rows of the same width, and a batch that only needs the hidden
 * state keeps `logits` null.
 */
struct forward_outputs {
    float *out_state;
    float *logits;
};

/**
 * Device residency of the speech pipeline. The device is borrowed and must
 * outlive this object.
 */
struct pipeline {
    pipeline();
    ~pipeline();

    pipeline(const pipeline &) = delete;
    pipeline &operator=(const pipeline &) = delete;

    gpu::device *device = nullptr;
    std::vector<layer> backbone_blocks;
    std::vector<layer> predictor_blocks;
    gpu::buffer_id output_norm = 0;
    gpu::buffer_id output = 0;
    gpu::buffer_id predictor_head = 0;
    gpu::buffer_id predictor_code_norm = 0;
    ops::weight_type output_type = ops::weight_type::F32;
    ops::weight_type predictor_head_type = ops::weight_type::F32;
    gpu::buffer_id positions = 0;
    gpu::buffer_id x[2] = {0, 0};

    /** Hidden state the last predictor row left on the device. */
    gpu::buffer_id predictor_state = 0;

    int backbone_n_kv = 0;
    int predictor_n_kv = 0;
    float backbone_rope_scale = 1.0F;
    float predictor_rope_scale = 1.0F;
    std::unique_ptr<code2wav_decoder> waveform;
};

int gpu_backbone_forward(const backbone &bb, pipeline &tg, const float *rows,
                         int seq, const std::int32_t *positions,
                         const forward_outputs &out);

/**
 * Runs prefill over the prompt rows, reusing the cached key value prefix when
 * the leading `prefix_rows` embedding rows match a previous utterance.
 */
int gpu_backbone_prefill(backbone &bb, pipeline &tg, prompt_cache &cache,
                         const float *rows, int row_count, int prefix_rows,
                         float *out_state, float *logits);

int gpu_backbone_logits(const backbone &bb, pipeline &tg, const float *h_state,
                        float *logits);

void gpu_backbone_reset(pipeline &tg);
void gpu_predictor_reset(pipeline &tg);

/**
 * Runs one predictor row over `x`. A null `out` keeps the hidden state on the
 * device for gpu_predictor_head instead of copying it back.
 */
int gpu_predictor_row(const predictor &pred, pipeline &tg, const float *x,
                      int position, float *out);

/** Normalises the device-resident hidden state and reads back one codebook. */
int gpu_predictor_head(const predictor &pred, pipeline &tg, int step_index,
                       float *logits);

/**
 * One strided 2D device transfer. Every dispatch argument here is a plain
 * 32 bit count or buffer handle, so the shape is bundled into named fields: a
 * mis-ordered copy of rows against offsets stops being expressible.
 */
struct copy_extent {
    gpu::buffer_id src;
    gpu::buffer_id dst;
    std::uint32_t rows;
    std::uint32_t row_elems;
    std::uint32_t src_off;
    std::uint32_t dst_off;
    std::uint32_t src_stride;
    std::uint32_t dst_stride;
};

/** Source, scale vector and destination of one RMS norm pass. */
struct rms_norm_extent {
    gpu::buffer_id x;
    gpu::buffer_id weight;
    gpu::buffer_id out;
    std::uint32_t rows;
    std::uint32_t dim;
    float eps;
    std::uint32_t src_off;
};

/** One row block of `x` multiplied by one packed weight matrix. */
struct matmul_extent {
    gpu::buffer_id x;
    gpu::buffer_id weights;
    ops::weight_type wt;
    std::uint32_t rows;
    std::uint32_t in_dim;
    std::uint32_t out_dim;
    std::uint32_t row_offset;
    gpu::buffer_id out;
};

/** Shared layout of the two head repacks: split_heads forwards, merge_heads
    runs the same geometry backwards, so both name the same five values. */
struct head_repack_extent {
    gpu::buffer_id src;
    gpu::buffer_id dst;
    std::uint32_t seq;
    std::uint32_t head_dim;
    std::uint32_t heads;
};

/** Rows of heads rotated by the positions already uploaded. */
struct rope_extent {
    gpu::buffer_id x;
    std::uint32_t rows;
    std::uint32_t head_dim;
    std::uint32_t heads;
    float theta_scale;
};

/** New key/value rows plus the cache window they are appended into. */
struct kv_append_extent {
    gpu::buffer_id k;
    gpu::buffer_id v;
    gpu::buffer_id k_cache;
    gpu::buffer_id v_cache;
    std::uint32_t seq;
    std::uint32_t head_dim;
    std::uint32_t kv_heads;
    std::uint32_t n_kv;
    std::uint32_t max_seq;
};

/** One attention read over the shared cache window. */
struct attention_extent {
    gpu::buffer_id q;
    gpu::buffer_id k_cache;
    gpu::buffer_id v_cache;
    gpu::buffer_id out;
    std::uint32_t seq;
    std::uint32_t head_dim;
    std::uint32_t heads;
    std::uint32_t kv_heads;
    std::uint32_t n_kv;
    std::uint32_t max_seq;
};

/** Elementwise sum of two equally long device slices. */
struct add_extent {
    gpu::buffer_id a;
    gpu::buffer_id b;
    gpu::buffer_id out;
    std::uint32_t count;
};

/** Elementwise SwiGLU of the two FFN halves. */
struct swiglu_extent {
    gpu::buffer_id gate;
    gpu::buffer_id up;
    gpu::buffer_id out;
    std::uint32_t count;
};

bool copy(pipeline &tg, const copy_extent &region);

bool rms_norm(pipeline &tg, const rms_norm_extent &norm);

bool matmul(pipeline &tg, const matmul_extent &product);

bool split_heads(pipeline &tg, const head_repack_extent &repack);

bool merge_heads(pipeline &tg, const head_repack_extent &repack);

bool rope(pipeline &tg, const rope_extent &spec);

bool kv_append(pipeline &tg, const kv_append_extent &append);

bool attention(pipeline &tg, const attention_extent &attn);

bool add(pipeline &tg, const add_extent &terms);

bool swiglu(pipeline &tg, const swiglu_extent &terms);

/** Device bytes needed by the backbone, predictor and waveform decoder. */
std::size_t required_bytes(const backbone &bb, const predictor &pred,
                           const decoder &cw);

/** Releases every device buffer of the pipeline. */
void detach(pipeline *&gpu);

/** Uploads as many weights as fit into the byte budget. */
bool attach(pipeline *&gpu, gpu::device &device, const backbone &bb,
            const predictor &pred, const decoder &cw, std::size_t budget_bytes);

/** Device bytes needed by the waveform decoder, including its arena. */
std::size_t gpu_code2wav_required_bytes(const decoder &cw);

/** Uploads the waveform decoder weights and allocates its device buffers. */
bool gpu_code2wav_attach(const decoder &cw, pipeline &tg);

void gpu_code2wav_release(pipeline &tg);

/** Clears the device decoder state between utterances; throws when the device
    rejects the clear, so a stale state never reaches decoding. */
void gpu_code2wav_reset(const decoder &cw, pipeline &tg);

/** Decodes group major code frames into PCM on the device. */
int gpu_code2wav_decode(const decoder &cw, pipeline &tg,
                        const std::int32_t *codes_group_major, int frame_count,
                        float *out_pcm);
} // namespace manotete::inference::tts
