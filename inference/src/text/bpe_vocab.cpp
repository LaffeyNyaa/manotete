#include "mano/inference/text/bpe_vocab.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "mano/inference/model/gguf.h"
#include "mano/inference/text/tokenizer_state.h"

namespace mano::inference::text {

namespace {

constexpr std::uint32_t token_attr_normal = 0x0001u;
constexpr std::uint32_t token_attr_unknown = 0x0002u;
constexpr std::uint32_t token_attr_control = 0x0004u;
constexpr std::uint32_t token_attr_user_defined = 0x0008u;
constexpr std::uint32_t token_attr_unused = 0x0010u;
constexpr std::uint32_t token_attr_byte = 0x0020u;
constexpr std::uint32_t token_attr_undefined = 0x0040u;

constexpr std::uint32_t token_id_invalid = 0xFFFFFFFFu;

constexpr const char *kv_tokens = "tokenizer.ggml.tokens";
constexpr const char *kv_scores = "tokenizer.ggml.scores";
constexpr const char *kv_token_type = "tokenizer.ggml.token_type";
constexpr const char *kv_merges = "tokenizer.ggml.merges";

std::uint64_t hash_bytes(const char *data, std::uint64_t length) {
    std::uint64_t hash = 14695981039346656037ull;

    for (std::uint64_t i = 0; i < length; i++) {
        hash ^= static_cast<std::uint8_t>(data[i]);
        hash *= 1099511628211ull;
    }

    return hash;
}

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

struct bpe_vocab::impl {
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

    std::uint32_t vocab_size = 0;
    std::vector<token_data> tokens;
    std::vector<vocab_entry> vocab_table;
    std::vector<char> merge_arena;
    std::vector<merge_entry> merge_table;
    std::vector<std::uint32_t> special_ids;

    void vocab_table_insert(const char *text, std::uint32_t length,
                            std::uint32_t id) {
        const std::uint64_t mask = vocab_table.size() - 1;
        const std::uint64_t hash = hash_bytes(text, length);
        std::uint64_t index = hash & mask;

        while (vocab_table[index].id != token_id_invalid) {
            if (vocab_table[index].hash == hash) {
                const token_data &token = tokens[vocab_table[index].id];

                if (token.text.size() == length &&
                    std::memcmp(token.text.data(), text, length) == 0) {
                    vocab_table[index].id = id;
                    return;
                }
            }

            index = (index + 1) & mask;
        }

        vocab_table[index].hash = hash;
        vocab_table[index].id = id;
    }

    std::uint32_t vocab_table_find(const char *text,
                                   std::uint64_t length) const {
        if (vocab_table.empty()) {
            return token_id_invalid;
        }

        const std::uint64_t mask = vocab_table.size() - 1;
        const std::uint64_t hash = hash_bytes(text, length);
        std::uint64_t index = hash & mask;

        while (vocab_table[index].id != token_id_invalid) {
            if (vocab_table[index].hash == hash) {
                const token_data &token = tokens[vocab_table[index].id];

                if (token.text.size() == length &&
                    std::memcmp(token.text.data(), text, length) == 0) {
                    return vocab_table[index].id;
                }
            }

            index = (index + 1) & mask;
        }

        return token_id_invalid;
    }

    std::uint32_t merge_arena_append(const char *left,
                                     std::uint64_t left_length,
                                     const char *right,
                                     std::uint64_t right_length) {
        const std::uint32_t offset =
            static_cast<std::uint32_t>(merge_arena.size());

        merge_arena.insert(merge_arena.end(), left, left + left_length);
        merge_arena.push_back('\0');
        merge_arena.insert(merge_arena.end(), right, right + right_length);
        merge_arena.push_back('\0');
        return offset;
    }

