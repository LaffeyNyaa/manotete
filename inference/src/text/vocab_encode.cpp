#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <span>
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

    while (state.vocab_table.at(index).id != token_id_invalid) {
        if (state.vocab_table.at(index).hash == hash) {
            const token_data &token =
                state.tokens.at(state.vocab_table.at(index).id);

            if (token.text.size() == length &&
                std::memcmp(token.text.data(), text, length) == 0) {
                return state.vocab_table.at(index).id;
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
    std::span<char> buffer{stack_buffer};
    std::vector<char> heap_buffer;

    if (total + 1 > buffer.size()) {
        heap_buffer.resize(total + 1);
        buffer = std::span<char>{heap_buffer};
    }

    const std::span<char> cells = buffer.subspan(0, total + 1);

    std::ranges::copy(std::span<const char>{left, left_length}, cells.begin());
    cells.subspan(left_length, 1).front() = '\0';

    std::ranges::copy(std::span<const char>{right, right_length},
                      cells.subspan(left_length + 1, right_length).begin());

    cells.subspan(total, 1).front() = '\0';
    const std::uint64_t mask = state.merge_table.size() - 1;
    const std::uint64_t hash = vocab_hash_bytes(cells.data(), total);
    std::uint64_t index = hash & mask;

    while (state.merge_table.at(index).text_offset != UINT32_MAX) {
        if (state.merge_table.at(index).hash == hash &&
            std::memcmp(
                std::span<const char>{state.merge_arena}
                    .subspan(state.merge_table.at(index).text_offset, total + 1)
                    .data(),
                cells.data(), total + 1) == 0) {
            return state.merge_table.at(index).rank;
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
        const bigram &p = heap.at(parent);

        if (p.rank > item.rank || (p.rank == item.rank && p.left > item.left)) {
            heap.at(i) = heap.at(parent);
            heap.at(parent) = item;
            i = parent;
        } else {
            break;
        }
    }
}

bigram heap_pop(std::vector<bigram> &heap) {
    const bigram top = heap.at(0);
    heap.at(0) = heap.back();
    heap.pop_back();
    std::uint64_t i = 0;

    while (true) {
        const std::uint64_t left = (i * 2) + 1;
        const std::uint64_t right = (i * 2) + 2;
        std::uint64_t best = i;

        if (left < heap.size()) {
            const bigram &a = heap.at(left);
            const bigram &b = heap.at(best);

            if (a.rank < b.rank || (a.rank == b.rank && a.left < b.left)) {
                best = left;
            }
        }

        if (right < heap.size()) {
            const bigram &a = heap.at(right);
            const bigram &b = heap.at(best);

            if (a.rank < b.rank || (a.rank == b.rank && a.left < b.left)) {
                best = right;
            }
        }

        if (best == i) {
            break;
        }

        const bigram swap = heap.at(i);
        heap.at(i) = heap.at(best);
        heap.at(best) = swap;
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
        scratch.symbol_offsets.at(i) = encoded_length;

        encoded_length += unicode_cpt_to_utf8(
            unicode_byte_to_cpt(static_cast<std::uint8_t>(*std::next(
                text, static_cast<std::ptrdiff_t>(word.offset + i)))),
            std::next(scratch.encoded.data(),
                      static_cast<std::ptrdiff_t>(encoded_length)));
    }

    scratch.symbol_offsets.at(word.length) = encoded_length;

    for (std::uint64_t i = 0; i < word.length; i++) {
        symbol &sym = scratch.symbols.at(i);
        sym.start = scratch.symbol_offsets.at(i);
        sym.end = scratch.symbol_offsets.at(i + 1);
        sym.prev = i == 0 ? -1 : static_cast<std::int64_t>(i - 1);
        sym.next = i + 1 == word.length ? -1 : static_cast<std::int64_t>(i + 1);
    }
}

/** Queues the merge of two neighbouring symbols the model actually knows. */
void push_merge(const vocab_state &state, encode_scratch &scratch,
                std::uint64_t left, std::uint64_t right) {
    const symbol &a = scratch.symbols.at(left);
    const symbol &b = scratch.symbols.at(right);

    const std::int32_t rank = merge_table_find(
        state,
        std::next(scratch.encoded.data(), static_cast<std::ptrdiff_t>(a.start)),
        a.end - a.start,
        std::next(scratch.encoded.data(), static_cast<std::ptrdiff_t>(b.start)),
        b.end - b.start);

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
        symbol &left = scratch.symbols.at(pair.left);
        symbol &right = scratch.symbols.at(pair.right);

        if (left.end != pair.mid || right.end != pair.end) {
            continue;
        }

        left.end = right.end;
        right.end = right.start;
        left.next = right.next;

        if (right.next >= 0) {
            scratch.symbols.at(right.next).prev =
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

        const std::uint32_t token =
            vocab_table_find(state,
                             std::next(scratch.encoded.data(),
                                       static_cast<std::ptrdiff_t>(sym.start)),
                             sym.end - sym.start);

        if (token != token_id_invalid) {
            out.push_back(token);
            continue;
        }

        for (std::uint64_t j = sym.start; j < sym.end; j++) {
            const std::uint32_t byte_token =
                vocab_table_find(state,
                                 std::next(scratch.encoded.data(),
                                           static_cast<std::ptrdiff_t>(j)),
                                 1);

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
