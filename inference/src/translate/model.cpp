/* hunyuan-dense translation model: weights, forward pass and generation. */

#include "mano/inference/translate/state.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "mano/inference/model/gguf.h"
#include "mano/inference/model/weights.h"
#include "mano/inference/ops/attention.h"
#include "mano/inference/ops/matmul.h"
#include "mano/inference/ops/rope.h"
#include "mano/inference/ops/sampler.h"
#include "mano/inference/ops/tensor.h"
#include "mano/inference/ops/tensor_state.h"
#include "mano/inference/ops/weights.h"

#include "mano/inference/translate/gpu_pipeline.h"
#include "mano/inference/translate/translator.h"

namespace mano::inference::translate {

using model::float_load;
using model::transformer_block;
using model::weight_destroy;
using model::weight_load;
using ops::packed_weight;

namespace {

constexpr std::uint32_t context_tokens = 1024u;
constexpr std::uint32_t batch_tokens = 256u;
constexpr float repeat_penalty = 1.05F;
constexpr std::int32_t penalty_last_n = 64;
constexpr std::uint32_t seed = 42;

std::uint32_t read_u32(model::gguf &ctx, const char *key) {
    const std::optional<std::uint32_t> value = ctx.get_u32(key);

    if (!value) {
        throw std::runtime_error(std::string("missing metadata key ") + key);
    }

    return *value;
}

std::uint32_t read_u32_or(model::gguf &ctx, const char *key,
                          std::uint32_t fallback) {
    const std::optional<std::uint32_t> value = ctx.get_u32(key);
    return value ? *value : fallback;
}

} // namespace

struct translator::impl {
    std::uint32_t vocab_size;
    std::uint32_t n_embd;
    std::uint32_t n_layer;
    std::uint32_t n_head;
    std::uint32_t n_kv_head;
    std::uint32_t head_dim;
    std::uint32_t n_ff;
    std::uint32_t context_size;
    std::uint32_t batch_size;
    float rms_eps;
    float rope_freq_base;
    float sampling_top_p;
    float sampling_temp;
    std::int32_t sampling_top_k;
    packed_weight token_embd;
    packed_weight output;
    float *output_norm;
    transformer_block *layers;
    ops::kv_cache *caches;
    ops::arena arena;
    unsigned char *arena_buffer;
    std::size_t arena_capacity;
    float *logits;
    std::size_t n_past;
    std::vector<std::uint32_t> cached_tokens;
    gpu_state gpu;

    /** Frees every allocation owned by the model. */
    void clear() {
        translate::gpu_detach(gpu);
        weight_destroy(token_embd);
        weight_destroy(output);
        delete[] output_norm;
        output_norm = nullptr;

        if (layers != nullptr) {
            for (std::uint32_t i = 0; i < n_layer; ++i) {
                transformer_block &layer = layers[i];
                weight_destroy(layer.attn_norm);
                weight_destroy(layer.attn_q);
                weight_destroy(layer.attn_k);
                weight_destroy(layer.attn_v);
                weight_destroy(layer.attn_output);
                delete[] layer.attn_q_norm;
                layer.attn_q_norm = nullptr;
                delete[] layer.attn_k_norm;
                layer.attn_k_norm = nullptr;
                weight_destroy(layer.ffn_norm);
                weight_destroy(layer.ffn_gate);
                weight_destroy(layer.ffn_up);
                weight_destroy(layer.ffn_down);
            }

            delete[] layers;
            layers = nullptr;
        }

        if (caches != nullptr) {
            for (std::uint32_t i = 0; i < n_layer; ++i) {
                caches[i].destroy();
            }

            delete[] caches;
            caches = nullptr;
        }

        delete[] arena_buffer;
        arena_buffer = nullptr;
        delete[] logits;
        logits = nullptr;
    }

