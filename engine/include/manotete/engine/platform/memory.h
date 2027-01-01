#ifndef MANO_ENGINE_PLATFORM_MEMORY_H
#define MANO_ENGINE_PLATFORM_MEMORY_H

#include <stddef.h>

#include "manotete/engine/core/status.h"

/// Reads the resident set size of this process from the platform.
/// @param out Receives the byte count on success and is left untouched
/// otherwise.
/// @return OK, ERR_UNSUPPORTED where the platform has no reporter, or ERR_IO
/// when `/proc/self/status` cannot be read on Linux and Android.
mano_status_t mano_memory_resident_bytes(size_t *out);

/// Reads the peak resident set size of this process; the counterpart of
/// `mano_memory_resident_bytes`.
/// @param out Receives the byte count on success and is left untouched
/// otherwise.
/// @return OK, ERR_UNSUPPORTED where the platform has no reporter, or ERR_IO
/// when the platform value cannot be read.
mano_status_t mano_memory_peak_resident_bytes(size_t *out);

#endif // MANO_ENGINE_PLATFORM_MEMORY_H
