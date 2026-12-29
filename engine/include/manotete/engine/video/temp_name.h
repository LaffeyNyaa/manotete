#ifndef MANO_ENGINE_VIDEO_TEMP_NAME_H
#define MANO_ENGINE_VIDEO_TEMP_NAME_H

#include "manotete/engine/core/text_result_types.h"

/// Keeps temporary export names unique within one run, because two exports can
/// stamp the same clock tick. The handle is opaque and owns one atomic
/// counter; the process-wide one is reached through `instance`.
typedef struct mano_temp_name mano_temp_name_t;

/// @return A new counter starting at zero, or NULL when it cannot be
/// allocated.
mano_temp_name_t *mano_temp_name_create(void);

/// Releases `counter`; NULL is a no-op.
void mano_temp_name_destroy(mano_temp_name_t *counter);

/// The counter every export shares, created on first use. It is the C
/// equivalent of the original `instance()` singleton; the process holds it
/// until it exits.
/// @return The process-wide counter, or NULL when it cannot be allocated.
mano_temp_name_t *mano_temp_name_instance(void);

/// Builds a fresh temporary MP4 path under the preferences directory.
/// @param counter Issued names; NULL counts from zero for every call.
/// @return OK with `text` receiving the path, which the caller releases with
/// `free`; ERR_IO when the preferences directory is unavailable, or
/// ERR_ALLOC. `text` stays NULL on failure.
mano_text_result_t mano_temp_name_make(mano_temp_name_t *counter);

#endif // MANO_ENGINE_VIDEO_TEMP_NAME_H
