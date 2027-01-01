#ifndef MANO_GAME_EDITOR_PENDING_DELETION_H
#define MANO_GAME_EDITOR_PENDING_DELETION_H

typedef struct mano_game mano_game_t;

/// Carries out the delete action the editor's confirmation dialog approved:
/// it drops the textures the removed asset owned, deletes it from the store
/// and repairs the selection, in that order. Nothing happens when no delete is
/// pending or the indexed entity has disappeared since the dialog opened.
/// @param owner Game whose pending delete kind and index are read.
void mano_pending_deletion_run(const mano_game_t *owner);

#endif // MANO_GAME_EDITOR_PENDING_DELETION_H
