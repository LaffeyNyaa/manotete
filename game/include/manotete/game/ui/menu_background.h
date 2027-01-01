#ifndef MANO_GAME_UI_MENU_BACKGROUND_H
#define MANO_GAME_UI_MENU_BACKGROUND_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/ui/menu_background_subtitle.h"

typedef struct mano_game mano_game_t;
typedef struct mano_frame mano_frame_t;
typedef struct mano_menu_background mano_menu_background_t;

/// Starts loading `directory` as the main menu's recording backdrop; release
/// with `mano_menu_background_destroy`.
mano_menu_background_t *mano_menu_background_create(mano_game_t *game,
                                                    const char *directory,
                                                    size_t directory_size);

/// Releases `background` and its playback; NULL is a no-op.
void mano_menu_background_destroy(mano_menu_background_t *background);

/// Advances the recording, camera changes and subtitle.
void mano_menu_background_update(mano_menu_background_t *background);

/// Draws the watched stage behind the menu controls.
void mano_menu_background_draw(const mano_menu_background_t *background,
                               const mano_frame_t *frame);

bool mano_menu_background_ready(const mano_menu_background_t *background);
bool mano_menu_background_failed(const mano_menu_background_t *background);
bool mano_menu_background_ended(const mano_menu_background_t *background);

/// @return Borrowed directory of the watched recording.
const char *
mano_menu_background_directory(const mano_menu_background_t *background);

/// @return Borrowed subtitle of the watched recording.
const mano_menu_subtitle_t *
mano_menu_background_subtitle(const mano_menu_background_t *background);

#endif // MANO_GAME_UI_MENU_BACKGROUND_H