    void merge_table_insert(const char *left, std::uint64_t left_length,
                            const char *right, std::uint64_t right_length,
                            std::int32_t rank) {
        const std::uint32_t offset =
            merge_arena_append(left, left_length, right, right_length);

        const std::uint64_t total = left_length + 1 + right_length;
        const std::uint64_t mask = merge_table.size() - 1;

        const std::uint64_t hash =
            hash_bytes(merge_arena.data() + offset, total);

        std::uint64_t index = hash & mask;

        while (merge_table[index].text_offset != UINT32_MAX) {
            index = (index + 1) & mask;
        }

        merge_table[index].hash = hash;
        merge_table[index].text_offset = offset;
        merge_table[index].rank = rank;
    }

    std::int32_t merge_table_find(const char *left, std::uint64_t left_length,
                                  const char *right,
                                  std::uint64_t right_length) const {
        if (merge_table.empty()) {
            return -1;
        }

        const std::uint64_t total = left_length + 1 + right_length;
        char stack_buffer[512];
        char *buffer = stack_buffer;
        std::vector<char> heap_buffer;

        if (total + 1 > sizeof(stack_buffer)) {
            heap_buffer.resize(total + 1);
            buffer = heap_buffer.data();
        }

        std::memcpy(buffer, left, left_length);
        buffer[left_length] = '\0';
        std::memcpy(buffer + left_length + 1, right, right_length);
        buffer[total] = '\0';
        const std::uint64_t mask = merge_table.size() - 1;
        const std::uint64_t hash = hash_bytes(buffer, total);
        std::uint64_t index = hash & mask;

        while (merge_table[index].text_offset != UINT32_MAX) {
            if (merge_table[index].hash == hash &&
                std::memcmp(merge_arena.data() + merge_table[index].text_offset,
                            buffer, total + 1) == 0) {
                return merge_table[index].rank;
            }

            index = (index + 1) & mask;
        }

        return -1;
    }

