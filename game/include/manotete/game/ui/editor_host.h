#ifndef MANO_GAME_UI_EDITOR_HOST_H
#define MANO_GAME_UI_EDITOR_HOST_H

typedef struct mano_game mano_game_t;

/// UI behaviour for the character, map and scene editor domain, driven through
/// its game owner.
typedef struct mano_editor_host mano_editor_host_t;

/// Creates the editor host bound to `owner`; release with
/// `mano_editor_host_destroy`.
/// @return The new host, or NULL on allocation failure.
mano_editor_host_t *mano_editor_host_create(mano_game_t *owner);

/// Releases `host`; NULL is a no-op.
void mano_editor_host_destroy(mano_editor_host_t *host);

/// @return The game owner `host` is bound to, or NULL.
mano_game_t *mano_editor_host_owner(const mano_editor_host_t *host);

#endif // MANO_GAME_UI_EDITOR_HOST_H
