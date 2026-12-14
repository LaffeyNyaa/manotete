#ifndef MANOTETE_INFERENCE_TEXT_TOKENIZER_STATE_H
#define MANOTETE_INFERENCE_TEXT_TOKENIZER_STATE_H

#include <cstdint>
#include <vector>

namespace manotete::inference::text {
inline constexpr std::uint32_t unicode_flag_undefined = 0x0001u;
inline constexpr std::uint32_t unicode_flag_number = 0x0002u;
inline constexpr std::uint32_t unicode_flag_letter = 0x0004u;
inline constexpr std::uint32_t unicode_flag_separator = 0x0008u;
inline constexpr std::uint32_t unicode_flag_accent_mark = 0x0010u;
inline constexpr std::uint32_t unicode_flag_punctuation = 0x0020u;
inline constexpr std::uint32_t unicode_flag_symbol = 0x0040u;
inline constexpr std::uint32_t unicode_flag_control = 0x0080u;
inline constexpr std::uint32_t unicode_flag_whitespace = 0x0100u;

enum class pre : std::uint8_t { Qwen2 = 0, HunyuanDense = 1 };

std::uint16_t unicode_cpt_flags(std::uint32_t cpt);
std::uint32_t unicode_tolower(std::uint32_t cpt);

bool unicode_cpt_from_utf8(const char *text, std::uint64_t length,
                           std::uint64_t *offset, std::uint32_t *out);

std::uint64_t unicode_cpt_to_utf8(std::uint32_t cpt, char *out);
bool unicode_cpt_to_byte(std::uint32_t cpt, std::uint8_t *out);
std::uint32_t unicode_byte_to_cpt(std::uint8_t byte);

struct byte_span {
    std::uint64_t offset;
    std::uint64_t length;
};

std::vector<byte_span> pretokenize(pre mode, const char *text,
                                   std::uint64_t offset, std::uint64_t length);
} // namespace manotete::inference::text

#endif // MANOTETE_INFERENCE_TEXT_TOKENIZER_STATE_H