    void bpe_word(const char *text, std::uint64_t offset, std::uint64_t length,
                  std::vector<std::uint32_t> &out) const {
        std::vector<char> encoded(length * 2 + 2);
        std::vector<std::uint64_t> symbol_offsets(length + 1);
        std::vector<symbol> symbols(length);
        std::uint64_t encoded_length = 0;

        for (std::uint64_t i = 0; i < length; i++) {
            symbol_offsets[i] = encoded_length;

            encoded_length += unicode_cpt_to_utf8(
                unicode_byte_to_cpt(
                    static_cast<std::uint8_t>(text[offset + i])),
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

        std::vector<bigram> heap;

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

                    if (a.rank < b.rank ||
                        (a.rank == b.rank && a.left < b.left)) {
                        best = left;
                    }
                }

                if (right < heap.size()) {
                    const bigram &a = heap[right];
                    const bigram &b = heap[best];

                    if (a.rank < b.rank ||
                        (a.rank == b.rank && a.left < b.left)) {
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
                merge_table_find(encoded.data() + symbols[i - 1].start,
                                 symbols[i - 1].end - symbols[i - 1].start,
                                 encoded.data() + symbols[i].start,
                                 symbols[i].end - symbols[i].start);

            if (rank >= 0) {
                heap_push(bigram{static_cast<std::uint32_t>(i - 1),
                                 static_cast<std::uint32_t>(i),
                                 symbols[i - 1].start, symbols[i].start,
                                 symbols[i].end, rank});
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
                    encoded.data() + symbols[left.prev].start,
                    symbols[left.prev].end - symbols[left.prev].start,
                    encoded.data() + left.start, left.end - left.start);

                if (rank >= 0) {
                    heap_push(bigram{static_cast<std::uint32_t>(left.prev),
                                     pair.left, symbols[left.prev].start,
                                     left.start, left.end, rank});
                }
            }

            if (left.next >= 0) {
                const std::int32_t rank = merge_table_find(
                    encoded.data() + left.start, left.end - left.start,
                    encoded.data() + symbols[left.next].start,
                    symbols[left.next].end - symbols[left.next].start);

                if (rank >= 0) {
                    heap_push(bigram{pair.left,
                                     static_cast<std::uint32_t>(left.next),
                                     left.start, symbols[left.next].start,
                                     symbols[left.next].end, rank});
                }
            }
        }

        for (std::uint64_t i = 0; i < length; i++) {
            if (symbols[i].end == symbols[i].start) {
                continue;
            }

            const std::uint32_t token =
                vocab_table_find(encoded.data() + symbols[i].start,
                                 symbols[i].end - symbols[i].start);

            if (token != token_id_invalid) {
                out.push_back(token);
                continue;
            }

            for (std::uint64_t j = symbols[i].start; j < symbols[i].end; j++) {
                const std::uint32_t byte_token =
                    vocab_table_find(encoded.data() + j, 1);

                if (byte_token != token_id_invalid) {
                    out.push_back(byte_token);
                }
            }
        }
    }

    void token_piece(std::uint32_t id, bool special, std::string &out) const {
        if (id >= vocab_size) {
            return;
        }

        const token_data &token = tokens[id];

        if (!special &&
            (token.attr & (token_attr_unknown | token_attr_control))) {
            return;
        }

        if (token.attr & (token_attr_unknown | token_attr_control |
                          token_attr_user_defined)) {
            out.append(token.text);
            return;
        }

        if (token.attr & token_attr_normal) {
            std::uint64_t pos = 0;
            const std::uint64_t length = token.text.size();
            const char *text = token.text.data();

            while (pos < length) {
                std::uint32_t cpt = 0xFFFDu;
                unicode_cpt_from_utf8(text, length, &pos, &cpt);
                std::uint8_t byte = 0;

                if (unicode_cpt_to_byte(cpt, &byte)) {
                    out.push_back(static_cast<char>(byte));
                    continue;
                }

                char utf8[4];

                const std::uint64_t utf8_length =
                    unicode_cpt_to_utf8(cpt, utf8);

                out.append("[UNK_BYTE_0x");

                for (std::uint64_t i = 0; i < utf8_length; i++) {
                    static const char hex[] = "0123456789abcdef";
                    out.push_back(hex[static_cast<std::uint8_t>(utf8[i]) >> 4]);

                    out.push_back(
                        hex[static_cast<std::uint8_t>(utf8[i]) & 0x0Fu]);
                }

                out.append(token.text);
                out.push_back(']');
            }

            return;
        }

        if (token.attr & token_attr_byte) {
            if (token.text.size() >= 6 && token.text[0] == '<' &&
                token.text[1] == '0' && token.text[2] == 'x' &&
                token.text[5] == '>') {
                std::uint32_t value = 0;
                bool valid = true;

                for (int i = 3; i <= 4; i++) {
                    const char c = token.text[i];
                    std::uint32_t digit;

                    if (c >= '0' && c <= '9') {
                        digit = static_cast<std::uint32_t>(c - '0');
                    } else if (c >= 'a' && c <= 'f') {
                        digit = static_cast<std::uint32_t>(c - 'a' + 10);
                    } else if (c >= 'A' && c <= 'F') {
                        digit = static_cast<std::uint32_t>(c - 'A' + 10);
                    } else {
                        valid = false;
                        break;
                    }

                    value = value * 16 + digit;
                }

                if (valid) {
                    out.push_back(static_cast<char>(value));
                } else {
                    out.push_back('\xFF');
                }
            }
        }
    }
};

bpe_vocab::bpe_vocab() : impl_(std::make_unique<impl>()) {}

bpe_vocab::bpe_vocab(const model::gguf &gguf)
    : impl_(std::make_unique<impl>()) {
    const auto token_strings = gguf.get_string_array(kv_tokens);

    if (!token_strings) {
        throw std::runtime_error("tokenizer: missing token list");
    }

    const std::uint64_t vocab_size = token_strings->size();

    if (vocab_size > UINT32_MAX) {
        throw std::runtime_error("tokenizer: vocabulary too large");
    }

    impl_->vocab_size = static_cast<std::uint32_t>(vocab_size);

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

    impl_->tokens.resize(static_cast<std::size_t>(vocab_size));
    impl_->vocab_table.resize(table_capacity_for(vocab_size));

    for (std::uint64_t i = 0; i < vocab_size; i++) {
        impl::token_data &token = impl_->tokens[static_cast<std::size_t>(i)];
        std::string_view source = (*token_strings)[static_cast<std::size_t>(i)];

        if (source.empty()) {
            token.text = "[EMPTY_" + std::to_string(i) + "]";
        } else {
            token.text.assign(source);
        }

        token.score = scores ? (*scores)[static_cast<std::size_t>(i)] : 0.0f;

        token.attr = token_types
                         ? token_type_to_attr(
                               (*token_types)[static_cast<std::size_t>(i)])
                         : token_attr_normal;

        impl_->vocab_table_insert(token.text.data(),
                                  static_cast<std::uint32_t>(token.text.size()),
                                  static_cast<std::uint32_t>(i));
    }

    impl_->merge_table.resize(table_capacity_for(merges->size()));

    for (std::uint64_t i = 0; i < merges->size(); i++) {
        std::string_view merge = (*merges)[static_cast<std::size_t>(i)];

        if (merge.empty()) {
            continue;
        }

        const std::size_t separator = merge.find(' ', 1);

        if (separator == std::string_view::npos) {
            continue;
        }

        impl_->merge_table_insert(
            merge.data(), separator, merge.data() + separator + 1,
            merge.size() - separator - 1, static_cast<std::int32_t>(i));
    }

    for (std::uint32_t i = 0; i < impl_->vocab_size; i++) {
        if (impl_->tokens[i].attr &
            (token_attr_control | token_attr_user_defined |
             token_attr_unknown)) {
            impl_->special_ids.push_back(i);
        }
    }

    std::sort(impl_->special_ids.begin(), impl_->special_ids.end(),
              [this](std::uint32_t a, std::uint32_t b) {
                  const std::uint32_t a_length =
                      static_cast<std::uint32_t>(impl_->tokens[a].text.size());

                  const std::uint32_t b_length =
                      static_cast<std::uint32_t>(impl_->tokens[b].text.size());

                  return a_length > b_length || (a_length == b_length && a < b);
              });
}

bpe_vocab::~bpe_vocab() = default;

bpe_vocab::bpe_vocab(bpe_vocab &&other) noexcept
    : impl_(std::move(other.impl_)) {
    other.impl_ = std::make_unique<impl>();
}

bpe_vocab &bpe_vocab::operator=(bpe_vocab &&other) noexcept {
    if (this != &other) {
        impl_ = std::move(other.impl_);
        other.impl_ = std::make_unique<impl>();
    }

    return *this;
}

std::uint32_t bpe_vocab::size() const { return impl_->vocab_size; }

std::string_view bpe_vocab::text(std::uint32_t id) const {
    if (id >= impl_->vocab_size) {
        return {};
    }

    return impl_->tokens[id].text;
}

bool bpe_vocab::is_control(std::uint32_t id) const {
    if (id >= impl_->vocab_size) {
        return false;
    }

    return (impl_->tokens[id].attr &
            (token_attr_control | token_attr_unknown)) != 0u;
}

const std::vector<std::uint32_t> &bpe_vocab::specials() const {
    return impl_->special_ids;
}

void bpe_vocab::encode_word(const char *text, std::uint64_t offset,
                            std::uint64_t length,
                            std::vector<std::uint32_t> &out) const {
    impl_->bpe_word(text, offset, length, out);
}

void bpe_vocab::append_piece(std::uint32_t id, bool special,
                             std::string &out) const {
    impl_->token_piece(id, special, out);
}

} // namespace mano::inference::text
