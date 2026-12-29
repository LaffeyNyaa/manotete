#ifndef MANO_ENGINE_CORE_LOG_H
#define MANO_ENGINE_CORE_LOG_H

#include <stddef.h>

#include "manotete/engine/core/log_types.h"

/// @return The bracketed tag for `level` in console and log-file records.
const char *mano_log_level_name(mano_log_level_t level);

/// @return The current wall-clock time split into calendar fields.
mano_log_calendar_t mano_log_now_calendar(void);

/// Writes `size` bytes at `text` to the console and the current log file,
/// tagging every line with its timestamp and level; a multi-line body yields
/// one record per line. A NULL sink state leaves the call a no-op.
void mano_log_write(mano_log_level_t level, const char *text, size_t size);

/// Flushes and closes the log file; later writes stay console-only.
void mano_log_close(void);

/// Writes the localized text of `key` at `level`. `key` is a NUL-terminated
/// catalog key, never a format template.
void mano_log_message(mano_log_level_t level, const char *key);

/// Writes the localized text of `key` at `level`, rendered through the
/// catalog template with the `printf` arguments that follow. A template whose
/// conversions do not match the arguments degrades to its own text instead of
/// failing.
void mano_log_message_args(mano_log_level_t level, const char *key, ...);

#endif // MANO_ENGINE_CORE_LOG_H
