#include <array>
#include <cstdint>
#include <string>
#include <string_view>

#include "manotete/inference/text/tokenizer_state.h"
#include "manotete/inference/text/vocab_state.h"

namespace manotete::inference::text {
void vocab_append_piece(const vocab_state &state, std::uint32_t id,
                        bool special, std::string &out) {
    if (id >= state.vocab_size) {
        return;
    }

    const token_data &token = state.tokens[id];

    if (!special && (token.attr & (token_attr_unknown | token_attr_control))) {
        return;
    }

    if (token.attr &
        (token_attr_unknown | token_attr_control | token_attr_user_defined)) {
        out.append(token.text);
        return;
    }

    if (token.attr & token_attr_normal) {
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

            const std::uint64_t utf8_length =
                unicode_cpt_to_utf8(cpt, utf8.data());

            out.append("[UNK_BYTE_0x");

            for (std::uint64_t i = 0; i < utf8_length; i++) {
                static constexpr std::string_view hex = "0123456789abcdef";

                out.push_back(hex[static_cast<std::uint32_t>(
                                      static_cast<std::uint8_t>(utf8[i])) >>
                                  4u]);

                out.push_back(hex[static_cast<std::uint8_t>(utf8[i]) & 0x0Fu]);
            }

            out.append(token.text);
            out.push_back(']');
        }

        return;
    }

    if (token.attr & token_attr_byte) {
        if (token.text.size() >= 6 && token.text[0] == '<' &&
            token.text[1] == '0' && token.text[2] == 'x' &&
            token.text[5] == '>') {
            std::uint32_t value = 0;
            bool valid = true;

            for (int i = 3; i <= 4; i++) {
                const char c = token.text[i];
                std::uint32_t digit;

                if (c >= '0' && c <= '9') {
                    digit = static_cast<std::uint32_t>(c - '0');
                } else if (c >= 'a' && c <= 'f') {
                    digit = static_cast<std::uint32_t>(c - 'a' + 10);
                } else if (c >= 'A' && c <= 'F') {
                    digit = static_cast<std::uint32_t>(c - 'A' + 10);
                } else {
                    valid = false;
                    break;
                }

                value = value * 16 + digit;
            }

            if (valid) {
                out.push_back(static_cast<char>(value));
            } else {
                out.push_back('\xFF');
            }
        }
    }
}
} // namespace manotete::inference::text
