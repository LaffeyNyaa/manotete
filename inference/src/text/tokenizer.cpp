#include "manotete/inference/text/tokenizer.h"

#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/inference/model/gguf.h"
#include "manotete/inference/text/bpe_vocab.h"
#include "manotete/inference/text/tokenizer_state.h"

namespace manotete::inference::text {
namespace {
/** The gguf keys the tokenizer reads; a view carries the length with each
    name, so no lookup has to measure it. */
constexpr std::string_view kv_model = "tokenizer.ggml.model";

constexpr std::string_view kv_pre = "tokenizer.ggml.pre";
constexpr std::string_view kv_bos_id = "tokenizer.ggml.bos_token_id";
constexpr std::string_view kv_eos_id = "tokenizer.ggml.eos_token_id";
constexpr std::string_view kv_add_bos = "tokenizer.ggml.add_bos_token";
constexpr std::string_view kv_add_eos = "tokenizer.ggml.add_eos_token";
} // namespace

struct tokenizer::impl {
    struct fragment {
        bool is_token;
        std::uint32_t id;
        std::uint64_t offset;
        std::uint64_t length;
    };

    bpe_vocab vocab;
    std::int64_t bos_id_value = -1;
    std::int64_t eos_id_value = -1;
    bool add_bos_value = false;
    bool add_eos_value = false;
    pre pre_tokenizer = pre::Qwen2;

