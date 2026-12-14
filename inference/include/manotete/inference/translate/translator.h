#ifndef MANOTETE_INFERENCE_TRANSLATE_TRANSLATOR_H
#define MANOTETE_INFERENCE_TRANSLATE_TRANSLATOR_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include "manotete/inference/ops/sampler.h"

namespace manotete::inference {
namespace gpu {
class device;
}
namespace text {
class tokenizer;
}
} // namespace manotete::inference

namespace manotete::inference::translate {
struct term_view {
    std::string_view source;
    std::string_view target;
};

/** Packed so a request can never feed the utterance to a language slot. */
struct translation_request {
    std::string_view text;
    std::string_view source_language;
    std::string_view target_language;
};

/** The hunyuan-dense translation model; construction throws std::runtime_error
    when loading fails. */
class translator {
  public:
    /** The path reaches the C open call through the container, so the view
        must be NUL-terminated: only views of whole strings or literals are
        usable. */
    explicit translator(std::string_view path);

    ~translator();

    translator(const translator &) = delete;
    translator &operator=(const translator &) = delete;
    translator(translator &&) = delete;
    translator &operator=(translator &&) = delete;

    /** Teacher forces a prompt after the longest KV prefix shared with the
        previous prompt, so a repeated instruction block is not run again. */
    void prefill_prompt(std::span<const std::uint32_t> tokens);

    void step(std::uint32_t token);

    std::size_t gpu_plan_layers(std::size_t budget_bytes,
                                std::size_t *out_bytes) const;

    [[nodiscard]] std::size_t gpu_fixed_bytes() const;

    /** Makes layers resident on the device, which must outlive the model. */
    std::uint32_t gpu_attach(gpu::device &device,
                             std::uint32_t requested_layers);

    void gpu_detach();

    /** Replicates the prompt format, sampling chain and postprocessing of the
        historical llama.cpp translator, so output stays comparable with it. */
    std::string translate(text::tokenizer &tok,
                          const translation_request &request,
                          std::span<const term_view> terms,
                          const ops::sampler_params *params,
                          const std::function<bool()> &cancelled);

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};
} // namespace manotete::inference::translate

#endif // MANOTETE_INFERENCE_TRANSLATE_TRANSLATOR_H
