#ifndef MANO_GAME_UI_SCRIPT_EDIT_PREVIEW_H
#define MANO_GAME_UI_SCRIPT_EDIT_PREVIEW_H

#include <stdbool.h>
#include <stddef.h>

typedef struct mano_script_state mano_script_state_t;

/// Which script position a stage cross-fade starts from. A struct so the scene
/// and line indices cannot trade places at the call site.
typedef struct mano_script_edit_stage_fade_from {
    bool has_scene;
    size_t scene;
    bool has_line;
    size_t line;
} mano_script_edit_stage_fade_from_t;

/// Cross-fades the stage to the next scene while keeping the old frame.
void mano_script_edit_preview_start_stage_fade(
    const mano_script_state_t *state, mano_script_edit_stage_fade_from_t from,
    const char *background, size_t background_size);

#endif // MANO_GAME_UI_SCRIPT_EDIT_PREVIEW_H
