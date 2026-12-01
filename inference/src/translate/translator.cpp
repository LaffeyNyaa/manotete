/* Translation front end: chat template application and generation loop. */

#include "mano/inference/translate/translator.h"

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "mano/inference/text/tokenizer.h"

#include "mano/inference/translate/state.h"

namespace mano::inference::translate {
namespace {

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

/** Builds the prompt for a translation request. */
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

/** Reports whether the bracket starting at begin holds a hy_ marker. */
bool is_marker(std::string_view bracket) {
    return bracket.find("hy_") != std::string_view::npos;
}

/** Erases hunyuan control markers that the model echoed in its output. */
std::string strip_markers(std::string_view text) {
    std::string clean;
    std::size_t pos = 0;

    while (pos < text.size()) {
        if (text[pos] == '<') {
            std::size_t stop = pos + 1;

            while (stop < text.size() && text[stop] != '>' &&
                   stop - pos < marker_bytes) {
                ++stop;
            }

            if (stop < text.size() && text[stop] == '>' &&
                is_marker(text.substr(pos, stop - pos))) {
                pos = stop + 1;
                continue;
            }
        }

        clean.push_back(text[pos]);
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

    while (begin < text.size() && is_space(text[begin])) {
        ++begin;
    }

    std::size_t end = text.size();

    while (end > begin && is_space(text[end - 1])) {
        --end;
    }

    return std::string(text.substr(begin, end - begin));
}

/** Renders the chat template for one message. */
std::string apply_chat_template(std::string_view content, std::string_view role,
                                bool first) {
    std::string prompt;

    if (first && role == "system") {
        prompt.append(content);
        prompt.append(holder3_marker);
    } else if (role == "assistant") {
        prompt.append(assistant_marker);
        prompt.append(content);
        prompt.append(holder2_marker);
    } else if (role == "user") {
        prompt.append(user_marker);
        prompt.append(content);
        prompt.append(assistant_marker);
    }

    return prompt;
}

} // namespace

std::string chat_template(std::string_view template_text,
                          std::span<const message> messages,
                          bool /*add_assistant*/) {
    const bool is_hunyuan =
        template_text == hunyuan_name ||
        (template_text.find(assistant_marker) != std::string_view::npos &&
         template_text.find(holder3_marker) != std::string_view::npos);

    if (!is_hunyuan) {
        throw std::invalid_argument("unsupported chat template");
    }

    std::string prompt;

    for (std::size_t index = 0; index < messages.size(); ++index) {
        prompt += apply_chat_template(messages[index].content,
                                      messages[index].role, index == 0);
    }

    return prompt;
}

std::string generate(translator &model, text::tokenizer &tok,
                     std::string_view text, std::string_view target_language,
                     std::span<const term_view> terms,
                     const ops::sampler_params &params,
                     std::uint32_t vocab_size, std::uint32_t context_size,
                     const float *logits,
                     const std::function<bool()> &cancelled) {
    if (tok.vocab_size() != vocab_size) {
        throw std::invalid_argument("tokenizer vocab size mismatch");
    }

    const std::string prompt = prompt_build(text, target_language, terms);
    const message prompt_message{"user", prompt};

    const std::string chatml =
        chat_template(hunyuan_name, std::span(&prompt_message, 1), true);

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

    if (prompt_tokens.empty() || prompt_tokens.size() >= context_size) {
        throw std::out_of_range("translation prompt exceeds the context");
    }

    const std::uint32_t room =
        context_size - static_cast<std::uint32_t>(prompt_tokens.size());

    if (room <= output_margin_tokens) {
        throw std::out_of_range("translation prompt leaves no output room");
    }

    std::uint32_t budget =
        static_cast<std::uint32_t>(prompt_tokens.size()) * 2U +
        min_output_tokens;

    if (budget > max_output_tokens) {
        budget = max_output_tokens;
    }

    if (budget > room - output_margin_tokens) {
        budget = room - output_margin_tokens;
    }

    ops::sampler chain{params};

    std::vector<std::uint32_t> sequence;
    sequence.reserve(budget);
    model.prefill_prompt(prompt_tokens);

    const std::int64_t eos_id = tok.eos_id();

    while (sequence.size() < budget) {
        if (cancelled && cancelled()) {
            break;
        }

        chain.apply(logits);
        const std::int32_t token = chain.token();
        chain.accept(token);

        if (eos_id >= 0 && static_cast<std::int64_t>(token) == eos_id) {
            break;
        }

        sequence.push_back(static_cast<std::uint32_t>(token));
        model.step(static_cast<std::uint32_t>(token));
    }

    std::string result = strip_markers(tok.decode(sequence, false));
    result = trim(result);

    if (result.empty()) {
        throw std::runtime_error("translation produced no output");
    }

    return result;
}

} // namespace mano::inference::translate
