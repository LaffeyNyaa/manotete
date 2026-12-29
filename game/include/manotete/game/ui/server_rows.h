#ifndef MANO_GAME_UI_SERVER_ROWS_H
#define MANO_GAME_UI_SERVER_ROWS_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/engine/core/text_result_types.h"
#include "manotete/game/core/settings_types.h"
#include "manotete/game/net/server_browser.h"

typedef struct mano_game mano_game_t;

/// The four texts one saved-server row shows. All pointers are owned and may
/// be NULL; release with `mano_server_row_labels_destroy`.
typedef struct mano_server_row_labels {
    char *name;
    char *address;
    char *players;
    char *latency;
} mano_server_row_labels_t;

void mano_server_row_labels_destroy(mano_server_row_labels_t *labels);

/// The name a row shows, falling back to the default name for its index.
mano_text_result_t
mano_server_rows_entry_label(const mano_game_t *game, size_t index,
                             const mano_server_probe_status_t *status);

/// Builds the four texts of one row from its current probe answer.
mano_server_row_labels_t
mano_server_rows_labels(mano_game_t *game, size_t index,
                        const mano_lobby_server_t *entry);

/// @return malloc'ed display order of the saved servers; caller frees.
size_t *mano_server_rows_order(mano_game_t *game, size_t *out_count);

/// @return True when the row's protocol or game version cannot be joined.
bool mano_server_rows_incompatible(mano_game_t *game, size_t index);

/// @return Borrowed latest probe for `address`, or NULL.
const mano_server_probe_status_t *mano_server_rows_probe(mano_game_t *game,
                                                         const char *address,
                                                         size_t address_size);

#endif // MANO_GAME_UI_SERVER_ROWS_H
