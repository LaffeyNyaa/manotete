#ifndef MANO_GAME_UI_SCRIPT_EDITOR_HOST_TYPES_H
#define MANO_GAME_UI_SCRIPT_EDITOR_HOST_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/engine/media/clip.h"
#include "manotete/engine/ui/frame.h"
#include "manotete/engine/ui/rect.h"
#include "manotete/engine/ui/text_buffer_types.h"
#include "manotete/game/core/text_list_types.h"
#include "manotete/game/data/script_types.h"
#include "manotete/game/ui/script_edit_document.h"
#include "manotete/game/ui/state_script.h"

typedef struct mano_game mano_game_t;

typedef struct mano_map mano_map_t;

typedef struct mano_character mano_character_t;

typedef struct mano_script_editor_host mano_script_editor_host_t;

typedef struct mano_script_state mano_script_state_t;

typedef struct mano_typewriter mano_typewriter_t;

typedef struct mano_script_character_choice_list
    mano_script_character_choice_list_t;

typedef struct mano_background_task_set mano_background_task_set_t;

typedef struct mano_script_edit_speaker_field {
    size_t row;
    size_t field;
} mano_script_edit_speaker_field_t;

typedef struct mano_script_edit_add_actor_place {
    float x;
    float width;
    float bottom;
} mano_script_edit_add_actor_place_t;

typedef struct mano_script_edit_voice_scene {
    bool has_index;
    int index;
    bool indoor_echo;
} mano_script_edit_voice_scene_t;

/// One asynchronously decoded voice preview clip, owned by the editor host
/// until its result is consumed on the main thread.
typedef struct mano_script_preview_voice_job {
    char *path;
    mano_clip_t *clip;
    bool ok;
    bool done;
} mano_script_preview_voice_job_t;

#endif // MANO_GAME_UI_SCRIPT_EDITOR_HOST_TYPES_H
