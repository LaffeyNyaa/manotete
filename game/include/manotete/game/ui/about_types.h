#ifndef MANO_GAME_UI_ABOUT_TYPES_H
#define MANO_GAME_UI_ABOUT_TYPES_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "manotete/game/ui/fade.h"

/// Tracks whether the license pane is fading to or from the painted document,
/// so the text is swapped only while the pane is invisible.
typedef enum mano_about_document_phase {
    MANO_ABOUT_DOCUMENT_PHASE_NONE = 0,
    MANO_ABOUT_DOCUMENT_PHASE_OUT,
    MANO_ABOUT_DOCUMENT_PHASE_IN
} mano_about_document_phase_t;

/// The About page keeps its selection, painted document and both scroll offsets
/// between frames; `document_text` is `malloc`ed and owned by the state.
typedef struct mano_about_state {
    size_t selected;
    size_t document;
    mano_about_document_phase_t document_phase;
    mano_fade_t document_fade;
    char *document_text;
    bool document_ready;
    float document_text_height;
    float document_text_width;
    float list_scroll;
    float text_scroll;
} mano_about_state_t;

#endif // MANO_GAME_UI_ABOUT_TYPES_H
