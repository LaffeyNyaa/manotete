#ifndef MANOTETE_INFERENCE_API_TYPES_H
#define MANOTETE_INFERENCE_API_TYPES_H

#include <array>
#include <cstdint>

struct manotete_inference;

/// A phrase and the wording the game prefers instead of it. Both arrays are
/// NUL-terminated C strings: the layout is pinned for the C ABI, so a reader
/// must take their length from the terminator and not from a stored count.
struct manotete_inference_term {
    std::array<char, 256> source;
    std::array<char, 256> target;
};

extern "C" {

/// How much a diagnostic record matters to the player.
enum class manotete_log_level : std::int32_t { Info = 0, Warning, Error };

/// Identifies the record; the game maps it to the localized sentence it
/// prints, together with the values and the text the record carries.
enum class manotete_log_stage : std::int32_t {
    ModelPathMissing = 0,
    GgufParsed,
    TranslationLoading,
    TranslationWeightsLoaded,
    TranslationGpuAttached,
    TranslationModelReady,
    TranslationLoadingCancelled,
    TranslationLoadingFailed,
    VramBudget,
    GpuAttachError,
    TranslationCancelled,
    TranslationFailed,
    ArenaOverflow,
    DeviceLost,
    /// Appended error categories so earlier numeric codes keep their meaning.
    TranslationRequestInvalid,
    TranslationGpuAttachFailed,
    GpuDeviceCreateFailed,
};

/// Sink that receives one diagnostic record at a time. `stage` chooses the
/// sentence the game prints; only the fields that sentence needs are filled.
/// `text` carries a path or a model part name, never a sentence, and is null
/// when unused.
using manotete_log_callback = void (*)(void *userdata, manotete_log_level level,
                                       manotete_log_stage stage,
                                       std::int64_t first, std::int64_t second,
                                       std::int64_t third, const char *text);

} // extern "C"

#endif // MANOTETE_INFERENCE_API_TYPES_H
