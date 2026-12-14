#ifndef MANOTETE_INFERENCE_TEXT_VOCAB_STATE_H
#define MANOTETE_INFERENCE_TEXT_VOCAB_STATE_H

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/inference/text/text_window.h"

namespace manotete::inference::model {
class gguf;
}

namespace manotete::inference::text {
inline constexpr std::uint32_t token_attr_normal = 0x0001u;
inline constexpr std::uint32_t token_attr_unknown = 0x0002u;
inline constexpr std::uint32_t token_attr_control = 0x0004u;
inline constexpr std::uint32_t token_attr_user_defined = 0x0008u;
inline constexpr std::uint32_t token_attr_unused = 0x0010u;
inline constexpr std::uint32_t token_attr_byte = 0x0020u;
inline constexpr std::uint32_t token_attr_undefined = 0x0040u;

inline constexpr std::uint32_t token_id_invalid = 0xFFFFFFFFu;

struct token_data {
    std::string text;
    float score = 0.0f;
    std::uint32_t attr = token_attr_normal;
};

struct vocab_entry {
    std::uint64_t hash = 0;
    std::uint32_t id = token_id_invalid;
};

struct merge_entry {
    std::uint64_t hash = 0;
    std::uint32_t text_offset = UINT32_MAX;
    std::int32_t rank = 0;
};

/** Vocabulary and merge tables behind one bpe_vocab handle. */
struct vocab_state {
    std::uint32_t vocab_size = 0;
    std::vector<token_data> tokens;
    std::vector<vocab_entry> vocab_table;
    std::vector<char> merge_arena;
    std::vector<merge_entry> merge_table;
    std::vector<std::uint32_t> special_ids;
};

/** FNV-1a over a byte block: the tables hash raw token bytes with embedded
    separators, not text, so the length travels in the span. */
std::uint64_t vocab_hash_bytes(std::span<const char> bytes);

void vocab_load(vocab_state &state, const model::gguf &gguf);

void vocab_encode_word(const vocab_state &state, std::string_view text,
                       const text_window &word,
                       std::vector<std::uint32_t> &out);

void vocab_append_piece(const vocab_state &state, std::uint32_t id,
                        bool special, std::string &out);
} // namespace manotete::inference::text

#endif // MANOTETE_INFERENCE_TEXT_VOCAB_STATE_H
