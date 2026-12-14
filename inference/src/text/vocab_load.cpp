#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>

#include "manotete/inference/model/gguf.h"
#include "manotete/inference/text/vocab_state.h"

namespace manotete::inference::text {
namespace {
/** The gguf keys the vocabulary tables live under; a view carries the length
    with each name, so no lookup has to measure it. */
constexpr std::string_view kv_tokens = "tokenizer.ggml.tokens";

constexpr std::string_view kv_scores = "tokenizer.ggml.scores";
constexpr std::string_view kv_token_type = "tokenizer.ggml.token_type";
constexpr std::string_view kv_merges = "tokenizer.ggml.merges";

std::uint64_t table_capacity_for(std::uint64_t entries) {
    std::uint64_t capacity = 16;

    while (capacity < entries * 2) {
        capacity *= 2;
    }

    return capacity;
}

std::uint32_t token_type_to_attr(std::int32_t type) {
    switch (type) {
    case 1:
        return token_attr_normal;
    case 2:
        return token_attr_unknown;
    case 3:
        return token_attr_control;
    case 4:
        return token_attr_user_defined;
    case 5:
        return token_attr_unused;
    case 6:
        return token_attr_byte;
    default:
        return token_attr_undefined;
    }
}

/** Packed so a token's byte length can never be traded for its id. */
struct token_entry {
    const char *text;
    std::uint32_t length;
    std::uint32_t id;
};

/** Packed so either half of a merge rule can never trade bytes with a rank. */
struct merge_pair {
    const char *left;
    std::uint64_t left_length;
    const char *right;
    std::uint64_t right_length;
};

void vocab_table_insert(vocab_state &state, const token_entry &entry) {
    const std::uint64_t mask = state.vocab_table.size() - 1;
    const std::uint64_t hash = vocab_hash_bytes(entry.text, entry.length);
    std::uint64_t index = hash & mask;

    while (state.vocab_table.at(index).id != token_id_invalid) {
        if (state.vocab_table.at(index).hash == hash) {
            const token_data &token =
                state.tokens.at(state.vocab_table.at(index).id);

            if (token.text.size() == entry.length &&
                std::memcmp(token.text.data(), entry.text, entry.length) == 0) {
                state.vocab_table.at(index).id = entry.id;
                return;
            }
        }

        index = (index + 1) & mask;
    }

    state.vocab_table.at(index).hash = hash;
    state.vocab_table.at(index).id = entry.id;
}

std::uint32_t merge_arena_append(vocab_state &state, const merge_pair &pair) {
    const auto offset = static_cast<std::uint32_t>(state.merge_arena.size());

    state.merge_arena.insert(
        state.merge_arena.end(), pair.left,
        std::next(pair.left, static_cast<std::ptrdiff_t>(pair.left_length)));

    state.merge_arena.push_back('\0');

    state.merge_arena.insert(
        state.merge_arena.end(), pair.right,
        std::next(pair.right, static_cast<std::ptrdiff_t>(pair.right_length)));

    state.merge_arena.push_back('\0');
    return offset;
}

void merge_table_insert(vocab_state &state, const merge_pair &pair,
                        std::int32_t rank) {
    const std::uint32_t offset = merge_arena_append(state, pair);

    const std::uint64_t total = pair.left_length + 1 + pair.right_length;
    const std::uint64_t mask = state.merge_table.size() - 1;

    const std::uint64_t hash = vocab_hash_bytes(
        std::span<const char>{state.merge_arena}.subspan(offset, total).data(),
        total);

    std::uint64_t index = hash & mask;

    while (state.merge_table.at(index).text_offset != UINT32_MAX) {
        index = (index + 1) & mask;
    }

    state.merge_table.at(index).hash = hash;
    state.merge_table.at(index).text_offset = offset;
    state.merge_table.at(index).rank = rank;
}
} // namespace

std::uint64_t vocab_hash_bytes(const char *data, std::uint64_t length) {
    std::uint64_t hash = 14695981039346656037ull;
    const std::span<const char> cells{data, static_cast<std::size_t>(length)};

    for (const char byte : cells) {
        hash ^= static_cast<std::uint8_t>(byte);
        hash *= 1099511628211ull;
    }

    return hash;
}

void vocab_load(vocab_state &state, const model::gguf &gguf) {
    const auto token_strings = gguf.get_string_array(kv_tokens);

    if (!token_strings) {
        throw std::runtime_error("tokenizer: missing token list");
    }

    const std::uint64_t vocab_size = token_strings->size();

    if (vocab_size > UINT32_MAX) {
        throw std::runtime_error("tokenizer: vocabulary too large");
    }

    state.vocab_size = static_cast<std::uint32_t>(vocab_size);

    auto scores = gguf.get_f32_array(kv_scores);

    if (scores && scores->size() < vocab_size) {
        throw std::runtime_error("tokenizer: score list too short");
    }

    auto token_types = gguf.get_i32_array(kv_token_type);

    if (token_types && token_types->size() < vocab_size) {
        throw std::runtime_error("tokenizer: token type list too short");
    }

    const auto merges = gguf.get_string_array(kv_merges);

    if (!merges) {
        throw std::runtime_error("tokenizer: missing merge list");
    }

    state.tokens.resize(static_cast<std::size_t>(vocab_size));
    state.vocab_table.resize(table_capacity_for(vocab_size));

    for (std::uint64_t i = 0; i < vocab_size; i++) {
        token_data &token = state.tokens.at(static_cast<std::size_t>(i));

        std::string_view source =
            (*token_strings).at(static_cast<std::size_t>(i));

        if (source.empty()) {
            token.text = "[EMPTY_" + std::to_string(i) + "]";
        } else {
            token.text.assign(source);
        }

        token.score = scores ? (*scores).at(static_cast<std::size_t>(i)) : 0.0f;

        token.attr = token_types
                         ? token_type_to_attr(
                               (*token_types).at(static_cast<std::size_t>(i)))
                         : token_attr_normal;

        vocab_table_insert(
            state, token_entry{
                       .text = token.text.data(),
                       .length = static_cast<std::uint32_t>(token.text.size()),
                       .id = static_cast<std::uint32_t>(i),
                   });
    }

    state.merge_table.resize(table_capacity_for(merges->size()));

    for (std::uint64_t i = 0; i < merges->size(); i++) {
        std::string_view merge = (*merges).at(static_cast<std::size_t>(i));

        if (merge.empty()) {
            continue;
        }

        const std::size_t separator = merge.find(' ', 1);

        if (separator == std::string_view::npos) {
            continue;
        }

        const char *const head = merge.data();

        merge_table_insert(
            state,
            merge_pair{
                .left = head,
                .left_length = separator,
                .right =
                    std::next(head, static_cast<std::ptrdiff_t>(separator + 1)),
                .right_length = merge.size() - separator - 1,
            },
            static_cast<std::int32_t>(i));
    }

    for (std::uint32_t i = 0; i < state.vocab_size; i++) {
        if ((state.tokens.at(i).attr &
             (token_attr_control | token_attr_user_defined |
              token_attr_unknown)) != 0) {
            state.special_ids.push_back(i);
        }
    }

    std::ranges::sort(
        state.special_ids, [&state](std::uint32_t a, std::uint32_t b) {
            const auto a_length =
                static_cast<std::uint32_t>(state.tokens.at(a).text.size());

            const auto b_length =
                static_cast<std::uint32_t>(state.tokens.at(b).text.size());

            return a_length > b_length || (a_length == b_length && a < b);
        });
}
} // namespace manotete::inference::text
