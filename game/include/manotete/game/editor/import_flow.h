#ifndef MANO_GAME_EDITOR_IMPORT_FLOW_H
#define MANO_GAME_EDITOR_IMPORT_FLOW_H

#include <stddef.h>

#include "manotete/game/core/dialog_host_types.h"

typedef struct mano_game mano_game_t;

/// Runs the editor's file-dialog imports: it resolves where a picked file
/// lands, hands the conversion to a worker and applies the finished result to
/// the data the job belongs to. The handle is opaque and borrows its owner.
typedef struct mano_import_flow mano_import_flow_t;

/// Creates an import flow bound to `owner`.
/// @param owner Game whose editors, tasks and store the import uses.
/// @return The flow, or NULL on allocation failure.
mano_import_flow_t *mano_import_flow_create(mano_game_t *owner);

/// Releases `flow`; NULL is a no-op.
void mano_import_flow_destroy(mano_import_flow_t *flow);

/// Queues the import of one picked file; nothing happens while another import
/// runs or when the kind is refused.
/// @param flow Flow bound to the owning game.
/// @param kind Category discriminator selecting destination and owner.
/// @param path Game-form path using forward slashes.
/// @param path_size Byte count of `path`.
void mano_import_flow_start(mano_import_flow_t *flow, mano_dialog_kind_t kind,
                            const char *path, size_t path_size);

/// Applies a finished import on the main thread.
/// @param flow Flow bound to the owning game.
void mano_import_flow_poll(mano_import_flow_t *flow);

/// One-shot entry points used by the game's import entry points.
/// @param owner Game whose editors, tasks and store the import uses.
/// @param kind Category discriminator selecting destination and owner.
/// @param path Game-form path using forward slashes.
/// @param path_size Byte count of `path`.
void mano_import_flow_dispatch_start(const mano_game_t *owner,
                                     mano_dialog_kind_t kind, const char *path,
                                     size_t path_size);

void mano_import_flow_dispatch_poll(const mano_game_t *owner);

#endif // MANO_GAME_EDITOR_IMPORT_FLOW_H
