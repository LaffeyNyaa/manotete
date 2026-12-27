#include "manotete/inference/text/vocab_state.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <memory>
#include <optional>
#include <ranges>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/inference/model/gguf.h"
#include "manotete/inference/text/tokenizer_state.h"

namespace manotete::inference::text {
namespace {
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
} // namespace

std::uint64_t vocab_hash_bytes(std::span<const char> bytes) {
    std::uint64_t hash = 14695981039346656037ULL;

    for (const char byte : bytes) {
        hash ^= static_cast<std::uint8_t>(byte);
        hash *= 1099511628211ULL;
    }

    return hash;
}

struct vocab_state::impl {
    /// Work space for one word, kept per thread across calls so merges stop
    /// reallocating.
    struct encode_scratch {
        /// Returns this thread's workspace so concurrent encodes never share
        /// its buffers.
        static encode_scratch &instance() {
            thread_local encode_scratch scratch;
            return scratch;
        }

        std::vector<char> encoded;
        std::vector<std::uint64_t> symbol_offsets;
        std::vector<symbol> symbols;
        std::vector<bigram> heap;

        void push(const bigram &item) {
            heap.push_back(item);
            std::uint64_t i = heap.size() - 1;

            while (i > 0) {
                const std::uint64_t parent = (i - 1) / 2;
                const bigram &p = heap.at(parent);

                if (p.rank > item.rank ||
                    (p.rank == item.rank && p.left > item.left)) {
                    heap.at(i) = heap.at(parent);
                    heap.at(parent) = item;
                    i = parent;
                } else {
                    break;
                }
            }
        }

        bigram pop() {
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

                    if (a.rank < b.rank ||
                        (a.rank == b.rank && a.left < b.left)) {
                        best = left;
                    }
                }

