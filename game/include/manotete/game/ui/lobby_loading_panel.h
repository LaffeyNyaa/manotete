#ifndef MANO_GAME_UI_LOBBY_LOADING_PANEL_H
#define MANO_GAME_UI_LOBBY_LOADING_PANEL_H

typedef struct mano_frame mano_frame_t;
typedef struct mano_session mano_session_t;

/// Draws the loading title, progress track and status lines of `current`.
void mano_lobby_loading_panel_draw_progress(const mano_frame_t *frame,
                                            const mano_session_t *current);

/// Draws the reason a room closed behind the controller's dialog.
void mano_lobby_loading_panel_draw_closed(const mano_frame_t *frame,
                                          const mano_session_t *current);

#endif // MANO_GAME_UI_LOBBY_LOADING_PANEL_H
