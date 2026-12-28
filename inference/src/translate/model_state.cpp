#include "manotete/inference/translate/model_state.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/inference/model/gguf.h"
#include "manotete/inference/model/weights.h"
#include "manotete/inference/ops/attention.h"
#include "manotete/inference/ops/dequantizer.h"
#include "manotete/inference/ops/linear_solver.h"
#include "manotete/inference/ops/rope.h"
#include "manotete/inference/ops/tensor.h"
#include "manotete/inference/ops/tensor_state.h"
#include "manotete/inference/ops/tensor_view.h"
#include "manotete/inference/ops/weights.h"
#include "manotete/inference/translate/gpu_pipeline_state.h"

namespace manotete::inference::translate {
namespace {
constexpr float repeat_penalty = 1.05F;
constexpr std::int32_t penalty_last_n = 64;
constexpr std::uint32_t seed = 42;

constexpr std::size_t arena_bytes =
    static_cast<std::size_t>(48U) * 1024U * 1024U;

std::uint32_t read_u32(const model::gguf &ctx, std::string_view key) {
    const std::optional<std::uint32_t> value = ctx.get_u32(key);

    if (!value) {
        throw std::runtime_error(std::string("missing metadata key ") +
                                 std::string(key));
    }

    return *value;
}

std::uint32_t read_u32_or(const model::gguf &ctx, std::string_view key,
                          std::uint32_t fallback) {
    const std::optional<std::uint32_t> value = ctx.get_u32(key);
    return value ? *value : fallback;
}

struct weight_entry {
    std::string_view suffix;
    ops::packed_weight *weight;
};

struct forward_scratch {
    float *x;
    float *normed;
    float *q_raw;
    float *q;
    float *qn;
    float *k_raw;
    float *k;
    float *kn;
    float *v_raw;
    float *v;
    float *attended;
    float *merged;
    float *gate;
    float *up;
    float *hidden;
    float *delta;
};

struct block_inputs {
    const forward_scratch *scratch;
    const std::array<std::int32_t, batch_tokens> *positions;
    std::uint32_t rows;
    std::uint32_t kv_dim;
    pass_state *pass;
};
} // namespace

struct model_state::impl {
    std::uint32_t vocab_size = 0;
    std::uint32_t n_embd = 0;
    std::uint32_t n_layer = 0;
    std::uint32_t n_head = 0;
    std::uint32_t n_kv_head = 0;
    std::uint32_t head_dim = 0;
    std::uint32_t n_ff = 0;
    std::uint32_t context_size = 0;
    std::uint32_t batch_size = 0;
    float rms_eps = 0.0F;
    float rope_freq_base = 0.0F;
    float sampling_top_p = 0.0F;
    float sampling_temp = 0.0F;
    std::int32_t sampling_top_k = 0;
    ops::packed_weight token_embd;
    ops::packed_weight output;
    std::vector<float> output_norm;
    std::vector<model::transformer_block> layers;
    std::vector<ops::kv_cache> caches;
    ops::arena arena;
    std::vector<unsigned char> arena_buffer;
    std::vector<float> logits;
    std::size_t n_past = 0;
    std::vector<std::uint32_t> cached_tokens;
    gpu_state gpu;

    void release();
    void load(std::string_view path);
    void read_config(const model::gguf &ctx);
    void load_head(const model::gguf &ctx);
    void load_layers(const model::gguf &ctx);
    void prepare_arena();
    [[nodiscard]] model_view device_view();
    [[nodiscard]] ops::sampler_params default_params() const;

    static float *alloc_rows(ops::arena &memory, std::uint32_t rows,
                             std::uint32_t width);

    [[nodiscard]] forward_scratch alloc_scratch(ops::arena &memory,
                                                std::uint32_t rows) const;

    int final_cpu(const float *x, std::uint32_t rows);

    int run_attention(const forward_scratch &scratch, const block_inputs &in,
                      std::uint32_t layer);

    int run_ffn(const forward_scratch &scratch, const block_inputs &in,
                std::uint32_t layer);

    int forward_block_cpu(const forward_scratch &scratch,
                          const block_inputs &in, std::uint32_t layer);

    int forward_layers(gpu_pipeline_state &pipeline, const block_inputs &in);

    int embed_tokens(const forward_scratch &scratch,
                     const std::uint32_t *tokens, std::size_t seq) const;

