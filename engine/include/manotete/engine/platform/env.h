#ifndef MANO_ENGINE_PLATFORM_ENV_H
#define MANO_ENGINE_PLATFORM_ENV_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"

/// Reads one environment variable without the process-wide race the raw
/// `getenv` carries: the lookup goes through SDL's thread-safe cached
/// environment and the value is copied, so no caller ever holds a pointer into
/// the environment block.
/// @param name Variable name, copied into a NUL-terminated key before the
/// lookup, so the bytes need not be terminated.
/// @param name_size Byte count of `name`.
/// @param found Receives true when the variable is set, false when it is not;
/// may be NULL. A variable set to the empty string is found.
/// @return OK and the owned value, which the caller frees; an unset variable
/// is OK with an empty text and `*found == false`, never ERR_NOT_FOUND.
/// ERR_INVALID for a NULL `name` with a non-zero size or an empty `name`, or
/// ERR_ALLOC when the key or the value cannot be stored.
mano_text_result_t mano_env_read(const char *name, size_t name_size,
                                 bool *found);

#endif // MANO_ENGINE_PLATFORM_ENV_H
