#ifndef MANO_INFERENCE_OPS_TENSOR_H
#define MANO_INFERENCE_OPS_TENSOR_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/inference/status.h"

/// A bump allocator over a caller owned byte buffer. Every allocation is 16
/// byte aligned, and a request that does not fit fails instead of growing: the
/// kernels run inside a fixed VRAM budget, so the caller must size the buffer
/// from the plan it computed rather than let an allocation creep.
typedef struct mano_arena mano_arena_t;

/// Creates an arena with no buffer, which refuses every allocation until one is
/// provided.
/// @return The new arena, or NULL when it cannot be allocated.
mano_arena_t *mano_arena_create(void);

/// Creates an arena over `data`; the buffer stays the caller's and must outlive
/// the arena.
/// @return The new arena, or NULL when it cannot be allocated.
mano_arena_t *mano_arena_create_over(unsigned char *data, size_t size);

/// Releases the arena; the buffer it was created over is left to its owner.
/// NULL is a no-op.
void mano_arena_destroy(mano_arena_t *arena);

/// @param size Bytes requested.
/// @param out Receives the aligned block when this returns OK.
/// @return OK, ERR_INVALID for a NULL argument, or ERR_ALLOC when the block
/// does not fit the remaining space.
mano_status_t mano_arena_alloc(mano_arena_t *arena, size_t size, void **out);

/// Releases every allocation, keeping the buffer.
void mano_arena_reset(mano_arena_t *arena);

/// @param used Mark taken earlier with the size view, to restore before a
/// retry.
void mano_arena_rewind(mano_arena_t *arena, size_t used);

size_t mano_arena_capacity(const mano_arena_t *arena);

size_t mano_arena_used(const mano_arena_t *arena);

#endif // MANO_INFERENCE_OPS_TENSOR_H
