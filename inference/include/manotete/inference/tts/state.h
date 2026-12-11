#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "manotete/inference/model/gguf.h"
#include "manotete/inference/model/weights.h"
#include "manotete/inference/ops/attention.h"
#include "manotete/inference/ops/conv1d.h"
#include "manotete/inference/ops/matmul.h"
#include "manotete/inference/ops/rope.h"
#include "manotete/inference/ops/tensor.h"
#include "manotete/inference/ops/weights.h"
#include "manotete/inference/text/tokenizer.h"
#include "manotete/inference/tts/gpu_pipeline.h"
#include "manotete/inference/tts/synthesizer.h"
#include "manotete/inference/tts/weights.h"

namespace manotete::inference::tts {
using model::float_load;
using model::weight_destroy;
using model::weight_load;
using ops::weight_row;
using ops::weight_row_offset;

inline constexpr int codebooks = 16;
inline constexpr int n_acoustic = 15;
inline constexpr int window_frames = 72;
inline constexpr int pcm_sample_rate = 24000;
inline constexpr int n_mel = 128;
inline constexpr int n_fft = 1024;
inline constexpr int hop = 256;
inline constexpr int max_frames = 512;
inline constexpr int kv_capacity = 768;
inline constexpr std::size_t arena_bytes = 64u << 20u;
inline constexpr int spk_dim = 1024;
inline constexpr int prompt_batch = 128;
inline constexpr int prompt_head_rows = 8;
inline constexpr int samples_per_frame = 1920;
inline constexpr int stream_chunk_frames = 8;
inline constexpr int penalty_window = 64;

/** Leading prompt rows fixed by language and speaker alone. */
int prompt_prefix_rows(const float *speaker_embd);

/** Internal data block, not a class: host buffers reused across the frames of
    one utterance; each is grown with `fit` and never shrinks while the model
    stays loaded. */
struct host_pool {
    std::vector<float> vocab;
    std::vector<float> code_vocab;
    std::vector<float> work;
    std::vector<float> scan;
    std::vector<float> probs;
    std::vector<float> h_state;
    std::vector<float> feedback;
    std::vector<float> pad_row;
    std::vector<float> x;
    std::vector<float> out;
    std::vector<float> code0;
    std::vector<std::int32_t> candidates;
    std::vector<std::int32_t> codes;
    std::vector<std::int32_t> group;
};

/** Grows `buffer` to `count` elements, keeping any content already there. */
template <typename T> void fit(std::vector<T> &buffer, std::size_t count) {
    if (buffer.size() < count) {
        buffer.resize(count);
    }
}

/** Scratch memory and device pipeline shared by the host-side passes. */
struct runtime {
    ops::arena *scratch;
    pipeline *gpu;
    host_pool *host;
    prompt_cache *prefix;
};

/** Loads the backbone archive into the backbone struct. */
void backbone_load(backbone &bb, sampling_config &sampling, const char *path);

void block_destroy(model::transformer_block &layer);

void backbone_destroy(backbone &bb);

void backbone_reset(backbone &bb, runtime &execution);

/** Computes the vocabulary logits of an already normalized hidden state. */
int backbone_logits(backbone &bb, runtime &execution, const float *h_state,
                    float *logits);

/** Loads the mmproj archive holding the predictor, decoder and speaker encoder.
 */
void mmproj_load(const backbone &bb, predictor &pred, decoder &weights,
                 speaker_encoder &spk, token_map &tokens, const char *path);

/** Bundled so a prompt's text and language tag cannot be exchanged. */
struct prompt_text {
    const char *text;
    const char *language;
};

/** Builds the prompt embedding rows for one utterance. */
int backbone_build_prompt(const backbone &bb, const token_map &tokens,
                          const prompt_text &script, const float *speaker_embd,
                          float **out_rows);

/** Runs the backbone over prompt_rows, writes last position logits and leaves
 * the generation position past the prompt. */
int backbone_prefill(backbone &bb, runtime &execution, const float *prompt_rows,
                     int row_count, int prefix_rows, float *h_state,
                     float *logits);

/** Runs the backbone over one embedding row at the current position. */
int backbone_decode(backbone &bb, runtime &execution, const float *embd,
                    float *h_state, float *logits);

/** Runs the full prompt forward pass without sampling; test helper. */
int backbone_prompt_logits(backbone &bb, runtime &execution,
                           const token_map &tokens, const char *text,
                           const char *language, const float *speaker_embd,
                           float *logits);

/** The seed code and rng seed of one frame; int and uint32 convert into
    each other, so a swapped call must be caught at the signature. */
struct predictor_seed {
    int code0;
    std::uint32_t seed;
};

/** Runs the code predictor for one frame; codes holds 16 entries. */
int predictor_step(predictor &pred, runtime &execution, const float *h_state,
                   predictor_seed start, std::int32_t *codes, float *feedback);

void predictor_reset(predictor &pred, runtime &execution);

/** Encodes 24 hz samples into a speaker voice print. */
int speaker_encoder_run(speaker_encoder &voice, ops::arena &scratch,
                        const float *samples, int sample_count,
                        float *out_embd);

/** Parses a RIFF/WAVE PCM16 mono buffer and resamples it to 24 hz. */
int audio_load(const void *data, std::size_t size, float **out_samples,
               int *out_count);

/** Frees a buffer returned by audio_load. */
void audio_free(float *samples);

void code2wav_reset(decoder &weights, persistence &state, runtime &execution);

/** Decodes group major codes[g][t] for t in [0, frame_count) into PCM. */
int code2wav_decode(decoder &weights, persistence &state, runtime &execution,
                    const std::int32_t *codes_group_major, int frame_count,
                    float *out_pcm, bool report_digest = true);

/** Reports the waveform digest of a fully decoded utterance when the parity
    switch is on. */
void code2wav_report_digest(const std::int32_t *codes_group_major,
                            int frame_count, const float *pcm);
} // namespace manotete::inference::tts
