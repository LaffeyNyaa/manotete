#ifndef MANOTETE_INFERENCE_TEXT_BPE_VOCAB_H
#define MANOTETE_INFERENCE_TEXT_BPE_VOCAB_H

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/inference/model/gguf.h"
#include "manotete/inference/text/text_window.h"

namespace manotete::inference::text {
/// The token vocabulary and merge table of a byte level BPE tokenizer.
class bpe_vocab {
  public:
    bpe_vocab();

    explicit bpe_vocab(const model::gguf &gguf);

    ~bpe_vocab();

    bpe_vocab(bpe_vocab &&other) noexcept;
    bpe_vocab &operator=(bpe_vocab &&other) noexcept;

    bpe_vocab(const bpe_vocab &) = delete;
    bpe_vocab &operator=(const bpe_vocab &) = delete;

    [[nodiscard]] std::uint32_t size() const;

    /// @return Token text, or empty when `id` is out of range.
    [[nodiscard]] std::string_view text(std::uint32_t id) const;

    [[nodiscard]] bool is_control(std::uint32_t id) const;

    /// @return Special token ids ordered by descending text length.
    [[nodiscard]] const std::vector<std::uint32_t> &specials() const;

    /// Encodes one word and appends its token ids to out, never clearing it.
    /// @throws std::bad_alloc when a container or string grows.
    void encode_word(std::string_view text, const text_window &word,
                     std::vector<std::uint32_t> &out) const;

    /// @param special Whether to emit control and unknown tokens.
    void append_piece(std::uint32_t id, bool special, std::string &out) const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::inference::text

#endif // MANOTETE_INFERENCE_TEXT_BPE_VOCAB_H
