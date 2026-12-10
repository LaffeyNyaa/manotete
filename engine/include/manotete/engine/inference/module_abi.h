#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <string>

#include "manotete/inference/api.h"

namespace manotete::engine::inference::detail {

#if defined(_WIN32)

/** File name of the shared inference library, resolved next to the
    executable. */
inline constexpr const char *inference_module = "manotete_inference.dll";

#else

inline constexpr const char *inference_module = "libmanotete_inference.so";

#endif

/** The speech models the module opens, relative to the executable. */
inline constexpr const char *inference_backbone =
    "models/Qwen3-TTS-12Hz-0.6B-Base-Q4_K_M.gguf";

inline constexpr const char *inference_mmproj =
    "models/mmproj-Qwen3-TTS-12Hz-0.6B-Base-Q4_K_M.gguf";

inline constexpr const char *inference_translation =
    "models/Hy-MT2-1.8B-Q4_K_M.gguf";

/** How many layers the module offloads: every one it can fit. */
inline constexpr std::int32_t inference_gpu_layers = -1;

/** One glossary entry in the module's C ABI; the fixed arrays keep the struct
    free of allocation so it crosses the library boundary unchanged. */
struct term_blob {
    char source[256];
    char target[256];
};

static_assert(sizeof(term_blob) == 512);

using create_fn = manotete_inference *(*)(const char *backbone_path,
                                          const char *mmproj_path,
                                          std::int32_t gpu_layers,
                                          bool (*cancelled)(void *), void *);

using create_translation_fn = manotete_inference *(*)(const char *model_path,
                                                      std::int32_t gpu_layers,
                                                      bool (*cancelled)(void *),
                                                      void *);

using destroy_fn = void (*)(manotete_inference *handle);

using synthesize_stream_fn =
    bool (*)(manotete_inference *handle, const char *text, const char *language,
             const void *speaker_data, std::size_t speaker_size,
             bool (*cancelled)(void *), void *cancelled_userdata,
             manotete_audio_chunk_callback on_chunk, void *chunk_userdata);

using prepare_speaker_fn = bool (*)(manotete_inference *handle,
                                    const void *speaker_data,
                                    std::size_t speaker_size,
                                    bool (*cancelled)(void *), void *);

using extract_speaker_fn = bool (*)(manotete_inference *handle,
                                    const void *speaker_data,
                                    std::size_t speaker_size,
                                    bool (*cancelled)(void *), void *,
                                    float **out_embedding,
                                    std::size_t *out_float_count);

using inject_speaker_fn = bool (*)(manotete_inference *handle,
                                   const float *embedding,
                                   std::size_t float_count,
                                   const void *speaker_data,
                                   std::size_t speaker_size);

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

using chunk_handler =
    std::function<void(const float *, std::size_t, std::int32_t)>;

/** Copies `text` into one fixed ABI field, truncating and terminating it. */
void copy_term_text(char (&destination)[256], const std::string &text);

/** The module's diagnostic records, forwarded into the engine's log. */
void log_trampoline(void *userdata, manotete_log_level level,
                    manotete_log_stage stage, std::int64_t first,
                    std::int64_t second, std::int64_t third, const char *text);

/** The cancellation callback the module runs; `userdata` is the function
    handed over through `cancel_userdata`. */
bool cancel_trampoline(void *userdata);

/** Hands a cancellation function to the C ABI, which only calls it while the
    surrounding call runs, so the pointer never outlives the caller's. */
void *cancel_userdata(const std::function<bool()> &cancelled);

void chunk_trampoline(void *userdata, const float *samples,
                      std::size_t frame_count, std::int32_t sample_rate);

/** Hands a chunk handler to the C ABI under the same lifetime rule as
    `cancel_userdata`. */
void *chunk_userdata(const chunk_handler &on_chunk);

/** Resolves `relative` against the executable's directory; empty when the file
    is missing. */
std::string locate(const char *relative);

/** The directory of the digest memo cache; empty when the user data directory
    is unavailable. */
std::string digest_memo_directory();

} // namespace manotete::engine::inference::detail
