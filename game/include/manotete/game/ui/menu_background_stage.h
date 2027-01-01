#ifndef MANO_GAME_UI_MENU_BACKGROUND_STAGE_H
#define MANO_GAME_UI_MENU_BACKGROUND_STAGE_H

typedef struct mano_frame mano_frame_t;

/// Covers the stage with a watched-scene switch mask; a non-positive alpha
/// draws nothing.
void mano_menu_background_draw_stage_mask(const mano_frame_t *frame,
                                          float alpha);

#endif // MANO_GAME_UI_MENU_BACKGROUND_STAGE_H
