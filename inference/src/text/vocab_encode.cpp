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

/** Work space for one word, kept across calls so merges stop reallocating. */
struct encode_scratch {
    std::vector<char> encoded;
    std::vector<std::uint64_t> symbol_offsets;
    std::vector<symbol> symbols;
    std::vector<bigram> heap;
};

void heap_push(std::vector<bigram> &heap, const bigram &item) {
    heap.push_back(item);
    std::uint64_t i = heap.size() - 1;

    while (i > 0) {
        const std::uint64_t parent = (i - 1) / 2;
        const bigram &p = heap[parent];

        if (p.rank > item.rank || (p.rank == item.rank && p.left > item.left)) {
            heap[i] = heap[parent];
            heap[parent] = item;
            i = parent;
        } else {
            break;
        }
    }
}

bigram heap_pop(std::vector<bigram> &heap) {
    const bigram top = heap[0];
    heap[0] = heap.back();
    heap.pop_back();
    std::uint64_t i = 0;

    while (true) {
        const std::uint64_t left = (i * 2) + 1;
        const std::uint64_t right = (i * 2) + 2;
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
}

void build_symbols(encode_scratch &scratch, const char *text,
                   const text_window &word) {
    scratch.encoded.resize((word.length * 2) + 2);
    scratch.symbol_offsets.resize(word.length + 1);
    scratch.symbols.resize(word.length);
    scratch.heap.clear();
    std::uint64_t encoded_length = 0;

    for (std::uint64_t i = 0; i < word.length; i++) {
        scratch.symbol_offsets[i] = encoded_length;

        encoded_length +=
            unicode_cpt_to_utf8(unicode_byte_to_cpt(static_cast<std::uint8_t>(
                                    text[word.offset + i])),
                                scratch.encoded.data() + encoded_length);
    }

    scratch.symbol_offsets[word.length] = encoded_length;

    for (std::uint64_t i = 0; i < word.length; i++) {
        symbol &sym = scratch.symbols[i];
        sym.start = scratch.symbol_offsets[i];
        sym.end = scratch.symbol_offsets[i + 1];
        sym.prev = i == 0 ? -1 : static_cast<std::int64_t>(i - 1);
        sym.next = i + 1 == word.length ? -1 : static_cast<std::int64_t>(i + 1);
    }
}

/** Queues the merge of two neighbouring symbols the model actually knows. */
void push_merge(const vocab_state &state, encode_scratch &scratch,
                std::uint64_t left, std::uint64_t right) {
    const symbol &a = scratch.symbols[left];
    const symbol &b = scratch.symbols[right];

    const std::int32_t rank = merge_table_find(
        state, scratch.encoded.data() + a.start, a.end - a.start,
        scratch.encoded.data() + b.start, b.end - b.start);

    if (rank < 0) {
        return;
    }

    heap_push(scratch.heap, bigram{
                                .left = static_cast<std::uint32_t>(left),
                                .right = static_cast<std::uint32_t>(right),
                                .start = a.start,
                                .mid = b.start,
                                .end = b.end,
                                .rank = rank,
                            });
}

void seed_merges(const vocab_state &state, encode_scratch &scratch) {
    for (std::uint64_t i = 1; i < scratch.symbols.size(); i++) {
        push_merge(state, scratch, i - 1, i);
    }
}

/**
 * Applies merges in rank order. A queued bigram can go stale while earlier
 * merges run, so its bounds are re-checked before the list is rewritten.
 */
void apply_merges(const vocab_state &state, encode_scratch &scratch) {
    while (!scratch.heap.empty()) {
        const bigram pair = heap_pop(scratch.heap);
        symbol &left = scratch.symbols[pair.left];
        symbol &right = scratch.symbols[pair.right];

        if (left.end != pair.mid || right.end != pair.end) {
            continue;
        }

        left.end = right.end;
        right.end = right.start;
        left.next = right.next;

        if (right.next >= 0) {
            scratch.symbols[right.next].prev =
                static_cast<std::int64_t>(pair.left);
        }

        if (left.prev >= 0) {
            push_merge(state, scratch, static_cast<std::uint64_t>(left.prev),
                       pair.left);
        }

        if (left.next >= 0) {
            push_merge(state, scratch, pair.left,
                       static_cast<std::uint64_t>(left.next));
        }
    }
}

void emit_tokens(const vocab_state &state, const encode_scratch &scratch,
                 std::vector<std::uint32_t> &out) {
    for (const symbol &sym : scratch.symbols) {
        if (sym.end == sym.start) {
            continue;
        }

        const std::uint32_t token = vocab_table_find(
            state, scratch.encoded.data() + sym.start, sym.end - sym.start);

        if (token != token_id_invalid) {
            out.push_back(token);
            continue;
        }

        for (std::uint64_t j = sym.start; j < sym.end; j++) {
            const std::uint32_t byte_token =
                vocab_table_find(state, scratch.encoded.data() + j, 1);

            if (byte_token != token_id_invalid) {
                out.push_back(byte_token);
            }
        }
    }
}
} // namespace

void vocab_encode_word(const vocab_state &state, const char *text,
                       const text_window &word,
                       std::vector<std::uint32_t> &out) {
    thread_local encode_scratch scratch;

    build_symbols(scratch, text, word);
    seed_merges(state, scratch);
    apply_merges(state, scratch);
    emit_tokens(state, scratch, out);
}
} // namespace manotete::inference::text
