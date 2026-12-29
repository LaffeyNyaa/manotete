#ifndef MANO_GAME_ITEM_ITEM_IDENTITY_H
#define MANO_GAME_ITEM_ITEM_IDENTITY_H

#include "manotete/engine/core/status.h"

/// The machine's persistent player UUID, shared across every server it joins.
/// It lives in the user data directory as `player_identity.txt` and is created
/// on first use. The handle owns the UUID text.
typedef struct mano_item_identity mano_item_identity_t;

/// Loads the stored UUID, creating and saving a fresh one when the file is
/// absent, unreadable or holds no usable value.
/// @param out Receives the handle only on success; the caller releases it with
/// `mano_item_identity_destroy`.
/// @return OK, ERR_INVALID for a NULL `out`, ERR_ALLOC, or ERR_IO when the
/// user directory cannot be resolved or the new identity file cannot be
/// written.
mano_status_t mano_item_identity_create(mano_item_identity_t **out);

/// Releases `identity`; NULL is a no-op.
void mano_item_identity_destroy(mano_item_identity_t *identity);

/// The process-wide identity, created on first use.
/// @return The shared handle, or NULL when it cannot be created.
mano_item_identity_t *mano_item_identity_instance(void);

/// @param identity Handle from `create` or `instance`; may be NULL.
/// @return The NUL-terminated stored UUID, borrowed and valid until the handle
/// is destroyed; the empty text for NULL.
const char *mano_item_identity_uuid(const mano_item_identity_t *identity);

#endif // MANO_GAME_ITEM_ITEM_IDENTITY_H
