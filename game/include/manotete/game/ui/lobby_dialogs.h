#ifndef MANO_GAME_UI_LOBBY_DIALOGS_H
#define MANO_GAME_UI_LOBBY_DIALOGS_H

#include <stdbool.h>

typedef struct mano_frame mano_frame_t;
typedef struct mano_lobby_host mano_lobby_host_t;

/// Draws the add-server address dialog.
void mano_lobby_host_draw_server_add_dialog(const mano_lobby_host_t *host,
                                            const mano_frame_t *frame,
                                            float opacity, bool interactive);

/// Draws the confirmation dialog that removes a saved server.
void mano_lobby_host_draw_server_delete_dialog(const mano_lobby_host_t *host,
                                               const mano_frame_t *frame,
                                               float opacity, bool interactive);

#endif // MANO_GAME_UI_LOBBY_DIALOGS_H
