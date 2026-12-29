#ifndef MANO_ENGINE_GPU_RENDERER_STATE_H
#define MANO_ENGINE_GPU_RENDERER_STATE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/core/status.h"
#include "manotete/engine/gpu/backend_capabilities.h"
#include "manotete/engine/gpu/renderer_state_types.h"
#include "manotete/engine/gpu/renderer_types.h"

/// Texture table and warm-up progress owned by the renderer alone, so the
/// platform backend never needs a reference to renderer state. The handle is
/// opaque; the texture table it allocates is owned by the instance.
typedef struct mano_renderer_state mano_renderer_state_t;

/// Creates an empty state with no texture size ceiling and no pending warm-up.
/// @return The new handle, or NULL when it cannot be allocated.
mano_renderer_state_t *mano_renderer_state_create(void);

/// Releases the texture table and the handle; NULL is a no-op. The backend
/// handles the table held are not destroyed here.
void mano_renderer_state_destroy(mano_renderer_state_t *state);

/// Installs the limits and cache status reported by a newly created backend,
/// resetting warm-up progress and dropping every texture the table held.
/// @param state Renderer state handle.
/// @param capabilities Limits and cache status returned by the backend's
/// `initialize`.
void mano_renderer_state_apply_capabilities(
    mano_renderer_state_t *state,
    const mano_backend_capabilities_t *capabilities);

/// Looks up the live slot registered under `id`.
/// @return A borrowed slot, or NULL for a NULL state, the no-texture id, or
/// an unknown id.
const mano_texture_slot_t *
mano_renderer_state_find_texture(const mano_renderer_state_t *state,
                                 mano_texture_id_t id);

/// Registers `slot` under a fresh id; `slot->id` is ignored. The table may
/// move its storage when it grows, so the caller receives only the assigned id
/// and never a pointer into the table.
/// @param state Renderer state handle.
/// @param slot Texture geometry and backend handle to register.
/// @param out Receives the assigned id on success; unchanged on failure.
/// @return OK, ERR_INVALID for a NULL state or slot, or ERR_ALLOC when the
/// table cannot grow.
mano_status_t mano_renderer_state_add_texture(mano_renderer_state_t *state,
                                              const mano_texture_slot_t *slot,
                                              mano_texture_id_t *out);

/// Removes `id` and returns its backend handle, so the caller can destroy it.
/// The last slot moves into the hole, so the table keeps no tombstones.
/// @return The backend handle, or 0 for a NULL state or an unknown id.
uintptr_t mano_renderer_state_remove_texture(mano_renderer_state_t *state,
                                             mano_texture_id_t id);

/// @return The texture's width and height, or zeroes for a NULL state or
/// an unknown id.
mano_pixel_size_t
mano_renderer_state_texture_size(const mano_renderer_state_t *state,
                                 mano_texture_id_t id);

/// @return The number of live slots, or 0 for a NULL state.
size_t mano_renderer_state_texture_count(const mano_renderer_state_t *state);

/// @return A borrowed slot at `index`, or NULL for a NULL state or an
/// out-of-range index. The pointer stays valid until the table changes.
const mano_texture_slot_t *
mano_renderer_state_texture_at(const mano_renderer_state_t *state,
                               size_t index);

/// @return The texture size ceiling the backend reported, or 0 when none was
/// applied or for a NULL state.
int mano_renderer_state_max_texture_size(const mano_renderer_state_t *state);

/// Runs one warm-up step while the step counter is below `total`, otherwise
/// clears the pending flag so the caller can store the cache.
/// @param state Renderer state handle.
/// @param total Steps the backend needs before the cache is complete.
/// @return True when a warm-up step was executed.
bool mano_renderer_state_advance_warmup(mano_renderer_state_t *state,
                                        uint32_t total);

/// @return The warm-up steps executed so far, or 0 for a NULL state.
uint32_t mano_renderer_state_warmup_step(const mano_renderer_state_t *state);

/// @return True while the backend still needs a warm-up pass; false for a
/// NULL state.
bool mano_renderer_state_shader_cache_pending(
    const mano_renderer_state_t *state);

#endif // MANO_ENGINE_GPU_RENDERER_STATE_H
