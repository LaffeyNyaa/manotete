#ifndef MANO_INFERENCE_API_H
#define MANO_INFERENCE_API_H

#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/api_types.h"
#include "manotete/inference/status.h"

#ifdef _WIN32
#define MANO_API __declspec(dllexport)
#else
#define MANO_API __attribute__((visibility("default")))
#endif

/// The engine loads each entry from the shared library at run time by its exact
/// C symbol name.

/// Routes the module's diagnostic records to the game's log. Call it before
/// `mano_create_translation`; a NULL callback silences them.
MANO_API void mano_set_log(mano_log_callback_t callback, void *userdata);

/// Destroys the session; accepts NULL. The device is released last.
MANO_API void mano_destroy(struct mano_inference *inference);

/// Releases a buffer the module handed out through its C ABI.
MANO_API void mano_free(void *memory);

/// Creates a session hosting only the translation model, loading it from
/// `model_path` immediately. Returns NULL when something fails or when
/// `cancelled` reports true while it is still loading.
MANO_API struct mano_inference *
mano_create_translation(const char *model_path, int32_t gpu_layers,
                        mano_cancelled_fn_t cancelled,
                        void *cancelled_userdata);

/// Loads the translation model into a session that released it earlier.
/// Repeated calls while it is loaded succeed without reloading. Returns OK,
/// or an error when something fails or when `cancelled` reports true while
/// it is still loading.
MANO_API mano_status_t mano_load_translation(struct mano_inference *inference,
                                             const char *model_path,
                                             int32_t gpu_layers,
                                             mano_cancelled_fn_t cancelled,
                                             void *cancelled_userdata);

/// Releases the translation model and reclaims only its own buffers.
MANO_API void mano_unload_translation(struct mano_inference *inference);

/// Translates text into the given language, preferring the supplied terms.
/// On OK the session hands the result out NUL-terminated through `out_text`,
/// which the caller releases with `mano_free`; otherwise `out_text` is NULL.
MANO_API mano_status_t mano_translate(
    struct mano_inference *inference, const char *text,
    const char *target_language, const mano_term_t *terms, size_t term_count,
    mano_cancelled_fn_t cancelled, void *cancelled_userdata, char **out_text);

#endif // MANO_INFERENCE_API_H
