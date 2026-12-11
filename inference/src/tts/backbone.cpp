#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>

#include "manotete/inference/tts/gpu_pipeline.h"
#include "manotete/inference/tts/state.h"

namespace manotete::inference::tts {
using model::transformer_block;
using ops::packed_weight;

namespace {
constexpr const char *prompt_prefix = "<|im_start|>assistant\n";
constexpr const char *prompt_suffix = "<|im_end|>\n<|im_start|>assistant\n";

void token_row(const backbone &bb, std::int32_t token, float *row) {
    weight_row(bb.token_embd, static_cast<std::uint64_t>(bb.n_embd),
               static_cast<std::uint64_t>(token), row);
}

void token_rows_sum(const backbone &bb, std::int32_t a, std::int32_t b,
                    float *row, float *scratch) {
    const int n_embd = bb.n_embd;

    weight_row(bb.token_embd, static_cast<std::uint64_t>(n_embd),
               static_cast<std::uint64_t>(a), row);

    weight_row(bb.token_embd, static_cast<std::uint64_t>(n_embd),
               static_cast<std::uint64_t>(b), scratch);

    ops::add(row, scratch, n_embd, row);
}

constexpr struct {
    const char *code;
    std::int32_t token_map::*token;
} language_tokens[] = {
    {"zh", &token_map::lang_chinese}, {"en", &token_map::lang_english},
    {"fr", &token_map::lang_french},  {"de", &token_map::lang_german},
    {"it", &token_map::lang_italian}, {"ja", &token_map::lang_japanese},
    {"ko", &token_map::lang_korean},  {"pt", &token_map::lang_portuguese},
    {"ru", &token_map::lang_russian}, {"es", &token_map::lang_spanish},
};

std::int32_t language_token(const token_map &tokens, const char *language) {
    if (language != nullptr && language[0] != '\0') {
        for (const auto &entry : language_tokens) {
            if (std::strcmp(language, entry.code) == 0) {
                return tokens.*(entry.token);
            }
        }
    }

    return tokens.lang_english;
}

int backbone_linear(runtime &execution, const float *x,
                    const packed_weight &weight, int seq, int in_dim,
                    int out_dim, float *out) {
    if (seq > 1) {
        return ops::linear_f16(x, weight.data, weight.type, seq, in_dim,
                               out_dim, out, *execution.scratch);
    }

    return ops::linear_f32(x, weight.data, weight.type, seq, in_dim, out_dim,
                           out, *execution.scratch);
}

int backbone_forward(backbone &bb, runtime &execution, const float *rows,
                     int seq, const std::int32_t *positions, float *out_state,
                     float *logits) {
    if (execution.gpu != nullptr) {
        return gpu_backbone_forward(
            bb, *execution.gpu, rows, seq, positions,
            forward_outputs{.out_state = out_state, .logits = logits});
    }

    const int n_embd = bb.n_embd;
    const int n_head = bb.n_head;
    const int n_head_kv = bb.n_head_kv;
    const int head_dim = bb.head_dim;

    std::vector<float> x(static_cast<std::size_t>(seq) *
                         static_cast<std::size_t>(n_embd));

    std::memcpy(x.data(), rows,
                static_cast<std::size_t>(seq) *
                    static_cast<std::size_t>(n_embd) * sizeof(float));

    int result = 0;
    ops::arena &memory = *execution.scratch;

    for (int l = 0; l < bb.n_layer && result == 0; ++l) {
        transformer_block &layer = bb.layers[l];
        memory.reset();

        auto *h = static_cast<float *>(
            memory.alloc(static_cast<std::size_t>(seq) *
                         static_cast<std::size_t>(n_embd) * sizeof(float)));

        auto *q = static_cast<float *>(memory.alloc(
            static_cast<std::size_t>(seq) * static_cast<std::size_t>(n_head) *
            static_cast<std::size_t>(head_dim) * sizeof(float)));

        auto *qh = static_cast<float *>(memory.alloc(
            static_cast<std::size_t>(seq) * static_cast<std::size_t>(n_head) *
            static_cast<std::size_t>(head_dim) * sizeof(float)));

        auto *k = static_cast<float *>(
            memory.alloc(static_cast<std::size_t>(seq) *
                         static_cast<std::size_t>(n_head_kv) *
                         static_cast<std::size_t>(head_dim) * sizeof(float)));

        auto *kh = static_cast<float *>(
            memory.alloc(static_cast<std::size_t>(seq) *
                         static_cast<std::size_t>(n_head_kv) *
                         static_cast<std::size_t>(head_dim) * sizeof(float)));

        auto *v = static_cast<float *>(
            memory.alloc(static_cast<std::size_t>(seq) *
                         static_cast<std::size_t>(n_head_kv) *
                         static_cast<std::size_t>(head_dim) * sizeof(float)));

        auto *vh = static_cast<float *>(
            memory.alloc(static_cast<std::size_t>(seq) *
                         static_cast<std::size_t>(n_head_kv) *
                         static_cast<std::size_t>(head_dim) * sizeof(float)));

        auto *attn = static_cast<float *>(memory.alloc(
            static_cast<std::size_t>(seq) * static_cast<std::size_t>(n_head) *
            static_cast<std::size_t>(head_dim) * sizeof(float)));

        auto *merged = static_cast<float *>(memory.alloc(
            static_cast<std::size_t>(seq) * static_cast<std::size_t>(n_head) *
            static_cast<std::size_t>(head_dim) * sizeof(float)));

        auto *proj = static_cast<float *>(
            memory.alloc(static_cast<std::size_t>(seq) *
                         static_cast<std::size_t>(n_embd) * sizeof(float)));

        auto *gate = static_cast<float *>(
            memory.alloc(static_cast<std::size_t>(seq) *
                         static_cast<std::size_t>(bb.n_ff) * sizeof(float)));

        auto *up = static_cast<float *>(
            memory.alloc(static_cast<std::size_t>(seq) *
                         static_cast<std::size_t>(bb.n_ff) * sizeof(float)));

        auto *ffn = static_cast<float *>(
            memory.alloc(static_cast<std::size_t>(seq) *
                         static_cast<std::size_t>(bb.n_ff) * sizeof(float)));

        ops::rms_norm(
            ops::rms_norm_inputs{
                .x = x.data(),
                .weight = static_cast<const float *>(layer.attn_norm.data)},

            ops::norm_shape{.rows = seq, .dim = n_embd, .eps = bb.eps}, h);

        if (backbone_linear(execution, h, layer.attn_q, seq, n_embd,
                            n_head * head_dim, q) != 0) {
            result = -1;
            break;
        }

        ops::split_heads(q,

                         ops::head_layout{.seq = seq,
                                          .n_head = n_head,
                                          .head_dim = head_dim},

                         qh);

        ops::rms_norm(
            ops::rms_norm_inputs{.x = qh, .weight = layer.attn_q_norm.get()},

            ops::norm_shape{
                .rows = n_head * seq, .dim = head_dim, .eps = bb.eps},

            qh);

        if (ops::rope_1d(qh, positions, n_head, seq, head_dim, bb.rope_base,
                         memory) != 0) {
            result = -1;
            break;
        }

        if (backbone_linear(execution, h, layer.attn_k, seq, n_embd,
                            n_head_kv * head_dim, k) != 0) {
            result = -1;
            break;
        }

        ops::split_heads(k,

                         ops::head_layout{.seq = seq,
                                          .n_head = n_head_kv,
                                          .head_dim = head_dim},

                         kh);

        ops::rms_norm(
            ops::rms_norm_inputs{.x = kh, .weight = layer.attn_k_norm.get()},

            ops::norm_shape{
                .rows = n_head_kv * seq, .dim = head_dim, .eps = bb.eps},

            kh);

        if (ops::rope_1d(kh, positions, n_head_kv, seq, head_dim, bb.rope_base,
                         memory) != 0) {
            result = -1;
            break;
        }

        if (backbone_linear(execution, h, layer.attn_v, seq, n_embd,
                            n_head_kv * head_dim, v) != 0) {
            result = -1;
            break;
        }

        ops::split_heads(v,

                         ops::head_layout{.seq = seq,
                                          .n_head = n_head_kv,
                                          .head_dim = head_dim},

                         vh);

        if (bb.kv[l].append(kh, vh, seq) != 0) {
            result = -1;
            break;
        }

        if (ops::attention_kv_fa(bb.kv[l], qh, n_head, seq, attn, memory) !=
            0) {
            result = -1;
            break;
        }

        ops::merge_heads(attn,

                         ops::head_layout{.seq = seq,
                                          .n_head = n_head,
                                          .head_dim = head_dim},

                         merged);

        if (backbone_linear(execution, merged, layer.attn_output, seq,
                            n_head * head_dim, n_embd, proj) != 0) {
            result = -1;
            break;
        }

        ops::add(x.data(), proj, seq * n_embd, x.data());

        ops::rms_norm(
            ops::rms_norm_inputs{
                .x = x.data(),
                .weight = static_cast<const float *>(layer.ffn_norm.data)},

            ops::norm_shape{.rows = seq, .dim = n_embd, .eps = bb.eps}, h);

        if (backbone_linear(execution, h, layer.ffn_gate, seq, n_embd, bb.n_ff,
                            gate) != 0) {
            result = -1;
            break;
        }

        if (backbone_linear(execution, h, layer.ffn_up, seq, n_embd, bb.n_ff,
                            up) != 0) {
            result = -1;
            break;
        }

        ops::swiglu(ops::swiglu_inputs{.gate = gate, .up = up}, seq * bb.n_ff,
                    ffn);

        if (backbone_linear(execution, ffn, layer.ffn_down, seq, bb.n_ff,
                            n_embd, proj) != 0) {
            result = -1;
            break;
        }

        ops::add(x.data(), proj, seq * n_embd, x.data());
    }

    if (result == 0) {
        ops::rms_norm(
            ops::rms_norm_inputs{
                .x = x.data() + static_cast<std::size_t>(seq - 1) *
                                    static_cast<std::size_t>(n_embd),
                .weight = static_cast<const float *>(bb.output_norm.data)},

            ops::norm_shape{.rows = 1, .dim = n_embd, .eps = bb.eps},
            out_state);

        if (logits != nullptr) {
            const int n_logits = bb.vocab - bb.logits_base;

            auto *head = static_cast<float *>(memory.alloc(
                static_cast<std::size_t>(n_logits) * sizeof(float)));

            if (backbone_linear(execution, out_state, bb.output, 1, n_embd,
                                n_logits, head) != 0) {
                result = -1;
            } else {
                ops::fill(logits, ops::fill_request{.value = -INFINITY,
                                                    .count = bb.vocab});

                std::memcpy(logits + bb.logits_base, head,
                            static_cast<std::size_t>(n_logits) * sizeof(float));
            }
        }
    }

    memory.reset();
    return result;
}
} // namespace

int backbone_build_prompt(const backbone &bb, const token_map &tokens,
                          const prompt_text &script, const float *speaker_embd,
                          float **out_rows) {
    const int n_embd = bb.n_embd;
    const std::int32_t lang_token = language_token(tokens, script.language);

    if (lang_token <= 0) {
        return -1;
    }

    const std::string full =
        std::string(prompt_prefix) + script.text + prompt_suffix;

    const std::vector<std::uint32_t> ids =
        bb.tokenizer->encode(full, true, false);

    if (ids.size() < 8) {
        return -1;
    }

    const int speaker_rows = speaker_embd != nullptr ? 1 : 0;
    const int text_rows = static_cast<int>(ids.size()) - 8;
    const int row_count = prompt_head_rows + speaker_rows + text_rows + 2;

    auto rows = std::make_unique_for_overwrite<float[]>(
        static_cast<std::size_t>(row_count) * static_cast<std::size_t>(n_embd));

    float *cursor = rows.get();

    auto scratch = std::make_unique_for_overwrite<float[]>(
        static_cast<std::size_t>(n_embd));

    for (int i = 0; i < 3; ++i) {
        token_row(bb, static_cast<std::int32_t>(ids[i]), cursor);
        cursor += n_embd;
    }

    token_rows_sum(bb, tokens.tts_pad, tokens.codec_think, cursor,
                   scratch.get());

    cursor += n_embd;

    token_rows_sum(bb, tokens.tts_pad, tokens.codec_think_bos, cursor,
                   scratch.get());

    cursor += n_embd;
    token_rows_sum(bb, tokens.tts_pad, lang_token, cursor, scratch.get());
    cursor += n_embd;

    token_rows_sum(bb, tokens.tts_pad, tokens.codec_think_eos, cursor,
                   scratch.get());

    cursor += n_embd;

    if (speaker_embd != nullptr) {
        token_row(bb, tokens.tts_pad, cursor);
        ops::add(cursor, speaker_embd, n_embd, cursor);
        cursor += n_embd;
    }

    token_rows_sum(bb, tokens.tts_bos, tokens.codec_pad, cursor, scratch.get());
    cursor += n_embd;

    for (std::size_t i = 3; i + 5 < ids.size(); ++i) {
        token_rows_sum(bb, static_cast<std::int32_t>(ids[i]), tokens.codec_pad,
                       cursor, scratch.get());

        cursor += n_embd;
    }

    token_rows_sum(bb, tokens.tts_eos, tokens.codec_pad, cursor, scratch.get());
    cursor += n_embd;
    token_rows_sum(bb, tokens.tts_pad, tokens.codec_bos, cursor, scratch.get());
    scratch.reset();
    *out_rows = rows.release();
    return row_count;
}

void backbone_reset(backbone &bb, runtime &execution) {
    if (execution.gpu != nullptr) {
        gpu_backbone_reset(*execution.gpu);
    }

    for (int l = 0; l < bb.n_layer; ++l) {
        bb.kv[l].set_n_kv(0);
    }

    bb.pos = 0;
    execution.scratch->reset();
}

int backbone_logits(backbone &bb, runtime &execution, const float *h_state,
                    float *logits) {
    if (execution.gpu != nullptr) {
        return gpu_backbone_logits(bb, *execution.gpu, h_state, logits);
    }

    ops::arena &memory = *execution.scratch;
    const int n_logits = bb.vocab - bb.logits_base;
    memory.reset();

    auto *head = static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(n_logits) * sizeof(float)));

    int result = -1;

    if (ops::linear(h_state, bb.output.data, bb.output.type, 1, bb.n_embd,
                    n_logits, head, memory) == 0) {
        ops::fill(logits,
                  ops::fill_request{.value = -INFINITY, .count = bb.vocab});

        std::memcpy(logits + bb.logits_base, head,
                    static_cast<std::size_t>(n_logits) * sizeof(float));

        result = 0;
    }

    memory.reset();
    return result;
}