    /** Collects the model data the device pipeline reads. */
    model_view device_view() const {
        model_view view{};
        view.n_embd = n_embd;
        view.n_layer = n_layer;
        view.n_head = n_head;
        view.n_kv_head = n_kv_head;
        view.head_dim = head_dim;
        view.n_ff = n_ff;
        view.context_size = context_size;
        view.vocab_size = vocab_size;
        view.rms_eps = rms_eps;
        view.rope_freq_base = rope_freq_base;
        view.token_embd = token_embd;
        view.output = output;
        view.output_norm = output_norm;
        view.layers = layers;
        view.caches = caches;
        view.logits = logits;
        return view;
    }

    ops::sampler_params default_params() const {
        ops::sampler_params params{};
        params.vocab_size = vocab_size;
        params.penalty_last_n = penalty_last_n;
        params.penalty_repeat = repeat_penalty;
        params.penalty_freq = 0.0F;
        params.penalty_present = 0.0F;
        params.top_k = sampling_top_k;
        params.top_p = sampling_top_p;
        params.top_p_min_keep = 0;
        params.temperature = sampling_temp;
        params.seed = seed;
        return params;
    }

    int final_cpu(const float *x, std::size_t rows) {
        float *final_normed = static_cast<float *>(
            arena.alloc(static_cast<std::size_t>(n_embd) * sizeof(float)));

        ops::rms_norm(x + (rows - 1) * n_embd, output_norm, 1,
                      static_cast<int>(n_embd), rms_eps, final_normed);

        const packed_weight &output_weights =
            output.data != nullptr ? output : token_embd;

        if (ops::linear(final_normed, output_weights.data, output_weights.type,
                        1, static_cast<int>(n_embd),
                        static_cast<int>(vocab_size), logits, arena) != 0) {
            return -1;
        }

        return 0;
    }

