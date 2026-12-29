#ifndef MANO_GAME_UI_ABOUT_H
#define MANO_GAME_UI_ABOUT_H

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

/// The pane dissolves with the recording manager's details-pane cadence.
#define MANO_ABOUT_DOCUMENT_FADE_IN_SECONDS 0.25F
#define MANO_ABOUT_DOCUMENT_FADE_OUT_SECONDS 0.3F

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

/// Initializes `state` for the About page; release with
/// `mano_about_state_destroy`.
void mano_about_state_init(mano_about_state_t *state);

/// Releases the owned document text of `state`.
void mano_about_state_destroy(mano_about_state_t *state);

/// Replaces the painted document text of `state` with a copy of `text`.
void mano_about_state_set_document_text(mano_about_state_t *state,
                                        const char *text, size_t size);

#endif // MANO_GAME_UI_ABOUT_H
