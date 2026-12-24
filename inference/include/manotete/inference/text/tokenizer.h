#ifndef MANOTETE_INFERENCE_TEXT_TOKENIZER_H
#define MANOTETE_INFERENCE_TEXT_TOKENIZER_H

#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace manotete::inference::text {
/// GPT-2 byte level BPE tokenizer bound to one GGUF vocabulary.
class tokenizer {
  public:
    /// The path is handed to the container's C open call, so the view must be
    /// NUL-terminated: only views of whole strings or literals are usable.
    /// @throws std::runtime_error or std::bad_alloc on failure.
    explicit tokenizer(std::string_view path);

    ~tokenizer();

    tokenizer(const tokenizer &) = delete;
    tokenizer &operator=(const tokenizer &) = delete;
    tokenizer(tokenizer &&) = delete;
    tokenizer &operator=(tokenizer &&) = delete;

    [[nodiscard]] std::uint32_t vocab_size() const;
    [[nodiscard]] std::int64_t bos_id() const;
    [[nodiscard]] std::int64_t eos_id() const;
    [[nodiscard]] bool add_bos() const;

    /// Encodes UTF-8 text. When parse_special is set, special token text is
    /// kept as whole special tokens; when add_special is set the sequence
    /// tokens from the metadata wrap the result.
    /// @throws std::invalid_argument or std::bad_alloc on failure.
    [[nodiscard]] std::vector<std::uint32_t>
    encode(std::string_view text, bool parse_special, bool add_special) const;

    /// @return Token text, or empty when `id` is out of range.
    [[nodiscard]] std::string_view token_text(std::uint32_t id) const;

    /// Decodes tokens into UTF-8 text; tokens that are not plain text are
    /// skipped unless special is set.
    /// @throws std::out_of_range or std::bad_alloc on failure.
    [[nodiscard]] std::string decode(const std::vector<std::uint32_t> &tokens,
                                     bool special) const;

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};
} // namespace manotete::inference::text

#endif // MANOTETE_INFERENCE_TEXT_TOKENIZER_H
