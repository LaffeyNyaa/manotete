#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

#include "manotete/inference/ops/sampler.h"
#include "manotete/inference/translate/generation.h"
#include "manotete/inference/translate/model_state.h"
#include "manotete/inference/translate/translator.h"

namespace manotete::inference::translate {
namespace {
constexpr float repeat_penalty = 1.05f;
constexpr std::int32_t penalty_last_n = 64;
constexpr std::uint32_t seed = 42;
} // namespace

struct translator::impl {
    model_state model;
};

translator::translator(const std::string &path)
    : impl_(std::make_unique<impl>()) {
    model_load(impl_->model, path);
}

translator::~translator() { model_release(impl_->model); }

void translator::prefill_prompt(std::span<const std::uint32_t> tokens) {
    model_state &model = impl_->model;

    std::size_t same = 0;

    const std::size_t limit =
        tokens.empty()
            ? 0
            : std::min(model.cached_tokens.size(), tokens.size() - 1);

    while (same < limit &&
           model.cached_tokens.at(same) == tokens.subspan(same, 1).front()) {
        ++same;
    }

    for (std::uint32_t i = 0; i < model.n_layer; ++i) {
        model.caches.at(i).set_n_kv(static_cast<int>(same));
    }

    model.n_past = same;

    const std::span<const std::uint32_t> rest = tokens.subspan(same);
    std::size_t offset = 0;

    while (offset < rest.size()) {
        std::size_t chunk = rest.size() - offset;

        chunk = std::min<std::size_t>(chunk, model.batch_size);

        const int state =
            model_forward(model, rest.subspan(offset).data(), chunk);

        if (state != 0) {
            throw std::runtime_error("translation forward pass failed: " +
                                     std::to_string(state));
        }

        offset += chunk;
    }

    model.cached_tokens.assign(tokens.begin(), tokens.end());
}

void translator::step(std::uint32_t token) {
    const int state = model_forward(impl_->model, &token, 1);

    if (state != 0) {
        throw std::runtime_error("translation forward pass failed: " +
                                 std::to_string(state));
    }
}

std::size_t translator::gpu_fixed_bytes() const {
    return translate::gpu_fixed_bytes(model_device_view(impl_->model));
}

std::size_t translator::gpu_plan_layers(std::size_t budget_bytes,
                                        std::size_t *out_bytes) const {
    return translate::gpu_plan_layers(model_device_view(impl_->model),
                                      budget_bytes, out_bytes);
}

std::uint32_t translator::gpu_attach(gpu::device &device,
                                     std::uint32_t requested_layers) {
    return translate::gpu_attach(impl_->model.gpu, device,
                                 model_device_view(impl_->model),
                                 requested_layers);
}

void translator::gpu_detach() { translate::gpu_detach(impl_->model.gpu); }

std::string translator::translate(text::tokenizer &tok,
                                  const translation_request &request,
                                  std::span<const term_view> terms,
                                  const ops::sampler_params *params,
                                  const std::function<bool()> &cancelled) {
    // The chat template carries only the target language and the C API has no
    // source language to pass, so the request's field stays unused until the
    // ABI gains one.
    (void)request.source_language;

    ops::sampler_params chain_params{};

    if (params != nullptr) {
        chain_params = *params;
        chain_params.vocab_size = impl_->model.vocab_size;
    } else {
        chain_params = model_default_params(impl_->model);
    }

    const model_limits limits{
        .vocab_size = impl_->model.vocab_size,
        .context_size = impl_->model.context_size,
    };

    return generate(*this, tok, request.text, request.target_language, terms,
                    chain_params, limits, impl_->model.logits.data(),
                    cancelled);
}

model_view model_device_view(model_state &state) {
    model_view view{};
    view.n_embd = state.n_embd;
    view.n_layer = state.n_layer;
    view.n_head = state.n_head;
    view.n_kv_head = state.n_kv_head;
    view.head_dim = state.head_dim;
    view.n_ff = state.n_ff;
    view.context_size = state.context_size;
    view.vocab_size = state.vocab_size;
    view.rms_eps = state.rms_eps;
    view.rope_freq_base = state.rope_freq_base;
    view.token_embd = state.token_embd;
    view.output = state.output;
    view.output_norm = state.output_norm.data();
    view.layers = state.layers.data();
    view.caches = state.caches.data();
    view.logits = state.logits.data();
    return view;
}

ops::sampler_params model_default_params(const model_state &state) {
    ops::sampler_params params{};
    params.vocab_size = state.vocab_size;
    params.penalty_last_n = penalty_last_n;
    params.penalty_repeat = repeat_penalty;
    params.penalty_freq = 0.0f;
    params.penalty_present = 0.0f;
    params.top_k = state.sampling_top_k;
    params.top_p = state.sampling_top_p;
    params.top_p_min_keep = 0;
    params.temperature = state.sampling_temp;
    params.seed = seed;
    return params;
}
} // namespace manotete::inference::translate