    int forward(const std::uint32_t *tokens, std::size_t seq);
    void prefill_prompt(std::span<const std::uint32_t> tokens);
};

float *model_state::impl::alloc_rows(ops::arena &memory, std::uint32_t rows,
                                     std::uint32_t width) {
    return static_cast<float *>(
        memory.alloc(static_cast<std::size_t>(rows) * width * sizeof(float)));
}

void model_state::impl::release() {
    gpu_pipeline_state::detach(gpu);
    token_embd.destroy();
    output.destroy();
    output_norm = {};

    for (auto &layer : layers) {
        layer.attn_norm.destroy();
        layer.attn_q.destroy();
        layer.attn_k.destroy();
        layer.attn_v.destroy();
        layer.attn_output.destroy();
        layer.ffn_norm.destroy();
        layer.ffn_gate.destroy();
        layer.ffn_up.destroy();
        layer.ffn_down.destroy();
    }

    layers.clear();

    for (auto &cache : caches) {
        cache.destroy();
    }

    caches.clear();
    arena_buffer = {};
    logits = {};
    n_past = 0;
    cached_tokens.clear();
}

void model_state::impl::read_config(const model::gguf &ctx) {
    const std::optional<std::string_view> architecture =
        ctx.get_string("general.architecture");

    if (!architecture || *architecture != "hunyuan-dense") {
        throw std::runtime_error("unsupported model architecture");
    }

    n_layer = read_u32(ctx, "hunyuan-dense.block_count");
    n_embd = read_u32(ctx, "hunyuan-dense.embedding_length");
    n_head = read_u32(ctx, "hunyuan-dense.attention.head_count");

    n_kv_head =
        read_u32_or(ctx, "hunyuan-dense.attention.head_count_kv", n_head);

    if (n_layer == 0 || n_embd == 0 || n_head == 0 || n_kv_head == 0 ||
        n_head % n_kv_head != 0) {
        throw std::runtime_error("invalid model attention dimensions");
    }

    head_dim = read_u32_or(ctx, "hunyuan-dense.attention.key_length",
                           n_embd % n_head == 0 ? n_embd / n_head : 0);

    if (head_dim == 0) {
        throw std::runtime_error("invalid model attention dimensions");
    }

    rope_freq_base = 10000.0F;

    if (const std::optional<double> freq_base =
            ctx.get_f64("hunyuan-dense.rope.freq_base")) {
        rope_freq_base = static_cast<float>(*freq_base);
    } else if (const std::optional<float> freq_base_32 =
                   ctx.get_f32("hunyuan-dense.rope.freq_base")) {
        rope_freq_base = *freq_base_32;
    }

    const std::optional<std::uint64_t> token_embd_index =
        ctx.find_tensor("token_embd.weight");

    if (!token_embd_index) {
        throw std::runtime_error("missing token_embd.weight");
    }

    const model::gguf_tensor &tensor = ctx.tensor(*token_embd_index);

    if (tensor.dim_count < 2) {
        throw std::runtime_error("token_embd.weight needs two dimensions");
    }

    vocab_size = static_cast<std::uint32_t>(tensor.dims.at(1));
    context_size = context_tokens;
    batch_size = batch_tokens;
    sampling_top_k = 20;
    sampling_top_p = 0.8F;
    sampling_temp = 0.7F;

    if (const std::optional<std::uint32_t> top_k =
            ctx.get_u32("general.sampling.top_k")) {
        sampling_top_k = static_cast<std::int32_t>(*top_k);
    }

    if (const std::optional<float> top_p =
            ctx.get_f32("general.sampling.top_p")) {
        sampling_top_p = *top_p;
    }

    if (const std::optional<float> temp =
            ctx.get_f32("general.sampling.temp")) {
        sampling_temp = *temp;
    }
}

void model_state::impl::load_head(const model::gguf &ctx) {
    token_embd = model::weight_loader::load(ctx, "token_embd.weight");
    output_norm = model::weight_loader::load_float(ctx, "output_norm.weight");

    if (ctx.find_tensor("output.weight")) {
        output = model::weight_loader::load(ctx, "output.weight");
    }

    layers.resize(n_layer);
    caches.resize(n_layer);

    for (std::uint32_t i = 0; i < n_layer; ++i) {
        if (caches.at(i).init(static_cast<int>(n_kv_head),
                              static_cast<int>(context_size),
                              static_cast<int>(head_dim)) != 0) {
            throw std::invalid_argument("invalid kv cache dimensions");
        }
    }
}

void model_state::impl::load_layers(const model::gguf &ctx) {
    for (std::uint32_t i = 0; i < n_layer; ++i) {
        model::transformer_block &layer = layers.at(i);

        const auto entries = std::to_array<weight_entry>({
            {.suffix = "attn_norm.weight", .weight = &layer.attn_norm},
            {.suffix = "attn_q.weight", .weight = &layer.attn_q},
            {.suffix = "attn_k.weight", .weight = &layer.attn_k},
            {.suffix = "attn_v.weight", .weight = &layer.attn_v},
            {.suffix = "attn_output.weight", .weight = &layer.attn_output},
            {.suffix = "ffn_norm.weight", .weight = &layer.ffn_norm},
            {.suffix = "ffn_gate.weight", .weight = &layer.ffn_gate},
            {.suffix = "ffn_up.weight", .weight = &layer.ffn_up},
            {.suffix = "ffn_down.weight", .weight = &layer.ffn_down},
        });

        for (const weight_entry &entry : entries) {
            const std::string name = std::format("blk.{}.{}", i, entry.suffix);
            *entry.weight = model::weight_loader::load(ctx, name);
        }

        layer.attn_q_norm = model::weight_loader::load_float(
            ctx, std::format("blk.{}.attn_q_norm.weight", i));

        layer.attn_k_norm = model::weight_loader::load_float(
            ctx, std::format("blk.{}.attn_k_norm.weight", i));
    }

    const std::optional<std::uint64_t> ffn_index =
        ctx.find_tensor("blk.0.ffn_up.weight");

    if (!ffn_index) {
        throw std::runtime_error("missing blk.0.ffn_up.weight");
    }

    n_ff = static_cast<std::uint32_t>(ctx.tensor(*ffn_index).dims.at(1));
}

void model_state::impl::prepare_arena() {
    arena_buffer.resize(arena_bytes);
    logits.resize(static_cast<std::size_t>(vocab_size));
    arena = ops::arena(std::as_writable_bytes(std::span{arena_buffer}));
}

void model_state::impl::load(std::string_view path) {
    try {
        const model::gguf ctx(path);
        read_config(ctx);
        load_head(ctx);
        load_layers(ctx);
        prepare_arena();
    } catch (...) {
        release();
        throw;
    }
}

model_view model_state::impl::device_view() {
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
    view.token_embd = &token_embd;
    view.output = &output;
    view.output_norm = output_norm.data();
    view.layers = layers.data();
    view.caches = caches.data();
    view.logits = logits.data();
    return view;
}

ops::sampler_params model_state::impl::default_params() const {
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

int model_state::impl::final_cpu(const float *x, std::uint32_t rows) {
    auto *final_normed = static_cast<float *>(
        arena.alloc(static_cast<std::size_t>(n_embd) * sizeof(float)));

    ops::tensor_view{final_normed, static_cast<int>(n_embd)}.rms_norm(
        ops::rms_norm_inputs{
            .x = std::next(x,
                           static_cast<std::ptrdiff_t>(
                               (rows - 1) * static_cast<std::size_t>(n_embd))),
            .weight = output_norm.data(),
        },
        ops::norm_shape{
            .rows = 1,
            .dim = static_cast<int>(n_embd),
            .eps = rms_eps,
        });

    const ops::packed_weight &output_weights =
        output.data() != nullptr ? output : token_embd;

    if (ops::linear_solver{logits.data(), arena}.linear(
            final_normed, output_weights.data(), output_weights.type(), 1,
            static_cast<int>(n_embd), static_cast<int>(vocab_size)) != 0) {
        return -1;
    }

    return 0;
}

int model_state::impl::run_attention(const forward_scratch &scratch,
                                     const block_inputs &in,
                                     std::uint32_t layer) {
    const std::uint32_t rows = in.rows;
    const model::transformer_block &block = layers.at(layer);

    ops::tensor_view{scratch.normed, static_cast<int>(rows * n_embd)}.rms_norm(
        ops::rms_norm_inputs{
            .x = scratch.x,
            .weight = static_cast<const float *>(block.attn_norm.data()),
        },
        ops::norm_shape{
            .rows = static_cast<int>(rows),
            .dim = static_cast<int>(n_embd),
            .eps = rms_eps,
        });

    if (ops::linear_solver{scratch.q_raw, arena}.linear(
            scratch.normed, block.attn_q.data(), block.attn_q.type(),
            static_cast<int>(rows), static_cast<int>(n_embd),
            static_cast<int>(n_head * head_dim)) != 0 ||
        ops::linear_solver{scratch.k_raw, arena}.linear(
            scratch.normed, block.attn_k.data(), block.attn_k.type(),
            static_cast<int>(rows), static_cast<int>(n_embd),
            static_cast<int>(in.kv_dim)) != 0 ||
        ops::linear_solver{scratch.v_raw, arena}.linear(
            scratch.normed, block.attn_v.data(), block.attn_v.type(),
            static_cast<int>(rows), static_cast<int>(n_embd),
            static_cast<int>(in.kv_dim)) != 0) {
        return -4;
    }

    ops::tensor_view{scratch.q, static_cast<int>(rows * n_head * head_dim)}
        .split_heads(scratch.q_raw, ops::head_layout{
                                        .seq = static_cast<int>(rows),
                                        .n_head = static_cast<int>(n_head),
                                        .head_dim = static_cast<int>(head_dim),
                                    });

    ops::tensor_view{scratch.k, static_cast<int>(rows * n_kv_head * head_dim)}
        .split_heads(scratch.k_raw, ops::head_layout{
                                        .seq = static_cast<int>(rows),
                                        .n_head = static_cast<int>(n_kv_head),
                                        .head_dim = static_cast<int>(head_dim),
                                    });

    ops::tensor_view{scratch.v, static_cast<int>(rows * n_kv_head * head_dim)}
        .split_heads(scratch.v_raw, ops::head_layout{
                                        .seq = static_cast<int>(rows),
                                        .n_head = static_cast<int>(n_kv_head),
                                        .head_dim = static_cast<int>(head_dim),
                                    });

    if (ops::rope_kernel::rope_1d(
            scratch.q, in.positions->data(), static_cast<int>(n_head),
            static_cast<int>(rows), static_cast<int>(head_dim), rope_freq_base,
            arena) != 0 ||
        ops::rope_kernel::rope_1d(
            scratch.k, in.positions->data(), static_cast<int>(n_kv_head),
            static_cast<int>(rows), static_cast<int>(head_dim), rope_freq_base,
            arena) != 0) {
        return -5;
    }

    ops::tensor_view{scratch.qn, static_cast<int>(rows * n_head * head_dim)}
        .rms_norm(
            ops::rms_norm_inputs{
                .x = scratch.q,
                .weight = block.attn_q_norm.data(),
            },
            ops::norm_shape{
                .rows = static_cast<int>(rows * n_head),
                .dim = static_cast<int>(head_dim),
                .eps = rms_eps,
            });

    ops::tensor_view{scratch.kn, static_cast<int>(rows * n_kv_head * head_dim)}
        .rms_norm(
            ops::rms_norm_inputs{
                .x = scratch.k,
                .weight = block.attn_k_norm.data(),
            },
            ops::norm_shape{
                .rows = static_cast<int>(rows * n_kv_head),
                .dim = static_cast<int>(head_dim),
                .eps = rms_eps,
            });

    if (caches.at(layer).append(scratch.kn, scratch.v,
                                static_cast<int>(rows)) != 0) {
        return -2;
    }

    if (caches.at(layer).attention_kv(scratch.qn, static_cast<int>(n_head),
                                      static_cast<int>(rows), scratch.attended,
                                      arena) != 0) {
        return -4;
    }

    ops::tensor_view{scratch.merged, static_cast<int>(rows * n_embd)}
        .merge_heads(scratch.attended,
                     ops::head_layout{
                         .seq = static_cast<int>(rows),
                         .n_head = static_cast<int>(n_head),
                         .head_dim = static_cast<int>(head_dim),
                     });

    if (ops::linear_solver{scratch.delta, arena}.linear(
            scratch.merged, block.attn_output.data(), block.attn_output.type(),
            static_cast<int>(rows), static_cast<int>(n_embd),
            static_cast<int>(n_embd)) != 0) {
        return -4;
    }

    ops::tensor_view{scratch.x, static_cast<int>(rows * n_embd)}.add(
        ops::pair_inputs{.a = scratch.x, .b = scratch.delta},
        static_cast<int>(rows * n_embd));

    return 0;
}

int model_state::impl::run_ffn(const forward_scratch &scratch,
                               const block_inputs &in, std::uint32_t layer) {
    const std::uint32_t rows = in.rows;
    const model::transformer_block &block = layers.at(layer);

    ops::tensor_view{scratch.normed, static_cast<int>(rows * n_embd)}.rms_norm(
        ops::rms_norm_inputs{
            .x = scratch.x,
            .weight = static_cast<const float *>(block.ffn_norm.data()),
        },
        ops::norm_shape{
            .rows = static_cast<int>(rows),
            .dim = static_cast<int>(n_embd),
            .eps = rms_eps,
        });

    if (ops::linear_solver{scratch.gate, arena}.linear(
            scratch.normed, block.ffn_gate.data(), block.ffn_gate.type(),
            static_cast<int>(rows), static_cast<int>(n_embd),
            static_cast<int>(n_ff)) != 0 ||
        ops::linear_solver{scratch.up, arena}.linear(
            scratch.normed, block.ffn_up.data(), block.ffn_up.type(),
            static_cast<int>(rows), static_cast<int>(n_embd),
            static_cast<int>(n_ff)) != 0) {
        return -4;
    }

    ops::tensor_view{scratch.hidden, static_cast<int>(rows * n_ff)}.swiglu(
        ops::swiglu_inputs{.gate = scratch.gate, .up = scratch.up},
        static_cast<int>(rows * n_ff));

    if (ops::linear_solver{scratch.delta, arena}.linear(
            scratch.hidden, block.ffn_down.data(), block.ffn_down.type(),
            static_cast<int>(rows), static_cast<int>(n_ff),
            static_cast<int>(n_embd)) != 0) {
        return -4;
    }

    ops::tensor_view{scratch.x, static_cast<int>(rows * n_embd)}.add(
        ops::pair_inputs{.a = scratch.x, .b = scratch.delta},
        static_cast<int>(rows * n_embd));

    return 0;
}

int model_state::impl::forward_block_cpu(const forward_scratch &scratch,
                                         const block_inputs &in,
                                         std::uint32_t layer) {
    const int attention = run_attention(scratch, in, layer);
    return attention != 0 ? attention : run_ffn(scratch, in, layer);
}

int model_state::impl::forward_layers(gpu_pipeline_state &pipeline,
                                      const block_inputs &in) {
    for (std::uint32_t l = 0; l < n_layer; ++l) {
        if (gpu.device != nullptr && l < gpu.layer_count) {
            if (pipeline.layer(l, in.rows, in.scratch->x, *in.pass) != 0) {
                return -4;
            }

            continue;
        }

        if (gpu.device != nullptr) {
            const int sync =
                pipeline.sync_host(in.rows, in.scratch->x, *in.pass);

            if (sync != 0) {
                return sync;
            }
        }

        const int block = forward_block_cpu(*in.scratch, in, l);

        if (block != 0) {
            return block;
        }
    }

    return 0;
}

int model_state::impl::embed_tokens(const forward_scratch &scratch,
                                    const std::uint32_t *tokens,
                                    std::size_t seq) const {
    const std::span<const std::uint32_t> token_cells{tokens, seq};

    const std::span<float> x_cells{scratch.x,
                                   seq * static_cast<std::size_t>(n_embd)};

    for (std::size_t t = 0; t != seq; ++t) {
        if (ops::dequantizer{x_cells
                                 .subspan(t * static_cast<std::size_t>(n_embd),
                                          static_cast<std::size_t>(n_embd))
                                 .data()}
                .rows(token_embd.data(), token_embd.type(), n_embd,
                      ops::row_window{
                          .row_begin = token_cells.subspan(t, 1).front(),
                          .row_count = 1,
                      }) != 0) {
            return -3;
        }
    }

    return 0;
}

int model_state::impl::forward(const std::uint32_t *tokens, std::size_t seq) {
    if (tokens == nullptr || seq == 0 || n_past + seq > context_size ||
        seq > batch_size) {
        return seq == 0 || tokens == nullptr ? -1 : -2;
    }

    arena.reset();
    const model_view view = device_view();
    gpu_pipeline_state pipeline(gpu, view);
    const auto rows = static_cast<std::uint32_t>(seq);
    const forward_scratch scratch = alloc_scratch(arena, rows);

    std::array<std::int32_t, batch_tokens> positions{};

    for (std::size_t t = 0; t < seq; ++t) {
        positions.at(t) = static_cast<std::int32_t>(n_past + t);
    }

    pass_state pass{};
    int gather_state = 1;

    if (gpu.device != nullptr) {
        gather_state = pipeline.begin(rows, tokens, n_past, pass);

        if (gather_state < 0) {
            return gather_state;
        }
    }

    if (gather_state == 1) {
        const int embedded = embed_tokens(scratch, tokens, seq);

        if (embedded != 0) {
            return embedded;
        }
    }

    const block_inputs in{
        .scratch = &scratch,
        .positions = &positions,
        .rows = rows,
        .kv_dim = n_kv_head * head_dim,
        .pass = &pass,
    };

    const int advanced = forward_layers(pipeline, in);

    if (advanced != 0) {
        return advanced;
    }

    if (gpu.device != nullptr) {
        const int end_state = pipeline.end(rows, scratch.x, pass);

        if (end_state < 0) {
            return end_state;
        }

        if (end_state == 0) {
            n_past += seq;
            return 0;
        }
    }

    const int final_result = final_cpu(scratch.x, rows);

    if (final_result != 0) {
        return final_result;
    }

    n_past += seq;
    return 0;
}

void model_state::impl::prefill_prompt(std::span<const std::uint32_t> tokens) {
    std::size_t same = 0;

    const std::size_t limit =
        tokens.empty() ? 0 : std::min(cached_tokens.size(), tokens.size() - 1);

    while (same < limit &&
           cached_tokens.at(same) == tokens.subspan(same, 1).front()) {
        ++same;
    }

    for (std::uint32_t i = 0; i < n_layer; ++i) {
        caches.at(i).set_n_kv(static_cast<int>(same));
    }

    n_past = same;
    const std::span<const std::uint32_t> rest = tokens.subspan(same);
    std::size_t offset = 0;

    while (offset < rest.size()) {
        std::size_t chunk =
            std::min<std::size_t>(rest.size() - offset, batch_size);

        const int state = forward(rest.subspan(offset).data(), chunk);

        if (state != 0) {
            throw std::runtime_error("translation forward pass failed: " +
                                     std::to_string(state));
        }

        offset += chunk;
    }

    cached_tokens.assign(tokens.begin(), tokens.end());
}

forward_scratch model_state::impl::alloc_scratch(ops::arena &memory,
                                                 std::uint32_t rows) const {
    const std::uint32_t q_width = n_head * head_dim;
    const std::uint32_t kv_width = n_kv_head * head_dim;

    return forward_scratch{
        .x = alloc_rows(memory, rows, n_embd),
        .normed = alloc_rows(memory, rows, n_embd),
        .q_raw = alloc_rows(memory, rows, q_width),
        .q = alloc_rows(memory, rows, q_width),
        .qn = alloc_rows(memory, rows, q_width),
        .k_raw = alloc_rows(memory, rows, kv_width),
        .k = alloc_rows(memory, rows, kv_width),
        .kn = alloc_rows(memory, rows, kv_width),
        .v_raw = alloc_rows(memory, rows, kv_width),
        .v = alloc_rows(memory, rows, kv_width),
        .attended = alloc_rows(memory, rows, q_width),
        .merged = alloc_rows(memory, rows, n_embd),
        .gate = alloc_rows(memory, rows, n_ff),
        .up = alloc_rows(memory, rows, n_ff),
        .hidden = alloc_rows(memory, rows, n_ff),
        .delta = alloc_rows(memory, rows, n_embd),
    };
}

model_state::model_state() : impl_(std::make_unique<impl>()) {}

model_state::~model_state() = default;

void model_state::release() { impl_->release(); }

void model_state::load(std::string_view path) { impl_->load(path); }

model_view model_state::device_view() { return impl_->device_view(); }

ops::sampler_params model_state::default_params() const {
    return impl_->default_params();
}

int model_state::forward(const std::uint32_t *tokens, std::size_t seq) {
    return impl_->forward(tokens, seq);
}

void model_state::prefill_prompt(std::span<const std::uint32_t> tokens) {
    impl_->prefill_prompt(tokens);
}

std::uint32_t model_state::vocab_size() const { return impl_->vocab_size; }

std::uint32_t model_state::context_size() const { return impl_->context_size; }

const float *model_state::logits() const { return impl_->logits.data(); }

gpu_state &model_state::gpu() { return impl_->gpu; }

const gpu_state &model_state::gpu() const { return impl_->gpu; }

std::uint32_t model_state::attach_gpu(gpu::device &device,
                                      std::uint32_t requested_layers) {
    gpu_pipeline_state pipeline(impl_->gpu, device_view());
    return pipeline.attach(device, requested_layers);
}

void model_state::detach_gpu() { gpu_pipeline_state::detach(impl_->gpu); }

std::size_t model_state::gpu_fixed_bytes() const {
    return gpu_pipeline_state::fixed_bytes(impl_->device_view());
}

std::size_t model_state::gpu_plan_layers(std::size_t budget_bytes,
                                         std::size_t *out_bytes) const {
    return gpu_pipeline_state::plan_layers(impl_->device_view(), budget_bytes,
                                           out_bytes);
}
} // namespace manotete::inference::translate
