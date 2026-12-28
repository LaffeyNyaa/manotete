#ifndef MANOTETE_ENGINE_INFERENCE_MODULE_ABI_H
#define MANOTETE_ENGINE_INFERENCE_MODULE_ABI_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <string_view>

#include "manotete/inference/api.h"

namespace manotete::engine::inference {
#ifdef _WIN32

/// File name of the shared inference library, resolved next to the
/// executable. A view because the name never changes and the loader only
/// reads it.
inline constexpr std::string_view inference_module = "manotete_inference.dll";

#else

inline constexpr std::string_view inference_module = "libmanotete_inference.so";

#endif

/// The translation model the module opens, relative to the executable. A view
/// because it is only ever joined onto the executable's directory.
inline constexpr std::string_view inference_translation =
    "models/Hy-MT2-1.8B-Q4_K_M.gguf";

/// How many layers the module offloads: every one it can fit.
inline constexpr std::int32_t inference_gpu_layers = -1;

/// One glossary entry in the module's C ABI; the fixed arrays keep the struct
/// free of allocation so it crosses the library boundary unchanged.
struct term_blob {
    std::array<char, 256> source;
    std::array<char, 256> target;
};

static_assert(sizeof(term_blob) == 512);

using create_translation_fn = manotete_inference *(*)(const char *model_path,
                                                      std::int32_t gpu_layers,
                                                      bool (*cancelled)(void *),
                                                      void *);

using destroy_fn = void (*)(manotete_inference *handle);

using free_fn = void (*)(void *memory);

using load_translation_fn = bool (*)(manotete_inference *handle,
                                     const char *model_path,
                                     std::int32_t gpu_layers,
                                     bool (*cancelled)(void *), void *);

using unload_translation_fn = void (*)(manotete_inference *handle);

using translate_fn = bool (*)(manotete_inference *handle, const char *text,
                              const char *target_language,
                              const term_blob *terms, std::size_t term_count,
                              bool (*cancelled)(void *),
                              void *cancelled_userdata, char **out_text);

using set_log_fn = void (*)(manotete_log_callback callback, void *userdata);

/// Helpers that bridge engine state into the inference module's C ABI.
class module_abi {
  public:
    /// Copies `text` into one fixed ABI field, truncating and terminating it.
    static void copy_term_text(std::span<char> destination,
                               const std::string &text);

    /// Hands a cancellation function to the C ABI, which only calls it while
    /// the surrounding call runs, so the pointer never outlives the caller's.
    /// @throws std::bad_alloc when a container or string grows.
    static void *cancel_userdata(std::function<bool()> &cancelled);

    /// Resolves `relative` against the executable's directory; empty when the
    /// file is missing. The relative part is a view because every caller passes
    /// a constant that outlives the call.
    static std::string locate(std::string_view relative);

    /// The module's diagnostic records, forwarded into the engine's log.
    static void log_trampoline(void *userdata, manotete_log_level level,
                               manotete_log_stage stage, std::int64_t first,
                               std::int64_t second, std::int64_t third,
                               const char *text);

    /// The cancellation callback the module runs; `userdata` is the function
    /// handed over through `cancel_userdata`.
    /// @throws std::bad_alloc when a container or string grows.
    static bool cancel_trampoline(void *userdata);

    static void forward_log(manotete_log_level level, manotete_log_stage stage,
                            std::int64_t first, std::int64_t second,
                            std::int64_t third, std::string_view text);
};
} // namespace manotete::engine::inference

#endif // MANOTETE_ENGINE_INFERENCE_MODULE_ABI_H
