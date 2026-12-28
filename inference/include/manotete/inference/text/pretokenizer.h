#ifndef MANOTETE_INFERENCE_TEXT_PRETOKENIZER_H
#define MANOTETE_INFERENCE_TEXT_PRETOKENIZER_H

#include <cstdint>
#include <memory>
#include <span>
#include <string_view>
#include <vector>

#include "manotete/inference/text/chunk_list.h"
#include "manotete/inference/text/text_window.h"
#include "manotete/inference/text/tokenizer_state.h"

namespace manotete::inference::text {
/// Splits a bounded word into pretokenization windows for the active model.
class pretokenizer {
  public:
    pretokenizer();
    ~pretokenizer();

    pretokenizer(const pretokenizer &) = delete;
    pretokenizer &operator=(const pretokenizer &) = delete;
    pretokenizer(pretokenizer &&other) noexcept;
    pretokenizer &operator=(pretokenizer &&other) noexcept;

    static std::vector<text_window> pretokenize(pre mode, std::string_view text,
                                                const text_window &word);

  private:
    using match_fn = std::uint64_t (*)(std::span<const std::uint32_t> cpts,
                                       std::uint64_t end, std::uint64_t pos);

    struct impl;
    std::unique_ptr<impl> impl_;

    static void pretokenize_qwen2(std::span<const std::uint32_t> cpts,
                                  chunk_list &chunks);

    static void hy_split_pass(chunk_list &out,
                              std::span<const std::uint32_t> cpts,
                              const chunk_list &in, match_fn match);

    static std::uint64_t hy_match_numbers(std::span<const std::uint32_t> cpts,
                                          std::uint64_t end, std::uint64_t pos);

    static std::uint64_t hy_match_cjk(std::span<const std::uint32_t> cpts,
                                      std::uint64_t end, std::uint64_t pos);

    static std::uint64_t hy_match_main(std::span<const std::uint32_t> cpts,
                                       std::uint64_t end, std::uint64_t pos);
};
} // namespace manotete::inference::text

#endif // MANOTETE_INFERENCE_TEXT_PRETOKENIZER_H
