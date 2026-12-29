#ifndef MANO_ENGINE_PLATFORM_MEMORY_H
#define MANO_ENGINE_PLATFORM_MEMORY_H

#include <stdbool.h>
#include <stddef.h>

/// Reads the resident set size of this process from the platform.
/// @param out Receives the byte count on success and is left untouched
/// otherwise.
/// @return True when the platform reports a value; Linux and Android read
/// `/proc/self/status`, and every other platform answers false.
bool mano_memory_resident_bytes(size_t *out);

/// Reads the peak resident set size of this process; the counterpart of
/// `mano_memory_resident_bytes`.
/// @param out Receives the byte count on success and is left untouched
/// otherwise.
/// @return True when the platform reports a value.
bool mano_memory_peak_resident_bytes(size_t *out);

#endif // MANO_ENGINE_PLATFORM_MEMORY_H
