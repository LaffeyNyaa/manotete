#ifndef MANOTETE_INFERENCE_API_H
#define MANOTETE_INFERENCE_API_H

#include <array>
#include <cstddef>
#include <cstdint>

#ifdef _WIN32
#define MANOTETE_INFERENCE_API __declspec(dllexport)
#else
#define MANOTETE_INFERENCE_API __attribute__((visibility("default")))
#endif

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

/// Routes the module's diagnostic records to the game's log. Call it before
/// manotete_inference_create_translation; a null callback silences them.
MANOTETE_INFERENCE_API void
manotete_inference_set_log(manotete_log_callback callback, void *userdata);

/// Destroys the session; accepts nullptr. The device is released last.
MANOTETE_INFERENCE_API void
manotete_inference_destroy(struct manotete_inference *inference);

/// Frees memory returned by the module through an out parameter.
MANOTETE_INFERENCE_API void manotete_inference_free(void *memory);

/// Creates a session hosting only the translation model, loading it from
/// `model_path` immediately. Returns nullptr when something fails or when
/// `cancelled` reports true while it is still loading.
MANOTETE_INFERENCE_API struct manotete_inference *
manotete_inference_create_translation(const char *model_path,
                                      std::int32_t gpu_layers,
                                      bool (*cancelled)(void *userdata),
                                      void *cancelled_userdata);

/// Loads the translation model into a session that released it earlier.
/// Repeated calls while it is loaded succeed without reloading.
/// Returns false when something fails or when `cancelled` reports true while
/// it is still loading.
MANOTETE_INFERENCE_API bool manotete_inference_load_translation(
    struct manotete_inference *inference, const char *model_path,
    std::int32_t gpu_layers, bool (*cancelled)(void *userdata),
    void *cancelled_userdata);

/// Releases the translation model and reclaims only its own buffers.
MANOTETE_INFERENCE_API void
manotete_inference_unload_translation(struct manotete_inference *inference);

/// Translates text into the given language, preferring the supplied terms.
MANOTETE_INFERENCE_API bool manotete_inference_translate(
    struct manotete_inference *inference, const char *text,
    const char *target_language, const struct manotete_inference_term *terms,
    std::size_t term_count, bool (*cancelled)(void *userdata),
    void *cancelled_userdata, char **out_text);

} // extern "C"

#endif // MANOTETE_INFERENCE_API_H
