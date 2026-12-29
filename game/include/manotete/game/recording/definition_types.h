#ifndef MANO_GAME_RECORDING_DEFINITION_TYPES_H
#define MANO_GAME_RECORDING_DEFINITION_TYPES_H

#include <stdbool.h>
#include <stdint.h>

#include "manotete/game/data/model_types.h"

/// The map a recording was played on, with asset paths relative to the
/// recording's assets directory.
typedef struct mano_recording_map_definition {
    char *id;
    char *name;
    char *thumbnail;
    bool has_spawn_scene;
    int spawn_scene;
    mano_scene_list_t scenes;
    mano_music_track_list_t musics;
} mano_recording_map_definition_t;

/// One character seen during a recording. The legacy character-level
/// `humanoid` flag is kept for older packages; each expression carries its own
/// `non_humanoid` flag.
typedef mano_character_t mano_recording_character_definition_t;

#endif // MANO_GAME_RECORDING_DEFINITION_TYPES_H
