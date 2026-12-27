#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/inference/ops/sampler.h"
#include "manotete/inference/text/tokenizer.h"
#include "manotete/inference/translate/model_state.h"
#include "manotete/inference/translate/translator.h"

namespace manotete::inference::translate {
namespace {
/// One turn handed to the chat template, holding both strings as views so a
/// message never copies the prompt it renders.
struct message {
    std::string_view role;
    std::string_view content;
};

constexpr std::string_view term_header =
    "Reference the following translations:\n";

constexpr std::string_view term_infix = " translates to ";
constexpr std::string_view instruction = "Translate the following text into ";

constexpr std::string_view instruction_tail =
    ". Note that you should **only output the translated result without any "
    "additional explanation**:\n\n";

constexpr std::uint32_t min_output_tokens = 64;
constexpr std::uint32_t max_output_tokens = 384;
constexpr std::uint32_t output_margin_tokens = 8;
constexpr std::size_t marker_bytes = 64;
constexpr std::size_t bos_piece_bytes = 64;
constexpr std::string_view hunyuan_name = "hunyuan-dense";

constexpr std::string_view user_marker = "<\xEF\xBD\x9Chy_User\xEF\xBD\x9C>";

constexpr std::string_view assistant_marker =
    "<\xEF\xBD\x9Chy_Assistant\xEF\xBD\x9C>";

constexpr std::string_view holder2_marker =
    "<\xEF\xBD\x9Chy_place\xE2\x96\x81holder\xE2\x96\x81no\xE2\x96\x81"
    "2\xEF\xBD\x9C>";

constexpr std::string_view holder3_marker =
    "<\xEF\xBD\x9Chy_place\xE2\x96\x81holder\xE2\x96\x81no\xE2\x96\x81"
    "3\xEF\xBD\x9C>";

std::string prompt_build(std::string_view text,
                         std::string_view target_language,
                         std::span<const term_view> terms) {
    std::string prompt;

    if (!terms.empty()) {
        prompt.append(term_header);

        for (const term_view &term : terms) {
            prompt.append(term.source);
            prompt.append(term_infix);
            prompt.append(term.target);
            prompt.push_back('\n');
        }

        prompt.push_back('\n');
    }

    prompt.append(instruction);
    prompt.append(target_language);
    prompt.append(instruction_tail);
    prompt.append(text);
    return prompt;
}

bool is_marker(std::string_view bracket) {
    return bracket.find("hy_") != std::string_view::npos;
}

/// The model echoes hunyuan control markers into its output; they must not
/// reach the translated text.
/// @throws std::bad_alloc when a container or string grows.
std::string strip_markers(std::string_view text) {
    std::string clean;
    std::size_t pos = 0;

    while (pos < text.size()) {
        if (text.at(pos) == '<') {
            std::size_t stop = pos + 1;

            while (stop < text.size() && text.at(stop) != '>' &&
                   stop - pos < marker_bytes) {
                ++stop;
            }

            if (stop < text.size() && text.at(stop) == '>' &&
                is_marker(text.substr(pos, stop - pos))) {
                pos = stop + 1;
                continue;
            }
        }

        clean.push_back(text.at(pos));
        ++pos;
    }

    return clean;
}

bool is_space(char value) {
    return value == ' ' || value == '\t' || value == '\n' || value == '\r' ||
           value == '\v' || value == '\f';
}

std::string trim(std::string_view text) {
    std::size_t begin = 0;

    while (begin < text.size() && is_space(text.at(begin))) {
        ++begin;
    }

    std::size_t end = text.size();

    while (end > begin && is_space(text.at(end - 1))) {
        --end;
    }

    return std::string(text.substr(begin, end - begin));
}

std::string apply_chat_template(const message &entry, bool first) {
    std::string prompt;

    if (first && entry.role == "system") {
        prompt.append(entry.content);
        prompt.append(holder3_marker);
    } else if (entry.role == "assistant") {
        prompt.append(assistant_marker);
        prompt.append(entry.content);
        prompt.append(holder2_marker);
    } else if (entry.role == "user") {
        prompt.append(user_marker);
        prompt.append(entry.content);
        prompt.append(assistant_marker);
    }

    return prompt;
}

/// @throws std::invalid_argument on failure.
std::string chat_template(std::string_view template_text,
                          std::span<const message> messages) {
    const bool is_hunyuan =
        template_text == hunyuan_name ||
        (template_text.find(assistant_marker) != std::string_view::npos &&
         template_text.find(holder3_marker) != std::string_view::npos);

    if (!is_hunyuan) {
        throw std::invalid_argument("unsupported chat template");
    }

    std::string prompt;

    for (std::size_t index = 0; index < messages.size(); ++index) {
        prompt +=
            apply_chat_template(messages.subspan(index, 1).front(), index == 0);
    }

    return prompt;
}

/// @throws std::invalid_argument or std::out_of_range on failure.
std::vector<std::uint32_t> encode_prompt(const text::tokenizer &tok,
                                         const translation_request &request,
                                         std::span<const term_view> terms,
                                         const model_limits &limits) {
    if (tok.vocab_size() != limits.vocab_size) {
        throw std::invalid_argument("tokenizer vocab size mismatch");
    }

    const std::string prompt =
        prompt_build(request.text, request.target_language, terms);

    const message prompt_message{.role = "user", .content = prompt};

    const std::string chatml =
        chat_template(hunyuan_name, std::span(&prompt_message, 1));

    std::string encoded(chatml);
    const std::int64_t bos_id = tok.bos_id();

    if (!tok.add_bos() && bos_id >= 0) {
        const std::string_view bos_piece =
            tok.token_text(static_cast<std::uint32_t>(bos_id));

        if (!bos_piece.empty() && bos_piece.size() < bos_piece_bytes) {
            encoded.insert(0, bos_piece);
        }
    }

    std::vector<std::uint32_t> prompt_tokens = tok.encode(encoded, true, true);

    if (prompt_tokens.empty() || prompt_tokens.size() >= limits.context_size) {
        throw std::out_of_range("translation prompt exceeds the context");
    }

    if (limits.context_size - prompt_tokens.size() <= output_margin_tokens) {
        throw std::out_of_range("translation prompt leaves no output room");
    }

    return prompt_tokens;
}

std::uint32_t output_budget(std::size_t prompt_tokens,
                            const model_limits &limits) {
    const std::uint32_t room =
        limits.context_size - static_cast<std::uint32_t>(prompt_tokens);

    std::uint32_t budget =
        (static_cast<std::uint32_t>(prompt_tokens) * 2U) + min_output_tokens;

    budget = std::min(budget, max_output_tokens);
    return std::min(budget, room - output_margin_tokens);
}
} // namespace

struct translator::impl {
    model_state model;
};

translator::translator(std::string_view path)
    : impl_(std::make_unique<impl>()) {
    impl_->model.load(path);
}

translator::~translator() { impl_->model.release(); }

void translator::prefill_prompt(std::span<const std::uint32_t> tokens) {
    impl_->model.prefill_prompt(tokens);
}

void translator::step(std::uint32_t token) {
    const int state = impl_->model.forward(&token, 1);

    if (state != 0) {
        throw std::runtime_error("translation forward pass failed: " +
                                 std::to_string(state));
    }
}

std::size_t translator::gpu_fixed_bytes() const {
    return impl_->model.gpu_fixed_bytes();
}

std::size_t translator::gpu_plan_layers(std::size_t budget_bytes,
                                        std::size_t *out_bytes) const {
    return impl_->model.gpu_plan_layers(budget_bytes, out_bytes);
}

std::uint32_t translator::gpu_attach(gpu::device &device,
                                     std::uint32_t requested_layers) {
    return impl_->model.attach_gpu(device, requested_layers);
}

void translator::gpu_detach() { impl_->model.detach_gpu(); }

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
        chain_params.vocab_size = impl_->model.vocab_size();
    } else {
        chain_params = impl_->model.default_params();
    }

    const model_limits limits{
        .vocab_size = impl_->model.vocab_size(),
        .context_size = impl_->model.context_size(),
    };

    return run_generation(tok, request, terms, chain_params, limits, cancelled);
}