    void partition_specials(const char *text, bool parse_special,
                            std::vector<fragment> &fragments) const;
};

namespace {
const char *find_substring(const char *haystack, std::uint64_t haystack_length,
                           const char *needle, std::uint64_t needle_length,
                           std::uint64_t from, std::uint64_t *out_pos) {
    if (needle_length == 0 || from > haystack_length ||
        haystack_length - from < needle_length) {
        return nullptr;
    }

    const std::span<const char> text{haystack,
                                     static_cast<std::size_t>(haystack_length)};

    const std::span<const char> pattern{
        needle, static_cast<std::size_t>(needle_length)};

    const char first = pattern.front();
    const std::uint64_t last = haystack_length - needle_length;

    for (std::uint64_t i = from; i <= last; i++) {
        const std::span<const char> window =
            text.subspan(static_cast<std::size_t>(i),
                         static_cast<std::size_t>(needle_length));

        if (window.front() == first &&
            std::memcmp(window.data(), needle, needle_length) == 0) {
            *out_pos = i;
            return window.data();
        }
    }

    return nullptr;
}
} // namespace

void tokenizer::impl::partition_specials(
    const char *text, bool parse_special,
    std::vector<tokenizer::impl::fragment> &fragments) const {
    for (std::uint32_t special_id : vocab.specials()) {
        const std::string_view special = vocab.text(special_id);

        if (!parse_special && vocab.is_control(special_id)) {
            continue;
        }

        std::vector<tokenizer::impl::fragment> next;

        for (const tokenizer::impl::fragment &fragment : fragments) {
            if (fragment.is_token) {
                next.push_back(fragment);
                continue;
            }

            std::uint64_t base = fragment.offset;
            const std::uint64_t end = fragment.offset + fragment.length;

            while (true) {
                std::uint64_t match = 0;

                if (find_substring(text, end, special.data(), special.size(),
                                   base, &match) == nullptr) {
                    if (end > base) {
                        next.push_back(tokenizer::impl::fragment{
                            .is_token = false,
                            .id = 0,
                            .offset = base,
                            .length = end - base,
                        });
                    }

                    break;
                }

                if (match > base) {
                    next.push_back(tokenizer::impl::fragment{
                        .is_token = false,
                        .id = 0,
                        .offset = base,
                        .length = match - base,
                    });
                }

                next.push_back(tokenizer::impl::fragment{
                    .is_token = true,
                    .id = special_id,
                    .offset = 0,
                    .length = 0,
                });

                base = match + special.size();
            }
        }

        fragments = std::move(next);
    }
}

tokenizer::tokenizer(const std::string &path)
    : impl_(std::make_unique<impl>()) {
    model::gguf gguf(path);

    const auto model = gguf.get_string(kv_model);

    if (!model || *model != "gpt2") {
        throw std::runtime_error("tokenizer: unsupported ggml model");
    }

    const auto pre_name = gguf.get_string(kv_pre);

    if (!pre_name) {
        throw std::runtime_error("tokenizer: missing pre tokenizer");
    }

    if (*pre_name == "qwen2") {
        impl_->pre_tokenizer = pre::Qwen2;
    } else if (*pre_name == "hunyuan-dense") {
        impl_->pre_tokenizer = pre::HunyuanDense;
    } else {
        throw std::runtime_error("tokenizer: unsupported pre tokenizer");
    }

    impl_->vocab = bpe_vocab(gguf);

    const std::uint64_t vocab_size = impl_->vocab.size();

    impl_->bos_id_value = 11 < vocab_size ? 11 : -1;
    impl_->eos_id_value = 11 < vocab_size ? 11 : -1;

    if (const auto value = gguf.get_i32(kv_bos_id)) {
        if (*value >= 0 && std::cmp_less(*value, vocab_size)) {
            impl_->bos_id_value = *value;
        }
    } else if (const auto u32_value = gguf.get_u32(kv_bos_id)) {
        if (*u32_value < vocab_size) {
            impl_->bos_id_value = static_cast<std::int64_t>(*u32_value);
        }
    }

    if (const auto value = gguf.get_i32(kv_eos_id)) {
        if (*value >= 0 && std::cmp_less(*value, vocab_size)) {
            impl_->eos_id_value = *value;
        }
    } else if (const auto u32_value = gguf.get_u32(kv_eos_id)) {
        if (*u32_value < vocab_size) {
            impl_->eos_id_value = static_cast<std::int64_t>(*u32_value);
        }
    }

    if (const auto flag = gguf.get_bool(kv_add_bos)) {
        impl_->add_bos_value = *flag;
    }

    if (const auto flag = gguf.get_bool(kv_add_eos)) {
        impl_->add_eos_value = *flag;
    }
}

tokenizer::~tokenizer() = default;

std::uint32_t tokenizer::vocab_size() const { return impl_->vocab.size(); }

std::int64_t tokenizer::bos_id() const { return impl_->bos_id_value; }

std::int64_t tokenizer::eos_id() const { return impl_->eos_id_value; }

bool tokenizer::add_bos() const { return impl_->add_bos_value; }

std::vector<std::uint32_t> tokenizer::encode(std::string_view text,
                                             bool parse_special,
                                             bool add_special) const {
    if (text.size() > 0x7FFFFFFull) {
        throw std::invalid_argument("tokenizer: text too long");
    }

    const char *data = text.data();
    const std::uint64_t length = text.size();
    std::vector<std::uint32_t> output;

    if (add_special && impl_->add_bos_value && impl_->bos_id_value >= 0) {
        output.push_back(static_cast<std::uint32_t>(impl_->bos_id_value));
    }

    if (length > 0) {
        std::vector<impl::fragment> fragments;

        fragments.push_back(impl::fragment{
            .is_token = false,
            .id = 0,
            .offset = 0,
            .length = length,
        });

        impl_->partition_specials(data, parse_special, fragments);

        for (const impl::fragment &fragment : fragments) {
            if (fragment.is_token) {
                output.push_back(fragment.id);
                continue;
            }

            const std::vector<byte_span> spans = pretokenize(
                impl_->pre_tokenizer, data, fragment.offset, fragment.length);

            for (const byte_span &span : spans) {
                impl_->vocab.encode_word(data, span.offset, span.length,
                                         output);
            }
        }
    }

    if (add_special && impl_->add_eos_value && impl_->eos_id_value >= 0) {
        output.push_back(static_cast<std::uint32_t>(impl_->eos_id_value));
    }

    return output;
}

std::string_view tokenizer::token_text(std::uint32_t id) const {
    return impl_->vocab.text(id);
}

std::string tokenizer::decode(const std::vector<std::uint32_t> &tokens,
                              bool special) const {
    std::string out;

    for (const std::uint32_t token : tokens) {
        if (token >= impl_->vocab.size()) {
            throw std::out_of_range("tokenizer: token id out of range");
        }

        impl_->vocab.append_piece(token, special, out);
    }

    return out;
}
} // namespace manotete::inference::text
