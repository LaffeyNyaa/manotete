#ifndef MANO_GAME_UI_BAR_READOUTS_H
#define MANO_GAME_UI_BAR_READOUTS_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/ui/label_cache.h"

typedef struct mano_script_document mano_script_document_t;
typedef struct mano_script_scene_entry mano_script_scene_entry_t;
typedef struct mano_script_state mano_script_state_t;

/// The "3 / 12" captions of the two bar rows, kept between frames because they
/// repeat the same text until navigation moves or the language changes.
typedef struct mano_bar_readouts mano_bar_readouts_t;

/// @return The process-wide readout cache, created on first use.
mano_bar_readouts_t *mano_bar_readouts_instance(void);

/// Releases `readouts` and its cached labels; NULL is a no-op.
void mano_bar_readouts_destroy(mano_bar_readouts_t *readouts);

/// @return The borrowed NUL-terminated caption of one bar row, or NULL on
/// failure. `scene_row` selects the scene row over the line row.
const char *mano_bar_readouts_text(mano_bar_readouts_t *readouts,
                                   bool scene_row, size_t index, size_t total);

/// @return The borrowed NUL-terminated caption of the row the editor currently
/// shows, or NULL on failure.
const char *mano_bar_readouts_readout(const mano_script_state_t *state,
                                      const mano_script_document_t *script,
                                      const mano_script_scene_entry_t *scene,
                                      bool scene_row);

#endif // MANO_GAME_UI_BAR_READOUTS_H
