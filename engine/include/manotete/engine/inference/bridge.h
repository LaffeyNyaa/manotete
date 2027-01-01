#ifndef MANO_ENGINE_INFERENCE_BRIDGE_H
#define MANO_ENGINE_INFERENCE_BRIDGE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/term.h"
#include "manotete/engine/core/text_result_types.h"
#include "manotete/engine/inference/bridge_types.h"
#include "manotete/engine/inference/module_abi_types.h"

/// Reports whether the shared library and the translation model are present
/// next to the executable.
bool mano_bridge_translation_available(void);

/// Opens a session hosting only the translation model, loading it immediately.
/// @param cancelled Polled while the model loads; may be NULL.
/// @param cancelled_user Passed back unchanged to `cancelled`.
/// @return OK with `bridge` set; ERR_NOT_FOUND when the module or the model is
/// missing next to the executable; ERR_ALLOC when memory runs out; ERR_IO when
/// the module fails to load; or ERR_STATE when the module lacks a required
/// export or cannot create the session.
mano_bridge_result_t mano_bridge_translation_only(mano_cancelled_fn_t cancelled,
                                                  void *cancelled_user);

/// Unloads the translation model when it is loaded, destroys the module's
/// session and releases the module; NULL is a no-op.
void mano_bridge_destroy(mano_bridge_t *bridge);

/// Loads the translation model into a session that released it earlier;
/// repeated calls while it is loaded succeed without reloading.
/// @param bridge Session handle.
/// @param cancelled Polled while the model loads; may be NULL.
/// @param cancelled_user Passed back unchanged to `cancelled`.
/// @return OK when the model is loaded; ERR_INVALID for a NULL bridge;
/// ERR_STATE on failure or cancellation.
mano_status_t mano_bridge_load_translation(mano_bridge_t *bridge,
                                           mano_cancelled_fn_t cancelled,
                                           void *cancelled_user);

/// @return True when the translation model is loaded.
bool mano_bridge_translation_ready(const mano_bridge_t *bridge);

/// Translates `text` into `target_language`, preferring the supplied glossary
/// terms.
/// @param bridge Session handle.
/// @param text Borrowed source text; NULL counts as empty when `text_size` is
/// zero. The module receives a NUL-terminated copy.
/// @param text_size Byte length of `text`.
/// @param target_language Borrowed language name; an empty value fails.
/// @param target_language_size Byte length of `target_language`.
/// @param terms Borrowed glossary entries; NULL is allowed only when
/// `term_count` is zero. Each text is truncated to the ABI field's capacity.
/// @param term_count Number of entries in `terms`.
/// @param cancelled Polled while translating; may be NULL.
/// @param cancelled_user Passed back unchanged to `cancelled`.
/// @return OK and the translated text, which the caller frees with `free` and
/// which is empty when the module returned no text; ERR_INVALID for a NULL
/// bridge or terms list, for an empty language, or when `text` is NULL and
/// `text_size` is not zero; ERR_STATE when the model is not loaded or the
/// module cancelled or failed the call; or ERR_ALLOC.
mano_text_result_t
mano_bridge_translate(mano_bridge_t *bridge, const char *text, size_t text_size,
                      const char *target_language, size_t target_language_size,
                      const mano_glossary_term_t *terms, size_t term_count,
                      mano_cancelled_fn_t cancelled, void *cancelled_user);

#endif // MANO_ENGINE_INFERENCE_BRIDGE_H
