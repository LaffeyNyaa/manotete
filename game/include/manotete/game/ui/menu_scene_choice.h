#ifndef MANO_GAME_UI_MENU_SCENE_CHOICE_H
#define MANO_GAME_UI_MENU_SCENE_CHOICE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct mano_play_room mano_play_room_t;

/// The camera's current scene and the scene of the on-screen line, each marked
/// by `has_*` when present.
typedef struct mano_camera_scene_choice {
    bool has_current;
    int current;
    bool has_speaking;
    int speaking;
} mano_camera_scene_choice_t;

/// @return The scene the camera should watch next, or false to stay on the
/// current one. `seed` is an in/out PRNG state owned by the caller.
bool mano_menu_scene_choose(const mano_play_room_t *room,
                            mano_camera_scene_choice_t choice,
                            const uint32_t *seed, int *out_scene);

#endif // MANO_GAME_UI_MENU_SCENE_CHOICE_H
