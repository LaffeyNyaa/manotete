#ifndef MANO_GAME_UI_RECORDING_INFO_VIEW_H
#define MANO_GAME_UI_RECORDING_INFO_VIEW_H

#include <stddef.h>

#include "manotete/engine/ui/rect.h"
#include "manotete/game/recording/library_types.h"

typedef struct mano_game mano_game_t;
typedef struct mano_frame mano_frame_t;

/// The recording manager's info panel: the thumbnail the shown recording
/// owns and the scrolling block of facts printed under it.
void mano_recording_info_view_draw_thumbnail(const mano_game_t *game,
                                             const mano_frame_t *frame,
                                             mano_rect_t box, const char *path,
                                             size_t path_size, float opacity);

/// The scrolling block of facts about one recording.
void mano_recording_info_view_draw_details(const mano_frame_t *frame,
                                           mano_rect_t area,
                                           const mano_recording_info_t *entry,
                                           float opacity);

#endif // MANO_GAME_UI_RECORDING_INFO_VIEW_H
