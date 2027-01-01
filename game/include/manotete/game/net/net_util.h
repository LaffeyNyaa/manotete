#ifndef MANO_GAME_NET_NET_UTIL_H
#define MANO_GAME_NET_NET_UTIL_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/core/text_result_types.h"

/// Shared plain C helpers for the net module's borrowed text, hashes and
/// per-use `{ items, count, capacity }` lists.

/// @return OK when `left` and `right` are equal over `size` bytes; NULL is
/// only equal with `size == 0`.
mano_status_t mano_net_bytes_equal(const uint8_t *left, const uint8_t *right,
                                   size_t size);

/// @return OK when the two `MANO_HASH_SIZE` digests match.
mano_status_t mano_net_hash_equal(const uint8_t *left, const uint8_t *right);

/// @return True when `text` is empty or NULL.
bool mano_net_text_empty(const char *text, size_t size);

/// @return True when two borrowed texts hold the same bytes.
bool mano_net_text_equal(const char *left, size_t left_size, const char *right,
                         size_t right_size);

/// @return True when two borrowed texts match under ASCII case folding.
bool mano_net_text_fold_equal(const char *left, size_t left_size,
                              const char *right, size_t right_size);

/// @return True when `text` has no control character and is non-empty after
/// trimming ASCII whitespace.
bool mano_net_name_valid(const char *text, size_t size, size_t capacity);

/// @return OK and a malloc'ed NUL-terminated copy of `text`, or ERR_ALLOC;
/// an empty text yields an empty allocated string.
mano_status_t mano_net_text_clone(const char *text, size_t size, char **out);

/// @return OK and a lowercase hex rendering of `hash`, which the caller frees.
mano_text_result_t mano_net_hash_hex(const uint8_t *hash);

/// @return OK when `hex` is a `MANO_HASH_HEX_SIZE - 1` character lowercase
/// or uppercase hex digest and `out` receives its `MANO_HASH_SIZE` bytes.
mano_status_t mano_net_hash_from_hex(const char *hex, uint8_t *out);

/// Copies at most `capacity - 1` bytes of `text` into `field`, terminating it
/// and never splitting a UTF-8 code point.
void mano_net_field_copy(char *field, size_t capacity, const char *text,
                         size_t size);

/// @return True when `needle` occurs in `haystack`, both borrowed.
bool mano_net_text_contains(const char *haystack, size_t haystack_size,
                            const char *needle, size_t needle_size);

/// @return Current monotonic tick count in milliseconds from SDL3.
uint64_t mano_net_ticks(void);

/// @return A pseudo-random value in `[min_ms, max_ms]` seeded from the owning
/// object's state pointer and tick count, without process-wide mutable state.
uint64_t mano_net_jitter(const void *owner, uint64_t min_ms, uint64_t max_ms);

#endif // MANO_GAME_NET_NET_UTIL_H
