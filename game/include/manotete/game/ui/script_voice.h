#ifndef MANO_GAME_UI_SCRIPT_VOICE_H
#define MANO_GAME_UI_SCRIPT_VOICE_H

#include <stdbool.h>
#include <stddef.h>

#include "manotete/game/ui/script_voice_rules.h"

/// Addresses one line of the current script: the scene it sits in and the line
/// index inside it.
typedef struct mano_script_voice_line_target {
    size_t scene_index;
    size_t line_index;
} mano_script_voice_line_target_t;

#endif // MANO_GAME_UI_SCRIPT_VOICE_H
