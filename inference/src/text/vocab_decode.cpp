#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "manotete/inference/text/tokenizer_state.h"
#include "manotete/inference/text/vocab_state.h"

namespace manotete::inference::text {
namespace {
/**
 * Writes the escape llama.cpp uses for a code point that is not a single byte,
 * keeping the token text that failed to decode so a caller can still detect it.
 */
void append_unknown_byte_escape(const token_data &token,
                                const std::array<char, 4> &utf8,
                                std::uint64_t utf8_length, std::string &out) {
    static constexpr std::string_view hex = "0123456789abcdef";

    out.append("[UNK_BYTE_0x");

    for (std::uint64_t i = 0; i < utf8_length; i++) {
        const auto raw = static_cast<std::uint8_t>(utf8.at(i));

        out.push_back(hex.at(static_cast<std::uint32_t>(raw) >> 4u));

        out.push_back(hex.at(raw & 0x0Fu));
    }

    out.append(token.text);
    out.push_back(']');
}

/** Re-emits a normal token, escaping every code point that is not one byte. */
void append_normal_token(const token_data &token, std::string &out) {
    std::uint64_t pos = 0;
    const std::uint64_t length = token.text.size();
    const char *text = token.text.data();

    while (pos < length) {
        std::uint32_t cpt = 0xFFFDu;
        unicode_cpt_from_utf8(text, length, &pos, &cpt);
        std::uint8_t byte = 0;

        if (unicode_cpt_to_byte(cpt, &byte)) {
            out.push_back(static_cast<char>(byte));
            continue;
        }

        std::array<char, 4> utf8{};

        const std::uint64_t utf8_length = unicode_cpt_to_utf8(cpt, utf8.data());

        append_unknown_byte_escape(token, utf8, utf8_length, out);
    }
}

std::optional<std::uint32_t> hex_digit(char c) {
    if (c >= '0' && c <= '9') {
        return static_cast<std::uint32_t>(c - '0');
    }

    if (c >= 'a' && c <= 'f') {
        return static_cast<std::uint32_t>(c - 'a' + 10);
    }

    if (c >= 'A' && c <= 'F') {
        return static_cast<std::uint32_t>(c - 'A' + 10);
    }

    return std::nullopt;
}

/** Turns a `<0xNN>` byte token back into its byte; an undecodable one is 0xFF.
 */
void append_byte_token(const token_data &token, std::string &out) {
    const std::string_view text = token.text;

    if (text.size() < 6 || text.at(0) != '<' || text.at(1) != '0' ||
        text.at(2) != 'x' || text.at(5) != '>') {
        return;
    }

    std::uint32_t value = 0;

    for (int i = 3; i <= 4; i++) {
        const std::optional<std::uint32_t> digit = hex_digit(text.at(i));

        if (!digit.has_value()) {
            out.push_back('\xFF');
            return;
        }

        value = (value * 16) + *digit;
    }

    out.push_back(static_cast<char>(value));
}
} // namespace

void vocab_append_piece(const vocab_state &state, std::uint32_t id,
                        bool special, std::string &out) {
    if (id >= state.vocab_size) {
        return;
    }

    const token_data &token = state.tokens.at(id);
    const std::uint32_t reserved = token_attr_unknown | token_attr_control;

    if (!special && (token.attr & reserved) != 0) {
        return;
    }

    if ((token.attr & (reserved | token_attr_user_defined)) != 0) {
        out.append(token.text);
        return;
    }

    if ((token.attr & token_attr_normal) != 0) {
        append_normal_token(token, out);
        return;
    }

    if ((token.attr & token_attr_byte) != 0) {
        append_byte_token(token, out);
    }
}
} // namespace manotete::inference::text
