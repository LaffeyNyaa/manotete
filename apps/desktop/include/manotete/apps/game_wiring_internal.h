#ifndef MANO_APPS_GAME_WIRING_INTERNAL_H
#define MANO_APPS_GAME_WIRING_INTERNAL_H

#include "manotete/apps/game_wiring.h"
#include "manotete/game/core/hooks.h"

typedef struct mano_library mano_library_t;
typedef struct mano_play_net_driver mano_play_net_driver_t;
typedef struct mano_playback mano_playback_t;
typedef struct mano_recorder mano_recorder_t;

/// App-side state behind `mano_game_hooks_t::user`.
struct mano_game_wiring {
    mano_game_t *game;
    mano_game_hooks_t hooks;
    void *screens_ui;
    void *editors_ui;
    void *script_ui;
    void *script_work_ui;
    void *lobby_ui;
    void *overlays;
    void *play_view;
    void *music_arbitrator;
    void *music_director;
    void *library;
    void *recorder;
    void *playback;
    void *net_driver;
    void *active_room;
    void *active_driver;
};

mano_game_wiring_t *mano_game_wiring_of(void *user);
void mano_game_wiring_install_package_hooks(mano_game_wiring_t *wiring);

#endif // MANO_APPS_GAME_WIRING_INTERNAL_H
