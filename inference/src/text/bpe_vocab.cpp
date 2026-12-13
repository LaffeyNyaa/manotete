#include "manotete/inference/text/bpe_vocab.h"

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "manotete/inference/text/vocab_state.h"

namespace manotete::inference::text {
struct bpe_vocab::impl {
    vocab_state state;
};

bpe_vocab::bpe_vocab() : impl_(std::make_unique<impl>()) {}

bpe_vocab::bpe_vocab(const model::gguf &gguf)
    : impl_(std::make_unique<impl>()) {
    vocab_load(impl_->state, gguf);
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

std::uint32_t bpe_vocab::size() const { return impl_->state.vocab_size; }

std::string_view bpe_vocab::text(std::uint32_t id) const {
    if (id >= impl_->state.vocab_size) {
        return {};
    }

    return impl_->state.tokens.at(id).text;
}

bool bpe_vocab::is_control(std::uint32_t id) const {
    if (id >= impl_->state.vocab_size) {
        return false;
    }

    return (impl_->state.tokens.at(id).attr &
            (token_attr_control | token_attr_unknown)) != 0u;
}

const std::vector<std::uint32_t> &bpe_vocab::specials() const {
    return impl_->state.special_ids;
}

void bpe_vocab::encode_word(const char *text, std::uint64_t offset,
                            std::uint64_t length,
                            std::vector<std::uint32_t> &out) const {
    vocab_encode_word(impl_->state, text,
                      text_window{.offset = offset, .length = length}, out);
}

void bpe_vocab::append_piece(std::uint32_t id, bool special,
                             std::string &out) const {
    vocab_append_piece(impl_->state, id, special, out);
}
} // namespace manotete::inference::text