int backbone_prefill(backbone &bb, runtime &execution, const float *prompt_rows,
                     int row_count, int prefix_rows, float *h_state,
                     float *logits) {
    backbone_reset(bb, execution);

    if (row_count + max_frames + 1 > kv_capacity) {
        return -1;
    }

    int result = -1;

    if (execution.gpu != nullptr) {
        result = gpu_backbone_prefill(bb, *execution.gpu, *execution.prefix,
                                      prompt_rows, row_count, prefix_rows,
                                      h_state, logits);
    } else {
        int offset = 0;
        result = 0;

        while (offset < row_count && result == 0) {
            const int seq = offset + prompt_batch <= row_count
                                ? prompt_batch
                                : row_count - offset;

            const bool last = offset + seq == row_count;
            std::array<std::int32_t, prompt_batch> positions{};

            for (int i = 0; i < seq; ++i) {
                positions[i] = offset + i;
            }

            result = backbone_forward(
                bb, execution,
                prompt_rows + static_cast<std::size_t>(offset) *
                                  static_cast<std::size_t>(bb.n_embd),
                seq, positions.data(), h_state, last ? logits : nullptr);

            offset += seq;
        }
    }

    if (result == 0) {
        bb.pos = row_count;
    }

    return result;
}

int backbone_decode(backbone &bb, runtime &execution, const float *embd,
                    float *h_state, float *logits) {
    const std::int32_t position = bb.pos;
    bb.pos += 1;

    return backbone_forward(bb, execution, embd, 1, &position, h_state, logits);
}

int backbone_prompt_logits(backbone &bb, runtime &execution,
                           const token_map &tokens, const char *text,
                           const char *language, const float *speaker_embd,
                           float *logits) {
    float *raw_rows = nullptr;

    const int row_count = backbone_build_prompt(
        bb, tokens, prompt_text{.text = text, .language = language},

        speaker_embd, &raw_rows);

    if (row_count < 0) {
        return -1;
    }

    std::unique_ptr<float[]> rows(raw_rows);

    std::array<float, spk_dim> h_state{};

    const int result = backbone_prefill(bb, execution, rows.get(), row_count,
                                        prompt_prefix_rows(speaker_embd),
                                        h_state.data(), nullptr);

    rows.reset();

    if (result != 0) {
        return result;
    }

    return backbone_logits(bb, execution, h_state.data(), logits);
}
} // namespace manotete::inference::tts
