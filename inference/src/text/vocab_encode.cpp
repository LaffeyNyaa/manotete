#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

#include "manotete/inference/text/tokenizer_state.h"
#include "manotete/inference/text/vocab_state.h"

namespace manotete::inference::text {
namespace {
struct symbol {
    std::uint64_t start;
    std::uint64_t end;
    std::int64_t prev;
    std::int64_t next;
};

struct bigram {
    std::uint32_t left;
    std::uint32_t right;
    std::uint64_t start;
    std::uint64_t mid;
    std::uint64_t end;
    std::int32_t rank;
};

std::uint32_t vocab_table_find(const vocab_state &state, const char *text,
                               std::uint64_t length) {
    if (state.vocab_table.empty()) {
        return token_id_invalid;
    }

    const std::uint64_t mask = state.vocab_table.size() - 1;
    const std::uint64_t hash = vocab_hash_bytes(text, length);
    std::uint64_t index = hash & mask;

    while (state.vocab_table[index].id != token_id_invalid) {
        if (state.vocab_table[index].hash == hash) {
            const token_data &token = state.tokens[state.vocab_table[index].id];

            if (token.text.size() == length &&
                std::memcmp(token.text.data(), text, length) == 0) {
                return state.vocab_table[index].id;
            }
        }

        index = (index + 1) & mask;
    }

    return token_id_invalid;
}

std::int32_t merge_table_find(const vocab_state &state, const char *left,
                              std::uint64_t left_length, const char *right,
                              std::uint64_t right_length) {
    if (state.merge_table.empty()) {
        return -1;
    }

    const std::uint64_t total = left_length + 1 + right_length;
    std::array<char, 512> stack_buffer{};
    char *buffer = stack_buffer.data();
    std::vector<char> heap_buffer;

    if (total + 1 > sizeof(stack_buffer)) {
        heap_buffer.resize(total + 1);
        buffer = heap_buffer.data();
    }

    std::memcpy(buffer, left, left_length);
    buffer[left_length] = '\0';
    std::memcpy(buffer + left_length + 1, right, right_length);
    buffer[total] = '\0';
    const std::uint64_t mask = state.merge_table.size() - 1;
    const std::uint64_t hash = vocab_hash_bytes(buffer, total);
    std::uint64_t index = hash & mask;

    while (state.merge_table[index].text_offset != UINT32_MAX) {
        if (state.merge_table[index].hash == hash &&
            std::memcmp(state.merge_arena.data() +
                            state.merge_table[index].text_offset,
                        buffer, total + 1) == 0) {
            return state.merge_table[index].rank;
        }

        index = (index + 1) & mask;
    }

    return -1;
}
} // namespace

void vocab_encode_word(const vocab_state &state, const char *text,
                       const text_window &word,
                       std::vector<std::uint32_t> &out) {
    const std::uint64_t offset = word.offset;
    const std::uint64_t length = word.length;

    thread_local std::vector<char> encoded;
    thread_local std::vector<std::uint64_t> symbol_offsets;
    thread_local std::vector<symbol> symbols;
    thread_local std::vector<bigram> heap_storage;
    std::vector<bigram> &heap = heap_storage;

    encoded.resize(length * 2 + 2);
    symbol_offsets.resize(length + 1);
    symbols.resize(length);
    std::uint64_t encoded_length = 0;

    for (std::uint64_t i = 0; i < length; i++) {
        symbol_offsets[i] = encoded_length;

        encoded_length += unicode_cpt_to_utf8(
            unicode_byte_to_cpt(static_cast<std::uint8_t>(text[offset + i])),
            encoded.data() + encoded_length);
    }

    symbol_offsets[length] = encoded_length;

    for (std::uint64_t i = 0; i < length; i++) {
        symbols[i].start = symbol_offsets[i];
        symbols[i].end = symbol_offsets[i + 1];
        symbols[i].prev = i == 0 ? -1 : static_cast<std::int64_t>(i - 1);

        symbols[i].next =
            i + 1 == length ? -1 : static_cast<std::int64_t>(i + 1);
    }

    heap.clear();

    auto heap_push = [&heap](bigram item) {
        heap.push_back(item);
        std::uint64_t i = heap.size() - 1;

        while (i > 0) {
            const std::uint64_t parent = (i - 1) / 2;
            const bigram &p = heap[parent];

            if (p.rank > item.rank ||
                (p.rank == item.rank && p.left > item.left)) {
                heap[i] = heap[parent];
                heap[parent] = item;
                i = parent;
            } else {
                break;
            }
        }
    };

    auto heap_pop = [&heap]() {
        const bigram top = heap[0];
        heap[0] = heap.back();
        heap.pop_back();
        std::uint64_t i = 0;

        while (true) {
            const std::uint64_t left = i * 2 + 1;
            const std::uint64_t right = i * 2 + 2;
            std::uint64_t best = i;

            if (left < heap.size()) {
                const bigram &a = heap[left];
                const bigram &b = heap[best];

                if (a.rank < b.rank || (a.rank == b.rank && a.left < b.left)) {
                    best = left;
                }
            }

            if (right < heap.size()) {
                const bigram &a = heap[right];
                const bigram &b = heap[best];

                if (a.rank < b.rank || (a.rank == b.rank && a.left < b.left)) {
                    best = right;
                }
            }

            if (best == i) {
                break;
            }

            const bigram swap = heap[i];
            heap[i] = heap[best];
            heap[best] = swap;
            i = best;
        }

        return top;
    };

    for (std::uint64_t i = 1; i < length; i++) {
        const std::int32_t rank =
            merge_table_find(state, encoded.data() + symbols[i - 1].start,
                             symbols[i - 1].end - symbols[i - 1].start,
                             encoded.data() + symbols[i].start,
                             symbols[i].end - symbols[i].start);

        if (rank >= 0) {
            heap_push(bigram{.left = static_cast<std::uint32_t>(i - 1),
                             .right = static_cast<std::uint32_t>(i),
                             .start = symbols[i - 1].start,
                             .mid = symbols[i].start,
                             .end = symbols[i].end,
                             .rank = rank});
        }
    }

    while (!heap.empty()) {
        const bigram pair = heap_pop();
        symbol &left = symbols[pair.left];
        symbol &right = symbols[pair.right];

        if (left.end != pair.mid || right.end != pair.end) {
            continue;
        }

        left.end = right.end;
        right.end = right.start;
        left.next = right.next;

        if (right.next >= 0) {
            symbols[right.next].prev = static_cast<std::int64_t>(pair.left);
        }

        if (left.prev >= 0) {
            const std::int32_t rank = merge_table_find(
                state, encoded.data() + symbols[left.prev].start,
                symbols[left.prev].end - symbols[left.prev].start,
                encoded.data() + left.start, left.end - left.start);

            if (rank >= 0) {
                heap_push(bigram{.left = static_cast<std::uint32_t>(left.prev),
                                 .right = pair.left,
                                 .start = symbols[left.prev].start,
                                 .mid = left.start,
                                 .end = left.end,
                                 .rank = rank});
            }
        }

        if (left.next >= 0) {
            const std::int32_t rank = merge_table_find(
                state, encoded.data() + left.start, left.end - left.start,
                encoded.data() + symbols[left.next].start,
                symbols[left.next].end - symbols[left.next].start);

            if (rank >= 0) {
                heap_push(bigram{.left = pair.left,
                                 .right = static_cast<std::uint32_t>(left.next),
                                 .start = left.start,
                                 .mid = symbols[left.next].start,
                                 .end = symbols[left.next].end,
                                 .rank = rank});
            }
        }
    }

    for (std::uint64_t i = 0; i < length; i++) {
        if (symbols[i].end == symbols[i].start) {
            continue;
        }

        const std::uint32_t token =
            vocab_table_find(state, encoded.data() + symbols[i].start,
                             symbols[i].end - symbols[i].start);

        if (token != token_id_invalid) {
            out.push_back(token);
            continue;
        }

        for (std::uint64_t j = symbols[i].start; j < symbols[i].end; j++) {
            const std::uint32_t byte_token =
                vocab_table_find(state, encoded.data() + j, 1);

            if (byte_token != token_id_invalid) {
                out.push_back(byte_token);
            }
        }
    }
}
} // namespace manotete::inference::text
