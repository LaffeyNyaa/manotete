#ifndef MANOTETE_INFERENCE_API_H
#define MANOTETE_INFERENCE_API_H

#include <cstddef>
#include <cstdint>

#include "manotete/inference/api_types.h"

#ifdef _WIN32
#define MANOTETE_INFERENCE_API __declspec(dllexport)
#else
#define MANOTETE_INFERENCE_API __attribute__((visibility("default")))
#endif

extern "C" {

/// Routes the module's diagnostic records to the game's log. Call it before
/// manotete_inference_create_translation; a null callback silences them.
MANOTETE_INFERENCE_API void
manotete_inference_set_log(manotete_log_callback callback, void *userdata);

/// Destroys the session; accepts nullptr. The device is released last.
MANOTETE_INFERENCE_API void
manotete_inference_destroy(struct manotete_inference *inference);

MANOTETE_INFERENCE_API void manotete_inference_free(void *memory);

/// Creates a session hosting only the translation model, loading it from
/// `model_path` immediately. Returns nullptr when something fails or when
/// `cancelled` reports true while it is still loading.
/// @throws std::bad_alloc when a container or string grows.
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
