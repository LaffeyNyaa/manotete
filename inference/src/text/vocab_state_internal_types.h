#ifndef MANOTETE_INFERENCE_TEXT_VOCAB_STATE_INTERNAL_TYPES_H
#define MANOTETE_INFERENCE_TEXT_VOCAB_STATE_INTERNAL_TYPES_H

#include <cstdint>
#include <string_view>

namespace manotete::inference::text {
/// Packed so a token's byte length can never be traded for its id.
struct token_entry {
    std::string_view text;
    std::uint32_t id;
};

/// Packed so either half of a merge rule can never trade bytes with a rank.
struct merge_pair {
    std::string_view left;
    std::string_view right;
};

/// One symbol of the working list: its byte bounds in the encoded buffer and
/// the neighbours it merged from.
struct symbol {
    std::uint64_t start;
    std::uint64_t end;
    std::int64_t prev;
    std::int64_t next;
};

/// One queued merge: the two symbols, the byte bounds they covered when it was
/// queued, and the rank that orders it.
struct bigram {
    std::uint32_t left;
    std::uint32_t right;
    std::uint64_t start;
    std::uint64_t mid;
    std::uint64_t end;
    std::int32_t rank;
};
} // namespace manotete::inference::text

#endif // MANOTETE_INFERENCE_TEXT_VOCAB_STATE_INTERNAL_TYPES_H
