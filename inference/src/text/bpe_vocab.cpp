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
    impl_->state.load(gguf);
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

std::uint32_t bpe_vocab::size() const { return impl_->state.size(); }

std::string_view bpe_vocab::text(std::uint32_t id) const {
    return impl_->state.text(id);
}

bool bpe_vocab::is_control(std::uint32_t id) const {
    return impl_->state.is_control(id);
}

const std::vector<std::uint32_t> &bpe_vocab::specials() const {
    return impl_->state.specials();
}

void bpe_vocab::encode_word(std::string_view text, const text_window &word,
                            std::vector<std::uint32_t> &out) const {
    impl_->state.encode_word(text, word, out);
}

void bpe_vocab::append_piece(std::uint32_t id, bool special,
                             std::string &out) const {
    impl_->state.append_piece(id, special, out);
}
} // namespace manotete::inference::text
