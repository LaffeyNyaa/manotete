#ifndef MANO_GAME_UI_SCRIPT_EDIT_DIALOGUE_H
#define MANO_GAME_UI_SCRIPT_EDIT_DIALOGUE_H

#include <stddef.h>

#include "manotete/engine/ui/types.h"

/// The scroll region of the editor's dialogue box. The stage resets it when the
/// shown line changes and the dialogue draws it, so the id lives in this header
/// rather than in two string literals that can drift apart.
#define MANO_SCRIPT_EDIT_DIALOGUE_SCROLL_NAME "script-dialogue-scroll"
#define MANO_SCRIPT_EDIT_DIALOGUE_SCROLL_SIZE 22U

#endif // MANO_GAME_UI_SCRIPT_EDIT_DIALOGUE_H
