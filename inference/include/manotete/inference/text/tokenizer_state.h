#ifndef MANOTETE_INFERENCE_TEXT_TOKENIZER_STATE_H
#define MANOTETE_INFERENCE_TEXT_TOKENIZER_STATE_H

#include <cstdint>
#include <string_view>

namespace manotete::inference::text {
inline constexpr std::uint32_t unicode_flag_undefined = 0x0001U;
inline constexpr std::uint32_t unicode_flag_number = 0x0002U;
inline constexpr std::uint32_t unicode_flag_letter = 0x0004U;
inline constexpr std::uint32_t unicode_flag_separator = 0x0008U;
inline constexpr std::uint32_t unicode_flag_accent_mark = 0x0010U;
inline constexpr std::uint32_t unicode_flag_punctuation = 0x0020U;
inline constexpr std::uint32_t unicode_flag_symbol = 0x0040U;
inline constexpr std::uint32_t unicode_flag_control = 0x0080U;
inline constexpr std::uint32_t unicode_flag_whitespace = 0x0100U;

enum class pre : std::uint8_t { Qwen2 = 0, HunyuanDense = 1 };

std::uint16_t unicode_cpt_flags(std::uint32_t cpt);
std::uint32_t unicode_tolower(std::uint32_t cpt);

std::uint32_t unicode_byte_to_cpt(std::uint8_t byte);

/// Stateless UTF-8 and byte-pair codec shared by the tokenizer's encoder and
/// decoder.
class unicode_codec {
  public:
    /// Decodes the unit at *offset inside the bounded window; the view carries
    /// the end, so a truncated tail can never be read past.
    static bool cpt_from_utf8(std::string_view text, std::uint64_t *offset,
                              std::uint32_t *out);

    static std::uint64_t cpt_to_utf8(std::uint32_t cpt, char *out);

    static bool cpt_to_byte(std::uint32_t cpt, std::uint8_t *out);
};
} // namespace manotete::inference::text

#endif // MANOTETE_INFERENCE_TEXT_TOKENIZER_STATE_H