std::string translator::run_generation(text::tokenizer &tok,
                                       const translation_request &request,
                                       std::span<const term_view> terms,
                                       const ops::sampler_params &params,
                                       const model_limits &limits,
                                       const std::function<bool()> &cancelled) {
    const std::vector<std::uint32_t> prompt_tokens =
        encode_prompt(tok, request, terms, limits);

    const std::uint32_t budget = output_budget(prompt_tokens.size(), limits);

    ops::sampler chain{params};
    std::vector<std::uint32_t> sequence;
    sequence.reserve(budget);
    prefill_prompt(prompt_tokens);

    const std::int64_t eos_id = tok.eos_id();

    while (sequence.size() < budget) {
        if (cancelled && cancelled()) {
            break;
        }

        chain.apply(impl_->model.logits());
        const std::optional<std::int32_t> token = chain.token();

        if (!token) {
            break;
        }

        chain.accept(*token);

        if (eos_id >= 0 && static_cast<std::int64_t>(*token) == eos_id) {
            break;
        }

        const auto next = static_cast<std::uint32_t>(*token);
        sequence.push_back(next);
        step(next);
    }

    std::string result = strip_markers(tok.decode(sequence, false));
    result = trim(result);

    if (result.empty()) {
        throw std::runtime_error("translation produced no output");
    }

    return result;
}
} // namespace manotete::inference::translate
