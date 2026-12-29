#ifndef MANO_GAME_UI_SCRIPT_EXPORT_H
#define MANO_GAME_UI_SCRIPT_EXPORT_H

#include <stdbool.h>

typedef struct mano_game mano_game_t;

/// Whether the dialog is visible or still fading, so the editor keeps blocking
/// input underneath it until the fade finishes.
bool mano_script_export_settings_open(const mano_game_t *game);

#endif // MANO_GAME_UI_SCRIPT_EXPORT_H
