#ifndef MANO_ENGINE_CORE_LOG_STATE_H
#define MANO_ENGINE_CORE_LOG_STATE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/log_types.h"

/// Resolves a catalog key to the template text of the active language.
/// `context` is the value registered with the state. A NULL return means the
/// key is unknown and the caller keeps the key as its own text.
typedef const char *(*mano_log_localizer_t)(const char *key, size_t key_size,
                                            void *context);

/// Owns the console and the rotating log file a process writes its records to.
/// The handle is opaque; it holds the open stream, the written-byte counter and
/// every flag the rotation policy needs.
typedef struct mano_log_state mano_log_state_t;

/// Creates a sink that has not opened a file yet; the first record opens it.
/// @return The new handle, or NULL when it cannot be allocated.
mano_log_state_t *mano_log_state_create(void);

/// Releases `state`, closing its file; NULL is a no-op.
void mano_log_state_destroy(mano_log_state_t *state);

/// @return The process-wide sink every record goes through, created on first
/// use, or NULL when it cannot be allocated.
mano_log_state_t *mano_log_state_instance(void);

/// Registers the translation used by the message entry points. Passing a NULL
/// function restores untranslated keys.
void mano_log_state_set_localizer(mano_log_state_t *state,
                                  mano_log_localizer_t localizer,
                                  void *context);

/// Translates `key` through the registered localizer.
/// @return The borrowed, NUL-terminated template text, or NULL when no
/// localizer is registered or it does not know `key`.
const char *mano_log_state_localize(const mano_log_state_t *state,
                                    const char *key, size_t key_size);

/// Writes `size` bytes at `text` to the console and to the current file, one
/// prefixed record per line. A failed write never surfaces to the caller: the
/// file sink is dropped and later records stay console-only.
void mano_log_state_write(mano_log_state_t *state, mano_log_level_t level,
                          const char *text, size_t size);

/// Flushes and closes the file; later records stay console-only. NULL is a
/// no-op.
void mano_log_state_close(mano_log_state_t *state);

#endif // MANO_ENGINE_CORE_LOG_STATE_H
