#ifndef MANO_GAME_UI_PLAY_OPTION_ROWS_H
#define MANO_GAME_UI_PLAY_OPTION_ROWS_H

#include "manotete/game/ui/play_view_types.h"

typedef struct mano_play_view mano_play_view_t;
typedef struct mano_play_room mano_play_room_t;

void mano_play_option_rows_build_move(const mano_play_room_t *room,
                                      mano_play_menu_option_list_t *rows);

void mano_play_option_rows_build_stand(const mano_play_room_t *room,
                                       mano_play_menu_option_list_t *rows);

void mano_play_option_rows_build_expression(const mano_play_room_t *room,
                                            mano_play_menu_option_list_t *rows);

void mano_play_option_rows_build_preset(const mano_play_room_t *room,
                                        mano_play_menu_option_list_t *rows);

void mano_play_option_rows_build_teleport(const mano_play_room_t *room,
                                          mano_play_menu_option_list_t *rows);

void mano_play_option_rows_build_tone(const mano_play_view_t *state,
                                      mano_play_menu_option_list_t *rows);

#endif // MANO_GAME_UI_PLAY_OPTION_ROWS_H