                if (right < heap.size()) {
                    const bigram &a = heap.at(right);
                    const bigram &b = heap.at(best);

                    if (a.rank < b.rank ||
                        (a.rank == b.rank && a.left < b.left)) {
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

        void build_symbols(std::string_view text, const text_window &word) {
            encoded.resize((word.length * 2) + 2);
            symbol_offsets.resize(word.length + 1);
            symbols.resize(word.length);
            heap.clear();
            std::uint64_t encoded_length = 0;

            for (std::uint64_t i = 0; i < word.length; i++) {
                symbol_offsets.at(i) = encoded_length;

                encoded_length += unicode_cpt_to_utf8(
                    unicode_byte_to_cpt(
                        static_cast<std::uint8_t>(text.at(word.offset + i))),
                    std::next(encoded.data(),
                              static_cast<std::ptrdiff_t>(encoded_length)));
            }

            symbol_offsets.at(word.length) = encoded_length;

            for (std::uint64_t i = 0; i < word.length; i++) {
                symbol &sym = symbols.at(i);
                sym.start = symbol_offsets.at(i);
                sym.end = symbol_offsets.at(i + 1);
                sym.prev = i == 0 ? -1 : static_cast<std::int64_t>(i - 1);

                sym.next = i + 1 == word.length
                               ? -1
                               : static_cast<std::int64_t>(i + 1);
            }
        }
    };

    /// Converts one token into output text, escaping code points outside one
    /// byte.
    struct piece_decoder {
        const token_data *token;

        static std::optional<std::uint32_t> hex_digit(char value) {
            if (value >= '0' && value <= '9') {
                return static_cast<std::uint32_t>(value - '0');
            }

            if (value >= 'a' && value <= 'f') {
                return static_cast<std::uint32_t>(value - 'a' + 10);
            }

            if (value >= 'A' && value <= 'F') {
                return static_cast<std::uint32_t>(value - 'A' + 10);
            }

            return std::nullopt;
        }

        void append_unknown_byte_escape(const std::array<char, 4> &utf8,
                                        std::uint64_t utf8_length,
                                        std::string &out) const {
            static constexpr std::string_view hex = "0123456789abcdef";

            out.append("[UNK_BYTE_0x");

            for (std::uint64_t i = 0; i < utf8_length; i++) {
                const auto raw = static_cast<std::uint8_t>(utf8.at(i));
                out.push_back(hex.at(static_cast<std::uint32_t>(raw) >> 4U));
                out.push_back(hex.at(raw & 0x0FU));
            }

            out.append(token->text);
            out.push_back(']');
        }

        void append_normal(std::string &out) const {
            const std::string_view text = token->text;
            std::uint64_t pos = 0;

            while (pos < text.size()) {
                std::uint32_t cpt = 0xFFFDU;
                unicode_cpt_from_utf8(text, &pos, &cpt);
                std::uint8_t byte = 0;

                if (unicode_cpt_to_byte(cpt, &byte)) {
                    out.push_back(static_cast<char>(byte));
                    continue;
                }

                std::array<char, 4> utf8{};

                const std::uint64_t utf8_length =
                    unicode_cpt_to_utf8(cpt, utf8.data());

                append_unknown_byte_escape(utf8, utf8_length, out);
            }
        }

        /// Turns a `<0xNN>` byte token back into its byte; an undecodable one
        /// is 0xFF.
        /// @throws std::bad_alloc when a container or string grows.
        void append_byte(std::string &out) const {
            const std::string_view text = token->text;

            if (text.size() < 6 || text.at(0) != '<' || text.at(1) != '0' ||
                text.at(2) != 'x' || text.at(5) != '>') {
                return;
            }

            std::uint32_t value = 0;

            for (int i = 3; i <= 4; i++) {
                const std::optional<std::uint32_t> digit =
                    hex_digit(text.at(i));

                if (!digit.has_value()) {
                    out.push_back('\xFF');
                    return;
                }

                value = (value * 16) + *digit;
            }

            out.push_back(static_cast<char>(value));
        }
    };

    std::uint32_t vocab_size = 0;
    std::vector<token_data> tokens;
    std::vector<vocab_entry> vocab_table;
    std::vector<char> merge_arena;
    std::vector<merge_entry> merge_table;
    std::vector<std::uint32_t> special_ids;

    void table_insert(const token_entry &entry) {
        const std::uint64_t mask = vocab_table.size() - 1;

        const std::uint64_t hash =
            vocab_hash_bytes({entry.text.data(), entry.text.size()});

        std::uint64_t index = hash & mask;

        while (vocab_table.at(index).id != token_id_invalid) {
            if (vocab_table.at(index).hash == hash) {
                const token_data &token = tokens.at(vocab_table.at(index).id);

                if (token.text == entry.text) {
                    vocab_table.at(index).id = entry.id;
                    return;
                }
            }

            index = (index + 1) & mask;
        }

        vocab_table.at(index).hash = hash;
        vocab_table.at(index).id = entry.id;
    }

    [[nodiscard]] std::optional<std::uint32_t>
    table_find(std::string_view text) const {
        if (vocab_table.empty()) {
            return std::nullopt;
        }

        const std::uint64_t mask = vocab_table.size() - 1;
        const std::uint64_t hash = vocab_hash_bytes({text.data(), text.size()});
        std::uint64_t index = hash & mask;

        while (vocab_table.at(index).id != token_id_invalid) {
            if (vocab_table.at(index).hash == hash) {
                const token_data &token = tokens.at(vocab_table.at(index).id);

                if (token.text == text) {
                    return vocab_table.at(index).id;
                }
            }

            index = (index + 1) & mask;
        }

        return std::nullopt;
    }

    std::uint32_t merge_arena_append(const merge_pair &pair) {
        const auto offset = static_cast<std::uint32_t>(merge_arena.size());

        merge_arena.insert(merge_arena.end(), pair.left.begin(),
                           pair.left.end());

        merge_arena.push_back('\0');

        merge_arena.insert(merge_arena.end(), pair.right.begin(),
                           pair.right.end());

        merge_arena.push_back('\0');
        return offset;
    }

    void merge_table_insert(const merge_pair &pair, std::int32_t rank) {
        const std::uint32_t offset = merge_arena_append(pair);
        const std::uint64_t total = pair.left.size() + 1 + pair.right.size();
        const std::uint64_t mask = merge_table.size() - 1;

        const std::uint64_t hash = vocab_hash_bytes(
            std::span<const char>{merge_arena}.subspan(offset, total));

        std::uint64_t index = hash & mask;

        while (merge_table.at(index).text_offset != UINT32_MAX) {
            index = (index + 1) & mask;
        }

        merge_table.at(index).hash = hash;
        merge_table.at(index).text_offset = offset;
        merge_table.at(index).rank = rank;
    }

    [[nodiscard]] std::optional<std::int32_t>
    merge_table_find(std::string_view left, std::string_view right) const {
        if (merge_table.empty()) {
            return std::nullopt;
        }

        const std::uint64_t total = left.size() + 1 + right.size();
        std::array<char, 512> stack_buffer{};
        std::span<char> buffer{stack_buffer};
        std::vector<char> heap_buffer;

        if (total + 1 > buffer.size()) {
            heap_buffer.resize(total + 1);
            buffer = std::span<char>{heap_buffer};
        }

        const std::span<char> cells = buffer.subspan(0, total + 1);
        std::ranges::copy(left, cells.begin());
        cells.subspan(left.size(), 1).front() = '\0';
        std::ranges::copy(right, cells.subspan(left.size() + 1).begin());
        cells.subspan(total, 1).front() = '\0';
        const std::uint64_t mask = merge_table.size() - 1;
        const std::uint64_t hash = vocab_hash_bytes(cells.subspan(0, total));
        std::uint64_t index = hash & mask;

        while (merge_table.at(index).text_offset != UINT32_MAX) {
            if (merge_table.at(index).hash == hash &&
                std::memcmp(
                    std::span<const char>{merge_arena}
                        .subspan(merge_table.at(index).text_offset, total + 1)
                        .data(),
                    cells.data(), total + 1) == 0) {
                return merge_table.at(index).rank;
            }

            index = (index + 1) & mask;
        }

        return std::nullopt;
    }

    void load_tokens(const std::vector<std::string_view> &token_strings,
                     const std::optional<std::vector<float>> &scores,
                     const std::optional<std::vector<std::int32_t>> &types) {
        const std::uint64_t count = token_strings.size();
        tokens.resize(static_cast<std::size_t>(count));
        vocab_table.resize(table_capacity_for(count));

        for (std::uint64_t i = 0; i < count; i++) {
            token_data &token = tokens.at(static_cast<std::size_t>(i));

            std::string_view source =
                token_strings.at(static_cast<std::size_t>(i));

            if (source.empty()) {
                token.text = "[EMPTY_" + std::to_string(i) + "]";
            } else {
                token.text.assign(source);
            }

            token.score =
                scores ? (*scores).at(static_cast<std::size_t>(i)) : 0.0F;

            token.attr = types ? token_type_to_attr(
                                     (*types).at(static_cast<std::size_t>(i)))
                               : token_attr_normal;

            table_insert(token_entry{
                .text = std::string_view(token.text),
                .id = static_cast<std::uint32_t>(i),
            });
        }
    }

    void load_merges(const std::vector<std::string_view> &merges) {
        merge_table.resize(table_capacity_for(merges.size()));

        for (std::uint64_t i = 0; i < merges.size(); i++) {
            std::string_view merge = merges.at(static_cast<std::size_t>(i));

            if (merge.empty()) {
                continue;
            }

            const std::size_t separator = merge.find(' ', 1);

            if (separator == std::string_view::npos) {
                continue;
            }

            merge_table_insert(
                merge_pair{
                    .left = merge.substr(0, separator),
                    .right = merge.substr(separator + 1),
                },
                static_cast<std::int32_t>(i));
        }
    }

    void collect_specials() {
        for (std::uint32_t i = 0; i < vocab_size; i++) {
            if ((tokens.at(i).attr &
                 (token_attr_control | token_attr_user_defined |
                  token_attr_unknown)) != 0) {
                special_ids.push_back(i);
            }
        }

        std::ranges::sort(
            special_ids, [this](std::uint32_t a, std::uint32_t b) {
                const auto a_length =
                    static_cast<std::uint32_t>(tokens.at(a).text.size());

                const auto b_length =
                    static_cast<std::uint32_t>(tokens.at(b).text.size());

                return a_length > b_length || (a_length == b_length && a < b);
            });
    }

    void load(const model::gguf &gguf) {
        const auto token_strings = gguf.get_string_array(kv_tokens);

        if (!token_strings) {
            throw std::runtime_error("tokenizer: missing token list");
        }

        const std::uint64_t count = token_strings->size();

        if (count > UINT32_MAX) {
            throw std::runtime_error("tokenizer: vocabulary too large");
        }

        vocab_size = static_cast<std::uint32_t>(count);
        auto scores = gguf.get_f32_array(kv_scores);

        if (scores && scores->size() < count) {
            throw std::runtime_error("tokenizer: score list too short");
        }

        auto types = gguf.get_i32_array(kv_token_type);

        if (types && types->size() < count) {
            throw std::runtime_error("tokenizer: token type list too short");
        }

        const auto merges = gguf.get_string_array(kv_merges);

        if (!merges) {
            throw std::runtime_error("tokenizer: missing merge list");
        }

        load_tokens(*token_strings, scores, types);
        load_merges(*merges);
        collect_specials();
    }

    /// Queues the merge of two neighbouring symbols the model actually knows.
    void push_merge(encode_scratch &scratch, std::uint64_t left,
                    std::uint64_t right) const {
        const symbol &a = scratch.symbols.at(left);
        const symbol &b = scratch.symbols.at(right);

        const std::optional<std::int32_t> rank =
            merge_table_find({std::next(scratch.encoded.data(),
                                        static_cast<std::ptrdiff_t>(a.start)),
                              a.end - a.start},
                             {std::next(scratch.encoded.data(),
                                        static_cast<std::ptrdiff_t>(b.start)),
                              b.end - b.start});

        if (!rank) {
            return;
        }

        scratch.push(bigram{
            .left = static_cast<std::uint32_t>(left),
            .right = static_cast<std::uint32_t>(right),
            .start = a.start,
            .mid = b.start,
            .end = b.end,
            .rank = *rank,
        });
    }

    /// Applies merges in rank order. A queued bigram can go stale while earlier
    /// merges run, so its bounds are re-checked before the list is rewritten.
    void apply_merges(encode_scratch &scratch) const {
        while (!scratch.heap.empty()) {
            const bigram pair = scratch.pop();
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
                push_merge(scratch, static_cast<std::uint64_t>(left.prev),
                           pair.left);
            }

            if (left.next >= 0) {
                push_merge(scratch, pair.left,
                           static_cast<std::uint64_t>(left.next));
            }
        }
    }

