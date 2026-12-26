#ifndef MANOTETE_INFERENCE_TEXT_VOCAB_STATE_TYPES_H
#define MANOTETE_INFERENCE_TEXT_VOCAB_STATE_TYPES_H

#include <cstdint>
#include <string>

namespace manotete::inference::text {
inline constexpr std::uint32_t token_attr_normal = 0x0001U;
inline constexpr std::uint32_t token_attr_unknown = 0x0002U;
inline constexpr std::uint32_t token_attr_control = 0x0004U;
inline constexpr std::uint32_t token_attr_user_defined = 0x0008U;
inline constexpr std::uint32_t token_attr_unused = 0x0010U;
inline constexpr std::uint32_t token_attr_byte = 0x0020U;
inline constexpr std::uint32_t token_attr_undefined = 0x0040U;

inline constexpr std::uint32_t token_id_invalid = 0xFFFFFFFFU;

/// One vocabulary row: the text a token stands for plus its score and the
/// attribute bits the token type maps to.
struct token_data {
    std::string text;
    float score = 0.0F;
    std::uint32_t attr = token_attr_normal;
};

/// One open-addressing slot: the hash of the token text and the id it holds.
struct vocab_entry {
    std::uint64_t hash = 0;
    std::uint32_t id = token_id_invalid;
};

/// One merge rule: the hash of both sides plus a NUL, where that pair sits in
/// the merge arena, and its rank.
struct merge_entry {
    std::uint64_t hash = 0;
    std::uint32_t text_offset = UINT32_MAX;
    std::int32_t rank = 0;
};
} // namespace manotete::inference::text

#endif // MANOTETE_INFERENCE_TEXT_VOCAB_STATE_TYPES_H
