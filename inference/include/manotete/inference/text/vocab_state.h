#ifndef MANOTETE_INFERENCE_TEXT_VOCAB_STATE_H
#define MANOTETE_INFERENCE_TEXT_VOCAB_STATE_H

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "manotete/inference/text/text_window.h"
#include "manotete/inference/text/vocab_state_types.h"

namespace manotete::inference::model {
class gguf;
}

namespace manotete::inference::text {
/// FNV-1a over a byte block: the tables hash raw token bytes with embedded
/// separators, not text, so the length travels in the span.
std::uint64_t vocab_hash_bytes(std::span<const char> bytes);

/// Vocabulary and merge tables behind one bpe_vocab handle.
class vocab_state {
  public:
    vocab_state();
    ~vocab_state();

    vocab_state(const vocab_state &) = delete;
    vocab_state(vocab_state &&) = delete;
    vocab_state &operator=(const vocab_state &) = delete;
    vocab_state &operator=(vocab_state &&) = delete;

    /// @param gguf Parsed container holding the tokenizer metadata.
    /// @throws std::runtime_error on missing, short or oversized tables.
    void load(const model::gguf &gguf);

    /// Encodes one word and appends its token ids to out, never clearing it.
    /// @param text Full UTF-8 text the word window points into.
    /// @param word Byte offset and length of the word within text.
    /// @param out Receiver for the token ids.
    /// @throws std::bad_alloc when a container or string grows.
    void encode_word(std::string_view text, const text_window &word,
                     std::vector<std::uint32_t> &out) const;

    /// Appends the text that id stands for; control and unknown tokens only
    /// when special is set.
    void append_piece(std::uint32_t id, bool special, std::string &out) const;

    [[nodiscard]] std::uint32_t size() const;
    [[nodiscard]] std::string_view text(std::uint32_t id) const;
    [[nodiscard]] bool is_control(std::uint32_t id) const;
    [[nodiscard]] const std::vector<std::uint32_t> &specials() const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::inference::text

#endif // MANOTETE_INFERENCE_TEXT_VOCAB_STATE_H
