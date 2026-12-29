#ifndef MANO_GAME_DATA_SCRIPT_ASSET_COLLECTOR_H
#define MANO_GAME_DATA_SCRIPT_ASSET_COLLECTOR_H

#include <stddef.h>

#include "manotete/engine/core/status.h"
#include "manotete/game/data/script_types.h"

typedef struct mano_store mano_store_t;

/// Collects the library files one script document draws from: its scene
/// images, music, sprites and voices, each once and in first-reference order.
/// @param script Script document being edited or exported.
/// @param data Store holding the in-memory library and its documents.
/// @param out Receives the distinct non-empty asset paths, replacing its
/// contents; release with `mano_asset_list_destroy`.
/// @return OK, ERR_INVALID, or ERR_ALLOC.
mano_status_t
mano_script_asset_collector_collect(const mano_script_document_t *script,
                                    const mano_store_t *data,
                                    mano_asset_list_t *out);

#endif // MANO_GAME_DATA_SCRIPT_ASSET_COLLECTOR_H