    int forward(const std::uint32_t *tokens, std::size_t seq) {
        if (tokens == nullptr || seq == 0) {
            return -1;
        }

        if (n_past + seq > context_size || seq > batch_size) {
            return -2;
        }

        ops::arena &memory = arena;
        memory.reset();

        const model_view view = device_view();
        const std::uint32_t rows = static_cast<std::uint32_t>(seq);
        const std::uint32_t kv_dim = n_kv_head * head_dim;

        auto *x = static_cast<float *>(memory.alloc(
            static_cast<std::size_t>(rows) * n_embd * sizeof(float)));

        auto *normed = static_cast<float *>(memory.alloc(
            static_cast<std::size_t>(rows) * n_embd * sizeof(float)));

        auto *q_raw = static_cast<float *>(
            memory.alloc(static_cast<std::size_t>(rows) * n_head * head_dim *
                         sizeof(float)));

        auto *q = static_cast<float *>(
            memory.alloc(static_cast<std::size_t>(rows) * n_head * head_dim *
                         sizeof(float)));

        auto *qn = static_cast<float *>(
            memory.alloc(static_cast<std::size_t>(rows) * n_head * head_dim *
                         sizeof(float)));

        auto *k_raw = static_cast<float *>(
            memory.alloc(static_cast<std::size_t>(rows) * n_kv_head * head_dim *
                         sizeof(float)));

        auto *k = static_cast<float *>(
            memory.alloc(static_cast<std::size_t>(rows) * n_kv_head * head_dim *
                         sizeof(float)));

        auto *kn = static_cast<float *>(
            memory.alloc(static_cast<std::size_t>(rows) * n_kv_head * head_dim *
                         sizeof(float)));

        auto *v_raw = static_cast<float *>(
            memory.alloc(static_cast<std::size_t>(rows) * n_kv_head * head_dim *
                         sizeof(float)));

        auto *v = static_cast<float *>(
            memory.alloc(static_cast<std::size_t>(rows) * n_kv_head * head_dim *
                         sizeof(float)));

        auto *attended = static_cast<float *>(
            memory.alloc(static_cast<std::size_t>(rows) * n_head * head_dim *
                         sizeof(float)));

        auto *merged = static_cast<float *>(memory.alloc(
            static_cast<std::size_t>(rows) * n_embd * sizeof(float)));

        auto *gate = static_cast<float *>(memory.alloc(
            static_cast<std::size_t>(rows) * n_ff * sizeof(float)));

        auto *up = static_cast<float *>(memory.alloc(
            static_cast<std::size_t>(rows) * n_ff * sizeof(float)));

        auto *hidden = static_cast<float *>(memory.alloc(
            static_cast<std::size_t>(rows) * n_ff * sizeof(float)));

        auto *delta = static_cast<float *>(memory.alloc(
            static_cast<std::size_t>(rows) * n_embd * sizeof(float)));

        std::array<std::int32_t, batch_tokens> positions{};

        for (std::size_t t = 0; t < seq; ++t) {
            positions[t] = static_cast<std::int32_t>(n_past + t);
        }

        pass_state pass{};
        int gather_state = 1;

        if (gpu.device != nullptr) {
            gather_state =
                translate::begin(gpu, view, pass, rows, tokens, n_past);

            if (gather_state < 0) {
                return gather_state;
            }
        }

        if (gather_state == 1) {
            for (std::size_t t = 0; t < seq; ++t) {
                if (ops::weight_dequant_rows(token_embd.data, token_embd.type,
                                             n_embd, tokens[t], 1,
                                             x + t * n_embd) != 0) {
                    return -3;
                }
            }
        }

        for (std::uint32_t l = 0; l < n_layer; ++l) {
            if (gpu.device != nullptr && l < gpu.layer_count) {
                if (translate::layer(gpu, view, pass, l, rows, x) != 0) {
                    return -4;
                }

                continue;
            }

            if (gpu.device != nullptr) {
                const int sync = translate::sync_host(gpu, view, pass, rows, x);

                if (sync != 0) {
                    return sync;
                }
            }

            const transformer_block &layer = layers[l];

            ops::rms_norm(x, static_cast<const float *>(layer.attn_norm.data),
                          static_cast<int>(rows), static_cast<int>(n_embd),
                          rms_eps, normed);

            if (ops::linear(normed, layer.attn_q.data, layer.attn_q.type,
                            static_cast<int>(rows), static_cast<int>(n_embd),
                            static_cast<int>(n_head * head_dim), q_raw,
                            memory) != 0 ||
                ops::linear(normed, layer.attn_k.data, layer.attn_k.type,
                            static_cast<int>(rows), static_cast<int>(n_embd),
                            static_cast<int>(kv_dim), k_raw, memory) != 0 ||
                ops::linear(normed, layer.attn_v.data, layer.attn_v.type,
                            static_cast<int>(rows), static_cast<int>(n_embd),
                            static_cast<int>(kv_dim), v_raw, memory) != 0) {
                return -4;
            }

            ops::split_heads(q_raw, static_cast<int>(rows),
                             static_cast<int>(n_head),
                             static_cast<int>(head_dim), q);

            ops::split_heads(k_raw, static_cast<int>(rows),
                             static_cast<int>(n_kv_head),
                             static_cast<int>(head_dim), k);

            ops::split_heads(v_raw, static_cast<int>(rows),
                             static_cast<int>(n_kv_head),
                             static_cast<int>(head_dim), v);

            if (ops::rope_1d(q, positions.data(), static_cast<int>(n_head),
                             static_cast<int>(rows), static_cast<int>(head_dim),
                             rope_freq_base, memory) != 0 ||
                ops::rope_1d(k, positions.data(), static_cast<int>(n_kv_head),
                             static_cast<int>(rows), static_cast<int>(head_dim),
                             rope_freq_base, memory) != 0) {
                return -5;
            }

            ops::rms_norm(q, layer.attn_q_norm, static_cast<int>(rows * n_head),
                          static_cast<int>(head_dim), rms_eps, qn);

            ops::rms_norm(k, layer.attn_k_norm,
                          static_cast<int>(rows * n_kv_head),
                          static_cast<int>(head_dim), rms_eps, kn);

            if (caches[l].append(kn, v, static_cast<int>(rows)) != 0) {
                return -2;
            }

            if (ops::attention_kv(caches[l], qn, static_cast<int>(n_head),
                                  static_cast<int>(rows), attended,
                                  memory) != 0) {
                return -4;
            }

            ops::merge_heads(attended, static_cast<int>(rows),
                             static_cast<int>(n_head),
                             static_cast<int>(head_dim), merged);

            if (ops::linear(merged, layer.attn_output.data,
                            layer.attn_output.type, static_cast<int>(rows),
                            static_cast<int>(n_embd), static_cast<int>(n_embd),
                            delta, memory) != 0) {
                return -4;
            }

            ops::add(x, delta, static_cast<int>(rows * n_embd), x);

            ops::rms_norm(x, static_cast<const float *>(layer.ffn_norm.data),
                          static_cast<int>(rows), static_cast<int>(n_embd),
                          rms_eps, normed);

            if (ops::linear(normed, layer.ffn_gate.data, layer.ffn_gate.type,
                            static_cast<int>(rows), static_cast<int>(n_embd),
                            static_cast<int>(n_ff), gate, memory) != 0 ||
                ops::linear(normed, layer.ffn_up.data, layer.ffn_up.type,
                            static_cast<int>(rows), static_cast<int>(n_embd),
                            static_cast<int>(n_ff), up, memory) != 0) {
                return -4;
            }

            ops::swiglu(gate, up, static_cast<int>(rows * n_ff), hidden);

            if (ops::linear(hidden, layer.ffn_down.data, layer.ffn_down.type,
                            static_cast<int>(rows), static_cast<int>(n_ff),
                            static_cast<int>(n_embd), delta, memory) != 0) {
                return -4;
            }

            ops::add(x, delta, static_cast<int>(rows * n_embd), x);
        }

        if (gpu.device != nullptr) {
            const int end_state = translate::end(gpu, view, pass, rows, x);

            if (end_state < 0) {
                return end_state;
            }

            if (end_state == 0) {
                n_past += seq;
                return 0;
            }
        }

        const int final_result = final_cpu(x, rows);

        if (final_result != 0) {
            return final_result;
        }

        n_past += seq;
        return 0;
    }
};

translator::translator(const std::string &path)
    : impl_(std::make_unique<impl>()) {
    impl_->token_embd = packed_weight{};
    impl_->output = packed_weight{};
    impl_->output_norm = nullptr;
    impl_->layers = nullptr;
    impl_->caches = nullptr;
    impl_->arena_buffer = nullptr;
    impl_->logits = nullptr;
    impl_->n_past = 0;

    try {
        model::gguf ctx(path);

        const std::optional<std::string_view> architecture =
            ctx.get_string("general.architecture");

        if (!architecture || *architecture != "hunyuan-dense") {
            throw std::runtime_error("unsupported model architecture");
        }

        impl_->n_layer = read_u32(ctx, "hunyuan-dense.block_count");
        impl_->n_embd = read_u32(ctx, "hunyuan-dense.embedding_length");
        impl_->n_head = read_u32(ctx, "hunyuan-dense.attention.head_count");

        impl_->n_kv_head = read_u32_or(
            ctx, "hunyuan-dense.attention.head_count_kv", impl_->n_head);

        if (impl_->n_layer == 0 || impl_->n_embd == 0 || impl_->n_head == 0 ||
            impl_->n_kv_head == 0 || impl_->n_head % impl_->n_kv_head != 0) {
            throw std::runtime_error("invalid model attention dimensions");
        }

        impl_->head_dim = read_u32_or(ctx, "hunyuan-dense.attention.key_length",
                                      impl_->n_embd % impl_->n_head == 0
                                          ? impl_->n_embd / impl_->n_head
                                          : 0);

        if (impl_->head_dim == 0) {
            throw std::runtime_error("invalid model attention dimensions");
        }

        impl_->rope_freq_base = 10000.0F;

        if (const std::optional<double> freq_base =
                ctx.get_f64("hunyuan-dense.rope.freq_base")) {
            impl_->rope_freq_base = static_cast<float>(*freq_base);
        } else if (const std::optional<float> freq_base_32 =
                       ctx.get_f32("hunyuan-dense.rope.freq_base")) {
            impl_->rope_freq_base = *freq_base_32;
        }

        const std::optional<std::uint64_t> token_embd_index =
            ctx.find_tensor("token_embd.weight");

        if (!token_embd_index) {
            throw std::runtime_error("missing token_embd.weight");
        }

        const model::gguf_tensor &token_embd_tensor =
            ctx.tensor(*token_embd_index);

        if (token_embd_tensor.dim_count < 2) {
            throw std::runtime_error("token_embd.weight needs two dimensions");
        }

        impl_->vocab_size =
            static_cast<std::uint32_t>(token_embd_tensor.dims[1]);

        impl_->context_size = context_tokens;
        impl_->batch_size = batch_tokens;
        impl_->sampling_top_k = 20;
        impl_->sampling_top_p = 0.8F;
        impl_->sampling_temp = 0.7F;

        if (const std::optional<std::uint32_t> top_k =
                ctx.get_u32("general.sampling.top_k")) {
            impl_->sampling_top_k = static_cast<std::int32_t>(*top_k);
        }

        if (const std::optional<float> top_p =
                ctx.get_f32("general.sampling.top_p")) {
            impl_->sampling_top_p = *top_p;
        }

        if (const std::optional<float> temp =
                ctx.get_f32("general.sampling.temp")) {
            impl_->sampling_temp = *temp;
        }

        weight_load(ctx, "token_embd.weight", impl_->token_embd);
        impl_->output_norm = float_load(ctx, "output_norm.weight");

        if (ctx.find_tensor("output.weight")) {
            weight_load(ctx, "output.weight", impl_->output);
        }

        impl_->layers = new transformer_block[impl_->n_layer]();
        impl_->caches = new ops::kv_cache[impl_->n_layer]();

        for (std::uint32_t i = 0; i < impl_->n_layer; ++i) {
            if (impl_->caches[i].init(static_cast<int>(impl_->n_kv_head),
                                      static_cast<int>(impl_->context_size),
                                      static_cast<int>(impl_->head_dim)) != 0) {
                throw std::bad_alloc();
            }
        }

        for (std::uint32_t i = 0; i < impl_->n_layer; ++i) {
            transformer_block &layer = impl_->layers[i];
            std::array<char, 64> name{};
            struct weight_entry {
                const char *format;
                packed_weight *weight;
            };

            const weight_entry entries[] = {
                {"blk.%u.attn_norm.weight", &layer.attn_norm},
                {"blk.%u.attn_q.weight", &layer.attn_q},
                {"blk.%u.attn_k.weight", &layer.attn_k},
                {"blk.%u.attn_v.weight", &layer.attn_v},
                {"blk.%u.attn_output.weight", &layer.attn_output},
                {"blk.%u.ffn_norm.weight", &layer.ffn_norm},
                {"blk.%u.ffn_gate.weight", &layer.ffn_gate},
                {"blk.%u.ffn_up.weight", &layer.ffn_up},
                {"blk.%u.ffn_down.weight", &layer.ffn_down},
            };

            for (const weight_entry &entry : entries) {
                std::snprintf(name.data(), name.size(), entry.format,
                              static_cast<unsigned>(i));

                weight_load(ctx, name.data(), *entry.weight);
            }

            std::snprintf(name.data(), name.size(), "blk.%u.attn_q_norm.weight",
                          static_cast<unsigned>(i));

            layer.attn_q_norm = float_load(ctx, name.data());

            std::snprintf(name.data(), name.size(), "blk.%u.attn_k_norm.weight",
                          static_cast<unsigned>(i));

            layer.attn_k_norm = float_load(ctx, name.data());
        }

        const std::optional<std::uint64_t> ffn_index =
            ctx.find_tensor("blk.0.ffn_up.weight");

        if (!ffn_index) {
            throw std::runtime_error("missing blk.0.ffn_up.weight");
        }

        impl_->n_ff =
            static_cast<std::uint32_t>(ctx.tensor(*ffn_index).dims[1]);
    } catch (...) {
        impl_->clear();
        throw;
    }

    constexpr std::size_t capacity = 48U * 1024U * 1024U;

    try {
        impl_->arena_buffer = new unsigned char[capacity];
        impl_->logits = new float[impl_->vocab_size];
    } catch (...) {
        impl_->clear();
        throw;
    }

    impl_->arena_capacity = capacity;
    impl_->arena = ops::arena(impl_->arena_buffer, capacity);
}

translator::~translator() { impl_->clear(); }

void translator::prefill_prompt(std::span<const std::uint32_t> tokens) {
    impl &model = *impl_;

    std::size_t same = 0;

    const std::size_t limit =
        tokens.empty()
            ? 0
            : std::min(model.cached_tokens.size(), tokens.size() - 1);

    while (same < limit && model.cached_tokens[same] == tokens[same]) {
        ++same;
    }

    for (std::uint32_t i = 0; i < model.n_layer; ++i) {
        model.caches[i].set_n_kv(static_cast<int>(same));
    }

    model.n_past = same;

    const std::span<const std::uint32_t> rest = tokens.subspan(same);
    std::size_t offset = 0;

    while (offset < rest.size()) {
        std::size_t chunk = rest.size() - offset;

        if (chunk > model.batch_size) {
            chunk = model.batch_size;
        }

        const int state = model.forward(rest.data() + offset, chunk);

        if (state != 0) {
            throw std::runtime_error("translation forward pass failed: " +
                                     std::to_string(state));
        }

        offset += chunk;
    }

    model.cached_tokens.assign(tokens.begin(), tokens.end());
}

void translator::step(std::uint32_t token) {
    const int state = impl_->forward(&token, 1);

    if (state != 0) {
        throw std::runtime_error("translation forward pass failed: " +
                                 std::to_string(state));
    }
}

std::size_t translator::gpu_fixed_bytes() const {
    return translate::gpu_fixed_bytes(impl_->device_view());
}

std::size_t translator::gpu_plan_layers(std::size_t budget_bytes,
                                        std::size_t *out_bytes) const {
    return translate::gpu_plan_layers(impl_->device_view(), budget_bytes,
                                      out_bytes);
}

std::uint32_t translator::gpu_attach(gpu::device &device,
                                     std::uint32_t requested_layers) {
    return translate::gpu_attach(impl_->gpu, device, impl_->device_view(),
                                 requested_layers);
}

void translator::gpu_detach() { translate::gpu_detach(impl_->gpu); }

std::string translator::translate(text::tokenizer &tok, std::string_view text,
                                  std::string_view source_language,
                                  std::string_view target_language,
                                  std::span<const term_view> terms,
                                  const ops::sampler_params *params,
                                  const std::function<bool()> &cancelled) {
    (void)source_language;

    ops::sampler_params chain_params;

    if (params != nullptr) {
        chain_params = *params;
        chain_params.vocab_size = impl_->vocab_size;
    } else {
        chain_params = impl_->default_params();
    }

    return generate(*this, tok, text, target_language, terms, chain_params,
                    impl_->vocab_size, impl_->context_size, impl_->logits,
                    cancelled);
}

} // namespace mano::inference::translate