    void emit_tokens(encode_scratch &scratch,
                     std::vector<std::uint32_t> &out) const {
        for (const symbol &sym : scratch.symbols) {
            if (sym.end == sym.start) {
                continue;
            }

            const std::optional<std::uint32_t> token =
                table_find({std::next(scratch.encoded.data(),
                                      static_cast<std::ptrdiff_t>(sym.start)),
                            sym.end - sym.start});

            if (token) {
                out.push_back(*token);
                continue;
            }

            for (std::uint64_t j = sym.start; j < sym.end; j++) {
                const std::optional<std::uint32_t> byte_token =
                    table_find({std::next(scratch.encoded.data(),
                                          static_cast<std::ptrdiff_t>(j)),
                                1});

                if (byte_token) {
                    out.push_back(*byte_token);
                }
            }
        }
    }

    void encode_word(std::string_view text, const text_window &word,
                     std::vector<std::uint32_t> &out) const {
        encode_scratch &scratch = encode_scratch::instance();
        scratch.build_symbols(text, word);

        for (std::uint64_t i = 1; i < scratch.symbols.size(); i++) {
            push_merge(scratch, i - 1, i);
        }

        apply_merges(scratch);
        emit_tokens(scratch, out);
    }

    void append_piece(std::uint32_t id, bool special, std::string &out) const {
        if (id >= vocab_size) {
            return;
        }

        const token_data &token = tokens.at(id);
        const std::uint32_t reserved = token_attr_unknown | token_attr_control;

        if (!special && (token.attr & reserved) != 0) {
            return;
        }

        if ((token.attr & (reserved | token_attr_user_defined)) != 0) {
            out.append(token.text);
            return;
        }

        const piece_decoder decoder{.token = &token};

        if ((token.attr & token_attr_normal) != 0) {
            decoder.append_normal(out);
            return;
        }

        if ((token.attr & token_attr_byte) != 0) {
            decoder.append_byte(out);
        }
    }
};

vocab_state::vocab_state() : impl_(std::make_unique<impl>()) {}

vocab_state::~vocab_state() = default;

void vocab_state::load(const model::gguf &gguf) { impl_->load(gguf); }

void vocab_state::encode_word(std::string_view text, const text_window &word,
                              std::vector<std::uint32_t> &out) const {
    impl_->encode_word(text, word, out);
}

void vocab_state::append_piece(std::uint32_t id, bool special,
                               std::string &out) const {
    impl_->append_piece(id, special, out);
}

std::uint32_t vocab_state::size() const { return impl_->vocab_size; }

std::string_view vocab_state::text(std::uint32_t id) const {
    if (id >= impl_->vocab_size) {
        return {};
    }

    return impl_->tokens.at(id).text;
}

bool vocab_state::is_control(std::uint32_t id) const {
    if (id >= impl_->vocab_size) {
        return false;
    }

    return (impl_->tokens.at(id).attr &
            (token_attr_control | token_attr_unknown)) != 0U;
}

const std::vector<std::uint32_t> &vocab_state::specials() const {
    return impl_->special_ids;
}
} // namespace manotete::inference::text
