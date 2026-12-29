#ifndef MANO_ENGINE_INFERENCE_MODULE_ABI_H
#define MANO_ENGINE_INFERENCE_MODULE_ABI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/inference/module_abi_types.h"

/// Creates a session hosting only the translation model, loading it from
/// `model_path` immediately. Returns NULL when something fails or when
/// `cancelled` reports true while it is still loading. `model_path` is
/// NUL-terminated.
typedef struct mano_inference *(*mano_create_translation_fn_t)(
    const char *model_path, int32_t gpu_layers, mano_cancelled_fn_t cancelled,
    void *cancelled_user);

/// Destroys a session; accepts NULL.
typedef void (*mano_destroy_fn_t)(struct mano_inference *inference);

/// Releases a buffer the module handed out through its C ABI.
typedef void (*mano_free_fn_t)(void *memory);

/// Loads the translation model into a session that released it earlier.
typedef bool (*mano_load_translation_fn_t)(struct mano_inference *inference,
                                           const char *model_path,
                                           int32_t gpu_layers,
                                           mano_cancelled_fn_t cancelled,
                                           void *cancelled_user);

/// Releases the translation model and reclaims only its own buffers.
typedef void (*mano_unload_translation_fn_t)(struct mano_inference *inference);

/// Translates text into the given language, preferring the supplied terms.
/// Both texts are NUL-terminated; the session hands the result out
/// NUL-terminated through `out_text`, or sets it to NULL when there is none.
typedef bool (*mano_translate_fn_t)(struct mano_inference *inference,
                                    const char *text,
                                    const char *target_language,
                                    const mano_term_t *terms, size_t term_count,
                                    mano_cancelled_fn_t cancelled,
                                    void *cancelled_user, char **out_text);

/// Routes the module's diagnostic records into the engine's log; a NULL
/// callback silences them.
typedef void (*mano_set_log_fn_t)(mano_log_callback_t callback, void *userdata);

/// Copies `text` into one fixed ABI field, truncating to one byte less than
/// `capacity` and NUL-terminating it. A zero `capacity` is untouched, and bytes
/// past the terminator are left as they were.
/// @param destination Borrowed field to write, such as one `term_blob` array.
/// @param capacity Bytes available at `destination`.
/// @param text Borrowed text; NULL is treated as empty.
/// @param size Byte length of `text`.
void mano_module_abi_copy_term_text(char *destination, size_t capacity,
                                    const char *text, size_t size);

/// Resolves `relative` against the executable's directory.
/// @param relative NUL-terminated path relative to the executable.
/// @return OK and the absolute path, which the caller frees with `free`;
/// ERR_INVALID for a NULL or empty `relative`; ERR_NOT_FOUND when the
/// executable's directory or the file is missing; or ERR_ALLOC.
mano_text_result_t mano_module_abi_locate(const char *relative);

/// Forwards one diagnostic record from the module into the engine's log,
/// selecting the localized sentence and the arguments `stage` names. A stage
/// this engine does not know is dropped.
/// @param level Severity reported by the module.
/// @param stage Stage reported by the module.
/// @param first First numeric field; meaningful only for the stages that read
/// it.
/// @param second Second numeric field.
/// @param third Third numeric field.
/// @param text Borrowed, NUL-terminated path or model part name; NULL is
/// treated as empty text.
void mano_module_abi_forward_log(mano_log_level_t level, mano_log_stage_t stage,
                                 int64_t first, int64_t second, int64_t third,
                                 const char *text);

/// The module's diagnostic callback: ignores `userdata` and forwards the
/// record.
void mano_module_abi_log_trampoline(void *userdata, mano_log_level_t level,
                                    mano_log_stage_t stage, int64_t first,
                                    int64_t second, int64_t third,
                                    const char *text);

/// The cancellation callback the module runs; `userdata` is the call's
/// `mano_cancel_gate_t`.
/// @return The probe's answer; false when no gate or probe is present.
bool mano_module_abi_cancel_trampoline(void *userdata);

#endif // MANO_ENGINE_INFERENCE_MODULE_ABI_H
