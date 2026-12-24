#ifndef MANOTETE_INFERENCE_SESSION_H
#define MANOTETE_INFERENCE_SESSION_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string_view>

namespace manotete::inference {
inline constexpr std::size_t translation_compute_bytes =
    static_cast<std::size_t>(128) * 1024 * 1024;

namespace text {
class tokenizer;
}

namespace translate {
class translator;
}
} // namespace manotete::inference

/// One inference session. The device is declared first in the pimpl so it is
/// destroyed last and always outlives the models that borrow it.
struct manotete_inference {
    manotete_inference();
    ~manotete_inference();

    manotete_inference(const manotete_inference &) = delete;
    manotete_inference(manotete_inference &&) = delete;
    manotete_inference &operator=(const manotete_inference &) = delete;
    manotete_inference &operator=(manotete_inference &&) = delete;

    /// @return True once a lost device was reported; no further work runs.
    [[nodiscard]] bool device_lost();

    /// @return Bytes the model may claim after the renderer reserve.
    /// @throws std::bad_alloc when a container or string grows.
    std::size_t prepare_device(std::int32_t gpu_layers);

    /// Translation layers that fit beside what the session already holds, after
    /// the renderer reserve that prepare_device kept out of the budget.
    /// @throws std::bad_alloc when a container or string grows.
    [[nodiscard]] std::uint32_t translation_plan(
        const manotete::inference::translate::translator &model) const;

    /// Loads the translator and tokenizer from the given GGUF path.
    /// @param path NUL-terminated GGUF file path.
    /// @throws std::runtime_error on IO or format errors, or
    /// manotete::inference::cancelled_error.
    void load_translation_weights(std::string_view path);

    /// Attaches pending translation weights to the device and commits them.
    /// @param gpu_layers Requested GPU layer count; zero skips attachment.
    /// @throws manotete::inference::cancelled_error or any exception from the
    /// GPU device.
    void attach_translation(std::int32_t gpu_layers);

    /// Checks cancellation and records the ready stage after a load.
    /// @throws manotete::inference::cancelled_error.
    static void finish_translation_load();

    void unload_translation();

    [[nodiscard]] bool has_translation() const;
    [[nodiscard]] bool has_translation_tokenizer() const;
    [[nodiscard]] manotete::inference::translate::translator &translation();
    [[nodiscard]] manotete::inference::text::tokenizer &translation_tokenizer();

  private:
    struct impl;
    std::unique_ptr<impl> impl_;
};

#endif // MANOTETE_INFERENCE_SESSION_H
