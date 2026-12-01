#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <string_view>

#include "mano/inference/ops/sampler.h"

namespace mano::inference {
namespace gpu {
class device;
}
namespace text {
class tokenizer;
}
} // namespace mano::inference

namespace mano::inference::translate {

/** One chat message fed to the applied chat template. */
struct message {
    std::string_view role;
    std::string_view content;
};

/** One term the translation should prefer. */
struct term_view {
    std::string_view source;
    std::string_view target;
};

/**
 * hunyuan-dense translation model with its key value caches. Construction
 * throws std::runtime_error when loading fails.
 */
class translator {
  public:
    explicit translator(const std::string &path);
    ~translator();

    translator(const translator &) = delete;
    translator &operator=(const translator &) = delete;

    /**
     * Teacher forces a prompt after the longest key value prefix shared with
     * the previous prompt, so a repeated instruction block is not run again.
     */
    void prefill_prompt(std::span<const std::uint32_t> tokens);

    /** Advances the generation by one token. */
    void step(std::uint32_t token);

    std::size_t gpu_plan_layers(std::size_t budget_bytes,
                                std::size_t *out_bytes) const;

    std::size_t gpu_fixed_bytes() const;

    /** Makes layers resident on the device, which must outlive the model. */
    std::uint32_t gpu_attach(gpu::device &device,
                             std::uint32_t gpu_layer_count);

    void gpu_detach();

    /**
     * Translates text with the model, replicating the prompt format, sampling
     * chain and postprocessing of the historical llama.cpp translator.
     */
    std::string translate(text::tokenizer &tok, std::string_view text,
                          std::string_view source_language,
                          std::string_view target_language,
                          std::span<const term_view> terms,
                          const ops::sampler_params *params,
                          const std::function<bool()> &cancelled);

  private:
    struct impl;

    std::unique_ptr<impl> impl_;
};

/**
 * Applies the chat template to messages following the llama.cpp rendering for
 * the hunyuan-dense format.
 */
std::string chat_template(std::string_view template_text,
                          std::span<const message> messages,
                          bool add_assistant);

} // namespace mano::inference::translate
