#ifndef MANO_INFERENCE_LOG_SINK_H
#define MANO_INFERENCE_LOG_SINK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/inference/api_types.h"

/// Holds the one callback the game installed for the module's diagnostics and
/// forwards every record to it. Records carry a stage and up to three numbers
/// or one path, never a finished sentence: the game owns the wording.
typedef struct mano_log_sink mano_log_sink_t;

/// @return The process-wide sink; it is a zero-initialised static, so it always
/// exists and never needs releasing.
mano_log_sink_t *mano_log_sink_instance(void);

/// Replaces the installed callback; a NULL callback drops every later record.
/// @param sink Sink to configure.
/// @param callback Sink receiving records, or NULL to silence them.
/// @param userdata Opaque value handed back to `callback`.
void mano_log_sink_install(mano_log_sink_t *sink, mano_log_callback_t callback,
                           void *userdata);

/// Reports a stage whose sentence carries no value.
void mano_log_sink_record(mano_log_sink_t *sink, mano_log_level_t level,
                          mano_log_stage_t stage);

/// Reports a stage whose sentence prints a path or a model part name.
/// @param text Borrowed text of `text_size` bytes; it is copied into a
/// NUL-terminated buffer for the callback, and an empty text is reported as
/// NULL.
void mano_log_sink_record_text(mano_log_sink_t *sink, mano_log_level_t level,
                               mano_log_stage_t stage, const char *text,
                               size_t text_size);

/// Reports a stage whose sentence prints up to three integers; only the fields
/// that sentence names are read, so a caller passes 0 for the rest.
void mano_log_sink_record_values(mano_log_sink_t *sink, mano_log_level_t level,
                                 mano_log_stage_t stage, int64_t first,
                                 int64_t second, int64_t third);

/// Reports how long a step took, as the first integer of the stage.
/// @param start_ms Timestamp taken with `mano_log_sink_now_ms`.
void mano_log_sink_elapsed(mano_log_sink_t *sink, mano_log_level_t level,
                           mano_log_stage_t stage, uint64_t start_ms);

/// @return A monotonic timestamp in milliseconds.
uint64_t mano_log_sink_now_ms(void);

#endif // MANO_INFERENCE_LOG_SINK_H
